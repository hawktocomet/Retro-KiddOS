// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "../models/Models.hpp"

#include <filesystem>
#include <string>

namespace KiddosServices {

// Explicit track art uses the stable sidecar name
//   <audio filename>.cover.jpg or <audio filename>.cover.png
// Embedded MP3 APIC and FLAC PICTURE art is cached locally when available.
// Playlist artwork is the final fallback.
std::string resolveMusicTrackArtwork(
    const MusicTrack& track, const std::string& playlistArtwork,
    const std::filesystem::path& cacheDirectory = {});

} // namespace KiddosServices
