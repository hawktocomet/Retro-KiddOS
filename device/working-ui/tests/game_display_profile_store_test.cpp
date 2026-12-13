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
    assert(gb.screenScaling == KiddosDisplay::Scaling::Stretch);
    assert(gb.gameBoyPalette == KiddosGames::GameBoyPalette::GbcColorized);

    gb.bezelEnabled = true;
    gb.effect = KiddosGames::GameScreenEffect::LightweightCrt;
    gb.screenScaling = KiddosDisplay::Scaling::Stretch;
    gb.gameBoyPalette = KiddosGames::GameBoyPalette::Grayscale;
    assert(store.setProfileForPlatform("gb", gb));
    KiddosGames::GameDisplayProfile restored;
    assert(store.profileForPlatform("gb", restored));
    assert(restored.bezelEnabled);
    assert(restored.effect == KiddosGames::GameScreenEffect::LightweightCrt);
    assert(restored.screenScaling == KiddosDisplay::Scaling::Stretch);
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
    snes.screenScaling = KiddosDisplay::Scaling::Stretch;
    assert(store.setProfileForPlatform("snes", snes));
    KiddosGames::GameDisplayProfile bezelFill;
    assert(store.profileForPlatform("snes", bezelFill));
    assert(bezelFill.bezelEnabled &&
           bezelFill.screenScaling == KiddosDisplay::Scaling::Stretch);

    {
        std::ofstream legacy(path, std::ios::trunc);
        legacy << "KIDDOS_GAME_DISPLAY_PROFILES_V1\n";
        for (const auto& platform : platforms) {
            const bool gb = platform.id == "gb";
            legacy << "platform \"" << platform.id << "\" \""
                   << (gb ? "on" : "off") << "\" \""
                   << (gb ? "scanlines" : "lcd-grid") << "\" \""
                   << (gb ? "integer" : "fill-square") << "\" \""
                   << (gb ? "grayscale" : "gbc") << "\"\n";
        }
    }
    assert(store.profileForPlatform("arcade", restored));
    assert(restored.screenScaling == KiddosDisplay::Scaling::Stretch);
    assert(store.profileForPlatform("gb", restored));
    assert(restored.bezelEnabled &&
           restored.effect == KiddosGames::GameScreenEffect::Scanlines &&
           restored.screenScaling == KiddosDisplay::Scaling::Fit &&
           restored.gameBoyPalette == KiddosGames::GameBoyPalette::Grayscale);
    assert(store.migrateLegacyPreferences());
    {
        std::ifstream migrated(path);
        const std::string contents((std::istreambuf_iterator<char>(migrated)),
                                   std::istreambuf_iterator<char>());
        assert(contents.find("\"integer\"") == std::string::npos);
        assert(contents.find("\"maximum-fit\"") != std::string::npos);
        assert(contents.find("\"scanlines\"") != std::string::npos);
        assert(contents.find("\"grayscale\"") != std::string::npos);
        assert(contents.find("\"fill-square\"") != std::string::npos);
    }
    assert(store.profileForPlatform("gb", restored));
    assert(restored.bezelEnabled &&
           restored.effect == KiddosGames::GameScreenEffect::Scanlines &&
           restored.screenScaling == KiddosDisplay::Scaling::Fit &&
           restored.gameBoyPalette == KiddosGames::GameBoyPalette::Grayscale);
    assert(store.profileForPlatform("arcade", restored));
    restored.bezelEnabled = true;
    assert(store.setProfileForPlatform("arcade", restored));
    assert(store.profileForPlatform("arcade", bezelFill));
    assert(bezelFill.bezelEnabled);
    assert(store.profileForPlatform("gb", restored));
    assert(restored.bezelEnabled &&
           restored.effect == KiddosGames::GameScreenEffect::Scanlines &&
           restored.screenScaling == KiddosDisplay::Scaling::Fit &&
           restored.gameBoyPalette == KiddosGames::GameBoyPalette::Grayscale);
    {
        std::ifstream migrated(path);
        std::string magic;
        std::getline(migrated, magic);
        assert(magic == "KIDDOS_GAME_DISPLAY_PROFILES_V2");
    }

    // V2 migration converts a stored vertical Arcade preference to the
    // fixed horizontal configuration without changing unrelated settings.
    {
        std::ofstream legacyV2(path, std::ios::trunc);
        legacyV2 << "KIDDOS_GAME_DISPLAY_PROFILES_V2\n";
        for (const auto& platform : platforms) {
            if (platform.id == "gb")
                legacyV2 << "platform \"gb\" \"on\" \"scanlines\" "
                            "\"integer\" \"grayscale\" \"horizontal\"\n";
            else if (platform.id == "arcade")
                legacyV2 << "platform \"arcade\" \"off\" \"clean\" "
                            "\"fill-square\" \"gbc\" \"vertical\"\n";
            else
                legacyV2 << "platform \"" << platform.id
                         << "\" \"off\" \"lcd-grid\" \"fill-square\" "
                            "\"gbc\" \"horizontal\"\n";
        }
    }
    assert(store.profileForPlatform("arcade", restored));
    assert(!restored.bezelEnabled &&
           restored.effect == KiddosGames::GameScreenEffect::Clean &&
           restored.screenScaling == KiddosDisplay::Scaling::Stretch);
    assert(store.migrateLegacyPreferences());
    assert(store.profileForPlatform("arcade", restored));
    assert(!restored.bezelEnabled &&
           restored.effect == KiddosGames::GameScreenEffect::Clean &&
           restored.screenScaling == KiddosDisplay::Scaling::Stretch);
    assert(store.profileForPlatform("gb", restored));
    assert(restored.bezelEnabled &&
           restored.effect == KiddosGames::GameScreenEffect::Scanlines &&
           restored.screenScaling == KiddosDisplay::Scaling::Fit &&
           restored.gameBoyPalette == KiddosGames::GameBoyPalette::Grayscale);
    {
        std::ifstream migrated(path);
        const std::string contents((std::istreambuf_iterator<char>(migrated)),
                                   std::istreambuf_iterator<char>());
        assert(contents.find("\"integer\"") == std::string::npos);
        assert(contents.find("\"vertical\"") == std::string::npos);
        assert(contents.find("platform \"arcade\" \"off\" \"clean\" "
                             "\"fill-square\" \"gbc\" \"horizontal\"") !=
               std::string::npos);
        assert(contents.find("platform \"gb\" \"on\" \"scanlines\" "
                             "\"maximum-fit\" \"grayscale\" \"horizontal\"") !=
               std::string::npos);
    }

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
