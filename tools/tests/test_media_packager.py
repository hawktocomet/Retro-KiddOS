"""Headless media preparation regressions (no SD card or SMB server required)."""
import errno
import io
import pathlib
import queue
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import kiddos_media_packager as pack


class CopyTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = pathlib.Path(self.tmp.name)
        self.src = self.root / "source file.mkv"
        self.src.write_bytes(b"sample" * 100)
        self.dst = self.root / "ready.mkv"
        self.cancel = threading.Event()

    def assert_clean(self):
        self.assertEqual(list(self.root.glob(".kiddos-copy-*.part")), [])

    def test_retry_after_partial_read(self):
        real_open = pathlib.Path.open

        class Interrupted(io.BytesIO):
            def read(self, size=-1):
                if self.tell():
                    raise OSError(errno.EIO, "simulated GVFS read failure")
                return super().read(20)

        calls = []
        def open_source(path, *args, **kwargs):
            if path == self.src:
                calls.append(path)
                if len(calls) == 1:
                    return Interrupted(b"sample" * 100)
            return real_open(path, *args, **kwargs)

        reports = []
        with patch.object(pathlib.Path, "open", open_source), patch.object(self.cancel, "wait", return_value=False):
            pack.copy_media_checked(self.src, self.dst, self.cancel, reports.append)
        self.assertEqual(self.src.read_bytes(), self.dst.read_bytes())
        self.assertEqual(len(calls), 2)
        self.assertIn("Retrying", reports[0])
        self.assert_clean()

    def test_persistent_failure_leaves_no_partial_or_replacement(self):
        self.dst.write_bytes(b"existing")
        real_open = pathlib.Path.open
        def broken(path, *args, **kwargs):
            if path == self.src:
                raise OSError(errno.EIO, "offline")
            return real_open(path, *args, **kwargs)
        with patch.object(pathlib.Path, "open", broken), patch.object(self.cancel, "wait", return_value=False):
            with self.assertRaisesRegex(RuntimeError, "attempt 3/3"):
                pack.copy_media_checked(self.src, self.dst, self.cancel)
        self.assertEqual(self.dst.read_bytes(), b"existing")
        self.assert_clean()

    def test_short_read_is_retried_and_never_published(self):
        real_open = pathlib.Path.open
        def short(path, *args, **kwargs):
            if path == self.src:
                return io.BytesIO(b"short")
            return real_open(path, *args, **kwargs)
        with patch.object(pathlib.Path, "open", short), patch.object(self.cancel, "wait", return_value=False):
            with self.assertRaisesRegex(RuntimeError, "copy was incomplete"):
                pack.copy_media_checked(self.src, self.dst, self.cancel)
        self.assertFalse(self.dst.exists())
        self.assert_clean()

    def test_cancel_during_copy(self):
        real_open = pathlib.Path.open
        cancel = self.cancel
        class CancelledRead(io.BytesIO):
            def read(self, size=-1):
                cancel.set()
                return super().read(size)
        def cancelling(path, *args, **kwargs):
            if path == self.src:
                return CancelledRead(b"sample" * 100)
            return real_open(path, *args, **kwargs)
        with patch.object(pathlib.Path, "open", cancelling):
            with self.assertRaises(pack.PackCancelled):
                pack.copy_media_checked(self.src, self.dst, self.cancel)
        self.assertFalse(self.dst.exists())
        self.assert_clean()


class EncoderTests(unittest.TestCase):
    def test_amf_probe_uses_production_settings(self):
        with patch.object(pack, "_HW_ENC_CACHE", None), \
             patch.object(pack.subprocess, "check_output", return_value=" h264_amf "), \
             patch.object(pack.subprocess, "run", return_value=subprocess.CompletedProcess([], 0)) as run:
            self.assertEqual(pack.detect_video_encoder("ffmpeg"), "h264_amf")
            probe = run.call_args.args[0]
            actual = pack.build_ffmpeg_args("ffmpeg", "input.mkv", "output.mp4", 1)
            expected = pack.amf_video_args()
            self.assertIn("-vf", actual)
            for option in ("-profile:v", "-level:v", "-pix_fmt", "-rc", "-maxrate", "-bufsize"):
                self.assertEqual(probe[probe.index(option) + 1], expected[expected.index(option) + 1])
                self.assertEqual(actual[actual.index(option) + 1], expected[expected.index(option) + 1])

    def test_amf_failure_falls_back_to_software(self):
        with patch.object(pack, "_HW_ENC_CACHE", None), \
             patch.object(pack.subprocess, "check_output", return_value=" h264_amf "), \
             patch.object(pack.subprocess, "run", return_value=subprocess.CompletedProcess([], 1)):
            self.assertEqual(pack.detect_video_encoder("ffmpeg"), "libx264")

    def test_failed_first_probe_does_not_hide_working_amf(self):
        with patch.object(pack, "_HW_ENC_CACHE", None), \
             patch.object(pack.subprocess, "check_output", return_value=" h264_nvenc h264_amf "), \
             patch.object(pack.subprocess, "run", side_effect=[subprocess.TimeoutExpired("ffmpeg", 15),
                                                             subprocess.CompletedProcess([], 0)]):
            self.assertEqual(pack.detect_video_encoder("ffmpeg"), "h264_amf")


@unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"), "FFmpeg required")
class VideoTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = pathlib.Path(self.tmp.name)
        self.gvfs = self.root / "gvfs" / "smb-share"
        self.gvfs.mkdir(parents=True)
        self.source = self.gvfs / "Test.Show.S01E05E06.[sample].mkv"
        subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "testsrc2=size=320x180:rate=24",
                        "-f", "lavfi", "-i", "sine=frequency=440", "-t", "0.5", "-c:v", "libx264",
                        "-c:a", "aac", "-threads", "1", str(self.source)], check=True)
        self.app = object.__new__(pack.MediaManagerApp)
        self.app.q = queue.Queue()
        self.app.cancel_flag = threading.Event()
        self.art = self.root / "art.jpg"
        self.art.write_bytes(b"test art")
        self.out = self.root / "library" / "show.zip"

    def run_batch(self, files):
        with patch.object(pack, "save_art", side_effect=lambda src, dst: shutil.copyfile(src, dst)), \
             patch.object(pack, "detect_video_encoder", return_value="libx264"), \
             patch.object(pack.os, "cpu_count", return_value=4):
            self.app.run_pack("TV Show", "Test Show", "", "01", 5, False, True, self.art, files, self.out, {})
        return [entry for entry in list(self.app.q.queue) if entry[0] == "done"][-1]

    def test_batch_stages_gvfs_and_only_packages_payload(self):
        second = self.gvfs / "Test.Show.S01E07.mkv"
        shutil.copyfile(self.source, second)
        result = self.run_batch([self.source, second])
        self.assertTrue(result[1], result)
        with zipfile.ZipFile(self.out) as z:
            self.assertEqual(z.testzip(), None)
            names = z.namelist()
            self.assertEqual(len(names), 3)
            self.assertIn("tvshows/Test Show/poster.jpg", names)
            for name in names:
                if name.endswith(".mp4"):
                    path = pathlib.Path(z.extract(name, self.root / "extract"))
                    info = pack.scan_media("ffprobe", path)
                    self.assertEqual([x["codec_name"] for x in info["streams"]], ["h264", "aac"])
                    self.assertEqual(info["streams"][0]["pix_fmt"], "yuv420p")

    def test_movie_bundle_layout(self):
        with patch.object(pack, "save_art", side_effect=lambda src, dst: shutil.copyfile(src, dst)), \
             patch.object(pack, "detect_video_encoder", return_value="libx264"), \
             patch.object(pack.os, "cpu_count", return_value=4):
            self.app.run_pack("Movie", "Test Movie", "", "01", 1, False, True,
                              self.art, [self.source], self.out, {})
        self.assertTrue(list(self.app.q.queue)[-1][1])
        with zipfile.ZipFile(self.out) as z:
            self.assertEqual(set(z.namelist()), {"movies/Test Movie.jpg", "movies/Test Movie.mp4"})

    def test_local_movie_is_read_directly(self):
        local = self.root / "local.mkv"
        shutil.copyfile(self.source, local)
        with patch.object(pack, "save_art", side_effect=lambda src, dst: shutil.copyfile(src, dst)), \
             patch.object(pack, "detect_video_encoder", return_value="libx264"), \
             patch.object(pack.os, "cpu_count", return_value=4), \
             patch.object(pack, "encode_video", wraps=pack.encode_video) as encode:
            self.app.run_pack("Movie", "Local Movie", "", "01", 1, False, True,
                              self.art, [local], self.out, {})
        self.assertTrue(list(self.app.q.queue)[-1][1])
        self.assertEqual(encode.call_args.args[2], local)

    def test_game_and_story_bundle_layout(self):
        rom = self.root / "test.gba"
        rom.write_bytes(b"synthetic game data")
        song = self.root / "test.mp3"
        song.write_bytes(b"synthetic story data")
        with patch.object(pack, "save_art", side_effect=lambda src, dst: shutil.copyfile(src, dst)):
            self.app.run_pack("Game", "Test Game", "gba", "01", 1, False, False,
                              self.art, [rom], self.out, {})
            self.assertTrue(list(self.app.q.queue)[-1][1])
            with zipfile.ZipFile(self.out) as z:
                self.assertEqual(set(z.namelist()), {"gba/Test Game.jpg", "gba/Test Game.gba"})
            self.out.unlink()
            self.app.run_pack("Story", "Test Story", "", "01", 1, True, False,
                              self.art, [song], self.out, {})
            self.assertTrue(list(self.app.q.queue)[-1][1])
            with zipfile.ZipFile(self.out) as z:
                self.assertEqual(set(z.namelist()), {"music/Test Story/cover.jpg",
                    "music/Test Story/playlist.conf", "music/Test Story/01 - test.mp3"})
                self.assertEqual(z.read("music/Test Story/playlist.conf"), b"playback_mode=story\n")

    def test_bad_input_reports_filename_and_no_bundle(self):
        bad = self.gvfs / "Test.Show.S01E08.mkv"
        bad.write_bytes(b"not video")
        result = self.run_batch([bad])
        self.assertFalse(result[1], result)
        self.assertIn(bad.name, result[2])
        self.assertIn("Could not inspect", result[2])
        self.assertFalse(self.out.exists())

    def test_duplicate_output_rejected(self):
        duplicate = self.gvfs / "other" / self.source.name
        duplicate.parent.mkdir()
        shutil.copyfile(self.source, duplicate)
        result = self.run_batch([self.source, duplicate])
        self.assertFalse(result[1], result)
        self.assertIn("same output filename", result[2])
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()
