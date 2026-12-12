#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
binary="$(mktemp)"
trap 'rm -f "$binary"' EXIT

${CXX:-g++} -std=c++17 -Wall -Wextra -Werror \
    "$script_dir/media_playback_gamepad_test.cpp" -o "$binary"
"$binary"
for launcher in MovieLauncher.cpp TVShowLauncher.cpp; do
    source="$script_dir/../services/$launcher"
    grep -q 'selectHold.overlayState(holdNow)' "$source" || {
        echo "FAIL: $launcher bypasses shared Select-hold activation/cancellation policy" >&2
        exit 1
    }
    if grep -q 'selectHold.selectDown() && !selectHold.triggered()' "$source"; then
        echo "FAIL: $launcher displays hold progress before the shared activation delay" >&2
        exit 1
    fi
done
grep -q 'return {{HeaderHintIcon::SelectHold, "HOLD EXIT"}' \
    "$script_dir/../ui/SharedHeader.hpp" || {
    echo "FAIL: music playback header does not advertise the accepted HOLD EXIT hint" >&2
    exit 1
}
grep -q 'text(480, 675, 7, 12, primaryText, "HOLD TO EXIT")' \
    "$script_dir/../services/VideoPlaybackOverlay.hpp" || {
    echo "FAIL: video overlay does not advertise Select-hold exit" >&2
    exit 1
}
grep -q 'text(618, 675, 7, 10, primaryText, "EPISODE")' \
    "$script_dir/../services/VideoPlaybackOverlay.hpp" || {
    echo "FAIL: TV episode navigation is not represented in overlay hints" >&2
    exit 1
}
echo "PASS: evdev controls, presentation cycling, seek repeat isolation, and shared video overlay rendering"
