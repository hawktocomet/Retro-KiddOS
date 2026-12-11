// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/GameAssistanceStore.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <unistd.h>

int main(int argc, char** argv) {
    assert(argc == 2 || argc == 3);
    const auto source = std::filesystem::path(argv[1]);
    const auto root = std::filesystem::temp_directory_path() /
        ("kiddos-game-assistance-test-" +
         std::to_string(static_cast<long long>(getpid())));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "roms" / "gb");
    std::filesystem::create_directories(root / "roms" / "gbc");
    std::filesystem::create_directories(root / "data");

    const auto sample = root / "roms" / "gb" / "Fixture.gb";
    {
        std::ofstream output(sample, std::ios::binary);
        output << "abc";
    }
    assert(KiddosGames::GameAssistanceStore::md5File(sample) ==
           "900150983cd24fb0d6963f7d28e17f72");

    std::vector<KiddosGames::CheatOption> cheats;
    const auto fixtureCht = root / "data" / "Fixture.cht";
    {
        std::ofstream output(fixtureCht);
        output << "cheats = 4\n\n"
               << "cheat0_desc = \"Infinite health\"\n"
               << "cheat0_code = \"0100AA\"\n"
               << "cheat0_enable = false\n\n"
               << "cheat1_desc = \"Open bonus &amp; practice modes\"\n"
               << "cheat1_code = \"0100BB\"\n"
               << "cheat1_enable = false\n\n"
               << "cheat2_desc = \"Unlimited continues\"\n"
               << "cheat2_code = \"0100CC\"\n"
               << "cheat2_enable = false\n\n"
               << "cheat3_desc = \"Empty source record\"\n"
               << "cheat3_code = \"\"\n";
    }
    assert(KiddosGames::GameAssistanceStore::parseCheatFile(fixtureCht, cheats));
    assert(cheats.size() == 3);
    assert(cheats[1].description == "Open bonus & practice modes");
    assert(cheats[0].recommended && !cheats[1].recommended &&
           cheats[2].recommended);

    std::vector<KiddosGames::CheatOption> officialCheats;
    assert(KiddosGames::GameAssistanceStore::parseCheatFile(
        source / "Nintendo - Game Boy/Captain America and the Avengers (USA).cht",
        officialCheats));
    assert(officialCheats.size() == 40);
    const auto officialRecommended = std::find_if(
        officialCheats.begin(), officialCheats.end(),
        [](const KiddosGames::CheatOption& cheat) {
            return cheat.description == "Infinite energy";
        });
    assert(officialRecommended != officialCheats.end() &&
           officialRecommended->recommended);

    std::vector<KiddosGames::CheatOption> bubbleBobbleCheats;
    assert(KiddosGames::GameAssistanceStore::parseCheatFile(
        source / "Nintendo - Game Boy/Bubble Bobble (USA, Europe).cht",
        bubbleBobbleCheats));
    assert(bubbleBobbleCheats.size() == 31);
    const auto infiniteLives = std::find_if(
        bubbleBobbleCheats.begin(), bubbleBobbleCheats.end(),
        [](const KiddosGames::CheatOption& cheat) {
            return cheat.description == "Infinite lives";
        });
    assert(infiniteLives != bubbleBobbleCheats.end());

    const std::vector<std::filesystem::path> bundledCheats = {
        "Nintendo - Game Boy/Bubble Bobble (USA, Europe).cht",
        "Nintendo - Game Boy/Captain America and the Avengers (USA).cht",
        "Nintendo - Game Boy/Choplifter II - Rescue _ Survive (USA).cht",
        "Nintendo - Game Boy/Kirby's Dream Land (USA, Europe).cht",
        "Nintendo - Game Boy/Teenage Mutant Ninja Turtles - Fall of the Foot Clan (USA).cht",
        "Nintendo - Game Boy Color/Game _ Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible).cht",
        "Nintendo - Game Boy Color/Microsoft - The 6 in 1 Puzzle Collection Entertainment Pack (USA).cht"
    };
    for (const auto& relative : bundledCheats) {
        std::vector<KiddosGames::CheatOption> parsed;
        assert(KiddosGames::GameAssistanceStore::parseCheatFile(
            source / relative, parsed));
        assert(!parsed.empty());
    }

    // These two exact-revision games are the GB/GBC acceptance anchors from
    // Blue's 50-game library. Keep the title and upstream code paired with the
    // pinned source data so the physical test instructions cannot drift.
    std::vector<KiddosGames::CheatOption> kirbyCheats;
    assert(KiddosGames::GameAssistanceStore::parseCheatFile(
        source / "Nintendo - Game Boy/Kirby's Dream Land (USA, Europe).cht",
        kirbyCheats));
    const auto kirbyInfiniteLives = std::find_if(
        kirbyCheats.begin(), kirbyCheats.end(),
        [](const KiddosGames::CheatOption& cheat) {
            return cheat.description == "Infinite lives";
        });
    assert(kirbyInfiniteLives != kirbyCheats.end());
    assert(kirbyInfiniteLives->code == "FA6-DBB-4C1");
    assert(kirbyInfiniteLives->recommended);

    std::vector<KiddosGames::CheatOption> gameWatchCheats;
    assert(KiddosGames::GameAssistanceStore::parseCheatFile(
        source / "Nintendo - Game Boy Color/Game _ Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible).cht",
        gameWatchCheats));
    const auto gameWatchLives = std::find_if(
        gameWatchCheats.begin(), gameWatchCheats.end(),
        [](const KiddosGames::CheatOption& cheat) {
            return cheat.description == "Unlimited Lives/Misses";
        });
    assert(gameWatchLives != gameWatchCheats.end());
    assert(gameWatchLives->code == "010082C1");
    assert(gameWatchLives->recommended);

    if (argc == 3) {
        const std::filesystem::path actualRom(argv[2]);
        const KiddosGames::GameAssistanceStore actualStore(
            root / "actual-config", source, actualRom.parent_path().parent_path());
        KiddosGames::AssistanceGame actualGame;
        assert(actualStore.gameForRom(actualRom, actualGame));
        assert(actualGame.title == "Bubble Bobble (USA, Europe)");
        assert(actualGame.md5 == "11c49d405eef2174d9c14682204bb458");
        assert(actualGame.platform == "gb");
        assert(actualGame.coreLibrary == "Gambatte");
        assert(actualGame.cheats.size() == 31);
    }

    const std::string fixtureMd5 =
        "900150983cd24fb0d6963f7d28e17f72";
    KiddosGames::GameAssistanceStore store(
        root / "config", root / "data", root / "roms",
        {{"Fixture Game (USA)", "gb", fixtureMd5, "Gambatte",
          "gambatte_libretro.so", "Fixture.cht"}});
    assert(!store.easyMode());
    KiddosGames::AssistanceGame fixture;
    assert(store.gameForRom(sample, fixture));
    assert(fixture.title == "Fixture Game (USA)");
    assert(fixture.cheats.size() == 3);
    assert(fixture.enabled);
    assert(store.cheatsForRom(sample,
        KiddosGames::AssistanceFilter::Recommended).size() == 2);
    assert(store.cheatsForRom(sample,
        KiddosGames::AssistanceFilter::Enabled).empty());

    const std::string enabledId = fixture.cheats[0].id;
    assert(store.setCheatEnabled(sample, enabledId, true));
    assert(store.cheatsForRom(sample,
        KiddosGames::AssistanceFilter::Enabled).size() == 1);
    assert(store.toggleEasyMode());
    assert(store.easyMode());
    const auto launch = store.prepareLaunch(
        sample, "/usr/lib/libretro/gambatte_libretro.so");
    assert(launch.compatible && launch.applyAfterLoad);

    std::filesystem::path generatedCheat;
    for (const auto& item : std::filesystem::recursive_directory_iterator(
             root / "config" / "autoload"))
        if (item.is_regular_file() && item.path().extension() == ".cht")
            generatedCheat = item.path();
    assert(!generatedCheat.empty());
    assert(generatedCheat == launch.databasePath / "Gambatte" / "Fixture.cht");
    std::ifstream generated(generatedCheat);
    const std::string generatedText(
        (std::istreambuf_iterator<char>(generated)),
        std::istreambuf_iterator<char>());
    assert(generatedText.find("cheat0_enable = true") != std::string::npos);
    assert(generatedText.find("cheat1_enable = false") != std::string::npos);
    assert(generatedText.find("bonus & practice") != std::string::npos);

    assert(store.setEasyMode(false));
    assert(!store.easyMode());
    const auto disabledLaunch = store.prepareLaunch(
        sample, "/usr/lib/libretro/gambatte_libretro.so");
    assert(disabledLaunch.compatible && !disabledLaunch.applyAfterLoad);
    assert(store.cheatsForRom(sample,
        KiddosGames::AssistanceFilter::Enabled).size() == 1);
    std::ifstream disabledGenerated(generatedCheat);
    const std::string disabledText(
        (std::istreambuf_iterator<char>(disabledGenerated)),
        std::istreambuf_iterator<char>());
    assert(disabledText.find("cheat0_enable = false") != std::string::npos);
    assert(disabledText.find("cheat1_enable = false") != std::string::npos);
    assert(!store.prepareLaunch(sample,
        "/usr/lib/libretro/mgba_libretro.so").compatible);

    // The three persisted gates are independent. Turning one off must leave
    // the other two settings intact.
    assert(store.setEasyMode(true));
    assert(store.setGameEnabled(sample, true));
    assert(store.setCheatEnabled(sample, enabledId, true));
    assert(store.setGameEnabled(sample, false));
    assert(store.easyMode());
    KiddosGames::AssistanceGame independentState;
    assert(store.gameForRom(sample, independentState));
    assert(!independentState.enabled && independentState.cheats[0].enabled);
    assert(store.setEasyMode(false));
    assert(!store.easyMode());
    assert(store.gameForRom(sample, independentState));
    assert(!independentState.enabled && independentState.cheats[0].enabled);
    assert(store.setGameEnabled(sample, true));
    assert(!store.easyMode());
    assert(store.gameForRom(sample, independentState));
    assert(independentState.enabled && independentState.cheats[0].enabled);
    assert(store.setCheatEnabled(sample, enabledId, false));
    assert(!store.easyMode());
    assert(store.gameForRom(sample, independentState));
    assert(independentState.enabled && !independentState.cheats[0].enabled);

    // Exercise every Master/Game/Cheat On/Off combination and reconstruct the
    // store between saving and launching to model application restart/reboot.
    for (unsigned combination = 0; combination < 8; ++combination) {
        const bool masterOn = (combination & 1U) != 0;
        const bool gameOn = (combination & 2U) != 0;
        const bool cheatOn = (combination & 4U) != 0;
        assert(store.setEasyMode(masterOn));
        assert(store.setGameEnabled(sample, gameOn));
        assert(store.setCheatEnabled(sample, enabledId, cheatOn));

        KiddosGames::GameAssistanceStore restartedStore(
            root / "config", root / "data", root / "roms",
            {{"Fixture Game (USA)", "gb", fixtureMd5, "Gambatte",
              "gambatte_libretro.so", "Fixture.cht"}});
        assert(restartedStore.easyMode() == masterOn);
        KiddosGames::AssistanceGame restartedGame;
        assert(restartedStore.gameForRom(sample, restartedGame));
        assert(restartedGame.enabled == gameOn);
        const auto selectedCheat = std::find_if(
            restartedGame.cheats.begin(), restartedGame.cheats.end(),
            [&](const KiddosGames::CheatOption& cheat) {
                return cheat.id == enabledId;
            });
        assert(selectedCheat != restartedGame.cheats.end());
        assert(selectedCheat->enabled == cheatOn);

        const auto combinedLaunch = restartedStore.prepareLaunch(
            sample, "/usr/lib/libretro/gambatte_libretro.so");
        const bool expectedOn = masterOn && gameOn && cheatOn;
        assert(combinedLaunch.compatible);
        assert(combinedLaunch.applyAfterLoad == expectedOn);
        std::ifstream combinedCheats(
            combinedLaunch.databasePath / "Gambatte" / "Fixture.cht");
        const std::string combinedText(
            (std::istreambuf_iterator<char>(combinedCheats)),
            std::istreambuf_iterator<char>());
        assert(combinedText.find(std::string("cheat0_enable = ") +
            (expectedOn ? "true" : "false")) != std::string::npos);
    }

    const auto sameBytesOtherGame = root / "roms" / "gbc" / "Fixture.gb";
    std::filesystem::copy_file(sample, sameBytesOtherGame);
    assert(store.cheatsForRom(sameBytesOtherGame,
        KiddosGames::AssistanceFilter::Enabled).empty());
    KiddosGames::GameAssistanceStore defaultStore(
        root / "default-config", source, root / "roms");
    assert(defaultStore.cheatsForRom(sameBytesOtherGame).empty());

    std::filesystem::remove_all(root);
    return 0;
}
