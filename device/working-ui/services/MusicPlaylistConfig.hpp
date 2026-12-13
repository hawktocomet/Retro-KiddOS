// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "../models/Models.hpp"

#include <filesystem>

namespace KiddosServices {

MusicPlaybackMode readMusicPlaybackMode(const std::filesystem::path& playlist);

} // namespace KiddosServices
