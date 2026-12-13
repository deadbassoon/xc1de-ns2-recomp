// SPDX-License-Identifier: GPL-3.0-or-later
// The base settings rows shared by the F1 page and the dev panel (play_rows.h). The texts are the F1 cards' own, moved here unchanged.
#include "play_rows.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "nxrt/config.h"
#include "play_game.h"

namespace nxrt::play {

namespace {

constexpr int kFpsChoices[] = {-1, 0, 30, 60, 72, 90, 120, 144, 165, 240, 360};
constexpr int kFpsChoiceCount = static_cast<int>(sizeof kFpsChoices / sizeof kFpsChoices[0]);

// The upscaler's mode (kRenderQuality in play_types.h, same order): the share of the output the 3D scene renders at, named the way the
// chosen upscaler names it - DLSS's top step is DLAA, FSR's and TAAU's is native AA, and without an upscaler the steps are plain shares.
constexpr const char* kModeDlssZh[] = {"DLAA (100%)", "质量 (67%)", "平衡 (58%)", "性能 (50%)", "超级性能 (33%)", "主机原版 (动态 720p)"};
constexpr const char* kModeDlssEn[] = {"DLAA (100%)", "Quality (67%)", "Balanced (58%)", "Performance (50%)", "Ultra Performance (33%)",
                                       "Console (dynamic 720p)"};
constexpr const char* kModeTemporalZh[] = {"原生抗锯齿 (100%)", "质量 (67%)", "平衡 (58%)", "性能 (50%)", "超级性能 (33%)", "主机原版 (动态 720p)"};
constexpr const char* kModeTemporalEn[] = {"Native AA (100%)", "Quality (67%)", "Balanced (58%)", "Performance (50%)", "Ultra Performance (33%)",
                                           "Console (dynamic 720p)"};
constexpr const char* kModeOffZh[] = {"原生 (100%)", "67%", "58%", "50%", "33%", "主机原版 (动态 720p)"};
constexpr const char* kModeOffEn[] = {"Native (100%)", "67%", "58%", "50%", "33%", "Console (dynamic 720p)"};
constexpr int kGameResCount = static_cast<int>(sizeof kModeDlssZh / sizeof kModeDlssZh[0]);
static_assert(kGameResCount == kRenderQualityCount, "one label per render quality");

constexpr const char* kGame3dUpZh[] = {
    "DLSS (NVIDIA)",
    "FSR 3.1.6 (推荐 60fps)",
    "FSR 4.1.2 (ML 高画质)",
    "FSR 2.3.4 (经典版)",
    "TAAU (内置时序)",
    "关闭 (不使用 DLSS / FSR)",
};
constexpr const char* kGame3dUpEn[] = {
    "DLSS (NVIDIA)",
    "FSR 3.1.6 (Rec. 60fps)",
    "FSR 4.1.2 (ML High)",
    "FSR 2.3.4 (Classic)",
    "TAAU (Built-in)",
    "Off (no DLSS / FSR)",
};
constexpr int kGame3dUpCount = static_cast<int>(sizeof kGame3dUpZh / sizeof kGame3dUpZh[0]);

std::string on_off(const Settings&, int i, bool zh) { return i ? (zh ? "开启" : "On") : (zh ? "关闭" : "Off"); }
int two(const Settings&) { return 2; }

// vsync
int vsync_get(const Settings& s) { return s.display.vsync ? 1 : 0; }
void vsync_set(Settings& s, int i) { s.display.vsync = i != 0; }

// fps_cap: the F1 card's labels (fps_label_text)
int fps_count(const Settings&) { return kFpsChoiceCount; }
std::string fps_name(const Settings&, int i, bool zh) {
    const int fps = kFpsChoices[std::clamp(i, 0, kFpsChoiceCount - 1)];
    if (fps < 0) return zh ? "跟随显示器刷新率" : "Refresh rate";
    if (fps == 0) return zh ? "无限制" : "Unlimited";
    char b[48];
    std::snprintf(b, sizeof b, "%d fps", fps);
    return b;
}
int fps_get(const Settings& s) {
    int idx = 0;
    for (int i = 0; i < kFpsChoiceCount; ++i)
        if (kFpsChoices[i] == s.display.fps_cap) idx = i;
    return idx;
}
void fps_set(Settings& s, int i) { s.display.fps_cap = kFpsChoices[std::clamp(i, 0, kFpsChoiceCount - 1)]; }

// dlss_up
int up_count(const Settings&) { return kGame3dUpCount; }
std::string up_name(const Settings&, int i, bool zh) { return (zh ? kGame3dUpZh : kGame3dUpEn)[std::clamp(i, 0, kGame3dUpCount - 1)]; }
int up_get(const Settings& s) { return game3d_up_index(s.game3d); }
void up_set(Settings& s, int i) { set_game3d_up_index(s.game3d, i); }

// game_res: named after the upscaler
int res_count(const Settings&) { return kGameResCount; }
std::string res_name(const Settings& s, int i, bool zh) {
    const bool is_dlss = s.game3d.upscaler == "dlss", is_off = s.game3d.upscaler == "bilinear";
    const char* const* names = is_dlss ? (zh ? kModeDlssZh : kModeDlssEn) : is_off ? (zh ? kModeOffZh : kModeOffEn)
                                                                                   : (zh ? kModeTemporalZh : kModeTemporalEn);
    return names[std::clamp(i, 0, kGameResCount - 1)];
}
const char* res_label(const Settings& s, bool zh) {
    const bool is_dlss = s.game3d.upscaler == "dlss", is_off = s.game3d.upscaler == "bilinear";
    if (zh) return is_dlss ? "DLSS 模式" : is_off ? "渲染分辨率" : "超分模式";
    return is_dlss ? "DLSS mode" : is_off ? "Render resolution" : "Upscaler mode";
}
int res_get(const Settings& s) { return std::clamp(s.game3d.res_preset, 0, kGameResCount - 1); }
void res_set(Settings& s, int i) { s.game3d.res_preset = std::clamp(i, 0, kGameResCount - 1); }

const SettingRow kRows[] = {
    {"vsync", "垂直同步 (VSync)", "VSync",
     "开启（推荐）：使用 FIFO 呈现模式，消除画面撕裂并防止 AMD 显卡交换链竞态。关闭：使用 Immediate 模式以获得最低延迟。",
     "On (recommended on AMD): FIFO presentation prevents tearing and swapchain races. Off: lowest latency.",
     true, false, false, two, on_off, nullptr, vsync_get, vsync_set},
    {"fps_cap", "帧率上限", "Frame limit",
     "限制游戏运行帧率。注：在 60Hz 启动下最高封顶 60 fps（保证游戏速度正常），向下限帧（如 30 fps）实时生效。",
     "Caps frame rate. Note: capped at launch rate (60 fps) to preserve real-time game speed; lower caps apply live.",
     false, false, false, fps_count, fps_name, nullptr, fps_get, fps_set},
    {"dlss_up", "超分器", "Upscaler",
     "3D 画面使用的超分 / 抗锯齿技术，点「应用并保存」后实时切换并写入 nxrt.ini。「关闭」不使用 DLSS 或 FSR。",
     "The upscaling / anti-aliasing the 3D picture uses. Switches live when applied and is saved to nxrt.ini. Off uses "
     "neither DLSS nor FSR.",
     false, false, true, up_count, up_name, nullptr, up_get, up_set},
    {"game_res", "超分模式", "Upscaler mode",
     "3D 场景按输出分辨率的百分比渲染，再放大到输出；百分比越低越快、越模糊。分辨率固定，不会动态下降。「主机原版」= 游戏自己的动态 720p。重启后生效。",
     "The 3D scene renders at this share of the output and is brought up to it: lower is faster and softer. The resolution "
     "stays fixed (no dynamic drops). Console = the game's own dynamic 720p. Takes effect after a restart.",
     false, true, false, res_count, res_name, res_label, res_get, res_set},
};
constexpr int kRowCount = static_cast<int>(sizeof kRows / sizeof kRows[0]);

}  // namespace

const SettingRow* setting_rows(int* count) {
    if (count) *count = kRowCount;
    return kRows;
}

const SettingRow& setting_row(const char* id) {
    for (const SettingRow& r : kRows)
        if (!std::strcmp(r.id, id)) return r;
    return kRows[0];
}

void note_unsaved(UnsavedRows& u, const Settings& before, const Settings& after) {
    for (const SettingRow& r : kRows) {
        const int v = r.get(after);
        if (r.get(before) == v) continue;
        auto it = std::find_if(u.begin(), u.end(), [&](const auto& e) { return e.first == &r; });
        if (it != u.end()) it->second = v;
        else u.emplace_back(&r, v);
    }
}

Settings for_save(const Settings& s, const Settings& saved, UnsavedRows& u) {
    Settings out = s;
    for (auto it = u.begin(); it != u.end();) {
        const SettingRow& r = *it->first;
        if (r.get(s) == it->second) {
            r.set(out, r.get(saved));
            ++it;
        } else {
            it = u.erase(it);
        }
    }
    return out;
}

const char* row_label(const SettingRow& r, const Settings& s, bool zh) { return r.label ? r.label(s, zh) : (zh ? r.label_zh : r.label_en); }

int game3d_up_index(const Game3dSettings& g) {
    if (g.upscaler == "dlss") return 0;
    if (g.upscaler == "taau") return 4;
    if (g.upscaler == "bilinear") return 5;
    if (!g.fsr_version.empty() && g.fsr_version[0] == '4') return 2;
    if (!g.fsr_version.empty() && g.fsr_version[0] == '2') return 3;
    return 1;
}

void set_game3d_up_index(Game3dSettings& g, int idx) {
    switch (idx) {
        case 0: g.upscaler = "dlss"; break;
        case 1: g.upscaler = "fsr3"; g.fsr_version = "3.1"; break;
        case 2: g.upscaler = "fsr3"; g.fsr_version = "4.1"; break;
        case 3: g.upscaler = "fsr3"; g.fsr_version = "2.3"; break;
        case 4: g.upscaler = "taau"; break;
        default: g.upscaler = "bilinear"; break;
    }
}

}  // namespace nxrt::play
