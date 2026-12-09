"""Actual Qt artwork import, correction, playlist and sync acceptance."""
from pathlib import Path
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import os
import shutil
import unittest
from unittest.mock import patch

from PySide6.QtCore import QTimer, Qt
from PySide6.QtGui import QImage
from PySide6.QtWidgets import (QApplication, QDialog, QDialogButtonBox, QLabel,
                               QLineEdit, QPushButton, QSpinBox)

from kiddos_manager.artwork import store_image
from kiddos_manager.artwork_providers import ArtworkMatch, ProviderConnectionStatus
from kiddos_manager.catalog import build_export
from kiddos_manager.library import Library, digest
from kiddos_manager.prepare import Processor, PROFILE
from kiddos_manager.sync import MANIFEST, Volume
from kiddos_manager.ui import (ArtworkMatchDialog, ArtworkProviderSettingsDialog,
                               MainWindow)


@unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"),
                     "FFmpeg and FFprobe are required for media import/sync acceptance")
class ArtworkQtAcceptanceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self):
        self.temporary = TemporaryDirectory(prefix="kiddos-artwork-qt-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.library = Library(self.root / "library")
        self.card = self.root / "disposable-card"
        self.card.mkdir()
        self.volume = Volume(self.card, "artwork-test-volume", "Synthetic GAMES")
        self.window = MainWindow(self.library, Processor(shutil.which("ffmpeg")),
                                 enumerate_volumes=lambda: [self.volume])
        self.window.show()
        self.addCleanup(self.window.close)
        self.window.volume_timer.stop()
        self.settle()
        self.image_path = self.root / "provider-image.png"
        self.write_image(self.image_path, 0x0084B3)
        self.selected = []
        self.searches = []
        self.search_override = None
        self.matches = {
            "game": [ArtworkMatch("Synthetic Homebrew", "Libretro thumbnails",
                                  "https://images.example/game.png", confident=True)],
            "movie": [ArtworkMatch("Wrong Poster", "TMDB", "https://image.tmdb.org/t/p/w500/wrong.png",
                                   creator="Creator A", license_name="CC BY 4.0"),
                      ArtworkMatch("Correct Poster", "TMDB", "https://image.tmdb.org/t/p/w500/movie.png",
                                   page_url="https://source.example/movie", creator="Creator B",
                                   license_name="CC0 1.0")],
            "track": [ArtworkMatch("Synthetic Album", "Cover Art Archive",
                                   "https://images.example/album.png", confident=True)],
            "season": [ArtworkMatch("Synthetic Show · Season 1", "TVmaze",
                                    "https://images.example/season.png", confident=True)],
        }
        self.search_patch = patch.object(self.window.artwork_providers, "search",
                                         side_effect=self.search_artwork)
        self.search_patch.start()
        self.addCleanup(self.search_patch.stop)
        self.apply_patch = patch.object(self.window.artwork_providers, "apply",
                                        side_effect=self.apply_artwork)
        self.apply_patch.start()
        self.addCleanup(self.apply_patch.stop)
        self.preview_patch = patch.object(self.window.artwork_providers, "preview",
                                          side_effect=self.preview_artwork)
        self.preview_patch.start()
        self.addCleanup(self.preview_patch.stop)
    def tearDown(self):
        self.window.volume_pool.shutdown(wait=True)
        self.app.processEvents()

    def write_image(self, path, color):
        image = QImage(96, 128, QImage.Format.Format_RGB32)
        image.fill(color)
        self.assertTrue(image.save(str(path)))

    def prepare_source(self, library, item_id):
        row = library.item(item_id)
        path = Path(row["source"])
        source_hash = digest(path)
        library.execute("""UPDATE item SET status='candidate',fingerprint=?,output_hash=?,profile=?,detail=?
                           WHERE id=?""",
                        (source_hash, source_hash, PROFILE, "Synthetic Qt preparation", item_id))
        if row["kind"] == "track":
            library.execute("UPDATE item SET album='Synthetic Album',artist='Synthetic Artist' WHERE id=?",
                            (item_id,))

    def search_artwork(self, library, item_id, kind, query=None, **kwargs):
        self.searches.append(kind)
        if self.search_override:
            return self.search_override(library, item_id, kind, query, **kwargs)
        return self.matches.get(kind, [])

    def apply_artwork(self, library, item_id, match, **kwargs):
        color = 0x00557799 if match.title != "Correct Poster" else 0x00CC8844
        image = QImage(96, 128, QImage.Format.Format_RGB32)
        image.fill(color)
        path = library.temp / f"{len(self.selected)}-selected.png"
        self.assertTrue(image.save(str(path)))
        store_image(library, item_id, path, match.provider)
        library.record_artwork(match.image_url, library.item(item_id)["artwork"], match.provider,
                               page_url=match.page_url, creator=match.creator,
                               license_name=match.license_name, license_url=match.license_url,
                               attribution=match.attribution, item=item_id)
        self.selected.append(match.title)
        return True

    def preview_artwork(self, library, match):
        match.preview_path = str(self.image_path)
        return match.preview_path

    def test_artwork_dialog_explains_unavailable_provider_preview(self):
        match = ArtworkMatch(
            "Unavailable sample", "TVmaze", "https://static.tvmaze.com/missing.jpg",
            preview_error="This image is no longer available. Try another result or search again.")
        dialog = ArtworkMatchDialog([match])
        self.addCleanup(dialog.close)

        self.assertIn("no longer available", dialog.preview.text())
        self.assertIn("search again", dialog.preview.text())
        self.assertTrue(dialog.manual_button.isEnabled())
        self.assertTrue(dialog.search_button.isEnabled())

    def test_artwork_dialog_search_button_and_enter_submit_edited_terms(self):
        dialog = ArtworkMatchDialog([], query="Old filename", status="No results.")
        self.addCleanup(dialog.close)
        dialog.search_edit.setText("Corrected game title")
        dialog.search_edit.returnPressed.emit()
        self.assertEqual(dialog.action, {"action": "search", "query": "Corrected game title"})

    def test_artwork_dialog_names_source_media_beside_provider_matches(self):
        match = ArtworkMatch("The Matrix (1999)", "TMDB", "https://image.tmdb.org/t/p/w500/test.jpg")
        dialog = ArtworkMatchDialog([match], source_title="The Matrix (1999)")
        self.addCleanup(dialog.close)
        self.assertIn("The Matrix (1999)", dialog.findChild(QLabel).text())

    def test_provider_settings_never_prefill_saved_secrets(self):
        class MemoryCredentials:
            def __init__(self):
                self.values = {"tmdb_api_read_token": "secret-value"}

            def available(self):
                return True

            def set(self, key, value):
                if value:
                    self.values[key] = value
                else:
                    self.values.pop(key, None)

        credentials = MemoryCredentials()
        dialog = ArtworkProviderSettingsDialog(credentials)
        self.addCleanup(dialog.close)
        self.assertEqual(dialog.tmdb_token.text(), "")
        self.assertNotIn("secret-value", dialog.status.text())
        dialog.tmdb_token.setText("private-test-token")
        dialog.ss_devid.setText("test-dev-id")
        dialog.ss_devpassword.setText("test-dev-password")
        save = dialog.findChild(QDialogButtonBox).button(QDialogButtonBox.StandardButton.Save)
        save.click()
        self.assertEqual(dialog.result(), QDialog.DialogCode.Accepted)
        self.assertEqual(credentials.values["tmdb_api_read_token"], "private-test-token")
        self.assertEqual(credentials.values["screenscraper_devid"], "test-dev-id")
        self.assertEqual(credentials.values["screenscraper_devpassword"], "test-dev-password")

    def test_provider_settings_tests_only_entered_screen_scraper_credentials(self):
        class MemoryCredentials:
            def available(self):
                return True

            def get(self, _key):
                raise AssertionError("Settings connection checks must not read saved credentials")

            def set(self, _key, _value):
                pass

        captured = []

        def fake_test(credentials):
            captured.append(credentials.copy())
            return ProviderConnectionStatus(True,
                "ScreenScraper verified the application and personal account credentials.")

        dialog = ArtworkProviderSettingsDialog(MemoryCredentials(), connection_tester=fake_test)
        self.addCleanup(dialog.close)
        self.assertEqual(dialog.ss_devpassword.echoMode(), QLineEdit.EchoMode.Password)
        self.assertEqual(dialog.ss_password.echoMode(), QLineEdit.EchoMode.Password)
        dialog.ss_devid.setText("synthetic-developer-id")
        dialog.ss_devpassword.setText("synthetic-developer-password")
        dialog.ss_user.setText("synthetic-member-name")
        dialog.ss_password.setText("synthetic-member-password")
        dialog.test_connection_button.click()

        deadline = monotonic() + 3
        while monotonic() < deadline and "verified" not in dialog.auth_status.text():
            self.app.processEvents()
            sleep(0.005)
        self.assertEqual(len(captured), 1)
        self.assertEqual(captured[0], {
            "screenscraper_devid": "synthetic-developer-id",
            "screenscraper_devpassword": "synthetic-developer-password",
            "screenscraper_user": "synthetic-member-name",
            "screenscraper_password": "synthetic-member-password",
        })
        self.assertIn("verified", dialog.auth_status.text())
        self.assertTrue(dialog.test_connection_button.isEnabled())
        self.assertNotIn("synthetic-", dialog.auth_status.text())

    def test_provider_settings_can_change_developer_credentials_and_remove_personal_login(self):
        class MemoryCredentials:
            def __init__(self):
                self.values = {
                    "screenscraper_devid": "old-dev-id",
                    "screenscraper_devpassword": "old-dev-password",
                    "screenscraper_user": "old-member",
                    "screenscraper_password": "old-member-password",
                }

            def available(self):
                return True

            def set(self, key, value):
                if value:
                    self.values[key] = value
                else:
                    self.values.pop(key, None)

        credentials = MemoryCredentials()
        dialog = ArtworkProviderSettingsDialog(credentials)
        self.addCleanup(dialog.close)
        dialog.ss_devid.setText("new-dev-id")
        dialog.ss_devpassword.setText("new-dev-password")
        dialog.clear_screenscraper_account.setChecked(True)
        save = dialog.findChild(QDialogButtonBox).button(QDialogButtonBox.StandardButton.Save)
        save.click()
        self.assertEqual(credentials.values, {
            "screenscraper_devid": "new-dev-id",
            "screenscraper_devpassword": "new-dev-password",
        })

        credentials.values.update({
            "screenscraper_user": "synthetic-member",
            "screenscraper_password": "synthetic-member-password",
        })
        dialog = ArtworkProviderSettingsDialog(credentials)
        self.addCleanup(dialog.close)
        dialog.clear_screenscraper_developer.setChecked(True)
        save = dialog.findChild(QDialogButtonBox).button(QDialogButtonBox.StandardButton.Save)
        save.click()
        self.assertEqual(credentials.values, {
            "screenscraper_user": "synthetic-member",
            "screenscraper_password": "synthetic-member-password",
        })

    def settle(self, timeout=30):
        deadline = monotonic() + timeout
        while monotonic() < deadline:
            self.app.processEvents()
            if not self.window.busy and not self.window.inventory_running:
                self.app.processEvents()
                return
            sleep(0.005)
        self.fail("Qt artwork operation did not settle")

    def button(self, label):
        matches = [button for button in self.window.findChildren(QPushButton)
                   if button.text() == label]
        self.assertEqual(len(matches), 1, f"expected one {label!r} button")
        return matches[0]

    def click_modal_button(self, dialog, label):
        matches = [button for button in dialog.findChildren(QPushButton)
                   if button.text() == label]
        self.assertEqual(len(matches), 1, f"expected one modal {label!r} button")
        matches[0].click()

    def act_in_dialog(self, title, action, trigger):
        result = {"complete": False, "error": None}
        deadline = monotonic() + 15

        def attempt():
            dialog = self.app.activeModalWidget()
            if dialog and dialog.windowTitle() == title:
                try:
                    action(dialog)
                    result["complete"] = True
                except Exception as error:
                    result["error"] = error
                    dialog.reject()
            elif monotonic() < deadline:
                QTimer.singleShot(10, attempt)

        QTimer.singleShot(0, attempt)
        trigger()
        self.settle()
        self.assertTrue(result["complete"], f"expected modal {title!r}")
        if result["error"]:
            raise result["error"]

    def import_files(self, kind, paths, dialog_action=None):
        self.window.navigate("Shared Library")
        self.window.category.setCurrentIndex(self.window.category.findData(kind))
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileNames",
                   return_value=([str(path) for path in paths], "")):
            if dialog_action:
                self.act_in_dialog("Find artwork", dialog_action,
                                   self.button("Import files").click)
            else:
                self.button("Import files").click()
                self.settle()

    def test_four_qt_imports_match_correction_shared_playlist_art_and_sync(self):
        device = self.library.create_device("Artwork acceptance handheld")
        self.window.sync.register(device, self.volume.token)
        source_dir = self.root / "sources"
        source_dir.mkdir()

        game_path = source_dir / "Synthetic Homebrew.nes"
        game_path.write_bytes(b"NES\x1a" + bytes(1020))
        game_hash = digest(game_path)
        self.import_files("game", [game_path])
        game = self.library.items("game")[0]
        self.assertTrue(game["artwork"])
        self.assertEqual(self.library.artwork_credit(item=game["id"])["provider"],
                         "Libretro thumbnails")

        raw_video = source_dir / "Generated.mkv"
        self.window.processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
            "testsrc2=size=320x240:rate=12", "-f", "lavfi", "-i", "sine=sample_rate=48000",
            "-t", "1", "-c:v", "ffv1", "-c:a", "pcm_s16le", raw_video], 30)
        movie_path = source_dir / "Synthetic Movie (1998).mkv"
        shutil.copyfile(raw_video, movie_path)
        movie_hash = digest(movie_path)
        self.import_files("movie", [movie_path], lambda dialog: (
            dialog.results.setCurrentRow(1), self.click_modal_button(dialog, "Use selected artwork")))
        movie = self.library.items("movie")[0]
        self.assertEqual(self.selected[-1], "Correct Poster")
        self.assertEqual(self.library.artwork_credit(item=movie["id"])["creator"], "Creator B")

        audio_path = source_dir / "Synthetic Track.wav"
        self.window.processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
            "sine=sample_rate=48000", "-t", "1", audio_path], 30)
        track_hash = digest(audio_path)
        self.import_files("track", [audio_path])
        track = self.library.items("track")[0]
        self.assertTrue(track["artwork"])
        self.assertEqual(self.library.artwork_credit(item=track["id"])["provider"],
                         "Cover Art Archive")

        def create_playlist(dialog):
            dialog.findChild(QLineEdit).setText("Automatic artwork mix")
            self.click_modal_button(dialog, "OK")
        self.act_in_dialog("New playlist", create_playlist,
                           self.button("Create playlist").click)
        playlist = self.library.items("playlist")[0]

        def add_track(dialog):
            dialog.available.setCurrentIndex(dialog.available.findData(track["id"]))
            self.click_modal_button(dialog, "Add")
            self.click_modal_button(dialog, "Save")
        self.act_in_dialog(playlist["title"], add_track, self.button("Edit order").click)
        playlist = self.library.item(playlist["id"])
        self.assertEqual(playlist["artwork"], track["artwork"])
        self.assertIn("artwork from playlist tracks", playlist["artwork_name"])
        self.assertEqual(self.library.artwork_credit(item=playlist["id"])["provider"],
                         "Cover Art Archive")

        season_dir = source_dir / "Synthetic Show Season 1"
        season_dir.mkdir()
        episode_path = season_dir / "Synthetic Show S01E01.mkv"
        shutil.copyfile(raw_video, episode_path)

        season_answers = {"show": False, "number": False}
        dialog_deadline = monotonic() + 15

        def answer_season_dialogs():
            dialog = self.app.activeModalWidget()
            if isinstance(dialog, QDialog) and dialog.windowTitle() == "New season":
                edit = dialog.findChild(QLineEdit)
                number = dialog.findChild(QSpinBox)
                if edit is not None and not season_answers["show"]:
                    self.assertEqual(edit.text(), "Synthetic Show")
                    edit.setText("Synthetic Show")
                    season_answers["show"] = True
                    self.click_modal_button(dialog, "OK")
                    QTimer.singleShot(0, answer_season_dialogs)
                    return
                if number is not None and not season_answers["number"]:
                    self.assertEqual(number.value(), 1)
                    number.setValue(1)
                    season_answers["number"] = True
                    self.click_modal_button(dialog, "OK")
                    return
            if monotonic() < dialog_deadline:
                QTimer.singleShot(10, answer_season_dialogs)

        self.window.category.setCurrentIndex(self.window.category.findData("season"))
        QTimer.singleShot(0, answer_season_dialogs)
        with patch("kiddos_manager.ui.QFileDialog.getExistingDirectory",
                   return_value=str(season_dir)):
            self.button("Import folder").click()
        self.settle()
        self.assertEqual(season_answers, {"show": True, "number": True})
        season = self.library.items("season")[0]
        self.assertTrue(season["artwork"])
        self.assertEqual(self.library.artwork_credit(item=season["id"])["provider"], "TVmaze")

        for item in (game, movie, playlist, season):
            self.library.assign(device, item["id"])
        wanted = build_export(self.library, device)
        self.window.sync.apply(self.window.sync.preview(device, wanted))
        self.assertTrue((self.card / MANIFEST).is_file())
        exported_art = [entry for name, entry in wanted.items() if name.endswith(".png")]
        self.assertGreaterEqual(len(exported_art), 4)
        for name in ("nes/Synthetic Homebrew.png", "movies/Synthetic Movie (1998).png",
                     "music/Automatic artwork mix/cover.png", "tvshows/Synthetic Show/poster.png"):
            self.assertTrue((self.card / name).is_file(), name)
        self.assertEqual(digest(game_path), game_hash)
        self.assertEqual(digest(movie_path), movie_hash)
        self.assertEqual(digest(audio_path), track_hash)
        self.assertEqual(self.searches.count("game"), 1)
        self.assertEqual(self.searches.count("movie"), 1)
        self.assertEqual(self.searches.count("track"), 1)
        self.assertEqual(self.searches.count("season"), 1)

    def test_search_artwork_uses_corrected_query_and_no_match_keeps_manual_artwork_available(self):
        source_dir = self.root / "sources"
        source_dir.mkdir()
        raw_video = source_dir / "Generated.mkv"
        self.window.processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
            "testsrc2=size=320x240:rate=12", "-t", "1", "-c:v", "ffv1", raw_video], 30)
        movie_path = source_dir / "Unlisted Movie (2001).mkv"
        shutil.copyfile(raw_video, movie_path)
        queries = []
        replacement = ArtworkMatch("Corrected title", "TMDB", "https://image.tmdb.org/t/p/w500/corrected.png",
                                    confident=True)

        def search(_library, _item_id, kind, query, **_kwargs):
            queries.append(query)
            if len(queries) == 1:
                return [self.matches["movie"][0], self.matches["movie"][1]]
            return [replacement]
        self.search_override = search

        def retry_with_title(dialog):
            dialog.search_edit.setText("Corrected movie title")
            self.click_modal_button(dialog, "Search artwork")
        self.import_files("movie", [movie_path], retry_with_title)
        movie = self.library.items("movie")[0]
        self.assertTrue(movie["artwork"])
        self.assertEqual(queries[-1], "Corrected movie title")
        self.assertEqual(self.selected[-1], "Corrected title")

        unavailable = source_dir / "Missing poster.nes"
        unavailable.write_bytes(b"NES\x1a" + bytes(64))
        self.matches["game"] = []
        self.search_override = lambda *_args, **_kwargs: []
        def dismiss_no_match(dialog):
            self.assertIn("No verified game artwork", dialog.status.text())
            dialog.reject()
        self.import_files("game", [unavailable], dismiss_no_match)
        game = self.library.items("game")[0]
        self.assertFalse(game["artwork"])
        self.assertIn("No verified game artwork was found", " ".join(
            row["message"] for row in self.library.rows("SELECT message FROM activity")))
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileName",
                   return_value=(str(self.image_path), "")):
            self.window.media.setCurrentRow(next(index for index in range(self.window.media.count())
                if self.window.media.item(index).data(Qt.ItemDataRole.UserRole) == game["id"]))
            self.button("Replace artwork").click()
        self.assertTrue(self.library.item(game["id"])["artwork"])
        manual_artwork = self.library.item(game["id"])["artwork"]

        def unavailable_service(*_args, **_kwargs):
            raise ValueError("Artwork search is unavailable. You can choose artwork from your computer.")
        self.search_override = unavailable_service
        dialog_count = {"search": 0, "failure": 0}
        deadline = monotonic() + 15
        def answer_search_dialogs():
            dialog = self.app.activeModalWidget()
            if dialog and dialog.windowTitle() == "Find artwork":
                if dialog_count["search"] == 0:
                    dialog.search_edit.setText("Missing poster")
                    dialog_count["search"] += 1
                    self.click_modal_button(dialog, "Search artwork")
                    QTimer.singleShot(10, answer_search_dialogs)
                elif "could not be completed" in dialog.status.text().casefold():
                    dialog_count["failure"] += 1
                    dialog.reject()
                return
            if self.window.busy and monotonic() < deadline:
                QTimer.singleShot(10, answer_search_dialogs)
        QTimer.singleShot(0, answer_search_dialogs)
        self.window.search_artwork_button.click()
        self.settle()
        self.assertEqual(dialog_count["search"], 1)
        self.assertEqual(dialog_count["failure"], 1)
        self.assertEqual(self.library.item(game["id"])["artwork"], manual_artwork)
        messages = [row["message"] for row in self.library.rows("SELECT message FROM activity")]
        self.assertTrue(any("search is unavailable" in message.casefold() for message in messages), messages)

        season = self.library.container("season", "Old Show Season 01", [], "Old Show", 1)
        self.window.category.setCurrentIndex(self.window.category.findData("season"))
        self.window.refresh()
        self.window.media.setCurrentRow(0)

        def correct_season(dialog):
            dialog.show_edit.setText("Corrected Show")
            dialog.season_number.setValue(2)
            self.click_modal_button(dialog, "Save")
        self.act_in_dialog("Edit show and season", correct_season,
                           self.window.edit_season_button.click)
        updated = self.library.item(season)
        self.assertEqual((updated["group_name"], updated["number"], updated["title"]),
                         ("Corrected Show", 2, "Corrected Show Season 02"))

    def test_game_import_corrected_search_selection_and_device_assignment(self):
        device = self.library.create_device("Game artwork test handheld")
        source = self.root / "Unfamiliar Adventure (USA) (Rev A).nes"
        source.write_bytes(b"NES\x1a" + bytes(64))
        queries = []
        match = ArtworkMatch("Corrected Adventure", "Skyscraper · thegamesdb",
                             "https://images.example/corrected-adventure.png",
                             subtitle="2001 · box artwork", confident=True)

        def search(_library, _item_id, _kind, query, **_kwargs):
            queries.append(query)
            return [] if query is None else [match]
        self.search_override = search

        def correct_query(dialog):
            self.assertIn("Unfamiliar Adventure", dialog.findChild(QLabel).text())
            dialog.search_edit.setText("Corrected Adventure")
            self.click_modal_button(dialog, "Search artwork")
        self.import_files("game", [source], correct_query)
        item = self.library.items("game")[0]
        self.assertEqual(queries, [None, "Corrected Adventure"])
        self.assertTrue(item["artwork"])
        self.assertEqual(item["artwork_name"], "Skyscraper · thegamesdb")

        index = next(index for index in range(self.window.media.count())
                     if self.window.media.item(index).data(Qt.ItemDataRole.UserRole) == item["id"])
        self.window.media.setCurrentRow(index)
        def assign_to_test_device(dialog):
            self.assertEqual(dialog.windowTitle(), "Choose handhelds")
            entry = dialog.devices.item(0)
            self.assertEqual(entry.data(Qt.ItemDataRole.UserRole), device)
            entry.setCheckState(Qt.CheckState.Checked)
            self.click_modal_button(dialog, "Save")
        self.act_in_dialog("Choose handhelds", assign_to_test_device,
                           self.button("Choose devices").click)
        self.assertIn(item["id"], [row["id"] for row in self.library.assigned(device)])
        self.assertIn("Used by · Game artwork test handheld", self.window.details.text())

        screenshot_dir = os.environ.get("KIDDOS_UX_SCREENSHOT_DIR")
        if screenshot_dir:
            Path(screenshot_dir).mkdir(parents=True, exist_ok=True)
            self.window.grab().save(str(Path(screenshot_dir) / "game-corrected-search.png"))

    def test_playlist_track_changes_preserve_manually_selected_artwork(self):
        source = self.root / "manual-cover-track.wav"
        source.write_bytes(b"synthetic audio")
        track, _ = self.library.import_file("track", source)
        playlist = self.library.container("playlist", "Manual artwork mix", [track])
        manual = self.root / "family-picked.png"
        self.write_image(manual, 0x00995544)
        store_image(self.library, playlist, manual)
        before = self.library.item(playlist)

        self.assertTrue(self.window.acquire_playlist_artwork(playlist))

        after = self.library.item(playlist)
        self.assertEqual(after["artwork"], before["artwork"])
        self.assertEqual(after["artwork_name"], "family-picked.png")


if __name__ == "__main__":
    unittest.main()
