// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/GameLaunchProfile.hpp"

#include <cassert>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

static std::string readFile(const std::string& path) {
    std::ifstream input(path);
    assert(input);
    return std::string((std::istreambuf_iterator<char>(input)),
                       std::istreambuf_iterator<char>());
}

static int countKey(const std::string& profile, const std::string& key) {
    std::istringstream input(profile);
    std::string line;
    int count = 0;
    while (std::getline(input, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos) continue;
        if (line.substr(0, equal).find_first_not_of(" \t") ==
            std::string::npos)
            continue;
        const auto start = line.find_first_not_of(" \t");
        const auto end = line.find_last_not_of(" \t", equal - 1);
        if (line.substr(start, end - start + 1) == key) ++count;
    }
    return count;
}

static bool hasLine(const std::string& profile, const std::string& line) {
    std::istringstream input(profile);
    std::string candidate;
    while (std::getline(input, candidate))
        if (candidate == line) return true;
    return false;
}

int main(int argc, char** argv) {
    assert(argc == 2);
    const std::string base = readFile(argv[1]);
    KiddosGames::ProgressLaunch resume;
    resume.autoLoad = true;
    resume.autoSave = true;
    resume.savestateDirectory = "/tmp/game states";
    resume.sortSavestates = true;
    KiddosGames::AssistanceLaunch assistance;
    assistance.compatible = true;
    assistance.applyAfterLoad = true;
    assistance.databasePath = "/tmp/game assistance";

    const auto active = KiddosGames::buildRuntimeProfileConfig(
        base, resume, assistance);
    const std::vector<std::string> managedKeys = {
        "savestate_auto_load", "savestate_auto_save",
        "savestate_auto_index", "savestate_directory",
        "sort_savestates_enable", "block_sram_overwrite",
        "cheat_database_path", "apply_cheats_after_load"
    };
    for (const auto& key : managedKeys)
        assert(countKey(active, key) == 1);
    assert(hasLine(active, "savestate_auto_load = \"true\""));
    assert(hasLine(active, "savestate_auto_save = \"true\""));
    assert(hasLine(active, "savestate_directory = \"/tmp/game states\""));
    assert(hasLine(active, "sort_savestates_enable = \"true\""));
    assert(hasLine(active, "savestate_auto_index = \"false\""));
    assert(hasLine(active,
        "cheat_database_path = \"/tmp/game assistance\""));
    assert(hasLine(active, "apply_cheats_after_load = \"true\""));
    assert(active.find("/storage/.config/kiddos/disabled-cheats") ==
           std::string::npos);
    assert(hasLine(active, "input_menu_toggle = \"nul\""));
    assert(hasLine(active, "video_fullscreen_y = \"720\""));

    KiddosGames::ProgressLaunch fresh;
    fresh.autoLoad = false;
    fresh.autoSave = false;
    KiddosGames::AssistanceLaunch disabled;
    const auto inactive = KiddosGames::buildRuntimeProfileConfig(
        base, fresh, disabled);
    for (const auto& key : managedKeys)
        assert(countKey(inactive, key) == 1);
    assert(hasLine(inactive, "savestate_auto_load = \"false\""));
    assert(hasLine(inactive, "savestate_auto_save = \"false\""));
    assert(hasLine(inactive, "savestate_directory = \"\""));
    assert(hasLine(inactive, "sort_savestates_enable = \"false\""));
    assert(hasLine(inactive, "savestate_auto_index = \"false\""));
    assert(hasLine(inactive,
        "cheat_database_path = \"/storage/.config/kiddos/disabled-cheats\""));
    assert(hasLine(inactive, "apply_cheats_after_load = \"false\""));
    return 0;
}
