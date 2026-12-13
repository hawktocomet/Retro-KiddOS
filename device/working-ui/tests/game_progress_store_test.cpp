// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/GameProgressStore.hpp"

#include <cassert>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

static void writeFile(const fs::path& path, const std::string& contents) {
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary);
    output << contents;
}

static fs::path automatic(const fs::path& base) {
    return fs::path(base.string() + ".auto");
}

int main() {
    const auto unique = std::to_string(static_cast<long long>(getpid())) +
        std::to_string(std::chrono::steady_clock::now()
                           .time_since_epoch().count());
    const fs::path root = fs::temp_directory_path() /
        ("kiddos-game-progress-" + unique);
    const auto romRoot = root / "roms";
    const auto configRoot = root / ".config/kiddos/game-progress";
    const auto stateRoot = configRoot / "states";
    const auto raConfig = root / "retroarch.cfg";
    const auto infoRoot = root / "libretro-info";
    const auto external = root / "outside.rom";
    const auto romA = romRoot / "gb" / "game-a.gb";
    const auto romB = romRoot / "gb" / "game-b.gb";
    const auto core = root / "cores" / "gambatte_libretro.so";
    writeFile(romA, "ROM A");
    writeFile(romB, "ROM B");
    writeFile(core, "core version 1");
    writeFile(external, "outside");
    writeFile(infoRoot / "gambatte_libretro.info",
              "corename = \"Gambatte\"\n");
    writeFile(raConfig,
        "savestate_directory = \"" + stateRoot.string() + "\"\n"
        "sort_savestates_enable = \"true\"\n");

    KiddosGames::ProgressStore store(configRoot, romRoot, raConfig, infoRoot);
    assert(store.modeFor(romA) == KiddosGames::ProgressMode::Resume);
    auto launchA = store.prepare(romA, core);
    assert(launchA.mode == KiddosGames::ProgressMode::Resume);
    assert(launchA.issue == KiddosGames::ProgressIssue::None);
    assert(launchA.autoLoad && launchA.autoSave);
    assert(!launchA.preserveExistingState);
    assert(launchA.sortSavestates);
    assert(launchA.savestateDirectory == stateRoot);
    const auto stateA = stateRoot / "Gambatte" / "game-a.state";
    assert(launchA.statePath == stateA);
    assert(store.retroArchStatePathFor(external, core).empty());
    const auto outsideLaunch = store.prepare(external, core);
    assert(outsideLaunch.issue == KiddosGames::ProgressIssue::RomOutsideManagedRoot);
    assert(std::string(KiddosGames::progressIssueMessage(outsideLaunch.issue)).find(
               "managed ROM root") != std::string::npos);

    assert(store.setMode(romA, KiddosGames::ProgressMode::FreshStart));
    assert(store.modeFor(romA) == KiddosGames::ProgressMode::FreshStart);
    const auto autoStateA = automatic(stateA);
    writeFile(autoStateA, std::string(4096, 'A'));
    auto fresh = store.prepare(romA, core);
    assert(!fresh.autoLoad && !fresh.autoSave);
    assert(!fresh.preserveExistingState);
    assert(fs::exists(autoStateA));

    assert(store.setMode(romA, KiddosGames::ProgressMode::Resume));
    auto legacyCheckpoint = store.prepare(romA, core);
    assert(legacyCheckpoint.autoLoad && !legacyCheckpoint.autoSave);
    assert(legacyCheckpoint.preserveExistingState);
    assert(!store.recordSuccessfulExit(romA, core, legacyCheckpoint));
    assert(fs::file_size(autoStateA) == 4096);

    assert(store.resetAutomaticResumePoint(romA, core) ==
           KiddosGames::ResetResumePointResult::Removed);
    assert(!fs::exists(autoStateA));
    launchA = store.prepare(romA, core);
    assert(launchA.autoLoad && launchA.autoSave);
    writeFile(autoStateA, std::string(4096, 'B'));
    assert(store.recordSuccessfulExit(romA, core, launchA));
    auto verified = store.prepare(romA, core);
    assert(verified.autoLoad && verified.autoSave);
    assert(!verified.preserveExistingState);

    writeFile(autoStateA, std::string(4096, 'C'));
    auto changedState = store.prepare(romA, core);
    assert(!changedState.autoLoad && !changedState.autoSave);
    assert(changedState.preserveExistingState);

    assert(store.resetAutomaticResumePoint(romA, core) ==
           KiddosGames::ResetResumePointResult::Removed);
    writeFile(autoStateA, std::string(4096, 'D'));
    assert(store.recordSuccessfulExit(romA, core, launchA));
    writeFile(core, "core version 2");
    auto changedCore = store.prepare(romA, core);
    assert(!changedCore.autoLoad && !changedCore.autoSave);
    assert(changedCore.preserveExistingState);

    assert(store.resetAutomaticResumePoint(romA, core) ==
           KiddosGames::ResetResumePointResult::Removed);
    auto revisionA = store.prepare(romA, core);
    writeFile(autoStateA, std::string(4096, 'F'));
    assert(store.recordSuccessfulExit(romA, core, revisionA));
    writeFile(romA, "ROM A revision 2 with the same path");
    auto changedRom = store.prepare(romA, core);
    assert(!changedRom.autoLoad && !changedRom.autoSave);
    assert(changedRom.preserveExistingState);

    // The old KiddOS-specific path is also an automatic checkpoint from the
    // deprecated launch profile. Reset removes it without deleting a manual
    // state, another game's checkpoint, or native SRAM.
    const auto oldAutoStateA = automatic(store.statePathFor(romA));
    const auto manualStateA = stateA;
    writeFile(oldAutoStateA, std::string(2048, 'L'));
    writeFile(manualStateA, "manual state must be preserved");
    const auto nativeSave = fs::path(romA.string() + ".srm");
    const auto stateB = stateRoot / "Gambatte" / "game-b.state";
    const auto autoStateB = automatic(stateB);
    writeFile(nativeSave, "native save");
    writeFile(autoStateB, std::string(4096, 'E'));
    assert(store.resetAutomaticResumePoint(romA, core) ==
           KiddosGames::ResetResumePointResult::Removed);
    assert(fs::exists(manualStateA));
    assert(fs::exists(nativeSave));
    assert(fs::exists(autoStateB));
    assert(!fs::exists(autoStateA));
    assert(!fs::exists(oldAutoStateA));
    assert(store.resetAutomaticResumePoint(romA, core) ==
           KiddosGames::ResetResumePointResult::AlreadyClear);

    // An unsorted configuration uses the configured directory directly and
    // still derives the same state filename RetroArch uses for this content.
    writeFile(raConfig,
        "savestate_directory = \"" + stateRoot.string() + "\"\n"
        "sort_savestates_enable = \"false\"\n");
    assert(store.retroArchStatePathFor(romA, core) ==
           stateRoot / "game-a.state");

    const char* previousHome = std::getenv("HOME");
    const std::string savedHome = previousHome ? previousHome : "";
    const bool hadHome = previousHome != nullptr;
    const auto fakeHome = root / "home";
    assert(setenv("HOME", fakeHome.c_str(), 1) == 0);
    writeFile(raConfig,
        "savestate_directory = \"~/retro-states\"\n"
        "sort_savestates_enable = \"false\"\n");
    assert(store.retroArchStatePathFor(romA, core) ==
           fakeHome / "retro-states" / "game-a.state");
    if (hadHome)
        assert(setenv("HOME", savedHome.c_str(), 1) == 0);
    else
        assert(unsetenv("HOME") == 0);

    // Missing effective RetroArch state configuration is reported as failure,
    // rather than success for a path KiddOS cannot actually target.
    const auto blockedConfig = root / "retroarch-missing-directory.cfg";
    writeFile(blockedConfig, "sort_savestates_enable = \"true\"\n");
    KiddosGames::ProgressStore blockedStore(
        blockedConfig, romRoot, blockedConfig, infoRoot);
    assert(blockedStore.resetAutomaticResumePoint(romA, core) ==
           KiddosGames::ResetResumePointResult::Failed);
    const auto blockedLaunch = blockedStore.prepare(romA, core);
    assert(blockedLaunch.statePath.empty());
    assert(blockedLaunch.issue ==
           KiddosGames::ProgressIssue::SavestateDirectoryUnavailable);
    assert(std::string(KiddosGames::progressIssueMessage(blockedLaunch.issue)) ==
           "RetroArch savestate_directory is missing or invalid");

    fs::remove_all(root);
    return 0;
}
