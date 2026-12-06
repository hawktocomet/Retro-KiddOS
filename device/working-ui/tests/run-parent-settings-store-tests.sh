#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT
read -r -a SDL_CFLAGS <<< "$(pkg-config --cflags sdl2)"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror "${SDL_CFLAGS[@]}" \
    "$SCRIPT_DIR/parent_settings_store_test.cpp" \
    "$SCRIPT_DIR/../services/GameVisualStyleStore.cpp" \
    -o "$TEMP_DIR/parent-settings-store-test"
"$TEMP_DIR/parent-settings-store-test"
