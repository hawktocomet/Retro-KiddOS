// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/ArtworkGrid.hpp"
#include "../ui/ThemePalette.hpp"

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

#include <array>
#include <cstdio>
#include <filesystem>
#include <string>

namespace {

struct Sample {
    const char* platform;
    const char* relativeArtwork;
    const char* title;
    bool arcadeVertical = false;
};

struct Page {
    const char* name;
    std::array<Sample, 4> samples;
    int count;
};

constexpr std::array<Page, 3> pages = {{
    {"handheld-console", {{
        {"gb", "gb/Kirby's Dream Land.png", "Kirby's Dream Land"},
        {"gbc", "gbc/Game & Watch Gallery 3.png", "Game & Watch Gallery 3"},
        {"gba", "gba/SD Gundam Force.png", "SD Gundam Force"},
        {"nes", "nes/Pirates!.png", "Pirates!"}
    }}, 4},
    {"console-pocket", {{
        {"snes", "snes/Final Fight 2.png", "Final Fight 2"},
        {"genesis", "megadrive/Sparkster.png", "Sparkster"},
        {"ngp", "ngp/King of Fighters R-1.png", "King of Fighters R-1"},
        {"ngpc", "ngpc/Neo Turf Masters.png", "Neo Turf Masters"}
    }}, 4},
    {"arcade-orientation", {{
        {"arcade", "arcade/sidearms.png", "Side Arms", false},
        {"arcade", "arcade/stmblade.png", "Steel Empire", true},
        {"arcade", "arcade/scramble.png", "Scramble", false},
        {"arcade", "arcade/1942.png", "1942", true}
    }}, 4}
}};

SDL_Texture* loadTexture(SDL_Renderer* renderer,
                         const std::filesystem::path& path) {
    SDL_Texture* texture = IMG_LoadTexture(renderer, path.c_str());
    if (!texture)
        std::fprintf(stderr, "Could not load %s: %s\n",
                     path.c_str(), IMG_GetError());
    return texture;
}

KiddosUI::ArtworkTileCaption makeCaption(SDL_Renderer* renderer,
                                         TTF_Font* font,
                                         const char* title) {
    KiddosUI::ArtworkTileCaption result;
    SDL_Surface* surface = TTF_RenderUTF8_Blended(
        font, title, SDL_Color{255, 255, 255, 255});
    if (!surface) return result;
    result.width = surface->w;
    result.height = surface->h;
    result.texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    return result;
}

void drawTitle(SDL_Renderer* renderer, TTF_Font* font,
               const std::string& value, int centerX, int y,
               SDL_Color color) {
    SDL_Surface* surface = TTF_RenderUTF8_Blended(font, value.c_str(), color);
    if (!surface) return;
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    const SDL_Rect destination{centerX - surface->w / 2, y,
                               surface->w, surface->h};
    SDL_FreeSurface(surface);
    if (texture) {
        SDL_RenderCopy(renderer, texture, nullptr, &destination);
        SDL_DestroyTexture(texture);
    }
}

bool renderPage(const std::filesystem::path& assetRoot,
                const std::filesystem::path& contentRoot,
                const std::filesystem::path& outputRoot,
                const std::filesystem::path& fontPath,
                int themeIndex, const Page& page) {
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(
        0, 720, 720, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    TTF_Font* font = TTF_OpenFont(fontPath.c_str(), 17);
    if (!surface || !renderer || !font) {
        std::fprintf(stderr, "Could not initialize platform preview: %s\n",
                     renderer ? TTF_GetError() : SDL_GetError());
        if (font) TTF_CloseFont(font);
        if (renderer) SDL_DestroyRenderer(renderer);
        if (surface) SDL_FreeSurface(surface);
        return false;
    }

    const auto palette = kiddosThemePalette(themeIndex);
    SDL_Texture* art[4] = {};
    KiddosUI::ArtworkTileCaption captions[4]{};
    SDL_Texture* platformSheet = loadTexture(
        renderer, assetRoot / "platform-icons/platform-icons.png");
    SDL_Texture* categoryIcon = loadTexture(
        renderer, assetRoot / "cc0-icons/games.png");
    if (categoryIcon)
        SDL_SetTextureColorMod(categoryIcon, palette.accent.r,
            palette.accent.g, palette.accent.b);
    bool ready = platformSheet && categoryIcon;
    for (int index = 0; index < page.count; ++index) {
        art[index] = loadTexture(renderer,
            contentRoot / page.samples[static_cast<std::size_t>(index)].relativeArtwork);
        captions[index] = makeCaption(renderer, font,
            page.samples[static_cast<std::size_t>(index)].title);
        ready = ready && art[index] && captions[index].texture;
    }
    if (!ready) {
        for (auto* texture : art)
            if (texture) SDL_DestroyTexture(texture);
        for (auto& caption : captions)
            if (caption.texture) SDL_DestroyTexture(caption.texture);
        if (categoryIcon) SDL_DestroyTexture(categoryIcon);
        if (platformSheet) SDL_DestroyTexture(platformSheet);
        TTF_CloseFont(font);
        SDL_DestroyRenderer(renderer);
        SDL_FreeSurface(surface);
        return false;
    }

    SDL_SetRenderDrawColor(renderer, palette.background.r,
        palette.background.g, palette.background.b, 255);
    SDL_RenderClear(renderer);
    drawTitle(renderer, font, "CHOOSE AND PLAY", 360, 38, palette.text);
    KiddosUI::drawArtworkGrid(renderer, art, captions, 0, page.count, 1,
        nullptr, 0, palette.panel,
        {palette.background.r, palette.background.g,
         palette.background.b, 224},
        palette.accent, palette.background);
    for (int index = 0; index < page.count; ++index) {
        const auto& sample = page.samples[static_cast<std::size_t>(index)];
        const int icon = KiddosUI::artworkPlatformIconIndex(
            sample.platform, sample.arcadeVertical);
        KiddosUI::drawArtworkTilePlatformIcon(
            renderer, KiddosUI::artworkGridTileRect(index), platformSheet,
            icon, {palette.background.r, palette.background.g,
                   palette.background.b, 220});
    }
    KiddosUI::drawArtworkGridCategoryIcons(renderer, categoryIcon, 0,
        page.count, 0, {palette.background.r, palette.background.g,
                        palette.background.b, 220});
    SDL_RenderPresent(renderer);

    std::filesystem::create_directories(outputRoot);
    const std::string outputName = "game-platform-icons-" +
        std::string(page.name) + "-" + std::string(palette.name) + ".png";
    const auto output = outputRoot / outputName;
    const bool saved = IMG_SavePNG(surface, output.c_str()) == 0;
    if (!saved)
        std::fprintf(stderr, "Could not save %s: %s\n",
                     output.c_str(), IMG_GetError());

    for (auto* texture : art)
        if (texture) SDL_DestroyTexture(texture);
    for (auto& caption : captions)
        if (caption.texture) SDL_DestroyTexture(caption.texture);
    SDL_DestroyTexture(categoryIcon);
    SDL_DestroyTexture(platformSheet);
    TTF_CloseFont(font);
    SDL_DestroyRenderer(renderer);
    SDL_FreeSurface(surface);
    return saved;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 5) {
        std::fprintf(stderr,
            "Usage: %s ASSET_ROOT TEST_LIBRARY_PAYLOAD OUTPUT_DIR FONT\n",
            argv[0]);
        return 2;
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0 || IMG_Init(IMG_INIT_PNG) == 0 ||
        TTF_Init() != 0) {
        std::fprintf(stderr, "SDL initialization failed: %s\n", SDL_GetError());
        return 1;
    }
    bool ready = true;
    for (int theme = 0; theme < 8; ++theme)
        for (const auto& page : pages)
            ready = renderPage(argv[1], argv[2], argv[3], argv[4],
                               theme, page) && ready;
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return ready ? 0 : 1;
}
