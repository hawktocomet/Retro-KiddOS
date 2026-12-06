// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "DeviceInfoService.hpp"

#include "BatteryService.hpp"
#include "GamePlatform.hpp"
#include "LibraryData.hpp"

#include <array>
#include <cstdio>
#include <filesystem>
#include <sys/statvfs.h>
#include <unistd.h>

namespace KiddosServices {

std::vector<std::string> readDeviceInformation() {
    std::vector<std::string> lines;
    char name[256]{};
    lines.emplace_back(std::string("Device: ") +
        (gethostname(name, sizeof(name) - 1) == 0 && name[0]
            ? name : "Unavailable"));
#ifdef KIDDOS_VERSION
    lines.emplace_back(std::string("KiddOS version: ") + KIDDOS_VERSION);
#else
    lines.emplace_back("KiddOS version: Unavailable");
#endif

    const auto battery = readBattery();
    lines.emplace_back(battery.capacityValid
        ? "Battery: " + std::to_string(battery.percent) + "%" +
            (battery.externalPower ? " (charging)" : "")
        : "Battery: Unavailable");

    struct statvfs storage{};
    if (statvfs("/storage", &storage) == 0) {
        const double total = static_cast<double>(storage.f_blocks) *
            storage.f_frsize / (1024.0 * 1024.0 * 1024.0);
        const double available = static_cast<double>(storage.f_bavail) *
            storage.f_frsize / (1024.0 * 1024.0 * 1024.0);
        char line[128];
        std::snprintf(line, sizeof(line), "SD card: %.1f GiB total, %.1f GiB free",
                      total, available);
        lines.emplace_back(line);
    } else {
        lines.emplace_back("SD card: Unavailable");
    }

    const std::filesystem::path roms = "/storage/roms";
    const std::vector<std::filesystem::path> cores = {
        "/storage/cores", "/usr/lib/libretro"
    };
    const std::array<KiddosLibrary::Category, 4> categories = {
        KiddosLibrary::Category::Games, KiddosLibrary::Category::Movies,
        KiddosLibrary::Category::Music, KiddosLibrary::Category::TVShows
    };
    const char* labels[] = {"Installed games: ", "Installed movies: ",
        "Music playlists: ", "TV seasons: "};
    for (std::size_t index = 0; index < categories.size(); ++index) {
        const auto items = KiddosLibrary::discover(roms, categories[index], cores);
        lines.emplace_back(std::string(labels[index]) +
                           std::to_string(items.size()));
    }
    return lines;
}

} // namespace KiddosServices
