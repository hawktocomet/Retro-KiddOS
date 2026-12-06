#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/wifi_service_test.cpp" \
    "$SCRIPT_DIR/../services/WifiService.cpp" \
    -o "$TEMP_DIR/wifi-service-test"
"$TEMP_DIR/wifi-service-test"
