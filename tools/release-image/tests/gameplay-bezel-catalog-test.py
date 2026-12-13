#!/usr/bin/env python3
from __future__ import annotations

import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools/release-image"))
from gameplay_bezels import theme_runtime_filename

GENERATOR = ROOT / "tools/release-image/generate-gameplay-bezel-catalog.py"
MANIFEST = ROOT / "design/kiddos-bezels/viewports.json"

with tempfile.TemporaryDirectory(prefix="kiddos-bezel-catalog-test-") as temp:
    output = Path(temp) / "GameplayBezelCatalog.hpp"
    subprocess.run([
        sys.executable, str(GENERATOR), "--manifest", str(MANIFEST),
        "--output", str(output), "--all",
    ], check=True, capture_output=True, text=True)
    generated = output.read_text(encoding="utf-8")
    definitions = json.loads(MANIFEST.read_text(encoding="utf-8"))
    for key, entry in definitions.items():
        viewport = entry["viewport"]
        expected = (
            f'{{"{key}", "kiddos-bezel-{key}.png", "{entry["png"]}", '
            f'{viewport["x"]}, {viewport["y"]}, '
            f'{viewport["width"]}, {viewport["height"]},'
        )
        assert expected in generated, f"catalog geometry disagrees for {key}"
        for theme, asset_path in entry.get("theme_assets", {}).items():
            runtime_name = theme_runtime_filename(key, theme)
            assert f'{{"{theme}", "{runtime_name}", "{asset_path}"}}' \
                in generated
            assert "/" not in runtime_name
    assert "findGameplayBezelForPlatform" in generated
    assert "findGameplayBezelAssetForTheme" in generated
    assert "findGameplayBezelSourceAssetForTheme" in generated
    assert '"arcade-vertical"' in generated

    malformed = Path(temp) / "viewports.json"
    shutil.copyfile(MANIFEST.parent / "gb.png", Path(temp) / "gb.png")
    shutil.copyfile(MANIFEST.parent / "gb.cfg", Path(temp) / "gb.cfg")
    document = json.loads(MANIFEST.read_text(encoding="utf-8"))
    document["gb"]["theme_assets"] = {}
    document["gb"]["viewport"]["y"] = 37
    malformed.write_text(json.dumps(document), encoding="utf-8")
    rejected = subprocess.run([
        sys.executable, str(GENERATOR), "--manifest", str(malformed),
        "--output", str(Path(temp) / "invalid.hpp"), "--platform", "gb",
    ], capture_output=True, text=True)
    assert rejected.returncode != 0
    assert "viewport opening is not fully transparent" in rejected.stderr

    for field, value in (("x", 1), ("y", 720), ("width", 721),
                         ("height", 0)):
        document = json.loads(MANIFEST.read_text(encoding="utf-8"))
        document["gb"]["theme_assets"] = {}
        document["gb"]["viewport"][field] = value
        malformed.write_text(json.dumps(document), encoding="utf-8")
        rejected = subprocess.run([
            sys.executable, str(GENERATOR), "--manifest", str(malformed),
            "--output", str(Path(temp) / "out-of-bounds.hpp"),
            "--platform", "gb",
        ], capture_output=True, text=True)
        assert rejected.returncode != 0, f"accepted out-of-bounds {field}"
        assert "viewport falls outside" in rejected.stderr

print("PASS: all approved viewport definitions derive from their transparent openings")
