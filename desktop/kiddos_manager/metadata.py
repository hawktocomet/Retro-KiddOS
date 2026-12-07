"""Bounded local metadata and opt-in TMDB poster lookup."""
import json
import os
from pathlib import Path
import re
from time import monotonic
from urllib.error import HTTPError
from urllib.parse import urlencode
from urllib.request import HTTPRedirectHandler, Request, build_opener
from uuid import uuid4
from xml.etree import ElementTree

from .artwork import store_image

YEAR = re.compile(r"^(.+?)[ ._-]*\s*[\[(]?((?:18|19|20)\d{2})[\])]?\s*$")
POSTER = re.compile(r"/[A-Za-z0-9_-]{1,120}\.(jpg|png)\Z")


def local_title(path):
    sidecar = path.with_suffix(".nfo")
    if not sidecar.is_file():
        return None
    with sidecar.open("rb") as stream:
        data = stream.read(128 * 1024 + 1)
    if len(data) > 128 * 1024 or b"<!" in data:
        raise ValueError("Unsupported metadata sidecar")
    try:
        root = ElementTree.fromstring(data)
    except ElementTree.ParseError as error:
        raise ValueError("Invalid metadata sidecar") from error
    title = root.findtext("title", "").strip()
    return title[:200] or None


def normalize(title):
    return " ".join(re.findall(r"[^\W_]+", title.casefold()))


def matching_poster(results, query, year, kind):
    title_key, date_key = ("title", "release_date") if kind == "movie" else ("name", "first_air_date")
    hits = [entry for entry in results if normalize(entry.get(title_key) or "") == normalize(query)
            and (entry.get(date_key) or "")[:4] == year]
    if len(hits) != 1 or not POSTER.fullmatch(hits[0].get("poster_path") or ""):
        return None
    return hits[0]["poster_path"]


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


class MoviePosters:
    def __init__(self, token=None):
        self.token = token if token is not None else os.environ.get("KIDDOS_TMDB_TOKEN")
        self.opener = build_opener(NoRedirect())
        self.retry_at = 0

    def read(self, url, limit, token=None):
        headers = {"User-Agent": "KiddOS-Media-Manager/0.1"}
        if token:
            headers["Authorization"] = f"Bearer {token}"
        try:
            with self.opener.open(Request(url, headers=headers), timeout=8) as response:
                data = response.read(limit + 1)
        except HTTPError as error:
            if error.code == 429:
                retry = error.headers.get("Retry-After", "")
                self.retry_at = monotonic() + (max(60, int(retry)) if retry.isdecimal() else 60)
            raise ValueError(f"TMDB returned HTTP {error.code}; manual artwork is available.") from None
        except OSError:
            raise ValueError("TMDB is unavailable; manual artwork is available.") from None
        if len(data) > limit:
            raise ValueError("TMDB response exceeded the download limit.")
        return data

    def fill(self, library, item_id, title=None):
        row = library.item(item_id)
        kind = {"movie": "movie", "season": "tv"}.get(row["kind"])
        if not self.token or not kind or row["artwork"] or monotonic() < self.retry_at:
            return False
        match = YEAR.match(title or row["group_name"] or row["title"])
        if not match:
            return False
        query, year = match.groups()
        query = " ".join(query.replace(".", " ").replace("_", " ").split())[:160]
        key = "primary_release_year" if kind == "movie" else "first_air_date_year"
        parameters = urlencode({"query": query, key: year, "include_adult": "false"})
        result = json.loads(self.read(f"https://api.themoviedb.org/3/search/{kind}?{parameters}",
                                      1024**2, self.token))
        if result.get("total_pages", 0) != 1:
            return False
        poster = matching_poster(result.get("results", []), query, year, kind)
        if not poster:
            return False
        temporary = library.temp / f"poster-{uuid4().hex}{Path(poster).suffix}"
        try:
            temporary.write_bytes(self.read("https://image.tmdb.org/t/p/w500" + poster, 8 * 1024**2))
            store_image(library, item_id, temporary, "TMDB")
            return True
        finally:
            temporary.unlink(missing_ok=True)
