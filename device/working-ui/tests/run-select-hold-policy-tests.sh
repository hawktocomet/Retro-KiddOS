#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$(mktemp -d)"
trap 'rm -rf "$BUILD_DIR"' EXIT

"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/select_hold_policy_test.cpp" \
    -o "$BUILD_DIR/select-hold-policy-test"

"$BUILD_DIR/select-hold-policy-test"
printf 'PASS: universal Select hold policy tests\n'
