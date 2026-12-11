// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "DisplayScaling.hpp"

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace KiddosGames {

enum class GameScreenEffect {
    Clean,
    Soft,
    LcdGrid,
    Scanlines,
    LightweightCrt
};

enum class GameBoyPalette { GbcColorized, ClassicGreen, Grayscale };
enum class ArcadeOrientation { Horizontal, Vertical };

struct GameDisplayProfile {
    bool bezelEnabled = false;
    GameScreenEffect effect = GameScreenEffect::LcdGrid;
    KiddosDisplay::Scaling screenScaling = KiddosDisplay::Scaling::Stretch;
    GameBoyPalette gameBoyPalette = GameBoyPalette::GbcColorized;
    ArcadeOrientation arcadeOrientation = ArcadeOrientation::Horizontal;
};

struct GameDisplayPlatform {
    std::string id;
    std::string title;
};

class GameDisplayProfileStore {
public:
    explicit GameDisplayProfileStore(std::filesystem::path path =
        "/storage/.config/kiddos/game-display-profiles.conf")
        : path_(std::move(path)) {}

    static const std::vector<GameDisplayPlatform>& platforms();
    static GameDisplayProfile defaultsFor(const std::string& platform);
    static bool supportsGameBoyPalette(const std::string& platform);
    static const char* effectName(GameScreenEffect value);
    static const char* scalingName(KiddosDisplay::Scaling value);
    static const char* paletteName(GameBoyPalette value);
    static const char* arcadeOrientationName(ArcadeOrientation value);
    static const char* shaderPath(GameScreenEffect value);
    static std::string gameBoyCoreOptions(GameBoyPalette value);
    static std::string overrideGameBoyCoreOptions(
        const std::string& existing, GameBoyPalette value);

    bool profileForPlatform(const std::string& platform,
                            GameDisplayProfile& profile) const;
    bool migrateLegacyScalingPreferences() const;
    bool setProfileForPlatform(const std::string& platform,
                               const GameDisplayProfile& profile) const;

private:
    std::filesystem::path path_;
};

} // namespace KiddosGames
