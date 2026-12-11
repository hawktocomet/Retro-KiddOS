#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd -- "$script_dir/../../.." && pwd)"
root="$(realpath -- "$root")"
workspace="$(realpath -m -- "${KIDDOS_BUILD_WORKSPACE:-$root/../Build-Workspace}")"
test_library="$workspace/kiddos-test-library-20261210/package/payload"
output="$workspace/build/game-platform-icon-previews"
font="${KIDDOS_CABIN_BOLD_FONT:-$HOME/Projects/Retro-Pixel-Pocket/Archives/RetroKiddOS-Dump/device/firmware/usr/config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf}"

[[ "$output" == "$workspace"/* && "$output" != "$root"/* ]] || {
    echo "Preview output must stay outside the Git repository." >&2
    exit 2
}
[[ -f "$font" ]] || { echo "Cabin Bold font unavailable: $font" >&2; exit 2; }
for relative in "gb/Kirby's Dream Land.png" \
    "gbc/Game & Watch Gallery 3.png" "gba/SD Gundam Force.png" \
    "nes/Pirates!.png" "snes/Final Fight 2.png" \
    "megadrive/Sparkster.png" "ngp/King of Fighters R-1.png" \
    "ngpc/Neo Turf Masters.png" "arcade/sidearms.png" \
    "arcade/stmblade.png" "arcade/scramble.png" "arcade/1942.png"; do
    [[ -f "$test_library/$relative" ]] || {
        echo "Test library artwork missing: $test_library/$relative" >&2
        exit 2
    }
done

renderer="$workspace/build/render-platform-icon-previews"
preview_files=()
mkdir -p "$(dirname -- "$renderer")" "$output"
c++ -std=c++17 -Wall -Wextra -Werror \
    $(pkg-config --cflags sdl2 SDL2_image SDL2_ttf) \
    "$script_dir/platform_icon_grid_preview.cpp" \
    "$root/device/working-ui/ui/ArtworkGrid.cpp" \
    -o "$renderer" \
    $(pkg-config --libs sdl2 SDL2_image SDL2_ttf)
SDL_VIDEODRIVER=dummy "$renderer" \
    "$root/device/working-ui/assets" "$test_library" "$output" "$font"
for page in handheld-console console-pocket arcade-orientation; do
    for theme in Blue Purple Green Pink Red Orange Teal Graphite; do
        file "$output/game-platform-icons-$page-$theme.png" | \
            rg -q '720 x 720' || {
                echo "Invalid preview for $page/$theme." >&2
                exit 1
            }
        preview_files+=("$output/game-platform-icons-$page-$theme.png")
    done
done
(( ${#preview_files[@]} == 24 ))
sha256sum "${preview_files[@]}" > "$output/SHA256SUMS"
cat > "$output/README.txt" <<'EOF'
Approved KiddOS platform badge previews

Twenty-four production 720x720 Choose and Play screens cover all eight themes
and three pages of representative, existing local game artwork: handheld
consoles, console/pocket systems, and horizontal/vertical arcade titles. The
actual supplied 48x48 color icons are drawn into the production top-right
platform badges. The existing category badges remain in the bottom-right.
The platform icon pixels are not theme-modulated; badge backgrounds follow
the production KiddOS theme palette.
EOF
printf 'Rendered 24 production 720x720 platform icon previews across eight themes: %s\n' "$output"
