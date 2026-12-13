#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${TMPDIR:-/tmp}/kiddos-music-track-list-layout-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror \
  "$ROOT/tests/music_track_list_layout_test.cpp" -o "$OUT"
"$OUT"
rm -f "$OUT"
