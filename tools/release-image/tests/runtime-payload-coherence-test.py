#!/usr/bin/env python3
"""Ensure mandatory runtime files have one authoritative SYSTEM copy."""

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


def write(path: Path, content: bytes, mode: int = 0o755) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(content)
    path.chmod(mode)


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-runtime-payload-") as value:
        root = Path(value)
        system = root / "system"
        ui = b"single-authoritative-ui-payload"
        hardware = b"retropixel-server-payload"
        write(system / "usr/bin/kiddos-ui", ui)
        write(system / "usr/libexec/kiddos-ui-launch", b"ui-launch")
        write(system / "usr/libexec/kiddos/retropixel-server", hardware)
        write(system / "usr/libexec/kiddos/wifi-helper", b"wifi-helper")
        write(system / "usr/lib/kiddos/libkiddos-system-overlay.so",
              b"system-overlay-hook")
        write(system / "usr/lib/libretro/gambatte_libretro.so", b"core", 0o644)
        asset_names = (
            "LICENSE", "arrows-move.png", "circle-letter-a.png", "games.png",
            "kiddos-home-badge.png", "lock.png", "lucide-icons-LICENSE.txt",
            "movies.png", "music.png", "platform-icons.png",
            "retro-kiddos-emblem.png", "settings.png", "tv-shows.png",
        )
        for asset in asset_names:
            write(system / "usr/share/kiddos/ui-assets" / asset, b"asset", 0o644)

        expected = {"ui": builder.sha256(system / "usr/bin/kiddos-ui"),
                    "hardware": builder.sha256(system / "usr/libexec/kiddos/retropixel-server"),
                    "game_overlay": builder.sha256(
                        system / "usr/lib/kiddos/libkiddos-system-overlay.so")}
        with patch.dict(builder.EXPECTED, expected):
            inventory = builder.runtime_manifest(system)
            builder.verify_runtime_inventory(system, inventory)
            record = next(item for item in inventory["files"]
                          if item["path"] == ".kiddos/kiddos-ui")
            if record["sha256"] != expected["ui"] or record["size"] != len(ui):
                raise SystemExit("SYSTEM inventory did not record the compiled UI")

            (system / record["system_path"]).write_bytes(b"different-ui-payload")
            try:
                builder.verify_runtime_inventory(system, inventory)
            except ValueError as error:
                if "SYSTEM runtime inventory does not match" not in str(error):
                    raise
            else:
                raise SystemExit("mismatched SYSTEM UI passed the direct runtime inventory gate")
    print("PASS: direct SYSTEM runtime inventory matches its payload and rejects tampering")


if __name__ == "__main__":
    main()
