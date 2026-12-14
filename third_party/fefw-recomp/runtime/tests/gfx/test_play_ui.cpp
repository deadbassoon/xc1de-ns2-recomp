// SPDX-License-Identifier: GPL-3.0-or-later
// Play mode settings page (src/gfx/play/play_ui.cpp) drawn headless: ImGui without a renderer or platform backend, a few frames
// at a time, against a fake host. No input is simulated: tabs are opened through ImGui's tab bar (TabBarQueueFocus).
#include "play_test_game.h"
#include "test_framework.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "imgui.h"
#include "imgui_internal.h"
#include "nxrt/input_source.h"
#include "play/play_ui.h"

NXTEST_GROUP(play_ui)
NXTEST_GROUP_SETUP(nxtest::use_play_test_game)

namespace {

namespace play = nxrt::play;
namespace hid = nxrt::hid;

// Records what the page asks of the host and answers from fields the test sets.
class FakeHost final : public play::UiHost {
public:
    play::Settings settings_ = play::default_settings();
    play::LiveStatus status_;
    std::vector<play::InputId> queued;   // capture results, handed out one per poll
    bool capturing_ = false;
    int applies = 0, begins = 0, cancels = 0;
    play::Settings last_applied;

    play::Settings settings() const override { return settings_; }
    play::Settings factory() const override { return play::default_settings(); }
    void apply(const play::Settings& s) override {
        applies++;
        last_applied = s;
    }
    play::LiveStatus status() const override { return status_; }
    std::string settings_path() const override { return "test_settings.ini"; }
    void begin_capture() override {
        begins++;
        capturing_ = true;
    }
    bool capturing() const override { return capturing_; }
    bool capture_result(play::InputId* out) override {
        if (queued.empty()) return false;
        *out = queued.front();
        queued.erase(queued.begin());
        capturing_ = false;
        return true;
    }
    void cancel_capture() override {
        cancels++;
        capturing_ = false;
    }
};

// One ImGui context without a backend. ImGui 1.92 without RendererHasTextures builds the font atlas on request, so it is built here.
struct Headless {
    Headless() {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(1280, 720);
        io.DeltaTime = 1.0f / 60.0f;
        io.IniFilename = nullptr;   // no imgui.ini in the working directory
        io.LogFilename = nullptr;
        unsigned char* px = nullptr;
        int w = 0, h = 0;
        io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
    }
    ~Headless() { ImGui::DestroyContext(); }
};

// Draws n frames of the Controls window with the settings page inside it.
void run_frames(play::UiHost& host, int n) {
    for (int i = 0; i < n; ++i) {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize(ImVec2(640, 720), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Controls")) play::draw_settings_page(host);
        ImGui::End();
        ImGui::Render();
    }
}

// The page's six category buttons (display, graphics, audio, controls, gameplay, overlay) sit in one row at the top of the window's content
// area, each (width - 5 gaps) / 6 wide and 38 units high (play_ui.cpp draw_category_tabs; one unit is font size / 18).
constexpr int kCategoryTabs = 6;

// Which category button is selected in the last drawn frame of window `name`, read from its draw list (the page keeps its tab in a static
// that the tests cannot see): the selected button is the only one outlined in gold, and nothing above the tab row is gold. -1 when none.
int active_tab_of(const char* name) {
    ImGuiWindow* win = ImGui::FindWindowByName(name);
    if (!win) return -1;
    const ImU32 gold = IM_COL32(240, 198, 92, 255);   // play_ui.cpp kColGold
    const ImDrawList* dl = win->DrawList;
    float top = 1e30f;
    for (int v = 0; v < dl->VtxBuffer.Size; ++v)
        if (dl->VtxBuffer[v].col == gold && dl->VtxBuffer[v].pos.y < top) top = dl->VtxBuffer[v].pos.y;
    if (top > 1e29f) return -1;
    const float unit = ImGui::GetFontSize() / 18.0f;
    float x0 = 1e30f, x1 = -1e30f;
    for (int v = 0; v < dl->VtxBuffer.Size; ++v) {
        const ImDrawVert& dv = dl->VtxBuffer[v];
        if (dv.col != gold || dv.pos.y > top + 3.0f * unit) continue;
        if (dv.pos.x < x0) x0 = dv.pos.x;
        if (dv.pos.x > x1) x1 = dv.pos.x;
    }
    const float gap = 8.0f * unit;
    const ImRect cr = win->ContentRegionRect;
    const float btn_w = (cr.GetWidth() - gap * (kCategoryTabs - 1)) / kCategoryTabs;
    const int i = static_cast<int>(((x0 + x1) * 0.5f - cr.Min.x) / (btn_w + gap));
    return (i >= 0 && i < kCategoryTabs) ? i : -1;
}

// Presses and releases the left mouse button over the centre of category button `i`, one frame per step. True when that button is then the
// selected one; false (also when the window is not found) otherwise.
bool click_category_tab(play::UiHost& host, int i) {
    ImGuiWindow* win = ImGui::FindWindowByName("Controls");
    if (!win) return false;
    const float unit = ImGui::GetFontSize() / 18.0f;
    const float gap = 8.0f * unit;
    const ImRect cr = win->ContentRegionRect;
    const float btn_w = (cr.GetWidth() - gap * (kCategoryTabs - 1)) / kCategoryTabs;
    const ImVec2 at(cr.Min.x + i * (btn_w + gap) + btn_w * 0.5f, cr.Min.y + 19.0f * unit);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(at.x, at.y);
    run_frames(host, 1);
    io.AddMouseButtonEvent(0, true);
    run_frames(host, 1);
    io.AddMouseButtonEvent(0, false);
    run_frames(host, 2);   // the page marks the selected button one frame after the click (its test is drawn before the click is handled)
    return active_tab_of("Controls") == i;
}

// Draws every tab: one frame so the buttons exist, then each category is clicked in turn (and must open) and drawn for two frames. A page
// that cannot draw one of its tabs crashes or asserts (the children below run this with empty and 300 bindings).
bool draw_all_tabs(play::UiHost& host) {
    run_frames(host, 1);
    for (int i = 0; i < kCategoryTabs; ++i) {
        const bool opened = click_category_tab(host, i);
        CHECK(opened);
        if (!opened) return false;
        run_frames(host, 2);
    }
    return true;
}

}  // namespace

NXTEST(default_settings_draw_20_frames) {
    Headless ui;
    FakeHost host;
    run_frames(host, 20);
    CHECK_EQ(host.applies, 0);   // drawing never applies by itself
    CHECK_EQ(host.begins, 0);
}

NXTEST(every_tab_draws_with_default_settings) {
    Headless ui;
    FakeHost host;
    CHECK(draw_all_tabs(host));
    CHECK_EQ(host.applies, 0);
    CHECK_EQ(host.begins, 0);
}

// The page keeps its working copy for the life of the process, so the binding counts run in a fresh process each.
NXTEST_CHILD(play_ui_empty_bindings) {
    nxtest::use_play_test_game();
    Headless ui;
    FakeHost host;
    host.settings_.bindings.clear();
    return draw_all_tabs(host) ? 0 : 1;
}

NXTEST_CHILD(play_ui_300_bindings) {
    nxtest::use_play_test_game();
    Headless ui;
    FakeHost host;
    host.settings_.bindings.clear();
    for (int i = 0; i < 300; ++i) {
        play::Binding b;
        b.in.kind = play::InKind::Key;
        b.in.code = 4 + i % 26;   // SDL scancodes of the letters
        b.ctx = (i % 2) ? play::Ctx::Play : play::Ctx::Menu;
        b.act = play::Act::Primary;
        b.trig = play::Trig::Tap;   // a timed trigger: the ms column is enabled
        b.ms = 200;
        host.settings_.bindings.push_back(b);
    }
    return draw_all_tabs(host) ? 0 : 1;
}

NXTEST(bindings_empty_and_300_each_in_fresh_process) {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    const char* kids[] = {"play_ui_empty_bindings", "play_ui_300_bindings"};
    for (const char* k : kids) {
        // cmd /c strips the outer pair of quotes, so the whole command is wrapped in one more pair.
        const std::string cmd = std::string("\"\"") + exe + "\" --child " + k + "\"";
        const int rc = std::system(cmd.c_str());
        CHECK_MSG(rc == 0, std::string("child ") + k + " returned " + std::to_string(rc));
    }
}

NXTEST(status_values_draw) {
    Headless ui;
    FakeHost host;
    host.status_.fps = 59.94;
    host.status_.pads = 1;
    host.status_.pad_name = "Test pad";
    host.status_.pad_gyro = true;
    host.status_.refresh_hz = 60.0f;
    host.status_.window_mode = "windowed";
    host.status_.present_mode = "fifo";
    host.status_.width = 1280;
    host.status_.height = 720;
    host.status_.aim = "aim on";
    host.status_.input_calls = 0;
    CHECK(draw_all_tabs(host));
    host.status_.input_calls = 5;
    host.status_.out.buttons = hid::btn(hid::kBtnA);
    host.status_.out.ly = 1.0f;
    CHECK(draw_all_tabs(host));
    CHECK_EQ(host.applies, 0);
}

NXTEST(capture_hint_and_result_are_consumed) {
    Headless ui;
    FakeHost host;
    host.begin_capture();   // the host is capturing: the page shows the hint line
    run_frames(host, 3);
    play::InputId key;
    key.kind = play::InKind::Key;
    key.code = 4;
    host.queued.push_back(key);
    run_frames(host, 1);
    CHECK(host.queued.empty());   // the page takes the result even when it did not ask for one
    CHECK_EQ(host.applies, 0);
}

// The frame rate counter is live: the game's hotkey can flip fps.show after the page has loaded. Drawing every tab after that must not
// hand anything to the host, and the page keeps drawing.
NXTEST(fps_flip_after_load_draws_without_apply) {
    Headless ui;
    FakeHost host;
    CHECK(draw_all_tabs(host));
    host.settings_.fps.show = true;
    host.settings_.fps.corner = play::Corner::BottomRight;
    CHECK(draw_all_tabs(host));
    CHECK_EQ(host.applies, 0);
    CHECK_EQ(host.begins, 0);
}

NXTEST(gamepad_dpad_nav_stays_in_rows_pane) {
    Headless ui;
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    FakeHost host;

    auto draw_once = [&](bool first_open) {
        ImGui::NewFrame();
        ImGui::SetNextWindowSize(ImVec2(1280, 720), ImGuiCond_Always);
        if (first_open) ImGui::SetNextWindowFocus();
        if (ImGui::Begin("##xc1de_settings_modal")) {
            ImGui::Button("Quit game");
            ImGui::SameLine();
            ImGui::Button("Close");
            play::draw_settings_page(host);
        }
        ImGui::End();
        ImGui::Render();
    };
    auto press_key = [&](ImGuiKey key) {
        for (int f = 0; f < 3; ++f) {
            io.AddKeyEvent(key, f == 0);
            draw_once(false);
        }
    };

    draw_once(true);
    draw_once(false);
    draw_once(false);

    // The page keeps its tab in a static that earlier cases leave anywhere: L1 back to Display (tab 0) first.
    for (int n = 0; n < kCategoryTabs && active_tab_of("##xc1de_settings_modal") != 0; ++n) press_key(ImGuiKey_GamepadL1);
    CHECK_EQ(active_tab_of("##xc1de_settings_modal"), 0);

    ImGuiContext* ctx = ImGui::GetCurrentContext();
    REQUIRE(ctx->NavWindow != nullptr);
    CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
    const ImGuiID id0 = ctx->NavId;
    CHECK(id0 != 0);

    // D-pad Down moves to card 2 inside ##rows_pane, never wiping NavId or escaping to ##xc1de_settings_modal.
    press_key(ImGuiKey_GamepadDpadDown);
    CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
    const ImGuiID id1 = ctx->NavId;
    CHECK(id1 != 0);
    CHECK(id1 != id0);

    // D-pad Right then Left adjusts card 2's value without moving focus out of card 2.
    press_key(ImGuiKey_GamepadDpadRight);
    CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
    CHECK_EQ(ctx->NavId, id1);
    press_key(ImGuiKey_GamepadDpadLeft);
    CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
    CHECK_EQ(ctx->NavId, id1);
    press_key(ImGuiKey_GamepadDpadUp);
    CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
    CHECK_EQ(ctx->NavId, id0);
    press_key(ImGuiKey_GamepadDpadDown);
    CHECK_EQ(ctx->NavId, id1);

    // R1 switches to Graphics tab and keeps focus inside the new tab's ##rows_pane; Down moves through multiple cards.
    press_key(ImGuiKey_GamepadR1);
    CHECK_EQ(active_tab_of("##xc1de_settings_modal"), 1);
    CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
    const ImGuiID tab2_id0 = ctx->NavId;
    CHECK(tab2_id0 != 0);

    press_key(ImGuiKey_GamepadDpadDown);
    CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
    const ImGuiID tab2_id1 = ctx->NavId;
    CHECK(tab2_id1 != 0);
    CHECK(tab2_id1 != tab2_id0);

    press_key(ImGuiKey_GamepadDpadDown);
    CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
    CHECK(ctx->NavId != 0);
    CHECK(ctx->NavId != tab2_id1);

    // Step on to a tab with enough cards for eight Down steps: the original walk's tab has too few cards in this
    // runtime (Gameplay has fewer than eight cards); four more R1 from Graphics land on Overlay (tab 5), which has enough.
    press_key(ImGuiKey_GamepadR1);
    press_key(ImGuiKey_GamepadR1);
    press_key(ImGuiKey_GamepadR1);
    press_key(ImGuiKey_GamepadR1);
    CHECK_EQ(active_tab_of("##xc1de_settings_modal"), 5);
    CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
    ImGuiID prev_ctrl = ctx->NavId;
    CHECK(prev_ctrl != 0);
    for (int step = 0; step < 8; ++step) {
        press_key(ImGuiKey_GamepadDpadDown);
        CHECK(std::strstr(ctx->NavWindow->Name, "##rows_pane") != nullptr);
        CHECK(ctx->NavId != 0);
        CHECK(ctx->NavId != prev_ctrl);
        prev_ctrl = ctx->NavId;
    }

    // ZR (GamepadR2) applies & saves settings cleanly from gamepad.
    press_key(ImGuiKey_GamepadR2);
    CHECK(host.applies >= 1);
}
