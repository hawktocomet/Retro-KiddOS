#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT

CXX="${CXX:-g++}"
"$CXX" -std=c++17 -Wall -Wextra -Werror -I"$SCRIPT_DIR/.." \
    "$SCRIPT_DIR/parent_center_menu_test.cpp" \
    "$SCRIPT_DIR/../app/ParentCenter.cpp" \
    "$SCRIPT_DIR/../services/GameProgressStore.cpp" \
    "$SCRIPT_DIR/../services/GameAssistanceStore.cpp" \
    "$SCRIPT_DIR/../services/GameVisualStyleStore.cpp" \
    "$SCRIPT_DIR/../services/GameDisplayProfileStore.cpp" \
    "$SCRIPT_DIR/../services/MediaDisplayProfileStore.cpp" \
    "$SCRIPT_DIR/../services/LibraryData.cpp" \
    -o "$TEMP_DIR/parent-center-menu-test"

"$TEMP_DIR/parent-center-menu-test"
