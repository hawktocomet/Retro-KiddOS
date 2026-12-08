import os
from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory
from threading import Event, Timer
import unittest

from kiddos_manager.errors import OperationCancelled
from kiddos_manager.library import Library, digest
from kiddos_manager.prepare import Processor, choose


@unittest.skipUnless(os.environ.get("KIDDOS_TEST_FFMPEG"), "Set KIDDOS_TEST_FFMPEG")
class PreparationTests(unittest.TestCase):
    def test_network_mount_source_is_read_in_place_and_prepared_in_local_cache(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            share = root / "mounted-smb" / "Movies"
            share.mkdir(parents=True)
            library = Library(root / "library")
            processor = Processor(os.environ["KIDDOS_TEST_FFMPEG"])
            source = share / "Synthetic network movie.mkv"
            processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
                          "testsrc2=size=320x240:rate=12", "-t", "1", "-c:v", "ffv1", source], 30)
            before = digest(source)
            item, _ = library.import_file("movie", source)
            processor.prepare(library, item)

            row = library.item(item)
            self.assertEqual(row["source"], str(source.resolve()))
            self.assertTrue(row["prepared"])
            self.assertTrue((library.cache / row["prepared"]).is_file())
            self.assertEqual(digest(source), before)

    def test_conversion_reuse_direct_and_failures(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            processor = Processor(os.environ["KIDDOS_TEST_FFMPEG"])
            original = root / "Synthetic video.mkv"
            processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
                          "testsrc2=size=800x450:rate=30", "-f", "lavfi", "-i",
                          "sine=sample_rate=48000", "-t", "1", "-c:v", "ffv1",
                          "-c:a", "pcm_s16le", original], 30)
            expected = digest(original)
            first, _ = library.import_file("movie", original)
            processor.prepare(library, first)
            row = library.item(first)
            self.assertEqual(row["status"], "candidate")
            output = library.cache / row["prepared"]
            self.assertEqual(digest(output), row["output_hash"])
            self.assertEqual(digest(original), expected)

            duplicate = root / "Other source.mkv"
            copyfile(original, duplicate)
            second, _ = library.import_file("movie", duplicate)
            processor.prepare(library, second)
            self.assertEqual(library.item(second)["prepared"], row["prepared"])

            direct = root / "Compatible.mp4"
            copyfile(output, direct)
            third, _ = library.import_file("movie", direct)
            processor.prepare(library, third)
            self.assertIsNone(library.item(third)["prepared"])

            remux = root / "Wrong container.mkv"
            copyfile(output, remux)
            self.assertEqual(choose("movie", ".mkv", processor.probe(remux)).mode, "remux")
            fourth, _ = library.import_file("movie", remux)
            processor.prepare(library, fourth)
            self.assertIn("-remux.mp4", library.item(fourth)["prepared"])

            direct.write_bytes(b"invalid")
            with self.assertRaises(ValueError):
                processor.prepare(library, third)
            self.assertEqual(library.item(third)["status"], "error")
            output.write_bytes(b"corrupt cache")
            with self.assertRaisesRegex(ValueError, "checksum mismatch"):
                processor.prepare(library, second)

    def test_audio_conversion(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            processor = Processor(os.environ["KIDDOS_TEST_FFMPEG"])
            wave = root / "Synthetic audio.wav"
            processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
                          "sine=sample_rate=48000", "-t", "1", wave], 30)
            track, _ = library.import_file("track", wave)
            processor.prepare(library, track)
            self.assertTrue(library.item(track)["prepared"].endswith("-audio.m4a"))

    def test_running_media_preparation_can_be_cancelled(self):
        processor = Processor(os.environ["KIDDOS_TEST_FFMPEG"])
        event = Event()
        processor.cancelled = event.is_set
        timer = Timer(0.3, event.set)
        timer.start()
        try:
            with self.assertRaises(OperationCancelled):
                processor.run("ffmpeg", ["-hide_banner", "-loglevel", "error", "-re",
                    "-f", "lavfi", "-i", "sine=sample_rate=48000", "-t", "5",
                    "-f", "null", "-"], 30)
        finally:
            timer.cancel()

    def test_anamorphic_source_preserves_picture_proportions(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            processor = Processor(os.environ["KIDDOS_TEST_FFMPEG"])
            video = root / "Wide fixture.mkv"
            processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
                          "testsrc2=size=640x360:rate=30", "-vf", "setsar=4/3", "-t", "1",
                          "-c:v", "ffv1", video], 30)
            item, _ = library.import_file("movie", video)
            processor.prepare(library, item)
            output = library.cache / library.item(item)["prepared"]
            stream = processor.probe(output)["streams"][0]
            self.assertEqual(stream["sample_aspect_ratio"], "1:1")
            self.assertAlmostEqual(stream["width"] / stream["height"], 64 / 27, delta=0.07)
