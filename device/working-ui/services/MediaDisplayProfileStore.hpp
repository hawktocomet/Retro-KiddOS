// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include "DisplayScaling.hpp"

#include <filesystem>
#include <string>
#include <utility>

namespace KiddosServices {

class MediaDisplayProfileStore {
public:
    explicit MediaDisplayProfileStore(std::filesystem::path path =
        "/storage/.config/kiddos/media-display-profiles.conf")
        : path_(std::move(path)) {}

    static bool supportedCategory(const std::string& category);
    bool scalingForCategory(const std::string& category,
                            KiddosDisplay::Scaling& scaling) const;
    bool setScalingForCategory(const std::string& category,
                               KiddosDisplay::Scaling scaling) const;

private:
    std::filesystem::path path_;
};

} // namespace KiddosServices
