// SPDX-License-Identifier: GPL-3.0-or-later
// What the TVC, TVCnet and the network say to each other, for the WiFi card console (design/media.md "TVCnet").
// Everything is kept as it was sent but the WiFi password, which arrives as stars.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "core/media/tape_tvcnet.hpp"

namespace freetvc {

// Bytes as text: printable ASCII, '.' for the rest
std::string tvcnet_printable(std::string_view bytes);

// Thread-safe: the machine's thread and the network jobs add, the console reads.
class TvcnetJournal final : public TvcnetObserver {
public:
    enum class Way { TvcToCard, CardToTvc, CardToNet, NetToCard, Line };
    struct Entry {
        std::chrono::system_clock::time_point time;
        Way way = Way::Line;
        bool error = false;
        std::string text;     // a msg() result
        std::string hex;      // the frame's bytes, "**" for hidden ones; empty without a frame
        std::string content;  // its data as text; empty when there is none to show
    };
    static constexpr std::size_t kEntries = 1000;

    void add(Way way, std::string text, bool error = false);
    // The kept entries from number `next` on; `next` moves past them. Reading removes nothing.
    std::vector<Entry> read(std::uint64_t& next) const;

    void tvcnet_request(const TvcnetFrame& frame) override;
    void tvcnet_reply(const TvcnetFrame& request, const TvcnetFrame& frame, bool repeated) override;
    void tvcnet_error(TvcnetLineError error) override;

private:
    void push(Entry entry);

    mutable std::mutex mutex_;
    std::deque<Entry> entries_;
    std::uint64_t first_ = 0;  // the number of entries_.front()
};

}  // namespace freetvc
