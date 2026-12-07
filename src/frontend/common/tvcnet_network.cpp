// SPDX-License-Identifier: GPL-3.0-or-later
#include "frontend/common/tvcnet_network.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <chrono>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include "core/message.hpp"
#include "frontend/common/rom_fetch.hpp"
#include "remote/net.hpp"
#include "tvcnet/codes.hpp"

namespace fs = std::filesystem;
namespace st = tvcnet::status;

namespace freetvc {

struct TvcnetNetwork::Job {
    std::string url;          // GET: the URL; TCP: host:port
    bool tcp = false;
    bool allow_loopback = false;
    std::atomic<bool> cancelled{false};
    std::atomic<bool> done{false};  // the thread has ended its work
    mutable std::mutex mutex;       // the fields below; never held during a network call
    bool finished = false;    // GET: the body is in; TCP: the peer closed
    bool connected = false;
    bool send_failed = false;
    std::uint8_t error = 0;
    std::uint16_t http = 0;
    std::vector<std::uint8_t> body;
    std::size_t pos = 0;
    std::string outgoing;     // TCP bytes the socket has not taken yet
    std::shared_ptr<TvcnetJournal> journal;

    // A cancelled job's events no longer matter
    void note(TvcnetJournal::Way way, std::string text, bool failed = false) const {
        if (journal && !cancelled) {
            journal->add(way, std::move(text), failed);
        }
    }
};

namespace {

using Way = TvcnetJournal::Way;
using Clock = std::chrono::steady_clock;
constexpr int kMaxRedirects = 10;
constexpr std::chrono::seconds kGetTime{60};
constexpr std::chrono::seconds kCloseTime{2};  // for the bytes still queued at a close
constexpr int kPollMs = 10;

// curl's exit code and the HTTP status into a status code
std::uint8_t error_of(std::optional<int> exit, unsigned http) {
    if (!exit) {
        return st::kErrNoWifi;
    }
    switch (*exit) {
    case 0:
        return http >= 400 ? st::kErrHttp : 0;
    case 6:
        return st::kErrDns;
    case 7:
        return st::kErrConnect;
    case 1:
    case 3:
        return st::kErrParam;
    default:
        return st::kErrLost;
    }
}

// The URL in ASCII, its other bytes as %XX (Windows cannot pass on bytes that are not UTF-8); nothing for control characters
std::optional<std::string> ascii_url(std::string_view url) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    for (const char c : url) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7F) {
            return std::nullopt;
        }
        if (byte < 0x80) {
            out += c;
        } else {
            out += {'%', kHex[byte >> 4], kHex[byte & 15]};
        }
    }
    return out;
}

struct Target {
    std::string host;
    std::uint16_t port = 0;
};

// The host and port of an http:// or https:// URL
std::optional<Target> target_of(std::string_view url) {
    Target target;
    const std::size_t colon = url.find("://");
    std::string scheme(url.substr(0, colon));
    std::transform(scheme.begin(), scheme.end(), scheme.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (colon == std::string_view::npos || (scheme != "http" && scheme != "https")) {
        return std::nullopt;
    }
    target.port = scheme == "https" ? 443 : 80;
    std::string_view authority = url.substr(colon + 3);
    authority = authority.substr(0, authority.find_first_of("/?#"));
    if (const std::size_t at = authority.rfind('@'); at != std::string_view::npos) {
        authority.remove_prefix(at + 1);
    }
    std::string_view port;
    if (!authority.empty() && authority.front() == '[') {
        const std::size_t end = authority.find(']');
        if (end == std::string_view::npos) {
            return std::nullopt;
        }
        target.host = authority.substr(1, end - 1);
        port = authority.substr(end + 1);
    } else {
        const std::size_t end = std::min(authority.find(':'), authority.size());
        target.host = authority.substr(0, end);
        port = authority.substr(end);
    }
    if (port.size() > 1) {
        unsigned number = 0;
        const auto [end, failed] = std::from_chars(port.data() + 1, port.data() + port.size(), number);
        if (port[0] != ':' || failed != std::errc{} || end != port.data() + port.size() || number == 0 || number > 65535) {
            return std::nullopt;
        }
        target.port = static_cast<std::uint16_t>(number);
    }
    return target.host.empty() ? std::nullopt : std::optional<Target>(target);
}

struct Reply {
    std::uint8_t error = 0;
    unsigned http = 0;
    std::string redirect;  // the absolute URL of a redirect
};

// One request without following redirects. curl may only connect to the addresses checked here: every connection
// goes to a name that exists nowhere else, so whatever curl makes of the URL, it cannot look up another address.
// The body goes into `dir`, made here when empty (after the name lookup, which cannot be cancelled).
Reply request(const TvcnetNetwork::Job& job, const fs::path& curl, const std::string& raw_url, fs::path& dir, Clock::time_point end) {
    const std::optional<std::string> url = ascii_url(raw_url);
    const std::optional<Target> target = url ? target_of(*url) : std::nullopt;
    if (!target) {
        return {st::kErrParam, 0, {}};
    }
    std::vector<std::string> addresses;
    switch (remote::resolve_host(target->host, target->port, job.allow_loopback, addresses)) {
    case remote::HostLookup::NotFound:
        return {st::kErrDns, 0, {}};
    case remote::HostLookup::Loopback:
        return {st::kErrConnect, 0, {}};
    case remote::HostLookup::Found:
        break;
    }
    const std::string name = "freetvc.invalid:" + std::to_string(target->port);
    std::string resolve;
    for (const std::string& address : addresses) {
        if (address.find('%') == std::string::npos) {  // curl takes no IPv6 zones here
            resolve += (resolve.empty() ? name + ":" : ",") + (address.find(':') == std::string::npos ? address : "[" + address + "]");
        }
    }
    if (resolve.empty()) {
        return {st::kErrConnect, 0, {}};
    }
    const auto left = std::chrono::ceil<std::chrono::seconds>(end - Clock::now()).count();
    if (left <= 0 || job.cancelled) {
        return {st::kErrLost, 0, {}};
    }
    if (dir.empty()) {
        dir = make_private_temp_dir();
        if (dir.empty()) {
            return {st::kErrLost, 0, {}};
        }
    }
    const fs::path body = dir / "body";
    const fs::path log = dir / "log";
    std::error_code ec;
    fs::remove(body, ec);
    const auto exit = run_program(curl,
                                  {"-q", "-sS", "--globoff", "--noproxy", "*", "--proto", "=http,https", "--connect-to", "::" + name,
                                   "--resolve", resolve, "--max-time", std::to_string(left), "--max-filesize",
                                   std::to_string(TvcnetNetwork::kMaxBody), "-o", body.string(), "-w",
                                   "\n%{http_code} %{redirect_url}", *url},
                                  log, &job.cancelled);
    Reply reply;
    std::ifstream in(log, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string last = text.substr(text.find_last_of('\n') + 1);
    if (last.size() >= 4 && last[3] == ' ' &&
        std::all_of(last.begin(), last.begin() + 3, [](char c) { return std::isdigit(static_cast<unsigned char>(c)); })) {
        reply.http = static_cast<unsigned>(std::stoul(last.substr(0, 3)));
        reply.redirect = last.substr(4);
    }
    reply.error = error_of(exit, reply.http);
    return reply;
}

void fetch(const std::shared_ptr<TvcnetNetwork::Job>& job, const fs::path& curl) {
    fs::path dir;
    Reply reply{st::kErrLost, 0, {}};
    std::vector<std::uint8_t> bytes;
    const auto end = Clock::now() + kGetTime;
    std::string url = job->url;
    for (int redirects = 0; !job->cancelled; ++redirects) {
        if (redirects > kMaxRedirects) {
            reply.error = st::kErrLost;
            break;
        }
        reply = request(*job, curl, url, dir, end);
        if (reply.error || reply.redirect.empty()) {
            break;
        }
        url = reply.redirect;
        const std::optional<Target> target = target_of(url);
        job->note(Way::NetToCard, msg("redirected to %s", target ? tvcnet_printable(target->host).c_str() : "?"));
    }
    if (!dir.empty()) {
        if (std::ifstream in{dir / "body", std::ios::binary}; in && !job->cancelled) {
            bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    if (reply.error) {
        job->note(Way::NetToCard, msg("download failed: %s, HTTP status %u", tvcnet::status_name(reply.error), reply.http), true);
    } else {
        job->note(Way::NetToCard, msg("download done, %u bytes", static_cast<unsigned>(bytes.size())));
    }
    {
        std::lock_guard lock(job->mutex);
        job->error = reply.error;
        job->http = static_cast<std::uint16_t>(reply.http);
        job->body = std::move(bytes);
        job->finished = true;
    }
    job->done = true;
}

void stream(const std::shared_ptr<TvcnetNetwork::Job>& job, const std::string& host, std::uint16_t port) {
    std::string error;
    bool dns_failed = false;
    remote::Connection connection = remote::Connection::connect_host(host, port, job->allow_loopback, error, dns_failed);
    {
        std::lock_guard lock(job->mutex);
        if (!connection.open() || !connection.set_nonblocking()) {
            job->error = dns_failed ? st::kErrDns : st::kErrConnect;
            job->note(Way::NetToCard, msg("connection failed: %s", tvcnet::status_name(job->error)), true);
            return;
        }
        job->connected = true;
        job->note(Way::NetToCard, msg("connected"));
    }
    std::optional<Clock::time_point> close_by;
    std::vector<char> buffer(4096);
    std::string chunk;  // the front of `outgoing`, which keeps it until the socket takes it
    for (;;) {
        const bool closing = job->cancelled;
        if (closing && !close_by) {
            close_by = Clock::now() + kCloseTime;
        }
        bool read = false;
        bool write = false;
        {
            std::lock_guard lock(job->mutex);
            chunk = job->outgoing;
            write = !chunk.empty();
            read = !closing && job->body.size() - job->pos < TvcnetNetwork::kTcpBuffer;
        }
        if (closing && (!write || Clock::now() >= *close_by)) {
            return;
        }
        if (!read && !write) {
            std::this_thread::sleep_for(std::chrono::milliseconds(kPollMs));
            continue;
        }
        connection.wait(read, write, kPollMs);
        if (write) {
            const long n = connection.send_some(chunk);
            std::lock_guard lock(job->mutex);
            if (n >= 0) {
                job->outgoing.erase(0, static_cast<std::size_t>(n));
                if (n > 0) {
                    job->note(Way::CardToNet, msg("%u bytes sent", static_cast<unsigned>(n)));
                }
            } else if (n != remote::Connection::kWouldBlock) {
                job->send_failed = true;
                job->note(Way::CardToNet, msg("sending failed"), true);
                job->outgoing.clear();
            }
        }
        if (read) {
            const long n = connection.receive_some(buffer.data(), buffer.size());
            if (n == remote::Connection::kWouldBlock) {
                continue;
            }
            std::lock_guard lock(job->mutex);
            if (n <= 0) {
                job->note(Way::NetToCard, msg("closed by the other side"));
                job->finished = true;
                return;
            }
            if (job->pos > TvcnetNetwork::kTcpBuffer) {
                job->body.erase(job->body.begin(), job->body.begin() + static_cast<std::ptrdiff_t>(job->pos));
                job->pos = 0;
            }
            job->note(Way::NetToCard, msg("%u bytes received", static_cast<unsigned>(n)));
            job->body.insert(job->body.end(), buffer.data(), buffer.data() + n);
        }
    }
}

}  // namespace

TvcnetNetwork::~TvcnetNetwork() {
    const std::shared_ptr<Job> job = job_;
    close();
    // A GET's thread needs a moment to end curl and remove its folder
    for (int i = 0; job && !job->tcp && !job->done && i < 50; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void TvcnetNetwork::note(TvcnetJournal::Way way, std::string text, bool error) const {
    if (journal_) {
        journal_->add(way, std::move(text), error);
    }
}

void TvcnetNetwork::close() {
    if (job_) {
        job_->note(Way::CardToNet, job_->tcp ? msg("connection closed") : msg("download dropped"));
        job_->cancelled = true;
    }
    job_.reset();
}

std::uint8_t TvcnetNetwork::tcp_open(std::string_view host, std::uint16_t port) {
    close();
    if (host.empty() || host.size() > 253 || port == 0) {  // port 0: a bookmark name, which freeTVC has none of
        return st::kErrParam;
    }
    if (!online_) {
        return st::kErrNoWifi;
    }
    auto job = std::make_shared<Job>();
    job->tcp = true;
    job->allow_loopback = allow_loopback_;
    job->journal = journal_;
    job->url = std::string(host) + ":" + std::to_string(port);
    note(Way::CardToNet, msg("connecting to %s", tvcnet_printable(job->url).c_str()));
    job_ = job;
    std::thread([job, name = std::string(host), port] { stream(job, name, port); }).detach();
    return st::kOk;
}

std::uint8_t TvcnetNetwork::tcp_send(const std::uint8_t* data, std::size_t size) {
    if (!job_ || !job_->tcp) {
        return st::kNone;
    }
    std::lock_guard lock(job_->mutex);
    if (job_->error) {
        return job_->error;
    }
    if (job_->finished || job_->send_failed) {
        return st::kErrLost;
    }
    if (job_->outgoing.size() + size > kSendQueue) {
        return st::kBusy;
    }
    job_->outgoing.append(reinterpret_cast<const char*>(data), size);
    return st::kOk;
}

std::array<std::uint8_t, 4> TvcnetNetwork::ip() const {
    if (!online_) {
        return {};
    }
    return {127, 0, 0, 1};
}

bool TvcnetNetwork::wifi_join(std::string_view ssid, std::string_view) {
    if (ssid.empty() || ssid.size() > 32) {
        return false;
    }
    ssid_.assign(ssid);
    note(Way::CardToNet, msg("WiFi name kept: %s (the computer's network is used)", tvcnet_printable(ssid).c_str()));
    return true;
}

std::uint8_t TvcnetNetwork::http_get(std::string_view url) {
    close();
    if (url.rfind("http://", 0) != 0 && url.rfind("https://", 0) != 0) {
        return st::kErrParam;
    }
    if (!online_) {
        return st::kErrNoWifi;
    }
    static const CurlCheck curl = find_curl();
    if (!curl.ok()) {
        return st::kErrNoWifi;
    }
    auto job = std::make_shared<Job>();
    job->allow_loopback = allow_loopback_;
    job->url.assign(url);
    job->journal = journal_;
    const std::optional<Target> target = target_of(url);
    note(Way::CardToNet, msg("download starts: %s", target ? tvcnet_printable(target->host).c_str() : "?"));
    job_ = job;
    std::thread([job, program = curl.program] { fetch(job, program); }).detach();
    return st::kOk;
}

std::uint8_t TvcnetNetwork::next(std::vector<std::uint8_t>& out, std::size_t max, std::uint16_t& detail) {
    out.clear();
    if (!job_) {
        return st::kNone;
    }
    std::shared_ptr<Job> job = job_;
    std::lock_guard lock(job->mutex);
    if (job->tcp && !job->error) {
        const std::size_t n = std::min(max, job->body.size() - job->pos);
        out.assign(job->body.begin() + static_cast<std::ptrdiff_t>(job->pos),
                   job->body.begin() + static_cast<std::ptrdiff_t>(job->pos + n));
        job->pos += n;
        if (job->pos == job->body.size() && job->finished) {
            job_.reset();
            return st::kEnd;
        }
        return n ? st::kData : st::kBusy;
    }
    if (!job->finished && !job->error) {
        return st::kBusy;
    }
    if (job->error) {
        detail = job->http;
        const std::uint8_t error = job->error;
        job_.reset();
        return error;
    }
    const std::size_t n = std::min(max, job->body.size() - job->pos);
    out.assign(job->body.begin() + static_cast<std::ptrdiff_t>(job->pos),
               job->body.begin() + static_cast<std::ptrdiff_t>(job->pos + n));
    job->pos += n;
    if (job->pos == job->body.size()) {
        job_.reset();
        return st::kEnd;
    }
    return st::kData;
}

std::uint8_t TvcnetNetwork::job_state() const {
    if (!job_) {
        return st::kNone;
    }
    std::lock_guard lock(job_->mutex);
    if (job_->error) {
        return job_->error;
    }
    if (job_->pos < job_->body.size()) {
        return st::kData;
    }
    if (job_->finished) {
        return st::kEnd;
    }
    return job_->tcp && job_->connected ? st::kOk : st::kBusy;
}

std::int64_t TvcnetNetwork::content_length() const {
    if (!job_) {
        return -1;
    }
    std::lock_guard lock(job_->mutex);
    return !job_->tcp && job_->finished && !job_->error ? static_cast<std::int64_t>(job_->body.size()) : -1;
}

std::string TvcnetNetwork::describe() const {
    std::string text = online_ ? "network on" : "network off";
    if (!ssid_.empty()) {
        text += " (WiFi name " + ssid_ + ")";
    }
    if (job_) {
        std::lock_guard lock(job_->mutex);
        if (job_->tcp) {
            text += job_->error         ? ", TCP failed: "
                    : job_->finished    ? ", TCP closed by the peer: "
                    : job_->connected   ? ", TCP connected: "
                                        : ", TCP connecting: ";
            text += job_->url + " (" + std::to_string(job_->body.size() - job_->pos) + " bytes waiting)";
            return text;
        }
        text += job_->finished ? (job_->error ? ", job failed: " : ", job done: ") : ", job running: ";
        text += job_->url;
        if (job_->finished && !job_->error) {
            text += " (" + std::to_string(job_->pos) + " of " + std::to_string(job_->body.size()) + " bytes read)";
        }
    }
    return text;
}

}  // namespace freetvc
