// SPDX-License-Identifier: GPL-3.0-or-later
// The display clock (design/ui.md "Frame pacing") on simulated hosts: no late pick, no step back and no dropped frame
// whether or not presents follow the display's refresh rate, with and without frame blending.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>

#include "frontend/sdl/frame_pacer.hpp"

namespace {

using freetvc::Framebuffer;
using freetvc::sdl::FramePacer;

int g_failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what.c_str());
        ++g_failures;
    }
}

struct Result {
    std::uint64_t late = 0;
    int back = 0;
    int dropped = 0;
    double max_step_error = 0.0;  // of the blended position, in frames, against an even step per pick
};

// 20 s of presents at present_hz (each up to `jitter` of a period off) on a display said to run at refresh_hz (0 = no blending)
Result run(double present_hz, double refresh_hz, double jitter) {
    const auto pacer = std::make_unique<FramePacer>();
    const auto frame = std::make_unique<Framebuffer>();
    pacer->set_refresh(refresh_hz);
    constexpr std::uint64_t kStartNs = 1'000'000'000;
    const double period = 1e9 / present_hz;
    const int picks = static_cast<int>(present_hz * 20.0);
    const int settled = static_cast<int>(present_hz * 5.0);
    std::uint64_t produced = 0;
    std::uint64_t last_shown = 0;
    std::uint64_t late_at_settled = 0;
    double last_pos = 0.0;
    std::uint32_t random = 12345;
    Result r;
    for (int i = 0; i < picks; ++i) {
        random = random * 1664525u + 1013904223u;
        const double off = (static_cast<double>(random >> 16) / 65535.0 * 2.0 - 1.0) * jitter;
        const auto now = kStartNs + static_cast<std::uint64_t>((i + 1 + off) * period);
        while ((produced + 1) * FramePacer::kFrameNs + kStartNs <= now) {
            pacer->frame_done(*frame);
            ++produced;
        }
        if (pacer->pick(now, produced) == nullptr) {
            continue;
        }
        const std::uint64_t shown = pacer->shown_frame();
        float mix = 0.0f;
        pacer->next_frame(mix);
        const double pos = static_cast<double>(shown) + static_cast<double>(mix);
        if (i == settled) {
            late_at_settled = pacer->late_count();
        }
        if (i > settled) {
            r.back += shown < last_shown ? 1 : 0;
            r.dropped += shown > last_shown + 1 ? 1 : 0;
            const double even = period / static_cast<double>(FramePacer::kFrameNs);
            r.max_step_error = std::max(r.max_step_error, std::abs(pos - last_pos - even));
        }
        last_shown = shown;
        last_pos = pos;
    }
    r.late = pacer->late_count() - late_at_settled;
    return r;
}

void smooth(double present_hz, double refresh_hz, double jitter) {
    const Result r = run(present_hz, refresh_hz, jitter);
    char name[160];
    std::snprintf(name, sizeof name, "presents %.2f Hz, display %.2f Hz, jitter %.2f: late %llu, back %d, dropped %d, step error %.3f",
                  present_hz, refresh_hz, jitter, static_cast<unsigned long long>(r.late), r.back, r.dropped, r.max_step_error);
    std::printf("%s\n", name);
    check(r.late == 0 && r.back == 0 && r.dropped == 0, name);
}

}  // namespace

int main() {
    // Presents that follow the display; the last is a display whose real rate is a little off the one it reports
    for (const double hz : {60.0, 100.0, 120.0, 144.0, 180.0}) {
        smooth(hz, hz, 0.0);
        smooth(hz, hz, 0.2);
        smooth(hz, 0.0, 0.2);
    }
    smooth(59.94, 60.0, 0.2);
    // While they follow it, jitter in the time of the picks does not reach the blended position
    check(run(144.0, 144.0, 0.2).max_step_error < 0.02, "even blend steps at 144 Hz with jitter");
    check(run(60.0, 60.0, 0.2).max_step_error < 0.03, "even blend steps at 60 Hz with jitter");
    // Presents that do not follow it: another display's rate, or a cap below the display's
    smooth(182.0, 144.0, 0.0);
    smooth(182.0, 144.0, 0.2);
    smooth(180.0, 60.0, 0.2);
    smooth(143.6, 60.0, 0.2);
    smooth(160.0, 144.0, 0.2);
    smooth(127.0, 180.0, 0.2);
    smooth(72.0, 144.0, 0.2);
    smooth(60.0, 180.0, 0.2);
    if (g_failures != 0) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("frame pacer: all checks passed\n");
    return 0;
}
