// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <algorithm>
#include <filesystem>
#include <string>
#include <unistd.h>
#include <vector>

namespace KiddosGames {

struct PlatformSpec {
    const char* directory;
    const char* platform;
    const char* group;
    const char* title;
    std::vector<const char*> extensions;
    std::vector<const char*> coreFiles;
};

inline const std::vector<PlatformSpec>& platforms() {
    static const std::vector<PlatformSpec> values = {
        {"gb", "gb", "gb", "Game Boy", {".gb", ".zip"},
         {"gambatte_libretro.so"}},
        {"gbc", "gbc", "gb", "Game Boy Color", {".gbc", ".zip"},
         {"gambatte_libretro.so"}},
        {"gba", "gba", "gba", "Game Boy Advance", {".gba", ".zip"},
         {"mgba_libretro.so"}},
        {"nes", "nes", "nes", "Nintendo Entertainment System",
         {".nes", ".zip"}, {"fceumm_libretro.so"}},
        {"snes", "snes", "snes", "Super Nintendo", {".sfc", ".smc", ".zip"},
         {"snes9x_libretro.so"}},
        {"genesis", "genesis", "genesis", "Sega Genesis / Mega Drive",
         {".gen", ".md", ".bin", ".smd", ".zip"},
         {"genesis_plus_gx_libretro.so"}},
        {"megadrive", "genesis", "genesis", "Sega Genesis / Mega Drive",
         {".gen", ".md", ".bin", ".smd", ".zip"},
         {"genesis_plus_gx_libretro.so"}},
        {"ngp", "ngp", "ngp", "Neo Geo Pocket", {".ngp", ".zip"},
         {"beetle_ngp_libretro.so"}},
        {"ngpc", "ngpc", "ngp", "Neo Geo Pocket Color", {".ngc", ".zip"},
         {"beetle_ngp_libretro.so"}},
        {"arcade", "arcade", "arcade", "Arcade", {".zip", ".7z"},
         {"fbneo_libretro.so"}},
    };
    return values;
}

inline const PlatformSpec* platformForDirectory(const std::string& directory) {
    const auto& specs = platforms();
    const auto found = std::find_if(specs.begin(), specs.end(),
        [&](const PlatformSpec& value) {
            return directory == value.directory;
        });
    return found == specs.end() ? nullptr : &*found;
}

inline bool supportsExtension(const PlatformSpec& platform,
                              const std::string& extension) {
    return std::any_of(platform.extensions.begin(), platform.extensions.end(),
        [&](const char* value) { return extension == value; });
}

inline std::filesystem::path installedCore(
    const std::filesystem::path& coreDirectory, const std::string& platform) {
    const auto& specs = platforms();
    const auto found = std::find_if(specs.begin(), specs.end(),
        [&](const PlatformSpec& value) {
            return platform == value.platform;
        });
    if (found == specs.end()) return {};

    for (const char* filename : found->coreFiles) {
        const auto candidate = coreDirectory / filename;
        std::error_code error;
        if (std::filesystem::is_regular_file(candidate, error) && !error &&
            ::access(candidate.c_str(), R_OK) == 0)
            return candidate;
    }
    return {};
}

inline std::filesystem::path installedCore(
    const std::vector<std::filesystem::path>& coreDirectories,
    const std::string& platform) {
    for (const auto& directory : coreDirectories) {
        const auto core = installedCore(directory, platform);
        if (!core.empty()) return core;
    }
    return {};
}

inline std::string profileForPlatform(const std::string& platform) {
    if (platform == "gb" || platform == "gbc") return platform;
    if (platform == "gba" || platform == "nes" || platform == "snes" ||
        platform == "genesis" || platform == "ngp" || platform == "ngpc" ||
        platform == "arcade")
        return platform;
    return {};
}

} // namespace KiddosGames
