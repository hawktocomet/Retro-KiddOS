// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "DeviceInfoService.hpp"

#include "BatteryService.hpp"
#include "LibraryData.hpp"

#include <array>
#include <filesystem>
#include <sys/statvfs.h>
#include <unistd.h>

namespace KiddosServices {
namespace {

bool readFilesystem(const char* path, std::uint64_t& total,
                    std::uint64_t& available) {
    struct statvfs usage{};
    if (statvfs(path, &usage) != 0) return false;
    const auto blockSize = static_cast<std::uint64_t>(usage.f_frsize);
    total = static_cast<std::uint64_t>(usage.f_blocks) * blockSize;
    available = static_cast<std::uint64_t>(usage.f_bavail) * blockSize;
    return total > 0;
}

} // namespace

DeviceInformation readDeviceInformation() {
    DeviceInformation info;
    char hostname[256]{};
    if (gethostname(hostname, sizeof(hostname) - 1) == 0 && hostname[0]) {
        info.deviceNameAvailable = true;
        info.deviceName = hostname;
    }
#ifdef KIDDOS_VERSION
    info.versionAvailable = true;
    info.version = KIDDOS_VERSION;
#endif
    const auto battery = readBattery();
    info.batteryAvailable = battery.capacityValid;
    info.batteryPercent = battery.percent;
    info.charging = battery.externalPower;

    info.storageAvailable = readFilesystem(
        "/storage", info.storageTotalBytes, info.storageFreeBytes);
    info.mediaAreaAvailable = readFilesystem(
        "/storage/roms", info.mediaTotalBytes, info.mediaFreeBytes);

    const std::filesystem::path roms = "/storage/roms";
    std::error_code error;
    if (std::filesystem::is_directory(roms, error) && !error) {
        const std::vector<std::filesystem::path> cores = {
            "/storage/cores", "/usr/lib/libretro"
        };
        const std::array<KiddosLibrary::Category, 4> categories = {
            KiddosLibrary::Category::Games, KiddosLibrary::Category::Movies,
            KiddosLibrary::Category::Music, KiddosLibrary::Category::TVShows
        };
        for (std::size_t index = 0; index < categories.size(); ++index)
            info.contentCounts[index] = KiddosLibrary::discover(
                roms, categories[index], cores).size();
        info.countsAvailable = true;
    }
    return info;
}

} // namespace KiddosServices
