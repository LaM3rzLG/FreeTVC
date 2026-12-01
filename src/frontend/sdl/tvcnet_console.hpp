// SPDX-License-Identifier: GPL-3.0-or-later
// The WiFi card console (design/ui.md "WiFi card console"): a window of its own beside the main one.
#pragma once

#include <cstdint>
#include <deque>
#include <filesystem>
#include <optional>
#include <string>

#include <SDL3/SDL.h>

#include "frontend/common/tvcnet_journal.hpp"
#include "frontend/sdl/skin.hpp"
#include "frontend/sdl/skin_style.hpp"
#include "imgui.h"

namespace freetvc::sdl {

// It has its own ImGui context and SDL renderer; every call leaves the main window's ImGui and OpenGL contexts current.
class TvcnetConsole {
public:
    TvcnetConsole() = default;
    TvcnetConsole(const TvcnetConsole&) = delete;
    TvcnetConsole& operator=(const TvcnetConsole&) = delete;
    ~TvcnetConsole() { close(); }

    // Opens beside `main` without taking the keyboard from it
    bool open(SDL_Window* main, std::string& error);
    void close();
    bool is_open() const { return window_ != nullptr; }
    SDL_Window* window() const { return window_; }

    // True for this window's events: nothing else may see them
    bool handle_event(const SDL_Event& event);
    // Takes the new entries and redraws when something changed, at most 30 times a second
    void update(const TvcnetJournal& journal, const TvcnetSettings& settings, const Skin& skin,
                const std::filesystem::path& skin_dir, const std::filesystem::path& font_dir);

    // The text to save, after a press of Save
    std::optional<std::string> take_save();

private:
    struct Row {
        TvcnetJournal::Entry entry;
        std::string time;
        float height = 0.0f;  // as last drawn; 0 = not measured
    };

    void take_entries(const TvcnetJournal& journal);
    void draw(const Skin& skin);
    void draw_row(Row& row, const Skin& skin, float way_x, float text_x);
    std::string log_text() const;
    void forget_heights();

    SDL_Window* window_ = nullptr;
    SDL_Window* main_ = nullptr;
    std::uint64_t opened_ns_ = 0;  // 0 once the mouse was used in it
    SDL_Renderer* renderer_ = nullptr;
    ImGuiContext* context_ = nullptr;
    SkinFonts fonts_;
    std::optional<Skin> skin_;  // what the style and fonts were made from
    float scale_ = 0.0f;
    bool first_open_ = true;    // the program is starting, so its main window is to get the keyboard
    std::string title_;
    int redraws_ = 0;           // ImGui needs a few frames to settle
    std::uint64_t drawn_ns_ = 0;

    std::uint64_t next_ = 0;    // the journal's next entry
    std::deque<Row> rows_;
    std::deque<Row> held_;      // came while paused
    unsigned errors_ = 0;
    bool details_ = true;
    bool paused_ = false;
    bool scroll_down_ = true;
    float width_ = 0.0f;
    std::optional<std::string> save_;
    std::string settings_shown_;
};

}  // namespace freetvc::sdl
