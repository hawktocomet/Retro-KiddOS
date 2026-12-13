#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="${TMPDIR:-/tmp}/kiddos-music-transport-layout-test"
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror \
  "$ROOT/working-ui/tests/music_transport_layout_test.cpp" \
  -o "$OUT"
"$OUT"
rm -f "$OUT"
echo "Music transport layout tests passed"
