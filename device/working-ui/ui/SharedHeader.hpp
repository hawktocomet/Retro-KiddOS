// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "ThemePalette.hpp"

#include <cstdint>

namespace KiddosUI {

enum class HeaderContext {
    Home,
    Games,
    Movies,
    TVShows,
    Music,
    MusicPlaylist,
    NowPlaying,
    GameInfo,
    ParentSlots,
    ParentContentOrder,
    ParentSystemVisualStyles,
    ParentAppearance,
    ParentDeviceInfo,
    ParentGameAssistance,
    ConfirmReset,
    Navigation,
    Adjust,
    Confirm,
    PinEntry,
    WifiSettings,
    WifiPassword,
    ForgetWifi
};

enum class HeaderHintIcon { Move, A, B, X, LR, SelectHold, Pocket, None };

struct HeaderHint {
    HeaderHintIcon icon;
    const char* label;
};

struct HeaderHints {
    HeaderHint first;
    HeaderHint second;
};

constexpr HeaderHint moveHint{HeaderHintIcon::Move, "MOVE"};
constexpr HeaderHint selectHint{HeaderHintIcon::A, "SELECT"};
constexpr HeaderHint noHint{HeaderHintIcon::None, ""};

constexpr HeaderHints headerHints(HeaderContext context) {
    // Hints name the most useful actions available on this screen. Do not
    // repeat controls already shown in the screen content (such as playback).
    switch (context) {
        case HeaderContext::Home:
        case HeaderContext::Games:
        case HeaderContext::Movies:
        case HeaderContext::TVShows:
        case HeaderContext::Music:
        case HeaderContext::MusicPlaylist:
        case HeaderContext::GameInfo:
        case HeaderContext::ParentSlots:
        case HeaderContext::ParentContentOrder:
        case HeaderContext::ParentSystemVisualStyles:
        case HeaderContext::ParentAppearance:
        case HeaderContext::ParentDeviceInfo:
        case HeaderContext::ParentGameAssistance:
        case HeaderContext::ConfirmReset:
        case HeaderContext::Navigation:
        case HeaderContext::Adjust:
        case HeaderContext::Confirm:
        case HeaderContext::PinEntry:
        case HeaderContext::WifiSettings:
        case HeaderContext::WifiPassword:
        case HeaderContext::ForgetWifi:
            return {moveHint, selectHint};
        case HeaderContext::NowPlaying:
            return {{HeaderHintIcon::SelectHold, "HOLD TO EXIT"},
                    {HeaderHintIcon::Pocket, "Pocket Mode"}};
        default:
            return {moveHint, selectHint};
    }
}

constexpr HeaderHints headerHints(HeaderContext context, bool pocketed) {
    if (!pocketed) return headerHints(context);
    if (context == HeaderContext::NowPlaying ||
        context == HeaderContext::MusicPlaylist) {
        return {{HeaderHintIcon::LR, "TRACKS"},
                {HeaderHintIcon::Pocket, "WAKE SCREEN"}};
    }
    return {noHint, {HeaderHintIcon::Pocket, "WAKE SCREEN"}};
}

struct BadgePixel {
    std::uint8_t r;
    std::uint8_t g;
    std::uint8_t b;
    std::uint8_t a;
};

// Retint only the badge's violet panel and accent strokes. The rest of the
// approved artwork, including its lettering, mascot and transparency, remains
// pixel-identical.
inline BadgePixel adaptBadgePixel(BadgePixel pixel,
                                 const KiddosThemePalette& palette) {
    const int maximum = pixel.r > pixel.g
        ? (pixel.r > pixel.b ? pixel.r : pixel.b)
        : (pixel.g > pixel.b ? pixel.g : pixel.b);
    const int minimum = pixel.r < pixel.g
        ? (pixel.r < pixel.b ? pixel.r : pixel.b)
        : (pixel.g < pixel.b ? pixel.g : pixel.b);
    const int delta = maximum - minimum;
    if (pixel.a == 0 || maximum == 0 || delta == 0) return pixel;

    int hueTimesSix = 0;
    if (maximum == pixel.r)
        hueTimesSix = 60 * (static_cast<int>(pixel.g) - pixel.b) / delta;
    else if (maximum == pixel.g)
        hueTimesSix = 120 + 60 * (static_cast<int>(pixel.b) - pixel.r) / delta;
    else
        hueTimesSix = 240 + 60 * (static_cast<int>(pixel.r) - pixel.g) / delta;
    if (hueTimesSix < 0) hueTimesSix += 360;
    const int saturationPercent = delta * 100 / maximum;
    if (hueTimesSix < 248 || hueTimesSix > 315 ||
        saturationPercent < 42)
        return pixel;

    if (maximum < 78) {
        const int blend = (maximum - 10) * 18 / 68;
        auto mix = [blend](std::uint8_t background, std::uint8_t panel) {
            return static_cast<std::uint8_t>(
                (static_cast<int>(background) * (18 - blend) +
                 static_cast<int>(panel) * blend) / 18);
        };
        pixel.r = mix(palette.background.r, palette.panel.r);
        pixel.g = mix(palette.background.g, palette.panel.g);
        pixel.b = mix(palette.background.b, palette.panel.b);
        return pixel;
    }

    const int scalePercent = maximum >= 154 ? 100 : maximum * 100 / 154;
    pixel.r = static_cast<std::uint8_t>(
        static_cast<int>(palette.accent.r) * scalePercent / 100);
    pixel.g = static_cast<std::uint8_t>(
        static_cast<int>(palette.accent.g) * scalePercent / 100);
    pixel.b = static_cast<std::uint8_t>(
        static_cast<int>(palette.accent.b) * scalePercent / 100);
    return pixel;
}

} // namespace KiddosUI
