# Artwork relevance correction — live acceptance

**Branch:** `ux/dynamic-managed-devices-2026-12-08`
**Status:** Live relevance acceptance completed for games, movies, music and TV.
Thirteen media-specific results were retrieved, selected, and persisted in a
disposable library. All final Qt screenshots were visually reviewed. The
ScreenScraper credential test itself remains owner-run and uses no real
ScreenScraper credentials in development.

## Scope and method

The live run created a disposable SQLite library and synthetic metadata-only
files; it did not contain ROMs, films, music or episodes. The provider fetched
cover images only. The harness used the actual `ArtworkProviders`, real HTTPS
requests, Qt image decoding, `ArtworkMatchDialog`, its **Use selected artwork**
button, persisted artwork and attribution, and a reopened library. The Qt
dialog showed each source title next to its provider result. The follow-up
TMDB preview correction is covered by a regression that proves the exact bytes
shown are the bytes persisted and avoids a second download during selection.

The sanitized request, redirect and response evidence is in
[`2026-12-08-artwork-live-evidence.json`](2026-12-08-artwork-live-evidence.json).
It omits URL query strings and image bytes and redacts authorization headers.
Local screenshots and image copies stay in the ignored
`build/ux-acceptance/live-artwork-relevance/` directory because they contain
third-party cover artwork; Git contains only their names and hashes.

## Live title relevance

| Source shown in Qt | Provider result | Visual review | Screenshot |
|---|---|---|---|
| `bublbobl.zip` | Bubble Bobble (Japan, Ver 0.1) | Correct Bubble Bobble box art | [game-bublbobl.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/game-bublbobl.png) |
| `twinbee.zip` | TwinBee (ROM version) | Authentic TwinBee/Bubble System promotional page collage, not a retail box | [game-twinbee.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/game-twinbee.png) |
| `tmnt.zip` | Teenage Mutant Ninja Turtles (World 4 Players, version X) | Correct Konami arcade artwork | [game-tmnt.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/game-tmnt.png) |
| `sailormn.zip` | Pretty Soldier Sailor Moon (ver. 95_03_22B, Europe) | Correct Sailor Moon arcade artwork | [game-sailormn.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/game-sailormn.png) |
| The Beatles — Abbey Road | Abbey Road, tagged MusicBrainz release ID | Correct zebra-crossing cover | [music-album-1.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/music-album-1.png) |
| Pink Floyd — The Dark Side of the Moon | The Dark Side of the Moon, tagged MusicBrainz release ID | Correct prism cover | [music-album-2.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/music-album-2.png) |
| Michael Jackson — Thriller | Thriller, MusicBrainz release match | Correct Thriller cover; multiple releases remained selectable | [music-album-3.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/music-album-3.png) |
| Friends — Season 1 | Friends — Season 1 (1994) | Show-specific collage with Friends wordmark; lower quality than a standard poster | [tv-season-1.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/tv-season-1.png) |
| Breaking Bad — Season 1 | Breaking Bad — Season 1 (2008) | Correct season poster | [tv-season-2.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/tv-season-2.png) |
| Stranger Things — Season 4 | Stranger Things — Season 4 (2016) | Correct season poster | [tv-season-3.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/tv-season-3.png) |
| The Matrix (1999) | The Matrix (1999), TMDB movie 603 | Official Matrix poster | [movie-film-1.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/movie-film-1.png) |
| Jurassic Park (1993) | Jurassic Park (1993), TMDB movie 329 | Official Jurassic Park poster | [movie-film-2.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/movie-film-2.png) |
| The Lord of the Rings: The Fellowship of the Ring (2001) | Fellowship of the Ring (2001), TMDB movie 120 | Official Fellowship poster | [movie-film-3.png](../../build/ux-acceptance/live-artwork-relevance/20261208-174415/movie-film-3.png) |

For all thirteen cases, Qt decoded the live preview, the actual selection button
accepted the selected result, and the resulting local PNG and provider credit
survived reopening the isolated library. The evidence JSON records the matched
title, image URL, persisted image hash, dimensions and screenshot name.

## HTTP, persistence and caching

- All 34 direct-provider responses were HTTP 200. They included Libretro game
  box art, MusicBrainz and TVmaze metadata, season artwork, TMDB movie matches,
  and the three TMDB poster downloads.
- The movie posters matched the imported title and year and were linked to
  official TMDB movie records. Qt previews rendered at 500×750. Their saved
  image hashes are `981e5dcc2a4f15b9704c01ebe4a45a78caf9ee1265df9e31a1cc20ca246a9324`
  (Matrix), `96d8d234adb1c7b9d21d58f909915a33a6beb0a45243289687a36ed4e94b4e33`
  (Jurassic Park), and `61840648436f3c94654ca2b28ee32f1fb3c7f21b612cbaa3af9ad1825f25f9a8`
  (Fellowship of the Ring).
- Cover Art Archive returned nine successful image responses and one HTTP 404
  candidate; failed candidates were excluded. Successful downloads followed
  same-provider HTTPS redirects.
- Reusing the saved Matrix poster for another item used the same cached asset:
  the evidence records two image requests before and after the reuse, with no
  additional request. The two initial requests were the preview and pre-fix
  save. The current regression verifies the follow-up fix uses the previewed
  bytes for saving, so selection does not fetch a different second image.
- TMDB authorization values were redacted from HTTP evidence. URL query strings
  are omitted, and no credential values or image bytes are committed.

## ScreenScraper credential settings

Settings now distinguishes the ScreenScraper application developer ID/password
required by the API from the optional personal member login. Password inputs
are masked, values are saved only through the operating-system keyring, the
connection check runs asynchronously, and the displayed status never contains
credentials or raw provider errors. The check sends only values entered in the
open dialog; it does not read saved keyring entries. Application credentials
are verified using `ssinfraInfos.php`; when both personal account fields are
entered, `ssuserInfos.php` checks that login too. Separate removal options are
available for application and personal credentials.

ScreenScraper auth behavior was tested only with synthetic values and mocked
responses. The owner will enter real credentials and run **Test ScreenScraper
connection** in Settings. No ScreenScraper account data was read or tested.
The provider documents the developer ID/password and `softname` parameters,
and the optional `ssid` / `sspassword` fields on its
[official Web API documentation](https://www.screenscraper.fr/webapi2.php).

## Regression evidence

The full desktop suite ran with temporary libraries, SSD-backed scratch, and
`PYTHON_KEYRING_BACKEND=keyring.backends.null.Keyring`, preventing tests from
reading real credential-store entries: **97 tests passed with four expected
skips**. The skipped cases require disposable exFAT mounts, a transfer above
4 GiB, or Windows junction support. The ScreenScraper tests cover developer-only
and developer-plus-member checks, safe network/authentication failures,
partial credentials, Qt button interaction, masked fields, credential update
and removal, and a mocked Windows Credential Manager backend.

```sh
PYTHON_KEYRING_BACKEND=keyring.backends.null.Keyring \
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop \
KIDDOS_TEST_FFMPEG="$(command -v ffmpeg)" \
build/phase5-arch/venv/bin/python -m unittest discover -s desktop/tests -v
```

No owner's media library, SMB share, physical SD card, handheld, firmware or
factory image was accessed or changed. Windows packaging and physical
acceptance remain deferred; credential storage uses the existing cross-platform
keyring abstraction, including its Windows Credential Manager backend.
