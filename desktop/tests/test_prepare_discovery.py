"""Host-independent FFmpeg/FFprobe executable discovery coverage."""
from pathlib import Path
import unittest
from unittest.mock import patch

from kiddos_manager.prepare import Processor


class PreparationDiscoveryTests(unittest.TestCase):
    def test_ffmpeg_and_ffprobe_are_discovered_independently(self):
        available = {
            "ffmpeg": "/mock/tools/ffmpeg",
            "ffprobe": "/mock/media-tools/ffprobe",
        }

        with patch("kiddos_manager.prepare.Path.is_file", return_value=False), \
                patch("kiddos_manager.prepare.shutil.which",
                      side_effect=lambda executable: available.get(executable)):
            processor = Processor()

        self.assertEqual(processor.ffmpeg, Path(available["ffmpeg"]))
        self.assertEqual(processor.ffprobe, Path(available["ffprobe"]))

    def test_ffprobe_sibling_is_used_when_only_ffmpeg_is_on_path(self):
        with patch("kiddos_manager.prepare.Path.is_file", return_value=False), \
                patch("kiddos_manager.prepare.shutil.which",
                      side_effect=lambda executable: "/mock/tools/ffmpeg"
                      if executable == "ffmpeg" else None):
            processor = Processor()

        self.assertEqual(processor.ffmpeg, Path("/mock/tools/ffmpeg"))
        self.assertEqual(processor.ffprobe, Path("/mock/tools/ffprobe"))

    def test_windows_executable_names_are_also_discovered(self):
        available = {
            "ffmpeg.exe": "/mock/tools/ffmpeg.exe",
            "ffprobe.exe": "/mock/tools/ffprobe.exe",
        }

        with patch("kiddos_manager.prepare.Path.is_file", return_value=False), \
                patch("kiddos_manager.prepare.shutil.which",
                      side_effect=lambda executable: available.get(executable)):
            processor = Processor()

        self.assertEqual(processor.ffmpeg, Path(available["ffmpeg.exe"]))
        self.assertEqual(processor.ffprobe, Path(available["ffprobe.exe"]))


if __name__ == "__main__":
    unittest.main()
