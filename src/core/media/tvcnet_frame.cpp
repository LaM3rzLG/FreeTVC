// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/media/tvcnet_frame.hpp"

#include <algorithm>
#include <cstdio>
#include <string_view>

#include "tvcnet/codes.hpp"

namespace freetvc {

namespace {

constexpr std::size_t kMaxLine = 512;

std::string hex_byte(std::uint8_t byte) {
    char text[4];
    std::snprintf(text, sizeof text, "%02X", byte);
    return text;
}

char upper(char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; }

// "AT...W<name>" with nothing before the W that takes the rest of the line. The AT may be anywhere: what stands
// before it can be left from a connection, which the modem does not count into its line.
bool wifi_command(std::string_view line) {
    for (std::size_t at = line.find("AT"); at != std::string_view::npos; at = line.find("AT", at + 1)) {
        const std::size_t stop = line.find_first_of("WDG\",", at + 2);
        if (stop != std::string_view::npos && line[stop] == 'W') {
            return true;
        }
    }
    return false;
}

TvcnetFrame plain(const std::vector<std::uint8_t>& frame) {
    TvcnetFrame out;
    out.bytes = frame;
    out.hidden.assign(frame.size() >= 4 ? frame.size() - 4 : 0, false);
    return out;
}

}  // namespace

std::uint8_t TvcnetFrame::code() const { return bytes[2] & tvcnet::kCodeMask; }

bool TvcnetFrame::has_hidden() const { return std::find(hidden.begin(), hidden.end(), true) != hidden.end(); }

std::string TvcnetFrame::data_hex(std::size_t limit) const {
    std::string out;
    for (std::size_t i = 0; i < size(); ++i) {
        if (i == limit) {
            return out + " ...";
        }
        if (!hidden[i]) {
            out += " " + hex_byte(data(i));
        } else if (i == 0 || !hidden[i - 1]) {
            out += " ** ** ** ** **";
        }
    }
    return out;
}

std::string TvcnetFrame::hex() const {
    const bool secret = has_hidden();
    return hex_byte(bytes[0]) + " " + (secret ? "**" : hex_byte(bytes[1])) + " " + hex_byte(bytes[2]) + data_hex(size()) + " " +
           (secret ? "**" : hex_byte(bytes.back()));
}

std::string TvcnetFrame::text() const {
    std::string out;
    for (std::size_t i = 0; i < size(); ++i) {
        if (!hidden[i]) {
            out += data(i) >= 0x20 && data(i) <= 0x7E ? static_cast<char>(data(i)) : '.';
        } else if (i == 0 || !hidden[i - 1]) {
            out += "*****";
        }
    }
    return out;
}

bool TvcnetSecrets::Terminal::hides(std::uint8_t byte) {
    if (byte == '\r' || byte == '\n') {
        line.clear();
        secret = false;
        return false;
    }
    if (secret) {
        return true;  // up to the line's end, whatever is deleted and typed again
    }
    if (byte == '\b' || byte == 0x7F) {
        if (!line.empty()) {
            line.pop_back();
        }
    } else if (byte == ',' && wifi_command(line)) {
        line.clear();
        secret = true;
    } else if (byte >= 0x20) {
        if (line.size() == kMaxLine) {
            line.erase(0, kMaxLine / 2);
        }
        line.push_back(upper(static_cast<char>(byte)));
    }
    return false;
}

TvcnetFrame TvcnetSecrets::request(const std::vector<std::uint8_t>& frame) {
    TvcnetFrame out = plain(frame);
    if (!out.valid()) {
        return out;
    }
    bool password = false;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::uint8_t byte = out.data(i);
        if (out.code() == tvcnet::cmd::kWifi) {
            out.hidden[i] = password;
            password |= byte == ',';
        } else if (out.code() == tvcnet::cmd::kTerm) {
            out.hidden[i] = typed_.hides(byte);
        }
        if (out.hidden[i]) {
            out.bytes[3 + i] = '*';
        }
    }
    return out;
}

TvcnetFrame TvcnetSecrets::reply(const TvcnetFrame& request, const std::vector<std::uint8_t>& frame) {
    TvcnetFrame out = plain(frame);
    if (!out.valid() || !request.valid() || request.code() != tvcnet::cmd::kTerm) {
        return out;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        out.hidden[i] = echoed_.hides(out.data(i));
        if (out.hidden[i]) {
            out.bytes[3 + i] = '*';
        }
    }
    return out;
}

void TvcnetSecrets::reset() {
    typed_ = {};
    echoed_ = {};
}

}  // namespace freetvc
