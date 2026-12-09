#!/usr/bin/env bash
set -euo pipefail

test_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
source_dir="$(cd -- "$test_dir/.." && pwd)"
overlay_cpp="$source_dir/services/VideoPlaybackOverlay.cpp"
overlay_hpp="$source_dir/services/VideoPlaybackOverlay.hpp"
launch_arguments="$source_dir/services/MpvLaunchArguments.hpp"

fail() { echo "FAIL: $*" >&2; exit 1; }

grep -Fq 'observeCommand(PROPERTY_PAUSE, "pause")' "$overlay_cpp" ||
    fail "the shared overlay must observe MPV's actual pause property"
grep -Fq 'state.paused ? "PAUSED" : "PLAYING"' "$overlay_hpp" ||
    fail "the overlay must show the current pause state"
grep -Fq 'ASS_OVERLAY_ID = 1' "$overlay_cpp" ||
    fail "the shared ASS elements must use one MPV overlay id"
grep -Fq 'joinAssEvents(events)' "$overlay_cpp" ||
    fail "ASS elements must be sent as one multiline overlay update"
grep -Fq 'pendingArtworkFiles.emplace(requestId, artworkFile)' "$overlay_cpp" ||
    fail "bitmap sources must remain available until MPV acknowledges each update"
grep -Fq 'removeAssOverlayCommand' "$overlay_cpp" ||
    fail "overlay ids must be removed when playback ends or controls hide"
grep -Fq 'kVideoOverlayIdleTimeout = std::chrono::seconds(3)' "$overlay_hpp" ||
    fail "overlay idle timeout must remain three seconds"
grep -Fq 'kVideoOverlayFadeDuration = std::chrono::milliseconds(250)' "$overlay_hpp" ||
    fail "overlay fade target must remain 250 milliseconds"
grep -Fq 'overlay-add' "$overlay_cpp" || fail "artwork must use MPV's bitmap overlay"

for launcher in MovieLauncher.cpp TVShowLauncher.cpp; do
    file="$source_dir/services/$launcher"
    grep -Fq 'MpvLaunchArguments.hpp' "$file" ||
        fail "$launcher must use the tested shared MPV argument builder"
    grep -Fq 'videoOverlay.poll' "$file" ||
        fail "$launcher must service the shared overlay"
    grep -Fq 'videoOverlay.clear()' "$file" ||
        fail "$launcher must clean up the overlay at playback exit"
    if [[ "$launcher" == MovieLauncher.cpp ]]; then
        grep -Fq 'movieMpvLaunchArguments(' "$file" ||
            fail "$launcher must use the movie launch argument vector"
    else
        grep -Fq 'tvMpvLaunchArguments(' "$file" ||
            fail "$launcher must use the TV launch argument vector"
    fi
    ! grep -Fq '"--osd-bar-' "$file" ||
        fail "$launcher must not draw MPV's generic seek bar"
done

grep -Fq '"--vo=sdl"' "$launch_arguments" ||
    fail "the generated launch arguments must keep SDL video output"
grep -Fq '"--input-gamepad=no"' "$launch_arguments" ||
    fail "the generated launch arguments must keep MPV SDL gamepad input disabled"
grep -Fq '"--osd-font=Cabin"' "$launch_arguments" ||
    fail "the KiddOS Cabin overlay font must be selected where available"
if grep -Fq 'sub-fonts-dir' "$launch_arguments"; then
    fail "the generated arguments must not depend on unsupported sub-fonts-dir"
fi

! grep -Fq '"--video-aspect-override=1:1"' \
    "$source_dir/services/TVShowLauncher.cpp" ||
    fail "TV startup must not force square stretch"

echo "PASS: movies and TV share a persistent, timed KiddOS overlay with MPV-owned cleanup"
