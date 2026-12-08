"""Qt interaction acceptance on an explicitly supplied disposable exFAT mount."""
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from time import monotonic, sleep
from uuid import uuid4
import unittest
import wave
from unittest.mock import patch

from PySide6.QtCore import QTimer, Qt
from PySide6.QtWidgets import QApplication, QDialogButtonBox, QPushButton

from kiddos_manager.library import Library
from kiddos_manager.prepare import Processor
from kiddos_manager.sync import CONTROL, Volume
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


if __name__ == "__main__":
    unittest.main()
