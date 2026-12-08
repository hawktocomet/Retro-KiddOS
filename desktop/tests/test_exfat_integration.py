"""Opt-in SyncEngine integration tests on an explicitly supplied exFAT mount."""
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from uuid import uuid4
import unittest

from kiddos_manager.catalog import WantedFile
from kiddos_manager.library import Library, digest
from kiddos_manager.sync import CONTROL, MARKER, SyncEngine, Volume, rename_new


class ExfatPublicationIntegrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root = os.environ.get("KIDDOS_EXFAT_TEST_ROOT")
        image = os.environ.get("KIDDOS_EXFAT_TEST_IMAGE")
        if not root or not image:
            raise unittest.SkipTest("set exFAT mount and backing-image variables for loopback integration")
        if hasattr(os, "geteuid") and os.geteuid() == 0:
            raise unittest.SkipTest("run the exFAT integration test as the normal desktop user")
        cls.root = Path(root).resolve(strict=True)
        cls.image = Path(image).resolve(strict=True)
        if not cls.image.is_file() or not os.path.ismount(cls.root):
            raise unittest.SkipTest("provided exFAT test mount or backing file is unavailable")

        mounted = subprocess.run(
            ["findmnt", "--noheadings", "--raw", "--output", "SOURCE,FSTYPE",
             "--target", str(cls.root)],
            check=True, capture_output=True, text=True, timeout=10,
        ).stdout.split()
        if len(mounted) != 2 or mounted[1].casefold() != "exfat" or not re.fullmatch(
                r"/dev/loop\d+", mounted[0]):
            raise unittest.SkipTest("integration root must be an exFAT filesystem on a loop device")
        cls.loop_device = mounted[0]
        back_file = subprocess.run(
            ["losetup", "--noheadings", "--raw", "--output", "BACK-FILE", cls.loop_device],
            check=True, capture_output=True, text=True, timeout=10,
        ).stdout.strip()
        if Path(back_file).resolve(strict=True) != cls.image:
            raise unittest.SkipTest("loop device is not backed by the explicitly supplied test image")

    def setUp(self):
        temporary = TemporaryDirectory(prefix="kiddos-exfat-sync-")
        self.addCleanup(temporary.cleanup)
        root = Path(temporary.name)
        self.library = Library(root / "library")
        self.device_id = self.library.create_device("Blue")
        token = "exfat-loop-test"
        card = self.root / f"service-acceptance-{uuid4().hex}"
        card.mkdir()
        self.addCleanup(shutil.rmtree, card, True)
        volume = Volume(card, token, "KTEST", os.statvfs(card).f_frsize)
        self.engine = SyncEngine(self.library, lambda: [volume])
        source = root / "synthetic.mp4"
        source.write_bytes(b"first staged payload")
        self.sources = {"movies/Loopback movie.mp4": source}
        self.card = card
        self.preserved = {
            ".kiddos/kiddos-ui": b"synthetic runtime UI",
            ".kiddos/retropixel-server": b"synthetic runtime service",
            ".kiddos-ui-assets/assets.json": b'{"fixture":"runtime assets"}',
            "nes/Existing.srm": b"synthetic saved game",
            "storage/.config/kiddos/slots.conf": b"nes/Synthetic game.nes\n",
            "storage/.config/kiddos/experience.conf": b"sound=on\nbrightness=5\n",
            "unrelated.txt": b"user-owned file",
        }
        for relative, content in self.preserved.items():
            path = card / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)

    def wanted(self):
        return {
            name: WantedFile(path, digest(path), path.stat().st_size)
            for name, path in self.sources.items()
        }

    def inject(self, point):
        def fail(step):
            if step == point:
                raise OSError(f"injected {point}")
        return fail

    def test_registration_publication_incremental_collision_and_recovery(self):
        card = self.card
        (card / CONTROL).mkdir()
        reserved_identity = str(uuid4())
        self.library.execute(
            "INSERT INTO card(device,identity,volume) VALUES (?,?,?)",
            (self.device_id, reserved_identity, "exfat-loop-test"),
        )
        identity = self.engine.register(self.device_id, "exfat-loop-test")
        self.assertEqual(identity, reserved_identity)
        self.assertEqual(self.engine.marker(self.engine.find_volume(
            "exfat-loop-test", self.engine.candidates())), identity)
        self.assertTrue((card / MARKER).is_file())

        target = card / "movies/Loopback movie.mp4"
        self.engine.apply(self.engine.preview(self.device_id, self.wanted()))
        self.assertEqual(target.read_bytes(), b"first staged payload")
        for relative, content in self.preserved.items():
            self.assertEqual((card / relative).read_bytes(), content, relative)

        source = self.sources["movies/Loopback movie.mp4"]
        source.write_bytes(b"incremental replacement payload")
        plan = self.engine.preview(self.device_id, self.wanted())
        interrupted = SyncEngine(
            self.library, lambda: self.engine.candidates(), fault=self.inject("old_moved")
        )
        with self.assertRaisesRegex(OSError, "injected old_moved"):
            interrupted.apply(plan)
        body = self.engine.pending(self.device_id)
        self.assertTrue((card / CONTROL / body["tx"] / "0.old").is_file())
        self.engine.resume(self.device_id)
        self.assertEqual(target.read_bytes(), b"incremental replacement payload")
        self.assertIsNone(self.engine.pending(self.device_id))
        for relative, content in self.preserved.items():
            self.assertEqual((card / relative).read_bytes(), content, relative)

        unmanaged = card / "movies/Unmanaged.mp4"
        unmanaged.write_bytes(b"keep this collision")
        extra = self.sources["movies/Loopback movie.mp4"].with_name("collision-source.mp4")
        extra.write_bytes(b"competing content")
        with self.assertRaisesRegex(ValueError, "Unowned"):
            self.engine.preview(self.device_id, {
                **self.wanted(),
                "movies/Unmanaged.mp4": WantedFile(extra, digest(extra), extra.stat().st_size),
            })
        self.assertEqual(unmanaged.read_bytes(), b"keep this collision")

        source.write_bytes(b"recovered after published boundary")
        interrupted = SyncEngine(
            self.library, lambda: self.engine.candidates(), fault=self.inject("published")
        )
        with self.assertRaisesRegex(OSError, "injected published"):
            interrupted.apply(self.engine.preview(self.device_id, self.wanted()))
        self.engine.resume(self.device_id)
        self.assertEqual(target.read_bytes(), b"recovered after published boundary")
        self.assertIsNone(self.engine.pending(self.device_id))
        for relative, content in self.preserved.items():
            self.assertEqual((card / relative).read_bytes(), content, relative)

        pending = card / f"{CONTROL}/.identity-collision.pending"
        existing = card / f"{CONTROL}/identity-collision.json"
        pending.write_bytes(b"new")
        existing.write_bytes(b"preserve")
        with self.assertRaises(FileExistsError):
            rename_new(pending, existing)
        self.assertEqual(pending.read_bytes(), b"new")
        self.assertEqual(existing.read_bytes(), b"preserve")


if __name__ == "__main__":
    unittest.main()
