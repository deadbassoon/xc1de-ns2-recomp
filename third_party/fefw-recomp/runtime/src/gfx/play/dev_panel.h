// SPDX-License-Identifier: GPL-3.0-or-later
// Play mode: the dev panel (debug mode only), the contents of the overlay's strip (Overlay::set_strip). Not for players: quick access to
// the settings worth testing, every debugging key (changed live), a few actions and the state of the run, beside the running game.
//   Quick settings  the shared base rows (play_rows.h) and the game's own options (GamePlay::graphics_options, dev_options), applied at
//                   once; "save to ini" also writes them (controls file / nxrt.ini). One row can be pinned for A/B: [debug] ab_key
//                   (default F6) flips it between the value it had when pinned and the last other value, logging "ab: <row> -> <value>".
//   Debug keys      every key of the debug list (config.cpp), grouped by section: a switch and the value; "live" when the code reads it
//                   through a ConfigValue (the change applies at once), "start" when it is read once (the change applies at the next run).
//   Actions         screenshot, trace the next frame, a numbered log marker ("mark: <n>"), a thread dump; plus the game's own
//                   (play.h dev_panel_add_action).
//   Status          frame rate and frame-time graph, the build, what differs from the defaults, the game's lines (dev_panel_set_status).
#pragma once

namespace nxrt::gfx {
class Overlay;
}

namespace nxrt::play {

class UiHost;

// The strip's contents: on the presenting thread inside the overlay's ImGui frame.
void draw_dev_panel(UiHost& host, gfx::Overlay& ov);
// [debug] ab_key: flips the pinned row (nothing pinned: a log line says so). Main thread (play mode's event handling).
void dev_panel_ab_flip(UiHost& host);

}  // namespace nxrt::play
