"""Deterministic provider matching, cache and attribution regressions."""
from io import BytesIO
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from urllib.error import HTTPError, URLError
from urllib.parse import urlparse
from urllib.request import Request
from uuid import uuid4

from PySide6.QtGui import QImage, QImageReader

from kiddos_manager.artwork_providers import (ArtworkMatch, ArtworkProviders,
                                              _SameHostRedirect, media_title_year)
from kiddos_manager.library import Library


class Response:
    def __init__(self, data, content_type="image/png"):
        self.data = BytesIO(data)
        self.headers = {"Content-Type": content_type}

    def read(self, size=-1):
        return self.data.read(size)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        return False


class Opener:
    def __init__(self, data):
        self.data = data
        self.calls = []
        self.requests = []

    def open(self, request, timeout):
        self.calls.append((request.full_url, timeout))
        self.requests.append(request)
        return Response(self.data)


class ArtworkProviderTests(unittest.TestCase):
    def setUp(self):
        self.temporary = TemporaryDirectory(prefix="kiddos-artwork-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.library = Library(self.root / "library")
        self.source = self.root / "Artwork test.nes"
        self.source.write_bytes(b"NES\x1a" + bytes(64))
        self.item, _ = self.library.import_file("game", self.source)
        self.image = QImage(48, 64, QImage.Format.Format_RGB32)
        self.image.fill(0x0084B3)
        image_path = self.root / "image.png"
        self.assertTrue(self.image.save(str(image_path)))
        self.image_data = image_path.read_bytes()

    def test_filename_title_year_inference(self):
        self.assertEqual(media_title_year("My.Movie.1998.1080p.mkv"), ("My Movie", "1998"))
        self.assertEqual(media_title_year("Dr. No (1962).mkv"), ("Dr. No", "1962"))
        self.assertEqual(media_title_year("1917 (2019).mkv"), ("1917", "2019"))
        self.assertEqual(media_title_year("Super_Mario_Bros_(USA).nes"), ("Super Mario Bros", ""))

    def test_openverse_candidates_retain_credits_and_require_parent_confirmation(self):
        provider = ArtworkProviders()
        result = {"results": [{"title": "The Wizard of Oz", "url": "https://images.example/art.png",
                               "thumbnail": "https://api.openverse.org/v1/images/test-id/thumb/",
                               "foreign_landing_url": "https://source.example/item",
                               "creator": "A Photographer", "license": "by-sa", "license_version": "4.0",
                               "license_url": "https://creativecommons.org/licenses/by-sa/4.0/",
                               "attribution": "Credit A Photographer", "tags": [{"name": "movie poster"}]}]}
        with patch.object(provider, "_json", return_value=result):
            matches = provider._openverse_matches(self.library, "Wizard of Oz 1939 poster", "movie poster",
                                                   kind="movie", exact_title="The Wizard of Oz")
        self.assertEqual(len(matches), 1)
        self.assertFalse(matches[0].confident)
        self.assertEqual(matches[0].creator, "A Photographer")
        self.assertEqual(matches[0].license_name, "BY-SA 4.0")
        self.assertEqual(matches[0].page_url, "https://source.example/item")

    def test_tvmaze_uses_season_art_and_marks_duplicate_show_names_ambiguous(self):
        season = self.library.container("season", "Friends Season 01", [], "Friends", 1)
        provider = ArtworkProviders()
        shows = [{"show": {"id": 431, "name": "Friends", "premiered": "1994-09-22",
                            "url": "https://www.tvmaze.com/shows/431/friends",
                            "image": {"original": "https://static.tvmaze.com/show.jpg",
                                      "medium": "https://static.tvmaze.com/show-medium.jpg"}}}]
        seasons = [{"number": 1, "image": {"original": "https://static.tvmaze.com/season-1.jpg"}}]

        def response(_library, key, _url, _ttl, **_kwargs):
            return shows if key.startswith("tvmaze:search") else seasons

        with patch.object(provider, "_json", side_effect=response):
            match = provider.search(self.library, season, "season")[0]
        self.assertTrue(match.confident)
        self.assertEqual(match.image_url, "https://static.tvmaze.com/season-1.jpg")
        self.assertEqual(match.preview_url, match.image_url)
        self.assertEqual(match.provider, "TVmaze")

        shows.append({"show": {"id": 999, "name": "Friends", "premiered": "1979-03-25",
                               "url": "https://www.tvmaze.com/shows/999/friends-1979",
                               "image": {"original": "https://static.tvmaze.com/another.jpg",
                                         "medium": "https://static.tvmaze.com/another-medium.jpg"}}})
        with patch.object(provider, "_json", side_effect=response):
            matches = provider.search(self.library, season, "season")
        self.assertEqual(len(matches), 2)
        self.assertFalse(any(match.confident for match in matches))

    def test_embedded_release_id_is_confident_without_account_or_search(self):
        identifier = str(uuid4())
        track, _ = self.library.import_file("track", self._make_track())
        self.library.execute("UPDATE item SET album='Synthetic Album',artist='Synthetic Artist',album_mbid=? WHERE id=?",
                             (identifier, track))
        matches = ArtworkProviders().search(self.library, track, "track")
        self.assertEqual(len(matches), 1)
        self.assertTrue(matches[0].confident)
        self.assertEqual(urlparse(matches[0].image_url).hostname, "coverartarchive.org")

    def test_arcade_shortname_uses_optional_local_mame_metadata(self):
        archive = self.root / "pacman.zip"
        archive.write_bytes(b"synthetic arcade archive")
        item, _ = self.library.import_file("game", archive)
        self.library.execute("UPDATE item SET platform='arcade' WHERE id=?", (item,))
        with patch("kiddos_manager.artwork_providers.shutil.which",
                   side_effect=lambda name: r"C:\MAME\mame.exe" if name == "mame.exe" else None), \
             patch("kiddos_manager.artwork_providers.subprocess.run") as run:
            run.return_value.returncode = 0
            run.return_value.stdout = 'Name:             Description:\npacman            "Pac-Man (Midway)"\n'
            title = ArtworkProviders._arcade_title(self.library.item(item), "pacman")
        self.assertEqual(title, "Pac-Man (Midway)")
        self.assertEqual(run.call_args.args[0], [r"C:\MAME\mame.exe", "-listfull", "pacman"])
        artwork = ArtworkProviders()._libretro_match(self.library.item(item), title)
        self.assertIn("Pac-Man%20%28Midway%29.png", artwork.image_url)
        self.assertIn("pacman.png", artwork.fallback_urls[0])

    def test_network_failure_is_actionable_and_untrusted_image_hosts_are_rejected(self):
        class FailedOpener:
            def open(self, *_args, **_kwargs):
                raise URLError("offline")

        provider = ArtworkProviders(opener=FailedOpener())
        with self.assertRaisesRegex(ValueError, "Artwork search is unavailable"):
            provider._json(self.library, "provider-failure", "https://api.openverse.org/v1/images/?q=test", 10)
        with self.assertRaisesRegex(ValueError, "not one of the selected providers"):
            provider._download("https://images.example/untrusted.png")
        match = ArtworkMatch("Offline image", "TVmaze", "https://static.tvmaze.com/image.jpg")
        self.assertEqual(provider.preview(self.library, match), "")
        self.assertIn("Check the connection", match.preview_error)

        class NotAcceptableOpener:
            def open(self, request, timeout):
                raise HTTPError(request.full_url, 406, "Not Acceptable", {}, None)

        rejecting = ArtworkProviders(opener=NotAcceptableOpener())
        rejected_match = ArtworkMatch("Rejected image", "Openverse",
                                      "https://api.openverse.org/v1/images/rejected/thumb/")
        self.assertEqual(rejecting.preview(self.library, rejected_match), "")
        self.assertIn("provider cannot serve", rejected_match.preview_error)

    def test_preview_falls_back_to_real_image_url_and_saves_qt_compatible_png(self):
        class FallbackOpener:
            def __init__(self, image):
                self.image = image
                self.calls = []

            def open(self, request, timeout):
                self.calls.append(request.full_url)
                if len(self.calls) == 1:
                    raise HTTPError(request.full_url, 404, "gone", {}, None)
                return Response(self.image)

        opener = FallbackOpener(self.image_data)
        provider = ArtworkProviders(opener=opener)
        match = ArtworkMatch("Season cover", "TVmaze",
                             "https://static.tvmaze.com/original.jpg",
                             preview_url="https://static.tvmaze.com/medium-missing.jpg")

        path = provider.preview(self.library, match)

        self.assertTrue(path)
        self.assertEqual(opener.calls, [match.preview_url, match.image_url])
        self.assertEqual(Path(path).suffix, ".png")
        self.assertEqual(match.preview_error, "")
        reader = QImageReader(path)
        self.assertFalse(reader.read().isNull())

    def test_provider_redirect_policy_allows_same_host_and_rejects_host_changes(self):
        redirect = _SameHostRedirect()
        request = Request("https://api.openverse.org/v1/images/test")
        same_host = redirect.redirect_request(request, None, 302, "Found", {},
                                              "https://api.openverse.org/v1/images/target")
        other_host = redirect.redirect_request(request, None, 302, "Found", {},
                                               "https://images.example/target")
        self.assertIsNotNone(same_host)
        self.assertIsNone(other_host)

    def _make_track(self):
        path = self.root / "song.wav"
        path.write_bytes(b"synthetic source")
        return path

    def test_downloaded_artwork_is_validated_attributed_and_reused_without_redownload(self):
        provider = ArtworkProviders()
        opener = Opener(self.image_data)
        provider.direct = opener
        match = ArtworkMatch("Artwork test", "Openverse",
                             "https://api.openverse.org/v1/images/test-id/thumb/",
                             "https://source.example/item", "A Photographer", "CC0 1.0",
                             "https://creativecommons.org/publicdomain/zero/1.0/", "Credit A Photographer")
        self.assertTrue(provider.apply(self.library, self.item, match))
        first_art = self.library.item(self.item)["artwork"]
        credit = self.library.artwork_credit(item=self.item)
        self.assertEqual(credit["creator"], "A Photographer")
        self.assertEqual(credit["license"], "CC0 1.0")
        self.assertEqual(opener.requests[0].get_header("Accept"), "*/*")

        second, _ = self.library.import_file("game", self._make_game("Second.nes"))
        self.assertTrue(provider.apply(self.library, second, match))
        self.assertEqual(self.library.item(second)["artwork"], first_art)
        self.assertEqual(self.library.artwork_credit(item=second)["creator"], "A Photographer")
        self.assertEqual(len(opener.calls), 1)

    def test_exact_game_artwork_tries_alternate_catalog_name_after_a_miss(self):
        class FallbackOpener:
            def __init__(self, image):
                self.image = image
                self.calls = []

            def open(self, request, timeout):
                self.calls.append(request.full_url)
                if len(self.calls) == 1:
                    raise HTTPError(request.full_url, 404, "not found", {}, None)
                return Response(self.image)

        alternate = "https://raw.githubusercontent.com/libretro-thumbnails/test/alternate.png"
        provider = ArtworkProviders()
        opener = FallbackOpener(self.image_data)
        provider.direct = opener
        match = ArtworkMatch("Artwork test", "Libretro thumbnails",
                             "https://raw.githubusercontent.com/libretro-thumbnails/test/missing.png",
                             confident=True, fallback_urls=(alternate,))

        self.assertTrue(provider.apply(self.library, self.item, match))

        self.assertEqual(opener.calls[-1], alternate)
        source = self.library.rows("SELECT source_url FROM item_artwork_source WHERE item=?",
                                   (self.item,))[0]["source_url"]
        self.assertEqual(source, alternate)

    def _make_game(self, name):
        path = self.root / name
        path.write_bytes(b"NES\x1a" + bytes(64))
        return path


if __name__ == "__main__":
    unittest.main()
