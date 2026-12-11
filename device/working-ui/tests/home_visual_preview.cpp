// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/ArtworkGrid.hpp"
#include "../ui/HomeHeaderLayout.hpp"
#include "../app/ParentCenter.hpp"
#include "../services/GameDisplayProfileStore.hpp"
#include "../screens/MusicTransportLayout.hpp"
#include "../services/MusicLauncher.hpp"
#include "../ui/UI.hpp"

#include <array>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <string>

Text makeText(SDL_Renderer* renderer, TTF_Font* font,
              const char* value, SDL_Color color) {
    Text text;
    if (!value || !*value) return text;
    SDL_Surface* surface = TTF_RenderUTF8_Blended(font, value, color);
    if (!surface) return text;
    text.w = surface->w;
    text.h = surface->h;
    text.texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    return text;
}

void destroyText(Text& text) {
    if (text.texture) SDL_DestroyTexture(text.texture);
    text.texture = nullptr;
    text.w = 0;
    text.h = 0;
}

void drawText(SDL_Renderer* renderer, const Text& text, int centerX, int y) {
    if (!text.texture) return;
    const SDL_Rect destination{centerX - text.w / 2, y, text.w, text.h};
    SDL_RenderCopy(renderer, text.texture, nullptr, &destination);
}

void drawTextAt(SDL_Renderer* renderer, TTF_Font* font,
                const std::string& value, int x, int y, SDL_Color color) {
    Text text = makeText(renderer, font, value.c_str(), color);
    if (text.texture) {
        const SDL_Rect destination{x, y, text.w, text.h};
        SDL_RenderCopy(renderer, text.texture, nullptr, &destination);
    }
    destroyText(text);
}

void drawHardwareNotice(UI&) {}

void drawSimplePanel(UI& ui) {
    SDL_SetRenderDrawColor(ui.renderer, ui.palette.background.r,
        ui.palette.background.g, ui.palette.background.b, 255);
    SDL_RenderClear(ui.renderer);
}

namespace KiddosServices {
bool musicPaused() { return false; }
}

bool headerFits(UI& ui, KiddosUI::HeaderContext context) {
    const auto hints = KiddosUI::headerHints(context);
    const int hintWidth =
        KiddosUI::HomeHeaderLayout::secondSeparatorX -
        KiddosUI::HomeHeaderLayout::hintTextX - 4;
    const auto hintFits = [&](const KiddosUI::HeaderHint& hint, int row) {
        return !hint.label || !*hint.label ||
            (ui.headerHintLabels[row].texture &&
             ui.headerHintLabels[row].w <= hintWidth &&
             (!ui.headerHintSecondLines[row].texture ||
              ui.headerHintSecondLines[row].w <= hintWidth));
    };
    return ui.headerClockText.texture &&
        ui.headerClockText.w <= 180 &&
        ui.headerClockPeriod.texture &&
        hintFits(hints.first, 0) && hintFits(hints.second, 1) &&
        ui.headerWifiStateText.texture &&
        ui.headerWifiStateText.w <= 72 &&
        ui.headerBatteryPercentText.texture &&
        ui.headerBatteryPercentText.w <= 72 &&
        ui.homeBrandingBadgeSource &&
        ui.homeBrandingBadgeSource->w == 3 * ui.homeBrandingBadgeSource->h;
}

namespace {

SDL_Texture* loadTexture(SDL_Renderer* renderer, const std::string& path) {
    SDL_Texture* texture = IMG_LoadTexture(renderer, path.c_str());
    if (!texture)
        std::fprintf(stderr, "Could not load preview asset %s: %s\n",
                     path.c_str(), IMG_GetError());
    return texture;
}

bool renderTheme(int themeIndex, const std::string& fontPath,
                 const std::string& assetRoot,
                 const std::string& contentRoot,
                 const std::string& outputPath) {
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(
        0, 720, 720, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* renderer = surface
        ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    if (!surface || !renderer) {
        std::fprintf(stderr, "Could not create Home preview renderer: %s\n",
                     SDL_GetError());
        if (renderer) SDL_DestroyRenderer(renderer);
        if (surface) SDL_FreeSurface(surface);
        return false;
    }

    UI ui;
    ui.renderer = renderer;
    const std::filesystem::path approvedBezelRoot =
        std::filesystem::path(assetRoot).parent_path().parent_path().parent_path() /
        "design/kiddos-bezels";
    (void)setenv("KIDDOS_BEZEL_PREVIEW_ROOT",
                 approvedBezelRoot.c_str(), 1);
    ui.themeIndex = themeIndex;
    ui.palette = kiddosThemePalette(themeIndex);
    ui.headingFont = TTF_OpenFont(fontPath.c_str(), 38);
    ui.labelFont = TTF_OpenFont(fontPath.c_str(), 20);
    ui.parentLibraryFont = TTF_OpenFont(fontPath.c_str(), 28);
    ui.footerFont = TTF_OpenFont(fontPath.c_str(), 17);
    ui.musicTitleFont = TTF_OpenFont(fontPath.c_str(), 30);
    if (!ui.headingFont || !ui.labelFont || !ui.parentLibraryFont ||
        !ui.footerFont || !ui.musicTitleFont) {
        std::fprintf(stderr, "Could not load KiddOS Cabin font: %s\n",
                     TTF_GetError());
        return false;
    }

    ui.homeBrandingBadgeSource = IMG_Load(
        (assetRoot + "/branding/kiddos-home-badge.png").c_str());
    ui.gameDisplayBezelPreview = loadTexture(renderer,
        assetRoot + "/bezels/kiddos-minimal-bezel.png");
    ui.controllerMoveIcon = loadTexture(renderer,
        assetRoot + "/tabler-icons/arrows-move.png");
    ui.controllerSelectIcon = loadTexture(renderer,
        assetRoot + "/tabler-icons/circle-letter-a.png");
    const std::array<std::string, 4> iconNames = {
        "games.png", "movies.png", "music.png", "tv-shows.png"
    };
    const std::array<std::string, 4> artPaths = {
        contentRoot + "/gb/Bubble Bobble.png",
        contentRoot + "/movies/Totoro.png",
        contentRoot + "/music/Yoshis Island/cover.png",
        contentRoot + "/tvshows/Pokemon Master Journeys/poster.png"
    };
    for (int index = 0; index < 4; ++index) {
        ui.homeIcons[index] = loadTexture(renderer,
            assetRoot + "/cc0-icons/" + iconNames[index]);
        if (ui.homeIcons[index])
            SDL_SetTextureColorMod(ui.homeIcons[index], ui.palette.accent.r,
                ui.palette.accent.g, ui.palette.accent.b);
        ui.homeArtwork[index] = loadTexture(renderer, artPaths[index]);
        ui.homeAvailable[index] = true;
        ui.homeChooseMode[index] = false;
        ui.homeLabels[index] = makeText(renderer, ui.labelFont,
            index == 0 ? "GAMES" : index == 1 ? "MOVIES" :
            index == 2 ? "MUSIC" : "TV SHOWS", ui.palette.text);
    }
    const std::array<std::string, 9> parentIconPaths = {
        assetRoot + "/cc0-icons/games.png",
        assetRoot + "/cc0-icons/movies.png",
        assetRoot + "/cc0-icons/music.png",
        assetRoot + "/cc0-icons/tv-shows.png",
        assetRoot + "/tabler-icons/settings.png",
        assetRoot + "/tabler-icons/settings.png",
        assetRoot + "/tabler-icons/settings.png",
        assetRoot + "/tabler-icons/lock.png",
        assetRoot + "/tabler-icons/settings.png"
    };
    for (int index = 0; index < 9; ++index) {
        ui.parentMenuIcons[index] = loadTexture(renderer,
            parentIconPaths[static_cast<std::size_t>(index)]);
        if (ui.parentMenuIcons[index])
            SDL_SetTextureColorMod(ui.parentMenuIcons[index],
                ui.palette.accent.r, ui.palette.accent.g,
                ui.palette.accent.b);
    }
    ui.wifi.powerKnown = true;
    ui.wifi.powered = false;
    ui.status.batteryPercent = 85;
    ui.status.externalPower = false;
    ui.menuHeading = makeText(renderer, ui.headingFont,
        "SYSTEM MENU", ui.palette.text);
    ui.menuItems[0] = makeText(renderer, ui.parentLibraryFont,
        "Parent Mode", ui.palette.text);
    ui.menuItems[1] = makeText(renderer, ui.parentLibraryFont,
        "Shut Down", ui.palette.text);
    ui.parentHeading = makeText(renderer, ui.headingFont,
        "PARENT CENTER", ui.palette.text);
    ui.musicNowPlayingSection = makeText(renderer, ui.footerFont,
        "NOW PLAYING", ui.palette.muted);
    ui.musicNowPlayingTitle = makeText(renderer, ui.musicTitleFont,
        "Yoshi's Island Adventure", ui.palette.text);
    ui.musicNowPlayingArtist = makeText(renderer, ui.footerFont,
        "KiddOS Test Playlist", ui.palette.muted);
    ui.musicNowPlayingCount = makeText(renderer, ui.footerFont,
        "TRACK 03 OF 12", ui.palette.muted);
    ui.musicNowPlayingElapsed = makeText(renderer, ui.footerFont,
        "1:24", ui.palette.muted);
    ui.musicNowPlayingDuration = makeText(renderer, ui.footerFont,
        "3:42", ui.palette.muted);
    ui.musicProgress = 0.38;
    ui.musicProgressKnown = true;
    ui.musicShuffleEnabled = true;
    ui.musicArtwork = loadTexture(renderer, artPaths[2]);
    constexpr const char* musicGlyphs[] = {"X", "L", "A", "R", "START", "B"};
    for (int index = 0; index < 6; ++index)
        ui.musicButtonGlyphs[index] = makeText(renderer, ui.footerFont,
            musicGlyphs[index], ui.palette.text);
    ui.wifiHeading = makeText(renderer, ui.headingFont,
        "WI-FI SETTINGS", ui.palette.text);
    ui.wifi.powerKnown = true;
    ui.wifi.powered = false;
    ui.wifi.listMessage = "SCAN FOR NETWORKS";

    bool resourcesReady = ui.homeBrandingBadgeSource && ui.controllerMoveIcon &&
        ui.controllerSelectIcon;
    for (int index = 0; index < 4; ++index)
        resourcesReady = resourcesReady && ui.homeIcons[index] &&
            ui.homeArtwork[index] && ui.homeLabels[index].texture;

    for (int index = 0; index < 9; ++index)
        resourcesReady = resourcesReady && ui.parentMenuIcons[index];
    resourcesReady = resourcesReady && ui.musicArtwork;

    if (!resourcesReady) {
        std::fprintf(stderr,
            "Preview setup assets: badge=%d move=%d select=%d home=%d/%d/%d/%d "
            "menu=%d/%d/%d/%d/%d/%d/%d/%d/%d music=%d\n",
            ui.homeBrandingBadgeSource != nullptr,
            ui.controllerMoveIcon != nullptr,
            ui.controllerSelectIcon != nullptr,
            ui.homeIcons[0] != nullptr, ui.homeIcons[1] != nullptr,
            ui.homeIcons[2] != nullptr, ui.homeIcons[3] != nullptr,
            ui.parentMenuIcons[0] != nullptr, ui.parentMenuIcons[1] != nullptr,
            ui.parentMenuIcons[2] != nullptr, ui.parentMenuIcons[3] != nullptr,
            ui.parentMenuIcons[4] != nullptr, ui.parentMenuIcons[5] != nullptr,
            ui.parentMenuIcons[6] != nullptr, ui.parentMenuIcons[7] != nullptr,
            ui.parentMenuIcons[8] != nullptr, ui.musicArtwork != nullptr);
        for (int index = 0; index < 4; ++index)
            std::fprintf(stderr, "Preview slot %d: artwork=%d label=%d\n",
                index, ui.homeArtwork[index] != nullptr,
                ui.homeLabels[index].texture != nullptr);
    }

    if (resourcesReady) {
        drawHome(ui, 0);
        const bool headerValid = ui.headerWifiStateValue == "Off" &&
            !ui.headerClockValue.empty() && ui.headerClockPeriodValue.size() == 2 &&
            headerFits(ui, KiddosUI::HeaderContext::Home);
        if (!headerValid)
            std::fprintf(stderr,
                "Preview Home header state: wifi='%s' clock='%s' period='%s' "
                "clockWidth=%d periodTexture=%d hints=(%d,%d)/(%d,%d) "
                "wifiWidth=%d batteryWidth=%d badge=%dx%d\n",
                ui.headerWifiStateValue.c_str(), ui.headerClockValue.c_str(),
                ui.headerClockPeriodValue.c_str(), ui.headerClockText.w,
                ui.headerClockPeriod.texture != nullptr,
                ui.headerHintLabels[0].w,
                ui.headerHintSecondLines[0].w,
                ui.headerHintLabels[1].w,
                ui.headerHintSecondLines[1].w,
                ui.headerWifiStateText.w,
                ui.headerBatteryPercentText.w,
                ui.homeBrandingBadgeSource ? ui.homeBrandingBadgeSource->w : 0,
                ui.homeBrandingBadgeSource ? ui.homeBrandingBadgeSource->h : 0);
        resourcesReady = headerValid;
        const std::string themeName = kKiddosThemeNames[
            static_cast<std::size_t>(themeIndex)];
        const std::string previewRoot = outputPath.substr(
            0, outputPath.find_last_of('/'));
        const auto saveNamed = [&](const std::string& name) {
            SDL_RenderPresent(renderer);
            const std::string path = previewRoot + "/" + name + "-" +
                themeName + ".png";
            if (IMG_SavePNG(surface, path.c_str()) != 0) {
                std::fprintf(stderr, "Could not save preview %s: %s\n",
                             path.c_str(), IMG_GetError());
                return false;
            }
            return true;
        };
        resourcesReady = resourcesReady && saveNamed("home");

        struct GridPreview {
            const char* name;
            KiddosUI::HeaderContext context;
            int iconIndex;
        };
        const GridPreview grids[] = {
            {"games", KiddosUI::HeaderContext::Games, 0},
            {"movies", KiddosUI::HeaderContext::Movies, 1},
            {"tv-shows", KiddosUI::HeaderContext::TVShows, 3},
            {"music", KiddosUI::HeaderContext::Music, 2}
        };
        KiddosUI::ArtworkTileCaption captions[4]{};
        for (int index = 0; index < 4; ++index)
            captions[index] = {ui.homeLabels[index].texture,
                ui.homeLabels[index].w, ui.homeLabels[index].h};
        for (const auto& grid : grids) {
            drawSimplePanel(ui);
            drawSharedHeader(ui, grid.context);
            KiddosUI::drawArtworkGrid(renderer, ui.homeArtwork, captions,
                0, 4, 1, ui.homeSelectionFrame, 0, ui.palette.panel,
                {ui.palette.background.r, ui.palette.background.g,
                 ui.palette.background.b, 224}, ui.palette.accent,
                ui.palette.background);
            KiddosUI::drawArtworkGridCategoryIcons(renderer,
                ui.homeIcons[grid.iconIndex], 0, 4, 0,
                {ui.palette.background.r, ui.palette.background.g,
                 ui.palette.background.b, 220});
            resourcesReady = resourcesReady && saveNamed(grid.name);
        }

        drawNowPlaying(ui);
        resourcesReady = resourcesReady && saveNamed("now-playing");
        drawSystemMenu(ui, 0);
        resourcesReady = resourcesReady && saveNamed("start-menu");
        drawParentCenter(ui, 4);
        resourcesReady = resourcesReady && saveNamed("parent-center");
        drawParentAudio(ui, 80, 70, 0);
        resourcesReady = resourcesReady && saveNamed("parent-settings");
        drawWifiSettings(ui);
        resourcesReady = resourcesReady && saveNamed("wifi-settings");

        const auto profileRoot = std::filesystem::path(previewRoot) /
            ("profile-config-" + themeName);
        ParentCenterController platformList("/tmp/kiddos-preview-roms",
                                             profileRoot);
        resourcesReady = resourcesReady &&
            platformList.openGameDisplaySettings();
        drawParentSystemVisualStyles(ui, platformList);
        resourcesReady = resourcesReady &&
            saveNamed("game-visual-platforms");

        const auto& supportedVisualPlatforms =
            KiddosGames::GameDisplayProfileStore::platforms();
        const std::array<const char*, 8> bezelPlatforms = {
            "gb", "gbc", "gba", "nes", "snes", "genesis", "ngp", "ngpc"
        };
        for (const char* platformId : bezelPlatforms) {
            const auto platform = std::find_if(
                supportedVisualPlatforms.begin(),
                supportedVisualPlatforms.end(),
                [platformId](const auto& item) {
                    return item.id == platformId;
                });
            if (platform == supportedVisualPlatforms.end()) {
                resourcesReady = false;
                continue;
            }
            KiddosGames::GameDisplayProfile profile =
                KiddosGames::GameDisplayProfileStore::defaultsFor(platformId);
            profile.bezelEnabled = true;
            profile.effect = KiddosGames::GameScreenEffect::Clean;
            profile.screenScaling = KiddosDisplay::Scaling::Fit;
            KiddosGames::GameDisplayProfileStore store(
                profileRoot / "game-display-profiles.conf");
            resourcesReady = resourcesReady &&
                store.setProfileForPlatform(platformId, profile);
            ParentCenterController editor("/tmp/kiddos-preview-roms",
                                           profileRoot);
            const int platformIndex = static_cast<int>(
                platform - supportedVisualPlatforms.begin());
            resourcesReady = resourcesReady &&
                editor.openGameDisplaySettings();
            editor.moveGameDisplayPlatform(platformIndex);
            resourcesReady = resourcesReady &&
                editor.selectGameDisplayPlatform();
            drawParentSystemVisualStyles(ui, editor);
            resourcesReady = resourcesReady && saveNamed(
                std::string("game-visual-bezel-") + platformId);
        }

        const std::array<KiddosLibrary::Category, 2> mediaCategories = {
            KiddosLibrary::Category::Movies,
            KiddosLibrary::Category::TVShows
        };
        const std::array<const char*, 2> mediaNames = {"movies", "tv"};
        const std::array<KiddosDisplay::Scaling, 2> mediaScalingModes = {
            KiddosDisplay::Scaling::Fit,
            KiddosDisplay::Scaling::Stretch
        };
        const std::array<const char*, 2> mediaScalingNames = {
            "fit", "stretch"
        };
        for (std::size_t categoryIndex = 0;
             categoryIndex < mediaCategories.size(); ++categoryIndex) {
            for (std::size_t modeIndex = 0;
                 modeIndex < mediaScalingModes.size(); ++modeIndex) {
                KiddosServices::MediaDisplayProfileStore mediaStore(
                    profileRoot / "media-display-profiles.conf");
                const std::string categoryKey = categoryIndex == 0
                    ? "movies" : "tvshows";
                resourcesReady = resourcesReady &&
                    mediaStore.setScalingForCategory(
                        categoryKey, mediaScalingModes[modeIndex]);
                ParentCenterController editor("/tmp/kiddos-preview-roms",
                                               profileRoot);
                resourcesReady = resourcesReady &&
                    editor.openMediaDisplaySettings(
                        mediaCategories[categoryIndex]);
                drawParentMediaDisplay(ui, editor);
                resourcesReady = resourcesReady && saveNamed(
                    std::string(mediaNames[categoryIndex]) + "-scaling-" +
                    mediaScalingNames[modeIndex]);
            }
        }

        const std::array<KiddosGames::GameScreenEffect, 5> effects = {
            KiddosGames::GameScreenEffect::Clean,
            KiddosGames::GameScreenEffect::Soft,
            KiddosGames::GameScreenEffect::LcdGrid,
            KiddosGames::GameScreenEffect::Scanlines,
            KiddosGames::GameScreenEffect::LightweightCrt
        };
        const std::array<const char*, 5> effectNames = {
            "clean", "soft", "lcd-grid", "scanlines", "lightweight-crt"
        };
        for (std::size_t index = 0; index < effects.size(); ++index) {
            KiddosGames::GameDisplayProfile profile =
                KiddosGames::GameDisplayProfileStore::defaultsFor("gb");
            profile.bezelEnabled = true;
            profile.effect = effects[index];
            profile.screenScaling = KiddosDisplay::Scaling::Fit;
            profile.gameBoyPalette = KiddosGames::GameBoyPalette::Grayscale;
            KiddosGames::GameDisplayProfileStore store(
                profileRoot / "game-display-profiles.conf");
            resourcesReady = resourcesReady &&
                store.setProfileForPlatform("gb", profile);
            ParentCenterController editor("/tmp/kiddos-preview-roms",
                                           profileRoot);
            resourcesReady = resourcesReady &&
                editor.openGameDisplaySettings() &&
                editor.selectGameDisplayPlatform();
            drawParentSystemVisualStyles(ui, editor);
            resourcesReady = resourcesReady && saveNamed(
                std::string("game-visual-") + effectNames[index]);
        }

        const std::array<KiddosDisplay::Scaling, 2> scalingModes = {
            KiddosDisplay::Scaling::Fit,
            KiddosDisplay::Scaling::Stretch
        };
        const std::array<const char*, 2> scalingNames = {
            "fit", "stretch"
        };
        for (std::size_t index = 0; index < scalingModes.size(); ++index) {
            KiddosGames::GameDisplayProfile profile =
                KiddosGames::GameDisplayProfileStore::defaultsFor("gb");
            profile.bezelEnabled = false;
            profile.effect = KiddosGames::GameScreenEffect::Clean;
            profile.screenScaling = scalingModes[index];
            KiddosGames::GameDisplayProfileStore store(
                profileRoot / "game-display-profiles.conf");
            resourcesReady = resourcesReady &&
                store.setProfileForPlatform("gb", profile);
            ParentCenterController editor("/tmp/kiddos-preview-roms",
                                           profileRoot);
            resourcesReady = resourcesReady &&
                editor.openGameDisplaySettings() &&
                editor.selectGameDisplayPlatform();
            drawParentSystemVisualStyles(ui, editor);
            resourcesReady = resourcesReady && saveNamed(
                std::string("game-visual-scaling-") + scalingNames[index]);
        }

        const std::array<KiddosGames::GameBoyPalette, 3> palettes = {
            KiddosGames::GameBoyPalette::GbcColorized,
            KiddosGames::GameBoyPalette::ClassicGreen,
            KiddosGames::GameBoyPalette::Grayscale
        };
        const std::array<const char*, 3> paletteNames = {
            "gbc", "classic-green", "grayscale"
        };
        for (std::size_t index = 0; index < palettes.size(); ++index) {
            KiddosGames::GameDisplayProfile profile =
                KiddosGames::GameDisplayProfileStore::defaultsFor("gb");
            profile.bezelEnabled = false;
            profile.effect = KiddosGames::GameScreenEffect::Clean;
            profile.screenScaling = KiddosDisplay::Scaling::Fit;
            profile.gameBoyPalette = palettes[index];
            KiddosGames::GameDisplayProfileStore store(
                profileRoot / "game-display-profiles.conf");
            resourcesReady = resourcesReady &&
                store.setProfileForPlatform("gb", profile);
            ParentCenterController editor("/tmp/kiddos-preview-roms",
                                           profileRoot);
            resourcesReady = resourcesReady &&
                editor.openGameDisplaySettings() &&
                editor.selectGameDisplayPlatform();
            drawParentSystemVisualStyles(ui, editor);
            resourcesReady = resourcesReady && saveNamed(
                std::string("game-visual-palette-") + paletteNames[index]);
        }

        const auto arcadePlatform = std::find_if(
            supportedVisualPlatforms.begin(), supportedVisualPlatforms.end(),
            [](const auto& platform) { return platform.id == "arcade"; });
        const std::array<KiddosGames::ArcadeOrientation, 2>
            arcadeOrientations = {
                KiddosGames::ArcadeOrientation::Horizontal,
                KiddosGames::ArcadeOrientation::Vertical
            };
        const std::array<const char*, 2> arcadeOrientationNames = {
            "horizontal", "vertical"
        };
        if (arcadePlatform == supportedVisualPlatforms.end()) {
            resourcesReady = false;
        } else {
            const auto arcadeIndex = static_cast<int>(
                arcadePlatform - supportedVisualPlatforms.begin());
            for (std::size_t index = 0;
                 index < arcadeOrientations.size(); ++index) {
                KiddosGames::GameDisplayProfile profile =
                    KiddosGames::GameDisplayProfileStore::defaultsFor(
                        "arcade");
                profile.bezelEnabled = true;
                profile.effect = KiddosGames::GameScreenEffect::Clean;
                profile.screenScaling =
                    KiddosDisplay::Scaling::Fit;
                profile.arcadeOrientation = arcadeOrientations[index];
                KiddosGames::GameDisplayProfileStore store(
                    profileRoot / "game-display-profiles.conf");
                resourcesReady = resourcesReady &&
                    store.setProfileForPlatform("arcade", profile);
                ParentCenterController editor("/tmp/kiddos-preview-roms",
                                               profileRoot);
                editor.openGameDisplaySettings();
                editor.moveGameDisplayPlatform(arcadeIndex);
                resourcesReady = resourcesReady &&
                    editor.selectGameDisplayPlatform();
                drawParentSystemVisualStyles(ui, editor);
                resourcesReady = resourcesReady && saveNamed(
                    std::string("game-visual-arcade-") +
                    arcadeOrientationNames[index]);
            }
        }

        const KiddosUI::HeaderContext contexts[] = {
            KiddosUI::HeaderContext::Home,
            KiddosUI::HeaderContext::Games,
            KiddosUI::HeaderContext::Movies,
            KiddosUI::HeaderContext::TVShows,
            KiddosUI::HeaderContext::Music,
            KiddosUI::HeaderContext::MusicPlaylist,
            KiddosUI::HeaderContext::NowPlaying,
            KiddosUI::HeaderContext::Navigation,
            KiddosUI::HeaderContext::Adjust,
            KiddosUI::HeaderContext::Confirm,
            KiddosUI::HeaderContext::PinEntry,
            KiddosUI::HeaderContext::WifiSettings,
            KiddosUI::HeaderContext::WifiPassword,
            KiddosUI::HeaderContext::ForgetWifi
        };
        for (const auto context : contexts) {
            drawSimplePanel(ui);
            drawSharedHeader(ui, context);
            resourcesReady = resourcesReady && headerFits(ui, context);
        }
    }
    if (!resourcesReady)
        std::fprintf(stderr, "Home preview validation failed for theme %d\n",
                     themeIndex);

    destroyText(ui.headerClockText);
    destroyText(ui.headerClockPeriod);
    destroyText(ui.headerHintLabels[0]);
    destroyText(ui.headerHintLabels[1]);
    destroyText(ui.headerHintButtons[0]);
    destroyText(ui.headerHintButtons[1]);
    destroyText(ui.headerWifiStateText);
    destroyText(ui.headerBatteryPercentText);
    for (int index = 0; index < 4; ++index) {
        destroyText(ui.homeLabels[index]);
        if (ui.homeIcons[index]) SDL_DestroyTexture(ui.homeIcons[index]);
        if (ui.homeArtwork[index]) SDL_DestroyTexture(ui.homeArtwork[index]);
    }
    if (ui.homeBrandingBadge) SDL_DestroyTexture(ui.homeBrandingBadge);
    if (ui.gameDisplayBezelPreview)
        SDL_DestroyTexture(ui.gameDisplayBezelPreview);
    if (ui.homeBrandingBadgeSource) SDL_FreeSurface(ui.homeBrandingBadgeSource);
    if (ui.musicArtwork) SDL_DestroyTexture(ui.musicArtwork);
    for (int index = 0; index < 9; ++index)
        if (ui.parentMenuIcons[index]) SDL_DestroyTexture(ui.parentMenuIcons[index]);
    if (ui.controllerMoveIcon) SDL_DestroyTexture(ui.controllerMoveIcon);
    if (ui.controllerSelectIcon) SDL_DestroyTexture(ui.controllerSelectIcon);
    TTF_CloseFont(ui.headingFont);
    TTF_CloseFont(ui.musicTitleFont);
    TTF_CloseFont(ui.labelFont);
    TTF_CloseFont(ui.parentLibraryFont);
    TTF_CloseFont(ui.footerFont);
    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
    return resourcesReady;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 6) {
        std::fprintf(stderr,
            "usage: %s CABIN_BOLD ASSET_ROOT CONTENT_ROOT OUTPUT_DIR TIMEZONE_CONFIG\n",
            argv[0]);
        return 2;
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0 || TTF_Init() != 0 ||
        !(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG)) {
        std::fprintf(stderr, "SDL Home preview initialization failed: %s\n",
                     SDL_GetError());
        return 1;
    }

    if (!KiddosUI::HomeHeaderLayout::configureTimezoneFromFile(argv[5])) {
        std::fprintf(stderr, "Could not load the approved Home timezone setting.\n");
        IMG_Quit();
        TTF_Quit();
        SDL_Quit();
        return 1;
    }

    const std::string outputRoot = argv[4];
    for (std::size_t index = 0; index < kKiddosThemeNames.size(); ++index) {
        const std::string output = outputRoot + "/home-" +
            std::string(kKiddosThemeNames[index]) + ".png";
        if (!renderTheme(static_cast<int>(index), argv[1], argv[2],
                         argv[3], output)) {
            IMG_Quit();
            TTF_Quit();
            SDL_Quit();
            return 1;
        }
    }
    IMG_Quit();
    TTF_Quit();
    SDL_Quit();
    return 0;
}
