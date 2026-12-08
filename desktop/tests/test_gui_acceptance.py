"""Qt interaction acceptance on an explicitly supplied disposable exFAT mount."""
import os
from pathlib import Path
import re
import shutil
import sqlite3
import subprocess
from tempfile import TemporaryDirectory
from time import monotonic, sleep
from uuid import UUID, uuid4
import unittest
import wave
from unittest.mock import patch

from PySide6.QtCore import QTimer, Qt
from PySide6.QtGui import QImage
from PySide6.QtWidgets import QApplication, QDialogButtonBox, QPlainTextEdit, QPushButton

from kiddos_manager.artwork import store_image
from kiddos_manager.catalog import build_export, inspect_rom
from kiddos_manager.library import Library, digest
from kiddos_manager.prepare import Processor
from kiddos_manager.sync import CONTROL, MANIFEST, Volume
from kiddos_manager.ui import MainWindow


class QtGuiAcceptanceTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        root = os.environ.get("KIDDOS_EXFAT_TEST_ROOT")
        image = os.environ.get("KIDDOS_EXFAT_TEST_IMAGE")
        ffmpeg = os.environ.get("KIDDOS_TEST_FFMPEG")
        if not root or not image or not ffmpeg:
            raise unittest.SkipTest(
                "set the disposable exFAT mount/image and KIDDOS_TEST_FFMPEG for Qt acceptance"
            )
        if hasattr(os, "geteuid") and os.geteuid() == 0:
            raise unittest.SkipTest("run Qt exFAT acceptance as the normal desktop user")
        cls.mount_root = Path(root).resolve(strict=True)
        cls.image = Path(image).resolve(strict=True)
        cls.ffmpeg = Path(ffmpeg).resolve(strict=True)
        if not cls.image.is_file() or not os.path.ismount(cls.mount_root):
            raise unittest.SkipTest("provided exFAT test mount or backing file is unavailable")

        mounted = subprocess.run(
            ["findmnt", "--noheadings", "--raw", "--output", "SOURCE,FSTYPE",
             "--target", str(cls.mount_root)],
            check=True, capture_output=True, text=True, timeout=10,
        ).stdout.split()
        if len(mounted) != 2 or mounted[1].casefold() != "exfat" or not re.fullmatch(
                r"/dev/loop\d+", mounted[0]):
            raise unittest.SkipTest("GUI test root must be a disposable exFAT loop mount")
        back_file = subprocess.run(
            ["losetup", "--noheadings", "--raw", "--output", "BACK-FILE", mounted[0]],
            check=True, capture_output=True, text=True, timeout=10,
        ).stdout.strip()
        if Path(back_file).resolve(strict=True) != cls.image:
            raise unittest.SkipTest("exFAT loop device is not backed by the supplied test image")
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self):
        temporary = TemporaryDirectory(prefix="kiddos-gui-library-")
        self.addCleanup(temporary.cleanup)
        self.temporary = Path(temporary.name)
        self.card_root = self.mount_root / f"gui-acceptance-{uuid4().hex}"
        self.card_root.mkdir()
        self.addCleanup(shutil.rmtree, self.card_root, True)
        self.library = Library(self.temporary / "isolated-library")
        self.blue_id = self.library.create_device("Blue")
        self.purple_id = self.library.create_device("Purple")
        self.volume = Volume(
            self.card_root, f"gui-exfat-{uuid4().hex}", "Disposable GAMES",
            os.statvfs(self.card_root).f_frsize,
        )
        self.volumes = [self.volume]
        self.enumerations = 0

        def enumerate_volumes():
            self.enumerations += 1
            return list(self.volumes)

        self.window = MainWindow(
            self.library, processor=Processor(self.ffmpeg), enumerate_volumes=enumerate_volumes
        )
        self.window.show()
        self.warnings = []
        self.warning_patch = patch(
            "kiddos_manager.ui.QMessageBox.warning",
            side_effect=lambda *args: self.warnings.append(args),
        )
        self.warning_patch.start()
        self.addCleanup(self.warning_patch.stop)
        self.addCleanup(self.window.close)
        self.settle()

    def tearDown(self):
        self.window.volume_timer.stop()
        self.window.volume_pool.shutdown(wait=True)
        self.app.processEvents()

    def settle(self, timeout=30):
        deadline = monotonic() + timeout
        while monotonic() < deadline:
            self.app.processEvents()
            if not self.window.busy and not self.window.inventory_running:
                self.app.processEvents()
                return
            sleep(0.005)
        self.fail("Qt workflow did not settle")

    def pump(self, duration):
        deadline = monotonic() + duration
        while monotonic() < deadline:
            self.app.processEvents()
            sleep(0.005)

    def button(self, label):
        matches = [button for button in self.window.findChildren(QPushButton)
                   if button.text() == label]
        self.assertEqual(len(matches), 1, f"expected one {label!r} button")
        return matches[0]

    def interact_with_modal(self, title, action):
        deadline = monotonic() + 15
        result = {"done": False, "error": None}
        self.modal_result = result

        def attempt():
            dialog = self.app.activeModalWidget()
            if dialog is not None and dialog.windowTitle() == title:
                try:
                    action(dialog)
                    result["done"] = True
                except Exception as error:  # propagate assertions after the modal returns
                    result["error"] = error
                    dialog.reject()
                return
            if monotonic() < deadline:
                QTimer.singleShot(10, attempt)

        QTimer.singleShot(0, attempt)

    def click_and_confirm(self, label, title, button_text):
        self.interact_with_modal(title, lambda dialog: self.click_dialog_button(dialog, button_text))
        self.button(label).click()
        self.settle()
        self.assert_modal_interaction()

    def assert_modal_interaction(self):
        self.assertTrue(self.modal_result["done"], "expected Qt modal dialog did not open")
        if self.modal_result["error"]:
            raise self.modal_result["error"]

    def click_dialog_button(self, dialog, label):
        buttons = [button for button in dialog.findChildren(QPushButton)
                   if button.text() == label]
        self.assertEqual(len(buttons), 1, f"expected one modal {label!r} button")
        buttons[0].click()

    def select_sync_page(self):
        self.window.show_device(self.blue_id)
        self.window.go_to_sync()
        self.window.refresh_volumes()
        self.settle()

    def select_media_kind(self, kind):
        self.window.tabs.setCurrentWidget(self.window.library_page)
        self.window.category.setCurrentIndex(self.window.category.findData(kind))

    def make_wave(self, path):
        with wave.open(str(path), "wb") as stream:
            stream.setnchannels(1)
            stream.setsampwidth(2)
            stream.setframerate(22050)
            stream.writeframes(b"\x00\x00\x18\x00\x30\x00\x18\x00" * 2756)

    def test_gui_registration_media_collection_sync_and_reconnection(self):
        self.select_sync_page()
        self.assertEqual(self.window.volume_picker.currentData(), None)
        self.window.volume_picker.setCurrentIndex(self.window.volume_picker.findData(self.volume.token))
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)

        # Exercise the actual polling timer while the selected unregistered
        # volume remains continuously present with the same stable identity.
        self.window.volume_timer.setInterval(30)
        before = self.enumerations
        self.pump(0.3)
        self.settle()
        self.assertGreaterEqual(self.enumerations - before, 2)
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)
        self.window.volume_timer.setInterval(3500)

        # A changed volume token must clear a manual selection.
        changed = Volume(self.card_root, self.volume.token + "-changed", "Disposable GAMES",
                         self.volume.cluster)
        self.volumes[:] = [changed]
        self.window.refresh_volumes()
        self.settle()
        self.assertIsNone(self.window.volume_picker.currentData())
        self.volumes[:] = [self.volume]
        self.window.refresh_volumes()
        self.settle()
        self.window.volume_picker.setCurrentIndex(self.window.volume_picker.findData(self.volume.token))

        # Reproduce the owner's interrupted registration: local UUID reserved,
        # empty card control directory, and failed first marker publication.
        with patch("kiddos_manager.sync.write_json", side_effect=OSError("injected publication failure")):
            self.click_and_confirm("Register card", "Register KiddOS card", "Register")
        self.assertEqual(len(self.warnings), 1)
        self.warnings.clear()
        self.assertEqual(list((self.card_root / CONTROL).iterdir()), [])
        self.assertEqual(self.library.rows("SELECT volume,accepted_manifest FROM card WHERE device=?",
                                           (self.blue_id,))[0]["volume"], self.volume.token)

        # The pending reservation stays bound to the same GAMES volume and the
        # retry remains available across refreshes and device-picker changes.
        self.window.refresh_volumes()
        self.settle()
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)
        self.assertIn("Finish registering Blue", self.window.volume_status.text())
        self.window.show_device(self.purple_id)
        self.window.go_to_sync()
        self.settle()
        self.assertIsNone(self.window.volume_picker.currentData())
        self.window.show_device(self.blue_id)
        self.window.go_to_sync()
        self.settle()
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)
        self.click_and_confirm("Finish registration", "Register KiddOS card", "Finish setup")
        self.assertEqual(self.window.volume_status.text(), "Recognized Blue")
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)
        self.assertEqual(self.warnings, [])

        # Import and prepare a track through the GUI, build a playlist through
        # the ordered-members dialog, assign it to Blue, and inspect the
        # collection screen before synchronizing it.
        track = self.temporary / "Synthetic acceptance track.wav"
        self.make_wave(track)
        sidecar = track.with_suffix(".png")
        from PySide6.QtGui import QImage
        art = QImage(32, 40, QImage.Format.Format_RGB32)
        art.fill(0x0084B3)
        self.assertTrue(art.save(str(sidecar)))
        self.select_media_kind("track")
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileNames",
                   return_value=([str(track)], "Audio (*.wav)")):
            self.button("Import files").click()
        self.settle()
        imported = self.library.items("track")
        self.assertEqual(len(imported), 1)
        self.assertEqual(imported[0]["status"], "candidate")
        self.assertTrue(imported[0]["prepared"])
        self.assertTrue(imported[0]["artwork"])

        self.select_media_kind("playlist")
        with patch("kiddos_manager.ui.QInputDialog.getText",
                   return_value=("Synthetic Acceptance Mix", True)):
            self.button("Create playlist").click()
        self.assertEqual(self.window.media.count(), 1)
        self.window.media.setCurrentRow(0)

        def add_track_and_save(dialog):
            dialog.available.setCurrentIndex(0)
            self.click_dialog_button(dialog, "Add")
            save = dialog.findChild(QDialogButtonBox).button(QDialogButtonBox.StandardButton.Save)
            self.assertIsNotNone(save)
            save.click()

        self.interact_with_modal("Synthetic Acceptance Mix", add_track_and_save)
        self.button("Edit order").click()
        self.assert_modal_interaction()
        self.app.processEvents()
        playlist = next(row for row in self.library.items("playlist")
                        if row["title"] == "Synthetic Acceptance Mix")
        self.assertEqual([row["id"] for row in self.library.members(playlist["id"])],
                         [imported[0]["id"]])

        cover = self.temporary / "Playlist cover.png"
        self.assertTrue(art.save(str(cover)))
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileName",
                   return_value=(str(cover), "Images (*.png)")):
            self.button("Replace artwork").click()
        def assign_to_blue(dialog):
            for index in range(dialog.devices.count()):
                entry = dialog.devices.item(index)
                if entry.data(Qt.ItemDataRole.UserRole) == self.blue_id:
                    entry.setCheckState(Qt.CheckState.Checked)
            self.click_dialog_button(dialog, "Save")

        self.window.current_library_target = self.blue_id
        self.interact_with_modal("Choose handhelds", assign_to_blue)
        self.button("Choose devices").click()
        self.settle()
        self.assert_modal_interaction()
        self.assertEqual([row["id"] for row in self.library.assigned(self.blue_id)], [playlist["id"]])

        self.window.show_device(self.blue_id)
        self.assertEqual(self.window.collection_items.count(), 1)
        self.window.collection_items.setCurrentRow(0)
        collection_id = self.window.collection_items.currentItem().data(Qt.ItemDataRole.UserRole)
        self.window.refresh()
        self.assertEqual(self.window.collection_items.currentItem().data(Qt.ItemDataRole.UserRole),
                         collection_id)
        activity_id = self.window.activity_page.item(0).data(Qt.ItemDataRole.UserRole)
        self.window.activity_page.setCurrentRow(0)
        self.window.refresh()
        self.assertEqual(self.window.activity_page.currentItem().data(Qt.ItemDataRole.UserRole), activity_id)

        self.select_sync_page()
        self.click_and_confirm("Preview changes", "Review and sync", "Sync this handheld")
        self.assertFalse(self.window.busy)
        installed = self.card_root / "music/Synthetic Acceptance Mix/0001 - Synthetic acceptance track.m4a"
        self.assertTrue(installed.is_file())
        self.assertTrue((installed.parent / "cover.png").is_file())
        self.assertTrue((self.card_root / CONTROL / "manifest.json").is_file())
        self.assertFalse(self.window.sync.pending(self.blue_id))

        # Removal clears the selected row; reinsertion of the same registered
        # identity is recognized, while a changed marker clears it again.
        identity_path = self.card_root / CONTROL / "identity.json"
        original_marker = identity_path.read_bytes()
        self.volumes.clear()
        self.window.refresh_volumes()
        self.settle()
        self.assertIsNone(self.window.volume_picker.currentData())
        self.assertIn("disconnected", self.window.volume_status.text())
        self.volumes.append(self.volume)
        self.window.refresh_volumes()
        self.settle()
        self.assertEqual(self.window.volume_status.text(), "Recognized Blue")
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)

        identity_path.write_text('{"uuid":"00000000-0000-4000-8000-000000000001","version":1}')
        self.window.refresh_volumes()
        self.settle()
        self.assertIsNone(self.window.volume_picker.currentData())
        self.assertIn("disconnected", self.window.volume_status.text())
        identity_path.write_bytes(original_marker)
        self.window.refresh_volumes()
        self.settle()
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)

    def test_dynamic_device_four_category_sync_incremental_and_preservation_on_exfat(self):
        preserved = {
            ".kiddos/kiddos-ui": b"synthetic runtime UI",
            ".kiddos/retropixel-server": b"synthetic runtime service",
            ".kiddos-ui-assets/assets.json": b'{"fixture":"runtime assets"}',
            "nes/Existing.srm": b"synthetic saved game",
            "storage/.config/kiddos/slots.conf": b"nes/Synthetic Homebrew.nes\n",
            "storage/.config/kiddos/experience.conf": b"sound=on\nbrightness=5\n",
            "unrelated.txt": b"user-owned file",
        }
        for relative, content in preserved.items():
            path = self.card_root / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(content)

        self.window.navigate("Overview")
        self.assertTrue(self.window.detected_banner.isVisible())

        def create_and_register(dialog):
            dialog.name_edit.setText("Mira's handheld")
            dialog.accent_picker.setCurrentIndex(dialog.accent_picker.findData("#D86A57"))
            self.assertEqual(dialog.volume_picker.currentData(), self.volume.token)
            self.click_dialog_button(dialog, "Save")

        self.interact_with_modal("Add a KiddOS device", create_and_register)
        self.window.detected_button.click()
        self.settle()
        self.assert_modal_interaction()
        profile = next(row for row in self.library.devices() if row["name"] == "Mira's handheld")
        device_id = profile["id"]
        UUID(device_id)
        card = self.library.rows("SELECT * FROM card WHERE device=?", (device_id,))[0]
        self.assertEqual(card["volume"], self.volume.token)
        self.assertEqual(self.window.sync.marker(self.volume), card["identity"])

        source_dir = self.temporary / "four-category-sources"
        source_dir.mkdir()
        processor = Processor(self.ffmpeg)

        def artwork(item_id, name, color):
            path = source_dir / f"{name}.png"
            image = QImage(40, 52, QImage.Format.Format_RGB32)
            image.fill(color)
            self.assertTrue(image.save(str(path)))
            store_image(self.library, item_id, path, "Synthetic exFAT acceptance artwork")

        game_source = source_dir / "Synthetic Homebrew.nes"
        game_source.write_bytes(b"NES\x1a" + bytes(2044))
        game_id, _ = self.library.import_file("game", game_source)
        self.assertEqual(inspect_rom(self.library, game_id), "nes")
        artwork(game_id, "game", 0x003B82B8)

        raw_video = source_dir / "Synthetic source.mkv"
        processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i",
                      "testsrc2=size=640x360:rate=15", "-f", "lavfi", "-i",
                      "sine=sample_rate=48000", "-t", "1", "-c:v", "ffv1",
                      "-c:a", "pcm_s16le", raw_video], 30)
        movie_source = source_dir / "Synthetic Feature.mkv"
        shutil.copyfile(raw_video, movie_source)
        movie_id, _ = self.library.import_file("movie", movie_source)
        processor.prepare(self.library, movie_id)
        artwork(movie_id, "movie", 0x00447799)

        episode_source = source_dir / "Synthetic Show S01E01.mkv"
        shutil.copyfile(raw_video, episode_source)
        episode_id, _ = self.library.import_file("episode", episode_source)
        processor.prepare(self.library, episode_id)
        season_id = self.library.container("season", "Synthetic Season One", [episode_id],
                                           "Synthetic Show", 1)
        artwork(season_id, "show", 0x00995544)

        track_source = source_dir / "Synthetic Acceptance Track.wav"
        self.make_wave(track_source)
        track_id, _ = self.library.import_file("track", track_source)
        processor.prepare(self.library, track_id)
        playlist_id = self.library.container("playlist", "Synthetic Acceptance Mix", [track_id])
        artwork(playlist_id, "playlist", 0x007755AA)

        for item_id in (game_id, movie_id, season_id, playlist_id):
            self.library.assign(device_id, item_id)
        self.window.refresh()
        self.window.show_device(device_id)
        self.window.go_to_sync()
        self.window.refresh_volumes()
        self.settle()
        self.assertEqual(self.window.volume_status.text(), "Recognized Mira's handheld")
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)
        self.assertEqual({row["kind"] for row in self.library.assigned(device_id)},
                         {"game", "movie", "season", "playlist"})

        expected = build_export(self.library, device_id)
        self.assertEqual({name.split("/", 1)[0] for name in expected},
                         {"nes", "movies", "tvshows", "music"})
        self.click_and_confirm("Preview changes", "Review and sync", "Sync this handheld")
        self.assertFalse(self.window.sync.pending(device_id))
        self.assertTrue((self.card_root / MANIFEST).is_file())
        for relative, entry in expected.items():
            installed = self.card_root / relative
            self.assertTrue(installed.is_file(), relative)
            self.assertEqual(digest(installed), entry.checksum, relative)
        for relative, content in preserved.items():
            self.assertEqual((self.card_root / relative).read_bytes(), content, relative)

        game_row = self.library.item(game_id)
        game_path = next(name for name in expected if name.endswith(".nes"))
        self.library.assign(device_id, game_id, enabled=False)
        self.window.refresh()
        self.window.go_to_sync()
        self.window.refresh_volumes()
        self.settle()

        def confirm_incremental_removal(dialog):
            details = dialog.findChild(QPlainTextEdit).toPlainText()
            self.assertIn("Will be removed from this handheld (1)", details)
            self.assertIn("Synthetic Homebrew", details)
            self.click_dialog_button(dialog, "Sync this handheld")

        self.interact_with_modal("Review and sync", confirm_incremental_removal)
        self.button("Preview changes").click()
        self.settle()
        self.assert_modal_interaction()
        self.assertFalse((self.card_root / game_path).exists())
        self.assertTrue(Path(game_row["source"]).is_file())
        self.assertEqual(len(self.library.items("game")), 1)
        for relative, content in preserved.items():
            self.assertEqual((self.card_root / relative).read_bytes(), content, relative)
        self.assertTrue((self.card_root / "movies/Synthetic Feature.mp4").is_file())
        self.assertTrue((self.card_root / "music/Synthetic Acceptance Mix/0001 - Synthetic Acceptance Track.m4a").is_file())
        self.assertTrue(any((self.card_root / "tvshows/Synthetic Show/Season 01").glob("*.mp4")))
        self.assertEqual(self.warnings, [])

    def test_migrated_blue_reservation_recovers_on_exfat(self):
        self.window.close()
        self.window.volume_pool.shutdown(wait=True)
        self.app.processEvents()

        legacy_root = self.temporary / "migrated-blue-library"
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
        self.blue_id = profile["id"]
        UUID(self.blue_id)
        card = self.library.rows("SELECT * FROM card WHERE device=?", (self.blue_id,))[0]
        self.assertEqual(card["identity"], identity)
        self.assertEqual(card["accepted_manifest"], "{}")
        self.assertEqual(len(list(legacy_root.glob("library.sqlite3.pre-v2-*.bak"))), 1)
        self.assertEqual(list((self.card_root / CONTROL).iterdir()), [])

        self.window = MainWindow(self.library, processor=Processor(self.ffmpeg),
                                 enumerate_volumes=lambda: list(self.volumes))
        self.window.show()
        self.addCleanup(self.window.close)
        self.settle()
        self.window.show_device(self.blue_id)
        self.window.go_to_sync()
        self.settle()
        self.assertIn("Finish registering Blue", self.window.volume_status.text())
        self.assertEqual(self.window.volume_picker.currentData(), self.volume.token)
        self.assertFalse(self.button("Preview changes").isEnabled())

        self.click_and_confirm("Finish registration", "Register KiddOS card", "Finish setup")
        self.assertEqual(self.window.volume_status.text(), "Recognized Blue")
        self.assertEqual(self.window.sync.marker(self.volume), identity)
        self.assertEqual(self.library.rows("SELECT identity FROM card WHERE device=?",
                                           (self.blue_id,))[0]["identity"], identity)
        self.assertTrue((self.card_root / CONTROL / "identity.json").is_file())
        self.assertEqual(self.warnings, [])


if __name__ == "__main__":
    unittest.main()
