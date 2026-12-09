// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MovieWatchLaterDirectory.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <unistd.h>

int main() {
    namespace fs = std::filesystem;
    const auto unique = std::to_string(static_cast<long long>(getpid())) +
        std::to_string(std::chrono::steady_clock::now()
                           .time_since_epoch().count());
    const auto root = fs::temp_directory_path() /
        ("kiddos-movie-watch-later-" + unique);
    const auto watchLater = root / ".config/kiddos/movie-watch-later";
    std::error_code error;

    assert(!fs::exists(watchLater));
    assert(KiddosServices::ensureMovieWatchLaterDirectory(watchLater, error));
    assert(!error && fs::is_directory(watchLater));
    assert(KiddosServices::ensureMovieWatchLaterDirectory(watchLater, error));
    assert(!error);

    const auto obstruction = root / "not-a-directory";
    {
        std::ofstream output(obstruction);
        output << "preserve this file";
    }
    assert(!KiddosServices::ensureMovieWatchLaterDirectory(
        obstruction / "movie-watch-later", error));
    assert(error && fs::is_regular_file(obstruction));

    error.clear();
    assert(!KiddosServices::ensureMovieWatchLaterDirectory({}, error));
    assert(error == std::errc::invalid_argument);

    fs::remove_all(root);
    return 0;
}
