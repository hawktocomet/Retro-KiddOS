// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <filesystem>
#include <string>

namespace KiddosGames {

enum class ProgressMode { Resume, FreshStart };
enum class ResetResumePointResult { Removed, AlreadyClear, Failed };
enum class ProgressIssue {
    None,
    RomOutsideManagedRoot,
    RomNameUnavailable,
    CoreUnavailable,
    SavestateDirectoryUnavailable,
    CoreInformationUnavailable
};

const char* progressIssueMessage(ProgressIssue issue) noexcept;

struct ProgressLaunch {
    ProgressMode mode = ProgressMode::Resume;
    ProgressIssue issue = ProgressIssue::None;
    std::filesystem::path statePath;
    std::filesystem::path savestateDirectory;
    bool sortSavestates = false;
    bool autoLoad = false;
    bool autoSave = false;
    bool preserveExistingState = false;
};

// Progress state is isolated by the ROM's stable path relative to romRoot.
// Only RetroArch state files are managed here; native save files are untouched.
class ProgressStore {
public:
    explicit ProgressStore(
        std::filesystem::path configRoot = "/storage/.config/kiddos/game-progress",
        std::filesystem::path romRoot = "/storage/roms",
        std::filesystem::path retroArchConfig =
            "/storage/.config/retroarch/retroarch.cfg",
        std::filesystem::path coreInfoRoot = "/usr/lib/libretro");

    ProgressMode modeFor(const std::filesystem::path& rom) const;
    bool setMode(const std::filesystem::path& rom, ProgressMode mode) const;
    ProgressLaunch prepare(const std::filesystem::path& rom,
                           const std::filesystem::path& core) const;
    bool recordSuccessfulExit(const std::filesystem::path& rom,
                              const std::filesystem::path& core,
                              const ProgressLaunch& launch) const;
    ResetResumePointResult resetAutomaticResumePoint(
        const std::filesystem::path& rom,
        const std::filesystem::path& core) const;

    // KiddOS's former private path, retained only to remove checkpoints
    // created by versions that used the deprecated --savestate argument.
    std::filesystem::path statePathFor(
        const std::filesystem::path& rom) const;

    // Effective RetroArch state base path after applying its configured
    // savestate directory and sorted core subdirectory.
    std::filesystem::path retroArchStatePathFor(
        const std::filesystem::path& rom,
        const std::filesystem::path& core) const;

private:
    std::filesystem::path configRoot_;
    std::filesystem::path romRoot_;
    std::filesystem::path retroArchConfig_;
    std::filesystem::path coreInfoRoot_;

    std::string identity(const std::filesystem::path& rom) const;
    std::filesystem::path settingsPath(const std::string& id) const;
    std::filesystem::path metadataPath(const std::string& id) const;
    std::filesystem::path savestateDirectoryFor(
        bool& sorted) const;
    std::string coreNameFor(const std::filesystem::path& core) const;
    bool metadataMatches(const std::string& id,
                        const std::filesystem::path& rom,
                        const std::filesystem::path& core,
                        const std::filesystem::path& autoState) const;
    bool writeMetadata(const std::string& id,
                       const std::filesystem::path& rom,
                       const std::filesystem::path& core,
                       const std::filesystem::path& autoState) const;
};

} // namespace KiddosGames
