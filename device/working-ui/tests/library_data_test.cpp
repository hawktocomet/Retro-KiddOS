// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "services/LibraryData.hpp"
#include "services/GamePlatform.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <cstdlib>
#include <algorithm>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace KiddosLibrary;

int main() {
    const char* temporaryRoot = std::getenv("TMPDIR");
    std::string temporaryDirectory =
        std::string(temporaryRoot && *temporaryRoot ? temporaryRoot : "/tmp") +
        "/kiddos-library-test-XXXXXX";
    if (!mkdtemp(temporaryDirectory.data())) return 1;

    const fs::path root(temporaryDirectory);
    int failures = 0;

    auto check = [&](bool ok, const char* message) {
        std::cout << (ok ? "PASS: " : "FAIL: ") << message << '\n';
        if (!ok) ++failures;
    };

    auto file = [](const fs::path& path) {
        fs::create_directories(path.parent_path());
        std::ofstream(path) << "test";
    };

    file(root / "movies/Film.mp4");
    file(root / "movies/Film.png");
    file(root / "movies/No-Artwork.mp4");
    file(root / "movies/Mixed.MP4");
    file(root / "movies/Mixed.PnG");

    file(root / "music/Playlist/cover.jpg");
    file(root / "music/Playlist/Disc 1/Track 01.MP3");
    file(root / "music/Playlist/Disc 1/Track 02.mp3");
    file(root / "music/No-Cover/song.mp3");
    file(root / "music/MixedCase/cover.JPG");
    file(root / "music/MixedCase/Track.Mp3");
    file(root / "music/.hidden/Hidden/cover.jpg");
    file(root / "music/.hidden/Hidden/hidden.mp3");

    file(root / "tvshows/Show/poster.jpg");

    file(root / "tvshows/No-Poster/Episode 01.mkv");
    file(root / "tvshows/MixedCase/poster.PNG");
    file(root / "tvshows/MixedCase/Episode.MKV");
    file(root / "tvshows/Show/Season 01/Show - S01E01 - First Episode.mp4");
    file(root / "tvshows/Show/Season 01/Show - S01E02 - Second Episode.mp4");
    file(root / "tvshows/Show/Season 01/Show - S01E10 - Tenth Episode.mp4");
    file(root / "tvshows/Show/Season 02/Show - S02E01 - Season Two.mp4");
    file(root / "tvshows/Show/Season 10/Show - S10E01 - Season Ten.mp4");
    file(root / "gb/Tetris.gb");
    file(root / "gb/Tetris.jpg");
    file(root / "gb/Tetris.png");
    file(root / "gb/Tetris.webp");
    file(root / "gb/No-Artwork.gb");
    file(root / "gb/Archive.zip");
    file(root / "gb/Archive.png");
    file(root / "gbc/Pocket Game.zip");
    file(root / "gbc/Pocket Game.png");
    file(root / "gbc/Pokemon Crystal.GBC");
    file(root / "gbc/Pokemon Crystal.WEBP");
    file(root / "gba/Advance Game.GBA");
    file(root / "gba/Advance Game.png");
    file(root / "nes/Classic Game.zip");
    file(root / "nes/Classic Game.png");
    file(root / "snes/Adventure.SMC");
    file(root / "snes/Adventure.png");
    file(root / "megadrive/Blue Game.BIN");
    file(root / "megadrive/Blue Game.png");
    file(root / "ngpc/Color Pocket.NGC");
    file(root / "ngpc/Color Pocket.png");
    file(root / "arcade/Arcade Set.zip");
    file(root / "arcade/Arcade Set.png");
    file(root / "mastersystem/Unexpected.sms");
    file(root / "mastersystem/Unexpected.png");

    auto games = discover(root, Category::Games);
    auto movies = discover(root, Category::Movies);
    auto music = discover(root, Category::Music);
    auto shows = discover(root, Category::TVShows);

    check(games.size() == 10,
          "supported platform folders accept documented ROM extensions and require artwork");
    bool foundGb = false;
    bool foundGbc = false;
    for (const auto& item : games) {
        if (item.title == "Tetris")
            foundGb = item.platform == "gb" &&
                      item.artwork.find("Tetris.png") != std::string::npos;
        if (item.title == "Pokemon Crystal")
            foundGbc = item.platform == "gbc" &&
                       item.artwork.find("Pokemon Crystal.WEBP") != std::string::npos;
    }
    check(foundGb, "GB game discovery preserves platform and PNG artwork priority");
    check(foundGbc, "GBC game discovery accepts mixed-case extensions and WebP artwork");

    auto findGame = [&](const std::string& title) -> const Item* {
        const auto found = std::find_if(games.begin(), games.end(),
            [&](const Item& item) { return item.title == title; });
        return found == games.end() ? nullptr : &*found;
    };
    check(findGame("Archive") && findGame("Archive")->platform == "gb",
          "ambiguous ZIP extension is identified by its GB directory");
    check(findGame("Pocket Game") && findGame("Pocket Game")->platform == "gbc",
          "ambiguous ZIP extension is identified by its GBC directory");
    check(findGame("Blue Game") && findGame("Blue Game")->platform == "genesis",
          "ambiguous BIN extension is identified by its Mega Drive directory");
    check(findGame("Arcade Set") && findGame("Arcade Set")->platform == "arcade",
          "ambiguous ZIP extension is identified by its arcade directory");
    const bool mappedCores =
        findGame("Tetris")->requiredCore == "gambatte_libretro.so" &&
        findGame("Advance Game")->requiredCore == "mgba_libretro.so" &&
        findGame("Classic Game")->requiredCore == "fceumm_libretro.so" &&
        findGame("Adventure")->requiredCore == "snes9x_libretro.so" &&
        findGame("Blue Game")->requiredCore == "genesis_plus_gx_libretro.so" &&
        findGame("Color Pocket")->requiredCore == "beetle_ngp_libretro.so" &&
        findGame("Arcade Set")->requiredCore == "fbneo_libretro.so";
    check(mappedCores,
          "each platform group records its preferred core requirement");

    std::vector<std::string> groups;
    for (const auto& item : games) {
        if (std::find(groups.begin(), groups.end(), item.platformGroup) == groups.end())
            groups.push_back(item.platformGroup);
    }
    check(groups.size() == 7,
          "catalog exposes exactly the seven requested platform groups");
    check(!findGame("Unexpected"),
          "Master System and other out-of-scope systems remain undiscoverable");

    const fs::path cores = root / "cores";
    file(cores / "gambatte_libretro.so");
    file(cores / "fceumm_libretro.so");
    const auto installedGames = discover(
        root, Category::Games, std::vector<fs::path>{cores});
    check(installedGames.size() == 5 &&
          std::all_of(installedGames.begin(), installedGames.end(),
              [](const Item& item) {
                  return item.platform == "gb" || item.platform == "gbc" ||
                         item.platform == "nes";
              }),
          "device catalog hides systems without an installed candidate core");
    check(KiddosGames::installedCore(cores, "gb").filename() ==
              "gambatte_libretro.so" &&
          KiddosGames::installedCore(cores, "gba").empty(),
          "runtime core selection uses only readable installed candidates");

    Experience experience{};
    experience.modes[0] = PlayMode::Choose;
    experience.approvedItems[0] = {"gb/Tetris.gb", "gb/Archive.zip"};
    experience.contentApproved[0] = experience.approvedItems[0];
    experience.itemOrder[0] = ItemOrder::Alphabetical;
    const fs::path experiencePath = root / "settings/experience.conf";
    check(saveExperience(experiencePath, experience),
          "category modes and ordered approved items save atomically");
    Experience restoredExperience{};
    check(loadExperience(experiencePath, restoredExperience) &&
          restoredExperience.modes[0] == PlayMode::Choose &&
          restoredExperience.approvedItems[0] == experience.approvedItems[0] &&
          restoredExperience.contentApproved[0] == experience.contentApproved[0] &&
          restoredExperience.itemOrder[0] == ItemOrder::Alphabetical,
          "category modes, independent approval state, and order mode survive reload");
    check(!restoredExperience.musicShuffle &&
          restoredExperience.musicRepeatPlaylist,
          "music defaults to ordered playlist repeat");
    experience.musicShuffle = true;
    experience.musicRepeatPlaylist = false;
    check(saveExperience(experiencePath, experience) &&
          loadExperience(experiencePath, restoredExperience) &&
          restoredExperience.musicShuffle &&
          !restoredExperience.musicRepeatPlaylist,
          "parent music shuffle and repeat settings persist independently");
    const fs::path oldExperiencePath = root / "settings/experience-v1.conf";
    {
        std::ofstream old(oldExperiencePath);
        old << "KIDDOS_EXPERIENCE_V1\nD 0\nD 0\nD 0\nD 0\n";
    }
    Experience oldExperience{};
    check(loadExperience(oldExperiencePath, oldExperience) &&
          !oldExperience.musicShuffle && oldExperience.musicRepeatPlaylist,
          "version 1 experience settings remain readable");
    Slots experienceSlots{};
    experienceSlots[0][0] = "gb/Tetris.gb";
    const auto chosenGames = resolveExperience(
        root, experienceSlots, restoredExperience, Category::Games, games);
    check(chosenGames.size() == 2 && chosenGames[0].title == "Archive" &&
          chosenGames[1].title == "Tetris",
          "alphabetical Choose and Play resolves approved items by title");
    restoredExperience.itemOrder[0] = ItemOrder::Manual;
    const auto manuallyOrderedGames = resolveExperience(
        root, experienceSlots, restoredExperience, Category::Games, games);
    check(manuallyOrderedGames.size() == 2 &&
          manuallyOrderedGames[0].title == "Tetris" &&
          manuallyOrderedGames[1].title == "Archive",
          "manual Choose and Play retains the saved parent order");
    restoredExperience.itemOrder[0] = ItemOrder::Alphabetical;
    restoredExperience.modes[0] = PlayMode::Direct;
    const auto directGames = resolveExperience(
        root, experienceSlots, restoredExperience, Category::Games, games);
    check(directGames.size() == 1 && directGames[0].title == "Tetris",
          "Direct Play remains backed by the legacy featured assignment");

    Experience unsafeExperience{};
    unsafeExperience.approvedItems[0] = {"../outside"};
    check(!saveExperience(root / "settings/unsafe-experience.conf",
                          unsafeExperience),
          "unsafe approved item references cannot be saved");

    Slots legacySlots{};
    legacySlots[0][0] = "gb/Tetris.gb";
    legacySlots[0][2] = "gb/Archive.zip";
    legacySlots[1][1] = "movies/Film.mp4";
    const fs::path migratedPath = root / "settings/migrated-experience.conf";
    Experience migratedExperience{};
    bool migrated = false;
    check(loadOrMigrateExperience(
              migratedPath, legacySlots, migratedExperience, &migrated) &&
          migrated,
          "missing experience config migrates existing content selections");
    check(migratedExperience.modes[0] == PlayMode::Direct &&
          migratedExperience.approvedItems[0] ==
              std::vector<std::string>{"gb/Tetris.gb", "gb/Archive.zip"} &&
          migratedExperience.approvedItems[1] ==
              std::vector<std::string>{"movies/Film.mp4"},
          "migration retains legacy item order and defaults categories to Direct Play");
    check(migratedExperience.contentApproved[0] ==
              migratedExperience.approvedItems[0] &&
          migratedExperience.itemOrder[0] == ItemOrder::Manual &&
          migratedExperience.contentApproved[1] ==
              std::vector<std::string>{"movies/Film.mp4"},
          "legacy assignments migrate as approved content with their prior order");
    bool migratedAgain = true;
    check(loadOrMigrateExperience(
              migratedPath, Slots{}, migratedExperience, &migratedAgain) &&
          !migratedAgain &&
          migratedExperience.approvedItems[0] ==
              std::vector<std::string>{"gb/Tetris.gb", "gb/Archive.zip"},
          "existing migrated config loads without overwriting selections");

    const fs::path oldV2Path = root / "settings/migrated-v2.conf";
    {
        std::ofstream old(oldV2Path);
        old << "KIDDOS_EXPERIENCE_V2\n"
            << "D 0\nC 1\n\"movies/Film.mp4\"\nD 0\nD 0\n0 1\n";
    }
    Experience upgradedV2{};
    bool upgraded = false;
    check(loadOrMigrateExperience(oldV2Path, legacySlots, upgradedV2,
                                  &upgraded) && upgraded &&
          upgradedV2.modes[1] == PlayMode::Choose &&
          upgradedV2.contentApproved[1] ==
              std::vector<std::string>{"movies/Film.mp4"} &&
          upgradedV2.approvedItems[0] ==
              std::vector<std::string>{"gb/Tetris.gb"} &&
          upgradedV2.itemOrder[1] == ItemOrder::Manual,
          "version 2 migration preserves chosen content, slot assignment, and ordering");

    check(movies.size() == 2,
          "movies require artwork and accept mixed-case extensions");
    check(music.size() == 2,
          "music playlists require artwork and accept mixed-case extensions");
    check(shows.size() == 4,
          "TV seasons are separate items while legacy show folders remain eligible");

    auto findSeason = [&](const std::string& title) -> const Item* {
        const auto found = std::find_if(shows.begin(), shows.end(),
            [&](const Item& item) { return item.title == title; });
        return found == shows.end() ? nullptr : &*found;
    };
    const Item* firstSeason = findSeason("Show Season 01");
    const Item* secondSeason = findSeason("Show Season 02");
    const Item* tenthSeason = findSeason("Show Season 10");
    check(firstSeason && firstSeason->files.size() == 3 &&
          firstSeason->files[0].find("S01E01") != std::string::npos &&
          firstSeason->files[1].find("S01E02") != std::string::npos &&
          firstSeason->files[2].find("S01E10") != std::string::npos,
          "episodes sort in natural season and episode order within each season");
    check(secondSeason && secondSeason->files.size() == 1 &&
          secondSeason->files[0].find("S02E01") != std::string::npos &&
          tenthSeason && tenthSeason->files.size() == 1 &&
          tenthSeason->files[0].find("S10E01") != std::string::npos,
          "each TV season contains only its own ordered episodes");
    check(firstSeason && secondSeason && tenthSeason &&
          firstSeason->artwork == secondSeason->artwork &&
          secondSeason->artwork == tenthSeason->artwork &&
          firstSeason->path != secondSeason->path,
          "seasons share show artwork and have independent stable paths");
    check(findSeason("MixedCase") &&
          findSeason("MixedCase")->files.size() == 1,
          "legacy show-level episodes remain playable");

    bool foundPlaylist = false;
    for (const auto& item : music) {
        if (item.title == "Playlist")
            foundPlaylist = item.files.size() == 2 &&
                            item.artwork.find("cover.jpg") != std::string::npos;
    }
    check(foundPlaylist, "playlist is one item containing its tracks");

    bool hiddenFound = false;
    for (const auto& item : music)
        if (item.title == "Hidden") hiddenFound = true;
    check(!hiddenFound, "hidden directories are excluded");

    Slots slots{};
    check(assign(slots, Category::Music, 0, "music/Playlist"),
          "playlist can be assigned by relative path");
    check(assign(slots, Category::Music, 1, "music/Playlist"),
          "reassignment moves an item to its new slot");
    check(slots[2][0].empty() && slots[2][1] == "music/Playlist",
          "an item cannot occupy two slots in one category");

    check(!assign(slots, Category::Music, 2, "../outside"),
          "parent traversal is rejected");
    check(!assign(slots, Category::Music, 2, "/absolute/path"),
          "absolute slot paths are rejected");
    check(!assign(slots, Category::Music, 2, "music/./Playlist"),
          "dot path components are rejected");
    check(!assign(slots, Category::Music, 4, "music/Playlist"),
          "out-of-range slot indexes are rejected");

    Slots unsafe{};
    unsafe[2][0] = "../outside";
    check(!saveSlots(root / "settings/unsafe.conf", unsafe),
          "unsafe references cannot be saved");

    const fs::path corrupt = root / "settings/corrupt.conf";
    fs::create_directories(corrupt.parent_path());
    {
        std::ofstream out(corrupt);
        out << "KIDDOS_SLOTS_V1\n";
        out << "\"../outside\"\n";
        for (int i = 1; i < 16; ++i) out << "\"\"\n";
    }
    Slots rejected{};
    check(!loadSlots(corrupt, rejected),
          "unsafe references in an existing slot file are rejected");

    const fs::path config = root / "settings/slots.conf";
    check(saveSlots(config, slots), "slot assignments save atomically");

    Slots restored{};
    check(loadSlots(config, restored) && restored == slots,
          "slot assignments reload without a media catalog");

    check(clear(restored, Category::Music, 1) &&
          restored[2][1].empty(),
          "clearing a slot only clears its reference");


    // Shared slot resolution covers all four categories.
    auto reference = [&](const Item& item) {
        return fs::path(item.path).lexically_relative(root).generic_string();
    };

    Slots resolvedSlots{};
    resolvedSlots[0][0] = reference(games[0]);
    resolvedSlots[0][2] = "gb/Missing.gb";
    resolvedSlots[0][3] = reference(games[1]);
    const auto resolvedGames =
        resolveSlots(root, resolvedSlots, Category::Games, games);
    check(resolvedGames[0] == &games[0] &&
          resolvedGames[1] == nullptr &&
          resolvedGames[2] == nullptr &&
          resolvedGames[3] == &games[1],
          "game resolution preserves empty and missing slots");

    resolvedSlots = {};
    resolvedSlots[1][0] = reference(movies[0]);
    check(resolveSlots(root, resolvedSlots, Category::Movies, movies)[0] ==
              &movies[0], "movie slots use shared resolution");

    resolvedSlots = {};
    resolvedSlots[2][0] = reference(music[0]);
    check(resolveSlots(root, resolvedSlots, Category::Music, music)[0] ==
              &music[0], "music slots use shared resolution");

    resolvedSlots = {};
    resolvedSlots[3][0] = reference(shows[0]);
    check(resolveSlots(root, resolvedSlots, Category::TVShows, shows)[0] ==
              &shows[0], "TV show slots use shared resolution");

    fs::remove_all(root);
    return failures == 0 ? 0 : 1;
}
