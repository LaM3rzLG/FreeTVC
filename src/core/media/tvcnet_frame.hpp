// SPDX-License-Identifier: GPL-3.0-or-later
// TVCnet frames for logs, with the WiFi password replaced by stars (design/media.md "TVCnet").
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace freetvc {

struct TvcnetFrame {
    std::vector<std::uint8_t> bytes;  // SYNC to CHK; hidden data bytes are '*' here
    std::vector<bool> hidden;         // one per data byte

    bool valid() const { return bytes.size() >= 4; }
    std::uint8_t code() const;  // the command or status
    std::size_t size() const { return hidden.size(); }
    std::uint8_t data(std::size_t i) const { return bytes[3 + i]; }
    bool has_hidden() const;
    // Every run of hidden bytes is five stars, whatever its length; LEN and CHK, which depend on it, are hidden too.
    std::string hex() const;                                        // the whole frame
    std::string data_hex(std::size_t limit) const;                  // " XX XX", " ..." after `limit` bytes
    std::string text() const;                                       // the data: printable ASCII, '.' for the rest
};

// Finds the passwords in WIFI requests and in the Hayes modem's ATW lines, typed and echoed, however they are cut into frames.
class TvcnetSecrets {
public:
    TvcnetFrame request(const std::vector<std::uint8_t>& frame);
    TvcnetFrame reply(const TvcnetFrame& request, const std::vector<std::uint8_t>& frame);
    void reset();

private:
    // One direction of the modem's characters
    struct Terminal {
        std::string line;  // up to the comma before a password
        bool secret = false;
        bool hides(std::uint8_t byte);
    };
    Terminal typed_;
    Terminal echoed_;
};

}  // namespace freetvc
