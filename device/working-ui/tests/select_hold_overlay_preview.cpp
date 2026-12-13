// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../ui/SelectHoldOverlay.hpp"
#include "../ui/ThemePalette.hpp"

#include <array>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

bool isPixel(const SDL_Surface* surface, int x, int y, SDL_Color color) {
    if (!surface || surface->format->BytesPerPixel != 4 || x < 0 || y < 0 ||
        x >= surface->w || y >= surface->h)
        return false;
    const auto* pixel = static_cast<const unsigned char*>(surface->pixels) +
        y * surface->pitch + x * surface->format->BytesPerPixel;
    Uint32 value = 0;
    std::memcpy(&value, pixel, sizeof(value));
    Uint8 red = 0, green = 0, blue = 0, alpha = 0;
    SDL_GetRGBA(value, surface->format, &red, &green, &blue, &alpha);
    return red == color.r && green == color.g && blue == color.b &&
        alpha == color.a;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) {
        std::cerr << "usage: " << argv[0]
                  << " Cabin-Bold.ttf output-dir [720x720-bezel.png]\n";
        return 2;
    }
    const std::filesystem::path fontPath(argv[1]);
    const std::filesystem::path output(argv[2]);
    const std::string bezelPath = argc == 4 ? argv[3] : "";
    std::filesystem::create_directories(output);
    std::array<unsigned, KiddosUI::kSelectHoldOverlayFrameCount> progress{};
    for (std::size_t index = 1; index < progress.size(); ++index)
        progress[index] = static_cast<unsigned>(index - 1) *
            KiddosUI::kSelectHoldOverlayFramePercent;
    for (int themeIndex = 0; themeIndex < 8; ++themeIndex) {
        const auto theme = kiddosThemePalette(themeIndex);
        for (std::size_t index = 0; index < progress.size(); ++index) {
            const auto path = output /
                (std::string(kKiddosThemeNames[themeIndex]) + "-frame-" +
                 std::to_string(index) + "-" +
                 std::to_string(progress[index]) + ".png");
            if (!KiddosUI::saveSelectHoldOverlayFrame(
                    path.string(), fontPath.string(), theme.panel,
                    theme.accent, theme.text, progress[index], {}, index != 0)) {
                std::cerr << "failed to render " << path << '\n';
                return 1;
            }
            SDL_Surface* image = IMG_Load(path.c_str());
            const bool correctSize = image && image->w == 720 && image->h == 720;
            if (!correctSize) {
                if (image) SDL_FreeSurface(image);
                std::cerr << "invalid preview dimensions: " << path << '\n';
                return 1;
            }
            if (progress[index] == 50 &&
                !isPixel(image, KiddosUI::kSelectHoldOverlayX +
                         KiddosUI::kSelectHoldOverlayBarX + 16,
                         KiddosUI::kSelectHoldOverlayY +
                         KiddosUI::kSelectHoldOverlayBarY + 3,
                         theme.accent)) {
                SDL_FreeSurface(image);
                std::cerr << "theme accent missing from progress fill: "
                          << path << '\n';
                return 1;
            }
            SDL_FreeSurface(image);
        }
    }
    if (!bezelPath.empty()) {
        const auto blue = kiddosThemePalette(0);
        for (std::size_t index = 0; index < progress.size(); ++index) {
            const auto path = output /
                ("Blue-Bezel-frame-" + std::to_string(index) + "-" +
                 std::to_string(progress[index]) + ".png");
            if (!KiddosUI::saveSelectHoldOverlayFrame(
                    path.string(), fontPath.string(), blue.panel,
                    blue.accent, blue.text, progress[index], bezelPath,
                    index != 0)) {
                std::cerr << "failed to render " << path << '\n';
                return 1;
            }
            SDL_Surface* image = IMG_Load(path.c_str());
            const bool correctSize = image && image->w == 720 && image->h == 720;
            if (image) SDL_FreeSurface(image);
            if (!correctSize) {
                std::cerr << "invalid preview dimensions: " << path << '\n';
                return 1;
            }
        }
    }
    std::cout << "Rendered " << (progress.size() * (bezelPath.empty() ? 8 : 9))
              << " shared 720x720 Select-hold frames to " << output << '\n';
}
