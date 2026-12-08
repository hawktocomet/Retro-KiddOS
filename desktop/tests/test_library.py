from pathlib import Path
from pathlib import PureWindowsPath
from tempfile import TemporaryDirectory
import unittest

from kiddos_manager.library import Library, digest


class LibraryTests(unittest.TestCase):
    def test_reference_and_persistence(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            original = root / "Épisode test.mp4"
            original.write_bytes(b"original")
            expected = digest(original)
            library = Library(root / "library")
            item, created = library.import_file("movie", original)
            self.assertTrue(created)
            self.assertEqual(library.import_file("movie", original), (item, False))
            self.assertEqual(Library(library.root).item(item)["source"], str(original))
            self.assertEqual(digest(original), expected)

    def test_network_mount_source_is_a_persistent_reference_not_a_local_copy(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            mount = root / "smb-mounted" / "Media"
            mount.mkdir(parents=True)
            original = mount / "Film.mp4"
            original.write_bytes(b"source on disposable share mount")
            original_hash = digest(original)
            library = Library(root / "library")
            item, _ = library.import_file("movie", original)
            self.assertEqual(library.item(item)["source"], str(original.resolve()))
            self.assertFalse(any(path.name == original.name for path in library.cache.iterdir()))
            self.assertEqual(digest(original), original_hash)

            # Simulate an unmounted share, then reopen the library. The stored
            # source reference survives so the parent can reconnect and retry.
            original.unlink()
            reopened = Library(library.root)
            self.assertEqual(reopened.item(item)["source"], str(original.resolve()))
            self.assertFalse(Path(reopened.item(item)["source"]).exists())

    def test_windows_unc_and_mapped_drive_paths_keep_their_host_path_forms(self):
        unc = PureWindowsPath(r"\\media-pc\Movies\A Film.mkv")
        mapped = PureWindowsPath(r"Z:\Television\Show\Season 01")
        self.assertTrue(unc.is_absolute())
        self.assertEqual(unc.anchor, "\\\\media-pc\\Movies\\")
        self.assertEqual(str(unc), r"\\media-pc\Movies\A Film.mkv")
        self.assertEqual(mapped.drive, "Z:")
        self.assertEqual(str(mapped), r"Z:\Television\Show\Season 01")

    def test_transaction_preserves_membership(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "track.wav"
            source.touch()
            library = Library(root / "library")
            track, _ = library.import_file("track", source)
            playlist = library.container("playlist", "Music", [track])
            with self.assertRaises(ValueError):
                library.set_members(playlist, [track, 999])
            self.assertEqual([row["id"] for row in library.members(playlist)], [track])

    def test_removing_shared_item_preserves_originals_and_reused_assets(self):
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            blue = library.create_device("Blue")
            purple = library.create_device("Purple")
            art_path = library.art / "shared-art.png"
            cache_path = library.cache / "shared-prepared.mp4"
            art_path.write_bytes(b"synthetic art")
            cache_path.write_bytes(b"synthetic prepared media")
            first_source = root / "first.mp4"
            second_source = root / "second.mp4"
            first_source.write_bytes(b"original one")
            second_source.write_bytes(b"original two")
            first, _ = library.import_file("movie", first_source)
            second, _ = library.import_file("movie", second_source)
            for item in (first, second):
                library.execute("UPDATE item SET artwork=?,prepared=? WHERE id=?",
                                (art_path.name, cache_path.name, item))
            library.assign(blue, first)
            library.assign(purple, second)
            library.set_featured(blue, first)

            impact = library.remove_item(first)

            self.assertEqual(impact["devices"], ["Blue"])
            self.assertTrue(first_source.is_file())
            self.assertTrue(art_path.is_file())
            self.assertTrue(cache_path.is_file())
            self.assertEqual(library.assigned(blue), [])
            self.assertEqual(library.featured_item(blue, "movie"), None)
            self.assertEqual(library.assigned(purple)[0]["id"], second)
            library.remove_item(second)
            self.assertTrue(second_source.is_file())
            self.assertFalse(art_path.exists())
            self.assertFalse(cache_path.exists())


if __name__ == "__main__":
    unittest.main()
