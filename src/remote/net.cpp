// SPDX-License-Identifier: GPL-3.0-or-later
#include "remote/net.hpp"

#include <cerrno>
#include <cstring>
#include <utility>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace freetvc::remote {

namespace {

#ifdef _WIN32
using Native = SOCKET;
constexpr Native kNone = INVALID_SOCKET;

void startup() {
    static const bool started = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    (void)started;
}

void close_native(Native s) { closesocket(s); }
void shutdown_native(Native s) { ::shutdown(s, SD_BOTH); }
std::string last_error() { return "Winsock error " + std::to_string(WSAGetLastError()); }
bool would_block() { return WSAGetLastError() == WSAEWOULDBLOCK; }
#else
using Native = int;
constexpr Native kNone = -1;

void startup() {}
void close_native(Native s) { ::close(s); }
void shutdown_native(Native s) { ::shutdown(s, SHUT_RDWR); }
std::string last_error() { return "socket error " + std::to_string(errno); }
bool would_block() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
#endif

Native native(std::intptr_t handle) { return handle == -1 ? kNone : static_cast<Native>(handle); }
std::intptr_t wrap(Native s) { return s == kNone ? -1 : static_cast<std::intptr_t>(s); }

sockaddr_in loopback(std::uint16_t port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return addr;
}

// 127/8 and 0/8 (which connects to this computer too)
bool is_loopback4(const unsigned char* a) { return a[0] == 127 || a[0] == 0; }

bool is_loopback(const sockaddr* address) {
    if (address->sa_family == AF_INET) {
        sockaddr_in v4{};
        std::memcpy(&v4, address, sizeof v4);
        unsigned char bytes[4];
        std::memcpy(bytes, &v4.sin_addr, sizeof bytes);
        return is_loopback4(bytes);
    }
    if (address->sa_family != AF_INET6) {
        return true;
    }
    sockaddr_in6 v6{};
    std::memcpy(&v6, address, sizeof v6);
    unsigned char bytes[16];
    std::memcpy(bytes, &v6.sin6_addr, sizeof bytes);
    for (int i = 0; i < 10; ++i) {
        if (bytes[i] != 0) {
            return false;
        }
    }
    // ::ffff:a.b.c.d, and ::a.b.c.d with :: and ::1 in it
    const bool mapped = bytes[10] == 0xFF && bytes[11] == 0xFF;
    const bool compatible = bytes[10] == 0 && bytes[11] == 0;
    return (mapped || compatible) && is_loopback4(bytes + 12);
}

addrinfo* look_up(const std::string& host, std::uint16_t port) {
    startup();
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    addrinfo* found = nullptr;
    return ::getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) == 0 ? found : nullptr;
}

}  // namespace

HostLookup resolve_host(const std::string& host, std::uint16_t port, bool allow_loopback, std::vector<std::string>& addresses) {
    addresses.clear();
    addrinfo* found = look_up(host, port);
    if (!found) {
        return HostLookup::NotFound;
    }
    bool skipped = false;
    for (const addrinfo* a = found; a; a = a->ai_next) {
        if (!allow_loopback && is_loopback(a->ai_addr)) {
            skipped = true;
            continue;
        }
        char text[NI_MAXHOST];
        if (::getnameinfo(a->ai_addr, static_cast<socklen_t>(a->ai_addrlen), text, sizeof text, nullptr, 0, NI_NUMERICHOST) == 0) {
            addresses.emplace_back(text);
        }
    }
    ::freeaddrinfo(found);
    return !addresses.empty() ? HostLookup::Found : skipped ? HostLookup::Loopback : HostLookup::NotFound;
}

Connection::Connection(Connection&& other) noexcept : handle_(std::exchange(other.handle_, kInvalid)) {}

Connection& Connection::operator=(Connection&& other) noexcept {
    if (this != &other) {
        close();
        handle_ = std::exchange(other.handle_, kInvalid);
    }
    return *this;
}

Connection::~Connection() { close(); }

Connection Connection::connect_loopback(std::uint16_t port, std::string& error) {
    startup();
    const Native s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kNone) {
        error = last_error();
        return {};
    }
    const sockaddr_in addr = loopback(port);
    if (::connect(s, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) != 0) {
        error = last_error();
        close_native(s);
        return {};
    }
    return Connection(wrap(s));
}

Connection Connection::connect_host(const std::string& host, std::uint16_t port, bool allow_loopback, std::string& error,
                                    bool& dns_failed) {
    dns_failed = false;
    const std::string service = std::to_string(port);
    addrinfo* found = look_up(host, port);
    if (!found) {
        dns_failed = true;
        error = "cannot resolve " + host;
        return {};
    }
    error = "cannot connect to " + host + ":" + service;
    Native s = kNone;
    for (const addrinfo* a = found; a; a = a->ai_next) {
        if (!allow_loopback && is_loopback(a->ai_addr)) {
            error += " (loopback is off)";
            continue;
        }
        s = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == kNone) {
            continue;
        }
        if (::connect(s, a->ai_addr, static_cast<socklen_t>(a->ai_addrlen)) == 0) {
            break;
        }
        error += " (" + last_error() + ")";
        close_native(s);
        s = kNone;
    }
    ::freeaddrinfo(found);
    if (s == kNone) {
        return {};
    }
    const int yes = 1;
    ::setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&yes), sizeof yes);
    error.clear();
    return Connection(wrap(s));
}

bool Connection::send_all(std::string_view data) {
    while (!data.empty() && open()) {
#ifdef _WIN32
        const int n = ::send(native(handle_), data.data(), static_cast<int>(data.size()), 0);
#else
        const auto n = ::send(native(handle_), data.data(), data.size(), MSG_NOSIGNAL);
#endif
        if (n <= 0) {
            return false;
        }
        data.remove_prefix(static_cast<std::size_t>(n));
    }
    return data.empty();
}

long Connection::receive(char* buffer, std::size_t size) {
    if (!open()) {
        return 0;
    }
#ifdef _WIN32
    return ::recv(native(handle_), buffer, static_cast<int>(size), 0);
#else
    return static_cast<long>(::recv(native(handle_), buffer, size, 0));
#endif
}

bool Connection::set_nonblocking() {
    if (!open()) {
        return false;
    }
#ifdef _WIN32
    u_long on = 1;
    return ::ioctlsocket(native(handle_), FIONBIO, &on) == 0;
#else
    const int flags = ::fcntl(native(handle_), F_GETFL, 0);
    return flags >= 0 && ::fcntl(native(handle_), F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

void Connection::wait(bool& read, bool& write, int ms) {
#ifdef _WIN32
    WSAPOLLFD p{};
#else
    pollfd p{};
#endif
    p.fd = native(handle_);
    p.events = static_cast<short>((read ? POLLIN : 0) | (write ? POLLOUT : 0));
#ifdef _WIN32
    const int n = ::WSAPoll(&p, 1, ms);
#else
    const int n = ::poll(&p, 1, ms);
#endif
    // An error or a hang-up is reported by the next call in either direction
    const bool failed = n > 0 && (p.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
    read = read && n > 0 && (failed || (p.revents & POLLIN) != 0);
    write = write && n > 0 && (failed || (p.revents & POLLOUT) != 0);
}

long Connection::receive_some(char* buffer, std::size_t size) {
    const long n = receive(buffer, size);
    return n < 0 && would_block() ? kWouldBlock : n;
}

long Connection::send_some(std::string_view data) {
    if (!open()) {
        return -1;
    }
#ifdef _WIN32
    const long n = ::send(native(handle_), data.data(), static_cast<int>(data.size()), 0);
#else
    const long n = static_cast<long>(::send(native(handle_), data.data(), data.size(), MSG_NOSIGNAL));
#endif
    return n < 0 && would_block() ? kWouldBlock : n;
}

void Connection::shutdown() {
    if (open()) {
        shutdown_native(native(handle_));
    }
}

void Connection::close() {
    if (open()) {
        close_native(native(handle_));
        handle_ = kInvalid;
    }
}

Listener::~Listener() { close(); }

bool Listener::listen(std::uint16_t port, std::string& error) {
    startup();
    close();
    const Native s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == kNone) {
        error = last_error();
        return false;
    }
#ifndef _WIN32
    const int yes = 1;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#endif
    sockaddr_in addr = loopback(port);
    if (::bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) != 0 || ::listen(s, 4) != 0) {
        error = "cannot listen on 127.0.0.1:" + std::to_string(port) + " (" + last_error() + ")";
        close_native(s);
        return false;
    }
    socklen_t length = sizeof addr;
    ::getsockname(s, reinterpret_cast<sockaddr*>(&addr), &length);
    port_ = ntohs(addr.sin_port);
    handle_ = wrap(s);
    return true;
}

Connection Listener::accept() {
    const std::intptr_t handle = handle_.load();
    if (handle == -1) {
        return {};
    }
    const Native s = ::accept(native(handle), nullptr, nullptr);
    return Connection(wrap(s));
}

void Listener::close() {
    const std::intptr_t handle = handle_.exchange(-1);
    if (handle != -1) {
        shutdown_native(native(handle));
        close_native(native(handle));
    }
}

}  // namespace freetvc::remote
