// SPDX-License-Identifier: GPL-3.0-or-later
// Play mode: the base settings that both the F1 page (play_ui.cpp, as its cards) and the dev panel (dev_panel.cpp, as compact rows) offer,
// described once: label, hint, the choices and how a choice reads and writes Settings. The F1 page draws them in place of its hand-written
// cards with the same ids and texts, so it looks and behaves as before; the dev panel applies a change at once. A row is a choice among
// count() values (a toggle is a choice between 0 = off and 1 = on).
#pragma once
#include <string>
#include <utility>
#include <vector>

#include "play_types.h"

namespace nxrt::play {

struct GameOption;   // play_game.h

struct SettingRow {
    const char* id;                          // the F1 card's ImGui id, also the name in the dev panel's A/B log line
    const char* label_zh;
    const char* label_en;
    const char* hint_zh;
    const char* hint_en;
    bool toggle;                             // on / off: get() is 0 or 1
    bool restart;                            // the F1 card's tag: applies at the next start
    bool live;                               // the F1 card's tag: applies at once
    int (*count)(const Settings& s);
    std::string (*name)(const Settings& s, int i, bool zh);   // what choice i is called (toggle: off, on)
    const char* (*label)(const Settings& s, bool zh);         // nullptr: label_zh / label_en (a row whose label follows another setting)
    int (*get)(const Settings& s);
    void (*set)(Settings& s, int i);
};

// The rows, in the order the dev panel lists them: vsync, fps_cap, dlss_up (upscaler), game_res (upscaler mode).
const SettingRow* setting_rows(int* count);
const SettingRow& setting_row(const char* id);   // one of the ids above (anything else is a programming error: the first row)
const char* row_label(const SettingRow& r, const Settings& s, bool zh);

// One of the game's own options: game_option_index in play_game.h (the F1 page's, with its saved/touched rules).

// The rows the dev panel changed without saving (its "Save to ini" off): each with the choice it set. A later save (the F1 page's
// Apply, the fps counter key, the window size kept at exit) writes Settings whole, so for_save() puts the saved choice back for these
// rows first - unless the row now holds another choice, which came from a saved path and is kept (and the row forgotten).
using UnsavedRows = std::vector<std::pair<const SettingRow*, int>>;
void note_unsaved(UnsavedRows& u, const Settings& before, const Settings& after);   // the rows whose choice differs
Settings for_save(const Settings& s, const Settings& saved, UnsavedRows& u);       // s with the saved choice of the unsaved rows

// The upscaler choice (dlss_up) as an index into its names, and back.
int game3d_up_index(const Game3dSettings& g);
void set_game3d_up_index(Game3dSettings& g, int idx);

}  // namespace nxrt::play
