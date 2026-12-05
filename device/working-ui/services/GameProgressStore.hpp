// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <filesystem>
#include <string>

namespace KiddosGames {

enum class ProgressMode { Resume, FreshStart };

struct ProgressLaunch {
    ProgressMode mode = ProgressMode::Resume;
    std::filesystem::path statePath;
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
        std::filesystem::path romRoot = "/storage/roms");

    ProgressMode modeFor(const std::filesystem::path& rom) const;
    bool setMode(const std::filesystem::path& rom, ProgressMode mode) const;
    ProgressLaunch prepare(const std::filesystem::path& rom,
                           const std::filesystem::path& core) const;
    bool recordSuccessfulExit(const std::filesystem::path& rom,
                              const std::filesystem::path& core,
                              const ProgressLaunch& launch) const;
    bool resetAutomaticResumePoint(const std::filesystem::path& rom) const;

    std::filesystem::path statePathFor(
        const std::filesystem::path& rom) const;

private:
    std::filesystem::path configRoot_;
    std::filesystem::path romRoot_;

    std::string identity(const std::filesystem::path& rom) const;
    std::filesystem::path settingsPath(const std::string& id) const;
    std::filesystem::path metadataPath(const std::string& id) const;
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
