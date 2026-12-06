// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <utility>

namespace KiddosGames {

enum class VisualStyle { UseSystemDefault, Original };

class GameVisualStyleStore {
public:
    explicit GameVisualStyleStore(std::filesystem::path path =
        "/storage/.config/kiddos/game-visual-styles.conf")
        : path_(std::move(path)) {}

    bool overrideForGame(const std::string& relativePath,
                         VisualStyle& style) const;
    bool setOverrideForGame(const std::string& relativePath,
                            VisualStyle style) const;
    static VisualStyle systemDefaultFor(const std::string& platformGroup);

private:
    std::filesystem::path path_;
    bool load(std::map<std::string, VisualStyle>& games) const;
    bool save(const std::map<std::string, VisualStyle>& games) const;
};

} // namespace KiddosGames
