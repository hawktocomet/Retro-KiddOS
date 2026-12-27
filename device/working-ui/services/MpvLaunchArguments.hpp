// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include "DisplayScaling.hpp"
#include "MpvDisplayScaling.hpp"

#include <string>
#include <vector>

namespace KiddosServices {

inline void appendMpvScalingArguments(
    std::vector<std::string>& arguments, KiddosDisplay::Scaling scaling) {
    // These options were verified against the handheld's MPV 0.35.0-UNKNOWN.
    const auto properties = mpvDisplayScalingProperties(scaling);
    arguments.emplace_back(std::string("--video-aspect-override=") +
                           properties.aspectOverrideArgument);
    arguments.emplace_back(std::string("--panscan=") +
                           properties.panscanArgument);
}

inline std::vector<std::string> movieMpvLaunchArguments(
    const std::string& moviePath, const std::string& ipcPath,
    const std::string& watchLaterDirectory,
    KiddosDisplay::Scaling scaling = KiddosDisplay::Scaling::Fit) {
    std::vector<std::string> arguments = {
        "--no-config",
        "--volume=100", "--volume-max=100",
        "--vo=sdl",
        "--stop-playback-on-init-failure=yes",
        "--ao=alsa",
        "--audio-device=alsa/kiddos_guard",
        "--audio-format=s16", "--audio-samplerate=48000",
        "--audio-channels=stereo",
        "--af=lavfi=[dynaudnorm=f=150:g=15:p=0.9]",
        "--fullscreen",
    };
    appendMpvScalingArguments(arguments, scaling);
    arguments.insert(arguments.end(), {
        "--osd-font=Cabin",
        "--input-gamepad=no",
        "--save-position-on-quit=yes",
        "--resume-playback=yes",
        "--watch-later-directory=" + watchLaterDirectory,
        "--input-ipc-server=" + ipcPath,
        "--input-conf=/storage/.config/kiddos/mpv-input.conf",
        moviePath,
    });
    return arguments;
}

inline std::vector<std::string> tvMpvLaunchArguments(
    const std::string& playlistPath, const std::string& ipcPath,
    int startIndex,
    KiddosDisplay::Scaling scaling = KiddosDisplay::Scaling::Fit) {
    std::vector<std::string> arguments = {
        "--no-config",
        "--volume=100", "--volume-max=100",
        "--vo=sdl",
        "--stop-playback-on-init-failure=yes",
        "--ao=alsa",
        "--audio-device=alsa/kiddos_guard",
        "--audio-format=s16", "--audio-samplerate=48000",
        "--audio-channels=stereo",
        "--af=lavfi=[dynaudnorm=f=150:g=15:p=0.9]",
        "--fullscreen",
    };
    appendMpvScalingArguments(arguments, scaling);
    arguments.insert(arguments.end(), {
        "--osd-font=Cabin",
        "--input-gamepad=no",
        "--input-conf=/storage/.config/kiddos/mpv-input.conf",
        "--save-position-on-quit=yes",
        "--resume-playback=yes",
        "--watch-later-directory=/storage/.config/kiddos/tv-watch-later",
        "--input-ipc-server=" + ipcPath,
        "--playlist-start=" + std::to_string(startIndex),
        "--playlist=" + playlistPath,
    });
    return arguments;
}

} // namespace KiddosServices
