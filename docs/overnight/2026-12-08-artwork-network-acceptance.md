# Artwork and network-source acceptance — 2026-12-08

> **Historical report:** this records the earlier preview-only acceptance and
> the Openverse implementation that was later found to return irrelevant
> images. Openverse was removed from automatic cover acquisition. Use the
> [artwork relevance correction report](2026-12-08-artwork-relevance-acceptance.md)
> for the current provider behavior and evidence.

**Branch:** `ux/dynamic-managed-devices-2026-12-08`
**Test scope:** live artwork retrieval and Qt rendering, SMB-style source references, shared library and cross-platform core behavior.

## Automated results

The complete desktop suite ran with FFmpeg and FFprobe from the Arch host:

```sh
PYTHONPATH=desktop QT_QPA_PLATFORM=offscreen KIDDOS_TEST_FFMPEG=/usr/bin/ffmpeg \
  build/arch-ux-venv/bin/python -m unittest discover -s desktop/tests -v
```

**75 tests ran: 71 passed and 4 skipped.** The skips were the two opt-in
exFAT service/Qt suites (no disposable loop mount was available), the optional
transfer larger than 4 GiB, and the Windows-only junction test. The only exFAT
volume mounted in the host session was the physical KiddOS GAMES volume; it was
left untouched. Earlier service and Qt exFAT acceptance on a disposable,
regular-file-backed image remains recorded in the [exFAT report](2026-12-08-ux-exfat-acceptance.md).

The actual Qt widget tests use a temporary library and synthetic media with
mocked provider responses. They cover ROM, movie, music-track and TV-season
imports; image previews and ambiguous selection; correcting a movie query;
editing show and season metadata; no-match and network-error behavior; manual
artwork selection; cached image reuse and attribution; inferred editable TV
show/season defaults from standard folder names; playlist artwork from track
covers; and synchronization of all four categories to a disposable directory.
A separate full media integration suite covers recovery, incremental updates
and preservation on simulated storage.

Network-source tests use disposable directories representing mounted shares.
FFmpeg reads and prepares a synthetic video from that path, the original hash
remains unchanged, and the local library stores the original path rather than a
copy. A disconnected direct-compatible source produces a reconnect message.
`PureWindowsPath` tests cover UNC and mapped-drive path forms; mocked Windows
tests cover `.exe` media-tool lookup and backup flushing. These are not actual
SMB server tests or Windows runtime acceptance.

The application was also launched with `--smoke` and a temporary library. Smoke
mode now disables removable-volume enumeration, so this launch did not inspect
the mounted physical card.

## Live artwork preview defect and correction

The acceptance run reproduced the physical report against Openverse's live
thumbnail service. For the same Metropolis poster URL, the previous request
header `Accept: image/*` returned **HTTP 406** with
`{"detail":"Could not satisfy the request Accept header."}`. The provider
returned **HTTP 200, image/jpeg** for that URL with `Accept: */*`. Artwork
downloads now use that provider-compatible header and validate the returned
image signature before accepting any bytes.

The preview pipeline now tries the preview URL and then the full image URL,
decodes provider bytes with `QImageReader`, writes a normalized PNG for reliable
Qt display, and gives understandable messages for unavailable images. The
image dialog puts previewable results first. TV-season results preview their
season image rather than an unrelated show-level image when season art exists.
HTTPS same-host redirects remain supported; cross-host redirect targets remain
rejected. The real Cover Art Archive check followed its 307 and 302 redirects
to an Internet Archive image and returned HTTP 200.

The opt-in harness uses real provider searches, image downloads and the actual
`ArtworkMatchDialog` and `MainWindow` acquisition worker, with only a temporary
SQLite library and synthetic media metadata. It verified:

- Libretro: exact NES ROM-name lookup returned HTTP 200 PNG; Qt decoded
  748×1024 and rendered it in the chooser. Game artwork was selected
  automatically.
- Openverse: Metropolis search returned an attributed poster; after reproducing
  the old 406, the wildcard request returned HTTP 200 JPEG. Qt decoded
  709×1024, rendered the actual manual-selection dialog, and persisted the
  chosen result.
- Cover Art Archive: a known Abbey Road release redirected to an HTTP 200 JPEG;
  Qt decoded and rendered the cover. Tagged music artwork was selected
  automatically.
- TVmaze: Friends season search returned season-specific artwork over HTTP 200;
  Qt decoded 662×1024 and rendered the actual manual-selection dialog.
- A real TVmaze image 404 produced the parent-facing “This image is no longer
  available” retry message in the Qt dialog.
- Persisted game, movie, track and season artwork decoded after reopening the
  library. A second game reusing the cached image caused no additional image
  request.

Run the live-provider acceptance again with:

```sh
PYTHONPATH=desktop QT_QPA_PLATFORM=offscreen \
  build/arch-ux-venv/bin/python tools/desktop/live_artwork_acceptance.py
```

Screenshots and the detailed HTTP trace are retained locally under
`build/ux-acceptance/live-artwork/20261208-153551/` and
`build/ux-acceptance/live-artwork-live.log`. The screenshots contain third-party
artwork, so they are intentionally excluded from Git. The script captures a
fresh set on each run. The provider scope and limitations are described in the
[provider assessment](../desktop-artwork-and-network-sources.md).

All live checks used temporary SQLite databases and synthetic media metadata;
no ROM, film, music track, episode, owner library, or physical card was used.

## Launch and owner acceptance

Launch as the normal desktop user with the library directory already used for
the Blue registration reservation:

```sh
PYTHONPATH=desktop build/phase5-arch/venv/bin/python desktop/main.py \
  --library "$HOME/KiddOS-Media-Library"
```

The first schema-v2 launch creates and verifies
`library.sqlite3.pre-v3-*.bak`, then performs the artwork metadata migration
transactionally. A schema-v1 library first completes its existing v1-to-v2
backup and dynamic-device migration. Preserve the original library directory
and adjacent backups for rollback review.

Physical artwork acceptance remains pending. Once the owner proceeds with media
acceptance, validate automatic card recognition and retry Blue's existing
registration reservation through **My Devices → Blue → Finish registration**;
do not create a marker manually or format the card. Then use synthetic or
legally redistributable media to review the four artwork flows, correct an
ambiguous result, and sync one selected collection. Automated and live-provider
tests do not qualify physical playback, a real SMB share, Windows behavior, or
physical device safety/removal.

## Provider behavior and known limits

- Exact Libretro names and a locally installed MAME metadata lookup can produce
  confident game artwork. Repository coverage depends on exact naming.
- Openverse matches are never silently accepted because title and rights
  metadata may be uncertain; a parent reviews the image, creator, license and
  source. The app does not bundle provider artwork.
- MusicBrainz/Cover Art Archive coverage depends on local track tags or a
  successful exact album/artist lookup. Embedded artwork works offline.
- TVmaze uses season artwork when available and show artwork otherwise; same
  name shows remain selectable.
- Windows packaging, Windows GUI/SMB execution, and Windows physical removable
  media acceptance are deferred until after Christmas.
