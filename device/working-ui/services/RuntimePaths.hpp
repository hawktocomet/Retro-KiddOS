// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>

namespace KiddosServices::RuntimePaths {

inline constexpr const char* kSystemUiAssetDirectory =
    "/usr/share/kiddos/ui-assets";
inline constexpr const char* kSystemWifiHelper =
    "/usr/libexec/kiddos/wifi-helper";

inline std::string uiAsset(const char* name) {
    const char* overrideDirectory = std::getenv("KIDDOS_UI_ASSET_OVERRIDE_DIR");
    if (overrideDirectory && *overrideDirectory) {
        const auto candidate = std::filesystem::path(overrideDirectory) / name;
        std::error_code error;
        if (std::filesystem::is_regular_file(candidate, error) && !error)
            return candidate.string();
    }
    return (std::filesystem::path(kSystemUiAssetDirectory) / name).string();
}

} // namespace KiddosServices::RuntimePaths
