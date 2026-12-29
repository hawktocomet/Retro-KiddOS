// SPDX-License-Identifier: GPL-3.0-or-later
#include "../services/GameLaunchProfile.hpp"
#include <cassert>
#include <string>

int main() {
    using namespace KiddosGames;
    assert(!blockSramOverwriteForGame("snes", "/storage/roms/snes/Kirby's Dream Land 3.sfc"));
    assert(!blockSramOverwriteForGame("snes", "KIRBYS DREAM LAND 3 (USA) [!].zip"));
    assert(!blockSramOverwriteForGame("snes", "Kirby’s Dream Land 3.sfc"));
    assert(blockSramOverwriteForGame("snes", "Kirby's Dream Land 2.sfc"));
    assert(blockSramOverwriteForGame("snes", "Super Mario World.sfc"));
    assert(blockSramOverwriteForGame("gba", "Kirby's Dream Land 3.gba"));

    ProgressLaunch resume;
    resume.autoLoad = true;
    resume.autoSave = true;
    const std::string base = "block_sram_overwrite = \"true\"\n";
    const auto kirby = buildRuntimeProfileConfig(
        base, resume, nullptr, {}, {}, "/storage/joypads", nullptr,
        blockSramOverwriteForGame("snes", "Kirby's Dream Land 3.sfc"));
    assert(kirby.find("block_sram_overwrite = \"false\"\n") != std::string::npos);
    assert(kirby.find("block_sram_overwrite = \"true\"\n") == std::string::npos);
    assert(kirby.find("savestate_auto_load = \"true\"\n") != std::string::npos);
    assert(kirby.find("savestate_auto_save = \"true\"\n") != std::string::npos);
    const auto normal = buildRuntimeProfileConfig(
        "block_sram_overwrite = \"false\"\n", resume);
    assert(normal.find("block_sram_overwrite = \"true\"\n") != std::string::npos);
    assert(normal.find("block_sram_overwrite = \"false\"\n") == std::string::npos);
}
