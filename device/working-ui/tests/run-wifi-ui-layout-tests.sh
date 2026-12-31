#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$(mktemp -d)"
trap 'rm -rf "$BUILD_DIR"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/wifi_ui_layout_test.cpp" \
    -o "$BUILD_DIR/wifi-ui-layout-test"
"$BUILD_DIR/wifi-ui-layout-test"
printf 'PASS: Wi-Fi list and password keyboard layout tests\n'
