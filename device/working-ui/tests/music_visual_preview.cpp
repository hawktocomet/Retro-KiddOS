// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../screens/MusicTrackListRenderer.hpp"
#include "../screens/MusicTrackTextLayout.hpp"
#include "../screens/MusicTransportIcons.hpp"
#include "../screens/MusicTransportLayout.hpp"

#include <SDL_image.h>
#include <SDL_ttf.h>
#include <array>
#include <cstdio>
#include <string>

namespace {

Text makePreviewText(SDL_Renderer* renderer, TTF_Font* font,
                     const std::string& value, SDL_Color color) {
    Text text;
    SDL_Surface* surface = TTF_RenderUTF8_Blended(font, value.c_str(), color);
    if (!surface) return text;
    text.w = surface->w;
    text.h = surface->h;
    text.texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    return text;
}

void drawPreviewTextAt(SDL_Renderer* renderer, const Text& text, int x, int y) {
    if (!text.texture) return;
    const SDL_Rect destination{x, y, text.w, text.h};
    SDL_RenderCopy(renderer, text.texture, nullptr, &destination);
}

SDL_Texture* makeCover(SDL_Renderer* renderer, int index) {
    static constexpr SDL_Color colors[5] = {
        {55,126,202,255}, {206,94,102,255}, {112,174,125,255},
        {142,104,199,255}, {240,157,67,255}
    };
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(
        0, 132, 132, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!surface) return nullptr;
    SDL_FillRect(surface, nullptr, SDL_MapRGBA(surface->format,
        colors[index].r, colors[index].g, colors[index].b, 255));
    const Uint32 ink = SDL_MapRGBA(surface->format, 250, 245, 220, 255);
    SDL_Rect bars[] = {
        {18,22,96,10}, {27,43,78,10}, {36,64,60,10},
        {45,85,42,10}, {54,106,24,10}
    };
    for (auto& bar : bars) SDL_FillRect(surface, &bar, ink);
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_FreeSurface(surface);
    return texture;
}

void drawRounded(SDL_Renderer* renderer, SDL_Rect rect,
                 SDL_Color color, int radius) {
    KiddosUI::drawArtworkRoundedFill(renderer, rect, color, radius);
}

void save(SDL_Renderer* renderer, SDL_Surface* surface,
          const std::string& path) {
    SDL_RenderPresent(renderer);
    SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_ARGB8888,
                         surface->pixels, surface->pitch);
    if (IMG_SavePNG(surface, path.c_str()) != 0)
        std::fprintf(stderr, "preview save failed: %s\n", IMG_GetError());
}

}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s Cabin-Bold.ttf output-dir\n", argv[0]);
        return 2;
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0 || TTF_Init() != 0 ||
        !(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG)) {
        std::fprintf(stderr, "SDL preview initialization failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(
        0, 720, 720, 32, SDL_PIXELFORMAT_ARGB8888);
    SDL_Renderer* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    TTF_Font* heading = TTF_OpenFont(argv[1], 32);
    TTF_Font* titleFont = TTF_OpenFont(argv[1], 23);
    TTF_Font* footer = TTF_OpenFont(argv[1], 18);
    if (!surface || !renderer || !heading || !titleFont || !footer) {
        std::fprintf(stderr, "preview resources failed: %s\n", SDL_GetError());
        return 1;
    }
    const auto palette = kiddosThemePalette(0);
    const auto drawBackground = [&]() {
        SDL_SetRenderDrawColor(renderer, palette.background.r,
            palette.background.g, palette.background.b, 255);
        SDL_RenderClear(renderer);
        drawRounded(renderer, {16, 16, 688, 688}, palette.panel, 24);
        drawPreviewTextAt(renderer, makePreviewText(renderer, footer,
            "RETRO KIDDOS", palette.accent), 34, 38);
    };

    // Track Selection preview calls the same production row renderer used by
    // MusicScreens.cpp, including clipping, selection, artwork, and play badge.
    drawBackground();
    drawPreviewTextAt(renderer, makePreviewText(renderer, heading,
        "TRACK SELECTION", palette.text), 42, 104);
    drawRounded(renderer, {601,58,34,28}, palette.panel, 14);
    drawPreviewTextAt(renderer, makePreviewText(renderer, footer, "B", palette.text), 613, 62);
    SDL_SetRenderDrawColor(renderer, palette.muted.r, palette.muted.g,
                           palette.muted.b, 255);
    SDL_RenderDrawLine(renderer, 642,72,663,72);
    SDL_RenderDrawLine(renderer, 642,72,649,65);
    SDL_RenderDrawLine(renderer, 642,72,649,79);

    const std::array<std::string,5> titles = {
        "Happy Adventure", "Silly Theme Song", "100 Victories",
        "My Very First Song", "Monkeys Spinning Monkeys"
    };
    const std::array<std::string,5> artists = {
        "Unknown artist", "Composer metadata", "Unknown artist",
        "Missing artist information", "Kevin MacLeod"
    };
    KiddosUI::MusicTrackListRow rows[KiddosUI::MusicTrackListLayout::cacheRows]{};
    std::array<SDL_Texture*,5> covers{};
    std::array<Text,5> titleTexts{}, artistTexts{}, noArtTexts{};
    for (int i = 0; i < 5; ++i) {
        covers[static_cast<std::size_t>(i)] = makeCover(renderer, i);
        std::string title = titles[static_cast<std::size_t>(i)];
        std::string artist = artists[static_cast<std::size_t>(i)];
        if (i == 0)
            title = "A Very Long Adventure Title for Testing Font Metrics";
        if (i == 3)
            artist = "An Artist Name That Is Much Longer Than The Available Row Width";
        auto widthOf = [](TTF_Font* font, const std::string& value) {
            int width = 0;
            return TTF_SizeUTF8(font, value.c_str(), &width, nullptr) == 0
                ? width : 100000;
        };
        title = KiddosUI::fitMusicTrackText(title, 452,
            [&](const std::string& value) { return widthOf(titleFont, value); });
        artist = KiddosUI::fitMusicTrackText(artist, 452,
            [&](const std::string& value) { return widthOf(footer, value); });
        titleTexts[static_cast<std::size_t>(i)] = makePreviewText(
            renderer, titleFont, title, palette.text);
        artistTexts[static_cast<std::size_t>(i)] = makePreviewText(
            renderer, footer, artist, palette.muted);
        noArtTexts[static_cast<std::size_t>(i)] = makePreviewText(
            renderer, footer, "NO ART", palette.muted);
        rows[i] = {covers[static_cast<std::size_t>(i)],
            titleTexts[static_cast<std::size_t>(i)],
            artistTexts[static_cast<std::size_t>(i)],
            noArtTexts[static_cast<std::size_t>(i)]};
    }
    rows[4].artwork = nullptr; // Exercise the real no-art fallback label.
    KiddosUI::drawMusicTrackListRows(renderer, rows, 0, 5, 4, 2, 0.0f, palette);
    drawPreviewTextAt(renderer, makePreviewText(renderer, footer,
        "UP/DOWN MOVE     A PLAY     B BACK", palette.muted), 203, 666);
    const std::string listPath = std::string(argv[2]) + "/phase45a-track-list.png";
    save(renderer, surface, listPath);

    // Now Playing preview places the five accepted music controls at their
    // production centers and sizes.
    drawBackground();
    drawPreviewTextAt(renderer, makePreviewText(renderer, heading,
        "NOW PLAYING", palette.text), 292, 70);
    drawRounded(renderer, {151,99,418,418}, palette.accent, 24);
    SDL_Rect album{163,111,394,394};
    drawRounded(renderer, album, {55,126,202,255}, 20);
    for (int i = 0; i < 7; ++i) {
        SDL_Rect bar{210, 166 + i * 42, 300 - i * 22, 13};
        SDL_SetRenderDrawColor(renderer, 250,245,220,255);
        SDL_RenderFillRect(renderer, &bar);
    }
    drawPreviewTextAt(renderer, makePreviewText(renderer, titleFont,
        "Monkeys Spinning Monkeys", palette.text), 150, 534);
    drawPreviewTextAt(renderer, makePreviewText(renderer, footer,
        "Kevin MacLeod", palette.muted), 150, 565);
    drawRounded(renderer, {48,613,624,8}, palette.panel, 4);
    drawRounded(renderer, {48,613,287,8}, palette.accent, 4);

    constexpr auto centers = KiddosUI::MusicTransportLayout::controlCentersX;
    constexpr int cy = KiddosUI::MusicTransportLayout::centerY;
    for (int i = 0; i < 5; ++i) {
        const bool active = i == 0;
        const SDL_Color fill = (active || i == 2) ? palette.accent : palette.panel;
        const SDL_Color ink = (active || i == 2) ? palette.background : palette.text;
        drawRounded(renderer, {centers[i]-21,cy-21,42,42}, fill, 21);
        if (i == 0) KiddosUI::MusicTransportIcons::drawShuffle(renderer, centers[i], cy, ink);
        else if (i == 1 || i == 3) {
            SDL_SetRenderDrawColor(renderer, ink.r, ink.g, ink.b, ink.a);
            const int direction = i == 1 ? -1 : 1;
            SDL_Rect bar{centers[i] + (direction < 0 ? -11 : 7), cy-10, 4, 20};
            SDL_RenderFillRect(renderer, &bar);
            for (int y = -9; y <= 9; ++y) {
                const int dx = 10 * (9 - std::abs(y)) / 9;
                const int x = centers[i] + (direction < 0 ? 3 : -3);
                SDL_RenderDrawLine(renderer, x - (direction < 0 ? dx : 0), cy+y,
                    x + (direction > 0 ? dx : 0), cy+y);
            }
        } else if (i == 2) {
            SDL_SetRenderDrawColor(renderer, ink.r, ink.g, ink.b, ink.a);
            SDL_Rect a{centers[i]-8, cy-10, 6, 20};
            SDL_Rect b{centers[i]+2, cy-10, 6, 20};
            SDL_RenderFillRect(renderer, &a); SDL_RenderFillRect(renderer, &b);
        } else {
            SDL_SetRenderDrawColor(renderer, ink.r, ink.g, ink.b, ink.a);
            for (int row = -7; row <= 7; row += 7) {
                SDL_Rect bullet{centers[i]-9,cy+row-1,3,3};
                SDL_Rect line{centers[i]-3,cy+row-1,12,3};
                SDL_RenderFillRect(renderer, &bullet);
                SDL_RenderFillRect(renderer, &line);
            }
        }
        const char* glyphs[] = {"X","L","A","R","START"};
        const int width = i == 4 ? 48 : 28;
        drawRounded(renderer, {centers[i]-width/2,695,width,20},
            active ? palette.accent : palette.panel, 10);
        Text glyph = makePreviewText(renderer, footer, glyphs[i],
            active ? palette.background : palette.text);
        drawPreviewTextAt(renderer, glyph,
            centers[i]-glyph.w/2, 695 + (20-glyph.h)/2);
    }
    const std::string controlsPath = std::string(argv[2]) + "/phase45a-transport-icons.png";
    save(renderer, surface, controlsPath);

    Text storySeekHint = makePreviewText(renderer, footer,
        "D-PAD 15s BACK / FORWARD", palette.muted);
    drawPreviewTextAt(renderer, storySeekHint,
        360 - storySeekHint.w / 2,
        KiddosUI::MusicTransportLayout::storySeekHintY);
    const std::string storyControlsPath =
        std::string(argv[2]) + "/phase45a-story-transport-icons.png";
    save(renderer, surface, storyControlsPath);
    if (storySeekHint.texture) SDL_DestroyTexture(storySeekHint.texture);

    for (int i = 0; i < 5; ++i) {
        if (covers[static_cast<std::size_t>(i)])
            SDL_DestroyTexture(covers[static_cast<std::size_t>(i)]);
        SDL_DestroyTexture(titleTexts[static_cast<std::size_t>(i)].texture);
        SDL_DestroyTexture(artistTexts[static_cast<std::size_t>(i)].texture);
        SDL_DestroyTexture(noArtTexts[static_cast<std::size_t>(i)].texture);
    }
    TTF_CloseFont(heading); TTF_CloseFont(titleFont); TTF_CloseFont(footer);
    SDL_DestroyRenderer(renderer); SDL_FreeSurface(surface);
    IMG_Quit(); TTF_Quit(); SDL_Quit();
    std::printf("Rendered %s, %s, and %s\n", listPath.c_str(),
        controlsPath.c_str(), storyControlsPath.c_str());
    return 0;
}
