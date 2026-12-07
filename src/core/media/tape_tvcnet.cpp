// SPDX-License-Identifier: GPL-3.0-or-later
#include "core/media/tape_tvcnet.hpp"

#include <algorithm>
#include <utility>

#include "tvcnet/codes.hpp"

namespace freetvc {

namespace {

constexpr std::uint64_t kTicksPerSecond = 6'250'000;  // half-T at 3.125 MHz

std::uint64_t to_us(std::uint64_t tick) { return tick * 4 / 25; }
std::uint64_t to_ticks(std::uint64_t us) { return us * 25 / 4; }

}  // namespace

std::optional<std::uint8_t> parse_tvcnet_socket(std::string_view name) {
    if (name == "ch12" || name == "yes") {
        return std::uint8_t{0x80};
    }
    if (name == "ch13") {
        return std::uint8_t{0x40};
    }
    return std::nullopt;
}

const char* tvcnet_socket_name(std::uint8_t motor_bit) { return motor_bit == 0x40 ? "ch13" : "ch12"; }

TapeTvcnet::TapeTvcnet() : modem_(*this, nullptr), base_line_(modem_.config().line) {}

void TapeTvcnet::set_baud(unsigned baud) {
    baud_ = baud ? baud : kDefaultBaud;
    set_speed(0);
}

void TapeTvcnet::set_line_code(const tvcnet::LineCode& code) {
    base_line_ = code;
    if (modem_.speed() == 0) {
        tvcnet::ModemConfig config = modem_.config();
        config.line = code;
        modem_.set_config(config);
    }
}

void TapeTvcnet::set_speed(std::uint8_t speed) {
    modem_.set_speed(speed);
    if (speed == 0) {
        set_line_code(base_line_);
    }
    rx_baud_ = speed == 0 ? baud_ : tvcnet::kSpeedModes[speed].baud;
}

void TapeTvcnet::reset() {
    modem_.reset();
    speed_.reset();
    set_speed(0);
    watch_.reset();
    secrets_.reset();
    request_ = {};
    reply_ = {};
    now_ = 0;
    line_low_ = false;
    receiving_ = false;
    in_level_ = false;
    edges_.clear();
}

std::uint64_t TapeTvcnet::sample_tick(unsigned index) const {
    return start_ + (2 * index + 1) * kTicksPerSecond / (2 * rx_baud_);
}

void TapeTvcnet::receive_until(std::uint64_t tick) {
    // The line has kept line_low_ since the last change, which is not after any sample checked here
    while (receiving_ && sample_tick(bit_) < tick) {
        const bool high = !line_low_;
        if (bit_ == 0) {
            if (high) {
                receiving_ = false;  // a glitch, not a start bit
            }
        } else if (bit_ <= 8) {
            shift_ |= (high ? 1u : 0u) << (bit_ - 1);
        } else {
            receiving_ = false;
            if (high) {
                ++counters_.bytes;
                take_byte(static_cast<std::uint8_t>(shift_), to_us(sample_tick(bit_)));
            } else {
                ++counters_.framing_errors;
                line("line: framing error (low stop bit)");
                if (observer_) {
                    observer_->tvcnet_error(TvcnetLineError::Framing);
                }
            }
        }
        ++bit_;
    }
}

void TapeTvcnet::take_byte(std::uint8_t byte, std::uint64_t now_us) {
    const std::uint32_t bad_frames = watch_.bad_frames();
    const bool complete = watch_.feed(byte, now_us);
    if (observer_ && watch_.bad_frames() != bad_frames) {
        observer_->tvcnet_error(TvcnetLineError::BadFrame);
    }
    if (!complete) {
        modem_.on_byte(byte, now_us);
        return;
    }
    std::vector<std::uint8_t> raw;
    tvcnet::build_frame(tvcnet::kSyncFromTvc, watch_.ctrl(), watch_.data().data(), watch_.data().size(), raw);
    const bool repeated = raw == modem_.last_request() && !modem_.last_reply().empty();
    if (!repeated) {
        request_ = secrets_.request(raw);
    }
    log_frame("TVC>", tvcnet::command_name(request_.code()), request_);
    if (observer_) {
        observer_->tvcnet_request(request_);
    }
    modem_.on_byte(byte, now_us);
    if (!repeated) {
        reply_ = secrets_.reply(request_, modem_.last_reply());
    }
    log_frame("<TVC", tvcnet::status_name(reply_.code()), reply_);
    if (observer_) {
        observer_->tvcnet_reply(request_, reply_, repeated);
    }
}

void TapeTvcnet::log_frame(const char* way, const char* name, const TvcnetFrame& frame) {
    line(std::string(way) + " " + name + " bit=" + ((frame.bytes[2] & tvcnet::kToggleBit) ? "1" : "0") +
         " len=" + (frame.has_hidden() ? std::string("**") : std::to_string(frame.size())) + ":" + frame.data_hex(32));
}

void TapeTvcnet::sync(std::uint64_t tick) {
    if (tick < now_) {
        reset();  // the machine's clock restarted: power-on or a restored state
    }
    now_ = tick;
    receive_until(tick + 1);
    modem_.poll(to_us(tick));
    while (!edges_.empty() && edges_.front() <= tick) {
        in_level_ = !in_level_;
        edges_.pop_front();
    }
}

bool TapeTvcnet::input(std::uint64_t tick) {
    sync(tick);
    return in_level_;
}

void TapeTvcnet::motor(std::uint64_t tick, std::uint8_t motors) {
    if (tick < now_) {
        reset();
    }
    now_ = tick;
    receive_until(tick);
    const bool low = (motors & socket_) != 0;
    if (modem_.capturing()) {
        sync(tick);
        if (low != line_low_) {
            modem_.on_motor_edge(tick * 160, !low);  // half-T ticks in ns
        }
        receiving_ = false;
        line_low_ = low;
        return;
    }
    if (low != line_low_) {
        follow_speed(tick, low);
    }
    if (low && !line_low_ && !receiving_) {
        receiving_ = true;
        start_ = tick;
        bit_ = 0;
        shift_ = 0;
    }
    line_low_ = low;
    sync(tick);
}

// As the firmware: mode 0 at a new request, the mode's baud rate after its first low pulse (only at 2400 baud)
void TapeTvcnet::follow_speed(std::uint64_t tick, bool low) {
    const std::uint64_t us = to_us(tick);
    const bool fresh = speed_.idle(us);
    const int speed = speed_.edge(us, !low);
    if (low && fresh) {
        rx_baud_ = baud_;
        modem_.on_request_start(us);
    }
    if (speed >= 0 && baud_ == kDefaultBaud) {
        set_speed(static_cast<std::uint8_t>(speed));
        if (speed != 0) {
            receiving_ = false;  // the real module loses this first A5h to the switch too
        }
    }
}

void TapeTvcnet::send(const std::vector<std::uint32_t>& halfperiods, std::uint64_t start_us) {
    const std::uint64_t start = std::max(to_ticks(start_us), now_ + 1);
    std::uint64_t us = 0;
    edges_.push_back(start);
    for (const std::uint32_t half : halfperiods) {
        us += half;
        edges_.push_back(start + to_ticks(us));
    }
}

void TapeTvcnet::line(std::string text) {
    if (log_.size() == kLogLines) {
        log_.pop_front();
    }
    log_.push_back(std::move(text));
}

std::vector<std::string> TapeTvcnet::take_log() {
    std::vector<std::string> lines(log_.begin(), log_.end());
    log_.clear();
    return lines;
}

}  // namespace freetvc
