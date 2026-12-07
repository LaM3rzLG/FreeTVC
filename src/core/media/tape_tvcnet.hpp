// SPDX-License-Identifier: GPL-3.0-or-later
// TVCnet (design/media.md "TVCnet"): a UART on one socket's motor line (a set 05h bit
// pulls it low) and line-coded replies on 59h b5. Above that it runs the TVCnet firmware's own shared code.
#pragma once

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/media/tvcnet_frame.hpp"
#include "tvcnet/modem.hpp"
#include "tvcnet/speed.hpp"

namespace freetvc {

// How TVCnet is set up; the front ends keep it in freetvc.ini.
struct TvcnetSettings {
    bool plugged = false;
    std::uint8_t socket = 0x80;  // the motor bit of its socket: 80h CH12, 40h CH13
    unsigned baud = 2400;        // speed mode 0's UART
    unsigned t_us = 250;         // speed mode 0's reply line code T
    bool network = true;         // the host's network stands for TVCnet's WiFi
    bool loopback = false;       // that network includes the host's own loopback addresses
};

// "ch12" (05h b7) or "ch13" (05h b6) as the motor bit ("yes" is ch12), else nullopt; and back.
std::optional<std::uint8_t> parse_tvcnet_socket(std::string_view name);
const char* tvcnet_socket_name(std::uint8_t motor_bit);

enum class TvcnetLineError { Framing, BadFrame };

// Sees whole frames, WiFi passwords hidden.
class TvcnetObserver {
public:
    virtual ~TvcnetObserver() = default;
    virtual void tvcnet_request(const TvcnetFrame& frame) = 0;  // before it is carried out
    virtual void tvcnet_reply(const TvcnetFrame& request, const TvcnetFrame& frame, bool repeated) = 0;
    virtual void tvcnet_error(TvcnetLineError error) = 0;
};

class TapeTvcnet final : private tvcnet::LineOut {
public:
    static constexpr std::uint8_t kSocketCh12 = 0x80;  // 05h b7
    static constexpr std::uint8_t kSocketCh13 = 0x40;  // 05h b6
    static constexpr unsigned kDefaultBaud = 2400;
    static constexpr std::size_t kLogLines = 256;

    struct Counters {
        std::uint32_t bytes = 0;           // characters received on the motor line
        std::uint32_t framing_errors = 0;  // a low stop bit
    };

    TapeTvcnet();

    // The far end's network; null answers every network command "no WiFi".
    void set_network(tvcnet::Network* net) { modem_.set_network(net); }
    void set_observer(TvcnetObserver* observer) { observer_ = observer; }
    void set_socket(std::uint8_t motor_bit) { socket_ = motor_bit; }
    std::uint8_t socket() const { return socket_; }
    // Speed mode 0's UART and line code; modes 1 and 2 are the firmware's (tvcnet::kSpeedModes)
    void set_baud(unsigned baud);
    unsigned baud() const { return baud_; }
    void set_line_code(const tvcnet::LineCode& code);
    const tvcnet::LineCode& line_code() const { return base_line_; }
    std::uint8_t speed() const { return modem_.speed(); }
    // Power-on state: the line idle, nothing received or waiting.
    void reset();

    // The tape input level (59h b5) at `tick`, the machine's half-T time.
    bool input(std::uint64_t tick);
    // Port 05h's motor bits at `tick`.
    void motor(std::uint64_t tick, std::uint8_t motors);

    Counters counters() const { return counters_; }
    tvcnet::ModemStats stats() const { return modem_.stats(); }
    // The frames, WiFi passwords hidden, and the line errors since the last call
    std::vector<std::string> take_log();

private:
    void sync(std::uint64_t tick);
    void receive_until(std::uint64_t tick);
    std::uint64_t sample_tick(unsigned index) const;
    void take_byte(std::uint8_t byte, std::uint64_t now_us);
    void follow_speed(std::uint64_t tick, bool low);
    void set_speed(std::uint8_t speed);

    void send(const std::vector<std::uint32_t>& halfperiods, std::uint64_t start_us) override;
    bool sending() const override { return !edges_.empty(); }
    void line(std::string text);
    void log_frame(const char* way, const char* name, const TvcnetFrame& frame);

    tvcnet::Modem modem_;
    tvcnet::FrameReceiver watch_{tvcnet::kSyncFromTvc};  // the modem's bytes again, for the log and observer_
    TvcnetSecrets secrets_;
    TvcnetFrame request_;  // the last ones, for repeats
    TvcnetFrame reply_;
    TvcnetObserver* observer_ = nullptr;
    std::uint8_t socket_ = kSocketCh12;
    unsigned baud_ = kDefaultBaud;
    unsigned rx_baud_ = kDefaultBaud;  // the receiver's, by the current request's speed mode
    tvcnet::LineCode base_line_;
    tvcnet::SpeedDetector speed_;
    std::uint64_t now_ = 0;

    bool line_low_ = false;   // the motor line, TVC -> TVCnet
    bool receiving_ = false;
    std::uint64_t start_ = 0; // the start bit's falling edge
    unsigned bit_ = 0;        // the next sample: 0 start, 1-8 data, 9 stop
    unsigned shift_ = 0;

    bool in_level_ = false;   // the tape input, TVCnet -> TVC
    std::deque<std::uint64_t> edges_;

    Counters counters_;
    std::deque<std::string> log_;
};

}  // namespace freetvc
