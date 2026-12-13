#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_WORKSPACE="${KIDDOS_BUILD_WORKSPACE:-$HOME/Projects/Retro-Pixel-Pocket/Build-Workspace}"
OUTPUT="${KIDDOS_VIDEO_PREVIEW_OUTPUT:-$BUILD_WORKSPACE/build/video-overlay-previews}"
MEDIA_ROOT="${KIDDOS_PLAYBACK_TEST_ROOT:-$HOME/KiddOS-Playback-Test}"
FONT_DIR="${KIDDOS_CABIN_FONT_DIR:-$BUILD_WORKSPACE/.kiddos-image-scratch-wifi-ssh-20261208/run-owned-boot-20261209T035309Z-542232/work/storage/.config/emulationstation/themes/rp-pocket/art/fonts}"
ICON="$REPO_ROOT/device/working-ui/assets/tabler-icons/arrows-move.png"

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
    echo "Cabin font from the validated KiddOS runtime rootfs is missing: $FONT_DIR" >&2
    exit 2
}
[[ -f "$ICON" ]] || { echo "Tabler movement icon is missing: $ICON" >&2; exit 2; }

mkdir -p "$OUTPUT"
if [[ "$OUTPUT" == "$REPO_ROOT" || "$OUTPUT" == "$REPO_ROOT"/* ]]; then
    echo "Preview output must stay outside the Git repository" >&2
    exit 2
fi

RENDERER="$OUTPUT/render-video-overlay-preview"
g++ -std=c++17 -Wall -Wextra -Werror \
    $(pkg-config --cflags sdl2) \
    "$SCRIPT_DIR/render_video_overlay_preview.cpp" -o "$RENDERER"

render_preview() {
    local name="$1" title="$2" kind="$3" subtitle="$4" position="$5"
    local duration="$6" paused="$7" mode="$8" video="$9"
    local artwork="${10}" seek="${11}" themeIndex="${12}"
    local ass="$OUTPUT/$name.ass"
    local frame="$OUTPUT/$name.png"
    "$RENDERER" "$ass" "$title" "$kind" "$subtitle" \
        "$position" "$duration" "$paused" "$mode" "$themeIndex"

    local accent panel
    accent="$(awk -F= '$1 == "accent" {print $2}' "$ass.palette")"
    panel="$(awk -F= '$1 == "panel" {print $2}' "$ass.palette")"
    local accent_r="${accent:0:2}" accent_g="${accent:2:2}" accent_b="${accent:4:2}"
    local round_alpha="if(lte(pow(X-clip(X,9,W-10),2)+pow(Y-clip(Y,9,H-10),2),81),alpha(X,Y),0)"
    local filter="[0:v]scale=720:720:force_original_aspect_ratio=decrease,pad=720:720:(ow-iw)/2:(oh-ih)/2:black,subtitles=$ass:fontsdir=$FONT_DIR[base];[1:v]scale=120:120:force_original_aspect_ratio=decrease:flags=lanczos,pad=120:120:(ow-iw)/2:(oh-ih)/2:color=black@0,format=rgba,geq=r='r(X,Y)':g='g(X,Y)':b='b(X,Y)':a='$round_alpha'[art];[2:v]scale=24:24,format=rgba,geq=r=$((16#${accent_r})):g=$((16#${accent_g})):b=$((16#${accent_b})):a='alpha(X,Y)'[move];[base][art]overlay=40:516:format=auto[withart];[withart][move]overlay=582:492:format=auto,format=rgb24[out]"

    ffmpeg -hide_banner -loglevel error -y -ss "$seek" -i "$video" \
        -i "$artwork" -i "$ICON" -filter_complex "$filter" \
        -map '[out]' -frames:v 1 "$frame"
    file "$frame" | rg -q '720 x 720' || {
        echo "Unexpected preview dimensions: $frame" >&2
        exit 1
    }
}

themes=(Blue Purple Green Pink Red Orange Teal Graphite)
for index in "${!themes[@]}"; do
    slug="${themes[$index],,}"
    render_preview "movie-$slug" "My Neighbor Totoro" MOVIE "" 1380 6840 \
        playing fit "$MEDIA_ROOT/movies/Totoro.mp4" \
        "$MEDIA_ROOT/movies/Totoro.png" 4 "$index"
    render_preview "tv-$slug" "Pokemon Master Journeys" TELEVISION \
        "SEASON 01  /  EPISODE 01" 412 1380 paused stretch \
        "$MEDIA_ROOT/tvshows/Pokemon Master Journeys/Season 01/S01E01.mp4" \
        "$MEDIA_ROOT/tvshows/Pokemon Master Journeys/poster.png" 4 "$index"
done

find "$OUTPUT" -maxdepth 1 -type f \
    \( -name 'movie-*.png' -o -name 'tv-*.png' \) -print0 |
    sort -z | xargs -0 sha256sum > "$OUTPUT/SHA256SUMS"
cat > "$OUTPUT/README.txt" <<EOF
KiddOS video overlay visual refinement previews

The 16 720x720 movie and TV previews are rendered from the actual
renderVideoOverlayAss() event generator used by the MPV IPC overlay, with all
eight palettes loaded from ui/ThemePalette.hpp. Each frame uses the existing
private Totoro/Pokemon sample footage, corresponding poster and the deployed
KiddOS Tabler movement icon, tinted with that palette's accent. The host render
plays no audio and writes all output only to Build-Workspace. Movie previews
show Fit and TV previews show Stretch.

Typography uses Cabin-Regular.ttf from the validated KiddOS runtime rootfs:
$FONT_DIR/Cabin-Regular.ttf
EOF
printf '16 720x720 implementation previews written to %s\n' "$OUTPUT"
