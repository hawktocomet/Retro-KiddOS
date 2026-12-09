// SPDX-License-Identifier: GPL-3.0-or-later
// Renders the same ASS event body sent to MPV's osd-overlay IPC command.

#include "../services/VideoPlaybackOverlay.hpp"

#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc != 9) {
        std::cerr << "usage: renderer output.ass title kind subtitle position duration paused mode\n";
        return 2;
    }
    KiddosServices::VideoOverlayState state;
    state.metadata.title = argv[2];
    state.metadata.kind = argv[3];
    state.metadata.subtitle = argv[4];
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
    return out ? 0 : 1;
}
