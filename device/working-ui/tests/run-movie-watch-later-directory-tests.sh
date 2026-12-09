#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$(mktemp "${TMPDIR:-/tmp}/kiddos-movie-watch-later.XXXXXX")"
trap 'rm -f "$OUT"' EXIT
${CXX:-c++} -std=c++17 -Wall -Wextra -Werror \
  "$ROOT/working-ui/tests/movie_watch_later_directory_test.cpp" \
  -o "$OUT"
"$OUT"
python3 "$(dirname -- "${BASH_SOURCE[0]}")/movie_watch_later_mpv_integration_test.py"
echo "PASS: movie watch-later directory creation, reuse and failure preservation"
