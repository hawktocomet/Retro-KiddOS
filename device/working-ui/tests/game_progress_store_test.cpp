// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/GameProgressStore.hpp"

#include <cassert>
#include <chrono>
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

int main() {
    const auto unique = std::to_string(static_cast<long long>(getpid())) +
        std::to_string(std::chrono::steady_clock::now()
                           .time_since_epoch().count());
    const fs::path root = fs::temp_directory_path() /
        ("kiddos-game-progress-" + unique);
    const auto romRoot = root / "roms";
    const auto configRoot = root / "config";
    const auto external = root / "outside.rom";
    const auto romA = romRoot / "gb" / "game-a.gb";
    const auto romB = romRoot / "gb" / "game-b.gb";
    const auto core = root / "cores" / "gambatte_libretro.so";
    writeFile(romA, "ROM A");
    writeFile(romB, "ROM B");
    writeFile(core, "core version 1");
    writeFile(external, "outside");

    KiddosGames::ProgressStore store(configRoot, romRoot);
    assert(store.modeFor(romA) == KiddosGames::ProgressMode::Resume);
    auto launchA = store.prepare(romA, core);
    assert(launchA.mode == KiddosGames::ProgressMode::Resume);
    assert(launchA.autoLoad && launchA.autoSave);
    assert(!launchA.preserveExistingState);
    assert(store.statePathFor(external).empty());

    assert(store.setMode(romA, KiddosGames::ProgressMode::FreshStart));
    assert(store.modeFor(romA) == KiddosGames::ProgressMode::FreshStart);
    const auto stateA = store.statePathFor(romA);
    // The launcher passes this .state path to RetroArch with --savestate.
    // RetroArch's automatic checkpoint is the complete path plus .auto.
    const auto autoStateA = fs::path(stateA.string() + ".auto");
    assert(autoStateA.filename().string().find(".state.auto") !=
           std::string::npos);
    writeFile(autoStateA, std::string(4096, 'A'));
    auto fresh = store.prepare(romA, core);
    assert(!fresh.autoLoad && !fresh.autoSave);
    assert(!fresh.preserveExistingState);
    assert(fs::exists(autoStateA));

    assert(store.setMode(romA, KiddosGames::ProgressMode::Resume));
    auto unverified = store.prepare(romA, core);
    assert(!unverified.autoLoad && !unverified.autoSave);
    assert(unverified.preserveExistingState);

    assert(store.resetAutomaticResumePoint(romA));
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

    assert(store.resetAutomaticResumePoint(romA));
    writeFile(autoStateA, std::string(4096, 'D'));
    assert(store.recordSuccessfulExit(romA, core, launchA));
    writeFile(core, "core version 2");
    auto changedCore = store.prepare(romA, core);
    assert(!changedCore.autoLoad && !changedCore.autoSave);
    assert(changedCore.preserveExistingState);

    assert(store.resetAutomaticResumePoint(romA));
    auto revisionA = store.prepare(romA, core);
    writeFile(autoStateA, std::string(4096, 'F'));
    assert(store.recordSuccessfulExit(romA, core, revisionA));
    writeFile(romA, "ROM A revision 2 with the same path");
    auto changedRom = store.prepare(romA, core);
    assert(!changedRom.autoLoad && !changedRom.autoSave);
    assert(changedRom.preserveExistingState);

    const auto stateFileA = store.statePathFor(romA);
    writeFile(stateFileA, "manual state must be preserved");
    const auto metadataA = configRoot /
        (stateFileA.stem().string() + ".state.meta");
    const auto nativeSave = fs::path(romA.string() + ".srm");
    const auto stateB = store.statePathFor(romB);
    writeFile(nativeSave, "native save");
    const auto autoStateB = fs::path(stateB.string() + ".auto");
    writeFile(autoStateB, std::string(4096, 'E'));
    assert(store.resetAutomaticResumePoint(romA));
    assert(fs::exists(stateFileA));
    assert(fs::exists(nativeSave));
    assert(fs::exists(autoStateB));
    assert(!fs::exists(autoStateA));
    assert(!fs::exists(metadataA));

    // Filesystem setup failures must be returned to Parent Center instead of
    // being mistaken for a successful reset.
    const auto blockedConfig = root / "config-is-a-file";
    writeFile(blockedConfig, "not a directory");
    KiddosGames::ProgressStore blockedStore(blockedConfig, romRoot);
    assert(!blockedStore.resetAutomaticResumePoint(romA));

    fs::remove_all(root);
    return 0;
}
