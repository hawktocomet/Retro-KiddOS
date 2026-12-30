#!/usr/bin/env bash
set -euo pipefail

test_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
tmpdir="$(mktemp -d)"
trap 'rm -rf "$tmpdir"' EXIT

cc -fPIC -shared -x c -o "$tmpdir/system-overlay.so" - <<'C'
int KiddOSOverlayProcessTest(void) { return 1; }
C
cc -fPIC -shared -x c -o "$tmpdir/inherited-preload.so" - <<'C'
int KiddOSInheritedPreloadTest(void) { return 1; }
C
c++ -std=c++17 -Wall -Wextra -Werror \
    "$test_dir/game_control_overlay_process_test.cpp" \
    -o "$tmpdir/game-control-overlay-process-test"

env -u KIDDOS_TEST_GAME_OVERLAY \
    "$tmpdir/game-control-overlay-process-test" \
    "$tmpdir/system-overlay.so" "$tmpdir/inherited-preload.so" "$tmpdir"
