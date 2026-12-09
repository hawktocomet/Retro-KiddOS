"""Opt-in live Qt acceptance for KiddOS game artwork providers.

Run only with disposable synthetic ROM placeholders and an isolated library:
KIDDOS_LIVE_GAME_ARTWORK=1 KIDDOS_SKYSCRAPER=/path/to/Skyscraper ...
"""
from pathlib import Path
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import json
import os
import shutil
import unittest
import zipfile
from unittest.mock import patch

from PySide6.QtCore import QTimer, Qt
from PySide6.QtGui import QImage
from PySide6.QtWidgets import QApplication, QDialog, QDialogButtonBox, QPushButton

from kiddos_manager.artwork_providers import ArtworkProviders
from kiddos_manager.library import Library, digest
from kiddos_manager.prepare import Processor
from kiddos_manager.sync import Volume
from kiddos_manager.ui import MainWindow


class NoCredentials:
    """Prevent live acceptance from consulting any user keyring entry."""
    def get(self, _key):
        return None


@unittest.skipUnless(os.environ.get("KIDDOS_LIVE_GAME_ARTWORK") == "1",
                     "set KIDDOS_LIVE_GAME_ARTWORK=1 to run live online artwork acceptance")
class LiveGameArtworkQtAcceptance(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.app = QApplication.instance() or QApplication([])

    def setUp(self):
        self.temporary = TemporaryDirectory(prefix="kiddos-live-game-artwork-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.library = Library(self.root / "library")
        self.device = self.library.create_device("Artwork acceptance handheld")
        self.card = self.root / "disposable-card"
        self.card.mkdir()
        self.volume = Volume(self.card, "artwork-live-test", "Synthetic GAMES")
        self.window = MainWindow(self.library, Processor(shutil.which("ffmpeg")),
                                 enumerate_volumes=lambda: [self.volume])
        self.window.artwork_providers = ArtworkProviders(
            credential_store=NoCredentials(),
            skyscraper_executable=os.environ.get("KIDDOS_SKYSCRAPER"))
        self.window.show()
        self.window.volume_timer.stop()
        self.app.processEvents()
        self.window.navigate("Shared Library")
        self.window.category.setCurrentIndex(self.window.category.findData("game"))
        self.addCleanup(self.window.close)
        self.results = []

    def tearDown(self):
        self.window.pool.shutdown(wait=True)
        self.window.volume_pool.shutdown(wait=True)
        self.app.processEvents()

    def settle(self, timeout=70):
        deadline = monotonic() + timeout
        while monotonic() < deadline:
            self.app.processEvents()
            dialog = self.app.activeModalWidget()
            if isinstance(dialog, QDialog) and dialog.windowTitle() == "Find artwork":
                # Fail closed if an online source returns no candidates; never
                # hang a physical-acceptance run on a modal network error.
                self.fail(f"Live artwork search needs review: {dialog.status.text()}")
            if not self.window.busy and not getattr(self.window, "inventory_running", False):
                self.app.processEvents()
                return
            sleep(0.005)
        self.fail("Qt artwork import did not finish")

    def select_item(self, item_id):
        for index in range(self.window.media.count()):
            entry = self.window.media.item(index)
            if entry.data(Qt.ItemDataRole.UserRole) == item_id:
                self.window.media.setCurrentRow(index)
                return
        self.fail(f"Imported game {item_id} is missing from the library view")

    def assign_item(self, item_id):
        self.select_item(item_id)

        def accept_assignment():
            dialog = self.app.activeModalWidget()
            if not isinstance(dialog, QDialog) or dialog.windowTitle() != "Choose handhelds":
                QTimer.singleShot(10, accept_assignment)
                return
            dialog.devices.item(0).setCheckState(Qt.CheckState.Checked)
            dialog.findChild(QDialogButtonBox).button(
                QDialogButtonBox.StandardButton.Save).click()

        QTimer.singleShot(0, accept_assignment)
        self.window.assign_button.click()
        self.assertIn(item_id, [row["id"] for row in self.library.assigned(self.device)])

    def import_game(self, path):
        before = digest(path)
        with patch("kiddos_manager.ui.QFileDialog.getOpenFileNames",
                   return_value=([str(path)], "")):
            self.window.import_files_button.click()
        self.settle()
        item = next(row for row in self.library.items("game") if row["source"] == str(path))
        if path.suffix.casefold() == ".zip":
            self.select_item(item["id"])
            with patch("kiddos_manager.ui.QInputDialog.getItem", return_value=("arcade", True)):
                self.window.review_game_button.click()
            self.settle()
            item = self.library.item(item["id"])
        self.assertTrue(item["artwork"], f"No art stored for {path.name}")
        self.assertTrue((self.library.art / item["artwork"]).is_file())
        image = QImage(str(self.library.art / item["artwork"]))
        self.assertFalse(image.isNull(), f"Qt could not decode artwork for {path.name}")
        self.assertEqual(digest(path), before, f"source media changed: {path.name}")
        self.assign_item(item["id"])
        self.results.append({
            "source_name": path.name,
            "platform": item["platform"],
            "title": item["title"],
            "provider": item["artwork_name"],
            "qt_image_decoded": True,
            "assigned_to_test_device": True,
            "source_unchanged": True,
        })
        return item

    @staticmethod
    def cartridge_header(platform):
        """Make minimal fictional platform headers; no copyrighted ROM bytes."""
        if platform == "nes":
            return b"NES\x1a" + bytes(1020)
        if platform in {"gb", "gbc"}:
            header = bytearray(0x150)
            header[0x104:0x114] = bytes.fromhex("CEED6666CC0D000B03730083000C000D")
            if platform == "gbc":
                header[0x143] = 0x80
            header[0x14D] = (-sum(header[0x134:0x14D]) - 25) & 255
            return bytes(header)
        if platform == "gba":
            header = bytearray(0xC0)
            header[4:20] = bytes.fromhex("24FFAE51699AA2213D84820A84E409AD")
            header[0xB2] = 0x96
            header[0xBD] = (-sum(header[0xA0:0xBD]) - 0x19) & 255
            return bytes(header)
        if platform == "genesis":
            header = bytearray(0x200)
            header[0x100:0x104] = b"SEGA"
            return bytes(header)
        if platform in {"ngp", "ngpc"}:
            header = bytearray(0x40)
            header[:16] = b"COPYRIGHT BY SNK"
            header[0x23] = 0x10 if platform == "ngpc" else 0
            return bytes(header)
        return b"Synthetic SNES source placeholder\n"

    def test_live_import_identify_select_persist_assign_for_all_kiddos_systems(self):
        source = self.root / "synthetic-roms"
        source.mkdir()
        consoles = [
            ("gb", "Kirby's Dream Land (USA, Europe).gb"),
            ("gbc", "Legend of Zelda, The - Link's Awakening DX (USA, Europe) (SGB Enhanced) (GB Compatible).gbc"),
            ("gba", "Metroid Fusion (USA).gba"),
            ("nes", "Super Mario Bros. (World).nes"),
            ("snes", "Super Metroid (Japan, USA) (En,Ja).sfc"),
            ("genesis", "Sonic The Hedgehog (USA, Europe).md"),
            ("ngp", "Samurai Shodown! - Pocket Fighting Series (Japan, Europe) (En,Ja).ngp"),
            ("ngpc", "Sonic The Hedgehog - Pocket Adventure (World).ngc"),
        ]
        imported = {}
        for platform, filename in consoles:
            path = source / filename
            path.write_bytes(self.cartridge_header(platform))
            item = self.import_game(path)
            self.assertEqual(item["platform"], platform)
            self.assertEqual(item["artwork_name"], "Libretro thumbnails")
            imported[platform] = item["id"]

        arcade_names = (
            "bublbobl", "twinbee", "tmnt", "sailormn",
        )
        for shortname in arcade_names:
            path = source / f"{shortname}.zip"
            with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_STORED) as archive:
                archive.writestr(f"{shortname}.bin", b"KiddOS synthetic arcade set placeholder\n")
            item = self.import_game(path)
            self.assertEqual(item["platform"], "arcade")
            self.assertEqual(item["artwork_name"], "ArcadeDB")
            imported[shortname] = item["id"]

        bubble = self.library.item(imported["bublbobl"])
        self.assertIn("Bubble Bobble", bubble["title"])
        self.assertEqual(len(imported), 12)
        self.assertEqual(len(self.library.assigned(self.device)), 12)

        self.select_item(bubble["id"])
        screenshot_dir = Path(os.environ.get("KIDDOS_GAME_ARTWORK_EVIDENCE_DIR",
                                            self.root / "screenshots"))
        screenshot_dir.mkdir(parents=True, exist_ok=True)
        self.assertTrue(self.window.grab().save(str(screenshot_dir / "live-bubble-bobble-arcade.png")))

        # Exercise the optional Skyscraper CLI through the real item search UI.
        gba = self.library.item(imported["gba"])
        self.select_item(gba["id"])
        dialog_response = {"submitted": False}

        def submit_search():
            dialog = self.app.activeModalWidget()
            if isinstance(dialog, QDialog) and dialog.windowTitle() == "Find artwork":
                dialog.search_edit.setText("Metroid Fusion")
                dialog_response["submitted"] = True
                button = next(button for button in dialog.findChildren(QPushButton)
                              if button.text() == "Search artwork")
                button.click()
                return
            QTimer.singleShot(10, submit_search)

        QTimer.singleShot(0, submit_search)
        self.window.search_artwork_button.click()
        self.settle()
        self.assertTrue(dialog_response["submitted"])
        gba = self.library.item(gba["id"])
        self.assertEqual(gba["artwork_name"], "Skyscraper · thegamesdb")
        self.assertIn(gba["id"], [row["id"] for row in self.library.assigned(self.device)])
        self.results.append({"source_name": consoles[2][1], "platform": "gba",
                             "title": gba["title"], "provider": gba["artwork_name"],
                             "qt_image_decoded": not QImage(str(self.library.art / gba["artwork"])).isNull(),
                             "assigned_to_test_device": True,
                             "source_unchanged": True,
                             "search_mode": "manual title through Qt dialog"})

        report_path = screenshot_dir / "live-game-artwork-results.json"
        report_path.write_text(json.dumps(self.results, indent=2), encoding="utf-8")
        self.assertTrue(self.window.grab().save(str(screenshot_dir / "live-games-library-nine-systems.png")))
