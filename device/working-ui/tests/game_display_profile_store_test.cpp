// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/GameDisplayProfileStore.hpp"
#include "../services/GamePlatform.hpp"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <unistd.h>

namespace fs = std::filesystem;

int main() {
    char temporary[] = "/tmp/kiddos-game-display-profile-XXXXXX";
    char* directory = mkdtemp(temporary);
    assert(directory);
    const fs::path root(directory);
    const fs::path path = root / "settings/game-display-profiles.conf";
    KiddosGames::GameDisplayProfileStore store(path);

    const auto& platforms = KiddosGames::GameDisplayProfileStore::platforms();
    assert(platforms.size() == 9);
    for (const auto& platform : platforms) {
        bool registered = false;
        for (const auto& spec : KiddosGames::platforms())
            if (platform.id == spec.platform && platform.title == spec.title)
                registered = true;
        assert(registered);
    }
    assert(platforms.front().id == "gb");
    assert(std::any_of(platforms.begin(), platforms.end(),
        [](const auto& value) { return value.id == "genesis"; }));
    assert(std::string(KiddosGames::GameDisplayProfileStore::shaderPath(
        KiddosGames::GameScreenEffect::Clean)).empty());
    assert(std::string(KiddosGames::GameDisplayProfileStore::shaderPath(
        KiddosGames::GameScreenEffect::LcdGrid)) ==
        "/storage/.config/kiddos/retroarch/handheld-lcd.glslp");

    KiddosGames::GameDisplayProfile gb;
    assert(store.profileForPlatform("gb", gb));
    assert(!gb.bezelEnabled);
    assert(gb.effect == KiddosGames::GameScreenEffect::LcdGrid);
    assert(gb.screenSize == KiddosGames::GameScreenSize::FillSquare);
    assert(gb.gameBoyPalette == KiddosGames::GameBoyPalette::GbcColorized);

    gb.bezelEnabled = true;
    gb.effect = KiddosGames::GameScreenEffect::LightweightCrt;
    gb.screenSize = KiddosGames::GameScreenSize::IntegerScaling;
    gb.gameBoyPalette = KiddosGames::GameBoyPalette::Grayscale;
    assert(store.setProfileForPlatform("gb", gb));
    KiddosGames::GameDisplayProfile restored;
    assert(store.profileForPlatform("gb", restored));
    assert(restored.bezelEnabled);
    assert(restored.effect == KiddosGames::GameScreenEffect::LightweightCrt);
    assert(restored.screenSize == KiddosGames::GameScreenSize::IntegerScaling);
    assert(restored.gameBoyPalette == KiddosGames::GameBoyPalette::Grayscale);

    KiddosGames::GameDisplayProfile snes;
    assert(store.profileForPlatform("snes", snes));
    assert(snes.effect == KiddosGames::GameScreenEffect::LcdGrid);
    assert(!store.setProfileForPlatform("not-a-platform", snes));
    snes.gameBoyPalette = KiddosGames::GameBoyPalette::ClassicGreen;
    assert(!store.setProfileForPlatform("snes", snes));
    snes.gameBoyPalette = KiddosGames::GameBoyPalette::GbcColorized;
    snes.effect = static_cast<KiddosGames::GameScreenEffect>(5);
    assert(!store.setProfileForPlatform("snes", snes));
    snes.effect = KiddosGames::GameScreenEffect::LcdGrid;
    snes.bezelEnabled = true;
    snes.screenSize = KiddosGames::GameScreenSize::FillSquare;
    assert(!store.setProfileForPlatform("snes", snes));

    {
        std::ofstream unsupported(path, std::ios::trunc);
        unsupported << "KIDDOS_GAME_DISPLAY_PROFILES_V1\n"
                    << "platform \"gb\" \"off\" "
                    << "\"unknown\" \"fill-square\" "
                    << "\"gbc\"\n";
    }
    assert(!store.profileForPlatform("gb", restored));

    const auto classic =
        KiddosGames::GameDisplayProfileStore::overrideGameBoyCoreOptions(
            "gambatte_audio_resampler = \"sinc\"\n"
            "gambatte_gb_colorization = \"GBC\"\n"
            "gambatte_gb_internal_palette = \"GB - DMG\"\n"
            "gambatte_gb_colorization = \"GBC\"\n",
            KiddosGames::GameBoyPalette::ClassicGreen);
    assert(classic.find("gambatte_audio_resampler = \"sinc\"") !=
           std::string::npos);
    assert(classic.find("gambatte_gb_colorization = \"internal\"") !=
           std::string::npos);
    assert(classic.find("gambatte_gb_internal_palette = \"GB - DMG\"") !=
           std::string::npos);
    const auto first = classic.find("gambatte_gb_colorization =");
    assert(classic.find("gambatte_gb_colorization =", first + 1) ==
           std::string::npos);

    {
        std::ofstream corrupt(path, std::ios::trunc);
        corrupt << "not-a-profile\n";
    }
    assert(!store.profileForPlatform("gb", restored));
    assert(!store.setProfileForPlatform("gb", gb));

    fs::remove_all(root);
    return 0;
}
