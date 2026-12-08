"""Actual Qt widget interactions with disposable, non-device card directories."""
from pathlib import Path
import os
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import shutil
import subprocess
import sqlite3
import unittest
from unittest.mock import patch
from uuid import uuid4

from PySide6.QtCore import QEvent, QTimer, Qt
from PySide6.QtGui import QImage
from PySide6.QtWidgets import QApplication, QPushButton, QFrame, QLineEdit, QPlainTextEdit, QSpinBox

from kiddos_manager.artwork import store_image
from kiddos_manager.catalog import build_export, inspect_rom
from kiddos_manager.library import Library
from kiddos_manager.prepare import Processor
from kiddos_manager.sync import CONTROL, MANIFEST, Volume
from kiddos_manager.ui import MainWindow


class QtWidgetAcceptanceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self):
        self.temporary = TemporaryDirectory(prefix="kiddos-qt-widgets-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.library = Library(self.root / "library")
        self.card_root = self.root / "disposable-card-directory"
        self.card_root.mkdir()
        self.volume = Volume(self.card_root, "widget-test-volume", "Synthetic GAMES")
        self.volumes = [self.volume]
        self.window = MainWindow(self.library, enumerate_volumes=lambda: list(self.volumes))
        self.artwork_search_patch = patch("kiddos_manager.ui.ArtworkProviders.search", return_value=[])
        self.artwork_search_patch.start()
        self.addCleanup(self.artwork_search_patch.stop)
        self.window.show()
        self.warnings = []
        self.warning_patch = patch("kiddos_manager.ui.QMessageBox.warning",
                                   side_effect=lambda *args: self.warnings.append(args))
        self.warning_patch.start()
        self.addCleanup(self.warning_patch.stop)
        self.addCleanup(self.window.close)
        self.settle()

    def settle(self, timeout=15):
        deadline = monotonic() + timeout
        while monotonic() < deadline:
            self.app.processEvents()
            if not self.window.busy and not self.window.inventory_running:
                self.app.processEvents()
                return
            sleep(0.005)
        self.fail("Qt operation did not settle")

    def tearDown(self):
        # Drain the discovery worker before TemporaryDirectory removes its root.
        self.window.volume_timer.stop()
        self.window.volume_pool.shutdown(wait=True)
        self.app.processEvents()

    def button(self, label):
        matches = [button for button in self.window.findChildren(QPushButton)
                   if button.text() == label]
        self.assertEqual(len(matches), 1, f"expected one {label!r} button")
        return matches[0]

    def act_in_dialog(self, title, action, trigger):
        outcome = {"done": False, "error": None}
        deadline = monotonic() + 10

        def attempt():
            dialog = self.app.activeModalWidget()
            if dialog and dialog.windowTitle() == title:
                try:
                    action(dialog)
                    outcome["done"] = True
                except Exception as error:
                    outcome["error"] = error
                    dialog.reject()
            elif monotonic() < deadline:
                QTimer.singleShot(10, attempt)

        QTimer.singleShot(0, attempt)
        trigger()
        self.settle()
        self.assertTrue(outcome["done"], f"expected modal {title!r}")
        if outcome["error"]:
            raise outcome["error"]

    def click_modal_button(self, dialog, label):
        buttons = [button for button in dialog.findChildren(QPushButton) if button.text() == label]
        self.assertEqual(len(buttons), 1, f"expected one modal {label!r} button")
        buttons[0].click()

    def save_screenshot(self, name, widget=None):
        directory = os.environ.get("KIDDOS_UX_SCREENSHOT_DIR")
        if not directory:
            return
        path = Path(directory)
        path.mkdir(parents=True, exist_ok=True)
        self.app.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        self.app.processEvents()
        self.assertTrue((widget or self.window).grab().save(str(path / f"{name}.png")))

    def test_welcome_device_registration_shared_library_and_sync(self):
        self.assertEqual(self.library.devices(), [])
        self.assertEqual(sum(len(self.library.items(kind)) for kind in
                             ("game", "movie", "track", "episode", "playlist", "season")), 0)
        self.assertFalse(self.window.welcome_card.isHidden())
        self.assertTrue(self.window.detected_banner.isVisible())
        self.assertFalse(self.button("Preview changes").isEnabled())
        self.save_screenshot("01-welcome")
        self.window.navigate("My Devices")
        self.save_screenshot("02-empty-devices")
        self.window.navigate("Overview")

        source = self.root / "Synthetic homebrew.nes"
        source.write_bytes(b"NES\x1a" + bytes(160))
        art = QImage(48, 60, QImage.Format.Format_RGB32)
        art.fill(0x0084B3)
        self.assertTrue(art.save(str(source.with_suffix(".png"))))
        self.window.navigate("Shared Library")
        self.window.category.setCurrentIndex(self.window.category.findData("game"))
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileNames",
                   return_value=([str(source)], "Games (*.nes)")):
            self.button("Import files").click()
        self.settle()
        self.assertEqual(self.library.items("game")[0]["status"], "candidate")
        self.assertEqual(self.library.devices(), [])
        self.assertFalse(self.window.welcome_card.isHidden())
        self.assertIn("shared entertainment is ready", self.window.welcome_copy.text())
        self.window.media.setCurrentRow(0)
        self.save_screenshot("06-shared-library-games")

        def enter_profile(dialog):
            self.save_screenshot("03-device-registration", dialog)
            dialog.name_edit.setText("Zoe's handheld")
            dialog.accent_picker.setCurrentIndex(dialog.accent_picker.findData("#D86A57"))
            dialog.volume_picker.setCurrentIndex(dialog.volume_picker.findData(self.volume.token))
            self.click_modal_button(dialog, "Save")

        self.act_in_dialog("Add a KiddOS device", enter_profile,
                           self.window.detected_button.click)
        profile = self.library.devices()[0]
        device_id = profile["id"]
        self.assertEqual(profile["name"], "Zoe's handheld")
        self.assertEqual(profile["accent"], "#D86A57")
        self.assertEqual(self.library.rows("SELECT volume FROM card WHERE device=?",
                                           (device_id,))[0]["volume"], self.volume.token)
        self.assertTrue((self.card_root / CONTROL / "identity.json").is_file())
        self.assertTrue(self.window.welcome_card.isHidden())
        self.assertIn("Connected", self.window.device_status.text())
        self.assertTrue(self.button("Preview changes").isEnabled())
        self.window.navigate("My Devices")
        self.save_screenshot("04-managed-devices")
        self.window.show_device(device_id)
        self.save_screenshot("05-device-dashboard")

        self.window.navigate("Shared Library")
        self.window.category.setCurrentIndex(self.window.category.findData("game"))

        game = self.library.items("game")[0]
        self.window.media.setCurrentRow(0)
        self.save_screenshot("07-game-management")
        self.assertFalse(self.window.art.geometry().intersects(self.window.details.geometry()),
                         f"art/details overlap: {self.window.art.geometry()} / {self.window.details.geometry()}")
        self.window.current_library_target = device_id

        def assign_device(dialog):
            for index in range(dialog.devices.count()):
                item = dialog.devices.item(index)
                if item.data(Qt.ItemDataRole.UserRole) == device_id:
                    item.setCheckState(Qt.CheckState.Checked)
            self.click_modal_button(dialog, "Save")

        self.act_in_dialog("Choose handhelds", assign_device, self.button("Choose devices").click)
        self.assertEqual([item["id"] for item in self.library.assigned(device_id)], [game["id"]])
        self.window.show_device(device_id)
        self.assertIn("1 items", self.window.category_cards["game"]["count"].text())
        self.assertEqual(self.window.collection_items.count(), 1)
        self.window.collection_items.setCurrentRow(0)
        self.button("Set featured item").click()
        self.assertEqual(self.library.featured_item(device_id, "game")["id"], game["id"])
        self.save_screenshot("14-featured-device-dashboard")

        self.window.go_to_sync()
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)
        self.act_in_dialog("Review and sync",
                           lambda dialog: (self.save_screenshot("12-sync-preview", dialog),
                                           self.click_modal_button(dialog, "Sync this handheld")),
                           self.button("Preview changes").click)
        self.settle()
        self.save_screenshot("13-sync-complete")
        self.assertTrue((self.card_root / "nes/Synthetic homebrew.nes").is_file())
        self.assertTrue((self.card_root / "nes/Synthetic homebrew.png").is_file())
        self.assertTrue((self.card_root / MANIFEST).is_file())
        self.assertIsNotNone(self.library.device(device_id)["last_sync_at"])
        self.assertEqual(self.warnings, [])

        other_device = self.library.create_device("Another household handheld")
        self.library.assign(other_device, game["id"])
        self.window.refresh()
        self.window.navigate("Shared Library")
        self.window.category.setCurrentIndex(self.window.category.findData("game"))
        self.window.media.setCurrentRow(0)

        def cancel_shared_removal(dialog):
            details = dialog.findChild(QPlainTextEdit).toPlainText()
            self.assertIn("Zoe's handheld", details)
            self.assertIn("Another household handheld", details)
            self.click_modal_button(dialog, "Cancel")
        self.act_in_dialog("Remove shared entertainment", cancel_shared_removal,
                           self.button("Remove from shared library").click)
        self.assertEqual(len(self.library.items("game")), 1)

        self.act_in_dialog("Remove shared entertainment",
                           lambda dialog: self.click_modal_button(dialog, "Remove from library"),
                           self.button("Remove from shared library").click)
        self.assertEqual(self.library.items("game"), [])
        self.assertTrue(source.is_file())

    def test_movie_music_and_tv_widgets_import_prepare_and_order_content(self):
        ffmpeg = shutil.which("ffmpeg")
        if not ffmpeg:
            self.skipTest("FFmpeg is needed for GUI media preparation")
        device_id = self.library.create_device("Media test handheld")
        self.window.refresh_devices()
        self.window.current_device_id = device_id
        self.window.show_device(device_id)
        self.window.navigate("Shared Library")
        processor = Processor(ffmpeg)
        raw_video = self.root / "Synthetic source.mkv"
        processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
                      "testsrc2=size=800x450:rate=15", "-f", "lavfi", "-i",
                      "sine=sample_rate=48000", "-t", "1", "-c:v", "ffv1",
                      "-c:a", "pcm_s16le", raw_video], 30)

        def artwork(path, color):
            image = QImage(48, 64, QImage.Format.Format_RGB32)
            image.fill(color)
            self.assertTrue(image.save(str(path)))

        def import_files(kind, paths):
            self.window.category.setCurrentIndex(self.window.category.findData(kind))
            with patch("kiddos_manager.ui.QFileDialog.getOpenFileNames",
                       return_value=([str(path) for path in paths], "")):
                self.button("Import files").click()
            self.settle()

        def choose_current_device():
            def select(dialog):
                for index in range(dialog.devices.count()):
                    item = dialog.devices.item(index)
                    if item.data(Qt.ItemDataRole.UserRole) == device_id:
                        item.setCheckState(Qt.CheckState.Checked)
                self.click_modal_button(dialog, "Save")
            self.act_in_dialog("Choose handhelds", select, self.button("Choose devices").click)

        movie_path = self.root / "Synthetic Movie.mkv"
        shutil.copyfile(raw_video, movie_path)
        artwork(movie_path.with_suffix(".png"), 0x00447799)
        import_files("movie", [movie_path])
        movie = self.library.items("movie")[0]
        self.assertEqual(movie["status"], "candidate")
        self.assertTrue(movie["artwork"])
        self.window.media.setCurrentRow(0)
        self.save_screenshot("08-movie-management")
        self.window.current_library_target = device_id
        choose_current_device()
        self.assertEqual(self.library.assigned(device_id)[0]["kind"], "movie")

        audio_path = self.root / "Synthetic Song.wav"
        processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
                      "sine=sample_rate=48000", "-t", "1", audio_path], 30)
        import_files("track", [audio_path])
        track = self.library.items("track")[0]
        self.assertEqual(track["status"], "candidate")
        self.assertEqual(self.window.new_container_button.text(), "Create playlist")
        self.act_in_dialog("New playlist",
                           lambda dialog: (dialog.findChild(QLineEdit).setText("Demo playlist"),
                                           self.click_modal_button(dialog, "OK")),
                           self.button("Create playlist").click)
        playlist = self.library.items("playlist")[0]
        self.assertEqual(self.window.category.currentData(), "playlist")
        self.assertEqual(self.window.current()["id"], playlist["id"])

        def add_track(dialog):
            dialog.available.setCurrentIndex(dialog.available.findData(track["id"]))
            self.click_modal_button(dialog, "Add")
            self.click_modal_button(dialog, "Save")
        self.act_in_dialog("Demo playlist", add_track, self.button("Edit order").click)
        self.assertEqual([row["id"] for row in self.library.members(playlist["id"])], [track["id"]])
        cover = self.root / "Playlist cover.png"
        artwork(cover, 0x007755AA)
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileName", return_value=(str(cover), "")):
            self.button("Replace artwork").click()
        self.assertTrue(self.library.item(playlist["id"])["artwork"])
        self.window.current_library_target = device_id
        choose_current_device()
        self.assertEqual(self.library.assigned(device_id)[-1]["kind"], "playlist")
        self.save_screenshot("09-music-playlist-management")

        episode_paths = []
        for number in (1, 2):
            path = self.root / f"Demo Show S01E{number:02d}.mkv"
            shutil.copyfile(raw_video, path)
            episode_paths.append(path)
        import_files("episode", episode_paths)
        episodes = self.library.items("episode")
        self.assertEqual(len(episodes), 2)
        self.assertTrue(all(row["status"] == "candidate" for row in episodes))
        self.assertEqual(self.window.new_container_button.text(), "Create season")

        answers = {"text": False, "number": False}
        deadline = monotonic() + 10

        def answer_season_dialogs():
            dialog = self.app.activeModalWidget()
            if dialog and dialog.windowTitle() == "New season":
                text = dialog.findChild(QLineEdit)
                if text is not None and not answers["text"]:
                    text.setText("Demo Show")
                    answers["text"] = True
                    self.click_modal_button(dialog, "OK")
                    QTimer.singleShot(0, answer_season_dialogs)
                    return
                number = dialog.findChild(QSpinBox)
                if number is not None and not answers["number"]:
                    number.setValue(1)
                    answers["number"] = True
                    self.click_modal_button(dialog, "OK")
                    return
            if monotonic() < deadline:
                QTimer.singleShot(10, answer_season_dialogs)

        QTimer.singleShot(0, answer_season_dialogs)
        self.button("Create season").click()
        self.assertEqual(answers, {"text": True, "number": True})
        season = self.library.items("season")[0]
        self.assertEqual(self.window.category.currentData(), "season")

        def add_episode_order(dialog):
            second = next(row for row in episodes if "E02" in row["title"])
            first = next(row for row in episodes if "E01" in row["title"])
            dialog.available.setCurrentIndex(dialog.available.findData(second["id"]))
            self.click_modal_button(dialog, "Add")
            dialog.available.setCurrentIndex(dialog.available.findData(first["id"]))
            self.click_modal_button(dialog, "Add")
            dialog.members.setCurrentRow(1)
            self.click_modal_button(dialog, "Move up")
            self.click_modal_button(dialog, "Save")
        self.act_in_dialog(season["title"], add_episode_order, self.button("Edit order").click)
        self.assertEqual([row["id"] for row in self.library.members(season["id"])],
                         [row["id"] for row in episodes])
        poster = self.root / "Show poster.png"
        artwork(poster, 0x00995544)
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileName", return_value=(str(poster), "")):
            self.button("Replace artwork").click()
        self.assertTrue(self.library.item(season["id"])["artwork"])
        self.window.current_library_target = device_id
        choose_current_device()
        self.assertEqual(self.library.assigned(device_id)[-1]["kind"], "season")
        self.save_screenshot("10-tv-season-management")
        self.assertEqual(self.warnings, [])

    def test_manual_selection_survives_refresh_and_clears_on_identity_or_device_change(self):
        first = self.library.create_device("Library only")
        second = self.library.create_device("Another handheld")
        self.window.show_device(first)
        self.window.go_to_sync()
        index = self.window.volume_picker.findData(self.volume.token)
        self.assertGreater(index, 0)
        self.window.volume_picker.setCurrentIndex(index)
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)

        for _ in range(4):
            self.window.refresh_volumes()
            self.settle()
            self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)

        changed = Volume(self.card_root, self.volume.token, "Synthetic GAMES", binding="new-binding")
        self.volumes[:] = [changed]
        self.window.refresh_volumes()
        self.settle()
        self.assertIsNone(self.window.volume_picker.currentData())

        self.volumes[:] = [self.volume]
        self.window.refresh_volumes()
        self.settle()
        self.window.volume_picker.setCurrentIndex(self.window.volume_picker.findData(self.volume.token))
        self.window.show_device(second)
        self.assertIsNone(self.window.volume_picker.currentData())

        self.volumes.clear()
        self.window.refresh_volumes()
        self.settle()
        self.assertIsNone(self.window.volume_picker.currentData())

    def test_duplicate_card_identity_is_visible_but_sync_stays_disabled(self):
        device_id = self.library.create_device("Duplicate protection")
        self.window.current_device_id = device_id
        self.window.sync.register(device_id, self.volume.token)
        other_root = self.root / "second-disposable-card-directory"
        other_root.mkdir()
        marker_path = self.card_root / CONTROL / "identity.json"
        duplicate_path = other_root / CONTROL / "identity.json"
        duplicate_path.parent.mkdir()
        duplicate_path.write_bytes(marker_path.read_bytes())
        second_volume = Volume(other_root, "second-widget-test-volume", "Another synthetic GAMES",
                               binding="another-binding")
        self.volumes.append(second_volume)
        self.window.show_device(device_id)
        self.window.refresh_volumes()
        self.settle()
        self.window.go_to_sync()
        self.assertIn("appears more than once", self.window.volume_status.text())
        self.assertEqual(self.window.volume_picker.count(), 3)
        self.assertFalse(self.button("Preview changes").isEnabled())

    def test_card_replacement_requires_confirmation_and_retains_card_history(self):
        device_id = self.library.create_device("Replacement handheld")
        old_identity = self.window.sync.register(device_id, self.volume.token)
        new_root = self.root / "replacement-card-directory"
        new_root.mkdir()
        replacement = Volume(new_root, "replacement-widget-volume", "Replacement GAMES",
                             binding="replacement-binding")
        self.volumes.append(replacement)
        self.window.show_device(device_id)
        self.settle()
        self.window.go_to_sync()
        self.window.volume_picker.setCurrentIndex(self.window.volume_picker.findData(replacement.token))
        self.assertTrue(self.button("Replace card").isEnabled())

        self.act_in_dialog("Replace this card",
                           lambda dialog: self.click_modal_button(dialog, "Replace card"),
                           self.button("Replace card").click)
        self.settle()
        card = self.library.rows("SELECT * FROM card WHERE device=?", (device_id,))[0]
        history = self.library.rows("SELECT * FROM card_history WHERE device=?", (device_id,))
        self.assertEqual(card["volume"], replacement.token)
        self.assertNotEqual(card["identity"], old_identity)
        self.assertEqual(history[0]["identity"], old_identity)
        self.assertEqual(self.window.sync.marker(replacement), card["identity"])
        self.assertEqual(self.window.sync.marker(self.volume), old_identity)

    def test_sync_cancel_button_keeps_recoverable_state_then_resume_completes(self):
        device_id = self.library.create_device("Cancel test handheld")
        self.window.sync.register(device_id, self.volume.token)
        source = self.root / "Cancellation fixture.nes"
        source.write_bytes(b"NES\x1a" + bytes(1020))
        item_id, _ = self.library.import_file("game", source)
        self.assertEqual(inspect_rom(self.library, item_id), "nes")
        image = QImage(48, 60, QImage.Format.Format_RGB32)
        image.fill(0x007755AA)
        art = self.root / "Cancellation artwork.png"
        self.assertTrue(image.save(str(art)))
        store_image(self.library, item_id, art)
        self.library.assign(device_id, item_id)
        self.window.show_device(device_id)
        self.settle()
        self.window.go_to_sync()
        plan = self.window.sync.preview(device_id, build_export(self.library, device_id), self.volume.token)
        original_stage = self.window.sync.stage

        def delayed_stage(*args):
            sleep(0.25)
            return original_stage(*args)
        self.window.sync.stage = delayed_stage
        cancelled = {"clicked": False}
        deadline = monotonic() + 10

        def cancel_at_staging():
            if self.window.busy and self.window.statusBar().currentMessage().startswith("Staging"):
                self.button("Cancel operation").click()
                cancelled["clicked"] = True
            elif monotonic() < deadline:
                QTimer.singleShot(2, cancel_at_staging)

        QTimer.singleShot(0, cancel_at_staging)
        self.act_in_dialog("Review and sync",
                           lambda dialog: self.click_modal_button(dialog, "Sync this handheld"),
                           lambda: self.window.confirm_sync(plan))
        self.assertTrue(cancelled["clicked"])
        pending = self.window.sync.pending(device_id)
        self.assertIsNotNone(pending)
        self.assertTrue(self.button("Review interrupted sync").isEnabled())
        self.assertFalse((self.card_root / "nes/Cancellation fixture.nes").exists())

        self.act_in_dialog("Continue sync",
                           lambda dialog: self.click_modal_button(dialog, "Continue"),
                           self.button("Review interrupted sync").click)
        self.settle()
        self.assertIsNone(self.window.sync.pending(device_id))
        self.assertTrue((self.card_root / "nes/Cancellation fixture.nes").is_file())

    def test_migrated_blue_reservation_can_finish_registration_in_qt(self):
        self.window.close()
        shutil.rmtree(self.root / "library")
        legacy_root = self.root / "library"
        legacy_root.mkdir()
        identity = str(uuid4())
        database = sqlite3.connect(legacy_root / "library.sqlite3")
        database.executescript("""
            CREATE TABLE item (id INTEGER PRIMARY KEY, kind TEXT NOT NULL, title TEXT NOT NULL,
                source TEXT, platform TEXT, artwork TEXT, artwork_name TEXT, prepared TEXT,
                fingerprint TEXT, output_hash TEXT, profile TEXT, status TEXT NOT NULL DEFAULT 'pending',
                detail TEXT NOT NULL DEFAULT '', group_name TEXT, number INTEGER, UNIQUE(kind,source));
            CREATE TABLE membership (container INTEGER NOT NULL REFERENCES item(id),
                member INTEGER NOT NULL REFERENCES item(id), position INTEGER NOT NULL,
                PRIMARY KEY(container,position));
            CREATE TABLE collection (device TEXT NOT NULL, item INTEGER NOT NULL REFERENCES item(id),
                PRIMARY KEY(device,item));
            CREATE TABLE card (device TEXT PRIMARY KEY, identity TEXT NOT NULL UNIQUE, volume TEXT,
                accepted_manifest TEXT NOT NULL DEFAULT '{}');
            CREATE TABLE activity (id INTEGER PRIMARY KEY, operation TEXT NOT NULL, message TEXT NOT NULL,
                time TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP);
            CREATE TABLE preference (key TEXT PRIMARY KEY, value TEXT NOT NULL);
        """)
        database.execute("INSERT INTO card(device,identity,volume,accepted_manifest) VALUES (?,?,?,'{}')",
                         ("Blue", identity, self.volume.token))
        database.execute("PRAGMA user_version=1")
        database.commit()
        database.close()
        (self.card_root / CONTROL).mkdir()

        self.library = Library(legacy_root)
        profile = next(row for row in self.library.devices() if row["name"] == "Blue")
        self.assertEqual(self.library.rows("SELECT identity FROM card WHERE device=?",
                                           (profile["id"],))[0]["identity"], identity)
        self.window = MainWindow(self.library, enumerate_volumes=lambda: list(self.volumes))
        self.window.show()
        self.addCleanup(self.window.close)
        self.settle()
        self.window.show_device(profile["id"])
        self.settle()
        self.window.go_to_sync()
        self.assertIn("Finish registering Blue", self.window.volume_status.text())
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)
        self.assertTrue(self.button("Finish registration").isEnabled())
        self.assertFalse(self.button("Preview changes").isEnabled())
        self.save_screenshot("15-blue-registration-retry")

        self.act_in_dialog("Register KiddOS card",
                           lambda dialog: (self.save_screenshot("16-blue-registration-confirmation", dialog),
                                           self.click_modal_button(dialog, "Finish setup")),
                           self.button("Finish registration").click)
        self.settle()
        marker = self.window.sync.marker(self.volume)
        self.assertEqual(marker, identity)
        self.assertEqual(self.library.rows("SELECT identity FROM card WHERE device=?",
                                           (profile["id"],))[0]["identity"], identity)

    def test_device_dashboard_scales_past_three_profiles(self):
        ids = [self.library.create_device(f"Collector handheld {index}") for index in range(1, 7)]
        self.window.refresh_devices()
        self.window.navigate("My Devices")
        self.assertEqual(len(self.library.devices()), 6)
        self.assertEqual(self.window.device_list_layout.count(), 7)  # six rows plus stretch
        cards = [widget for widget in self.window.device_list.findChildren(QFrame)
                 if widget.objectName() == "card"]
        self.assertEqual(sum(widget.isVisible() for widget in cards), 6,
                         f"cards={[(item.isHidden(), item.isVisible(), item.geometry()) for item in cards]}, "
                         f"scroll={self.window.device_scroll.isVisible()}, list={self.window.device_list.geometry()}, "
                         f"page={self.window.devices_page.isVisible()}")
        self.assertEqual(len(ids), 6)
        self.save_screenshot("11-devices-six-profiles")

    def test_profile_creation_rename_appearance_and_removal_are_reversible(self):
        self.window.navigate("My Devices")
        self.act_in_dialog("Add a KiddOS device",
                           lambda dialog: (dialog.name_edit.setText("Casey's handheld"),
                                           self.click_modal_button(dialog, "Save")),
                           self.button("Add device").click)
        profile = self.library.devices()[0]
        original_id = profile["id"]
        self.assertEqual(profile["name"], "Casey's handheld")
        self.assertIsNone(profile["last_sync_at"])
        self.assertEqual(self.library.assigned(original_id), [])

        def rename(dialog):
            dialog.name_edit.setText("Casey's travel handheld")
            dialog.accent_picker.setCurrentIndex(dialog.accent_picker.findData("#9065D6"))
            self.click_modal_button(dialog, "Save")
        self.act_in_dialog("Edit device", rename, self.button("Rename / appearance").click)
        updated = self.library.device(original_id)
        self.assertEqual(updated["name"], "Casey's travel handheld")
        self.assertEqual(updated["accent"], "#9065D6")
        self.assertEqual(updated["id"], original_id)

        self.act_in_dialog("Remove device",
                           lambda dialog: self.click_modal_button(dialog, "Remove device"),
                           self.button("Remove device").click)
        self.assertEqual(self.library.devices(), [])
        self.assertIsNotNone(self.library.device(original_id)["archived_at"])
        self.window.navigate("Settings")
        self.assertEqual(self.window.archived_devices.count(), 1)
        self.window.archived_devices.setCurrentRow(0)
        self.button("Restore selected device").click()
        self.assertEqual(self.library.devices()[0]["id"], original_id)


if __name__ == "__main__":
    unittest.main()
