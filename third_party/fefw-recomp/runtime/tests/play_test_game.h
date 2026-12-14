// SPDX-License-Identifier: GPL-3.0-or-later
// Test-only play-mode defaults and vocabulary. The play and launcher tests assert one game's words (acts fire / missile / jump, a [tweaks]
// section, 26 launcher key rows), which the test game of this build (NXRT_TEST_GAME) does not carry. A group that needs them calls
// NXTEST_GROUP_SETUP(nxtest::use_play_test_game) after NXTEST_GROUP: the test executable then runs its cases with the registered game's Info
// copied and Info::play_defaults pointing at the tables below (test_main.cpp restores the registered game after each case).
#pragma once
#include "nxrt/game.h"
#include "play/play_game.h"
#include "play/play_types.h"

namespace nxtest {

namespace pt {

using nxrt::play::Act;
using nxrt::play::Ctx;

inline const nxrt::play::ActInfo* acts() {
    static const nxrt::play::ActInfo t[] = {
        {Act::None, "none", ""},
        {Act::MoveForward, "move_forward", "LS_UP"},
        {Act::MoveBack, "move_back", "LS_DOWN"},
        {Act::MoveLeft, "move_left", "LS_LEFT"},
        {Act::MoveRight, "move_right", "LS_RIGHT"},
        {Act::LookUp, "look_up", "RS_UP"},
        {Act::LookDown, "look_down", "RS_DOWN"},
        {Act::LookLeft, "look_left", "RS_LEFT"},
        {Act::LookRight, "look_right", "RS_RIGHT"},
        {Act::Primary, "fire", "ZR"},
        {Act::Target, "lock_on", "ZL"},
        {Act::Secondary, "missile", "R"},
        {Act::Jump, "jump", "B"},
        {Act::AltForm, "morph", "Y"},
        {Act::LookHold, "free_look", "L"},
        {Act::Map, "map", "PLUS"},
        {Act::Pause, "pause", "MINUS"},
        {Act::Confirm, "confirm", "A"},
        {Act::Back, "back", "B"},
        {Act::DpadUp, "dpad_up", "UP"},
        {Act::DpadDown, "dpad_down", "DOWN"},
        {Act::DpadLeft, "dpad_left", "LEFT"},
        {Act::DpadRight, "dpad_right", "RIGHT"},
        {Act::SetA1, "beam_1", "X+UP"},
        {Act::SetA2, "beam_2", "X+RIGHT"},
        {Act::SetA3, "beam_3", "X+DOWN"},
        {Act::SetA4, "beam_4", "X+LEFT"},
        {Act::SetB1, "visor_1", "L+UP"},
        {Act::SetB2, "visor_2", "L+RIGHT"},
        {Act::SetB3, "visor_3", "L+DOWN"},
        {Act::SetB4, "visor_4", "L+LEFT"},
        {Act::SetANext, "beam_next", ""},
        {Act::SetAPrev, "beam_prev", ""},
        {Act::BtnA, "btn_a", "A"},
        {Act::BtnB, "btn_b", "B"},
        {Act::BtnX, "btn_x", "X"},
        {Act::BtnY, "btn_y", "Y"},
        {Act::BtnL, "btn_l", "L"},
        {Act::BtnR, "btn_r", "R"},
        {Act::BtnZL, "btn_zl", "ZL"},
        {Act::BtnZR, "btn_zr", "ZR"},
        {Act::BtnPlus, "btn_plus", "PLUS"},
        {Act::BtnMinus, "btn_minus", "MINUS"},
        {Act::BtnLStick, "btn_lstick", "LSTICK"},
        {Act::BtnRStick, "btn_rstick", "RSTICK"},
        {Act::MouseMode, "mouse_mode", ""},
    };
    static_assert(sizeof(t) / sizeof(t[0]) == nxrt::play::kActCount, "one row per Act");
    return t;
}

inline const char* const* ctx_names() {
    static const char* const t[] = {"all", "gameplay", "morph", "map", "menu", "scan"};
    static_assert(sizeof(t) / sizeof(t[0]) == nxrt::play::kCtxCount, "one name per Ctx");
    return t;
}

inline const nxrt::play::GameActLabel* labels(unsigned* count) {
    static const nxrt::play::GameActLabel t[] = {
        {Act::MoveForward, "Move forward", "Movement"}, {Act::MoveBack, "Move back", "Movement"},
        {Act::MoveLeft, "Move left", "Movement"},       {Act::MoveRight, "Move right", "Movement"},
        {Act::Primary, "Fire", "Combat"},               {Act::Target, "Lock on", "Combat"},
        {Act::Secondary, "Missile", "Combat"},          {Act::Jump, "Jump", "Combat"},
        {Act::AltForm, "Morph ball", "Combat"},         {Act::LookHold, "Free look", "Combat"},
        {Act::SetA1, "Power beam", "Beams"},            {Act::SetA2, "Wave beam", "Beams"},
        {Act::SetA3, "Ice beam", "Beams"},              {Act::SetA4, "Plasma beam", "Beams"},
        {Act::SetB1, "Combat visor", "Visors"},         {Act::SetB2, "Scan visor", "Visors"},
        {Act::SetB3, "Thermal visor", "Visors"},        {Act::SetB4, "X-ray visor", "Visors"},
        {Act::Map, "Map", "Menus"},                     {Act::Pause, "Pause", "Menus"},
        {Act::Confirm, "Confirm", "Menus"},             {Act::Back, "Back", "Menus"},
        {Act::DpadUp, "D-pad up", "Menus"},             {Act::DpadDown, "D-pad down", "Menus"},
        {Act::DpadLeft, "D-pad left", "Menus"},         {Act::DpadRight, "D-pad right", "Menus"},
    };
    *count = static_cast<unsigned>(sizeof(t) / sizeof(t[0]));
    return t;
}

inline const nxrt::play::GameVocabulary* vocabulary() {
    static const nxrt::play::GameVocabulary v = [] {
        nxrt::play::GameVocabulary g;
        g.acts = acts();
        g.ctx_names = ctx_names();
        g.labels = labels(&g.label_count);
        g.key_alt_yaw = "morph_yaw";
        g.key_alt_pitch = "morph_pitch";
        g.key_wheel_cycles = "wheel_beams";
        g.key_alt_orbit = "ball_orbit";
        g.key_alt_camera = "ball_camera";
        g.key_alt_sens = "ball_sensitivity";
        return g;
    }();
    return &v;
}

// The factory controls.ini: the keys the tests read from it. Everything not named keeps the runtime's own default.
inline const char* settings_text() {
    return
        "[meta]\ndefaults_rev = 3\n\n"
        "[mouse]\nyaw = 0.000767945\npitch = 0.000767945\ninvert_y = 0\ninvert_x = 0\nmenu_cursor = 1\nwheel_beams = 1\n\n"
        "[pad]\nlabel_abxy = 1\ndeadzone = 0.10\nright_deadzone = 0.10\ninvert_y = 0\nlook_sens = 1.0\n\n"
        "[padmap]\nsouth = default\neast = default\nwest = default\nnorth = default\n\n"
        "[timing]\ntap_ms = 150\nhold_ms = 250\ndouble_ms = 300\npulse_ms = 60\n\n"
        "[display]\nwindow_mode = windowed\n"
        "render_scale = 100\nrender_width = 0\nrender_height = 0\naspect = 0\nfov_offset = 0\n"
        "dynamic_resolution = 0\nanisotropy = 0\nlod_bias = 0\nbloom = 1\nchromatic_aberration = 1\n"
        "# applies at the next start\nfast_gpu_memory = 1\n# applies at the next start\nfewer_gpu_waits = 1\n"
        "# applies at the next start\nshader_prewarm = 1\n# applies at the next start\nastc_quality = fast\n\n"
        "[prompts]\nstyle = auto\n\n"
        "[fps]\nshow = 0\nkey = F2\ncorner = top_left\ndetail = 1\nin_screenshots = 0\n\n"
        "[aim]\nlock_mode = free\n\n"
        "[tweaks]\n\n"
        "[bindings.all]\n"
        "W = move_forward\nS = move_back\nA = move_left\nD = move_right\n"
        "Mouse1 = fire\nMouse2 = missile\nMouse3 = lock_on\nSpace = jump\nLeft Ctrl = morph\nLeft Shift = free_look\n"
        "WheelUp = beam_prev\nWheelDown = beam_next\n"
        "1 = beam_1\n2 = beam_2\n3 = beam_3\n4 = beam_4\nF1 = visor_1\nF2 = visor_2\nF3 = visor_3\nF4 = visor_4\n"
        "F = missile\nTab = map\nEscape = pause\n\n"
        "[bindings.gameplay]\nQ = visor_2\n\n"
        "[bindings.morph]\nMouse1 = fire\n\n"
        "[bindings.menu]\nMouse1 = confirm\nReturn = confirm\nEscape = back\nQ = btn_l\n\n"
        "[bindings.map]\nX = btn_x\nReturn = confirm\n\n"
        "[bindings.scan]\nMouse1 = confirm\n";
}

inline const nxrt::play::GameDefaults* defaults() {
    static const nxrt::play::GameDefaultAddition add[] = {{1, Ctx::Map, "X", Act::BtnX}};
    static const nxrt::play::GameDefaultChange change[] = {{3, "aim", "lock_mode", "classic", "free"}};
    static const nxrt::play::GameDefaults d = [] {
        nxrt::play::GameDefaults g;
        g.settings_text = settings_text();
        g.defaults_rev = 3;
        g.additions = add;
        g.addition_count = 1;
        g.vocabulary = vocabulary();
        g.changes = change;
        g.change_count = 1;
        return g;
    }();
    return &d;
}

}  // namespace pt

// The registered game's Info with the play-mode tables above. Called by the group setup hook before each case.
inline void use_play_test_game() {
    static nxrt::game::Info info;
    static bool built = false;
    if (!built) {
        info = nxrt::game::info();
        info.play_defaults = pt::defaults();
        built = true;
    }
    nxrt::game::set_current(&info);
}

// The same, and play mode is pumped by a frame-update hook at `frame_update` (an offset in main), as the live pad test calls it: the test game's
// own site is a different title's.
inline void use_play_test_game_with_frame_hook() {
    static nxrt::game::Info info;
    static nxrt::play::GamePlay play;
    static bool built = false;
    if (!built) {
        info = nxrt::game::info();
        info.play_defaults = pt::defaults();
        play.frame_update = 0x3c81c8;
        info.play = &play;
        built = true;
    }
    nxrt::game::set_current(&info);
}

}  // namespace nxtest
