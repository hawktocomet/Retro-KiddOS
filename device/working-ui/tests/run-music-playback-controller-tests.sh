#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT

CXX="${CXX:-g++}"
read -r -a SDL_CFLAGS <<< "$(pkg-config --cflags sdl2 SDL2_image SDL2_ttf)"
read -r -a SDL_LIBS <<< "$(pkg-config --libs sdl2 SDL2_image SDL2_ttf)"
"$CXX" -std=c++17 -Wall -Wextra -Werror "${SDL_CFLAGS[@]}" -I"$SCRIPT_DIR/.." \
    "$SCRIPT_DIR/music_playback_controller_test.cpp" \
    "$SCRIPT_DIR/../app/MusicPlaybackController.cpp" \
    "$SCRIPT_DIR/../services/MusicWorkflow.cpp" \
    "$SCRIPT_DIR/../services/StoryProgressStore.cpp" \
    "$SCRIPT_DIR/../services/MusicArtworkResolver.cpp" \
    "$SCRIPT_DIR/../services/MusicMetadataReader.cpp" \
    "${SDL_LIBS[@]}" -o "$TEMP_DIR/music-playback-controller-test"

"$TEMP_DIR/music-playback-controller-test"
