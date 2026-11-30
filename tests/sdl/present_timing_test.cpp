// SPDX-License-Identifier: GPL-3.0-or-later
// Vsync or self-timed presents (design/ui.md "Frame pacing"): what simulated present rates and full screen decide.
#include <cstdint>
#include <cstdio>

#include "frontend/sdl/present_timing.hpp"

namespace {

using freetvc::sdl::PresentTiming;
using Mode = PresentTiming::Mode;

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

struct Host {
    PresentTiming timing;
    std::uint64_t now = 1'000'000'000;
    bool fullscreen = false;

    void run(double seconds, double present_hz, std::uint32_t display, float refresh_hz, bool steady = true) {
        const std::uint64_t end = now + static_cast<std::uint64_t>(seconds * 1e9);
        while (now < end) {
            now += static_cast<std::uint64_t>(1e9 / present_hz);
            timing.presented(now, display, refresh_hz, fullscreen, steady);
        }
    }
};

}  // namespace

int main() {
    {
        Host h;
        h.run(10.0, 144.0, 1, 144.0f);
        check(h.timing.mode() == Mode::Vsync && !h.timing.take_change(), "presents at the display's rate keep vsync");
        h.run(5.0, 70.0, 1, 144.0f);
        check(h.timing.mode() == Mode::Vsync, "a busy host later keeps vsync");
        h.run(1.0, 182.0, 1, 144.0f);
        h.run(5.0, 144.0, 1, 144.0f);
        check(h.timing.mode() == Mode::Vsync, "one fast second keeps vsync");
        h.run(5.0, 182.0, 1, 144.0f);
        check(h.timing.mode() == Mode::SelfTimed && h.timing.take_change(), "lasting presents above the display's rate end vsync");
        check(!h.timing.take_change(), "the change is reported once");
    }
    {
        Host h;
        h.run(1.6, 144.0, 1, 144.0f);
        h.run(5.0, 182.0, 1, 144.0f);
        check(h.timing.mode() == Mode::SelfTimed, "a first second that looks like the display's rate is corrected");
    }
    {
        Host h;
        h.run(5.0, 60.0, 1, 144.0f, false);
        check(h.timing.mode() == Mode::Vsync, "unsteady presents (autostart, pause, minimised) decide nothing");
        h.run(10.0, 144.0, 1, 144.0f);
        check(h.timing.mode() == Mode::Vsync, "then the steady rate decides: vsync");
        h.run(5.0, 900.0, 1, 144.0f, false);
        check(h.timing.mode() == Mode::Vsync, "unsteady presents after the decision change nothing");
    }
    {
        Host h;
        h.run(5.0, 60.0, 1, 180.0f);
        check(h.timing.mode() == Mode::SelfTimed && h.timing.take_change(), "presents capped below the display's rate are self-timed");
        h.now += h.timing.presented(h.now + 20'000'000, 1, 180.0f, false, true) + 20'000'000;
        const std::uint64_t wait = h.timing.presented(h.now, 1, 180.0f, false, true);
        check(wait > 0 && wait <= 5'600'000, "a self-timed wait is at most one refresh");
        h.run(5.0, 60.0, 2, 60.0f);
        check(h.timing.mode() == Mode::Vsync && h.timing.take_change(), "another display starts again with vsync");
    }
    {
        // A window beside a 180 Hz display, full screen with its own display's vsync
        Host h;
        h.run(5.0, 182.0, 1, 144.0f);
        check(h.timing.mode() == Mode::SelfTimed && h.timing.take_change(), "in the window: self-timed");
        h.fullscreen = true;
        h.run(0.1, 144.0, 1, 144.0f);
        check(h.timing.mode() == Mode::Vsync && h.timing.take_change(), "full screen starts again with vsync");
        h.run(5.0, 144.0, 1, 144.0f);
        check(h.timing.mode() == Mode::Vsync && !h.timing.take_change(), "and keeps it");
        h.fullscreen = false;
        h.run(5.0, 182.0, 1, 144.0f);
        check(h.timing.mode() == Mode::SelfTimed && h.timing.take_change(), "back in the window: self-timed again");
    }
    {
        Host h;
        h.run(5.0, 300.0, 1, 0.0f);
        check(h.timing.mode() == Mode::Vsync, "an unknown refresh rate keeps vsync");
    }
    if (g_failures != 0) {
        std::printf("%d failure(s)\n", g_failures);
        return 1;
    }
    std::printf("present timing: all checks passed\n");
    return 0;
}
