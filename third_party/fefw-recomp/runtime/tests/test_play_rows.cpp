// SPDX-License-Identifier: GPL-3.0-or-later
// Unit tests for the dev panel's unsaved rows (src/gfx/play/play_rows.h note_unsaved / for_save): a change made with "Save to ini" off
// stays out of the file when something else saves the settings later (the F1 page's Apply, the fps counter key, the size kept at exit).
//   scripts\tt_unit.cmd play_rows tests\test_play_rows.cpp src\gfx\play\play_rows.cpp src\diag\config.cpp src\diag\ini_merge.cpp src\diag\log.cpp
#include "test_framework.h"

#include "../src/gfx/play/play_rows.h"

NXTEST_GROUP(play_rows)

using namespace nxrt::play;

namespace {
Settings base() {
    Settings s;
    s.display.vsync = true;
    s.display.fps_cap = 60;
    return s;
}
}  // namespace

NXTEST(play_rows_unsaved_change_keeps_the_saved_value_in_the_file) {
    const Settings saved = base();
    Settings live = saved;
    UnsavedRows u;
    Settings dev = live;
    setting_row("vsync").set(dev, 0);          // the dev panel turns vsync off without saving
    note_unsaved(u, live, dev);
    live = dev;
    CHECK(u.size() == 1);
    Settings f1 = live;                          // the F1 page applies something else (the frame limit) and saves
    f1.display.fps_cap = 120;
    const Settings out = for_save(f1, saved, u);
    CHECK(out.display.vsync == true);            // vsync stays as saved in the file
    CHECK(out.display.fps_cap == 120);           // the F1 change is saved
    CHECK(u.size() == 1);                        // and vsync is still the dev panel's, unsaved
}

NXTEST(play_rows_saved_change_of_the_same_row_wins) {
    const Settings saved = base();
    UnsavedRows u;
    Settings dev = saved;
    setting_row("fps_cap").set(dev, 0);        // dev panel: frame limit to the first choice, not saved
    note_unsaved(u, saved, dev);
    Settings f1 = dev;
    f1.display.fps_cap = 144;                    // the player then picks 144 on the F1 page and applies
    const Settings out = for_save(f1, saved, u);
    CHECK(out.display.fps_cap == 144);
    CHECK(u.empty());                            // the row is the player's now
}

NXTEST(play_rows_unchanged_rows_are_not_noted) {
    const Settings saved = base();
    UnsavedRows u;
    Settings same = saved;
    note_unsaved(u, saved, same);
    CHECK(u.empty());
    Settings dev = saved;
    setting_row("dlss_up").set(dev, 4);
    note_unsaved(u, saved, dev);
    Settings dev2 = dev;
    setting_row("dlss_up").set(dev2, 5);
    note_unsaved(u, dev, dev2);                  // the same row again: one entry, the latest choice
    CHECK(u.size() == 1 && u[0].second == 5);
    const Settings out = for_save(dev2, saved, u);
    CHECK(out.game3d.upscaler == saved.game3d.upscaler);
}
