// SPDX-License-Identifier: GPL-3.0-or-later
#include "frontend/sdl/tvcnet_console.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>

#include "frontend/sdl/text.hpp"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

namespace freetvc::sdl {

namespace {

constexpr int kWidth = 430;
constexpr int kHeight = 440;
constexpr int kGap = 12;                 // between the two windows
constexpr float kRowGap = 1.0f;
constexpr float kTextPart = 1.125f;      // of the skin's text sizes
constexpr std::uint64_t kRedrawNs = 33'000'000;
constexpr std::uint64_t kOpeningNs = 1'000'000'000;
constexpr int kSettleFrames = 3;
constexpr Colour kErrorOnCase{0xff, 0x8a, 0x80};  // pure TVC red is hard to read in small text on the panel

// Makes the console's ImGui context current, and puts that and the main window's OpenGL context back: SDL's renderer may use OpenGL
class Contexts {
public:
    explicit Contexts(ImGuiContext* own)
        : imgui_(ImGui::GetCurrentContext()), gl_window_(SDL_GL_GetCurrentWindow()), gl_(SDL_GL_GetCurrentContext()) {
        if (own) {
            ImGui::SetCurrentContext(own);
        }
    }
    ~Contexts() {
        ImGui::SetCurrentContext(imgui_);
        if (gl_ && SDL_GL_GetCurrentContext() != gl_) {
            SDL_GL_MakeCurrent(gl_window_, gl_);
        }
    }
    Contexts(const Contexts&) = delete;
    Contexts& operator=(const Contexts&) = delete;

private:
    ImGuiContext* imgui_;
    SDL_Window* gl_window_;
    SDL_GLContext gl_;
};

ImVec4 vec(Colour c) { return {c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f}; }

std::string local_time(std::chrono::system_clock::time_point time) {
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(time.time_since_epoch()).count();
    SDL_DateTime t{};
    SDL_TimeToDateTime(static_cast<SDL_Time>(ns), &t, true);
    char text[32];
    std::snprintf(text, sizeof text, "%02d:%02d:%02d.%03d", t.hour, t.minute, t.second, t.nanosecond / 1'000'000);
    return text;
}

const char* way_name(TvcnetJournal::Way way) {
    switch (way) {
    case TvcnetJournal::Way::TvcToCard:
        return tr("TVC > card");
    case TvcnetJournal::Way::CardToTvc:
        return tr("card > TVC");
    case TvcnetJournal::Way::CardToNet:
        return tr("card > network");
    case TvcnetJournal::Way::NetToCard:
        return tr("network > card");
    case TvcnetJournal::Way::Line:
        break;
    }
    return tr("! line");
}

Colour way_colour(const Skin& skin, TvcnetJournal::Way way, bool error) {
    const auto pick = [&](Role role) { return skin.panel_light ? skin.role(role).on_putty : skin.role(role).on_case; };
    if (error) {
        return skin.panel_light ? pick(Role::Exec) : kErrorOnCase;
    }
    switch (way) {
    case TvcnetJournal::Way::TvcToCard:
        return pick(Role::Io);
    case TvcnetJournal::Way::CardToTvc:
        return pick(Role::Read);
    default:
        return pick(Role::Notice);
    }
}

// Right of the main window, else left of it; with too little room on both sides the main window moves left for it
void place_beside(SDL_Window* main, SDL_Window* window) {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    SDL_Rect screen{};
    if (!SDL_GetWindowPosition(main, &x, &y) || !SDL_GetWindowSize(main, &w, &h) ||
        !SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(main), &screen)) {
        return;
    }
    const int right = x + w + kGap;
    const int left = x - kGap - kWidth;
    const int end = screen.x + screen.w;
    if (right + kWidth <= end || left >= screen.x) {
        SDL_SetWindowPosition(window, right + kWidth <= end ? right : left, y);
        return;
    }
    SDL_SetWindowPosition(window, end - kWidth, y);
    const int main_x = end - kWidth - kGap - w;
    if (main_x >= screen.x && !(SDL_GetWindowFlags(main) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))) {
        SDL_SetWindowPosition(main, main_x, y);
    }
}

}  // namespace

bool TvcnetConsole::open(SDL_Window* main, std::string& error) {
    if (window_) {
        return true;
    }
    const Contexts contexts(nullptr);
    const bool main_focused = (SDL_GetWindowFlags(main) & SDL_WINDOW_INPUT_FOCUS) != 0;
    title_ = tr("WiFi card console");
    window_ = SDL_CreateWindow(title_.c_str(), kWidth, kHeight,
                               SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN);
    renderer_ = window_ ? SDL_CreateRenderer(window_, nullptr) : nullptr;
    if (!renderer_) {
        error = SDL_GetError();
        close();
        return false;
    }
    SDL_SetRenderVSync(renderer_, 0);
    SDL_SetWindowMinimumSize(window_, 360, 200);
    context_ = ImGui::CreateContext();
    ImGui::SetCurrentContext(context_);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;  // the main window's context sets the cursor
    ImGui_ImplSDL3_InitForSDLRenderer(window_, renderer_);
    ImGui_ImplSDLRenderer3_Init(renderer_);
    place_beside(main, window_);
    const char* hint = SDL_GetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN);
    const std::string before = hint ? hint : "1";
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    SDL_ShowWindow(window_);
    SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, before.c_str());
    if (first_open_ || main_focused) {
        SDL_RaiseWindow(main);
    }
    main_ = main;
    opened_ns_ = SDL_GetTicksNS();
    first_open_ = false;
    skin_.reset();
    scroll_down_ = true;
    redraws_ = kSettleFrames;
    return true;
}

void TvcnetConsole::close() {
    if (context_) {
        const Contexts contexts(context_);
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(context_);
        context_ = nullptr;
    }
    const Contexts contexts(nullptr);
    if (renderer_) {
        SDL_DestroyRenderer(renderer_);
        renderer_ = nullptr;
    }
    if (window_) {
        const bool focused = (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0;
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        if (focused && main_) {
            SDL_RaiseWindow(main_);
        }
    }
}

bool TvcnetConsole::handle_event(const SDL_Event& event) {
    if (!window_ || SDL_GetWindowFromEvent(&event) != window_) {
        return false;
    }
    if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        close();
        return true;
    }
    // macOS gives a new window the keyboard in spite of the hint
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        opened_ns_ = 0;
    } else if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED && opened_ns_ != 0 && SDL_GetTicksNS() - opened_ns_ < kOpeningNs) {
        SDL_RaiseWindow(main_);
    }
    const Contexts contexts(context_);
    ImGui_ImplSDL3_ProcessEvent(&event);
    redraws_ = kSettleFrames;
    return true;
}

void TvcnetConsole::forget_heights() {
    for (Row& row : rows_) {
        row.height = 0.0f;
    }
}

void TvcnetConsole::take_entries(const TvcnetJournal& journal) {
    const auto append = [this](Row row) {
        if (rows_.size() == TvcnetJournal::kEntries) {
            errors_ -= rows_.front().entry.error ? 1 : 0;
            rows_.pop_front();
        }
        errors_ += row.entry.error ? 1 : 0;
        rows_.push_back(std::move(row));
        scroll_down_ = true;
        redraws_ = kSettleFrames;
    };
    if (!paused_) {
        for (Row& row : held_) {
            append(std::move(row));
        }
        held_.clear();
    }
    for (TvcnetJournal::Entry& entry : journal.read(next_)) {
        Row row;
        row.time = local_time(entry.time);
        entry.text = translate(entry.text);
        row.entry = std::move(entry);
        if (!paused_) {
            append(std::move(row));
            continue;
        }
        if (held_.size() == TvcnetJournal::kEntries) {
            held_.pop_front();
        }
        held_.push_back(std::move(row));
    }
}

void TvcnetConsole::update(const TvcnetJournal& journal, const TvcnetSettings& settings, const Skin& skin,
                           const std::filesystem::path& skin_dir, const std::filesystem::path& font_dir) {
    if (!window_) {
        return;
    }
    const std::uint64_t now = SDL_GetTicksNS();
    if (now - drawn_ns_ < kRedrawNs) {
        return;
    }
    take_entries(journal);
    if (const char* title = tr("WiFi card console"); title_ != title) {
        title_ = title;
        SDL_SetWindowTitle(window_, title);
        redraws_ = kSettleFrames;
    }
    std::string shown = tr_format("%s, %u baud, network %s", tvcnet_socket_name(settings.socket) == std::string("ch13") ? "CH13" : "CH12",
                                  settings.baud, settings.network ? tr("on") : tr("off"));
    if (shown != settings_shown_) {
        settings_shown_ = std::move(shown);
        redraws_ = kSettleFrames;
    }
    const float display = SDL_GetWindowDisplayScale(window_);
    const float density = SDL_GetWindowPixelDensity(window_);
    const float scale = display > 0.0f && density > 0.0f ? display / density : 1.0f;
    const bool restyle = !skin_ || !(*skin_ == skin) || scale != scale_;
    // A hidden window's present can wait for the screen, and with it the machine
    if ((!restyle && redraws_ == 0) || (SDL_GetWindowFlags(window_) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED))) {
        drawn_ns_ = now;
        return;
    }
    const Contexts contexts(context_);
    if (restyle) {
        Skin small = skin;
        small.font_ui_size *= kTextPart;
        small.font_data_size *= kTextPart;
        std::string warning;
        fonts_ = load_fonts(small, skin_dir, font_dir, warning);
        apply_style(small, scale, ImGui::GetStyle());
        skin_ = skin;
        scale_ = scale;
        forget_heights();
        redraws_ = kSettleFrames;
    }
    redraws_ = std::max(redraws_ - 1, 0);
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    draw(skin);
    ImGui::Render();
    const ImGuiIO& io = ImGui::GetIO();
    SDL_SetRenderScale(renderer_, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
    SDL_SetRenderDrawColor(renderer_, skin.deck.r, skin.deck.g, skin.deck.b, 0xFF);
    SDL_RenderClear(renderer_);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer_);
    SDL_RenderPresent(renderer_);
    drawn_ns_ = SDL_GetTicksNS();
}

void TvcnetConsole::draw_row(Row& row, const Skin& skin, float way_x, float text_x) {
    const TvcnetJournal::Entry& entry = row.entry;
    const ImVec4 text = vec(skin.panel_light ? skin.ink : skin.label);
    const ImVec4 muted = vec(skin.panel_light ? skin.ink : skin.muted);
    const ImVec4 colour = vec(way_colour(skin, entry.way, entry.error));
    ImGui::BeginGroup();
    ImGui::TextColored(muted, "%s", row.time.c_str());
    ImGui::SameLine(way_x - ImGui::GetStyle().WindowPadding.x);  // inside a group the offset starts at the group
    ImGui::TextColored(colour, "%s", way_name(entry.way));
    ImGui::SameLine(text_x - ImGui::GetStyle().WindowPadding.x);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, entry.error ? colour : text);
    ImGui::TextUnformatted(entry.text.c_str());
    ImGui::PopStyleColor();
    if (details_ && !entry.hex.empty()) {
        ImGui::SetCursorPosX(way_x);
        ImGui::PushStyleColor(ImGuiCol_Text, muted);
        ImGui::TextUnformatted(entry.hex.c_str());
        ImGui::PopStyleColor();
        if (!entry.content.empty()) {
            ImGui::SetCursorPosX(way_x);
            ImGui::PushStyleColor(ImGuiCol_Text, text);
            ImGui::TextUnformatted(("\"" + entry.content + "\"").c_str());
            ImGui::PopStyleColor();
        }
    }
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    row.height = ImGui::GetItemRectSize().y;
}

void TvcnetConsole::draw(const Skin& skin) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##console", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleVar();

    ImGui::TextUnformatted(settings_shown_.c_str());
    std::string counts = tr_format("lines: %u, errors: %u", static_cast<unsigned>(rows_.size()), errors_);
    if (!held_.empty()) {
        counts += tr_format(", waiting: %u", static_cast<unsigned>(held_.size()));
    }
    ImGui::SameLine(std::max(0.0f, ImGui::GetWindowWidth() - ImGui::CalcTextSize(counts.c_str()).x - ImGui::GetStyle().WindowPadding.x));
    ImGui::TextUnformatted(counts.c_str());

    const ImGuiStyle& style = ImGui::GetStyle();
    const float below = ImGui::GetFrameHeightWithSpacing();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, vec(skin.panel_light ? skin.putty : skin.panel));
    ImGui::BeginChild("##log", {0.0f, -below}, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    // The proportional font: the data font is too wide for a narrow window
    ImGui::PushFont(fonts_.ui, skin.font_ui_size * kTextPart);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {style.ItemSpacing.x, kRowGap * scale_});
    if (const float width = ImGui::GetContentRegionAvail().x; width != width_) {
        width_ = width;
        forget_heights();
    }
    const bool at_end = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
    const float gap = ImGui::CalcTextSize("0").x;
    const float way_x = style.WindowPadding.x + ImGui::CalcTextSize("00:00:00.000").x + gap;
    float way_width = 0.0f;
    for (const auto way : {TvcnetJournal::Way::TvcToCard, TvcnetJournal::Way::CardToTvc, TvcnetJournal::Way::CardToNet,
                           TvcnetJournal::Way::NetToCard, TvcnetJournal::Way::Line}) {
        way_width = std::max(way_width, ImGui::CalcTextSize(way_name(way)).x);
    }
    const float text_x = way_x + way_width + gap;
    for (Row& row : rows_) {
        if (row.height > 0.0f && !ImGui::IsRectVisible({1.0f, row.height})) {
            ImGui::Dummy({1.0f, row.height});
        } else {
            draw_row(row, skin, way_x, text_x);
        }
    }
    // New lines scroll only while the end is in view, so older ones can be read
    if (scroll_down_ && at_end) {
        ImGui::SetScrollHereY(1.0f);
    }
    scroll_down_ = false;
    ImGui::PopStyleVar();
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::PopStyleColor();

    if (ImGui::Button(details_ ? tr("Short") : tr("Details"))) {
        details_ = !details_;
        scroll_down_ = true;
        forget_heights();
    }
    ImGui::SameLine();
    if (ImGui::Button(paused_ ? trc("console", "Continue") : trc("console", "Pause"))) {
        paused_ = !paused_;
    }
    ImGui::SameLine();
    if (ImGui::Button(trc("console", "Clear"))) {
        rows_.clear();
        errors_ = 0;
    }
    ImGui::SameLine();
    if (ImGui::Button(tr("Save...")) && !rows_.empty()) {
        save_ = log_text();
    }
    ImGui::End();
}

std::string TvcnetConsole::log_text() const {
    std::string text;
    for (const Row& row : rows_) {
        text += row.time + "  " + way_name(row.entry.way) + "  " + row.entry.text + "\n";
        if (details_ && !row.entry.hex.empty()) {
            text += "    " + row.entry.hex + "\n";
            if (!row.entry.content.empty()) {
                text += "    \"" + row.entry.content + "\"\n";
            }
        }
    }
    return text;
}

std::optional<std::string> TvcnetConsole::take_save() { return std::exchange(save_, std::nullopt); }

}  // namespace freetvc::sdl
