// SPDX-License-Identifier: GPL-3.0-or-later
// Renders the same ASS event body sent to MPV's osd-overlay IPC command.

#include "../services/VideoPlaybackOverlay.hpp"
#include "../ui/ThemePalette.hpp"

#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

std::string rgbHex(KiddosServices::VideoOverlayColor color) {
    char hex[7];
    std::snprintf(hex, sizeof(hex), "%02X%02X%02X",
                  color.r, color.g, color.b);
    return hex;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 10) {
        std::cerr << "usage: renderer output.ass title kind subtitle position duration paused mode theme-index\n";
        return 2;
    }
    KiddosServices::VideoOverlayState state;
    state.metadata.title = argv[2];
    state.metadata.kind = argv[3];
    state.metadata.subtitle = argv[4];
    char* themeEnd = nullptr;
    const long themeIndex = std::strtol(argv[9], &themeEnd, 10);
    if (themeEnd == argv[9] || *themeEnd != '\0' ||
        themeIndex < 0 || themeIndex >= static_cast<long>(kKiddosThemeNames.size())) {
        std::cerr << "invalid theme index\n";
        return 2;
    }
    state.palette = KiddosServices::videoOverlayPaletteFromTheme(
        kiddosThemePalette(static_cast<int>(themeIndex)));
    state.artworkAvailable = true;
    try {
        state.positionSeconds = std::stod(argv[5]);
        state.durationSeconds = std::stod(argv[6]);
    } catch (...) {
        std::cerr << "invalid time value\n";
        return 2;
    }
    state.hasPosition = true;
    state.hasDuration = true;
    state.paused = std::string(argv[7]) == "paused";
    const std::string mode = argv[8];
    if (mode == "stretch") state.presentation = KiddosServices::VideoPresentation::Stretch;
    else if (mode == "crop") state.presentation = KiddosServices::VideoPresentation::Crop;
    else if (mode != "fit") {
        std::cerr << "invalid presentation mode\n";
        return 2;
    }

    std::ofstream out(argv[1], std::ios::binary | std::ios::trunc);
    if (!out) {
        std::cerr << "cannot create ASS preview\n";
        return 1;
    }
    out << "[Script Info]\n"
           "ScriptType: v4.00+\n"
           "PlayResX: 720\n"
           "PlayResY: 720\n"
           "WrapStyle: 2\n"
           "ScaledBorderAndShadow: yes\n"
           "\n"
           "[V4+ Styles]\n"
           "Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding\n"
           "Style: Default,Cabin,18,&H00FFF8F5,&H000000FF,&H001C120C,&H00000000,0,0,1,1,0,7,0,0,0,1\n"
           "\n"
           "[Events]\n"
           "Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n";
    for (const auto& event : KiddosServices::renderVideoOverlayAss(state, 1.0))
        out << "Dialogue: 0,0:00:00.00,0:00:10.00,Default,,0,0,0,,"
            << event << "\n";
    if (!out) return 1;
    std::ofstream paletteOut(std::string(argv[1]) + ".palette",
                             std::ios::trunc);
    paletteOut << "background=" << rgbHex(state.palette.background) << "\n"
               << "panel=" << rgbHex(state.palette.panel) << "\n"
               << "accent=" << rgbHex(state.palette.accent) << "\n"
               << "text=" << rgbHex(state.palette.text) << "\n"
               << "muted=" << rgbHex(state.palette.muted) << "\n";
    return paletteOut ? 0 : 1;
}
