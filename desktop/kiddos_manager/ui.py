"""Qt Widgets application and asynchronous task bridge."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import sys

from PySide6.QtCore import QObject, QSettings, QLockFile, Qt, Signal, QTimer
from PySide6.QtGui import QPixmap
from PySide6.QtWidgets import (
    QApplication, QComboBox, QFileDialog, QHBoxLayout, QInputDialog, QLabel,
    QListWidget, QListWidgetItem, QMainWindow, QMessageBox, QPushButton,
    QTabWidget, QVBoxLayout, QWidget,
)

from .artwork import find_sidecar, store_image
from .library import Library
from .prepare import Processor

LABELS = {"game": "Games", "movie": "Movies", "track": "Music", "episode": "TV Shows"}


class MainWindow(QMainWindow):
    task_done = Signal(object)
    task_progress = Signal(str)

    def __init__(self, library, processor=None):
        super().__init__()
        self.library = library
        self.processor = processor or Processor()
        self.pool = ThreadPoolExecutor(max_workers=1)
        self.busy = False
        self.setWindowTitle("KiddOS Media Manager")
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
        self.media.currentItemChanged.connect(self.preview)
        self.art = QLabel()
        self.art.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.art.setFixedSize(280, 280)
        self.art.setStyleSheet("background: #e5eef9; border-radius: 12px; color: #193857;")
        self.details = QLabel()
        self.details.setWordWrap(True)
        left = QVBoxLayout()
        left.addWidget(self.category)
        left.addWidget(self.media)
        tools = QHBoxLayout()
        left.addLayout(tools)
        self.button(tools, "Import files", self.import_files)
        self.button(tools, "Import folder", self.import_folder)
        right = QVBoxLayout()
        right.addWidget(self.art, alignment=Qt.AlignmentFlag.AlignHCenter)
        right.addWidget(self.details)
        self.button(right, "Edit title", self.edit_title)
        self.button(right, "Replace artwork", self.replace_artwork)
        self.button(right, "Retry preparation", self.retry)
        self.storage = QLabel()
        right.addWidget(self.storage)
        right.addStretch()
        layout = QHBoxLayout(self.library_page)
        layout.addLayout(left, 2)
        layout.addLayout(right, 1)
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

    def handle(self, step):
        try:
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
        self.media.clear()
        for row in self.library.items(self.category.currentData()):
            item = QListWidgetItem(row["title"])
            item.setData(Qt.ItemDataRole.UserRole, row["id"])
            self.media.addItem(item)
            if current and current["id"] == row["id"]:
                self.media.setCurrentItem(item)
        self.activity_page.clear()
        for row in self.library.rows("SELECT * FROM activity ORDER BY id DESC LIMIT 500"):
            self.activity_page.addItem(f'{row["time"]}  {row["operation"]}  {row["message"]}')
        cached_bytes = sum(path.stat().st_size for path in self.library.cache.iterdir() if path.is_file())
        self.storage.setText(f"Prepared cache: {cached_bytes / 2**20:,.1f} MiB")
        self.preview()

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
        self.details.setText(f'{row["title"]}\n{row["status"].capitalize()}\n{row["detail"]}')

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
            self.refresh()

    def import_files(self):
        path, _ = QFileDialog.getOpenFileNames(self, "Import media", self.library.preference("source"))
        if path:
            self.import_batch(path, Path(path[0]).parent)

    def import_folder(self):
        path = QFileDialog.getExistingDirectory(self, "Import folder", self.library.preference("source"))
        if path:
            self.import_batch(path, Path(path))

    def import_batch(self, inputs, recent):
        kind = self.category.currentData()
        self.library.set_preference("source", str(recent))

        def work():
            paths = sorted(Path(inputs).rglob("*")) if isinstance(inputs, str) else map(Path, inputs)
            added = 0
            for path in paths:
                if not path.is_file() or path.suffix.lower() in {".png", ".jpg", ".jpeg", ".webp", ".nfo"}:
                    continue
                try:
                    item, created = self.library.import_file(kind, path)
                    if not created:
                        self.library.log("Import", f"Already in library: {path.name}")
                        continue
                    added += 1
                    image = find_sidecar(path)
                    if image:
                        try:
                            store_image(self.library, item, image)
                        except (OSError, ValueError) as error:
                            self.library.log("Artwork", f"{path.name}: {error}")
                    if kind != "game":
                        self.prepare_item(item)
                except (OSError, ValueError) as error:
                    self.library.log("Import", f"{path.name}: {error}")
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

    def submit(self, label, work):
        if self.busy:
            raise ValueError("Wait for the current operation to finish")
        self.busy = True
        self.statusBar().showMessage(f"{label} in progress")
        self.pool.submit(work).add_done_callback(lambda future: self.task_done.emit((label, future)))

    def finish(self, result):
        label, future = result
        self.busy = False
        try:
            future.result()
        except Exception as error:
            self.library.log(label, str(error))
            self.statusBar().showMessage(f"{label} paused or failed")
            QMessageBox.warning(self, label, str(error))
        else:
            self.statusBar().showMessage(f"{label} finished")
        self.refresh()

    def closeEvent(self, event):
        if self.busy:
            self.statusBar().showMessage("Wait for the current operation to finish")
            event.ignore()
        else:
            self.pool.shutdown()
            super().closeEvent(event)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--library", type=Path)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--ffmpeg", type=Path)
    args = parser.parse_args()
    app = QApplication([sys.argv[0]])
    settings = QSettings("KiddOS", "Media Manager")
    root = args.library or settings.value("library")
    if not root:
        root = QFileDialog.getExistingDirectory(None, "Choose the KiddOS library directory")
    if not root:
        return 0
    root = Path(root).resolve()
    root.mkdir(parents=True, exist_ok=True)
    lock = QLockFile(str(root / ".manager.lock"))
    if not lock.tryLock(0):
        QMessageBox.warning(None, "KiddOS Media Manager", "This library is already open.")
        return 1
    try:
        library = Library(root)
        if not args.smoke:
            settings.setValue("library", str(root))
        window = MainWindow(library, Processor(args.ffmpeg))
        window.show()
        if args.smoke:
            QTimer.singleShot(200, window.close)
        return app.exec()
    finally:
        lock.unlock()
