"""Pinned factory source provenance tests for compact packaging."""

import importlib.util
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

TOOLS = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(TOOLS))
SCRIPT = TOOLS / "create-compact-artifacts.py"
SPEC = importlib.util.spec_from_file_location("kiddos_compact_artifacts", SCRIPT)
assert SPEC and SPEC.loader
ARTIFACTS = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(ARTIFACTS)


class CompactArtifactSourceTests(unittest.TestCase):
    def setUp(self):
        self.temp = TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.image = self.root / "release.img"
        with self.image.open("wb") as stream:
            stream.truncate(ARTIFACTS.P3_START * ARTIFACTS.SECTOR +
                            ARTIFACTS.P3_SECTORS * ARTIFACTS.SECTOR)
        self.manifest = self.root / "manifest.txt"
        self.fields = {
            "image_variant": "release",
            "commit": "factory-commit",
            "image_sha256": "image-hash",
            "kernel_sha256": "kernel-hash",
            "system_squashfs_sha256": "system-hash",
            "games_partition_sha256": "games-hash",
            "storage_partition_sha256": "storage-hash",
            "personal_media_or_network_credentials": "included:false",
        }
        self.manifest.write_text("".join(f"{k}={v}\n" for k, v in self.fields.items()))
        self.pins = patch.multiple(
            ARTIFACTS,
            SOURCE_IMAGE_SHA256="image-hash",
            KERNEL_SHA256="kernel-hash",
            SYSTEM_SHA256="system-hash",
            GAMES_SHA256="games-hash",
            FACTORY_SOURCE_COMMIT="factory-commit",
        )
        self.pins.start()
        self.addCleanup(self.pins.stop)

    def test_accepts_exact_pinned_release_manifest_and_image(self):
        with patch.object(ARTIFACTS, "digest", return_value="image-hash"):
            result = ARTIFACTS.validate_source(self.image, self.manifest)
        self.assertEqual(result["commit"], "factory-commit")

    def test_rejects_unpinned_commit_variant_content_or_partition_hash(self):
        cases = {
            "commit": "different-commit",
            "image_variant": "intermediate-development",
            "personal_media_or_network_credentials": "included:true",
            "kernel_sha256": "different-kernel",
            "system_squashfs_sha256": "different-system",
            "games_partition_sha256": "different-games",
        }
        for key, value in cases.items():
            with self.subTest(key=key):
                fields = dict(self.fields, **{key: value})
                self.manifest.write_text("".join(f"{k}={v}\n" for k, v in fields.items()))
                with patch.object(ARTIFACTS, "digest", return_value="image-hash"):
                    with self.assertRaises(ValueError):
                        ARTIFACTS.validate_source(self.image, self.manifest)

    def test_rejects_source_image_checksum_mismatch(self):
        with patch.object(ARTIFACTS, "digest", return_value="wrong-image"):
            with self.assertRaisesRegex(ValueError, "image SHA-256 mismatch"):
                ARTIFACTS.validate_source(self.image, self.manifest)


if __name__ == "__main__":
    unittest.main()
