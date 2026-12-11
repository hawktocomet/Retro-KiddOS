"""Naming helpers shared by gameplay bezel packaging and runtime generation."""

from __future__ import annotations

import re


def theme_runtime_filename(bezel_key: str, theme_name: str) -> str:
    """Map a themed source asset to a flat runtime filename.

    Source artwork remains theme-organized. The installed integrity verifier
    authorizes UI overrides as direct children of ``.kiddos-ui-assets``, so
    packaged theme variants use a flat, deterministic name.
    """
    if not re.fullmatch(r"[a-z0-9-]+", bezel_key):
        raise ValueError(f"invalid gameplay bezel key: {bezel_key!r}")
    if not re.fullmatch(r"[A-Za-z][A-Za-z0-9_-]*", theme_name):
        raise ValueError(f"invalid KiddOS theme name: {theme_name!r}")
    return f"kiddos-bezel-{bezel_key}-{theme_name.lower()}.png"
