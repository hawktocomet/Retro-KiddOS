from pathlib import Path
from tempfile import TemporaryDirectory
from time import monotonic, sleep
import unittest
from unittest.mock import patch

from PySide6.QtGui import QImage
from PySide6.QtWidgets import QApplication

from kiddos_manager.library import Library
from kiddos_manager.sync import Volume
from kiddos_manager.ui import MainWindow


class DesktopIntegration(unittest.TestCase):
    def test_import_collect_preview_and_apply_to_simulated_card(self):
        app = QApplication.instance() or QApplication([])
        with TemporaryDirectory() as temporary:
            root = Path(temporary)
            library = Library(root / "library")
            device_id = library.create_device("Blue")
            card = root / "card"
            card.mkdir()
            volume = Volume(card, "simulation", "GAMES")
            source = root / "Synthetic game.nes"
            source.write_bytes(b"NES\x1a" + bytes(160))
            cover = QImage(20, 30, QImage.Format.Format_RGB32)
            cover.fill(0x0084B3)
            self.assertTrue(cover.save(str(source.with_suffix(".png"))))
            window = MainWindow(library, enumerate_volumes=lambda: [volume])
            self.addCleanup(window.close)

            def settle():
                end = monotonic() + 10
                while monotonic() < end:
                    app.processEvents()
                    if not window.busy and not window.inventory_running:
                        return
                    sleep(0.01)
                self.fail("Desktop task timed out")

            with patch("kiddos_manager.ui.QMessageBox.warning") as warnings:
                window.import_batch([source], root)
                settle()
                item = library.items("game")[0]
                self.assertEqual(item["status"], "candidate")
                self.assertTrue(item["artwork"])
                library.assign(device_id, item["id"])
                window.sync.register(device_id, volume.token)
                window.show_device(device_id)
                window.tabs.setCurrentWidget(window.sync_page)
                window.refresh_volumes()
                settle()
                self.assertEqual(window.volume_picker.currentData(), volume.token)
                window.confirm = lambda *args: False
                window.preview_sync()
                settle()
                target = card / "nes" / source.name
                self.assertFalse(target.exists())
                window.confirm = lambda *args: True
                window.preview_sync()
                settle()
                self.assertEqual(target.read_bytes(), source.read_bytes())
                self.assertTrue(target.with_suffix(".png").is_file())
                self.assertFalse(window.sync.pending(device_id))
                warnings.assert_not_called()
            window.close()
