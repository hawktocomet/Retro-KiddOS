// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/GameAssistanceStore.hpp"
#include "../services/GameAssistanceCatalogTrust.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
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
    assert(KiddosGames::GameAssistanceStore::sha1File(sample) ==
           "a9993e364706816aba3e25717850c26c9cd0d89d");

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

    std::vector<KiddosGames::CheatOption> noPlaceholderCheats;
    assert(!KiddosGames::GameAssistanceStore::parseCheatText(
        "cheats = 1\ncheat0_desc = \"Energy modifier\"\n"
        "cheat0_code = \"0D81:??\"\n", noPlaceholderCheats));
    assert(KiddosGames::GameAssistanceStore::parseCheatText(
        "cheats = 2\ncheat0_desc = \"Energy modifier\"\n"
        "cheat0_code = \"0D81:??\"\ncheat1_desc = \"Infinite lives\"\n"
        "cheat1_code = \"0100FF\"\n", noPlaceholderCheats));
    assert(noPlaceholderCheats.size() == 1);
    assert(noPlaceholderCheats.front().description == "Infinite lives");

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
    KiddosGames::CheatCatalogEntry fixtureEntry(
        "Fixture Game (USA)", "gb", fixtureMd5, "Gambatte",
        "gambatte_libretro.so", "Fixture.cht");
    fixtureEntry.romSize = 3;
    fixtureEntry.romSha1 = "a9993e364706816aba3e25717850c26c9cd0d89d";
    fixtureEntry.cheatSha256 =
        "2aa26626b545d15efeb0c4dfc0acf40cf447ae2315cec3d4717265d564df2080";
    KiddosGames::GameAssistanceStore store(
        root / "config", root / "data", root / "roms",
        {fixtureEntry});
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
            {fixtureEntry});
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
    assert(defaultStore.catalogReady());
    assert(defaultStore.cheatsForRom(sameBytesOtherGame).empty());

    const auto bundle = source /
        KiddosGames::GameAssistanceCatalogTrust::kCatalogDirectory;
    std::ifstream catalog(bundle / "catalog.tsv");
    std::ifstream blob(bundle / "cheats.bin", std::ios::binary);
    assert(catalog && blob);
    std::string line;
    assert(std::getline(catalog, line) &&
           line == "KIDDOS_GAME_ASSISTANCE_CATALOG_V1");
    while (std::getline(catalog, line) && line.rfind("# columns:", 0) != 0) {}
    std::size_t parsedCatalogRecords = 0;
    const std::map<std::string,
        std::vector<std::pair<std::string, std::string>>> acceptanceCodes = {
        {"569881bea21cf5fd542ff3dfc40e1626c6748ceb",
         {{"Infinite lives", "C98-20F-7F6"}}},
        {"64ccb3b41715080a9aa13970678aa9047fc7a9fd",
         {{"Unlimited Lives/Misses", "010082C1"}}},
        {"3aa4d46cbbf152e440942acd5f5d37ddc7b05e1d",
         {{"Enabler Code", "0000AB64+000A+1000026E+0007"},
          {"Infinite Money", "82004090+FFFF"}}},
        {"7a8c79b269c32da77befd455797864136a39e7fb",
         {{"Infinite lives", "SLKKAOVS"}}},
        {"462ce5dc82a5411a3698904ea9bab993850a2175",
         {{"Infinite lives", "DDCE-1D6B"}}},
        {"7721e302555f16e3242ad4a47ed87a1de1882122",
         {{"MASTER CODE--MUST BE ENTERED", "AJBT-AA5R"},
          {"Always have 999 vitality (infinite vitality)", "AM2T-AA4N"}}},
        {"3e3e625852ac4997d3e3739e59c16e9a74f40f19",
         {{"Infinite Time", "0D19:01"}}},
    };
    std::set<std::string> foundAcceptanceCodes;
    while (std::getline(catalog, line)) {
        if (line.empty() || line.front() == '#') continue;
        std::vector<std::string> fields;
        std::size_t begin = 0;
        while (true) {
            const auto end = line.find('\t', begin);
            fields.push_back(line.substr(begin,
                end == std::string::npos ? std::string::npos : end - begin));
            if (end == std::string::npos) break;
            begin = end + 1;
        }
        assert(fields.size() == 11);
        const auto offset = static_cast<std::streamoff>(std::stoull(fields[7]));
        const auto length = static_cast<std::size_t>(std::stoull(fields[8]));
        assert(length > 0 && length < 8U * 1024U * 1024U);
        blob.clear();
        blob.seekg(offset, std::ios::beg);
        std::string text(length, '\0');
        blob.read(text.data(), static_cast<std::streamsize>(text.size()));
        assert(blob && static_cast<std::size_t>(blob.gcount()) == text.size());
        std::vector<KiddosGames::CheatOption> parsed;
        assert(KiddosGames::GameAssistanceStore::parseCheatText(text, parsed));
        assert(fields[0] != "ngp");
        const auto required = acceptanceCodes.find(fields[3]);
        if (required != acceptanceCodes.end()) {
            const bool allFound = std::all_of(
                required->second.begin(), required->second.end(),
                [&](const auto& code) {
                    return std::any_of(parsed.begin(), parsed.end(),
                        [&](const KiddosGames::CheatOption& option) {
                            return option.description == code.first &&
                                   option.code == code.second;
                        });
                });
            if (allFound) foundAcceptanceCodes.insert(fields[3]);
        }
        ++parsedCatalogRecords;
    }
    assert(parsedCatalogRecords ==
           KiddosGames::GameAssistanceCatalogTrust::kEntryCount);
    assert(foundAcceptanceCodes.size() == acceptanceCodes.size());

    const auto changedRevision = root / "roms" / "gb" / "Fixture-revision.gb";
    {
        std::ofstream output(changedRevision, std::ios::binary);
        output << "abd";
    }
    assert(store.cheatsForRom(changedRevision).empty());

    const auto corrupted = root / "data" / "Fixture-corrupt.cht";
    {
        std::ofstream output(corrupted, std::ios::trunc);
        output << "cheats = 1\ncheat0_desc = \"Not the catalog data\"\n"
                  "cheat0_code = \"0100FF\"\n";
    }
    auto corruptEntry = fixtureEntry;
    corruptEntry.cheatFile = "Fixture-corrupt.cht";
    KiddosGames::GameAssistanceStore corruptStore(
        root / "corrupt-config", root / "data", root / "roms",
        {corruptEntry});
    KiddosGames::AssistanceGame corruptGame;
    assert(!corruptStore.gameForRom(sample, corruptGame));

    std::filesystem::remove_all(root);
    return 0;
}
