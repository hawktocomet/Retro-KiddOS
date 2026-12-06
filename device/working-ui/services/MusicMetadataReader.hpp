// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <string>

namespace KiddosServices {

struct MusicMetadata {
    std::string title;
    std::string artist;
};

MusicMetadata readMusicMetadata(const std::string& path);

} // namespace KiddosServices
