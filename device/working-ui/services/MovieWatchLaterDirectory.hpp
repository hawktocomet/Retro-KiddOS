// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <filesystem>
#include <system_error>

namespace KiddosServices {

inline bool ensureMovieWatchLaterDirectory(
    const std::filesystem::path& directory, std::error_code& error) {
    if (directory.empty()) {
        error = std::make_error_code(std::errc::invalid_argument);
        return false;
    }
    std::filesystem::create_directories(directory, error);
    if (error) return false;
    const bool isDirectory = std::filesystem::is_directory(directory, error);
    return !error && isDirectory;
}

} // namespace KiddosServices
