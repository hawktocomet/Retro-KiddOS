#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD_WORKSPACE="${KIDDOS_BUILD_WORKSPACE:-$HOME/Projects/Retro-Pixel-Pocket/Build-Workspace}"
CONTENT_ROOT="${KIDDOS_HOME_PREVIEW_CONTENT:-$BUILD_WORKSPACE/build/development-provisioning-20261209-final/development-GAMES}"
FONT="${KIDDOS_CABIN_BOLD_FONT:-$HOME/Projects/Retro-Pixel-Pocket/Archives/RetroKiddOS-Dump/device/firmware/usr/config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf}"
OUTPUT="${KIDDOS_HOME_PREVIEW_OUTPUT:-$BUILD_WORKSPACE/build/home-header-previews}"
ASSETS="$REPO_ROOT/device/working-ui/assets"
TIMEZONE_CONFIG="$REPO_ROOT/device/working-ui/defaults/home-timezone.conf"
BEZEL_CATALOG="$OUTPUT/generated"
BEZEL_GENERATOR="$REPO_ROOT/tools/release-image/generate-gameplay-bezel-catalog.py"
BEZEL_MANIFEST="$REPO_ROOT/design/kiddos-bezels/viewports.json"

[[ "$OUTPUT" == "$BUILD_WORKSPACE"/* ]] || {
    echo "Preview output must stay under Build-Workspace" >&2
    exit 2
}
[[ "$OUTPUT" != "$REPO_ROOT" && "$OUTPUT" != "$REPO_ROOT"/* ]] || {
    echo "Preview output must stay outside the Git repository" >&2
    exit 2
}
[[ -f "$FONT" ]] || { echo "KiddOS Cabin-Bold.ttf is missing: $FONT" >&2; exit 2; }
for relative in \
    "gb/Bubble Bobble.png" \
    "movies/Totoro.png" \
    "music/Yoshis Island/cover.png" \
    "tvshows/Pokemon Master Journeys/poster.png"; do
    [[ -f "$CONTENT_ROOT/$relative" ]] || {
        echo "Required local Home preview artwork is missing: $CONTENT_ROOT/$relative" >&2
        exit 2
    }
done

mkdir -p "$OUTPUT"
mkdir -p "$BEZEL_CATALOG"
python3 "$BEZEL_GENERATOR" --manifest "$BEZEL_MANIFEST" \
    --output "$BEZEL_CATALOG/GameplayBezelCatalog.hpp" --all
RENDERER="$OUTPUT/render-kiddos-home-preview"
g++ -std=c++17 -Wall -Wextra -Werror \
    -ffunction-sections -fdata-sections \
    $(pkg-config --cflags sdl2 SDL2_image SDL2_ttf) \
    -I"$BEZEL_CATALOG" \
    "$SCRIPT_DIR/home_visual_preview.cpp" \
    "$REPO_ROOT/device/working-ui/app/ParentCenter.cpp" \
    "$REPO_ROOT/device/working-ui/screens/HomeScreen.cpp" \
    "$REPO_ROOT/device/working-ui/screens/SystemScreens.cpp" \
    "$REPO_ROOT/device/working-ui/screens/ParentScreen.cpp" \
    "$REPO_ROOT/device/working-ui/screens/WifiScreen.cpp" \
    "$REPO_ROOT/device/working-ui/screens/MusicScreens.cpp" \
    "$REPO_ROOT/device/working-ui/ui/SharedHeader.cpp" \
    "$REPO_ROOT/device/working-ui/ui/ArtworkGrid.cpp" \
    "$REPO_ROOT/device/working-ui/services/GameProgressStore.cpp" \
    "$REPO_ROOT/device/working-ui/services/GameAssistanceStore.cpp" \
    "$REPO_ROOT/device/working-ui/services/GameVisualStyleStore.cpp" \
    "$REPO_ROOT/device/working-ui/services/GameDisplayProfileStore.cpp" \
    "$REPO_ROOT/device/working-ui/services/MediaDisplayProfileStore.cpp" \
    "$REPO_ROOT/device/working-ui/services/GameplayViewportResolver.cpp" \
    "$REPO_ROOT/device/working-ui/services/LibraryData.cpp" \
    -o "$RENDERER" \
    -Wl,--gc-sections \
    $(pkg-config --libs sdl2 SDL2_image SDL2_ttf)

KIDDOS_BEZEL_PREVIEW_ROOT="$REPO_ROOT/design/kiddos-bezels" \
SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-dummy}" "$RENDERER" \
    "$FONT" "$ASSETS" "$CONTENT_ROOT" "$OUTPUT" "$TIMEZONE_CONFIG"

count=0
preview_files=()
for screen in home games movies tv-shows music now-playing start-menu \
              parent-center parent-settings wifi-settings game-visual-platforms \
              game-visual-bezel-gb game-visual-bezel-gbc \
              game-visual-bezel-gba game-visual-bezel-nes \
              game-visual-bezel-snes game-visual-bezel-genesis \
              game-visual-bezel-ngp game-visual-bezel-ngpc \
              game-visual-clean game-visual-soft game-visual-lcd-grid \
              game-visual-scanlines game-visual-lightweight-crt \
              game-visual-palette-gbc game-visual-palette-classic-green \
              game-visual-palette-grayscale game-visual-arcade-horizontal \
              game-visual-scaling-fit game-visual-scaling-stretch \
              movies-scaling-fit movies-scaling-stretch \
              tv-scaling-fit tv-scaling-stretch; do
    for theme in Blue Purple Green Pink Red Orange Teal Graphite; do
        preview="$OUTPUT/$screen-$theme.png"
        file "$preview" | rg -q '720 x 720' || {
            echo "Unexpected $screen preview dimensions: $preview" >&2
            exit 1
        }
        preview_files+=("$preview")
        count=$((count + 1))
    done
done
(( count == 272 ))
sha256sum "${preview_files[@]}" > "$OUTPUT/SHA256SUMS"
cat > "$OUTPUT/README.txt" <<EOF
KiddOS shared header previews

Two hundred seventy-two 720x720 previews cover thirty-four representative screens in all eight KiddOS
themes. They use the production shared header, Home renderer, system menu,
Parent Center, Parent audio settings, Wi-Fi settings, music Now Playing
renderer, artwork-grid renderer and KiddOS theme palettes. The four content
selection previews render the production artwork grid and category icons with
the local development samples.
The Game Visual Settings previews use the production Parent Center renderer,
show each of the ten supplied theme-specific bezels, all five effects over the
GB bezel, all platforms, and
and separate Fit and Stretch configurations without a bezel. Movie and TV
Parent Mode pages show both saved scaling choices with the same shared media
scaling resolver used by MPV launch and presentation switching.
Separate Game Boy preview sets show GBC, classic green and grayscale palettes.
Arcade Game Visual Settings previews show the accepted horizontal bezel and
manifest viewport. Fit without a bezel delegates aspect ratio to the loaded
RetroArch core so portrait Arcade games retain their native geometry.

The Wi-Fi state is deliberately set to Off in every preview. The production
clock uses the packaged timezone configuration and remains populated
independently of Wi-Fi. Preview output is private build evidence, kept outside
the Git repository.
EOF
printf 'Rendered and validated %d screen previews in %s\n' "$count" "$OUTPUT"
