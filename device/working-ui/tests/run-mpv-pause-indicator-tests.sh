#!/usr/bin/env bash
set -euo pipefail

test_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd -- "$test_dir/.." && pwd)"
controls="$source_dir/services/MediaPlaybackGamepad.hpp"

fail() { echo "FAIL: $*" >&2; exit 1; }

grep -Fq 'observe_property",17,"pause' "$controls" ||
    fail "pause feedback must observe MPV's actual pause property"
grep -Fq 'osd-overlay",42,"ass-events' "$controls" ||
    fail "paused state must add a native persistent text overlay"
grep -Fq 'osd-overlay",42,"none",""' "$controls" ||
    fail "resumed state must remove the overlay"
grep -Fq 'parseMpvPausePropertyChange' "$controls" ||
    fail "IPC notifications must be filtered to actual pause property changes"
grep -Fq 'persistent MPV IPC client' "$controls" ||
    fail "the overlay owner connection must remain alive during playback"
grep -Fq '\\pos(28,28)' "$controls" || fail "pause mark must retain comfortable display margins"
! grep -Fq 'osd-msg1' "$controls" || fail "pause feedback must not use the interruptible message layer"

for launcher in MovieLauncher.cpp TVShowLauncher.cpp; do
    grep -Fq 'pauseOverlay.poll' "$source_dir/services/$launcher" ||
        fail "$launcher must service the persistent MPV pause observer"
    grep -Fq '"--vo=sdl"' "$source_dir/services/$launcher" ||
        fail "$launcher must keep SDL video output"
    grep -Fq '"--input-gamepad=no"' "$source_dir/services/$launcher" ||
        fail "$launcher must keep MPV SDL gamepad input disabled"
done

echo "PASS: shared pause overlay follows MPV pause state and survives temporary OSD messages"
