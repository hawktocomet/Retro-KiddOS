// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace KiddosServices {

struct DeviceInformation {
    bool deviceNameAvailable = false;
    std::string deviceName;
    bool versionAvailable = false;
    std::string version;
    bool batteryAvailable = false;
    int batteryPercent = -1;
    bool charging = false;
    bool storageAvailable = false;
    std::uint64_t storageTotalBytes = 0;
    std::uint64_t storageFreeBytes = 0;
    bool mediaAreaAvailable = false;
    std::uint64_t mediaTotalBytes = 0;
    std::uint64_t mediaFreeBytes = 0;
    bool countsAvailable = false;
    std::array<std::size_t, 4> contentCounts{};
};

DeviceInformation readDeviceInformation();

} // namespace KiddosServices
