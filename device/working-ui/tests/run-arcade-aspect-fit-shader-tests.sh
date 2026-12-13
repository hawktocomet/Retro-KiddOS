#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
TEMP_DIR="$(mktemp -d /tmp/kiddos-arcade-aspect-fit.XXXXXX)"
trap 'rm -rf "$TEMP_DIR"' EXIT

"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror \
    "$SCRIPT_DIR/arcade_aspect_fit_shader_test.cpp" \
    "$SCRIPT_DIR/../services/ArcadeAspectFitShader.cpp" \
    -o "$TEMP_DIR/arcade-aspect-fit-test"
"$TEMP_DIR/arcade-aspect-fit-test" "$TEMP_DIR/runtime"
if command -v glslangValidator >/dev/null 2>&1; then
    shader="$TEMP_DIR/runtime/chain/arcade-aspect-fit.glsl"
    {
        printf '#define VERTEX\n'
        cat "$shader"
    } > "$TEMP_DIR/arcade-aspect-fit.vert"
    {
        printf '#define FRAGMENT\n#define _HAS_ORIGINALASPECT_UNIFORMS\n'
        cat "$shader"
    } > "$TEMP_DIR/arcade-aspect-fit.frag"
    glslangValidator -S vert "$TEMP_DIR/arcade-aspect-fit.vert" >/dev/null
    glslangValidator -S frag "$TEMP_DIR/arcade-aspect-fit.frag" >/dev/null
fi
echo "Arcade aspect-fit shader tests passed"
