#!/usr/bin/env bash
set -Eeuo pipefail

ROOT="$(cd -- "$(dirname -- "$BASH_SOURCE")/../.." && pwd)"
SOURCE="$ROOT/firmware/branding/kiddos-boot-logo.png"
OUTPUT="$1"

command -v magick >/dev/null || { echo 'missing required tool: magick' >&2; exit 2; }
[[ -f "$SOURCE" && -n "$OUTPUT" ]] || { echo "missing official KiddOS boot logo or output path" >&2; exit 2; }
mkdir -p "$OUTPUT"

# Preserve source orientation, proportions, and colors. The source is square;
# gravity and extent keep a future non-square source centered.
magick "$SOURCE" -auto-orient -filter Lanczos -resize 720x720 \
    -gravity center -background black -extent 720x720 -strip -depth 8 \
    -define png:exclude-chunk=all "PNG24:$OUTPUT/kiddos-boot-logo-720.png"

# U-Boot's bmp display command accepts the conventional 24-bit BMP3 layout.
magick "$OUTPUT/kiddos-boot-logo-720.png" -strip -type TrueColor -depth 8 \
    -define bmp:format=bmp3 "BMP3:$OUTPUT/kiddos-boot-logo-720.bmp"

# RG351P's native 640x480 framebuffer selects splash-640.png in initramfs.
# Fit the square artwork into the available height and center it on black.
magick "$SOURCE" -auto-orient -filter Lanczos -resize 480x480 \
    -gravity center -background black -extent 640x480 -strip -depth 8 \
    -define png:exclude-chunk=all "PNG24:$OUTPUT/kiddos-boot-logo-640x480.png"

[[ "$(magick identify -format '%wx%h' "$OUTPUT/kiddos-boot-logo-720.png")" == "720x720" ]] || {
    echo 'generated KiddOS PNG does not have the expected 720x720 RGB format' >&2
    exit 3
}
[[ "$(file -b "$OUTPUT/kiddos-boot-logo-720.png")" == *"8-bit/color RGB"* ]] || {
    echo 'generated KiddOS PNG is not 8-bit RGB' >&2
    exit 3
}
[[ "$(file -b "$OUTPUT/kiddos-boot-logo-720.bmp")" == *"720 x 720 x 24"* ]] || {
    echo 'generated KiddOS BMP is not a 720x720 24-bit image' >&2
    exit 3
}
[[ "$(magick identify -format '%wx%h' "$OUTPUT/kiddos-boot-logo-640x480.png")" == "640x480" ]] || {
    echo 'generated native boot splash does not have the expected 640x480 dimensions' >&2
    exit 3
}

sha256sum "$SOURCE" "$OUTPUT/kiddos-boot-logo-720.png" \
    "$OUTPUT/kiddos-boot-logo-720.bmp" "$OUTPUT/kiddos-boot-logo-640x480.png"
