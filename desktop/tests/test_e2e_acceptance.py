"""Synthetic four-category Media Manager acceptance on a disposable directory."""
import os
import json
from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from PySide6.QtGui import QImage
from PySide6.QtWidgets import QApplication

from kiddos_manager.artwork import store_image
from kiddos_manager.catalog import build_export, inspect_rom
from kiddos_manager.library import Library, digest
from kiddos_manager.prepare import Processor
from kiddos_manager.sync import CONTROL, MANIFEST, SyncEngine, Volume


@unittest.skipUnless(os.environ.get("KIDDOS_TEST_FFMPEG"), "Set KIDDOS_TEST_FFMPEG")
class SyntheticMediaAcceptance(unittest.TestCase):
    def test_four_categories_incremental_recovery_and_preservation(self):
        app = QApplication.instance() or QApplication([])
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            device_id = library.create_device("Blue")
            purple_id = library.create_device("Purple")
            processor = Processor(os.environ["KIDDOS_TEST_FFMPEG"])
            source_dir = root / "fixtures"
            source_dir.mkdir()

            def artwork(item_id, name):
                path = source_dir / f"{name}.png"
                image = QImage(48, 64, QImage.Format.Format_RGB32)
                image.fill(0x0084B3)
                self.assertTrue(image.save(str(path)))
                store_image(library, item_id, path, "Synthetic test artwork")

            game_path = source_dir / "Synthetic Homebrew.nes"
            game_path.write_bytes(b"NES\x1a" + bytes(1020))
            game, _ = library.import_file("game", game_path)
            self.assertEqual(inspect_rom(library, game), "nes")
            artwork(game, "game")

            raw_video = source_dir / "Synthetic source.mkv"
            processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
                          "testsrc2=size=800x450:rate=15", "-f", "lavfi", "-i",
                          "sine=sample_rate=48000", "-t", "1", "-c:v", "ffv1",
                          "-c:a", "pcm_s16le", raw_video], 30)
            movie_path = source_dir / "Synthetic Movie.mkv"
            episode_one_path = source_dir / "Show S01E01.mkv"
            episode_two_path = source_dir / "Show S01E02.mkv"
            for path in (movie_path, episode_one_path, episode_two_path):
                copyfile(raw_video, path)

            movie, _ = library.import_file("movie", movie_path)
            processor.prepare(library, movie)
            artwork(movie, "movie")
            episodes = []
            for path in (episode_one_path, episode_two_path):
                episode, _ = library.import_file("episode", path)
                processor.prepare(library, episode)
                episodes.append(episode)
            season = library.container("season", "Season One", episodes, "Synthetic Show", 1)
            artwork(season, "show")

            wave = source_dir / "Synthetic Song.wav"
            processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
                          "sine=sample_rate=48000", "-t", "1", wave], 30)
            track, _ = library.import_file("track", wave)
            processor.prepare(library, track)
            playlist = library.container("playlist", "Synthetic Mix", [track])
            artwork(playlist, "playlist")

            for item in (game, movie, season, playlist):
                library.assign(device_id, item)
            self.assertEqual(library.assigned(purple_id), [])
            wanted = build_export(library, device_id)
            expected = {
                "nes/Synthetic Homebrew.nes",
                "nes/Synthetic Homebrew.png",
                "movies/Synthetic Movie.mp4",
                "movies/Synthetic Movie.png",
                "music/Synthetic Mix/0001 - Synthetic Song.m4a",
                "music/Synthetic Mix/cover.png",
                "tvshows/Synthetic Show/poster.png",
                "tvshows/Synthetic Show/Season 01/Synthetic Show - S01E01 - Show S01E01.mp4",
                "tvshows/Synthetic Show/Season 01/Synthetic Show - S01E02 - Show S01E02.mp4",
            }
            self.assertEqual(set(wanted), expected)

            card = root / "virtual-games-partition"
            card.mkdir()
            runtime = {
                ".kiddos/kiddos-ui": b"runtime-ui-sentinel",
                ".kiddos/retropixel-server": b"runtime-server-sentinel",
                ".kiddos-ui-assets/assets.json": b"runtime-assets-sentinel",
                "nes/Existing.srm": b"user-save-sentinel",
                "unrelated.txt": b"user-file-sentinel",
            }
            for relative, content in runtime.items():
                path = card / relative
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(content)
            settings = root / "storage/.config/kiddos/slots.conf"
            settings.parent.mkdir(parents=True)
            settings.write_text("blue=nes/Synthetic Homebrew.nes\n")

            volume = Volume(card, "virtual-kiddos-games", "GAMES")
            engine = SyncEngine(library, lambda: [volume])
            engine.register(device_id, volume.token)
            engine.apply(engine.preview(device_id, wanted))
            installed = json.loads((card / MANIFEST).read_text())
            self.assertEqual(set(installed["files"]), expected)
            for name, entry in wanted.items():
                target = card / name
                self.assertEqual(digest(target), entry.checksum)
            for relative, content in runtime.items():
                self.assertEqual((card / relative).read_bytes(), content)
            self.assertEqual(settings.read_text(), "blue=nes/Synthetic Homebrew.nes\n")

            video_probe = processor.probe(card / "movies/Synthetic Movie.mp4")
            video = next(stream for stream in video_probe["streams"] if stream["codec_type"] == "video")
            self.assertLessEqual(video["width"], 640)
            self.assertLessEqual(video["height"], 640)
            audio_probe = processor.probe(card / "music/Synthetic Mix/0001 - Synthetic Song.m4a")
            audio = next(stream for stream in audio_probe["streams"] if stream["codec_type"] == "audio")
            self.assertEqual(audio["codec_name"], "aac")

            no_op = engine.preview(device_id, wanted)
            self.assertEqual(no_op.changes, {})
            engine.apply(no_op)

            added_path = source_dir / "Synthetic Extra.nes"
            added_path.write_bytes(b"NES\x1a" + bytes(2044))
            added, _ = library.import_file("game", added_path)
            self.assertEqual(inspect_rom(library, added), "nes")
            artwork(added, "extra")
            library.assign(device_id, added)
            expanded = build_export(library, device_id)

            def interrupt(step):
                if step == "published":
                    raise OSError("synthetic interrupted transfer")

            interrupted = SyncEngine(library, lambda: [volume], fault=interrupt)
            with self.assertRaisesRegex(OSError, "synthetic interrupted"):
                interrupted.apply(interrupted.preview(device_id, expanded))
            self.assertIsNotNone(engine.pending(device_id))
            engine.resume(device_id, volume.token)
            self.assertIsNone(engine.pending(device_id))
            self.assertTrue((card / "nes/Synthetic Extra.nes").is_file())
            self.assertFalse(any((card / CONTROL).glob("*/[0-9]*.new")))

            library.assign(device_id, added, enabled=False)
            reduced = build_export(library, device_id)
            engine.apply(engine.preview(device_id, reduced))
            self.assertFalse((card / "nes/Synthetic Extra.nes").exists())
            self.assertEqual((card / "nes/Existing.srm").read_bytes(), b"user-save-sentinel")
            self.assertEqual((card / "unrelated.txt").read_bytes(), b"user-file-sentinel")
            self.assertEqual(settings.read_text(), "blue=nes/Synthetic Homebrew.nes\n")
            self.assertFalse(any(path.name.endswith(".pending") for path in card.rglob("*")))
            self.assertEqual(set(engine.manifest(card, engine.resolve(device_id)[1]["identity"])), set(reduced))


if __name__ == "__main__":
    unittest.main()
