from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from kiddos_manager.catalog import build_export, inspect_rom
from kiddos_manager.library import Library, digest
from kiddos_manager.prepare import PROFILE


class CatalogTests(unittest.TestCase):
    def test_disconnected_direct_network_source_requests_reconnection(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            device = library.create_device("Network source test")
            share = root / "mounted-smb" / "Movies"
            share.mkdir(parents=True)
            source = share / "Compatible movie.mp4"
            source.write_bytes(b"synthetic direct-compatible source")
            item, _ = library.import_file("movie", source)
            artwork = library.art / "poster.png"
            artwork.write_bytes(b"synthetic artwork")
            library.execute("""UPDATE item SET status='candidate',profile=?,fingerprint=?,
                               output_hash=?,artwork=? WHERE id=?""",
                            (PROFILE, digest(source), digest(source), artwork.name, item))
            library.assign(device, item)
            source.unlink()

            with self.assertRaisesRegex(ValueError, "Reconnect the network share or drive"):
                build_export(library, device)

    def test_playlist_and_shared_season_exports(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            blue_id = library.create_device("Blue")
            green_id = library.create_device("Green")
            purple_id = library.create_device("Purple")
            cover = root / "cover.png"
            cover.write_bytes(b"synthetic artwork payload for layout test")
            art = digest(cover) + ".png"
            (library.art / art).write_bytes(cover.read_bytes())

            def source(kind, title, ext):
                path = root / (title + ext)
                path.write_bytes(title.encode())
                item, _ = library.import_file(kind, path)
                library.execute("""UPDATE item SET status='candidate',profile=?,fingerprint=?,
                                   output_hash=?,artwork=? WHERE id=?""",
                                (PROFILE, digest(path), digest(path), art, item))
                return item

            track = source("track", "Échos", ".mp3")
            other = source("track", "Night", ".m4a")
            playlist = library.container("playlist", "Favorite", [other, track])
            episode = source("episode", "Show S01E09", ".mp4")
            another = source("episode", "Show S02E01", ".mp4")
            season = library.container("season", "Show Season 1", [episode], "Show", 1)
            season2 = library.container("season", "Show Season 2", [another], "Show", 2)
            for item in (playlist, season, season2):
                library.execute("UPDATE item SET artwork=? WHERE id=?", (art, item))
                library.assign(blue_id, item)
            library.assign(green_id, playlist)

            blue = build_export(library, blue_id)
            self.assertIn("music/Favorite/0002 - Échos.mp3.cover.png", blue)
            self.assertIn("tvshows/Show/Season 01/Show - S01E09 - Show S01E09.mp4", blue)
            self.assertEqual(list(blue).count("tvshows/Show/poster.png"), 1)
            self.assertFalse(build_export(library, purple_id))
            self.assertIn("music/Favorite/0001 - Night.m4a", build_export(library, green_id))
            library.set_members(playlist, [track, other])
            self.assertIn("music/Favorite/0001 - Échos.mp3", build_export(library, blue_id))

    def test_header_and_arcade_review(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            source = root / "Synthetic.nes"
            source.write_bytes(b"NES\x1a" + bytes(60))
            game, _ = library.import_file("game", source)
            inspect_rom(library, game)
            self.assertEqual(library.item(game)["status"], "candidate")
            source = root / "unverified.7z"
            source.write_bytes(b"synthetic")
            game, _ = library.import_file("game", source)
            inspect_rom(library, game, "arcade")
            self.assertEqual(library.item(game)["status"], "review")
