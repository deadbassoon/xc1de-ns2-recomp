// SPDX-License-Identifier: GPL-3.0-or-later
// A game's own Graphics options on the F1 page (GamePlay::graphics_options, src/gfx/play/play_ui.cpp): the choice read back from the
// ini, and "Apply & Save" writing only the changed ones to the ini file and handing them to the game.
#include "test_framework.h"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "nxrt/config.h"
#include "play/play_game.h"

NXTEST_GROUP(play_game_options)

namespace {

namespace play = nxrt::play;

const char* const kScale[] = {"1", "2", "4"};
const char* const kScaleNames[] = {"Console", "2x", "4x"};
const char* const kToggle[] = {"console", "off"};
const char* const kToggleNames[] = {"Console", "Off"};
const char* const kOnOff[] = {"on", "off"};
const char* const kOnOffNames[] = {"On", "Off"};

const play::GameOption kOptions[] = {
    {"t_scale", "gfx", "shadow_scale", "", "Shadow", "", "", kScale, kScaleNames, kScaleNames, 3, true},
    {"t_bloom", "test", "bloom", "", "Bloom", "", "", kToggle, kToggleNames, kToggleNames, 2, true},
    {"t_flag", "test", "flag", "", "Flag", "", "", kOnOff, kOnOffNames, kOnOffNames, 2, false},
};

std::vector<std::string> g_saved;   // option_saved calls, "key=value"
void on_saved(const play::GameOption& o, const char* value) { g_saved.push_back(std::string(o.key) + "=" + value); }

play::GamePlay table() {
    play::GamePlay gp;
    gp.graphics_options = kOptions;
    gp.graphics_option_count = 3;
    gp.option_saved = &on_saved;
    return gp;
}

std::string read_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

struct ConfigGuard {
    ~ConfigGuard() { nxrt::config_clear(); }
};

}  // namespace

NXTEST(stored_choice_is_read_back) {
    ConfigGuard cg;
    nxrt::config_clear();
    CHECK_EQ(play::game_option_index(kOptions[0]), 0);   // nothing stored: values[0], the game's own state
    nxrt::config_set("gfx", "shadow_scale", "4");
    CHECK_EQ(play::game_option_index(kOptions[0]), 2);
    nxrt::config_set("gfx", "shadow_scale", "3");         // not offered: shown as the game's own
    CHECK_EQ(play::game_option_index(kOptions[0]), 0);
    CHECK_EQ(play::game_option_saved_index(kOptions[0]), -1);   // the page's saved choice: never equal to a pick
    nxrt::config_set("gfx", "shadow_scale", "2");
    CHECK_EQ(play::game_option_saved_index(kOptions[0]), 1);
    nxrt::config_set("test", "bloom", " OFF ");
    CHECK_EQ(play::game_option_index(kOptions[1]), 1);
    nxrt::config_set("test", "flag", "0");                // the ini reader's other spellings of off and on
    CHECK_EQ(play::game_option_index(kOptions[2]), 1);
    nxrt::config_set("test", "flag", "Yes");
    CHECK_EQ(play::game_option_index(kOptions[2]), 0);
}

NXTEST(apply_writes_only_changed_options) {
    ConfigGuard cg;
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() /
                         ("nxrt_play_game_options_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    const fs::path ini = dir / "nxrt.ini";
    {
        std::ofstream out(ini, std::ios::binary);
        out << "; the player's file\n[test]\nbloom = console\n";
    }
    REQUIRE(nxrt::config_load_file(ini.string().c_str()));
    g_saved.clear();
    const play::GamePlay gp = table();
    std::vector<int> saved{0, 0, 0}, shown{2, 0, 1};     // shadow 4x and flag off picked; bloom left as it was
    std::vector<bool> touched{true, false, true};
    std::string err;
    CHECK(play::save_game_options(gp, shown, saved, touched, &err));
    CHECK(err.empty());
    CHECK(saved == shown);
    CHECK(touched == std::vector<bool>({false, false, false}));
    REQUIRE(g_saved.size() == 2);
    CHECK(g_saved[0] == "shadow_scale=4");
    CHECK(g_saved[1] == "flag=off");
    CHECK(nxrt::config_get_str("gfx", "shadow_scale") == "4");   // later reads see it
    const std::string text = read_file(ini);
    CHECK_MSG(text.find("; the player's file") != std::string::npos, text);
    CHECK_MSG(text.find("bloom = console") != std::string::npos, text);
    CHECK_MSG(text.find("shadow_scale = 4") != std::string::npos, text);
    CHECK_MSG(text.find("flag = off") != std::string::npos, text);

    // A stored value no row offers (shadow_scale = 2.5, shown as row 0, saved as -1) survives a save of another change: its row is untouched.
    nxrt::config_set("gfx", "shadow_scale", "2.5");
    g_saved.clear();
    std::vector<int> saved2{play::game_option_saved_index(kOptions[0]), 0, 0}, shown2{0, 1, 0};
    std::vector<bool> touched2{false, true, false};       // only bloom picked
    CHECK(play::save_game_options(gp, shown2, saved2, touched2, &err));
    REQUIRE(g_saved.size() == 1);
    CHECK(g_saved[0] == "bloom=off");
    CHECK(nxrt::config_get_str("gfx", "shadow_scale") == "2.5");
    CHECK_EQ(saved2[0], -1);
    // Picking the first row (Console) for it writes it, which a saved 0 would not; so does Defaults (every row touched).
    touched2[0] = true;
    CHECK(play::save_game_options(gp, shown2, saved2, touched2, &err));
    REQUIRE(g_saved.size() == 2);
    CHECK(g_saved[1] == "shadow_scale=1");
    CHECK(nxrt::config_get_str("gfx", "shadow_scale") == "1");
    nxrt::config_set("gfx", "shadow_scale", "4");

    // Nothing changed since: nothing is written and the game is not called, touched or not.
    g_saved.clear();
    CHECK(play::save_game_options(gp, shown, saved, touched, &err));
    std::vector<bool> all{true, true, true};
    CHECK(play::save_game_options(gp, shown, saved, all, &err));
    CHECK(g_saved.empty());

    // A list that does not match the table is left alone.
    std::vector<int> short_shown{1}, short_saved{0};
    std::vector<bool> short_touched{true};
    CHECK(play::save_game_options(gp, short_shown, short_saved, short_touched, &err));
    CHECK(g_saved.empty());
    CHECK_EQ(short_saved[0], 0);

    std::error_code ec;
    fs::remove_all(dir, ec);
}
