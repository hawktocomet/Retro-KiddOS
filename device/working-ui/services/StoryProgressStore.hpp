// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace KiddosServices {

struct StoryFileIdentity {
    std::uint64_t device = 0;
    std::uint64_t inode = 0;
    std::uint64_t size = 0;
    std::int64_t modifiedSeconds = 0;
    std::int64_t modifiedNanoseconds = 0;
    std::int64_t changedSeconds = 0;
    std::int64_t changedNanoseconds = 0;
};

struct StoryProgress {
    std::string playlistPath;
    std::string trackPath;
    double positionSeconds = 0.0;
    StoryFileIdentity fileIdentity;
    bool rewindPending = false;
};

class StoryProgressStore {
public:
    explicit StoryProgressStore(std::filesystem::path directory = {});

    bool load(const std::string& playlistPath, StoryProgress& progress) const;
    bool save(const std::string& playlistPath, const std::string& trackPath,
              double positionSeconds, bool rewindPending) const;
    bool clear(const std::string& playlistPath) const;
    bool identifyFile(const std::string& trackPath,
                      StoryFileIdentity& identity) const;
    bool matchesCurrentFile(const std::string& trackPath,
                            const StoryFileIdentity& identity) const;
    bool matchesCurrentFile(const StoryProgress& progress) const;
    std::filesystem::path pathForPlaylist(
        const std::string& playlistPath) const;

private:
    std::filesystem::path directory_;
};

} // namespace KiddosServices
