// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#pragma once

#include <SDL.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace KiddosUI {
namespace MusicTransportIcons {

inline void disk(SDL_Renderer* renderer, int x, int y, int radius,
                 SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    for (int dy = -radius; dy <= radius; ++dy) {
        const int dx = static_cast<int>(std::sqrt(
            std::max(0, radius * radius - dy * dy)));
        SDL_RenderDrawLine(renderer, x - dx, y + dy, x + dx, y + dy);
    }
}

inline void stroke(SDL_Renderer* renderer, const std::vector<SDL_Point>& pts,
                   float scale, float originX, float originY,
                   SDL_Color color) {
    if (pts.size() < 2) return;
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    std::vector<SDL_Point> scaled;
    scaled.reserve(pts.size());
    for (const auto& p : pts)
        scaled.push_back({static_cast<int>(std::lround(originX + p.x * scale)),
                          static_cast<int>(std::lround(originY + p.y * scale))});
    // Round caps at each pixel along a one-pixel line produce a consistent
    // three-pixel stroke without orientation-dependent weight.
    for (std::size_t i = 1; i < scaled.size(); ++i) {
        const auto a = scaled[i - 1];
        const auto b = scaled[i];
        SDL_RenderDrawLine(renderer, a.x, a.y, b.x, b.y);
        const int steps = std::max(std::abs(b.x - a.x), std::abs(b.y - a.y));
        for (int step = 0; step <= steps; ++step) {
            const float t = steps == 0 ? 0.0f :
                static_cast<float>(step) / steps;
            disk(renderer, static_cast<int>(std::lround(a.x + (b.x - a.x) * t)),
                 static_cast<int>(std::lround(a.y + (b.y - a.y) * t)), 1, color);
        }
    }
}

inline std::vector<SDL_Point> bezier(SDL_Point a, SDL_Point b,
                                     SDL_Point c, SDL_Point d,
                                     int samples = 8) {
    std::vector<SDL_Point> points;
    points.reserve(static_cast<std::size_t>(samples + 1));
    for (int i = 0; i <= samples; ++i) {
        const float t = static_cast<float>(i) / samples;
        const float u = 1.0f - t;
        const float x = u*u*u*a.x + 3*u*u*t*b.x + 3*u*t*t*c.x + t*t*t*d.x;
        const float y = u*u*u*a.y + 3*u*u*t*b.y + 3*u*t*t*c.y + t*t*t*d.y;
        points.push_back({static_cast<int>(std::lround(x)),
                          static_cast<int>(std::lround(y))});
    }
    return points;
}

inline void drawShuffle(SDL_Renderer* renderer, int centerX, int centerY,
                        SDL_Color color) {
    constexpr float scale = 1.12f;
    const float ox = centerX - 12.0f * scale;
    const float oy = centerY - 12.0f * scale;
    stroke(renderer, {{2,18},{4,18},{5,18},{6,17},{7,16},{12,8},{14,6},
                      {16,6},{20,6},{22,6}}, scale, ox, oy, color);
    stroke(renderer, {{2,6},{4,6},{5,6},{6,7},{7,8},{12,16},{14,18},
                      {16,18},{20,18},{22,18}}, scale, ox, oy, color);
    stroke(renderer, {{18,2},{22,6},{18,10}}, scale, ox, oy, color);
    stroke(renderer, {{18,14},{22,18},{18,22}}, scale, ox, oy, color);
}

inline void drawRepeat(SDL_Renderer* renderer, int centerX, int centerY,
                       SDL_Color color) {
    constexpr float scale = 1.12f;
    const float ox = centerX - 12.0f * scale;
    const float oy = centerY - 12.0f * scale;
    stroke(renderer, {{3,11},{3,10},{4,8},{5,7},{7,6},{21,6}},
           scale, ox, oy, color);
    stroke(renderer, {{17,2},{21,6},{17,10}}, scale, ox, oy, color);
    stroke(renderer, {{21,13},{21,14},{20,16},{19,17},{17,18},{3,18}},
           scale, ox, oy, color);
    stroke(renderer, {{7,14},{3,18},{7,22}}, scale, ox, oy, color);
}

} // namespace MusicTransportIcons
} // namespace KiddosUI
