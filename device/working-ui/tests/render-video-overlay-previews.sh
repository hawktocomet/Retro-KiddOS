#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_WORKSPACE="${KIDDOS_BUILD_WORKSPACE:-$HOME/Projects/Retro-Pixel-Pocket/Build-Workspace}"
OUTPUT="${KIDDOS_VIDEO_PREVIEW_OUTPUT:-$BUILD_WORKSPACE/build/video-overlay-previews}"
MEDIA_ROOT="${KIDDOS_PLAYBACK_TEST_ROOT:-$HOME/KiddOS-Playback-Test}"
FONT_DIR="${KIDDOS_CABIN_FONT_DIR:-$BUILD_WORKSPACE/.kiddos-image-scratch-wifi-ssh-20261208/run-owned-boot-20261209T035309Z-542232/work/storage/.config/emulationstation/themes/rp-pocket/art/fonts}"

[[ "$OUTPUT" == "$BUILD_WORKSPACE"/* ]] || {
    echo "Preview output must stay under Build-Workspace" >&2
    exit 2
}
[[ -f "$MEDIA_ROOT/movies/Totoro.mp4" && -f "$MEDIA_ROOT/movies/Totoro.png" ]] || {
    echo "Totoro sample movie or poster is missing" >&2
    exit 2
}
[[ -f "$MEDIA_ROOT/tvshows/Pokemon Master Journeys/Season 01/S01E01.mp4" && \
   -f "$MEDIA_ROOT/tvshows/Pokemon Master Journeys/poster.png" ]] || {
    echo "Pokemon TV sample episode or poster is missing" >&2
    exit 2
}
[[ -f "$FONT_DIR/Cabin-Regular.ttf" ]] || {
    echo "Cabin font from the validated release rootfs is missing: $FONT_DIR" >&2
    exit 2
}

mkdir -p "$OUTPUT"
if [[ "$OUTPUT" == "$REPO_ROOT" || "$OUTPUT" == "$REPO_ROOT"/* ]]; then
    echo "Preview output must stay outside the Git repository" >&2
    exit 2
fi

RENDERER="$OUTPUT/render-video-overlay-preview"
g++ -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/render_video_overlay_preview.cpp" -o "$RENDERER"

render_preview() {
    local name="$1" title="$2" kind="$3" subtitle="$4" position="$5"
    local duration="$6" paused="$7" mode="$8" video="$9" artwork="${10}" seek="${11}"
    local ass="$OUTPUT/$name.ass"
    local frame="$OUTPUT/$name.png"
    "$RENDERER" "$ass" "$title" "$kind" "$subtitle" \
        "$position" "$duration" "$paused" "$mode"
    ffmpeg -hide_banner -loglevel error -y -ss "$seek" -i "$video" -i "$artwork" \
        -filter_complex \
        "[0:v]scale=720:720:force_original_aspect_ratio=decrease,pad=720:720:(ow-iw)/2:(oh-ih)/2:black,subtitles=$ass:fontsdir=$FONT_DIR[base];[1:v]scale=124:124:force_original_aspect_ratio=decrease,pad=124:124:(ow-iw)/2:(oh-ih)/2:color=black@0,format=rgba[art];[base][art]overlay=38:514:format=auto,format=rgb24[out]" \
        -map '[out]' -frames:v 1 "$frame"
    file "$frame" | rg -q '720 x 720' || {
        echo "Unexpected preview dimensions: $frame" >&2
        exit 1
    }
}

render_preview movie "My Neighbor Totoro" MOVIE "" 1380 6840 playing fit \
    "$MEDIA_ROOT/movies/Totoro.mp4" "$MEDIA_ROOT/movies/Totoro.png" 4
render_preview tv "Pokemon Master Journeys" TV \
    "SEASON 01  /  EPISODE 01" 412 1380 paused crop \
    "$MEDIA_ROOT/tvshows/Pokemon Master Journeys/Season 01/S01E01.mp4" \
    "$MEDIA_ROOT/tvshows/Pokemon Master Journeys/poster.png" 4

sha256sum "$OUTPUT/movie.ass" "$OUTPUT/movie.png" "$OUTPUT/tv.ass" "$OUTPUT/tv.png" \
    > "$OUTPUT/SHA256SUMS"
cat > "$OUTPUT/README.txt" <<EOF
KiddOS video overlay implementation previews

Both preview images are 720x720 host renders. The ASS subtitle bodies come
directly from renderVideoOverlayAss() in VideoPlaybackOverlay.hpp, the same
function used by the playback IPC client. The 124x124 poster is centered inside
the 132x132 frame at the implementation's configured position. Source video
and poster files are the existing private test samples; no audio was played and
no media was copied into the repository or release image.

Movie: My Neighbor Totoro, active playback, Fit, 23:00 / 1:54:00.
TV: Pokemon Master Journeys, Season 01 Episode 01, paused, Crop, 06:52 / 23:00.
Cabin font: $FONT_DIR/Cabin-Regular.ttf
EOF
printf '720x720 implementation previews written to %s\n' "$OUTPUT"
