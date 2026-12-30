#!/usr/bin/env python3
"""Ensure SYSTEM fallback and inventory use the exact staged UI payload."""

from __future__ import annotations

import importlib.util
import json
from pathlib import Path
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[3]
BUILDER_PATH = ROOT / "tools/release-image/build-owned-boot.py"
spec = importlib.util.spec_from_file_location("kiddos_owned_boot", BUILDER_PATH)
builder = importlib.util.module_from_spec(spec)
assert spec.loader is not None
spec.loader.exec_module(builder)


def write(path: Path, content: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(content)
    path.chmod(0o755)


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-runtime-payload-") as value:
        root = Path(value)
        games = root / "games"
        fallback = root / "system/runtime/roms"
        ui = b"single-authoritative-ui-payload"
        hardware = b"retropixel-server-payload"
        write(games / ".kiddos/kiddos-ui", ui)
        write(games / ".kiddos/retropixel-server", hardware)
        for asset in ("games.png", "music.png", "movies.png", "tv-shows.png",
                      "retro-kiddos-emblem.png", "kiddos-home-badge.png",
                      "platform-icons.png"):
            write(games / ".kiddos-ui-assets" / asset, b"asset")

        expected = {"ui": builder.sha256(games / ".kiddos/kiddos-ui"),
                    "hardware": builder.sha256(games / ".kiddos/retropixel-server")}
        with patch.dict(builder.EXPECTED, expected):
            inventory = builder.runtime_manifest(games, fallback)
            builder.verify_runtime_inventory(games, inventory, fallback)
            embedded_inventory = json.loads(
                (fallback.parent / "runtime-inventory.json").read_text())
            record = next(item for item in embedded_inventory["files"]
                          if item["path"] == ".kiddos/kiddos-ui")
            if record["sha256"] != expected["ui"] or record["size"] != len(ui):
                raise SystemExit("SYSTEM inventory did not record the compiled UI")

            (fallback / ".kiddos/kiddos-ui").write_bytes(b"different-ui-payload")
            try:
                builder.verify_runtime_inventory(games, inventory, fallback)
            except ValueError as error:
                if "SYSTEM embedded runtime differs" not in str(error):
                    raise
            else:
                raise SystemExit("mismatched SYSTEM UI passed the runtime inventory gate")
    print("PASS: inventory and SYSTEM fallback match the authoritative staged UI; mismatch rejected")


if __name__ == "__main__":
    main()
