from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory
import sqlite3
import sys
from threading import Event, Thread
from time import monotonic, sleep
import ctypes

from PySide6.QtCore import QTimer, qVersion
from PySide6.QtWidgets import QApplication, QFileDialog


def transaction(path):
    connection = sqlite3.connect(path)
    try:
        connection.execute("PRAGMA foreign_keys = ON")
        assert connection.execute("PRAGMA journal_mode = WAL").fetchone() == ("wal",)
        with connection:
            connection.execute("CREATE TABLE item (id INTEGER PRIMARY KEY)")
            connection.execute("INSERT INTO item VALUES (1)")
        try:
            with connection:
                connection.execute("INSERT INTO item VALUES (2)")
                connection.execute("INSERT INTO item VALUES (1)")
        except sqlite3.IntegrityError:
            pass
        assert connection.execute("SELECT id FROM item").fetchall() == [(1,)]
    finally:
        connection.close()


def native_dialog(app, title, choose, root):
    found = Event()
    user32 = ctypes.windll.user32
    user32.FindWindowW.restype = ctypes.c_void_p
    user32.PostMessageW.argtypes = (
        ctypes.c_void_p, ctypes.c_uint, ctypes.c_size_t, ctypes.c_ssize_t
    )

    def dismiss():
        end = monotonic() + 5
        while monotonic() < end:
            hwnd = user32.FindWindowW("#32770", title)
            if hwnd:
                assert user32.PostMessageW(hwnd, 0x0010, 0, 0)
                found.set()
                return
            sleep(0.05)

    if "--interactive" in sys.argv:
        return choose(None, title, str(root))

    thread = Thread(target=dismiss, daemon=True)
    thread.start()
    result = choose(None, title, str(root))
    thread.join()
    assert found.is_set(), f"Native dialog window missing: {title}"
    assert not (result[0] if isinstance(result, tuple) else result)
    return result


def main():
    app = QApplication([])
    app.setQuitOnLastWindowClosed(False)
    print(f"Qt {qVersion()}, platform {app.platformName()}, SQLite {sqlite3.sqlite_version}")
    with TemporaryDirectory(prefix="Phase 5A test ") as temporary:
        root = Path(temporary)
        fixture = root / "Phase 5A generated.txt"
        fixture.write_text("generated fixture", encoding="utf-8")
        with ThreadPoolExecutor(max_workers=1) as executor:
            future = executor.submit(transaction, root / "test.sqlite")
            heartbeat = []
            QTimer.singleShot(0, lambda: heartbeat.append(True))
            timer = QTimer()

            def finish():
                if future.done() and heartbeat:
                    app.exit()

            timer.timeout.connect(finish)
            timer.start(10)
            QTimer.singleShot(5000, lambda: app.exit(2))
            assert app.exec() == 0
            future.result(timeout=1)
        print("Qt event loop, background task, SQLite commit and rollback passed")
        if "--no-dialogs" in sys.argv:
            return
        for title, choose in (
            ("KiddOS 5A native file", QFileDialog.getOpenFileName),
            ("KiddOS 5A native multiple", QFileDialog.getOpenFileNames),
            ("KiddOS 5A native folder", QFileDialog.getExistingDirectory),
        ):
            result = native_dialog(app, title, choose, root)
            if "--interactive" in sys.argv:
                selected = result[0] if isinstance(result, tuple) else result
                paths = selected if isinstance(selected, list) else [selected]
                expected = root if choose == QFileDialog.getExistingDirectory else fixture
                assert paths and all(Path(path).resolve() == expected for path in paths)
            print(f"{title}: passed")


if __name__ == "__main__":
    main()
