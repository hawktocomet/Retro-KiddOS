"""Validate and store artwork without altering source images."""
from pathlib import Path
from uuid import uuid4

from PySide6.QtCore import QSize, Qt
from PySide6.QtGui import QImageReader

from .library import digest


def find_sidecar(path):
    path = Path(path)
    for candidate in (
        path.with_name(path.name + ".cover.jpg"),
        path.with_name(path.name + ".cover.png"),
        path.with_suffix(".png"), path.with_suffix(".jpg"),
        path.with_suffix(".jpeg"), path.with_suffix(".webp"),
    ):
        if candidate.is_file():
            return candidate
    return None


def store_image(library, item, path, display_name=None):
    path = Path(path)
    reader = QImageReader(str(path))
    size = reader.size()
    if not size.isValid() or size.width() * size.height() > 40_000_000:
        raise ValueError("Choose a valid PNG, JPEG or WebP artwork image")
    reader.setAutoTransform(True)
    if max(size.width(), size.height()) > 1024:
        size.scale(QSize(1024, 1024), Qt.AspectRatioMode.KeepAspectRatio)
        reader.setScaledSize(size)
    image = reader.read()
    if image.isNull():
        raise ValueError(reader.errorString())
    temp = library.temp / f"art-{uuid4().hex}.png"
    try:
        if not image.save(str(temp), "PNG"):
            raise OSError("Could not store artwork")
        name = digest(temp) + ".png"
        target = library.art / name
        if target.exists() and digest(target) != digest(temp):
            raise OSError("Cached artwork failed verification")
        temp.replace(target)
        library.execute("DELETE FROM item_artwork_source WHERE item=?", (item,))
        library.execute("UPDATE item SET artwork=?,artwork_name=? WHERE id=?",
                        (name, display_name or path.name, item))
    finally:
        temp.unlink(missing_ok=True)
