#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT

"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/music_playlist_config_test.cpp" \
    "$SCRIPT_DIR/../services/MusicPlaylistConfig.cpp" \
    -o "$TEMP_DIR/music-playlist-config-test"
"$TEMP_DIR/music-playlist-config-test"
