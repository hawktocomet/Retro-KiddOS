"""Deterministic provider matching, cache and attribution regressions."""
from io import BytesIO
from datetime import datetime, timedelta, timezone
import gzip
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import json
import unittest
from unittest.mock import patch
from urllib.error import HTTPError, URLError
from urllib.parse import urlparse
from urllib.request import Request
from uuid import uuid4

from PySide6.QtGui import QImage, QImageReader

from kiddos_manager.artwork_providers import (ArtworkMatch, ArtworkProviders,
                                              _SameHostRedirect, media_title_year,
                                              game_search_title, SKYSCRAPER_PLATFORMS,
                                              test_screenscraper_connection)
from kiddos_manager.library import Library, digest


class Response:
    def __init__(self, data, content_type="image/png", content_encoding=""):
        self.data = BytesIO(data)
        self.headers = {"Content-Type": content_type}
        if content_encoding:
            self.headers["Content-Encoding"] = content_encoding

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


class ScreenScraperCheckOpener:
    def __init__(self, responses):
        self.responses = list(responses)
        self.endpoints = []
        self.parameter_names = []

    def open(self, request, timeout):
        from urllib.parse import parse_qs
        parsed = urlparse(request.full_url)
        self.endpoints.append(parsed.path.rsplit("/", 1)[-1])
        self.parameter_names.append(set(parse_qs(parsed.query)))
        return Response(json.dumps(self.responses.pop(0)).encode(), "application/json")


class FakeCredentials:
    def __init__(self, **values):
        self.values = values

    def get(self, name):
        return self.values.get(name)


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
        self.assertEqual(game_search_title("Metroid Fusion (USA) (Rev 1).gba"), "Metroid Fusion")
        self.assertEqual(game_search_title("Super Mario Bros. (World) [v1.2].nes"),
                         "Super Mario Bros")
        self.assertEqual(game_search_title(
            "Legend of Zelda, The - Link's Awakening DX (USA, Europe) (SGB Enhanced) (GB Compatible).gbc"),
            "Legend of Zelda, The - Link's Awakening DX")
        self.assertEqual(game_search_title("Super Metroid (Japan, USA) (En,Ja).sfc"), "Super Metroid")

    def test_arcadedb_exact_set_prefers_flyer_and_persists_provider_art(self):
        arcade = self.root / "bublbobl.zip"
        arcade.write_bytes(b"synthetic MAME set fixture")
        item, _ = self.library.import_file("game", arcade)
        self.library.execute("UPDATE item SET platform='arcade' WHERE id=?", (item,))
        provider = ArtworkProviders(credential_store=FakeCredentials())
        with patch.object(provider, "_json", return_value={"result": [{
            "game_name": "bublbobl", "title": "Bubble Bobble (Japan, Ver 0.1)",
            "year": "1986", "manufacturer": "Taito",
            "url": "https://adb.arcadeitalia.net/?mame=bublbobl",
            "url_image_flyer": "https://adb.arcadeitalia.net/media/bublbobl/flyer",
            "url_image_title": "https://adb.arcadeitalia.net/media/bublbobl/title",
        }]}):
            matches = provider.search(self.library, item, "game")
        self.assertEqual(len(matches), 1)
        self.assertEqual(matches[0].title, "Bubble Bobble (Japan, Ver 0.1)")
        self.assertEqual(matches[0].provider, "ArcadeDB")
        self.assertIn("flyer", matches[0].image_url)
        self.assertIn("title", matches[0].fallback_urls[0])
        provider.direct = Opener(self.image_data)
        self.assertTrue(provider.preview(self.library, matches[0]))
        self.assertTrue(provider.apply(self.library, item, matches[0]))
        row = self.library.item(item)
        self.assertEqual(row["artwork_name"], "ArcadeDB")
        self.assertTrue((self.library.art / row["artwork"]).is_file())
        self.assertEqual(self.library.artwork_credit(item=item)["provider"], "ArcadeDB")

    def test_arcadedb_json_gzip_response_is_bounded_and_decoded(self):
        payload = b'{"release":6,"result":[]}'
        provider = ArtworkProviders(opener=Opener(gzip.compress(payload)),
                                    credential_store=FakeCredentials())
        provider.direct = type("GzipOpener", (), {
            "open": lambda _self, *_args, **_kwargs:
                Response(gzip.compress(payload), "application/json", "gzip")})()
        self.assertEqual(provider._json(self.library, "arcadedb:gzip",
                                        "https://adb.arcadeitalia.net/service_scraper.php",
                                        60), {"release": 6, "result": []})

    def test_edited_arcade_query_overrides_rom_shortname_alias(self):
        arcade = self.root / "bublbobl.zip"
        arcade.write_bytes(b"synthetic MAME set fixture")
        item, _ = self.library.import_file("game", arcade)
        self.library.execute("UPDATE item SET platform='arcade' WHERE id=?", (item,))
        provider = ArtworkProviders(credential_store=FakeCredentials())
        match = ArtworkMatch("Corrected Bubble Bobble", "Skyscraper · arcadedb",
                             "skyscraper://arcadedb/synthetic", confident=False)
        with (patch.object(provider, "_skyscraper_matches", return_value=[match]) as scraper,
              patch.object(provider, "_arcadedb_matches") as arcadedb,
              patch.object(provider, "_screenscraper_matches", return_value=[]) as screenscraper):
            matches = provider.search(self.library, item, "game", "Corrected Bubble Bobble")
        self.assertEqual(matches, [match])
        scraper.assert_called_once_with(self.library, self.library.item(item),
                                        "Corrected Bubble Bobble", corrected=True)
        arcadedb.assert_not_called()
        screenscraper.assert_not_called()

    def test_skyscraper_maps_all_kiddos_platforms_and_reads_only_isolated_cover(self):
        source = self.root / "synthetic-game.gba"
        source.write_bytes(b"lawful synthetic fixture")
        item, _ = self.library.import_file("game", source)
        executable = self.root / "synthetic-skyscraper"
        executable.write_text("test placeholder", encoding="utf-8")
        provider = ArtworkProviders(credential_store=FakeCredentials(),
                                    skyscraper_executable=str(executable))
        original_digest = digest(source)
        commands = []

        def fake_run(command, **kwargs):
            commands.append(command)
            cache = Path(command[command.index("-d") + 1])
            cache.mkdir(parents=True, exist_ok=True)
            identifier = "synthetic-result"
            (cache / "quickid.xml").write_text(
                f'<quickids><quickid filepath="{source}" id="{identifier}"/></quickids>',
                encoding="utf-8")
            (cache / "db.xml").write_text(
                f'<resources><resource id="{identifier}" type="title">Corrected Game</resource>'
                f'<resource id="{identifier}" type="releasedate">2002-11-18</resource>'
                f'<resource id="{identifier}" type="publisher">Synthetic publisher</resource>'
                f'<resource id="{identifier}" type="cover">covers/test.png</resource></resources>',
                encoding="utf-8")
            (cache / "covers").mkdir()
            (cache / "covers" / "test.png").write_bytes(self.image_data)
            return subprocess.CompletedProcess(command, 0, "Search match: 83 %", "")

        with patch("kiddos_manager.artwork_providers.subprocess.run", side_effect=fake_run):
            for platform, scraper_platform in SKYSCRAPER_PLATFORMS.items():
                self.library.execute("UPDATE item SET platform=? WHERE id=?", (platform, item))
                matches = provider._skyscraper_matches(self.library, self.library.item(item),
                                                       "Corrected Game", corrected=True)
                self.assertEqual(len(matches), 1, platform)
                self.assertEqual(matches[0].title, "Corrected Game")
                self.assertFalse(matches[0].confident)
                self.assertEqual(matches[0].local_image_data, self.image_data)
                command = commands[-1]
                self.assertEqual(command[command.index("-p") + 1], scraper_platform)
                self.assertEqual(command[command.index("--query") + 1], "Corrected Game")
                self.assertEqual(command[command.index("-c") + 1].rsplit("/", 1)[-1], "config.ini")
                self.assertTrue(Path(command[command.index("-d") + 1]).parent.is_relative_to(self.library.temp))
            selected = matches[0]
            self.assertTrue(provider.preview(self.library, selected))
            self.assertTrue(provider.apply(self.library, item, selected))
        self.assertEqual(digest(source), original_digest)
        self.assertTrue((self.library.art / self.library.item(item)["artwork"]).is_file())

    def test_movie_provider_uses_tmdb_and_requires_exact_title_and_year(self):
        path = self.root / "The Matrix (1999).mp4"
        path.write_bytes(b"synthetic source")
        movie, _ = self.library.import_file("movie", path)
        self.library.execute("UPDATE item SET title=? WHERE id=?", ("The Matrix (1999)", movie))
        provider = ArtworkProviders(credential_store=FakeCredentials(tmdb_api_read_token="private-test-token"))
        calls = []

        def response(_library, cache_key, url, _ttl, **kwargs):
            calls.append((cache_key, url, kwargs.get("headers", {})))
            if cache_key == "tmdb:configuration":
                return {"images": {"secure_base_url": "https://image.tmdb.org/t/p/",
                                    "poster_sizes": ["w342", "w500", "original"]}}
            return {"results": [
                {"id": 603, "title": "The Matrix", "release_date": "1999-03-31",
                 "poster_path": "/matrix-poster.jpg"},
                {"id": 900, "title": "The Matrix Revolutions", "release_date": "2003-11-05",
                 "poster_path": "/wrong-poster.jpg"},
                {"id": 2, "title": "The Matrix", "release_date": "2026-01-01",
                 "poster_path": "/wrong-year.jpg"},
            ]}

        with patch.object(provider, "_json", side_effect=response):
            matches = provider.search(self.library, movie, "movie")
        self.assertEqual(len(matches), 1)
        self.assertTrue(matches[0].confident)
        self.assertEqual(matches[0].provider, "TMDB")
        self.assertEqual(matches[0].title, "The Matrix (1999)")
        self.assertEqual(matches[0].image_url, "https://image.tmdb.org/t/p/w500/matrix-poster.jpg")
        self.assertTrue(all(call[2].get("Authorization") == "Bearer private-test-token" for call in calls))
        self.assertTrue(all("private-test-token" not in call[1] for call in calls))

    def test_movie_search_without_tmdb_token_gives_clear_setup_guidance(self):
        path = self.root / "Alien (1979).mp4"
        path.write_bytes(b"synthetic source")
        movie, _ = self.library.import_file("movie", path)
        self.library.execute("UPDATE item SET title=? WHERE id=?", ("Alien (1979)", movie))
        provider = ArtworkProviders(credential_store=FakeCredentials())
        with self.assertRaisesRegex(ValueError, "TMDB API Read Access Token"):
            provider.search(self.library, movie, "movie")

    def test_movie_duplicate_exact_title_and_year_matches_require_a_choice(self):
        path = self.root / "Dune (2021).mp4"
        path.write_bytes(b"synthetic source")
        movie, _ = self.library.import_file("movie", path)
        self.library.execute("UPDATE item SET title=? WHERE id=?", ("Dune (2021)", movie))
        provider = ArtworkProviders(credential_store=FakeCredentials(tmdb_api_read_token="test-token"))

        def response(_library, cache_key, _url, _ttl, **_kwargs):
            if cache_key == "tmdb:configuration":
                return {"images": {"secure_base_url": "https://image.tmdb.org/t/p/",
                                    "poster_sizes": ["w500"]}}
            return {"results": [
                {"id": 1, "title": "Dune", "release_date": "2021-10-22", "poster_path": "/one.jpg"},
                {"id": 2, "title": "Dune", "release_date": "2021-10-22", "poster_path": "/two.jpg"},
                {"id": 3, "title": "Dune", "release_date": "1984-12-14", "poster_path": "/old.jpg"},
            ]}

        with patch.object(provider, "_json", side_effect=response):
            matches = provider.search(self.library, movie, "movie")
        self.assertEqual([match.image_url.rsplit("/", 1)[-1] for match in matches], ["one.jpg", "two.jpg"])
        self.assertFalse(any(match.confident for match in matches))

    def test_expired_tmdb_art_is_removed_without_touching_manual_or_fresh_art(self):
        provider = ArtworkProviders(credential_store=FakeCredentials())
        now = datetime(2026, 12, 8, tzinfo=timezone.utc)
        old_time = (now - timedelta(days=151)).isoformat()
        current_time = (now - timedelta(days=20)).isoformat()

        def item(name):
            path = self.root / f"{name}.mp4"
            path.write_bytes(b"synthetic source")
            return self.library.import_file("movie", path)[0]

        expired_item = item("expired-art")
        manual_item = item("manual-art")
        current_item = item("current-art")
        (self.library.art / "expired.png").write_bytes(self.image_data)
        (self.library.art / "manual.png").write_bytes(self.image_data)
        (self.library.art / "current.png").write_bytes(self.image_data)
        self.library.execute("UPDATE item SET artwork='expired.png',artwork_name='TMDB' WHERE id=?",
                             (expired_item,))
        self.library.execute("UPDATE item SET artwork='manual.png',artwork_name='Manual' WHERE id=?",
                             (manual_item,))
        self.library.execute("UPDATE item SET artwork='current.png',artwork_name='TMDB' WHERE id=?",
                             (current_item,))
        old_url, current_url = "https://image.tmdb.org/old.jpg", "https://image.tmdb.org/current.jpg"
        self.library.record_artwork(old_url, "expired.png", "TMDB", item=expired_item)
        self.library.record_artwork(current_url, "current.png", "TMDB", item=current_item)
        self.library.execute("UPDATE acquired_art SET cached_at=? WHERE source_url=?", (old_time, old_url))
        self.library.execute("UPDATE acquired_art SET cached_at=? WHERE source_url=?", (current_time, current_url))
        self.library.cache_search("tmdb:movie:expired:2020", "{}", old_time)
        self.library.cache_search("tmdb:movie:current:2020", "{}",
                                  (datetime.now(timezone.utc) + timedelta(days=1)).isoformat())

        with patch.object(provider, "_now", return_value=now):
            provider.expire_tmdb_cache(self.library)

        self.assertIsNone(self.library.item(expired_item)["artwork"])
        self.assertFalse((self.library.art / "expired.png").exists())
        self.assertEqual(self.library.item(manual_item)["artwork"], "manual.png")
        self.assertTrue((self.library.art / "manual.png").is_file())
        self.assertEqual(self.library.item(current_item)["artwork"], "current.png")
        self.assertTrue((self.library.art / "current.png").is_file())
        self.assertIsNone(self.library.cached_artwork(old_url))
        self.assertIsNotNone(self.library.cached_artwork(current_url))
        self.assertIsNone(self.library.cached_search("tmdb:movie:expired:2020"))
        self.assertIsNotNone(self.library.cached_search("tmdb:movie:current:2020"))

    def test_screenscraper_prefers_exact_box_art_and_uses_flyers_only_as_fallback(self):
        provider = ArtworkProviders(credential_store=FakeCredentials(
            screenscraper_devid="dev-id", screenscraper_devpassword="dev-pass"))
        result = {"response": {"jeux": [
            {"id": "1", "nom": "Bubble Bobble", "noms": {"nom_en": "Bubble Bobble"},
             "medias": {"media_boitiers_2d": {
                 "media_boitier_2d_us": "https://cdn.screenscraper.fr/box.png"},
                 "media_flyer": {"media_flyer_us": "https://cdn.screenscraper.fr/flyer.png"}}},
            {"id": "2", "nom": "Bubble Bobble Again", "noms": {"nom_en": "Bubble Bobble Again"},
             "medias": {"media_flyer": {"media_flyer_us": "https://cdn.screenscraper.fr/wrong.png"}}},
        ]}}
        with patch.object(provider, "_json", return_value=result):
            matches = provider._screenscraper_matches(self.library, "Bubble Bobble", "arcade")
        self.assertEqual(len(matches), 1)
        self.assertEqual(matches[0].image_url, "https://cdn.screenscraper.fr/box.png")
        self.assertTrue(matches[0].confident)
        result["response"]["jeux"][0]["medias"] = {
            "media_flyer": {"media_flyer_us": "https://cdn.screenscraper.fr/flyer.png"}}
        with patch.object(provider, "_json", return_value=result):
            matches = provider._screenscraper_matches(self.library, "Bubble Bobble", "arcade")
        self.assertEqual(matches[0].image_url, "https://cdn.screenscraper.fr/flyer.png")

    def test_screenscraper_connection_tests_developer_and_optional_member_credentials(self):
        opener = ScreenScraperCheckOpener([
            {"header": {"success": "true"}, "response": {"ssinfra": {"cpu1": "ok"}}},
            {"header": {"success": "true"}, "response": {"ssuser": {"id": "synthetic-user"}}},
        ])
        result = test_screenscraper_connection({
            "screenscraper_devid": "synthetic-dev-id",
            "screenscraper_devpassword": "synthetic-dev-password",
            "screenscraper_user": "synthetic-member",
            "screenscraper_password": "synthetic-member-password",
        }, opener=opener)
        self.assertTrue(result.success)
        self.assertIn("application and personal account", result.message)
        self.assertEqual(opener.endpoints, ["ssinfraInfos.php", "ssuserInfos.php"])
        self.assertEqual(opener.parameter_names[0], {"devid", "devpassword", "softname", "output"})
        self.assertEqual(opener.parameter_names[1], {
            "devid", "devpassword", "softname", "output", "ssid", "sspassword"})

    def test_screenscraper_connection_can_test_developer_credentials_alone(self):
        opener = ScreenScraperCheckOpener([
            {"header": {"success": "true"}, "response": {"ssinfra": {"cpu1": "ok"}}},
        ])
        result = test_screenscraper_connection({
            "screenscraper_devid": "synthetic-dev-id",
            "screenscraper_devpassword": "synthetic-dev-password",
        }, opener=opener)
        self.assertTrue(result.success)
        self.assertIn("optional personal account was not tested", result.message)
        self.assertEqual(opener.endpoints, ["ssinfraInfos.php"])

    def test_screenscraper_connection_reports_personal_login_failure_separately(self):
        opener = ScreenScraperCheckOpener([
            {"header": {"success": "true"}, "response": {"ssinfra": {"cpu1": "ok"}}},
            {"header": {"success": "false"}, "response": {}},
        ])
        result = test_screenscraper_connection({
            "screenscraper_devid": "synthetic-dev-id",
            "screenscraper_devpassword": "synthetic-dev-password",
            "screenscraper_user": "synthetic-member",
            "screenscraper_password": "synthetic-member-password",
        }, opener=opener)
        self.assertFalse(result.success)
        self.assertIn("application credentials are valid", result.message.casefold())
        self.assertIn("personal account login", result.message.casefold())

    def test_screenscraper_connection_errors_are_safe_and_never_echo_auth_data(self):
        secrets = ("synthetic-dev-password", "synthetic-member-password")
        opener = ScreenScraperCheckOpener([
            {"header": {"success": "false", "error": "synthetic-dev-password"}},
        ])
        result = test_screenscraper_connection({
            "screenscraper_devid": "synthetic-dev-id",
            "screenscraper_devpassword": secrets[0],
            "screenscraper_user": "synthetic-member",
            "screenscraper_password": secrets[1],
        }, opener=opener)
        self.assertFalse(result.success)
        self.assertTrue(all(secret not in result.message for secret in secrets))

    def test_screenscraper_connection_network_errors_are_friendly_and_secret_free(self):
        class OfflineOpener:
            def open(self, *_args, **_kwargs):
                raise URLError("https://api.screenscraper.fr/?devpassword=synthetic-secret")

        result = test_screenscraper_connection({
            "screenscraper_devid": "synthetic-dev-id",
            "screenscraper_devpassword": "synthetic-secret",
        }, opener=OfflineOpener())
        self.assertFalse(result.success)
        self.assertIn("internet connection", result.message)
        self.assertNotIn("synthetic-secret", result.message)

    def test_provider_network_error_does_not_chain_auth_query_url(self):
        class OfflineOpener:
            def open(self, *_args, **_kwargs):
                raise URLError("synthetic-private-value")

        provider = ArtworkProviders(opener=OfflineOpener(), credential_store=FakeCredentials())
        with self.assertRaisesRegex(ValueError, "Artwork search is unavailable") as caught:
            provider._json(self.library, "screenscraper-failure",
                           "https://api.screenscraper.fr/api2/jeuRecherche.php?devpassword=synthetic-private-value",
                           60)
        self.assertIsNone(caught.exception.__cause__)
        self.assertTrue(caught.exception.__suppress_context__)
        self.assertNotIn("synthetic-private-value", str(caught.exception))

    def test_screenscraper_connection_does_not_make_request_for_partial_credentials(self):
        opener = ScreenScraperCheckOpener([])
        result = test_screenscraper_connection({
            "screenscraper_devid": "synthetic-dev-id",
            "screenscraper_devpassword": "synthetic-dev-password",
            "screenscraper_user": "synthetic-member",
        }, opener=opener)
        self.assertFalse(result.success)
        self.assertIn("both personal account fields", result.message)
        self.assertEqual(opener.endpoints, [])

    def test_generic_image_search_host_is_rejected(self):
        provider = ArtworkProviders(credential_store=FakeCredentials())
        with self.assertRaisesRegex(ValueError, "not one of the selected providers"):
            provider._download("https://api.openverse.org/v1/images/not-allowed")

    def test_tvmaze_uses_season_art_and_marks_duplicate_show_names_ambiguous(self):
        season = self.library.container("season", "Friends Season 01", [], "Friends", 1)
        provider = ArtworkProviders(credential_store=FakeCredentials())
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
        matches = ArtworkProviders(credential_store=FakeCredentials()).search(self.library, track, "track")
        self.assertEqual(len(matches), 1)
        self.assertTrue(matches[0].confident)
        self.assertEqual(urlparse(matches[0].image_url).hostname, "coverartarchive.org")
        self.assertEqual(matches[0].subtitle, "MusicBrainz release ID · exact album release")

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
        artwork = ArtworkProviders(credential_store=FakeCredentials())._libretro_match(self.library.item(item), title)
        self.assertIn("Pac-Man%20%28Midway%29.png", artwork.image_url)
        self.assertFalse(artwork.fallback_urls)

    def test_requested_arcade_shortnames_resolve_to_named_libretro_box_art(self):
        cases = {
            "bublbobl": ("Bubble Bobble", "Bubble%20Bobble"),
            "twinbee": ("TwinBee", "TwinBee"),
            "tmnt": ("Teenage Mutant Ninja Turtles", "Teenage%20Mutant%20Ninja%20Turtles"),
            "sailormn": ("Pretty Soldier Sailor Moon", "Pretty%20Soldier%20Sailor%20Moon"),
        }
        for shortname, (expected_title, expected_path) in cases.items():
            with self.subTest(shortname=shortname):
                row = dict(self.library.item(self.item))
                row.update(source=f"/synthetic/{shortname}.zip", platform="arcade")
                title = ArtworkProviders._arcade_title(row, shortname)
                self.assertIn(expected_title, title)
                match = ArtworkProviders(credential_store=FakeCredentials())._libretro_match(row, title)
                self.assertIn(expected_path, match.image_url)

    def test_unresolved_arcade_slug_never_becomes_a_guessed_image_name(self):
        row = dict(self.library.item(self.item))
        row.update(source="/synthetic/unknownboard.zip", platform="arcade")
        self.assertIsNone(ArtworkProviders(credential_store=FakeCredentials())._libretro_match(row, "unknownboard"))

    def test_network_failure_is_actionable_and_untrusted_image_hosts_are_rejected(self):
        class FailedOpener:
            def open(self, *_args, **_kwargs):
                raise URLError("offline")

        provider = ArtworkProviders(opener=FailedOpener(), credential_store=FakeCredentials())
        with self.assertRaisesRegex(ValueError, "Artwork search is unavailable"):
            provider._json(self.library, "provider-failure", "https://api.themoviedb.org/3/search/movie?q=test", 10)
        with self.assertRaisesRegex(ValueError, "not one of the selected providers"):
            provider._download("https://images.example/untrusted.png")
        match = ArtworkMatch("Offline image", "TVmaze", "https://static.tvmaze.com/image.jpg")
        self.assertEqual(provider.preview(self.library, match), "")
        self.assertIn("Check the connection", match.preview_error)

        class NotAcceptableOpener:
            def open(self, request, timeout):
                raise HTTPError(request.full_url, 406, "Not Acceptable", {}, None)

        rejecting = ArtworkProviders(opener=NotAcceptableOpener(), credential_store=FakeCredentials())
        rejected_match = ArtworkMatch("Rejected image", "TMDB",
                                      "https://image.tmdb.org/t/p/w500/rejected.jpg")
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
        provider = ArtworkProviders(opener=opener, credential_store=FakeCredentials())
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

    def test_selected_artwork_uses_the_exact_image_bytes_already_previewed(self):
        opener = Opener(self.image_data)
        provider = ArtworkProviders(opener=opener, credential_store=FakeCredentials())
        match = ArtworkMatch("The Matrix (1999)", "TMDB",
                             "https://image.tmdb.org/t/p/w500/matrix.jpg",
                             confident=True)

        self.assertTrue(provider.preview(self.library, match))
        self.assertEqual(match.preview_source_url, match.image_url)
        self.assertEqual(match.preview_data, self.image_data)
        self.assertEqual(len(opener.calls), 1)

        self.assertTrue(provider.apply(self.library, self.item, match))
        self.assertEqual(len(opener.calls), 1)
        self.assertEqual(match.preview_data, b"")
        persisted = QImageReader(str(self.library.art / self.library.item(self.item)["artwork"])).read()
        self.assertFalse(persisted.isNull())

    def test_provider_redirect_policy_allows_same_host_and_rejects_host_changes(self):
        redirect = _SameHostRedirect()
        request = Request("https://api.themoviedb.org/3/search/movie")
        same_host = redirect.redirect_request(request, None, 302, "Found", {},
                                              "https://api.themoviedb.org/3/search/target")
        other_host = redirect.redirect_request(request, None, 302, "Found", {},
                                               "https://images.example/target")
        self.assertIsNotNone(same_host)
        self.assertIsNone(other_host)

    def _make_track(self):
        path = self.root / "song.wav"
        path.write_bytes(b"synthetic source")
        return path

    def test_downloaded_artwork_is_validated_attributed_and_reused_without_redownload(self):
        provider = ArtworkProviders(credential_store=FakeCredentials())
        opener = Opener(self.image_data)
        provider.direct = opener
        match = ArtworkMatch("Artwork test", "TVmaze",
                             "https://static.tvmaze.com/test-cover.png",
                             "https://www.tvmaze.com/shows/1", "TVmaze", "CC BY-SA",
                             "https://creativecommons.org/licenses/by-sa/4.0/", "TVmaze attribution")
        self.assertTrue(provider.apply(self.library, self.item, match))
        first_art = self.library.item(self.item)["artwork"]
        credit = self.library.artwork_credit(item=self.item)
        self.assertEqual(credit["creator"], "TVmaze")
        self.assertEqual(credit["license"], "CC BY-SA")
        self.assertEqual(opener.requests[0].get_header("Accept"), "*/*")

        second, _ = self.library.import_file("game", self._make_game("Second.nes"))
        self.assertTrue(provider.apply(self.library, second, match))
        self.assertEqual(self.library.item(second)["artwork"], first_art)
        self.assertEqual(self.library.artwork_credit(item=second)["creator"], "TVmaze")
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
        provider = ArtworkProviders(credential_store=FakeCredentials())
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
