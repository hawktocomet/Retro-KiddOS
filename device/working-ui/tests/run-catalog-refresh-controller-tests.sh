#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TEMP_DIR"' EXIT

CXX="${CXX:-g++}"
"$CXX" -std=c++17 -Wall -Wextra -Werror -I"$SCRIPT_DIR/.." \
    "$SCRIPT_DIR/catalog_refresh_controller_test.cpp" \
    "$SCRIPT_DIR/../app/CatalogRefreshController.cpp" \
    -o "$TEMP_DIR/catalog-refresh-controller-test"

if ! "$TEMP_DIR/catalog-refresh-controller-test" 2>"$TEMP_DIR/stderr.log"; then
    cat "$TEMP_DIR/stderr.log" >&2
    exit 1
fi

expected='KiddOS: changed catalog could not be loaded; will retry.'
actual="$(cat "$TEMP_DIR/stderr.log")"
if [[ "$actual" != "$expected" ]]; then
    echo "FAIL: unexpected controller diagnostic output" >&2
    cat "$TEMP_DIR/stderr.log" >&2
    exit 1
fi
