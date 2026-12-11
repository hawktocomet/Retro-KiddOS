#!/usr/bin/env python3
"""Generate the C++ gameplay-bezel catalog from design/kiddos-bezels JSON."""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import sys

from PIL import Image

from gameplay_bezels import theme_runtime_filename


def load_definitions(manifest_path: Path, keys: list[str]) -> list[dict[str, object]]:
    root = manifest_path.parent.resolve()
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    result = []
    for key in keys:
        entry = manifest.get(key)
        if not isinstance(entry, dict):
            raise ValueError(f"missing bezel entry: {key}")
        canvas = entry.get("canvas")
        viewport = entry.get("viewport")
        if canvas != [720, 720] or not isinstance(viewport, dict):
            raise ValueError(f"{key}: expected a 720x720 canvas and viewport")
        x, y, width, height = (viewport.get(field) for field in
                               ("x", "y", "width", "height"))
        if not all(isinstance(value, int) and not isinstance(value, bool)
                   for value in (x, y, width, height)):
            raise ValueError(f"{key}: viewport coordinates must be integers")
        if x < 0 or y < 0 or width <= 0 or height <= 0 or \
                x + width > 720 or y + height > 720:
            raise ValueError(f"{key}: viewport falls outside the 720x720 canvas")

        png_name = entry.get("png")
        overlay_name = entry.get("overlay")
        if not isinstance(png_name, str) or not isinstance(overlay_name, str):
            raise ValueError(f"{key}: missing PNG or overlay filename")
        if Path(png_name).name != png_name or Path(overlay_name).name != overlay_name:
            raise ValueError(f"{key}: asset filenames must stay beside the manifest")
        image_path = root / png_name
        config_path = root / overlay_name
        if not image_path.is_file() or not config_path.is_file():
            raise ValueError(f"{key}: missing approved bezel PNG or config")
        if image_path.is_symlink() or config_path.is_symlink():
            raise ValueError(f"{key}: bezel inputs must be regular files")
        with Image.open(image_path) as image:
            if image.size != (720, 720):
                raise ValueError(f"{key}: bezel image must be exactly 720x720")
            alpha = image.convert("RGBA").getchannel("A")
            if alpha.crop((x, y, x + width, y + height)).getextrema() != (0, 0):
                raise ValueError(f"{key}: viewport opening is not fully transparent")
            histogram = alpha.histogram()
            if histogram[0] != width * height or histogram[255] != 720 * 720 - width * height:
                raise ValueError(f"{key}: bezel alpha mask does not match viewport")
            base_alpha = alpha.tobytes()

        raw_theme_assets = entry.get("theme_assets", {})
        if not isinstance(raw_theme_assets, dict):
            raise ValueError(f"{key}: theme_assets must be a theme-to-path map")
        theme_assets = []
        for theme_name, relative_name in raw_theme_assets.items():
            if not isinstance(theme_name, str) or not re.fullmatch(
                    r"[A-Za-z][A-Za-z0-9_-]*", theme_name):
                raise ValueError(f"{key}: invalid theme name {theme_name!r}")
            if not isinstance(relative_name, str):
                raise ValueError(f"{key}/{theme_name}: invalid theme asset path")
            relative_path = Path(relative_name)
            if (relative_path.is_absolute() or
                    any(part in ("", ".", "..") for part in relative_path.parts)):
                raise ValueError(f"{key}/{theme_name}: unsafe theme asset path")
            themed_path = root / relative_path
            if not themed_path.is_file() or themed_path.is_symlink():
                raise ValueError(f"{key}/{theme_name}: missing regular theme bezel")
            try:
                with Image.open(themed_path) as themed_image:
                    if themed_image.size != (720, 720):
                        raise ValueError(
                            f"{key}/{theme_name}: bezel image must be exactly 720x720")
                    themed_alpha = themed_image.convert("RGBA").getchannel("A")
                    if themed_alpha.tobytes() != base_alpha:
                        raise ValueError(
                            f"{key}/{theme_name}: alpha differs from approved base geometry")
                    if themed_alpha.crop((x, y, x + width, y + height)).getbbox():
                        raise ValueError(
                            f"{key}/{theme_name}: gameplay opening is not fully transparent")
            except OSError as error:
                raise ValueError(
                    f"{key}/{theme_name}: invalid themed bezel PNG: {error}") from error
            theme_assets.append({
                "theme": theme_name,
                "asset_name": theme_runtime_filename(key, theme_name),
                "source_asset_name": relative_path.as_posix(),
            })
        theme_filenames = [asset["asset_name"] for asset in theme_assets]
        if len(theme_filenames) != len(set(theme_filenames)):
            raise ValueError(f"{key}: theme names collide in runtime filenames")
        cfg = config_path.read_text(encoding="utf-8")
        if f'overlay0_overlay = "{png_name}"' not in cfg or \
                "overlay0_full_screen = true" not in cfg:
            raise ValueError(f"{key}: overlay config disagrees with the asset")
        result.append({
            "key": key,
            "asset_name": f"kiddos-bezel-{key}.png",
            "source_asset_name": png_name,
            "x": x,
            "y": y,
            "width": width,
            "height": height,
            "theme_assets": theme_assets,
        })
    return result


def generate_header(definitions: list[dict[str, object]]) -> str:
    theme_tables = []
    definition_rows = []
    for index, item in enumerate(definitions):
        themes = item["theme_assets"]
        if themes:
            theme_tables.append(
                f"inline constexpr GameplayBezelThemeAsset "
                f"kGameplayBezelThemeAssets{index}[] = {{\n" +
                ",\n".join(
                    f'    {{"{asset["theme"]}", "{asset["asset_name"]}", '
                    f'"{asset["source_asset_name"]}"}}'
                    for asset in themes
                ) + "\n};"
            )
            theme_pointer = f"kGameplayBezelThemeAssets{index}"
            theme_count = f"sizeof({theme_pointer}) / sizeof({theme_pointer}[0])"
        else:
            theme_pointer = "nullptr"
            theme_count = "0"
        definition_rows.append(
            f'    {{"{item["key"]}", "{item["asset_name"]}", '
            f'"{item["source_asset_name"]}", '
            f'{item["x"]}, {item["y"]}, {item["width"]}, '
            f'{item["height"]}, {theme_pointer}, {theme_count}}}'
        )
    rows = ",\n".join(definition_rows)
    tables = "\n\n".join(theme_tables)
    return f'''// Generated from design/kiddos-bezels/viewports.json. Do not edit.
#pragma once

#include <cstddef>
#include <string_view>

namespace KiddosGames {{

struct GameplayBezelThemeAsset {{
    std::string_view theme;
    std::string_view assetName;
    std::string_view sourceAssetName;
}};

struct GameplayBezelDefinition {{
    std::string_view key;
    std::string_view assetName;
    std::string_view sourceAssetName;
    int x;
    int y;
    int width;
    int height;
    const GameplayBezelThemeAsset* themeAssets;
    std::size_t themeAssetCount;
}};

{tables}

inline constexpr GameplayBezelDefinition kGameplayBezels[] = {{
{rows}
}};

inline constexpr const GameplayBezelDefinition* findGameplayBezelDefinition(
    std::string_view key) {{
    for (const auto& bezel : kGameplayBezels)
        if (bezel.key == key) return &bezel;
    return nullptr;
}}

inline constexpr const GameplayBezelDefinition* findGameplayBezelForPlatform(
    std::string_view platform, bool arcadeVertical = false) {{
    if (platform == "arcade")
        return findGameplayBezelDefinition(arcadeVertical
            ? "arcade-vertical" : "arcade-horizontal");
    return findGameplayBezelDefinition(platform);
}}

inline constexpr std::string_view findGameplayBezelAssetForTheme(
    const GameplayBezelDefinition& bezel, std::string_view theme) {{
    for (std::size_t index = 0; index < bezel.themeAssetCount; ++index)
        if (bezel.themeAssets[index].theme == theme)
            return bezel.themeAssets[index].assetName;
    return bezel.assetName;
}}

inline constexpr std::string_view findGameplayBezelSourceAssetForTheme(
    const GameplayBezelDefinition& bezel, std::string_view theme) {{
    for (std::size_t index = 0; index < bezel.themeAssetCount; ++index)
        if (bezel.themeAssets[index].theme == theme)
            return bezel.themeAssets[index].sourceAssetName;
    return bezel.sourceAssetName;
}}

}} // namespace KiddosGames
'''


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--manifest", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--platform", action="append", default=[])
    parser.add_argument("--all", action="store_true")
    args = parser.parse_args()
    try:
        manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
        keys = list(manifest) if args.all else (args.platform or ["gb"])
        if not keys or any(not re.fullmatch(r"[a-z0-9-]+", key) for key in keys):
            raise ValueError("invalid or empty bezel platform list")
        definitions = load_definitions(args.manifest, keys)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(generate_header(definitions), encoding="utf-8")
    except (OSError, ValueError, json.JSONDecodeError) as error:
        print(f"gameplay bezel catalog: {error}", file=sys.stderr)
        return 1
    print(f"Generated {len(definitions)} bezel viewport definition(s) from {args.manifest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
