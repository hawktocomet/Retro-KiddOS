#!/usr/bin/env python3
from __future__ import annotations

import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


SCRIPT = Path(__file__).resolve().parents[1] / "build-development-provisioning.py"
SPEC = importlib.util.spec_from_file_location("development_provisioning", SCRIPT)
assert SPEC and SPEC.loader
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def write(path: Path, value: bytes) -> Path:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(value)
    return path


class DevelopmentProvisioningTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory(prefix="kiddos-dev-provisioning-test-")
        self.root = Path(self.temp.name)
        self.repository = self.root / "repository"
        self.repository.mkdir()
        self.release = self.root / "release"
        self.release.mkdir()
        self.image = write(self.release / MODULE.RELEASE_IMAGE_NAME, b"same exact OS payload")
        self.template = write(self.release / MODULE.RELEASE_TEMPLATE_NAME,
                              b"content-free GAMES template")
        self.runtime_inventory = self.release / "runtime-inventory.json"
        self.runtime_inventory.write_text(
            json.dumps({
                "files": [
                    {"path": path, "sha256": "a" * 64}
                    for path in MODULE.REQUIRED_GAMES_RUNTIME_FILES
                ]
            }),
            encoding="utf-8",
        )
        self.manifest_path = self.release / "manifest.txt"
        self.manifest_path.write_text(
            "\n".join((
                f"image={self.image.name}",
                f"image_sha256={MODULE.sha256(self.image)}",
                f"games_template={self.template.name}",
                f"games_template_sha256={MODULE.sha256(self.template)}",
                "games_template_entertainment_content=included:false",
                "personal_media_or_network_credentials=included:false",
                "factory_wifi=disabled",
            )) + "\n",
            encoding="utf-8",
        )
        self.rom = write(self.root / "Bubble Bobble.gb", b"private ROM")
        self.game_art = write(self.root / "Bubble Bobble.png", b"game art")
        media = self.root / "media"
        for relative in (
            "movies/Totoro.mp4", "movies/Totoro.png",
            "music/Yoshis Island/101 Nintendo Mark.mp3",
            "music/Yoshis Island/102 Story Music Box.mp3",
            "music/Yoshis Island/cover.png",
            "tvshows/Pokemon Master Journeys/Season 01/S01E01.mp4",
            "tvshows/Pokemon Master Journeys/poster.png",
        ):
            write(media / relative, relative.encode())
        self.media = media

    def tearDown(self) -> None:
        self.temp.cleanup()

    def build(self, output: Path) -> dict[str, object]:
        return MODULE.build_package(
            output, self.image, self.template, self.manifest_path,
            self.runtime_inventory,
            self.rom, self.game_art, self.media, repository=self.repository,
        )

    def test_private_package_pins_release_and_seeds_all_home_items(self) -> None:
        output = self.root / "Build-Workspace/development"
        manifest = self.build(output)
        self.assertFalse((output / self.image.name).exists())
        self.assertFalse((output / self.template.name).exists())
        self.assertEqual(manifest["release"]["image_sha256"], MODULE.sha256(self.image))
        self.assertEqual(
            manifest["release"]["runtime_inventory_sha256"],
            MODULE.sha256(self.runtime_inventory),
        )
        self.assertEqual(
            manifest["release"]["required_games_runtime_files"],
            list(MODULE.REQUIRED_GAMES_RUNTIME_FILES),
        )
        self.assertEqual(len(manifest["files"]), 9)
        self.assertEqual(len(manifest["configuration_files"]), 3)
        self.assertTrue((output / "README.txt").is_file())
        self.assertEqual(len((output / "SHA256SUMS").read_text().splitlines()), 12)
        slots = (output / "development-STORAGE/.config/kiddos/slots.conf").read_text()
        self.assertEqual(slots, MODULE.render_slots())
        self.assertIn('"tvshows/Pokemon Master Journeys/Season 01"', slots)
        experience = (output / "development-STORAGE/.config/kiddos/experience.conf").read_text()
        self.assertEqual(experience, "KIDDOS_EXPERIENCE_V5\nD 0\nD 0\nD 0\nD 0\n0\n")
        timezone = (output / "development-STORAGE/.config/kiddos/home-timezone.conf").read_text()
        self.assertEqual(timezone, "America/New_York\n")
        self.assertEqual(MODULE.sha256(self.image), manifest["release"]["image_sha256"])
        self.assertEqual(MODULE.sha256(self.template), manifest["release"]["games_template_sha256"])

    def test_rejects_changed_release_payload(self) -> None:
        self.image.write_bytes(b"changed OS payload")
        with self.assertRaisesRegex(ValueError, "release image"):
            self.build(self.root / "Build-Workspace/development")

    def test_rejects_missing_release_runtime_file(self) -> None:
        self.runtime_inventory.write_text('{"files": []}\n', encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "missing required files"):
            self.build(self.root / "Build-Workspace/development")

    def test_rejects_repository_output(self) -> None:
        with self.assertRaisesRegex(ValueError, "outside the Git repository"):
            self.build(self.repository / "private-development")


if __name__ == "__main__":
    unittest.main()
