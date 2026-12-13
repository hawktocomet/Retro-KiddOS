from pathlib import Path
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


if __name__ == "__main__":
    unittest.main()
