from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from kiddos_manager.metadata import (boxart_url, infer_season_details, local_title,
                                     matching_poster, release_cover_url)


class MetadataTests(unittest.TestCase):
    def test_season_name_inference_uses_folder_and_parent_defaults(self):
        self.assertEqual(infer_season_details(Path("/share/TV/Friends Season 01")),
                         ("Friends", 1))
        self.assertEqual(infer_season_details(Path("/share/TV/Friends/Season 2")),
                         ("Friends", 2))
        self.assertEqual(infer_season_details(Path("/share/TV/Bluey.S03")),
                         ("Bluey", 3))

    def test_local_nfo_and_unsafe_markup(self):
        with TemporaryDirectory() as temporary:
            source = Path(temporary) / "original.mp4"
            sidecar = source.with_suffix(".nfo")
            sidecar.write_text("<movie><title>Chosen Title</title></movie>", encoding="utf-8")
            self.assertEqual(local_title(source), "Chosen Title")
            sidecar.write_text('<!DOCTYPE movie SYSTEM "file:///outside"><movie/>', encoding="utf-8")
            with self.assertRaisesRegex(ValueError, "Unsupported"):
                local_title(source)

    def test_exact_year_match_and_ambiguity(self):
        match = {"title": "A Title", "release_date": "1990-01-01", "poster_path": "/valid.jpg"}
        other = {"title": "A Title", "release_date": "2000-01-01", "poster_path": "/other.jpg"}
        self.assertEqual(matching_poster([match, other], "a.title", "1990", "movie"), "/valid.jpg")
        self.assertIsNone(matching_poster([match, match], "A Title", "1990", "movie"))
        self.assertIsNone(matching_poster([dict(match, poster_path="/../unsafe.jpg")], "A Title", "1990", "movie"))

    def test_public_art_requires_structured_identity(self):
        self.assertIn("/Named_Boxarts/", boxart_url("gb", "Test Game (USA)"))
        self.assertIsNone(boxart_url("gb", "Test Game"))
        self.assertIsNone(boxart_url("arcade", "Test Game (USA)"))
        identifier = "6ede6845-f00f-46e5-9d71-cface56537cb"
        self.assertEqual(release_cover_url({"MUSICBRAINZ_ALBUMID": identifier}),
                         f"https://coverartarchive.org/release/{identifier}/front-500")
        self.assertIsNone(release_cover_url({"musicbrainz album id": "../asset"}))
