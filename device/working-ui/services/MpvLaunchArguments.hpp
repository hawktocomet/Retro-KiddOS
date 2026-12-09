// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#pragma once

#include <string>
#include <vector>

namespace KiddosServices {

inline std::vector<std::string> movieMpvLaunchArguments(
    const std::string& moviePath, const std::string& ipcPath,
    const std::string& watchLaterDirectory) {
    return {
        "--no-config",
        "--volume=100", "--volume-max=100",
        "--vo=sdl",
        "--stop-playback-on-init-failure=yes",
        "--ao=alsa",
        "--audio-device=alsa/kiddos_guard",
        "--audio-format=s16", "--audio-samplerate=48000",
        "--audio-channels=stereo",
        "--fullscreen",
        "--video-aspect-override=-1", "--panscan=0",
        "--osd-font=Cabin",
        "--input-gamepad=no",
        "--save-position-on-quit=yes",
        "--resume-playback=yes",
        "--watch-later-directory=" + watchLaterDirectory,
        "--input-ipc-server=" + ipcPath,
        "--input-conf=/storage/.config/kiddos/mpv-input.conf",
        moviePath,
    };
}

inline std::vector<std::string> tvMpvLaunchArguments(
    const std::string& playlistPath, const std::string& ipcPath,
    int startIndex) {
    return {
        "--no-config",
        "--volume=100", "--volume-max=100",
        "--vo=sdl",
        "--stop-playback-on-init-failure=yes",
        "--ao=alsa",
        "--audio-device=alsa/kiddos_guard",
        "--audio-format=s16", "--audio-samplerate=48000",
        "--audio-channels=stereo",
        "--fullscreen",
        "--video-aspect-override=-1", "--panscan=0",
        "--osd-font=Cabin",
        "--input-gamepad=no",
        "--input-conf=/storage/.config/kiddos/mpv-input.conf",
        "--save-position-on-quit=yes",
        "--resume-playback=yes",
        "--watch-later-directory=/storage/.config/kiddos/tv-watch-later",
        "--input-ipc-server=" + ipcPath,
        "--playlist-start=" + std::to_string(startIndex),
        "--playlist=" + playlistPath,
    };
}

} // namespace KiddosServices
