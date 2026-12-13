// SPDX-License-Identifier: GPL-3.0-or-later
// The dev panel (dev_panel.h): the overlay strip's contents. English only, compact ImGui widgets; nothing here is for players.
#include "dev_panel.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "imgui.h"
#include "nxrt/config.h"
#include "nxrt/game.h"
#include "nxrt/log.h"
#include "nxrt/nvn_backend.h"
#include "nxrt/overlay.h"
#include "nxrt/play.h"
#include "play_game.h"
#include "play_rows.h"
#include "play_ui.h"

namespace nxrt::play {

namespace {
constexpr const char* kTag = "dev";

// What the game added (play.h): any thread writes, the presenting thread reads.
struct GameHooks {
    std::mutex mu;
    std::vector<std::pair<std::string, std::function<void()>>> actions;
    std::function<std::string()> status;
};
GameHooks& hooks() {
    static GameHooks h;
    return h;
}

// The pinned row for A/B: a base row (play_rows.h) or one of the game's options (graphics_options, then dev_options).
enum class PinKind { None, Base, Game };
struct Pin {
    PinKind kind = PinKind::None;
    int index = -1;
    int a = 0;          // the value when it was pinned
    int b = -1;         // the other side: the last value it had that was not a (-1: the next choice)
};

struct State {
    std::mutex mu;      // pin and save: the panel (presenting thread) and the A/B key (main thread)
    Pin pin;
    bool save = false;  // "save to ini": write the controls file / nxrt.ini as well
    int marks = 0;
    int shots = 0;
    std::string notice;
};
State& state() {
    static State s;
    return s;
}

// The game's option rows: graphics_options, then dev_options.
int game_option_count(const GamePlay* gp) {
    if (!gp) return 0;
    return (gp->graphics_options ? gp->graphics_option_count : 0) + (gp->dev_options ? gp->dev_option_count : 0);
}
const GameOption* game_option(const GamePlay* gp, int i) {
    const int n1 = gp && gp->graphics_options ? gp->graphics_option_count : 0;
    if (i < n1) return &gp->graphics_options[i];
    const int n2 = gp && gp->dev_options ? gp->dev_option_count : 0;
    return i - n1 < n2 ? &gp->dev_options[i - n1] : nullptr;
}

std::string pin_name(const Pin& p, const GamePlay* gp) {
    if (p.kind == PinKind::Base) {
        int n = 0;
        const SettingRow* rows = setting_rows(&n);
        return p.index >= 0 && p.index < n ? rows[p.index].id : "?";
    }
    if (p.kind == PinKind::Game) {
        if (const GameOption* o = game_option(gp, p.index)) return std::string("[") + o->section + "] " + o->key;
    }
    return "";
}

// Applies choice i of a base row: the main thread takes it at its next frame (UiHost::apply), saved or not.
void apply_base(UiHost& host, const SettingRow& r, int i, bool save) {
    Settings s = host.settings();
    r.set(s, i);
    if (save) host.apply(s);
    else host.apply_unsaved(s);
}

// Applies choice i of a game option the way the F1 page does (config, then option_saved), written to nxrt.ini with "save to ini".
void apply_game(const GamePlay* gp, const GameOption& o, int i, bool save) {
    const char* v = o.values[std::clamp(i, 0, o.count - 1)];
    std::string err;
    if (save && !config_write(o.section, o.key, v, &err)) {
        NXLOG_W(kTag, "cannot write [%s] %s to nxrt.ini (%s): changed for this run only", o.section, o.key, err.c_str());
        config_set(o.section, o.key, v);
    } else if (!save) {
        config_set(o.section, o.key, v);
    }
    if (gp && gp->option_saved) gp->option_saved(o, v);
}

int pin_count(UiHost& host, const Pin& p, const GamePlay* gp) {
    if (p.kind == PinKind::Base) {
        int n = 0;
        const SettingRow* rows = setting_rows(&n);
        return rows[p.index].count(host.settings());
    }
    const GameOption* o = game_option(gp, p.index);
    return o ? o->count : 0;
}

int pin_value(UiHost& host, const Pin& p, const GamePlay* gp) {
    if (p.kind == PinKind::Base) {
        int n = 0;
        const SettingRow* rows = setting_rows(&n);
        return rows[p.index].get(host.settings());
    }
    const GameOption* o = game_option(gp, p.index);
    return o ? game_option_index(*o) : 0;
}

std::string pin_value_name(UiHost& host, const Pin& p, const GamePlay* gp, int v) {
    if (p.kind == PinKind::Base) {
        int n = 0;
        const SettingRow* rows = setting_rows(&n);
        return rows[p.index].name(host.settings(), v, false);
    }
    const GameOption* o = game_option(gp, p.index);
    return o ? o->values[std::clamp(v, 0, o->count - 1)] : "?";
}

void set_pin(PinKind kind, int index, int value) {
    State& st = state();
    std::lock_guard<std::mutex> lk(st.mu);
    if (st.pin.kind == kind && st.pin.index == index) {
        st.pin = Pin{};
        NXLOG_I(kTag, "ab: unpinned");
        return;
    }
    st.pin = Pin{kind, index, value, -1};
}

bool pinned(PinKind kind, int index) {
    State& st = state();
    std::lock_guard<std::mutex> lk(st.mu);
    return st.pin.kind == kind && st.pin.index == index;
}

// A small square "P" in front of a row: pins it for the A/B key, highlighted while it is the pinned one.
bool pin_button(const char* id, bool on) {
    if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.94f, 0.78f, 0.36f, 0.85f));
    ImGui::PushID(id);
    const bool clicked = ImGui::SmallButton("P");
    ImGui::PopID();
    if (on) ImGui::PopStyleColor();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip(on ? "Pinned: [debug] ab_key flips it. Click to unpin." : "Pin for A/B ([debug] ab_key flips it)");
    return clicked;
}

// One choice row: [P] label (R) and a combo filling the rest. Returns the new choice, or -1.
int choice_row(const char* id, const char* label, bool restart, bool is_pinned, bool* pin_clicked, int cur, int count,
               const std::function<std::string(int)>& name) {
    ImGui::PushID(id);
    *pin_clicked = pin_button("pin", is_pinned);
    ImGui::SameLine();
    const float avail = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(avail * 0.52f);
    int chosen = -1;
    const std::string cur_name = name(cur);
    char lab[160];
    std::snprintf(lab, sizeof lab, "%s%s", label, restart ? " (R)" : "");
    if (ImGui::BeginCombo(lab, cur_name.c_str())) {
        for (int i = 0; i < count; ++i) {
            const std::string n = name(i);
            if (ImGui::Selectable(n.c_str(), i == cur) && i != cur) chosen = i;
        }
        ImGui::EndCombo();
    }
    if (restart && ImGui::IsItemHovered()) ImGui::SetTooltip("Applies at the next start");
    ImGui::PopID();
    return chosen;
}

void section_quick(UiHost& host) {
    State& st = state();
    bool save;
    {
        std::lock_guard<std::mutex> lk(st.mu);
        save = st.save;
    }
    if (ImGui::Checkbox("Save to ini", &save)) {
        std::lock_guard<std::mutex> lk(st.mu);
        st.save = save;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Off: changes last for this run. On: also written to the controls file / nxrt.ini (debug keys too).");
    const Settings cur = host.settings();
    int n = 0;
    const SettingRow* rows = setting_rows(&n);
    for (int i = 0; i < n; ++i) {
        const SettingRow& r = rows[i];
        bool pin_clicked = false;
        const int v = r.get(cur);
        const int c = choice_row(r.id, row_label(r, cur, false), r.restart, pinned(PinKind::Base, i), &pin_clicked, v, r.count(cur),
                                 [&](int k) { return r.name(cur, k, false); });
        if (pin_clicked) set_pin(PinKind::Base, i, v);
        if (c >= 0) {
            apply_base(host, r, c, save);
            NXLOG_I(kTag, "%s -> %s%s", r.id, r.name(cur, c, false).c_str(), save ? " (saved)" : "");
        }
    }
    const GamePlay* gp = game_play();
    const int gn = game_option_count(gp);
    if (gn > 0) {
        ImGui::SeparatorText(gp->options_title_en ? gp->options_title_en : "Game");
        for (int i = 0; i < gn; ++i) {
            const GameOption& o = *game_option(gp, i);
            bool pin_clicked = false;
            const int v = game_option_index(o);
            const int c = choice_row(o.id, o.label_en, !o.live, pinned(PinKind::Game, i), &pin_clicked, v, o.count,
                                     [&](int k) { return std::string(o.names_en[k]); });
            if (ImGui::IsItemHovered() && o.hint_en) ImGui::SetTooltip("[%s] %s\n%s", o.section, o.key, o.hint_en);
            if (pin_clicked) set_pin(PinKind::Game, i, v);
            if (c >= 0) {
                apply_game(gp, o, c, save);
                NXLOG_I(kTag, "[%s] %s -> %s%s", o.section, o.key, o.values[c], save ? " (saved)" : "");
            }
        }
    }
}

// The ini reader's spellings of on and off (config.cpp parse_bool); anything else is not a bool.
bool parse_on_off(const std::string& v, bool* out) {
    std::string s;
    for (char ch : v) s.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    if (s == "1" || s == "true" || s == "yes" || s == "on") *out = true;
    else if (s == "0" || s == "false" || s == "no" || s == "off") *out = false;
    else return false;
    return true;
}

void set_key(const std::string& sec, const std::string& key, const std::string& value, bool save) {
    std::string err;
    if (save && config_write(sec.c_str(), key.c_str(), value, &err)) {
        NXLOG_I(kTag, "[%s] %s = %s (saved)", sec.c_str(), key.c_str(), value.c_str());
        return;
    }
    if (save) NXLOG_W(kTag, "cannot write [%s] %s to nxrt.ini (%s): changed for this run only", sec.c_str(), key.c_str(), err.c_str());
    config_set(sec.c_str(), key.c_str(), value.c_str());
    NXLOG_I(kTag, "[%s] %s = %s", sec.c_str(), key.c_str(), value.c_str());
}

void section_debug_keys() {
    bool save;
    {
        State& st = state();
        std::lock_guard<std::mutex> lk(st.mu);
        save = st.save;
    }
    ImGui::TextDisabled("live: applies now; start: next run");
    const auto keys = config_debug_keys();
    // grouped by section, in the list's order
    std::vector<std::string> order;
    std::map<std::string, std::vector<std::string>> by_sec;
    for (const auto& k : keys) {
        if (!by_sec.count(k.first)) order.push_back(k.first);
        by_sec[k.first].push_back(k.second);
    }
    for (const std::string& sec : order) {
        int set_count = 0;
        for (const std::string& key : by_sec[sec])
            if (config_peek(sec.c_str(), key.c_str(), nullptr)) ++set_count;
        char head[96];
        if (set_count) std::snprintf(head, sizeof head, "%s (%d set)###dk_%s", sec.c_str(), set_count, sec.c_str());
        else std::snprintf(head, sizeof head, "%s###dk_%s", sec.c_str(), sec.c_str());
        if (!ImGui::TreeNode(head)) continue;
        for (const std::string& key : by_sec[sec]) {
            // Not config_get_*: the panel's looks are not reads (the config dump and the key types come from the code's own reads).
            std::string value;
            const char* src = "default";
            const bool is_set = config_peek(sec.c_str(), key.c_str(), &value, &src);
            const bool env = std::strcmp(src, "env") == 0;
            const bool live = config_is_live(sec.c_str(), key.c_str());
            char kind = 0;
            std::string def;
            const bool typed = config_key_type(sec.c_str(), key.c_str(), &kind, &def);
            ImGui::PushID(key.c_str());
            ImGui::BeginDisabled(env);
            if (typed && kind == 'b') {   // a switch: shows the value the code reads (an unparsable text reads as the default)
                bool on = false, d = false;
                parse_on_off(def, &d);
                if (!is_set || !parse_on_off(value, &on)) on = d;
                if (ImGui::Checkbox("##on", &on)) set_key(sec, key, on ? "1" : "0", save);
            } else {                      // a number or text (or a key no code has read yet): typed, Enter applies; the hint is the default
                char buf[256];
                std::snprintf(buf, sizeof buf, "%s", is_set ? value.c_str() : "");
                const std::string hint = !typed ? "default" : def.empty() ? "\"\"" : def;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.34f);
                if (ImGui::InputTextWithHint("##v", hint.c_str(), buf, sizeof buf, ImGuiInputTextFlags_EnterReturnsTrue))
                    set_key(sec, key, buf, save);
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (live) ImGui::TextUnformatted(key.c_str());
            else ImGui::TextDisabled("%s", key.c_str());
            if (ImGui::IsItemHovered()) {
                const char* type = !typed ? "not read yet" : kind == 'b' ? "bool" : kind == 'i' ? "int" : kind == 'd' ? "double" : "text";
                ImGui::SetTooltip("[%s] %s = %s (%s)\n%s, default %s\n%s%s", sec.c_str(), key.c_str(),
                                  is_set ? (value.empty() ? "\"\"" : value.c_str()) : (typed ? def.c_str() : "?"), src, type,
                                  typed ? (def.empty() ? "\"\"" : def.c_str()) : "?",
                                  live ? "live: a change applies at once" : "start: read once, a change applies at the next run",
                                  env ? "\nset by the environment: change it there" : "");
            }
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
}

std::string exe_dir() {
    char b[MAX_PATH];
    const DWORD n = GetModuleFileNameA(nullptr, b, MAX_PATH);
    if (!n || n >= MAX_PATH) return ".";
    std::string p(b, n);
    const size_t s = p.find_last_of("\\/");
    return s == std::string::npos ? "." : p.substr(0, s);
}

void section_actions(gfx::Overlay& ov) {
    State& st = state();
    const float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("Screenshot", ImVec2(w, 0)) && ov.context().renderer) {
        CreateDirectoryA("shots_manual", nullptr);
        char path[64];
        std::snprintf(path, sizeof path, "shots_manual\\dev_%04d.png", ++st.shots);
        ov.context().renderer->request_screenshot(path);
        NXLOG_I(kTag, "screenshot -> %s (the panel is in it)", path);
    }
    ImGui::SameLine();
    if (ImGui::Button("Trace frame", ImVec2(w, 0))) {
        nvn::backend_trace_next_frame();
        NXLOG_I(kTag, "tracing the next frame (render targets -> trace_t<id>_<fmt>.png)");
    }
    if (ImGui::Button("Log marker", ImVec2(w, 0))) NXLOG_I(kTag, "mark: %d", ++st.marks);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Writes \"mark: <n>\" into the log (next: %d)", st.marks + 1);
    ImGui::SameLine();
    if (ImGui::Button("Dump threads", ImVec2(w, 0))) {
        const std::string req = exe_dir() + "\\dump_threads." + std::to_string(GetCurrentProcessId());
        if (FILE* f = std::fopen(req.c_str(), "wb")) {
            std::fclose(f);
            NXLOG_I(kTag, "thread dump requested (%s; the watchdog writes it)", req.c_str());
        } else {
            NXLOG_W(kTag, "cannot create %s", req.c_str());
        }
    }
    std::vector<std::pair<std::string, std::function<void()>>> acts;
    {
        std::lock_guard<std::mutex> lk(hooks().mu);
        acts = hooks().actions;
    }
    for (size_t i = 0; i < acts.size(); ++i) {
        if (i % 2) ImGui::SameLine();
        if (ImGui::Button(acts[i].first.c_str(), ImVec2(w, 0)) && acts[i].second) {
            NXLOG_I(kTag, "action: %s", acts[i].first.c_str());
            acts[i].second();
        }
    }
}

void section_status(UiHost& host, gfx::Overlay& ov) {
    const LiveStatus live = host.status();
    ImGui::Text("%.1f fps  %s  %dx%d", live.fps, live.present_mode, live.width, live.height);
    ImGui::TextDisabled("mouse %s, pads %d", live.mouse_captured ? "captured" : "free", live.pads);
    const game::Info& info = game::info();
    ImGui::TextWrapped("%s %s", info.product && *info.product ? info.product : (info.title ? info.title : "nxrt"), info.version ? info.version : "");
#ifdef NXRT_BUILD_COMMIT
    ImGui::TextDisabled("runtime %s, built %s %s", NXRT_BUILD_COMMIT, __DATE__, __TIME__);
#else
    ImGui::TextDisabled("built %s %s", __DATE__, __TIME__);
#endif
    std::function<std::string()> gs;
    {
        std::lock_guard<std::mutex> lk(hooks().mu);
        gs = hooks().status;
    }
    if (gs) {
        const std::string lines = gs();
        if (!lines.empty()) ImGui::TextWrapped("%s", lines.c_str());
    }
    if (ImGui::TreeNode("Changed from defaults")) {
        const Settings cur = host.settings(), fac = host.factory();
        int n = 0, shown = 0;
        const SettingRow* rows = setting_rows(&n);
        for (int i = 0; i < n; ++i)
            if (rows[i].get(cur) != rows[i].get(fac)) {
                ImGui::BulletText("%s: %s", rows[i].id, rows[i].name(cur, rows[i].get(cur), false).c_str());
                ++shown;
            }
        const GamePlay* gp = game_play();
        for (int i = 0; i < game_option_count(gp); ++i) {
            const GameOption& o = *game_option(gp, i);
            const int v = game_option_index(o);
            if (v != 0) {
                ImGui::BulletText("[%s] %s = %s", o.section, o.key, o.values[v]);
                ++shown;
            }
        }
        for (const auto& k : config_debug_keys()) {
            std::string v;
            const char* src = "default";
            if (config_peek(k.first.c_str(), k.second.c_str(), &v, &src)) {   // set (and read in debug mode): not a read itself
                ImGui::BulletText("[%s] %s = %s (%s)", k.first.c_str(), k.second.c_str(), v.c_str(), src);
                ++shown;
            }
        }
        if (!shown) ImGui::TextDisabled("nothing");
        ImGui::TreePop();
    }
    ov.draw_status_info();
}

}  // namespace

void draw_dev_panel(UiHost& host, gfx::Overlay& ov) {
    if (ImGui::CollapsingHeader("Quick settings", ImGuiTreeNodeFlags_DefaultOpen)) section_quick(host);
    if (ImGui::CollapsingHeader("Actions", ImGuiTreeNodeFlags_DefaultOpen)) section_actions(ov);
    if (ImGui::CollapsingHeader("Debug keys")) section_debug_keys();
    if (ImGui::CollapsingHeader("Status", ImGuiTreeNodeFlags_DefaultOpen)) section_status(host, ov);
}

void dev_panel_ab_flip(UiHost& host) {
    State& st = state();
    const GamePlay* gp = game_play();
    Pin p;
    bool save;
    {
        std::lock_guard<std::mutex> lk(st.mu);
        p = st.pin;
        save = st.save;
    }
    if (p.kind == PinKind::None) {
        NXLOG_I(kTag, "ab: nothing pinned (pin a row in the dev panel's Quick settings)");
        return;
    }
    const int cur = pin_value(host, p, gp);
    const int count = pin_count(host, p, gp);
    if (count <= 1) return;
    int next;
    if (cur != p.a) {
        p.b = cur;     // the value set by hand since the pin is the B side
        next = p.a;
    } else {
        next = p.b >= 0 && p.b != p.a ? p.b : (p.a + 1) % count;
    }
    if (p.kind == PinKind::Base) {
        int n = 0;
        const SettingRow* rows = setting_rows(&n);
        apply_base(host, rows[p.index], next, save);
    } else if (const GameOption* o = game_option(gp, p.index)) {
        apply_game(gp, *o, next, save);
    }
    {
        std::lock_guard<std::mutex> lk(st.mu);
        if (st.pin.kind == p.kind && st.pin.index == p.index) st.pin.b = p.b;
    }
    NXLOG_I(kTag, "ab: %s -> %s", pin_name(p, gp).c_str(), pin_value_name(host, p, gp, next).c_str());
}

void dev_panel_add_action(const std::string& label, std::function<void()> fn) {
    std::lock_guard<std::mutex> lk(hooks().mu);
    for (auto& a : hooks().actions)
        if (a.first == label) {
            a.second = std::move(fn);
            return;
        }
    hooks().actions.emplace_back(label, std::move(fn));
}

void dev_panel_set_status(std::function<std::string()> fn) {
    std::lock_guard<std::mutex> lk(hooks().mu);
    hooks().status = std::move(fn);
}

}  // namespace nxrt::play
