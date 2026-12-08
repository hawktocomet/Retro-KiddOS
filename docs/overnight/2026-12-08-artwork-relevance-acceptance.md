# Artwork relevance correction — live acceptance

**Branch:** `ux/dynamic-managed-devices-2026-12-08`
**Status:** Partial acceptance. Game, music and TV provider results were live
retrieved, visually checked in Qt and persisted. TMDB movie retrieval remains
unverified live because this Arch user has not configured a private TMDB token.

## Scope and method

The test created a disposable SQLite library and synthetic metadata-only files;
it did not contain ROMs, films, music or episodes. The provider fetched cover
images only. The harness used the actual `ArtworkProviders`, real HTTPS
requests, Qt image decoding, `ArtworkMatchDialog`, its **Use selected artwork**
button, persisted artwork and attribution, and a reopened library. All ten
screenshots were visually inspected against the source title shown in the
dialog. A second item reused Bubble Bobble artwork without a third download.

The complete sanitized request, redirect and response evidence is in
[`2026-12-08-artwork-live-evidence.json`](2026-12-08-artwork-live-evidence.json).
It redacts authorization values, omits URL query strings, records image and
screenshot SHA-256 values, and contains no image bytes or credentials.

## Live title relevance

| Source shown in Qt | Provider result | Visual review | Screenshot |
|---|---|---|---|
| `bublbobl.zip` | Bubble Bobble (Japan, Ver 0.1) | Correct Bubble Bobble box art | [game-bublbobl.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/game-bublbobl.png) |
| `twinbee.zip` | TwinBee (ROM version) | TwinBee promotional artwork; the repository image is a Bubble System/TwinBee page collage rather than a conventional retail box | [game-twinbee.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/game-twinbee.png) |
| `tmnt.zip` | Teenage Mutant Ninja Turtles (World 4 Players, version X) | Correct TMNT arcade artwork | [game-tmnt.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/game-tmnt.png) |
| `sailormn.zip` | Pretty Soldier Sailor Moon (ver. 95_03_22B, Europe) | Correct Sailor Moon arcade promotional artwork | [game-sailormn.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/game-sailormn.png) |
| The Beatles — Abbey Road | Abbey Road, tagged MusicBrainz release ID | Correct zebra-crossing cover | [music-album-1.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/music-album-1.png) |
| Pink Floyd — The Dark Side of the Moon | The Dark Side of the Moon, tagged MusicBrainz release ID | Correct prism cover | [music-album-2.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/music-album-2.png) |
| Michael Jackson — Thriller | Thriller, known MusicBrainz release ID | Correct Thriller cover | [music-album-3.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/music-album-3.png) |
| Friends — Season 1 | Friends — Season 1 (1994) | Title-specific collage with the Friends wordmark; the artwork is lower quality than a standard show poster | [tv-season-1.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/tv-season-1.png) |
| Breaking Bad — Season 1 | Breaking Bad — Season 1 (2008) | Correct season poster | [tv-season-2.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/tv-season-2.png) |
| Stranger Things — Season 4 | Stranger Things — Season 4 (2016) | Correct season poster | [tv-season-3.png](../../build/ux-acceptance/live-artwork-relevance/20261208-162913/tv-season-3.png) |

The Qt dialog displayed the source title beside each live preview. Each image
decoded to a non-empty Qt image, the real selection button accepted the chosen
match, and the converted PNG plus provider attribution remained available
after reopening the disposable library. Screenshot hashes are recorded in the
JSON evidence. Cover images and screenshots are retained only in the ignored
local `build/ux-acceptance/live-artwork-relevance/20261208-162913/` folder;
the commit contains hashes and URLs, not third-party image copies.

## HTTP and cache observations

- Libretro returned HTTP 200 `image/png` for all four exact arcade box-art
  paths: Bubble Bobble 527,566 bytes; TwinBee 229,474 bytes; TMNT 567,675
  bytes; Sailor Moon 805,531 bytes. The same-host final URLs matched the
  requested Libretro image paths.
- Cover Art Archive redirected each release request with HTTP 307, then
  Internet Archive with HTTP 302, then returned HTTP 200 `image/jpeg`:
  Abbey Road 96,949 bytes; The Dark Side of the Moon 15,754 bytes; Thriller
  63,455 bytes. Qt decoded all three.
- TVmaze search and season metadata returned HTTP 200. The three season image
  downloads returned HTTP 200 `image/jpeg`: Friends 213,808 bytes; Breaking
  Bad 368,063 bytes; Stranger Things 1,120,046 bytes.
- The final live MusicBrainz title/artist search for Thriller returned HTTP
  200 with a 6,220-byte JSON response. Multiple exact album releases were
  shown as ambiguous choices. Two Cover Art Archive images returned HTTP 404
  and were excluded; the selected release returned the actual Thriller cover.
  An earlier run had received HTTP 503, confirming that provider outages are
  surfaced and the retry path is useful.
- The final run recorded 24 successful HTTP 200 direct-provider responses.
  Cover Art Archive returned HTTP 200 for eight images and HTTP 404 for two
  candidates. Each successful CAA image followed HTTP 307 then 302 redirects.

## Not yet accepted live

TMDB requires a user API Read Access Token. No token was present in this
account's operating-system keyring, so the harness did not make movie API
requests and did not produce movie screenshots. The mocked regression confirms
that movie matching sends the token only in a TLS Bearer header, requires an
exact normalized title and year, rejects a missing poster path, and leaves
duplicate exact editions for user choice. That is not live provider acceptance.

To complete movie acceptance:

1. Sign in to TMDB, open account **Settings → API**, apply for a developer API
   key, accept TMDB's terms and copy the **API Read Access Token**.
2. Launch KiddOS Media Manager as the ordinary Arch user and open
   **Settings → Artwork provider settings…**. Paste the token and save it to
   the OS keyring. Do not put it in a support message, shell command or Git.
3. In that same user session, run:

   ```sh
   PYTHONPATH=desktop QT_QPA_PLATFORM=offscreen \
     build/phase5-arch/venv/bin/python tools/desktop/live_artwork_acceptance.py
   ```

   With a saved token, the harness tests The Matrix (1999), Jurassic Park
   (1993), and The Lord of the Rings: The Fellowship of the Ring (2001), then
   captures their Qt dialogs and persists their posters in a disposable
   library. The token remains in the operating-system keyring.

ScreenScraper remains an optional arcade fallback and was tested with
deterministic fixtures only; no developer credentials were configured for a
live request. Current cases were satisfied by Libretro. If ScreenScraper
fallback acceptance is needed, configure its developer ID/password in the
same settings dialog and run separate live cases.

## Regression evidence

Deterministic provider tests cover exact movie title/year matching, ambiguous
movies, arcade aliases and unresolved short names, ScreenScraper box-art then
flyer preference, TV season selection, secure credential storage, cache
expiration, manual artwork preservation, generic image-host rejection and
friendly HTTP errors. Qt tests exercise import, confident auto-apply, manual
match choice, corrected search, no-match feedback, playlist artwork and sync.

The full desktop suite ran on Arch with temporary libraries and SSD-backed
scratch: **86 tests passed with 4 expected skips**. The skips were the
opt-in exFAT service and Qt mounts, the optional transfer over 4 GiB, and the
Windows-only junction case. Dynamic-device, artwork GUI, synchronization,
recovery, SMB-path and mocked Windows-adapter regressions passed.

```sh
PYTHONPATH=desktop QT_QPA_PLATFORM=offscreen \
  KIDDOS_TEST_FFMPEG="$(command -v ffmpeg)" \
  build/phase5-arch/venv/bin/python -m unittest discover -s desktop/tests -v

PYTHONPATH=desktop QT_QPA_PLATFORM=offscreen \
  KIDDOS_TEST_FFMPEG="$(command -v ffmpeg)" \
  build/phase5-arch/venv/bin/python -m unittest desktop.tests.test_artwork_gui -v
```

No owner's media library, SMB share, physical SD card, handheld, firmware or
factory image was accessed or changed. Windows packaging and physical
acceptance remain deferred; the shared Python/PySide6 provider code keeps
platform-specific credential storage behind the OS keyring library.
