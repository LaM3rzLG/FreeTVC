// SPDX-License-Identifier: GPL-3.0-or-later
#include "frontend/common/tvcnet_journal.hpp"

#include <algorithm>

#include "core/message.hpp"
#include "tvcnet/codes.hpp"

namespace freetvc {

namespace {

namespace cmd = tvcnet::cmd;
namespace st = tvcnet::status;

}  // namespace

std::string tvcnet_printable(std::string_view bytes) {
    std::string text(bytes);
    std::replace_if(text.begin(), text.end(), [](char c) { return c < 0x20 || c > 0x7E; }, '.');
    return text;
}

void TvcnetJournal::push(Entry entry) {
    entry.time = std::chrono::system_clock::now();
    const std::lock_guard lock(mutex_);
    if (entries_.size() == kEntries) {
        entries_.pop_front();
        ++first_;
    }
    entries_.push_back(std::move(entry));
}

void TvcnetJournal::add(Way way, std::string text, bool error) {
    Entry entry;
    entry.way = way;
    entry.error = error;
    entry.text = std::move(text);
    push(std::move(entry));
}

std::vector<TvcnetJournal::Entry> TvcnetJournal::read(std::uint64_t& next) const {
    const std::lock_guard lock(mutex_);
    const std::uint64_t end = first_ + entries_.size();
    const std::uint64_t from = std::clamp(next, first_, end);
    next = end;
    return {entries_.begin() + static_cast<std::ptrdiff_t>(from - first_), entries_.end()};
}

void TvcnetJournal::tvcnet_request(const TvcnetFrame& frame) {
    if (!frame.valid()) {
        return;
    }
    const std::uint8_t code = frame.code();
    const char* name = tvcnet::command_name(code);
    Entry entry;
    entry.way = Way::TvcToCard;
    entry.hex = frame.hex();
    if (code == cmd::kWifi || code == cmd::kGet || code == cmd::kOpen) {
        entry.content = frame.text();
        entry.text = msg("%s %s", name, entry.content.c_str());
    } else if (code == cmd::kSend || code == cmd::kEcho || code == cmd::kTerm) {
        entry.content = frame.text();
        entry.text = frame.has_hidden() ? std::string(name) : msg("%s, %u bytes", name, static_cast<unsigned>(frame.size()));
    } else {
        entry.text = name;
    }
    push(std::move(entry));
}

void TvcnetJournal::tvcnet_reply(const TvcnetFrame& request, const TvcnetFrame& frame, bool repeated) {
    if (!frame.valid() || !request.valid()) {
        return;
    }
    const std::uint8_t asked = request.code();
    const std::uint8_t code = frame.code();
    const char* name = tvcnet::status_name(code);
    const auto byte = [&](std::size_t i) { return static_cast<unsigned>(frame.data(i)); };
    if (repeated) {
        add(Way::Line, msg("the same request again: the stored reply is sent"));
    }
    Entry entry;
    entry.way = Way::CardToTvc;
    entry.error = code >= st::kFirstError;
    entry.hex = frame.hex();
    if (code == st::kOk && asked == cmd::kPing && frame.size() == 1) {
        entry.text = msg("%s, protocol %u", name, byte(0));
    } else if (code == st::kOk && asked == cmd::kStatus && frame.size() == 10) {
        entry.text = byte(0) ? msg("%s, connected, %u.%u.%u.%u", name, byte(1), byte(2), byte(3), byte(4))
                             : msg("%s, no WiFi", name);
    } else if (code == st::kErrHttp && frame.size() == 2) {
        entry.text = msg("%s, HTTP status %u", name, byte(0) | byte(1) << 8);
    } else if (code == st::kData || code == st::kEnd || asked == cmd::kTerm || (code == st::kOk && asked == cmd::kEcho)) {
        entry.content = frame.text();
        entry.text = frame.has_hidden() ? std::string(name) : msg("%s, %u bytes", name, static_cast<unsigned>(frame.size()));
    } else {
        entry.text = name;
    }
    push(std::move(entry));
}

void TvcnetJournal::tvcnet_error(TvcnetLineError error) {
    add(Way::Line, error == TvcnetLineError::Framing ? msg("line error: low stop bit") : msg("line error: bad or broken-off frame"), true);
}

}  // namespace freetvc
