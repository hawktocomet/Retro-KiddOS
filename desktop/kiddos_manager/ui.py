"""Qt Widgets application and asynchronous task bridge."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import argparse
import re
import sys
from tempfile import TemporaryDirectory
from threading import Event

from PySide6.QtCore import (QSettings, QLockFile, QStandardPaths, QSize, Qt,
                            QSignalBlocker, Signal, QTimer, QObject, QRunnable,
                            QThreadPool)
from PySide6.QtGui import QIcon, QPainter, QPixmap
from PySide6.QtSvg import QSvgRenderer
from PySide6.QtWidgets import (
    QApplication, QCheckBox, QComboBox, QDialog, QDialogButtonBox, QFileDialog, QFormLayout, QFrame,
    QGridLayout, QHBoxLayout, QInputDialog, QLabel, QLineEdit, QListWidget, QListWidgetItem,
    QMainWindow, QMessageBox, QPushButton, QPlainTextEdit, QProgressBar, QScrollArea,
    QStackedWidget, QSpinBox, QVBoxLayout, QWidget,
)

from .artwork import find_sidecar, store_image
from .artwork_providers import (ArtworkMatch, ArtworkProviders, media_title_year,
                                game_search_title, ProviderConnectionStatus,
                                test_screenscraper_connection)
from .credentials import CredentialStore
from .catalog import build_export, episode_number, inspect_rom
from .errors import OperationCancelled
from .library import ASSIGNABLE, PLATFORMS, Library
from .metadata import infer_season_details, local_title, normalize
from .prepare import Processor
from .sync import SyncEngine
from .volumes import host_volumes, safe_remove, validate_library_root

LABELS = {"game": "Games", "movie": "Movies", "playlist": "Music · Playlists",
          "track": "Music · Tracks", "season": "TV Shows · Seasons", "episode": "TV Shows · Episodes"}
CATEGORY_KIND = {"Games": "game", "Movies": "movie", "Music": "playlist", "TV Shows": "season"}
ACCENTS = [("Ocean", "#4685E8"), ("Violet", "#9065D6"), ("Meadow", "#32936F"),
           ("Coral", "#D86A57"), ("Sunshine", "#D49A32"), ("Graphite", "#526170")]
_KEEP_VOLUME_SELECTION = object()


class _ConnectionTestSignals(QObject):
    finished = Signal(object)


class _ConnectionTestWorker(QRunnable):
    def __init__(self, tester, credentials):
        super().__init__()
        self.tester = tester
        self.credentials = credentials
        self.signals = _ConnectionTestSignals()

    def run(self):
        try:
            result = self.tester(self.credentials)
            if not isinstance(result, ProviderConnectionStatus):
                result = ProviderConnectionStatus(False,
                    "KiddOS could not complete the ScreenScraper connection test.")
        except Exception:
            # Never surface arbitrary network-library exceptions: they may
            # contain the authentication query string.
            result = ProviderConnectionStatus(False,
                "KiddOS could not complete the ScreenScraper connection test. Try again later.")
        self.signals.finished.emit(result)


class DeviceProfileDialog(QDialog):
    def __init__(self, parent=None, *, name="", accent=None, volume=None, volumes=(), title="Add a KiddOS device"):
        super().__init__(parent)
        self.setWindowTitle(title)
        self.setMinimumWidth(390)
        layout = QVBoxLayout(self)
        heading = QLabel("Give this handheld a name you will recognize.")
        heading.setWordWrap(True)
        layout.addWidget(heading)
        form = QFormLayout()
        self.name_edit = QLineEdit(name)
        self.name_edit.setMaxLength(32)
        self.name_edit.setPlaceholderText("For example, Alex's handheld")
        form.addRow("Device name", self.name_edit)
        self.accent_picker = QComboBox()
        self.accent_picker.addItem("No accent", None)
        for label, color in ACCENTS:
            self.accent_picker.addItem(label, color)
        if accent:
            index = self.accent_picker.findData(accent.upper())
            if index < 0:
                self.accent_picker.addItem("Custom accent", accent.upper())
                index = self.accent_picker.count() - 1
            self.accent_picker.setCurrentIndex(index)
        form.addRow("Appearance", self.accent_picker)
        self.volume_picker = QComboBox()
        self.volume_picker.addItem("Register a card later", None)
        for candidate in volumes:
            text = candidate.label
            if candidate.token == volume:
                text += " · selected"
            self.volume_picker.addItem(text, candidate.token)
        if volume:
            index = self.volume_picker.findData(volume)
            if index >= 0:
                self.volume_picker.setCurrentIndex(index)
        form.addRow("SD card", self.volume_picker)
        layout.addLayout(form)
        self.error = QLabel()
        self.error.setObjectName("inlineError")
        layout.addWidget(self.error)
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Cancel |
                                   QDialogButtonBox.StandardButton.Save)
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def values(self):
        return self.name_edit.text(), self.accent_picker.currentData(), self.volume_picker.currentData()


class DeviceAssignmentDialog(QDialog):
    def __init__(self, library, item_id, parent=None, preferred=None):
        super().__init__(parent)
        self.setWindowTitle("Choose handhelds")
        self.setMinimumWidth(360)
        self.library = library
        layout = QVBoxLayout(self)
        layout.addWidget(QLabel("Select the handhelds that should include this entertainment."))
        self.devices = QListWidget()
        assigned = {row["id"] for row in library.rows("SELECT device AS id FROM collection WHERE item=?", (item_id,))}
        for profile in library.devices():
            entry = QListWidgetItem(profile["name"])
            entry.setData(Qt.ItemDataRole.UserRole, profile["id"])
            entry.setFlags(entry.flags() | Qt.ItemFlag.ItemIsUserCheckable)
            entry.setCheckState(Qt.CheckState.Checked if profile["id"] in assigned else Qt.CheckState.Unchecked)
            if preferred == profile["id"] and profile["id"] not in assigned:
                entry.setCheckState(Qt.CheckState.Checked)
            self.devices.addItem(entry)
        layout.addWidget(self.devices)
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Cancel |
                                   QDialogButtonBox.StandardButton.Save)
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def selected_devices(self):
        return [self.devices.item(index).data(Qt.ItemDataRole.UserRole)
                for index in range(self.devices.count())
                if self.devices.item(index).checkState() == Qt.CheckState.Checked]


class ArtworkMatchDialog(QDialog):
    """Reusable search, candidate review and selection dialog for artwork."""
    def __init__(self, matches, parent=None, *, source_title="", query="", status=""):
        super().__init__(parent)
        self.setWindowTitle("Find artwork")
        self.setMinimumSize(680, 500)
        self.matches = matches
        self.action = {"action": "cancel"}
        layout = QVBoxLayout(self)
        intro_text = (f'Artwork for “{source_title}”. Review the results and choose a match.'
                      if source_title else "Review the results and choose a match.")
        intro = QLabel(intro_text)
        intro.setWordWrap(True)
        layout.addWidget(intro)
        search_row = QHBoxLayout()
        self.search_edit = QLineEdit(query)
        self.search_edit.setObjectName("artworkSearchTerms")
        self.search_edit.setPlaceholderText("Title or search terms")
        self.search_edit.setClearButtonEnabled(True)
        self.search_edit.returnPressed.connect(self.search_artwork)
        search_row.addWidget(self.search_edit, 1)
        self.search_button = QPushButton("Search artwork")
        self.search_button.setObjectName("artworkSearchButton")
        self.search_button.clicked.connect(self.search_artwork)
        search_row.addWidget(self.search_button)
        layout.addLayout(search_row)
        self.status = QLabel(status or (f"{len(matches)} result(s). Choose artwork to continue."
                                       if matches else "No results yet. Search by title."))
        self.status.setObjectName("artworkSearchStatus")
        self.status.setWordWrap(True)
        layout.addWidget(self.status)
        columns = QHBoxLayout()
        self.results = QListWidget()
        self.results.setMinimumWidth(260)
        self.results.setIconSize(QSize(54, 64))
        self.preview = QLabel("Artwork preview")
        self.preview.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.preview.setMinimumSize(220, 250)
        self.preview.setStyleSheet("background: #edf3f8; border-radius: 9px; color: #607184;")
        columns.addWidget(self.results, 1)
        columns.addWidget(self.preview, 1)
        layout.addLayout(columns, 1)
        self.credit = QLabel()
        self.credit.setWordWrap(True)
        self.credit.setObjectName("muted")
        layout.addWidget(self.credit)
        actions = QHBoxLayout()
        self.manual_button = QPushButton("Choose image…")
        self.manual_button.clicked.connect(self.choose_manual)
        actions.addWidget(self.manual_button)
        actions.addStretch()
        cancel = QPushButton("Cancel")
        cancel.clicked.connect(self.reject)
        actions.addWidget(cancel)
        self.use_button = QPushButton("Use selected artwork")
        self.use_button.setObjectName("primaryButton")
        self.use_button.clicked.connect(self.use_selected)
        self.use_button.setEnabled(bool(matches))
        actions.addWidget(self.use_button)
        layout.addLayout(actions)
        for match in matches:
            label = match.title
            if match.subtitle:
                label += "\n" + match.subtitle
            self.results.addItem(label)
        self.results.currentRowChanged.connect(self.show_preview)
        if matches:
            self.results.setCurrentRow(0)

    def show_preview(self, index):
        if not 0 <= index < len(self.matches):
            self.preview.setText("Search for artwork or choose an image from your computer.")
            self.credit.clear()
            return
        match = self.matches[index]
        if match.preview_path:
            pixmap = QPixmap(match.preview_path)
            if not pixmap.isNull():
                self.preview.setPixmap(pixmap.scaled(self.preview.size(),
                    Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.SmoothTransformation))
            else:
                self.preview.setText(match.preview_error or
                                      "KiddOS could not display this image. Try another result.")
        else:
            self.preview.setText(match.preview_error or
                                  "KiddOS could not load this preview. Try another result or choose a local image.")
        detail = " · ".join(part for part in (match.provider, match.creator,
            match.license_name or "License not stated", match.page_url) if part)
        self.credit.setText(detail)

    def use_selected(self):
        if self.results.currentRow() >= 0:
            self.action = {"action": "use", "index": self.results.currentRow()}
            self.accept()

    def search_artwork(self):
        query = self.search_edit.text().strip()
        if not query:
            self.status.setText("Enter a title or search terms first.")
            self.search_edit.setFocus()
            return
        self.action = {"action": "search", "query": query}
        self.accept()

    def choose_manual(self):
        path, _ = QFileDialog.getOpenFileName(self, "Choose artwork image", "",
                                               "Images (*.png *.jpg *.jpeg *.webp)")
        if path:
            self.action = {"action": "manual", "path": path}
            self.accept()


class ArtworkProviderSettingsDialog(QDialog):
    """Edit optional artwork credentials without showing saved secret values."""
    TMDB_KEYS = ("tmdb_api_read_token",)
    SCREENSCRAPER_DEVELOPER_KEYS = ("screenscraper_devid", "screenscraper_devpassword")
    SCREENSCRAPER_ACCOUNT_KEYS = ("screenscraper_user", "screenscraper_password")
    SCREENSCRAPER_KEYS = SCREENSCRAPER_DEVELOPER_KEYS + SCREENSCRAPER_ACCOUNT_KEYS

    def __init__(self, credential_store, parent=None, *, connection_tester=None):
        super().__init__(parent)
        self.setWindowTitle("Artwork providers")
        self.setMinimumWidth(570)
        self.credentials = credential_store
        self.connection_tester = connection_tester or test_screenscraper_connection
        self._connection_worker = None
        layout = QVBoxLayout(self)
        intro = QLabel("Movie posters use The Movie Database. Default game artwork uses Libretro box art and ArcadeDB. ScreenScraper credentials are optional and are not needed for ordinary game searches. Secrets are saved in your operating-system keyring; they are never stored in the media library.")
        intro.setWordWrap(True)
        layout.addWidget(intro)
        tmdb_help = QLabel("Get a TMDB read token from <a href='https://www.themoviedb.org/settings/api'>Account Settings → API</a> after you sign in and accept TMDB's terms.")
        tmdb_help.setWordWrap(True)
        tmdb_help.setOpenExternalLinks(True)
        layout.addWidget(tmdb_help)
        form = QFormLayout()
        self.tmdb_token = QLineEdit()
        self.tmdb_token.setEchoMode(QLineEdit.EchoMode.Password)
        self.tmdb_token.setPlaceholderText("Leave blank to keep the saved token")
        form.addRow("TMDB API Read Access Token", self.tmdb_token)
        layout.addLayout(form)

        developer_heading = QLabel("<b>ScreenScraper application credentials</b>")
        developer_heading.setTextFormat(Qt.TextFormat.RichText)
        layout.addWidget(developer_heading)
        developer_help = QLabel("Required for this application to use ScreenScraper. These developer ID/password credentials are issued for the software by ScreenScraper; they are separate from your personal ScreenScraper account. Request application access through the <a href='https://www.screenscraper.fr/forums/'>ScreenScraper forum</a>.")
        developer_help.setWordWrap(True)
        developer_help.setOpenExternalLinks(True)
        layout.addWidget(developer_help)
        developer_form = QFormLayout()
        self.ss_devid = QLineEdit()
        self.ss_devid.setPlaceholderText("Enter developer ID to test; blank keeps the saved value")
        developer_form.addRow("Application developer ID", self.ss_devid)
        self.ss_devpassword = QLineEdit()
        self.ss_devpassword.setEchoMode(QLineEdit.EchoMode.Password)
        self.ss_devpassword.setPlaceholderText("Enter developer password to test; blank keeps the saved value")
        developer_form.addRow("Application developer password", self.ss_devpassword)
        layout.addLayout(developer_form)

        account_heading = QLabel("<b>Your personal ScreenScraper account (optional)</b>")
        account_heading.setTextFormat(Qt.TextFormat.RichText)
        layout.addWidget(account_heading)
        account_help = QLabel("Optional member login. ScreenScraper may grant additional request quota to your account. You do not need to share these details with KiddOS developers.")
        account_help.setWordWrap(True)
        layout.addWidget(account_help)
        account_form = QFormLayout()
        self.ss_user = QLineEdit()
        self.ss_user.setPlaceholderText("Enter account username to test; blank keeps the saved value")
        account_form.addRow("Personal account username", self.ss_user)
        self.ss_password = QLineEdit()
        self.ss_password.setEchoMode(QLineEdit.EchoMode.Password)
        self.ss_password.setPlaceholderText("Enter account password to test; blank keeps the saved value")
        account_form.addRow("Personal account password", self.ss_password)
        layout.addLayout(account_form)
        connection_row = QHBoxLayout()
        self.test_connection_button = QPushButton("Test ScreenScraper connection")
        self.test_connection_button.setObjectName("testScreenScraperConnection")
        self.test_connection_button.clicked.connect(self.test_connection)
        connection_row.addWidget(self.test_connection_button)
        self.auth_status = QLabel("Connection not tested. Enter the credentials above to check them.")
        self.auth_status.setWordWrap(True)
        self.auth_status.setObjectName("muted")
        connection_row.addWidget(self.auth_status, 1)
        layout.addLayout(connection_row)

        self.clear_tmdb = QCheckBox("Remove the saved TMDB token")
        self.clear_screenscraper_developer = QCheckBox("Remove saved ScreenScraper application developer credentials")
        self.clear_screenscraper_account = QCheckBox("Remove saved personal ScreenScraper account credentials")
        layout.addWidget(self.clear_tmdb)
        layout.addWidget(self.clear_screenscraper_developer)
        layout.addWidget(self.clear_screenscraper_account)
        self.status = QLabel()
        self.status.setWordWrap(True)
        self.status.setObjectName("muted")
        try:
            self.status.setText("Secure keyring available." if credential_store.available() else
                                "An operating-system keyring is unavailable. Enable Secret Service, KDE Wallet, Windows Credential Manager, or macOS Keychain to save credentials.")
        except Exception:
            self.status.setText("An operating-system keyring is unavailable. Credentials cannot be saved as plain text.")
        layout.addWidget(self.status)
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Cancel |
                                   QDialogButtonBox.StandardButton.Save)
        buttons.accepted.connect(self.save)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def test_connection(self):
        # Test only values entered in this dialog. In particular, do not read
        # keyring contents just to perform a connection test.
        credentials = {
            "screenscraper_devid": self.ss_devid.text().strip(),
            "screenscraper_devpassword": self.ss_devpassword.text(),
            "screenscraper_user": self.ss_user.text().strip(),
            "screenscraper_password": self.ss_password.text(),
        }
        self.auth_status.setText("Checking credentials with ScreenScraper…")
        self.test_connection_button.setEnabled(False)
        worker = _ConnectionTestWorker(self.connection_tester, credentials)
        worker.signals.finished.connect(self._connection_test_finished)
        self._connection_worker = worker
        QThreadPool.globalInstance().start(worker)

    def _connection_test_finished(self, result):
        self.auth_status.setText(result.message)
        self.test_connection_button.setEnabled(True)
        self._connection_worker = None

    def save(self):
        try:
            if self.clear_tmdb.isChecked():
                self.credentials.set(self.TMDB_KEYS[0], "")
            elif self.tmdb_token.text().strip():
                self.credentials.set(self.TMDB_KEYS[0], self.tmdb_token.text().strip())
            values = (self.ss_devid.text().strip(), self.ss_devpassword.text(),
                      self.ss_user.text().strip(), self.ss_password.text())
            if self.clear_screenscraper_developer.isChecked():
                for key in self.SCREENSCRAPER_DEVELOPER_KEYS:
                    self.credentials.set(key, "")
            else:
                for key, value in zip(self.SCREENSCRAPER_DEVELOPER_KEYS, values[:2]):
                    if value:
                        self.credentials.set(key, value)
            if self.clear_screenscraper_account.isChecked():
                for key in self.SCREENSCRAPER_ACCOUNT_KEYS:
                    self.credentials.set(key, "")
            else:
                for key, value in zip(self.SCREENSCRAPER_ACCOUNT_KEYS, values[2:]):
                    if value:
                        self.credentials.set(key, value)
            self.accept()
        except (RuntimeError, OSError) as error:
            self.status.setText(str(error))

class SeasonDetailsDialog(QDialog):
    def __init__(self, show, number, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Edit show and season")
        layout = QVBoxLayout(self)
        form = QFormLayout()
        self.show_edit = QLineEdit(show or "")
        self.show_edit.setMaxLength(200)
        self.season_number = QSpinBox()
        self.season_number.setRange(0, 99)
        self.season_number.setValue(number or 0)
        form.addRow("Show name", self.show_edit)
        form.addRow("Season", self.season_number)
        layout.addLayout(form)
        buttons = QDialogButtonBox(QDialogButtonBox.StandardButton.Cancel |
                                   QDialogButtonBox.StandardButton.Save)
        buttons.accepted.connect(self.accept)
        buttons.rejected.connect(self.reject)
        layout.addWidget(buttons)

    def values(self):
        return self.show_edit.text().strip(), self.season_number.value()


class MainWindow(QMainWindow):
    task_done = Signal(object)
    task_progress = Signal(str)
    volume_done = Signal(object)
    artwork_prompt = Signal(object)

    def __init__(self, library, processor=None, enumerate_volumes=host_volumes):
        super().__init__()
        self.library = library
        self.processor = processor or Processor()
        self.cancel_event = Event()
        self.processor.cancelled = self.cancel_event.is_set
        self.credential_store = CredentialStore()
        self.artwork_providers = ArtworkProviders(credential_store=self.credential_store)
        self.artwork_providers.expire_tmdb_cache(self.library)
        self.current_device_id = None
        self._collection_device = None
        self.current_library_target = None
        self.pool = ThreadPoolExecutor(max_workers=1)
        self.volume_pool = ThreadPoolExecutor(max_workers=1)
        self.inventory_running = False
        self.volume_done.connect(self.update_volumes)
        self.artwork_prompt.connect(self.resolve_artwork_prompt)
        self.busy = False
        self.setWindowTitle("KiddOS Media Manager")
        self.menuBar().addAction("About", self.about)
        self.resize(1180, 780)
        self.setMinimumSize(920, 620)
        self.sync = SyncEngine(library, enumerate_volumes, progress=self.task_progress.emit,
                               cancelled=self.cancel_event.is_set)

        shell = QWidget()
        shell_layout = QHBoxLayout(shell)
        shell_layout.setContentsMargins(0, 0, 0, 0)
        shell_layout.setSpacing(0)
        self.sidebar = QWidget()
        self.sidebar.setObjectName("sidebar")
        self.sidebar.setFixedWidth(204)
        nav = QVBoxLayout(self.sidebar)
        nav.setContentsMargins(18, 20, 18, 20)
        nav.setSpacing(8)
        brand = QLabel("KiddOS\nMedia Manager")
        brand.setObjectName("brand")
        nav.addWidget(brand)
        nav.addSpacing(20)
        self.stack = QStackedWidget()
        self.tabs = self.stack  # Kept as a simple page-stack alias for existing integrations.
        self.overview_page = QWidget()
        self.devices_page = QWidget()
        self.library_page = QWidget()
        self.collection_page = QWidget()
        self.sync_page = QWidget()
        self.activity_page = QListWidget()
        self.settings_page = QWidget()
        self.pages = {
            "Overview": self.overview_page,
            "My Devices": self.devices_page,
            "Shared Library": self.library_page,
            "Activity": self.activity_page,
            "Settings": self.settings_page,
            "Device dashboard": self.collection_page,
            "Synchronize": self.sync_page,
        }
        for page in self.pages.values():
            self.stack.addWidget(page)
        self.nav_buttons = {}
        for label in ("Overview", "My Devices", "Shared Library", "Activity", "Settings"):
            control = QPushButton(label)
            control.setObjectName("navButton")
            control.setCheckable(True)
            control.clicked.connect(lambda checked=False, page=label: self.navigate(page))
            nav.addWidget(control)
            self.nav_buttons[label] = control
        nav.addStretch()
        self.connection_summary = QLabel("Checking for KiddOS cards…")
        self.connection_summary.setObjectName("sidebarStatus")
        self.connection_summary.setWordWrap(True)
        nav.addWidget(self.connection_summary)
        shell_layout.addWidget(self.sidebar)
        shell_layout.addWidget(self.stack, 1)
        self.setCentralWidget(shell)

        self.build_overview_page()
        self.build_devices_page()
        self.build_library_page()
        self.build_device_page()
        self.build_sync_page()
        self.build_settings_page()
        self.setStyleSheet("""
            QMainWindow,QWidget {font-family: 'Noto Sans', 'Segoe UI', sans-serif; font-size: 13px; color: #213449;}
            QMainWindow {background: #f5f7fa;}
            #sidebar {background: #17314a;}
            #brand {color: #ffffff; font-size: 21px; font-weight: 700; line-height: 1.25;}
            #sidebarStatus {color: #d6e3ef; font-size: 12px; padding: 10px 4px;}
            QPushButton {padding: 8px 12px; border: 1px solid #d6e0e9; border-radius: 8px; background: #ffffff;}
            QPushButton:hover {background: #edf4fa; border-color: #94b7d4;}
            QPushButton:disabled {color: #8593a1; background: #eef1f4;}
            #navButton {text-align: left; color: #dbe7f2; border: 0; background: transparent; padding: 11px 12px;}
            #navButton:hover,#navButton:checked {color: #ffffff; background: #294b68;}
            #primaryButton {background: #2176a8; color: #ffffff; border: 0; font-weight: 700;}
            #primaryButton:hover {background: #195f89;}
            #primaryButton:disabled {color: #8593a1; background: #eef1f4; border: 1px solid #d6e0e9;}
            #card {background: #ffffff; border: 1px solid #dce4ec; border-radius: 12px;}
            #pageTitle {font-size: 24px; font-weight: 700; color: #18344f;}
            #subtitle {font-size: 14px; color: #607184;}
            #cardTitle {font-size: 16px; font-weight: 700; color: #203d59;}
            #muted {color: #62758a;}
            #inlineError {color: #b54236;}
            QLineEdit,QComboBox {padding: 8px 10px; border: 1px solid #cbd7e2; border-radius: 7px; background: #ffffff;}
            QListWidget {border: 1px solid #d5dee7; border-radius: 8px; background: #ffffff; padding: 5px;}
            QListWidget::item {padding: 8px; border-radius: 5px;}
            QListWidget::item:selected {background: #deeff9; color: #153e5f;}
            QProgressBar {border: 0; border-radius: 4px; background: #e4eaf0; height: 8px; text-align: center;}
            QProgressBar::chunk {background: #2683b2; border-radius: 4px;}
        """)
        self.task_done.connect(self.finish)
        self.task_progress.connect(self.update_progress)
        self.cancel_button = QPushButton("Cancel operation")
        self.cancel_button.setEnabled(False)
        self.cancel_button.setVisible(False)
        self.cancel_button.clicked.connect(self.request_cancel)
        self.statusBar().addPermanentWidget(self.cancel_button)
        self.library.execute("""UPDATE item SET status='error',detail='Preparation interrupted. Retry this item.'
                                WHERE status='working'""")
        self.navigate("Overview")
        self.refresh()

    def page_heading(self, title, subtitle=""):
        block = QVBoxLayout()
        heading = QLabel(title)
        heading.setObjectName("pageTitle")
        block.addWidget(heading)
        if subtitle:
            text = QLabel(subtitle)
            text.setObjectName("subtitle")
            text.setWordWrap(True)
            block.addWidget(text)
        return block

    def build_overview_page(self):
        layout = QVBoxLayout(self.overview_page)
        layout.setContentsMargins(30, 26, 30, 24)
        layout.setSpacing(16)
        layout.addLayout(self.page_heading("Welcome to KiddOS", "Your entertainment library, ready for every KiddOS handheld."))
        self.welcome_card = QFrame()
        self.welcome_card.setObjectName("card")
        welcome_layout = QVBoxLayout(self.welcome_card)
        welcome_layout.setContentsMargins(22, 18, 22, 18)
        self.welcome_copy = QLabel("Add your first handheld or start building your entertainment library.")
        self.welcome_copy.setWordWrap(True)
        self.welcome_copy.setObjectName("cardTitle")
        welcome_layout.addWidget(self.welcome_copy)
        action_row = QHBoxLayout()
        self.button(action_row, "Add a device", self.add_device, primary=True)
        self.button(action_row, "Browse or import entertainment", lambda: self.navigate("Shared Library"))
        self.button(action_row, "Set up a new SD card", self.show_provisioning_help)
        welcome_layout.addLayout(action_row)
        layout.addWidget(self.welcome_card)
        detected = QFrame()
        detected.setObjectName("card")
        detected_layout = QHBoxLayout(detected)
        self.detected_message = QLabel("A new KiddOS card is ready to set up.")
        detected_layout.addWidget(self.detected_message, 1)
        self.detected_button = QPushButton("Set up handheld")
        self.detected_button.setObjectName("primaryButton")
        self.detected_button.clicked.connect(self.open_detected_card)
        detected_layout.addWidget(self.detected_button)
        self.detected_banner = detected
        layout.addWidget(detected)
        overview_actions = QHBoxLayout()
        self.button(overview_actions, "My devices", lambda: self.navigate("My Devices"))
        self.button(overview_actions, "Shared media library", lambda: self.navigate("Shared Library"))
        self.button(overview_actions, "Recent activity", lambda: self.navigate("Activity"))
        layout.addLayout(overview_actions)
        self.overview_summary = QLabel()
        self.overview_summary.setObjectName("muted")
        layout.addWidget(self.overview_summary)
        devices_card = QFrame()
        devices_card.setObjectName("card")
        devices_layout = QVBoxLayout(devices_card)
        devices_layout.setContentsMargins(18, 14, 18, 14)
        devices_heading = QLabel("Your handhelds")
        devices_heading.setObjectName("cardTitle")
        devices_layout.addWidget(devices_heading)
        self.overview_devices = QVBoxLayout()
        devices_layout.addLayout(self.overview_devices)
        self.overview_devices_card = devices_card
        layout.addWidget(devices_card)
        layout.addStretch()

    def build_devices_page(self):
        layout = QVBoxLayout(self.devices_page)
        layout.setContentsMargins(30, 26, 30, 24)
        top = QHBoxLayout()
        top.addLayout(self.page_heading("My Devices", "Each handheld has its own collection and sync history."), 1)
        self.button(top, "Add device", self.add_device, primary=True)
        layout.addLayout(top)
        self.devices_empty = QFrame()
        self.devices_empty.setObjectName("card")
        empty_layout = QVBoxLayout(self.devices_empty)
        empty_layout.setContentsMargins(24, 22, 24, 22)
        empty_title = QLabel("No handhelds added yet")
        empty_title.setObjectName("cardTitle")
        empty_layout.addWidget(empty_title)
        empty_layout.addWidget(QLabel("Add a device profile now, or insert a compatible KiddOS card and we’ll help you register it."))
        self.button(empty_layout, "Add your first device", self.add_device, primary=True)
        layout.addWidget(self.devices_empty)
        self.device_scroll = QScrollArea()
        self.device_scroll.setWidgetResizable(True)
        self.device_scroll.setFrameShape(QFrame.Shape.NoFrame)
        self.device_list = QWidget()
        self.device_list_layout = QVBoxLayout(self.device_list)
        self.device_list_layout.setContentsMargins(0, 0, 8, 0)
        self.device_list_layout.setSpacing(12)
        self.device_scroll.setWidget(self.device_list)
        layout.addWidget(self.device_scroll, 1)

    def build_library_page(self):
        layout = QVBoxLayout(self.library_page)
        layout.setContentsMargins(30, 26, 30, 24)
        layout.setSpacing(12)
        layout.addLayout(self.page_heading("Shared Media Library", "Import once, then choose which handhelds get each item."))
        filters = QHBoxLayout()
        self.category = QComboBox()
        for kind, label in LABELS.items():
            self.category.addItem(label, kind)
        self.category.currentIndexChanged.connect(self.refresh)
        filters.addWidget(self.category, 1)
        self.search = QLineEdit()
        self.search.setPlaceholderText("Search by title")
        self.search.textChanged.connect(self.refresh)
        filters.addWidget(self.search, 2)
        layout.addLayout(filters)
        columns = QHBoxLayout()
        left = QVBoxLayout()
        self.media = QListWidget()
        self.media.setIconSize(QSize(48, 48))
        self.media.currentItemChanged.connect(self.preview)
        left.addWidget(self.media, 1)
        tools = QHBoxLayout()
        self.import_files_button = self.button(tools, "Import files", self.import_files)
        self.button(tools, "Import folder", self.import_folder)
        self.new_container_button = self.button(tools, "Create playlist", self.new_container)
        self.edit_order_button = self.button(tools, "Edit order", self.edit_members)
        left.addLayout(tools)
        columns.addLayout(left, 3)
        right_widget = QFrame()
        right_widget.setObjectName("card")
        right = QVBoxLayout(right_widget)
        right.setContentsMargins(16, 16, 16, 16)
        self.art = QLabel("Choose an item")
        self.art.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.art.setMinimumSize(210, 150)
        self.art.setMaximumHeight(170)
        self.art.setStyleSheet("background: #edf3f8; border-radius: 9px; color: #607184;")
        right.addWidget(self.art)
        self.details = QLabel()
        self.details.setTextFormat(Qt.TextFormat.PlainText)
        self.details.setWordWrap(True)
        right.addWidget(self.details)
        self.edit_title_button = self.button(right, "Edit title", self.edit_title)
        self.edit_season_button = self.button(right, "Edit show and season", self.edit_season_details)
        self.replace_artwork_button = self.button(right, "Replace artwork", self.replace_artwork)
        self.search_artwork_button = self.button(right, "Search artwork", self.lookup_artwork)
        self.retry_button = self.button(right, "Retry preparation", self.retry)
        self.review_game_button = self.button(right, "Review game format", self.review_game)
        self.assign_button = self.button(right, "Choose devices", self.assign, primary=True)
        self.remove_library_button = self.button(right, "Remove from shared library", self.remove_library_item)
        self.library_storage = QLabel()
        self.library_storage.setObjectName("muted")
        right.addWidget(self.library_storage)
        right.addStretch()
        columns.addWidget(right_widget, 2)
        layout.addLayout(columns, 1)

    def build_device_page(self):
        layout = QVBoxLayout(self.collection_page)
        layout.setContentsMargins(30, 26, 30, 24)
        top = QHBoxLayout()
        title_box = QVBoxLayout()
        self.device_title = QLabel()
        self.device_title.setObjectName("pageTitle")
        self.device_status = QLabel()
        self.device_status.setObjectName("subtitle")
        title_box.addWidget(self.device_title)
        title_box.addWidget(self.device_status)
        top.addLayout(title_box, 1)
        self.button(top, "Rename / appearance", self.edit_device_profile)
        self.button(top, "Remove device", self.remove_device)
        self.button(top, "Sync", self.go_to_sync, primary=True)
        layout.addLayout(top)
        self.device_sync_summary = QLabel()
        self.device_sync_summary.setObjectName("muted")
        layout.addWidget(self.device_sync_summary)
        self.category_grid = QGridLayout()
        self.category_grid.setSpacing(12)
        self.category_cards = {}
        for index, label in enumerate(CATEGORY_KIND):
            kind = CATEGORY_KIND[label]
            card = QFrame()
            card.setObjectName("card")
            card_layout = QHBoxLayout(card)
            art = QLabel("No artwork yet")
            art.setAlignment(Qt.AlignmentFlag.AlignCenter)
            art.setFixedSize(106, 106)
            art.setStyleSheet("background: #edf3f8; border-radius: 8px; color: #607184;")
            text_layout = QVBoxLayout()
            title = QLabel(label)
            title.setObjectName("cardTitle")
            count = QLabel("0 items")
            count.setObjectName("muted")
            featured = QLabel("No featured item")
            featured.setWordWrap(True)
            add = QPushButton("Add content")
            add.clicked.connect(lambda checked=False, category=kind: self.add_category_content(category))
            browse = QPushButton("Browse collection")
            browse.clicked.connect(lambda checked=False, category=kind: self.browse_device_category(category))
            text_layout.addWidget(title)
            text_layout.addWidget(count)
            text_layout.addWidget(featured)
            text_layout.addWidget(add)
            text_layout.addWidget(browse)
            text_layout.addStretch()
            card_layout.addWidget(art)
            card_layout.addLayout(text_layout, 1)
            self.category_grid.addWidget(card, index // 2, index % 2)
            self.category_cards[kind] = {"frame": card, "art": art, "count": count, "featured": featured}
        layout.addLayout(self.category_grid)
        row = QHBoxLayout()
        label = QLabel("This handheld’s collection")
        label.setObjectName("cardTitle")
        row.addWidget(label, 1)
        self.button(row, "Add from shared library", self.open_assignable_library)
        layout.addLayout(row)
        self.collection_items = QListWidget()
        self.collection_items.setMaximumHeight(160)
        self.collection_items.currentItemChanged.connect(self.update_collection_actions)
        layout.addWidget(self.collection_items)
        actions = QHBoxLayout()
        self.collection_actions = (
            self.button(actions, "Remove selected assignment", self.unassign),
            self.button(actions, "Set featured item", self.feature_selected),
        )
        layout.addLayout(actions)
        self.device_storage = QLabel()
        layout.addWidget(self.device_storage)

    def build_sync_page(self):
        layout = QVBoxLayout(self.sync_page)
        layout.setContentsMargins(30, 26, 30, 24)
        layout.addLayout(self.page_heading("Sync this handheld", "Review changes before they are copied to the selected card."))
        self.sync_device_title = QLabel()
        self.sync_device_title.setObjectName("cardTitle")
        layout.addWidget(self.sync_device_title)
        self.volume_picker = QComboBox()
        self.volume_picker.setToolTip("KiddOS cards are recognized using the card identity and device binding.")
        self.volume_picker.currentIndexChanged.connect(self.volume_selection_changed)
        layout.addWidget(self.volume_picker)
        self.volume_status = QLabel("Insert a KiddOS card to connect it.")
        self.volume_status.setWordWrap(True)
        layout.addWidget(self.volume_status)
        actions = QHBoxLayout()
        self.button(actions, "Refresh cards", self.refresh_volumes)
        self.register_button = self.button(actions, "Register selected card", self.register_card)
        self.preview_sync_button = self.button(actions, "Preview changes", self.preview_sync, primary=True)
        self.preview_sync_button.setToolTip("Available after KiddOS verifies this device's registered card.")
        layout.addLayout(actions)
        recovery = QHBoxLayout()
        self.resume_sync_button = self.button(recovery, "Review interrupted sync", self.resume_sync)
        self.discard_sync_button = self.button(recovery, "Discard unpublished staging", self.discard_sync)
        self.replace_button = self.button(recovery, "Replace card", self.replace_card)
        if sys.platform == "linux":
            self.safe_remove_button = self.button(recovery, "Safely remove card", self.safe_remove_card)
            safe_text = "KiddOS will confirm a successful unmount and flush. Reader power-off is reported only when the system confirms it."
        else:
            self.safe_remove_button = None
            safe_text = "After sync completes, use Windows Safely Remove Hardware and wait for confirmation."
        layout.addLayout(recovery)
        self.safe_remove_note = QLabel(safe_text)
        self.safe_remove_note.setObjectName("muted")
        self.safe_remove_note.setWordWrap(True)
        layout.addWidget(self.safe_remove_note)
        self.sync_progress = QProgressBar()
        self.sync_progress.setRange(0, 0)
        self.sync_progress.hide()
        layout.addWidget(self.sync_progress)
        layout.addStretch()
        self.inventory = []
        self.inventory_error = None
        self.volume_timer = QTimer(self)
        self.volume_timer.setInterval(3500)
        self.volume_timer.timeout.connect(self.refresh_volumes)
        self.volume_timer.start()
        self.render_volumes(previous=None)

    def build_settings_page(self):
        layout = QVBoxLayout(self.settings_page)
        layout.setContentsMargins(30, 26, 30, 24)
        layout.setSpacing(14)
        layout.addLayout(self.page_heading("Settings", "Manage your local library and archived device profiles."))
        library_card = QFrame()
        library_card.setObjectName("card")
        library_layout = QVBoxLayout(library_card)
        library_layout.addWidget(QLabel("Library storage"))
        self.settings_storage = QLabel(str(self.library.root))
        self.settings_storage.setObjectName("muted")
        library_layout.addWidget(self.settings_storage)
        self.storage_usage = QLabel()
        library_layout.addWidget(self.storage_usage)
        layout.addWidget(library_card)
        artwork_card = QFrame()
        artwork_layout = QVBoxLayout(artwork_card)
        artwork_layout.addWidget(QLabel("Automatic artwork"))
        artwork_layout.addWidget(QLabel("Configure a private TMDB token for movie posters or optional ScreenScraper credentials for arcade artwork."))
        self.button(artwork_layout, "Artwork provider settings…", self.open_artwork_provider_settings)
        layout.addWidget(artwork_card)
        archive_card = QFrame()
        archive_card.setObjectName("card")
        archive_layout = QVBoxLayout(archive_card)
        archive_title = QLabel("Archived devices")
        archive_title.setObjectName("cardTitle")
        archive_layout.addWidget(archive_title)
        self.archived_devices = QListWidget()
        self.archived_devices.setMaximumHeight(150)
        archive_layout.addWidget(self.archived_devices)
        self.button(archive_layout, "Restore selected device", self.restore_archived)
        layout.addWidget(archive_card)
        provisioning = QFrame()
        provisioning.setObjectName("card")
        provision_layout = QVBoxLayout(provisioning)
        provision_layout.addWidget(QLabel("New SD card setup"))
        provision_layout.addWidget(QLabel("Factory provisioning remains a separate host operation. It checks the selected removable card and requires a separate, explicit destructive command."))
        self.button(provision_layout, "Read setup guidance", self.show_provisioning_help)
        layout.addWidget(provisioning)
        layout.addStretch()

    def navigate(self, page):
        widget = self.pages[page]
        self.stack.setCurrentWidget(widget)
        for label, control in self.nav_buttons.items():
            control.setChecked(label == page)
        if page == "My Devices":
            self.refresh_devices()
        elif page == "Overview":
            self.refresh_overview()
        elif page == "Settings":
            self.refresh_settings()
        if page in {"Overview", "My Devices", "Device dashboard", "Synchronize"}:
            self.refresh_volumes()

    def show_device(self, device_id):
        changed = self.current_device_id != device_id
        self.current_device_id = device_id
        if changed and hasattr(self, "volume_picker"):
            self.render_volumes(previous=None)
        self.refresh_device_dashboard()
        self.navigate("Device dashboard")

    def add_device(self):
        available = [volume for volume, marker in self.inventory
                     if marker is None and not any(card["volume"] == volume.token
                                                   for card in self.library.rows("SELECT volume FROM card"))]
        dialog = DeviceProfileDialog(self, volumes=available)
        if not dialog.exec():
            return
        name, accent, token = dialog.values()
        try:
            device_id = self.library.create_device(name, accent)
            self.current_device_id = device_id
            self.render_volumes(previous=None)
            if token:
                self.sync.register(device_id, token)
            self.library.log("Device added", name)
        except (ValueError, OSError, RuntimeError) as error:
            QMessageBox.warning(self, "Device setup", self.friendly_error(error))
            if "device_id" not in locals():
                return
        self.refresh()
        self.show_device(device_id)

    def open_detected_card(self):
        candidates = [(volume, marker) for volume, marker in self.inventory if marker is None
                      and not self.library.rows("SELECT 1 FROM card WHERE volume=?", (volume.token,))]
        token = self.volume_picker.currentData()
        if not any(volume.token == token for volume, _ in candidates):
            token = None
        if not token and len(candidates) == 1:
            token = candidates[0][0].token
        elif not token and candidates:
            labels = [f"{volume.label} · {volume.token[-12:]}" for volume, _ in candidates]
            label, ok = QInputDialog.getItem(self, "Choose a KiddOS card", "Connected cards", labels, 0, False)
            if ok:
                token = candidates[labels.index(label)][0].token
        if not token:
            QMessageBox.information(self, "KiddOS card", "There is no unregistered compatible card connected.")
            return
        volume = next((candidate for candidate, marker in self.inventory if candidate.token == token), None)
        if volume is None:
            return
        if self.sync.marker(volume) is not None:
            QMessageBox.warning(self, "KiddOS card", "This card already carries an identity. It cannot be registered as a new device.")
            return
        dialog = DeviceProfileDialog(self, volumes=[volume], volume=token)
        if not dialog.exec():
            return
        name, accent, selected_token = dialog.values()
        try:
            device_id = self.library.create_device(name, accent)
            self.current_device_id = device_id
            self.render_volumes(previous=None)
            self.sync.register(device_id, selected_token)
            self.library.log("Device registered", name)
        except (ValueError, OSError, RuntimeError) as error:
            QMessageBox.warning(self, "Device setup", self.friendly_error(error))
            if "device_id" not in locals():
                return
        self.refresh()
        self.show_device(device_id)

    def add_category_content(self, kind):
        self.current_library_target = self.current_device_id
        self.navigate("Shared Library")
        self.category.setCurrentIndex(self.category.findData(kind))

    def browse_device_category(self, kind):
        self.current_library_target = self.current_device_id
        self.navigate("Shared Library")
        self.category.setCurrentIndex(self.category.findData(kind))

    def open_assignable_library(self):
        self.current_library_target = self.current_device_id
        self.navigate("Shared Library")

    def go_to_sync(self):
        if not self.current_device_id:
            return
        self.sync_device_title.setText(self.library.device(self.current_device_id)["name"])
        self.render_volumes(previous=None)
        self.navigate("Synchronize")

    def edit_device_profile(self):
        if not self.current_device_id:
            return
        profile = self.library.device(self.current_device_id)
        dialog = DeviceProfileDialog(self, name=profile["name"], accent=profile["accent"],
                                     title="Edit device")
        if dialog.exec():
            name, accent, _ = dialog.values()
            self.library.update_device(self.current_device_id, name=name, accent=accent)
            self.refresh()

    def remove_device(self):
        if not self.current_device_id:
            return
        name = self.library.device(self.current_device_id)["name"]
        if self.confirm("Remove device", f"Remove {name} from My Devices? Its card identity, collection, featured items, and recovery records will be kept so this can be undone. No card or shared media will be changed.", "Remove device"):
            self.library.archive_device(self.current_device_id)
            self.current_device_id = None
            self.refresh()
            self.navigate("My Devices")

    def restore_archived(self):
        selected = self.archived_devices.currentItem()
        if not selected:
            return
        self.library.restore_device(selected.data(Qt.ItemDataRole.UserRole))
        self.refresh_settings()
        self.refresh_devices()

    def show_provisioning_help(self):
        QMessageBox.information(
            self, "Set up a new SD card",
            "Factory provisioning is a separate operation from syncing entertainment. "
            "On Linux, use the compact provisioning instructions in desktop/README.md. "
            "The command checks the selected card and asks for an exact destructive confirmation. "
            "Windows provisioning is not available yet.")

    def friendly_error(self, error):
        message = str(error)
        replacements = {
            "Insufficient free space": "There is not enough free space on the card for this change.",
            "Destination is unavailable or ambiguous": "The selected card changed or could not be identified. Refresh cards and try again.",
            "Register this device's GAMES card first": "Connect and register this device’s KiddOS card first.",
            "Selected card does not belong to this device": "That card is registered to a different handheld.",
            "Registered card identity is missing, mismatched, or duplicated": "KiddOS could not verify this card’s identity. Sync is paused to protect the device.",
            "Artwork is required": "Add artwork before syncing this entertainment.",
            "needs preparation or review": "Finish preparing or reviewing this entertainment before syncing.",
            "Choose an original file outside": "Choose an original file outside the KiddOS library folder.",
            "source is unavailable": "The source file is unavailable. Reconnect the network share or drive, then retry.",
            "Source location is unavailable": "Reconnect the network share or drive, then retry this item.",
            "source folder is unavailable": "Reconnect the network share or drive, then choose the folder again.",
            "Unsupported ROM extension": "This game file type is not supported.",
            "Unsupported video extension": "This video file type is not supported.",
            "Unsupported audio extension": "This audio file type is not supported.",
            "already has an identity": "This card already belongs to a KiddOS device and cannot be registered again.",
            "pending transfer": "Continue or recover the pending sync before changing this device.",
        }
        for raw, friendly in replacements.items():
            if raw in message:
                return friendly
        if message.startswith(("ffmpeg:", "ffprobe:")):
            return "KiddOS could not prepare this file. Try a different source or check Activity for details."
        if len(message) > 260 or "Traceback" in message:
            return "The operation could not be completed. Check Activity for more information."
        return message

    def button(self, layout, label, step, primary=False):
        control = QPushButton(label)
        control.clicked.connect(lambda: self.handle(step))
        if primary:
            control.setObjectName("primaryButton")
        layout.addWidget(control)
        return control

    def about(self):
        dialog = QMessageBox(self)
        dialog.setWindowTitle("KiddOS Media Manager")
        dialog.setTextFormat(Qt.TextFormat.RichText)
        logo = QPixmap(120, 86)
        logo.fill(Qt.GlobalColor.transparent)
        painter = QPainter(logo)
        QSvgRenderer(str(Path(__file__).with_name("assets") / "tmdb-logo.svg")).render(painter)
        painter.end()
        dialog.setIconPixmap(logo)
        dialog.setText("<b>KiddOS Media Manager · Christmas 2026</b>")
        dialog.setInformativeText(
            "Artwork search uses Libretro and ScreenScraper for games, The Movie Database (TMDB) for movie posters, "
            "MusicBrainz and the Cover Art Archive for album covers, and TVmaze for television.<br><br>"
            "<b>This product uses the TMDB API but is not endorsed or certified by TMDB.</b> "
            "<a href='https://www.themoviedb.org/'>The Movie Database</a> is the source of its movie data and images. "
            "TMDB logo attribution: Travis Bell, <a href='https://creativecommons.org/licenses/by-sa/4.0/'>CC BY-SA 4.0</a>. "
            "<br>TVmaze metadata is CC BY-SA and attributed to <a href='https://www.tvmaze.com/'>TVmaze</a>. "
            "Original artwork remains owned by its respective rights holders.")
        dialog.exec()

    def open_artwork_provider_settings(self):
        dialog = ArtworkProviderSettingsDialog(self.credential_store, self)
        dialog.exec()

    def handle(self, step):
        try:
            if self.busy:
                raise ValueError("Wait for the current operation to finish")
            step()
        except (ValueError, OSError, RuntimeError) as error:
            QMessageBox.warning(self, "KiddOS Media Manager", self.friendly_error(error))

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
        query = self.search.text().strip().casefold()
        for row in self.library.items(self.category.currentData()):
            if query and query not in row["title"].casefold():
                continue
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
        self.library_storage.setText(f"Prepared entertainment cache: {self.format_bytes(cached_bytes)}")
        self.refresh_collection()
        self.refresh_devices()
        self.refresh_device_dashboard()
        self.refresh_overview()
        self.refresh_settings()
        self.preview()
        if hasattr(self, "volume_picker"):
            self.update_card_actions(self.volume_picker.currentData())

    def refresh_collection(self):
        current_device = self.current_device_id
        selected = self.collection_items.currentItem()
        selected_id = (selected.data(Qt.ItemDataRole.UserRole)
                       if selected and current_device == self._collection_device else None)
        self._collection_device = current_device
        self.collection_items.clear()
        if not current_device:
            self.update_collection_actions()
            return
        for row in self.library.assigned(current_device):
            item = QListWidgetItem(f'{row["title"]}  ·  {row["kind"].capitalize()}')
            item.setData(Qt.ItemDataRole.UserRole, row["id"])
            self.collection_items.addItem(item)
            if row["id"] == selected_id:
                self.collection_items.setCurrentItem(item)
        self.update_collection_actions()

    def update_collection_actions(self, *_):
        selected = self.collection_items.currentItem() if hasattr(self, "collection_items") else None
        for button in getattr(self, "collection_actions", ()):
            button.setEnabled(bool(selected))

    def assign(self):
        row = self.current()
        if not row:
            return
        devices = self.library.devices()
        if not devices:
            QMessageBox.information(self, "Add this entertainment", "Add a handheld when you are ready to create its collection. Your shared library is ready now.")
            return
        dialog = DeviceAssignmentDialog(self.library, row["id"], self,
                                        preferred=self.current_library_target)
        if dialog.exec():
            selected = set(dialog.selected_devices())
            for profile in devices:
                self.library.assign(profile["id"], row["id"], profile["id"] in selected)
            self.refresh()

    def remove_library_item(self):
        row = self.current()
        if not row:
            return
        impact = self.library.item_impact(row["id"])
        lines = [f"Remove {row['title']} from the shared library?", "",
                 "Its original source file will stay in its current folder."]
        if impact["devices"]:
            lines.extend(["", "It is assigned to: " + ", ".join(impact["devices"])])
        if impact["containers"]:
            parent_names = sorted({name for name, _ in impact["containers"]}, key=str.casefold)
            lines.extend(["", "It will be removed from: " + ", ".join(parent_names)])
            linked_devices = sorted({device for _, device in impact["containers"]}, key=str.casefold)
            if linked_devices:
                lines.append("Those device collections will change on their next sync: " + ", ".join(linked_devices))
        lines.extend(["", "This removes the item’s library entry and unassigns it. Other items in a playlist or season remain in the library."])
        if self.confirm("Remove shared entertainment", "\n".join(lines), "Remove from library"):
            self.library.remove_item(row["id"])
            self.media.setCurrentRow(-1)
            self.refresh()

    def unassign(self):
        item = self.collection_items.currentItem()
        if item and self.current_device_id:
            self.library.assign(self.current_device_id, item.data(Qt.ItemDataRole.UserRole), False)
            self.refresh()

    def feature_selected(self):
        item = self.collection_items.currentItem()
        if not item or not self.current_device_id:
            return
        row = self.library.item(item.data(Qt.ItemDataRole.UserRole))
        self.library.set_featured(self.current_device_id, row["id"])
        self.refresh()

    def refresh_devices(self):
        if not hasattr(self, "device_list_layout"):
            return
        while self.device_list_layout.count():
            entry = self.device_list_layout.takeAt(0)
            widget = entry.widget()
            if widget:
                widget.hide()
                widget.setParent(None)
                widget.deleteLater()
        profiles = self.library.devices()
        self.devices_empty.setVisible(not profiles)
        self.device_scroll.setVisible(bool(profiles))
        for profile in profiles:
            card = QFrame()
            card.setObjectName("card")
            accent = profile["accent"] or "#4685E8"
            card.setStyleSheet(f"QFrame#card {{ border-left: 5px solid {accent}; }}")
            row = QHBoxLayout(card)
            row.setContentsMargins(17, 12, 14, 12)
            info = QVBoxLayout()
            title = QLabel(profile["name"])
            title.setObjectName("cardTitle")
            status, storage = self.connection_state(profile)
            summary = QLabel(status)
            summary.setObjectName("muted")
            assigned = self.library.assigned(profile["id"])
            counts = {kind: sum(item["kind"] == kind for item in assigned) for kind in ASSIGNABLE}
            count = QLabel(f"{counts['game']} games · {counts['movie']} movies · "
                           f"{counts['playlist']} playlists · {counts['season']} TV seasons")
            count.setObjectName("muted")
            info.addWidget(title)
            info.addWidget(summary)
            info.addWidget(count)
            if storage:
                info.addWidget(QLabel(storage))
            if profile["last_sync_at"]:
                info.addWidget(QLabel(f"Last synced {profile['last_sync_at'][:16].replace('T', ' ')}"))
            if self.sync.pending(profile["id"]):
                pending = QLabel("A sync needs review")
                pending.setStyleSheet("color: #9c5b1a; font-weight: 700;")
                info.addWidget(pending)
            row.addLayout(info, 1)
            open_button = QPushButton("Open device")
            open_button.setObjectName("primaryButton")
            open_button.clicked.connect(lambda checked=False, device=profile["id"]: self.show_device(device))
            row.addWidget(open_button)
            self.device_list_layout.addWidget(card)
            card.show()
        self.device_list_layout.addStretch(1)
        self.device_list.show()
        self.device_list_layout.activate()

    def connection_state(self, profile):
        card_rows = self.library.rows("SELECT * FROM card WHERE device=?", (profile["id"],))
        if not card_rows:
            return "No card registered · collection can be prepared now", None
        card = card_rows[0]
        marker_matches = [(volume, marker) for volume, marker in self.inventory
                          if marker == card["identity"]]
        exact = [(volume, marker) for volume, marker in marker_matches
                 if volume.token == card["volume"]]
        if len(marker_matches) > 1:
            return "Card identity is duplicated · sync paused for safety", None
        if len(exact) == 1:
            try:
                import shutil
                free = shutil.disk_usage(exact[0][0].root).free
                return "Connected", f"{self.format_bytes(free)} available"
            except OSError:
                return "Connected · storage details unavailable", None
        elif any(volume.token == card["volume"] and marker is None
                 for volume, marker in self.inventory):
            if card["accepted_manifest"] == "{}" and not self.sync.pending(profile["id"]):
                return "Registration needs finishing", None
        if marker_matches:
            return "Identity found with a different card binding · sync paused", None
        return "Disconnected · collection stays available", None

    def refresh_device_dashboard(self):
        if not hasattr(self, "category_cards"):
            return
        if not self.current_device_id:
            self.device_title.setText("Choose a device")
            self.device_status.setText("Add a handheld to manage its entertainment.")
            self.collection_items.clear()
            return
        profile = self.library.device(self.current_device_id)
        self.device_title.setText(profile["name"])
        status, storage = self.connection_state(profile)
        self.device_status.setText(status)
        pending = self.sync.pending(profile["id"])
        sync_text = "A previously started sync needs review." if pending else \
            ("Connect this handheld to sync changes." if not storage else "Ready when you are. Review changes before syncing.")
        if profile["last_sync_at"]:
            sync_text += f"  Last sync: {profile['last_sync_at'][:16].replace('T', ' ')}."
        if storage:
            sync_text += f"  {storage}."
        self.device_sync_summary.setText(sync_text)
        assigned = self.library.assigned(profile["id"])
        for kind, card_view in self.category_cards.items():
            items = [row for row in assigned if row["kind"] == kind]
            if kind == "playlist":
                child_count = sum(len(self.library.members(row["id"])) for row in items)
                text = f"{len(items)} playlists · {child_count} tracks"
            elif kind == "season":
                child_count = sum(len(self.library.members(row["id"])) for row in items)
                text = f"{len(items)} seasons · {child_count} episodes"
            else:
                text = f"{len(items)} items"
            card_view["count"].setText(text)
            featured = self.library.featured_item(profile["id"], kind)
            card_view["featured"].setText(f"Featured · {featured['title']}" if featured else "No featured item")
            card_view["art"].setPixmap(QPixmap())
            card_view["art"].setText("No artwork yet")
            art = featured or next((item for item in items if item["artwork"]), None)
            if art and art["artwork"]:
                pixmap = QPixmap(str(self.library.art / art["artwork"]))
                if not pixmap.isNull():
                    card_view["art"].setText("")
                    card_view["art"].setPixmap(pixmap.scaled(card_view["art"].size(),
                        Qt.AspectRatioMode.KeepAspectRatio, Qt.TransformationMode.SmoothTransformation))
        self.refresh_collection()
        self.device_storage.setText(storage or "Storage details appear when this handheld is connected.")

    def refresh_overview(self):
        if not hasattr(self, "welcome_copy"):
            return
        devices = self.library.devices()
        item_count = sum(len(self.library.items(kind)) for kind in ("game", "movie", "track", "episode", "playlist", "season"))
        self.welcome_card.setVisible(not devices)
        self.welcome_copy.setText(
            "Add your first handheld or start building your entertainment library."
            if item_count == 0 else
            "Your shared entertainment is ready. Add your first handheld whenever you are ready."
        )
        connected = sum(self.connection_state(profile)[0] == "Connected" for profile in devices)
        self.overview_summary.setText(f"{len(devices)} managed handhelds · {connected} connected · {item_count} shared library items")
        while self.overview_devices.count():
            entry = self.overview_devices.takeAt(0)
            widget = entry.widget()
            if widget:
                widget.hide()
                widget.setParent(None)
                widget.deleteLater()
        if not devices:
            empty = QLabel("No devices yet. Your shared library can be built before adding a handheld.")
            empty.setObjectName("muted")
            self.overview_devices.addWidget(empty)
        else:
            for profile in devices[:6]:
                state, _ = self.connection_state(profile)
                row = QLabel(f"{profile['name']}  ·  {state}")
                row.setObjectName("muted")
                self.overview_devices.addWidget(row)
            if len(devices) > 6:
                self.overview_devices.addWidget(QLabel(f"And {len(devices) - 6} more…"))
        candidates = [(volume, marker) for volume, marker in self.inventory
                      if marker is None and not self.library.rows("SELECT 1 FROM card WHERE volume=?", (volume.token,))]
        self.detected_banner.setVisible(bool(candidates))
        if candidates:
            self.detected_message.setText("A compatible KiddOS card is connected and ready to register.")

    def refresh_settings(self):
        if not hasattr(self, "archived_devices"):
            return
        self.archived_devices.clear()
        for profile in self.library.devices(include_archived=True):
            if profile["archived_at"]:
                item = QListWidgetItem(profile["name"])
                item.setData(Qt.ItemDataRole.UserRole, profile["id"])
                self.archived_devices.addItem(item)
        cache_bytes = sum(path.stat().st_size for path in self.library.cache.iterdir() if path.is_file())
        source_count = sum(path.is_file() for path in self.library.cache.iterdir())
        self.storage_usage.setText(f"{source_count} prepared files · {self.format_bytes(cache_bytes)}")

    @staticmethod
    def format_bytes(count):
        size = float(count)
        for unit in ("B", "KiB", "MiB", "GiB", "TiB"):
            if size < 1024 or unit == "TiB":
                return f"{size:,.1f} {unit}" if unit != "B" else f"{int(size):,} B"
            size /= 1024

    def refresh_volumes(self, *_):
        if self.inventory_running or self.busy:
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
        self.refresh_devices()
        self.refresh_overview()
        self.refresh_device_dashboard()

    def selected_volume_snapshot(self):
        token = self.volume_picker.currentData()
        if not token:
            return None
        matches = [(volume, marker) for volume, marker in self.inventory if volume.token == token]
        if len(matches) != 1:
            return None
        volume, marker = matches[0]
        return volume.token, volume.binding, marker

    def render_volumes(self, *_, previous=_KEEP_VOLUME_SELECTION):
        device_id = self.current_device_id
        registered = self.library.rows("SELECT * FROM card WHERE device=?", (device_id,)) if device_id else []
        if previous is _KEEP_VOLUME_SELECTION:
            previous = self.selected_volume_snapshot()
        blocker = QSignalBlocker(self.volume_picker)
        self.volume_picker.clear()
        self.volume_picker.addItem("Choose a connected KiddOS card", None)
        exact_identity_matches = []
        free_candidates = []
        for volume, marker in self.inventory:
            text = volume.label
            if marker == "unreadable":
                text += " · identity could not be read"
            elif marker:
                owner = self.library.rows("SELECT managed_device.name FROM card JOIN managed_device ON managed_device.id=card.device WHERE card.identity=?", (marker,))
                text += f" · {owner[0]['name']}" if owner else " · already has an identity"
            else:
                reservation = self.library.rows("SELECT device FROM card WHERE volume=?", (volume.token,))
                if reservation:
                    text += " · registration needs finishing"
                else:
                    text += " · new card"
                    free_candidates.append((volume, marker))
            self.volume_picker.addItem(text, volume.token)
            if registered and marker == registered[0]["identity"]:
                exact_identity_matches.append((volume, marker))
        selected_token = None
        if self.inventory_error:
            status = "Could not check connected cards. Check the reader and refresh."
        elif registered:
            card = registered[0]
            device_token = card["volume"]
            exact = [(volume, marker) for volume, marker in exact_identity_matches
                     if volume.token == device_token]
            if len(exact_identity_matches) > 1:
                status = "This card identity appears more than once. Sync is paused for safety."
            elif len(exact) == 1:
                status = f"Recognized {self.library.device(device_id)['name']}"
                selected_token = device_token
            elif (card["accepted_manifest"] == "{}" and not self.sync.pending(device_id)
                  and sum(volume.token == device_token and marker is None for volume, marker in self.inventory) == 1):
                status = f"Finish registering {self.library.device(device_id)['name']} on this reserved card."
                selected_token = device_token
            else:
                status = "This handheld’s card is disconnected or its identity needs review."
        else:
            status = "No card registered for this handheld. You can still build its collection."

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
        selected = self.volume_picker.currentData()
        candidate = next(((volume, marker) for volume, marker in self.inventory
                          if volume.token == selected), None)
        if candidate:
            self.volume_picker.setToolTip(f"{candidate[0].label} · {candidate[0].root}")
        self.update_card_actions(selected, candidate, registered)
        if device_id:
            self.sync_device_title.setText(self.library.device(device_id)["name"])

    def update_card_actions(self, selected, candidate=None, registered=None):
        if registered is None:
            registered = self.library.rows("SELECT * FROM card WHERE device=?", (self.current_device_id,)) \
                if self.current_device_id else []
        if candidate is None and selected:
            candidate = next(((volume, marker) for volume, marker in self.inventory
                              if volume.token == selected), None)
        marker = candidate[1] if candidate else "unavailable"
        reserved_elsewhere = bool(selected and self.library.rows(
            "SELECT 1 FROM card WHERE volume=? AND device<>?", (selected, self.current_device_id or "")))
        if registered:
            same_reserved = registered[0]["volume"] == selected
            can_register = same_reserved and marker is None and registered[0]["accepted_manifest"] == "{}" \
                and not self.sync.pending(self.current_device_id)
            can_replace = not same_reserved and marker is None and not reserved_elsewhere \
                and not self.sync.pending(self.current_device_id)
        else:
            can_register = bool(selected and marker is None and not reserved_elsewhere)
            can_replace = False
        self.register_button.setEnabled(bool(can_register and not self.busy))
        self.replace_button.setEnabled(bool(can_replace and not self.busy))
        if registered and registered[0]["volume"] == selected and marker == registered[0]["identity"]:
            self.register_button.setEnabled(False)
        self.register_button.setText("Finish registration" if registered and registered[0]["volume"] == selected
                                     else "Register card")
        pending = self.sync.pending(self.current_device_id) if self.current_device_id else None
        identity_matches = (sum(current_marker == registered[0]["identity"]
                                for _, current_marker in self.inventory)
                            if registered else 0)
        exact_card = bool(registered and candidate and selected == registered[0]["volume"]
                          and marker == registered[0]["identity"] and identity_matches == 1
                          and not self.inventory_error)
        self.preview_sync_button.setEnabled(bool(exact_card and not pending and not self.busy))
        self.resume_sync_button.setEnabled(bool(exact_card and pending and not self.busy))
        self.discard_sync_button.setEnabled(bool(exact_card and pending and not self.busy))
        if self.safe_remove_button:
            self.safe_remove_button.setEnabled(bool(candidate and not self.busy))

    def volume_selection_changed(self, *_):
        token = self.volume_picker.currentData()
        if not token or not self.current_device_id:
            return
        profile = self.library.device(self.current_device_id)
        registered = self.library.rows("SELECT * FROM card WHERE device=?", (self.current_device_id,))
        candidate = next(((volume, marker) for volume, marker in self.inventory if volume.token == token), None)
        if not candidate:
            return
        volume, marker = candidate
        if registered and token == registered[0]["volume"] and marker == registered[0]["identity"]:
            self.volume_status.setText(f"Recognized {profile['name']}. This is the card bound to this handheld.")
        elif registered and token != registered[0]["volume"]:
            self.volume_status.setText("This is a different card. Use Replace card only if you intend to bind it as a replacement.")
        elif marker:
            self.volume_status.setText("This card already has an identity. It cannot be registered to a new handheld.")
        elif any(card["volume"] == token for card in self.library.rows("SELECT volume FROM card")):
            self.volume_status.setText("This card has a saved registration that needs to be finished.")
        else:
            self.volume_status.setText(f"This card is available to register for {profile['name']}. No content will be erased.")
        self.update_card_actions(token, candidate)

    def destination(self):
        token = self.volume_picker.currentData()
        if not token:
            raise ValueError("Choose the intended connected KiddOS card")
        if not self.current_device_id:
            raise ValueError("Open a device dashboard first")
        return self.current_device_id, token

    def confirm(self, title, details, action):
        dialog = QDialog(self)
        dialog.setWindowTitle(title)
        dialog.resize(680, min(520, max(240, 130 + 20 * len(details.splitlines()))))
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
        profile = self.library.device(device)
        existing = self.library.rows("SELECT * FROM card WHERE device=?", (device,))
        if existing and existing[0]["volume"] != token:
            raise ValueError("Choose Replace card to change this handheld’s registered card.")
        volume = self.sync.find_volume(token, [volume for volume, marker in self.inventory])
        action = "Finish setup" if existing else "Register"
        if self.confirm("Register KiddOS card", f"Use {volume.label} for {profile['name']}?\n\n"
                        "This links the card to this device. No media is erased.", action):
            self.submit("Card registration", lambda: self.sync.register(device, token),
                        lambda _: self.after_registration(device))

    def after_registration(self, device_id):
        self.library.log("Device registered", self.library.device(device_id)["name"])
        self.statusBar().showMessage("KiddOS card is ready.")
        self.refresh_volumes()

    def replace_card(self):
        device, token = self.destination()
        profile = self.library.device(device)
        if not self.library.rows("SELECT 1 FROM card WHERE device=?", (device,)):
            raise ValueError("Register the first card before choosing Replace card.")
        volume = self.sync.find_volume(token, [volume for volume, marker in self.inventory])
        if self.confirm("Replace this card", f"Register {volume.label} as {profile['name']}’s replacement card?\n\n"
                        "The existing card registration and its manifest will be retained in history. "
                        "The new card must be empty of a KiddOS identity. This does not erase the old card.",
                        "Replace card"):
            self.submit("Card replacement", lambda: self.sync.replace_card(device, token),
                        lambda _: self.after_registration(device))

    def preview_sync(self):
        device, token = self.destination()

        def preview():
            self.sync.resolve(device, token)
            return self.sync.preview(device, build_export(self.library, device), token)

        self.submit("Sync preview", preview, self.confirm_sync)

    def confirm_sync(self, plan):
        name = self.library.device(plan.device)["name"]
        lines = [f"Handheld: {name}",
                 f"Space needed: {self.format_bytes(plan.required)}",
                 f"Available: {self.format_bytes(plan.available)}"]

        def display_titles(paths):
            titles = set()
            for path in paths:
                filename = Path(path).name
                stem = Path(filename).stem
                stem = re.sub(r"^\d{4,} - ", "", stem)
                stem = re.sub(r"^.+ - S\d{2}E\d{2,3} - ", "", stem)
                if stem.casefold() in {"cover", "poster"} or filename.casefold().endswith((".png", ".jpg")):
                    continue
                titles.add(stem)
            return sorted(titles, key=str.casefold)

        for label, paths in (("Will be added or updated", plan.additions),
                             ("Will be removed from this handheld", plan.removals),
                             ("Already up to date", plan.unchanged)):
            titles = display_titles(paths)
            lines.extend(["", f"{label} ({len(titles)})", *(titles or (["None"] if not paths else [f"{len(paths)} supporting files"]))])
        if plan.required > plan.available or not plan.changes:
            lines.insert(3, "There is not enough free space." if plan.required > plan.available else "This handheld is already up to date.")
            self.confirm("Synchronization preview", "\n".join(lines), "Close")
        else:
            if plan.removals:
                lines.insert(3, "Items listed for removal will be removed from this handheld. Shared library originals remain available.")
            if self.confirm("Review and sync", "\n".join(lines), "Sync this handheld"):
                self.submit("Synchronization", lambda: self.sync.apply(plan),
                            lambda _: self.sync_finished(plan.device))

    def resume_sync(self):
        device, token = self.destination()
        pending = self.sync.pending(device)
        if not pending:
            raise ValueError("No interrupted transfer for this device")
        profile = self.library.device(device)
        lines = [f"Continue the previously approved sync for {profile['name']}?", "",
                 f"{len(pending['changes'])} changes remain. KiddOS will verify the card and recover safely."]
        if self.confirm("Continue sync", "\n".join(lines), "Continue"):
            completed = None if pending.get("discard") else lambda _: self.sync_finished(device)
            self.submit("Sync recovery", lambda: self.sync.resume(device, token), completed)

    def discard_sync(self):
        device, token = self.destination()
        name = self.library.device(device)["name"]
        if self.confirm("Discard this sync", f"Remove unpublished temporary files for {name}?\n\n"
                        "This is available only before any changes were published.", "Discard temporary files"):
            self.submit("Discard staging", lambda: self.sync.discard_staging(device, token))

    def safe_remove_card(self):
        _, token = self.destination()
        volume = self.sync.find_volume(token, self.sync.candidates())
        if self.confirm("Safely remove card", f"Flush and safely remove {volume.label}?\n\n"
                        "The operating system will confirm when removal is complete.", "Safely remove"):
            self.submit("Safe removal", lambda: safe_remove(volume), self.safe_remove_finished)

    def safe_remove_finished(self, _):
        message = "The operating system confirmed the card is safe to remove." if sys.platform == "linux" else \
            "Use Windows Safely Remove Hardware and wait for its confirmation."
        self.statusBar().showMessage(message)
        QMessageBox.information(self, "Card ready to remove", message)
        self.refresh_volumes()

    def sync_finished(self, device_id):
        self.library.record_sync(device_id, "Sync completed and verified")
        message = ("Sync verified. Safely remove the card before unplugging it."
                   if sys.platform == "linux" else "Sync verified. Use Windows Safely Remove Hardware.")
        self.library.log("Synchronization", message)
        self.statusBar().showMessage(message)
        self.refresh()

    def preview(self, *_):
        row = self.current()
        self.art.setText("No artwork")
        self.details.clear()
        self.import_files_button.setEnabled(self.category.currentData() not in {"playlist", "season"})
        kind = self.category.currentData()
        can_create_container = kind in {"track", "playlist", "episode", "season"}
        self.new_container_button.setVisible(can_create_container)
        self.new_container_button.setEnabled(can_create_container)
        self.new_container_button.setText("Create playlist" if kind in {"track", "playlist"}
                                          else "Create season")
        self.edit_order_button.setEnabled(False)
        self.edit_title_button.setEnabled(bool(row))
        self.edit_season_button.setVisible(bool(row and row["kind"] == "season"))
        self.edit_season_button.setEnabled(bool(row and row["kind"] == "season"))
        self.replace_artwork_button.setEnabled(bool(row))
        retry_needed = bool(row and row["kind"] in {"movie", "track", "episode"}
                            and row["status"] in {"pending", "error"})
        self.retry_button.setVisible(retry_needed)
        self.retry_button.setEnabled(retry_needed)
        review_needed = bool(row and row["kind"] == "game"
                             and (row["status"] == "review" or not row["platform"]))
        self.review_game_button.setVisible(review_needed)
        self.review_game_button.setEnabled(review_needed)
        self.assign_button.setVisible(bool(row and row["kind"] in ASSIGNABLE))
        self.assign_button.setEnabled(bool(row and row["kind"] in ASSIGNABLE))
        self.remove_library_button.setEnabled(bool(row))
        if not row:
            return
        if row["artwork"]:
            image = QPixmap(str(self.library.art / row["artwork"]))
            if not image.isNull():
                self.art.setPixmap(image.scaled(self.art.size(), Qt.AspectRatioMode.KeepAspectRatio,
                                                Qt.TransformationMode.SmoothTransformation))
        status_text = {
            "candidate": "Ready for a handheld",
            "pending": "Preparation needed",
            "working": "Preparing",
            "error": "Preparation needs attention",
            "review": "Review needed",
            "container": "Collection",
        }.get(row["status"], "In the shared library")
        details = [row["title"], status_text]
        if row["status"] in {"pending", "error", "review"}:
            detail = row["detail"].strip()
            if row["status"] == "error":
                details.append("This item could not be prepared. Choose Retry preparation to try again.")
            elif detail:
                details.append(detail)
        if row["kind"] == "game" and row["platform"]:
            names = {"gb": "Game Boy", "gbc": "Game Boy Color", "gba": "Game Boy Advance",
                     "nes": "NES", "snes": "Super Nintendo", "genesis": "Genesis",
                     "ngp": "Neo Geo Pocket", "ngpc": "Neo Geo Pocket Color", "arcade": "Arcade"}
            details.append(f"Platform · {names.get(row['platform'], row['platform'])}")
        if row["artwork_name"]:
            details.append(f'Artwork · {row["artwork_name"]}')
        else:
            details.append("Artwork needed before sync · choose Search artwork or Replace artwork")
        credits = self.library.artwork_credits(item=row["id"]) if row["artwork"] else []
        for credit in credits:
            details.append(f"Artwork credit · {credit['provider']}")
            if credit["creator"]:
                details.append(f"Creator · {credit['creator']}")
            if credit["license"]:
                details.append(f"License · {credit['license']}")
            if credit["attribution"]:
                details.append(f"Attribution · {credit['attribution']}")
            if credit["page_url"]:
                details.append(f"Source · {credit['page_url']}")
        if row["kind"] in ("playlist", "season"):
            details.append(f'{len(self.library.members(row["id"]))} items')
            self.edit_order_button.setEnabled(True)
        linked = self.library.rows("""SELECT DISTINCT managed_device.name FROM collection
            JOIN managed_device ON managed_device.id=collection.device WHERE collection.item=?
            ORDER BY managed_device.name COLLATE NOCASE""", (row["id"],))
        if row["kind"] in {"track", "episode"}:
            linked = self.library.rows("""SELECT DISTINCT managed_device.name FROM membership
                JOIN collection ON collection.item=membership.container
                JOIN managed_device ON managed_device.id=collection.device
                WHERE membership.member=? ORDER BY managed_device.name COLLATE NOCASE""", (row["id"],))
        details.append("Used by · " + (", ".join(item["name"] for item in linked) if linked else "No device yet"))
        self.details.setText("\n".join(details))

    def edit_title(self):
        row = self.current()
        if not row:
            return
        title, ok = QInputDialog.getText(self, "Edit title", "Title", text=row["title"])
        if ok and title.strip():
            self.library.execute("UPDATE item SET title=? WHERE id=?", (title.strip(), row["id"]))
            self.refresh()

    def edit_season_details(self):
        row = self.current()
        if not row or row["kind"] != "season":
            return
        dialog = SeasonDetailsDialog(row["group_name"], row["number"], self)
        if dialog.exec():
            show, number = dialog.values()
            if not show:
                raise ValueError("Enter a show name")
            self.library.execute("UPDATE item SET group_name=?,number=?,title=? WHERE id=?",
                                 (show, number, f"{show} Season {number:02d}", row["id"]))
            self.refresh()
            self.submit("Artwork", lambda: self.acquire_artwork(row["id"], show))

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
        # Each season can have its own poster; artwork belongs to this item.
        return None

    def lookup_artwork(self):
        row = self.current()
        if not row:
            return
        default_query = row["group_name"] or row["title"]
        dialog = ArtworkMatchDialog([], self, source_title=row["title"],
                                    query=default_query,
                                    status="Enter a title, then search the artwork providers.")
        if dialog.exec() and dialog.action.get("action") == "search":
            query = dialog.action.get("query", "")
            self.submit("Artwork", lambda: self.acquire_artwork(row["id"], query))

    def resolve_artwork_prompt(self, request):
        item_id, matches, query, status, decision, completed = request
        row = self.library.item(item_id)
        source_title = row["group_name"] or row["title"]
        if row["kind"] == "game" and row["source"]:
            source_title += f' · {Path(row["source"]).name}'
        dialog = ArtworkMatchDialog(matches, self, source_title=source_title,
                                    query=query, status=status)
        if dialog.exec():
            decision.update(dialog.action)
        else:
            decision["action"] = "cancel"
        completed.set()

    def source_dialog_start(self):
        preferred = self.library.preference("source")
        if preferred:
            try:
                if Path(preferred).is_dir():
                    return preferred
            except OSError:
                pass
        return (QStandardPaths.writableLocation(QStandardPaths.StandardLocation.HomeLocation)
                or str(Path.cwd()))

    def import_files(self):
        if self.category.currentData() in {"playlist", "season"}:
            raise ValueError("Select Tracks or Episodes to import individual files")
        path, _ = QFileDialog.getOpenFileNames(self, "Import media", self.source_dialog_start())
        if path:
            self.import_batch(path, Path(path[0]).parent)

    def import_folder(self):
        path = QFileDialog.getExistingDirectory(self, "Import folder", self.source_dialog_start())
        if path:
            kind = self.category.currentData()
            folder = Path(path)
            season_defaults = infer_season_details(folder) if kind == "season" else None
            container = (self.make_container(kind, folder.name, season_defaults)
                         if kind in {"playlist", "season"} else None)
            if kind not in {"playlist", "season"} or container:
                self.import_batch(path, folder, container)

    def import_batch(self, inputs, recent, container=None):
        selected = self.category.currentData()
        kind = {"season": "episode", "playlist": "track"}.get(selected, selected)
        self.library.set_preference("source", str(recent))

        def work():
            if isinstance(inputs, str):
                try:
                    paths = sorted(Path(inputs).rglob("*"), key=lambda path: str(path).casefold())
                except OSError as error:
                    message = ("The source folder is unavailable. Reconnect the network share or drive, "
                               "then choose the folder again.")
                    self.library.log("Import", message)
                    raise ValueError(message) from error
            else:
                paths = map(Path, inputs)
            added = 0
            members = []
            for path in paths:
                if self.cancel_event.is_set():
                    if container:
                        self.library.set_members(container, members)
                    raise OperationCancelled("Import stopped at a safe point.")
                try:
                    is_file = path.is_file()
                except OSError:
                    is_file = False
                if not is_file:
                    self.library.log("Import", f"{path.name}: source is unavailable. If it is on a network share, reconnect the share or drive and retry.")
                    continue
                if (path.is_symlink()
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
                        row = self.library.item(item)
                        game_title = game_search_title(path.stem)
                        if row["title"] == path.stem and game_title:
                            self.library.execute("UPDATE item SET title=? WHERE id=?", (game_title, item))
                        if row["platform"]:
                            self.acquire_artwork(item)
                        else:
                            self.library.log("Artwork search", f"Choose a gaming system for {path.name} before searching for artwork.")
                    else:
                        self.prepare_item(item)
                        if kind == "movie":
                            title, year = media_title_year(self.library.item(item)["title"])
                            self.acquire_artwork(item, f"{title} {year}".strip())
                        elif kind == "track":
                            self.acquire_artwork(item)
                except OperationCancelled:
                    if container:
                        self.library.set_members(container, members)
                    raise
                except (OSError, ValueError) as error:
                    if isinstance(error, (FileNotFoundError, PermissionError)):
                        message = (f"{path.name}: source is unavailable. If it is on a network share, "
                                   "reconnect the share or drive and retry.")
                    else:
                        message = f"{path.name}: {error}"
                    self.library.log("Import", message)
            if container:
                if kind == "episode":
                    members.sort(key=lambda item: episode_number(self.library.item(item)["title"]) or 1000)
                self.library.set_members(container, members)
                if kind == "episode":
                    found = False
                    for name in ("poster.jpg", "poster.png", "cover.jpg", "cover.png"):
                        image = recent / name
                        if image.is_file():
                            store_image(self.library, container, image)
                            found = True
                            break
                    if not found:
                        self.acquire_artwork(container)
                else:
                    found = False
                    for name in ("poster.jpg", "poster.png", "cover.jpg", "cover.png"):
                        image = recent / name
                        if image.is_file():
                            store_image(self.library, container, image)
                            found = True
                            break
                    if not found:
                        self.acquire_playlist_artwork(container)
            self.library.log("Import", f"{added} items added")

        self.submit("Import", work)

    def prepare_item(self, item_id):
        row = self.library.item(item_id)
        self.task_progress.emit(f'Preparing {row["title"]}')
        try:
            self.processor.prepare(self.library, item_id)
        except (OSError, ValueError, KeyError) as error:
            if isinstance(error, (FileNotFoundError, PermissionError)):
                message = ("Source location is unavailable. Reconnect the network share or drive, "
                           "then retry preparation.")
                self.library.execute("UPDATE item SET status='error',detail=? WHERE id=?",
                                     (message, item_id))
                self.library.log("Preparation needs attention", f'{row["title"]}: {message}')
            else:
                self.library.log("Preparation failed", f'{row["title"]}: {error}')
        else:
            self.library.log("Preparation verified", self.library.item(item_id)["detail"])

    def acquire_artwork(self, item_id, query=None):
        row = self.library.item(item_id)
        replace_existing = query is not None
        if row["artwork"] and not replace_existing:
            return True
        kind = row["kind"]
        if kind not in {"game", "movie", "season", "track", "playlist"}:
            return False
        current_query = query
        skip_direct = False
        while not self.cancel_event.is_set():
            self.task_progress.emit(f"Searching artwork for {row['title']}…")
            search_error = ""
            try:
                matches = self.artwork_providers.search(self.library, item_id, kind,
                                                        current_query, skip_direct=skip_direct,
                                                        allow_existing=replace_existing)
            except (OSError, ValueError, TypeError) as error:
                search_error = str(error)
                matches = []
            if not matches:
                if kind != "game":
                    message = (search_error or
                               f"No verified cover artwork was found for {row['title']}. "
                               "No unrelated image was selected. Correct the title and search again, or choose an image.")
                    self.library.log("Artwork search", f"{row['title']}: {message}")
                    return False
                if search_error:
                    status = f"Artwork search could not be completed. {search_error}"
                    self.library.log("Artwork search", f"{row['title']}: {search_error}")
                else:
                    status = ("No verified game artwork was found. Check the system and title, "
                              "or try another search.")
                    self.library.log("Artwork search", f"No verified game artwork was found for {row['title']}.")
            else:
                status = (f"{len(matches)} artwork option(s) found. Review the title and image before choosing."
                          if len(matches) > 1 or not matches[0].confident else
                          f"Verified {matches[0].provider} artwork found.")
            if len(matches) == 1 and matches[0].confident:
                try:
                    if self.artwork_providers.apply(self.library, item_id, matches[0],
                                                    replace=replace_existing):
                        self._update_detected_game_title(row, matches[0])
                        self.share_show_artwork(item_id)
                        self.library.log("Artwork", f"Selected an exact {matches[0].provider} match for {row['title']}.")
                        return True
                except (OSError, ValueError) as error:
                    if kind == "game" and matches[0].provider == "Libretro thumbnails" and not skip_direct:
                        skip_direct = True
                        continue
                    status = f"The artwork could not be saved. {error}"
                    self.library.log("Artwork", f"{row['title']}: {error}")
                    matches = []
            previewed, unavailable = [], []
            for match in matches:
                if self.cancel_event.is_set():
                    return False
                if self.artwork_providers.preview(self.library, match):
                    previewed.append(match)
                else:
                    unavailable.append(match)
            matches = previewed + unavailable
            decision = {}
            completed = Event()
            display_query = current_query
            if not display_query:
                display_query = (game_search_title(Path(row["source"]).stem) if kind == "game"
                                 else row["group_name"] or row["title"])
            if kind == "game" and not matches and not status:
                status = "Search by title, or choose an image from your computer."
            self.artwork_prompt.emit((item_id, matches, display_query, status, decision, completed))
            while not completed.wait(0.1):
                if self.cancel_event.is_set():
                    return False
            action = decision.get("action")
            if action == "search":
                current_query = decision.get("query") or current_query
                skip_direct = kind == "game"
                continue
            if action == "manual":
                try:
                    store_image(self.library, item_id, decision["path"])
                    self.share_show_artwork(item_id)
                    self.library.log("Artwork", f"Selected local artwork for {row['title']}.")
                    return True
                except (OSError, ValueError) as error:
                    self.library.log("Artwork", f"{row['title']}: {error}")
                    return False
            if action == "use":
                match = matches[int(decision["index"])]
                try:
                    if self.artwork_providers.apply(self.library, item_id, match,
                                                    replace=replace_existing):
                        self._update_detected_game_title(row, match)
                        self.share_show_artwork(item_id)
                        self.library.log("Artwork", f"Selected {match.provider} artwork for {row['title']}.")
                        return True
                except (OSError, ValueError) as error:
                    self.library.log("Artwork", f"{row['title']}: {error}")
                return False
            return False
        return False

    def _update_detected_game_title(self, row, match):
        """Save a provider title only while the item's title is still import-derived."""
        if row["kind"] != "game" or not match.title:
            return
        source_title = Path(row["source"]).stem
        imported_title = game_search_title(source_title)
        if normalize(row["title"]) in {normalize(source_title), normalize(imported_title)}:
            self.library.execute("UPDATE item SET title=? WHERE id=?", (match.title, row["id"]))

    def acquire_playlist_artwork(self, playlist_id):
        row = self.library.item(playlist_id)
        artwork_name = row["artwork_name"] or ""
        generated_artwork = (artwork_name in {"Playlist artwork collage",
                                                "Album artwork from playlist tracks"}
                             or artwork_name.startswith("Album cover · "))
        if row["artwork"] and not generated_artwork:
            return True
        tracks = self.library.members(playlist_id)
        if not tracks:
            return False
        albums = {(str(track["album"] or "").casefold().strip(),
                   str(track["artist"] or "").casefold().strip())
                  for track in tracks if track["album"] and track["artist"]}
        if len(albums) == 1 and all(track["album"] and track["artist"] for track in tracks):
            representative = next((track for track in tracks if track["artwork"]), None)
            if representative:
                self.library.execute("DELETE FROM item_artwork_source WHERE item=?", (playlist_id,))
                self.library.execute("UPDATE item SET artwork=?,artwork_name=? WHERE id=?",
                                     (representative["artwork"],
                                      f'Album cover · {representative["album"]}', playlist_id))
                self.library.copy_artwork_credit(representative["id"], playlist_id)
                return True
            return self.acquire_artwork(playlist_id)
        if self.artwork_providers.build_playlist_collage(self.library, playlist_id, tracks):
            return True
        return self.acquire_artwork(playlist_id)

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
            def review_and_search():
                inspect_rom(self.library, row["id"], platform)
                self.acquire_artwork(row["id"])
            self.submit("ROM review", review_and_search)

    def make_container(self, kind, default="", season_defaults=None):
        if kind in {"track", "playlist"}:
            title, ok = QInputDialog.getText(self, "New playlist", "Name", text=default)
            return self.library.container(kind, title, []) if ok else None
        if kind not in {"episode", "season"}:
            raise ValueError("Select Music · Playlists or TV Shows · Seasons")
        show_default, number_default = season_defaults or (default, 1)
        show, ok = QInputDialog.getText(self, "New season", "Show", text=show_default)
        if not ok or not show.strip():
            return None
        number, ok = QInputDialog.getInt(self, "New season", "Season number",
                                         number_default, 0, 99)
        if not ok:
            return None
        show = show.strip()
        return self.library.container(kind, f"{show} Season {number:02d}", [], show, number)

    def new_container(self):
        current_kind = self.category.currentData()
        target_kind = {"track": "playlist", "episode": "season"}.get(current_kind, current_kind)
        item_id = self.make_container(target_kind)
        if item_id:
            self.category.setCurrentIndex(self.category.findData(target_kind))
            self.refresh()
            item = next((self.media.item(index) for index in range(self.media.count())
                         if self.media.item(index).data(Qt.ItemDataRole.UserRole) == item_id), None)
            if item:
                self.media.setCurrentItem(item)

    def edit_members(self):
        row = self.current()
        if not row or row["kind"] not in {"playlist", "season"}:
            return
        from .order_dialog import OrderDialog
        dialog = OrderDialog(self.library, row, self)
        if dialog.exec():
            self.library.set_members(row["id"], dialog.member_ids())
            self.refresh()
            if row["kind"] == "playlist":
                self.submit("Artwork", lambda: self.acquire_playlist_artwork(row["id"]))
            elif row["kind"] == "season" and not row["artwork"]:
                self.submit("Artwork", lambda: self.acquire_artwork(row["id"]))

    def submit(self, label, work, completed=None):
        if self.busy:
            raise ValueError("Wait for the current operation to finish")
        self.busy = True
        self.cancel_event.clear()
        can_cancel = label in {"Import", "Preparation", "Synchronization", "Sync recovery"}
        self.cancel_button.setEnabled(can_cancel)
        self.cancel_button.setVisible(can_cancel)
        self.sync_progress.setRange(0, 0)
        self.sync_progress.show()
        self.statusBar().showMessage(f"{label} in progress")
        if hasattr(self, "volume_picker"):
            self.update_card_actions(self.volume_picker.currentData())
        self.pool.submit(work).add_done_callback(lambda future: self.task_done.emit((label, future, completed)))

    def request_cancel(self):
        if not self.busy:
            return
        self.cancel_event.set()
        self.cancel_button.setEnabled(False)
        self.statusBar().showMessage("Stopping at a safe point…")

    def update_progress(self, message):
        self.statusBar().showMessage(message)
        if not self.busy:
            return
        if match := re.search(r"(Staging|Applying) (\d+)/(\d+)", message):
            stage, current, total = match.group(1), int(match.group(2)), int(match.group(3))
            self.sync_progress.setRange(0, max(1, total * 2))
            self.sync_progress.setValue(current if stage == "Staging" else total + current)
        elif "Verifying" in message:
            maximum = self.sync_progress.maximum()
            self.sync_progress.setRange(0, max(1, maximum))
            self.sync_progress.setValue(self.sync_progress.maximum())

    def finish(self, result):
        label, future, completed = result
        self.busy = False
        self.cancel_event.clear()
        self.cancel_button.setEnabled(False)
        self.cancel_button.setVisible(False)
        self.sync_progress.hide()
        try:
            value = future.result()
        except OperationCancelled as error:
            self.library.log(label, "Stopped safely")
            message = ("Sync paused safely. Review it when the same card is connected."
                       if label in {"Synchronization", "Sync recovery"} else
                       "Import stopped safely. Items added so far remain in the shared library."
                       if label == "Import" else "Preparation stopped safely.")
            self.statusBar().showMessage(message)
        except Exception as error:
            self.library.log(label, str(error))
            self.statusBar().showMessage(f"{label} paused or failed")
            QMessageBox.warning(self, label, self.friendly_error(error))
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
        # A smoke launch uses a disposable library and deliberately avoids
        # enumerating real removable media on the host.
        volume_enumerator = (lambda: []) if args.smoke else host_volumes
        window = MainWindow(library, processor, enumerate_volumes=volume_enumerator)
        window.show()
        if args.smoke:
            QTimer.singleShot(200, window.close)
        return app.exec()
    finally:
        lock.unlock()
