"""Qt Widgets application and asynchronous task bridge."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import sys
from tempfile import TemporaryDirectory

from PySide6.QtCore import QSettings, QLockFile, QSize, Qt, QSignalBlocker, Signal, QTimer
from PySide6.QtGui import QIcon, QPixmap
from PySide6.QtWidgets import (
    QApplication, QComboBox, QDialog, QDialogButtonBox, QFileDialog, QHBoxLayout, QInputDialog, QLabel,
    QListWidget, QListWidgetItem, QMainWindow, QMessageBox, QPushButton,
    QPlainTextEdit, QTabWidget, QVBoxLayout, QWidget,
)

from .artwork import find_sidecar, store_image
from .catalog import build_export, episode_number, inspect_rom
from .library import DEVICES, PLATFORMS, Library
from .metadata import MoviePosters, boxart_url, local_title
from .prepare import Processor
from .sync import SyncEngine
from .volumes import host_volumes, safe_remove, validate_library_root

LABELS = {"game": "Games", "movie": "Movies", "playlist": "Music · Playlists",
          "track": "Music · Tracks", "season": "TV Shows · Seasons", "episode": "TV Shows · Episodes"}
_KEEP_VOLUME_SELECTION = object()


class MainWindow(QMainWindow):
    task_done = Signal(object)
    task_progress = Signal(str)
    volume_done = Signal(object)

    def __init__(self, library, processor=None, enumerate_volumes=host_volumes):
        super().__init__()
        self.library = library
        self.processor = processor or Processor()
        self.posters = MoviePosters()
        self.pool = ThreadPoolExecutor(max_workers=1)
        self.volume_pool = ThreadPoolExecutor(max_workers=1)
        self.inventory_running = False
        self.volume_done.connect(self.update_volumes)
        self.busy = False
        self.setWindowTitle("KiddOS Media Manager")
        self.menuBar().addAction("About", self.about)
        self.resize(1040, 690)
        self.tabs = QTabWidget()
        self.setCentralWidget(self.tabs)
        self.library_page = QWidget()
        self.collection_page = QWidget()
        self.sync_page = QWidget()
        self.activity_page = QListWidget()
        for page, name in ((self.library_page, "Media Library"),
                           (self.collection_page, "Device Collections"),
                           (self.sync_page, "SD Card Sync"), (self.activity_page, "Activity")):
            self.tabs.addTab(page, name)
        self.category = QComboBox()
        for kind, label in LABELS.items():
            self.category.addItem(label, kind)
        self.category.currentIndexChanged.connect(self.refresh)
        self.media = QListWidget()
        self.media.setIconSize(QSize(48, 48))
        self.media.currentItemChanged.connect(self.preview)
        self.art = QLabel()
        self.art.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.art.setFixedSize(280, 280)
        self.art.setStyleSheet("background: #e5eef9; border-radius: 12px; color: #193857;")
        self.details = QLabel()
        self.details.setTextFormat(Qt.TextFormat.PlainText)
        self.details.setWordWrap(True)
        left = QVBoxLayout()
        left.addWidget(self.category)
        left.addWidget(self.media)
        tools = QHBoxLayout()
        left.addLayout(tools)
        self.button(tools, "Import files", self.import_files)
        self.button(tools, "Import folder", self.import_folder)
        self.button(tools, "New playlist / season", self.new_container)
        self.button(tools, "Edit order", self.edit_members)
        right = QVBoxLayout()
        right.addWidget(self.art, alignment=Qt.AlignmentFlag.AlignHCenter)
        right.addWidget(self.details)
        self.button(right, "Edit title", self.edit_title)
        self.button(right, "Replace artwork", self.replace_artwork)
        if self.posters.token:
            self.button(right, "Look up artwork", self.lookup_artwork)
        self.button(right, "Retry preparation", self.retry)
        self.button(right, "Review game platform", self.review_game)
        self.button(right, "Add to device collection", self.assign)
        self.storage = QLabel()
        right.addWidget(self.storage)
        right.addStretch()
        layout = QHBoxLayout(self.library_page)
        layout.addLayout(left, 2)
        layout.addLayout(right, 1)
        collection = QVBoxLayout(self.collection_page)
        self.device = QComboBox()
        self.device.addItems(DEVICES)
        self._collection_device = self.device.currentText()
        self.device.currentTextChanged.connect(self.refresh_collection)
        collection.addWidget(self.device)
        self.collection_items = QListWidget()
        collection.addWidget(self.collection_items)
        self.button(collection, "Remove from collection", self.unassign)
        self.sync = SyncEngine(library, enumerate_volumes, progress=self.task_progress.emit)
        self.build_sync_page()
        self.setStyleSheet("""
            QMainWindow,QWidget {font-size: 14px;}
            QMainWindow {background: #f4f8fd;}
            QPushButton {padding: 8px 12px;}
            QTabBar::tab {padding: 10px 16px;}
            QListWidget {border: 1px solid #ccd9e9; border-radius: 8px; padding: 5px;}
            QListWidget::item {padding: 6px;}
        """)
        self.task_done.connect(self.finish)
        self.task_progress.connect(self.statusBar().showMessage)
        self.library.execute("""UPDATE item SET status='error',detail='Preparation interrupted. Retry this item.'
                                WHERE status='working'""")
        self.refresh()

    def button(self, layout, label, step):
        control = QPushButton(label)
        control.clicked.connect(lambda: self.handle(step))
        layout.addWidget(control)
        return control

    def about(self):
        QMessageBox.about(self, "KiddOS Media Manager",
                          "KiddOS Media Manager · Christmas 2026\n\n"
                          "Optional poster lookup by TMDB. This product uses the TMDB API "
                          "but is not endorsed or certified by TMDB.")

    def handle(self, step):
        try:
            if self.busy:
                raise ValueError("Wait for the current operation to finish")
            step()
        except (ValueError, OSError, RuntimeError) as error:
            QMessageBox.warning(self, "KiddOS Media Manager", str(error))

    def current(self):
        selected = self.media.currentItem()
        return self.library.item(selected.data(Qt.ItemDataRole.UserRole)) if selected else None

    def refresh(self):
        if not hasattr(self, "media"):
            return
        current = self.current()
        activity_selected = self.activity_page.currentItem()
        activity_selected_id = (activity_selected.data(Qt.ItemDataRole.UserRole)
                                if activity_selected else None)
        activity_top = self.activity_page.itemAt(1, 1)
        activity_top_id = activity_top.data(Qt.ItemDataRole.UserRole) if activity_top else None
        activity_scroll = self.activity_page.verticalScrollBar().value()
        self.media.clear()
        for row in self.library.items(self.category.currentData()):
            item = QListWidgetItem(row["title"])
            if row["artwork"]:
                item.setIcon(QIcon(str(self.library.art / row["artwork"])))
            item.setData(Qt.ItemDataRole.UserRole, row["id"])
            self.media.addItem(item)
            if current and current["id"] == row["id"]:
                self.media.setCurrentItem(item)
        self.activity_page.clear()
        for row in self.library.rows("SELECT * FROM activity ORDER BY id DESC LIMIT 500"):
            item = QListWidgetItem(f'{row["time"]}  {row["operation"]}  {row["message"]}')
            item.setData(Qt.ItemDataRole.UserRole, row["id"])
            self.activity_page.addItem(item)
            if row["id"] == activity_selected_id:
                self.activity_page.setCurrentItem(item)
        restored_activity_position = False
        if activity_top_id is not None:
            top = next((self.activity_page.item(index)
                        for index in range(self.activity_page.count())
                        if self.activity_page.item(index).data(Qt.ItemDataRole.UserRole) == activity_top_id), None)
            if top is not None:
                self.activity_page.scrollToItem(top, QListWidget.ScrollHint.PositionAtTop)
                restored_activity_position = True
        if not restored_activity_position:
            self.activity_page.verticalScrollBar().setValue(activity_scroll)
        cached_bytes = sum(path.stat().st_size for path in self.library.cache.iterdir() if path.is_file())
        self.storage.setText(f"Prepared cache: {cached_bytes / 2**20:,.1f} MiB")
        self.refresh_collection()
        self.preview()

    def refresh_collection(self):
        current_device = self.device.currentText()
        selected = self.collection_items.currentItem()
        selected_id = (selected.data(Qt.ItemDataRole.UserRole)
                       if selected and current_device == self._collection_device else None)
        self._collection_device = current_device
        self.collection_items.clear()
        for row in self.library.assigned(current_device):
            item = QListWidgetItem(f'{row["title"]}  ·  {row["kind"].capitalize()}')
            item.setData(Qt.ItemDataRole.UserRole, row["id"])
            self.collection_items.addItem(item)
            if row["id"] == selected_id:
                self.collection_items.setCurrentItem(item)

    def assign(self):
        row = self.current()
        if not row:
            return
        device, ok = QInputDialog.getItem(self, "Device collection", "Device", DEVICES, editable=False)
        if ok:
            self.library.assign(device, row["id"])
            self.device.setCurrentText(device)
            self.refresh_collection()

    def unassign(self):
        item = self.collection_items.currentItem()
        if item:
            self.library.assign(self.device.currentText(), item.data(Qt.ItemDataRole.UserRole), False)
            self.refresh_collection()

    def build_sync_page(self):
        layout = QVBoxLayout(self.sync_page)
        self.sync_device = QComboBox()
        self.sync_device.addItems(DEVICES)
        self.sync_device.currentTextChanged.connect(self.sync_device_changed)
        layout.addWidget(self.sync_device)
        self.volume_picker = QComboBox()
        layout.addWidget(self.volume_picker)
        self.volume_status = QLabel("Insert the card and select its device.")
        self.volume_status.setTextFormat(Qt.TextFormat.PlainText)
        self.volume_status.setWordWrap(True)
        layout.addWidget(self.volume_status)
        self.button(layout, "Refresh cards", self.refresh_volumes)
        self.button(layout, "Register selected card", self.register_card)
        self.button(layout, "Preview synchronization", self.preview_sync)
        self.button(layout, "Review pending transfer", self.resume_sync)
        self.button(layout, "Discard unpublished staging", self.discard_sync)
        if sys.platform == "linux":
            self.button(layout, "Safely remove card", self.safe_remove_card)
            safe_text = "After verification, use Safely remove card or your desktop's Eject action."
        else:
            safe_text = ("After synchronization finishes, use Windows Safely Remove Hardware. "
                         "Wait for Windows to confirm removal before unplugging the card.")
        safe = QLabel(safe_text)
        safe.setWordWrap(True)
        layout.addWidget(safe)
        layout.addStretch()
        self.inventory = []
        self.inventory_error = None
        self.volume_timer = QTimer(self)
        self.volume_timer.setInterval(3500)
        self.volume_timer.timeout.connect(self.refresh_volumes)
        self.volume_timer.start()
        self.tabs.currentChanged.connect(self.refresh_volumes)

    def refresh_volumes(self, *_):
        if self.tabs.currentWidget() != self.sync_page or self.inventory_running or self.busy:
            return
        self.inventory_running = True

        def scan():
            result = []
            for volume in self.sync.candidates():
                try:
                    marker = self.sync.marker(volume)
                except (OSError, ValueError):
                    marker = "unreadable"
                result.append((volume, marker))
            return result

        self.volume_pool.submit(scan).add_done_callback(self.volume_done.emit)

    def update_volumes(self, future):
        previous = self.selected_volume_snapshot()
        self.inventory_running = False
        try:
            self.inventory = future.result()
            self.inventory_error = None
        except Exception as error:
            self.inventory = []
            self.inventory_error = str(error)
        self.render_volumes(previous=previous)

    def selected_volume_snapshot(self):
        token = self.volume_picker.currentData()
        if not token:
            return None
        matches = [(volume, marker) for volume, marker in self.inventory if volume.token == token]
        if len(matches) != 1:
            return None
        volume, marker = matches[0]
        return volume.token, volume.binding, marker

    def sync_device_changed(self, *_):
        # A volume explicitly chosen for another handheld must be selected again.
        self.render_volumes(previous=None)

    def render_volumes(self, *_, previous=_KEEP_VOLUME_SELECTION):
        device = self.sync_device.currentText()
        registered = self.library.rows("SELECT * FROM card WHERE device=?", (device,))
        if previous is _KEEP_VOLUME_SELECTION:
            previous = self.selected_volume_snapshot()
        blocker = QSignalBlocker(self.volume_picker)
        self.volume_picker.clear()
        self.volume_picker.addItem("Select a GAMES volume", None)
        recognized = []
        for volume, marker in self.inventory:
            text = volume.label
            if marker == "unreadable":
                text += " · unreadable identity"
            elif marker:
                text += " · registered"
            self.volume_picker.addItem(text, volume.token)
            if registered and marker == registered[0]["identity"]:
                recognized.append(volume.token)
        selected_token = None
        if self.inventory_error:
            status = "Storage inventory failed. Check the card reader and try Refresh cards."
        elif registered:
            card = registered[0]
            device_token = card["volume"]
            if recognized == [device_token]:
                status = f"Recognized {device}"
                selected_token = device_token
            elif (card["accepted_manifest"] == "{}" and not self.sync.pending(device)
                  and sum(volume.token == device_token and marker is None
                          for volume, marker in self.inventory) == 1):
                status = f"Registration pending for {device}. Retry on this reserved GAMES volume."
                selected_token = device_token
            else:
                status = f"{device} card unavailable or identity ambiguous."
        else:
            status = f"No card registered for {device}."

        if selected_token is None and previous is not None and not registered and not self.inventory_error:
            token, binding, marker = previous
            matches = [(volume, current_marker) for volume, current_marker in self.inventory
                       if volume.token == token]
            if (len(matches) == 1 and matches[0][0].binding == binding
                    and matches[0][1] == marker):
                selected_token = token

        if selected_token:
            index = self.volume_picker.findData(selected_token)
            if index > 0:
                self.volume_picker.setCurrentIndex(index)
        del blocker
        self.volume_status.setText(status)

    def destination(self):
        token = self.volume_picker.currentData()
        if not token:
            raise ValueError("Select the intended GAMES volume")
        return self.sync_device.currentText(), token

    def confirm(self, title, details, action):
        dialog = QDialog(self)
        dialog.setWindowTitle(title)
        dialog.resize(720, 540)
        layout = QVBoxLayout(dialog)
        content = QPlainTextEdit(details)
        content.setReadOnly(True)
        layout.addWidget(content)
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Cancel)
        allow = buttons.addButton(action, QDialogButtonBox.ButtonRole.AcceptRole)
        allow.clicked.connect(dialog.accept)
        buttons.rejected.connect(dialog.reject)
        layout.addWidget(buttons)
        return dialog.exec()

    def register_card(self):
        device, token = self.destination()
        if self.confirm("Register card", f"Register the selected GAMES volume for {device}?\n"
                        "Confirm that this is the intended handheld card.", "Register"):
            self.submit("Card registration", lambda: self.sync.register(device, token),
                        lambda _: self.refresh_volumes())

    def preview_sync(self):
        device, token = self.destination()

        def preview():
            self.sync.resolve(device, token)
            return self.sync.preview(device, build_export(self.library, device), token)

        self.submit("Sync preview", preview, self.confirm_sync)

    def confirm_sync(self, plan):
        lines = [f"Device: {plan.device}",
                 f"Required staging space: {plan.required:,} bytes",
                 f"Available space: {plan.available:,} bytes",
                 "Media preparation uses a candidate handheld profile. Physical validation is pending."]
        for label, paths in (("Add / replace", plan.additions), ("Remove", plan.removals),
                             ("Unchanged", plan.unchanged)):
            lines.extend(["", f"{label} ({len(paths)})", *paths])
        if plan.required > plan.available or not plan.changes:
            lines.insert(3, "Insufficient space." if plan.required > plan.available else "No transfer needed.")
            self.confirm("Synchronization preview", "\n".join(lines), "Close")
        elif self.confirm("Confirm synchronization", "\n".join(lines), "Apply changes"):
            self.submit("Synchronization", lambda: self.sync.apply(plan), self.sync_finished)

    def resume_sync(self):
        device, token = self.destination()
        pending = self.sync.pending(device)
        if not pending:
            raise ValueError("No interrupted transfer for this device")
        lines = [f"Resume the previously confirmed transfer for {device}?", ""]
        for name, change in sorted(pending["changes"].items()):
            lines.append(f'{"Apply" if change["new"] else "Remove"}  {name}')
        if self.confirm("Pending transfer", "\n".join(lines), "Resume verification and transfer"):
            completed = None if pending.get("discard") else self.sync_finished
            self.submit("Sync recovery", lambda: self.sync.resume(device, token), completed)

    def discard_sync(self):
        device, token = self.destination()
        if self.confirm("Discard staging", f"Discard this pending transfer for {device} if publishing "
                        "has not started? Only temporary staging files will be cleared.", "Discard staging"):
            self.submit("Discard staging", lambda: self.sync.discard_staging(device, token))

    def safe_remove_card(self):
        _, token = self.destination()
        volume = self.sync.find_volume(token, self.sync.candidates())
        if self.confirm("Safely remove card", f"Flush and safely remove {volume.label}?\n"
                        "Other mounted partitions on the same drive will also be unmounted.", "Eject card"):
            self.submit("Safe removal", lambda: safe_remove(volume))

    def sync_finished(self, _):
        message = ("Installation verified. Safely remove the card before unplugging it."
                   if sys.platform == "linux" else
                   "Installation verified. Use Windows Safely Remove Hardware.")
        self.library.log("Synchronization", message)
        self.statusBar().showMessage(message)
        self.refresh()

    def preview(self, *_):
        row = self.current()
        self.art.setText("No artwork")
        self.details.clear()
        if not row:
            return
        if row["artwork"]:
            image = QPixmap(str(self.library.art / row["artwork"]))
            if not image.isNull():
                self.art.setPixmap(image.scaled(self.art.size(), Qt.AspectRatioMode.KeepAspectRatio,
                                                Qt.TransformationMode.SmoothTransformation))
        detail = f'{row["title"]}\n{row["status"].capitalize()}\n{row["detail"]}'
        if row["artwork_name"]:
            detail += f'\nArtwork: {row["artwork_name"]}'
        if row["kind"] in ("playlist", "season"):
            detail += f'\n{len(self.library.members(row["id"]))} items'
        self.details.setText(detail.rstrip())

    def edit_title(self):
        row = self.current()
        if not row:
            return
        title, ok = QInputDialog.getText(self, "Edit title", "Title", text=row["title"])
        if ok and title.strip():
            self.library.execute("UPDATE item SET title=? WHERE id=?", (title.strip(), row["id"]))
            self.refresh()

    def replace_artwork(self):
        row = self.current()
        if not row:
            return
        path, _ = QFileDialog.getOpenFileName(self, "Replace artwork", "", "Images (*.png *.jpg *.jpeg *.webp)")
        if path:
            store_image(self.library, row["id"], path)
            self.share_show_artwork(row["id"])
            self.refresh()

    def share_show_artwork(self, item):
        row = self.library.item(item)
        if row["kind"] == "season":
            self.library.execute("""UPDATE item SET artwork=?,artwork_name=?
                                    WHERE kind='season' AND group_name=?""",
                                 (row["artwork"], row["artwork_name"], row["group_name"]))

    def fill_poster(self, item, title=None, requested=False):
        try:
            if self.posters.fill(self.library, item, title):
                self.share_show_artwork(item)
                self.library.log("Artwork", "TMDB exact title/year match")
            elif requested:
                raise ValueError("No unique missing poster matched. Choose local artwork.")
        except (OSError, ValueError, TypeError) as error:
            if requested:
                raise
            self.library.log("Artwork", str(error))

    def lookup_artwork(self):
        row = self.current()
        if not row or row["kind"] not in ("movie", "season"):
            raise ValueError("TMDB poster lookup is available for movies and shows")
        title, ok = QInputDialog.getText(self, "TMDB poster lookup", "Public title and year",
                                         text=row["group_name"] or row["title"])
        if ok:
            self.submit("Artwork", lambda: self.fill_poster(row["id"], title, requested=True))

    def import_files(self):
        if self.category.currentData() in {"playlist", "season"}:
            raise ValueError("Select Tracks or Episodes to import individual files")
        path, _ = QFileDialog.getOpenFileNames(self, "Import media", self.library.preference("source"))
        if path:
            self.import_batch(path, Path(path[0]).parent)

    def import_folder(self):
        path = QFileDialog.getExistingDirectory(self, "Import folder", self.library.preference("source"))
        if path:
            kind = self.category.currentData()
            container = self.make_container(kind, Path(path).name) if kind in {"playlist", "season"} else None
            if kind not in {"playlist", "season"} or container:
                self.import_batch(path, Path(path), container)

    def import_batch(self, inputs, recent, container=None):
        selected = self.category.currentData()
        kind = {"season": "episode", "playlist": "track"}.get(selected, selected)
        self.library.set_preference("source", str(recent))

        def work():
            paths = sorted(Path(inputs).rglob("*")) if isinstance(inputs, str) else map(Path, inputs)
            added = 0
            members = []
            for path in paths:
                if (not path.is_file() or path.is_symlink()
                    or path.suffix.lower() in {".png", ".jpg", ".jpeg", ".webp", ".nfo"}):
                    continue
                try:
                    item, created = self.library.import_file(kind, path)
                    members.append(item)
                    if not created:
                        self.library.log("Import", f"Already in library: {path.name}")
                        continue
                    added += 1
                    try:
                        title = local_title(path)
                        if title:
                            self.library.execute("UPDATE item SET title=? WHERE id=?", (title, item))
                    except (OSError, ValueError) as error:
                        self.library.log("Metadata", f"{path.name}: {error}")
                    image = find_sidecar(path)
                    if image:
                        try:
                            store_image(self.library, item, image)
                        except (OSError, ValueError) as error:
                            self.library.log("Artwork", f"{path.name}: {error}")
                    if kind == "game":
                        platform = inspect_rom(self.library, item)
                        self.processor.public_art.fill(self.library, item, boxart_url(platform, path.stem),
                                                       "Libretro thumbnails")
                    else:
                        self.prepare_item(item)
                        if kind == "movie":
                            self.fill_poster(item)
                except (OSError, ValueError) as error:
                    self.library.log("Import", f"{path.name}: {error}")
            if container:
                if kind == "episode":
                    members.sort(key=lambda item: episode_number(self.library.item(item)["title"]) or 1000)
                self.library.set_members(container, members)
                for name in ("poster.jpg", "poster.png", "cover.jpg", "cover.png"):
                    image = recent / name
                    if image.is_file():
                        store_image(self.library, container, image)
                        self.share_show_artwork(container)
                        break
                else:
                    self.fill_poster(container)
            self.library.log("Import", f"{added} items added")

        self.submit("Import", work)

    def prepare_item(self, item_id):
        row = self.library.item(item_id)
        self.task_progress.emit(f'Preparing {row["title"]}')
        try:
            self.processor.prepare(self.library, item_id)
        except (OSError, ValueError, KeyError) as error:
            self.library.log("Preparation failed", f'{row["title"]}: {error}')
        else:
            self.library.log("Preparation verified", self.library.item(item_id)["detail"])

    def retry(self):
        row = self.current()
        if row and row["kind"] in {"movie", "track", "episode"}:
            self.submit("Preparation", lambda: self.prepare_item(row["id"]))

    def review_game(self):
        row = self.current()
        if not row or row["kind"] != "game":
            return
        platform, ok = QInputDialog.getItem(self, "Review game platform", "Platform",
                                            tuple(PLATFORMS), editable=False)
        if ok:
            self.submit("ROM review", lambda: inspect_rom(self.library, row["id"], platform))

    def make_container(self, kind, default=""):
        if kind == "playlist":
            title, ok = QInputDialog.getText(self, "New playlist", "Name", text=default)
            return self.library.container(kind, title, []) if ok else None
        if kind != "season":
            raise ValueError("Select Music · Playlists or TV Shows · Seasons")
        show, ok = QInputDialog.getText(self, "New season", "Show")
        if not ok or not show.strip():
            return None
        number, ok = QInputDialog.getInt(self, "New season", "Season number", 1, 0, 99)
        if not ok:
            return None
        show = show.strip()
        prior = next((row for row in self.library.items("season") if row["group_name"] == show), None)
        item = self.library.container(kind, f"{show} Season {number:02d}", [], show, number)
        if prior:
            self.library.execute("UPDATE item SET artwork=?,artwork_name=? WHERE id=?",
                                 (prior["artwork"], prior["artwork_name"], item))
        return item

    def new_container(self):
        if self.make_container(self.category.currentData()):
            self.refresh()

    def edit_members(self):
        row = self.current()
        if not row or row["kind"] not in {"playlist", "season"}:
            return
        from .order_dialog import OrderDialog
        dialog = OrderDialog(self.library, row, self)
        if dialog.exec():
            self.library.set_members(row["id"], dialog.member_ids())
            self.refresh()

    def submit(self, label, work, completed=None):
        if self.busy:
            raise ValueError("Wait for the current operation to finish")
        self.busy = True
        self.statusBar().showMessage(f"{label} in progress")
        self.pool.submit(work).add_done_callback(lambda future: self.task_done.emit((label, future, completed)))

    def finish(self, result):
        label, future, completed = result
        self.busy = False
        try:
            value = future.result()
        except Exception as error:
            self.library.log(label, str(error))
            self.statusBar().showMessage(f"{label} paused or failed")
            QMessageBox.warning(self, label, str(error))
        else:
            self.statusBar().showMessage(f"{label} finished")
        self.refresh()
        if not future.exception() and completed:
            self.handle(lambda: completed(value))

    def closeEvent(self, event):
        if self.busy:
            self.statusBar().showMessage("Wait for the current operation to finish")
            event.ignore()
        else:
            self.pool.shutdown()
            self.volume_timer.stop()
            self.volume_pool.shutdown(wait=False)
            super().closeEvent(event)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--library", type=Path)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--verify-package", action="store_true")
    parser.add_argument("--ffmpeg", type=Path)
    args = parser.parse_args()
    if args.verify_package and (not args.smoke or not args.library or args.library.exists()):
        return 2
    app = QApplication([sys.argv[0]])
    settings = QSettings("KiddOS", "Media Manager")
    root = args.library or settings.value("library")
    if not root:
        root = QFileDialog.getExistingDirectory(None, "Choose the KiddOS library directory")
    if not root:
        return 0
    root = Path(root).resolve()
    try:
        validate_library_root(root)
        root.mkdir(parents=True, exist_ok=True)
    except (ValueError, OSError) as error:
        QMessageBox.warning(None, "KiddOS Media Manager", str(error))
        return 1
    lock = QLockFile(str(root / ".manager.lock"))
    if not lock.tryLock(0):
        QMessageBox.warning(None, "KiddOS Media Manager", "This library is already open.")
        return 1
    try:
        library = Library(root)
        if not args.smoke:
            settings.setValue("library", str(root))
        processor = Processor(args.ffmpeg)
        if args.verify_package:
            try:
                with TemporaryDirectory(prefix="KiddOS package ") as temporary:
                    fixture = Path(temporary) / "Synthetic package audio.wav"
                    processor.run("ffmpeg", ["-v", "error", "-f", "lavfi", "-i", "sine=sample_rate=48000",
                                             "-t", "0.25", fixture], 30)
                    item, _ = library.import_file("track", fixture)
                    processor.prepare(library, item)
                    if library.item(item)["status"] != "candidate":
                        raise ValueError("Bundled preparation did not validate")
            except (ValueError, OSError, KeyError) as error:
                library.log("Package smoke failed", str(error))
                return 1
        window = MainWindow(library, processor)
        window.show()
        if args.smoke:
            QTimer.singleShot(200, window.close)
        return app.exec()
    finally:
        lock.unlock()
