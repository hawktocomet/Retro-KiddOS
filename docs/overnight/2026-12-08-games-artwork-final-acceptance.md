# Games Artwork — Final Implementation and Acceptance

**Date:** 2026-12-08
**Branch:** `ux/dynamic-managed-devices-2026-12-08`
**Scope:** Games only. Movies, TV and Music provider behavior was preserved.

## Owner acceptance defect and root cause

The Games checkpoint guessed Libretro image URLs from the imported ROM stem,
for example `Named_Boxarts/Bubble Bobble.png`. Libretro stores the actual
artwork filenames in its repository index and commonly includes region,
revision or release details in those names. The guessed paths did not exist.

The previous URL construction was independently reproduced against the live
Libretro host. The four owner-reported Game Boy URLs all returned HTTP 404:

| ROM filename | Guessed image path | Live result |
|---|---|---:|
| `Bubble Bobble.gb` | `Bubble Bobble.png` | 404 |
| `BurgerTime Deluxe.gb` | `BurgerTime Deluxe.png` | 404 |
| `Catrap.gb` | `Catrap.png` | 404 |
| `Tetris.gb` | `Tetris.png` | 404 |

The old automated acceptance did not detect this. It used selected synthetic
filenames whose regional suffixes happened to match Libretro's naming scheme,
and its Game Boy case was not one of the reported plain-name ROMs. It also
used an optional Skyscraper/TheGamesDB path for a separate manual-query case.
The tests proved that a guessed URL could work for those fixtures; they did
not prove that ordinary ROM stems resolve to the repository's actual files.

## Implementation

- Individual game imports first inspect an adjacent `gamelist.xml`. Matching
  accepts EmulationStation relative paths, file URLs, local absolute paths,
  Linux-mounted shares and native Windows path forms. XML is bounded and
  entity declarations are rejected. Paths are normalized without probing
  every entry on a network share; only a selected image is resolved and
  validated. Escapes, missing images, malformed XML and ambiguous entries fail
  closed. A valid image is previewed through Qt and copied into the existing
  shared artwork cache. No online request is made when that artwork exists.
- When local artwork is unavailable, the provider loads the selected
  Libretro repository's recursive GitHub tree and indexes only valid
  `Named_Boxarts/*.png` blobs. It downloads the exact encoded path returned by
  that index; it no longer invents image filenames. Filtered indexes persist
  in the library database for 30 days. On a provider failure, a validated
  stale index can be used for up to one year, with the offline status shown.
  Truncated indexes, oversized responses, rate limits and image failures are
  reported without treating them as a successful match.
- All eight cartridge mappings are implemented: GB, GBC, GBA, NES, SNES,
  Genesis/Mega Drive, NGP and NGPC. Search applies exact canonical, basic
  normalized, improved normalized, then user-reviewed fuzzy matching. Region
  tags include USA/US, Europe/EU, Japan/JP and World. A source region is
  preferred when present; otherwise a stable USA/Europe, USA, World, Europe,
  Japan preference is used. Base releases outrank tagged beta/prototype/demo
  entries. Fuzzy matches and improved-normalization identity conflicts are
  never auto-selected. Candidate results retain their complete indexed names
  and regional/revision details.
- Arcade imports retain the documented ArcadeDB exact MAME set lookup. It
  returns a provider-associated flyer first and its title image as fallback.
  The default workflow requires no ScreenScraper credentials or external
  scraper executable. Human-title searches use the editable result chooser;
  FBNeo artwork matching does not claim that an MAME ROM is FBNeo-compatible.
- The shared PySide6 dialog submits the edited text to the provider and
  supports both Enter and **Search artwork**. It keeps zero-result and network
  failure status visible, presents real preview images, and lets the user
  select or cancel without replacing existing artwork. Movie, TV and Music
  provider methods were not rewritten. No new dependency was added.

## Live Qt acceptance

The opt-in acceptance test used a brand-new temporary SQLite library, a
disposable device profile, synthetic cartridge headers and synthetic arcade
ZIP placeholders. It made real online requests to GitHub/Libretro and
ArcadeDB. No ROM content was uploaded or used. The actual desktop widgets
performed each import, artwork search, result review where needed, image save,
Qt decoding, device assignment and source digest check.

| System | Live GUI sources | Result |
|---|---|---|
| Game Boy | `Bubble Bobble.gb`, `BurgerTime Deluxe.gb`, `Catrap.gb`, `Tetris.gb` | All four retrieved actual Libretro box art automatically; each was saved, rendered and assigned. |
| Game Boy Color | `Microsoft Entertainment Pack.gbc`; noisy Link's Awakening DX filename | Manual search surfaced the actual “Microsoft - The Best of Entertainment Pack” candidates for selection; Link's Awakening matched automatically. |
| Game Boy Advance | Noisy/revision-tagged `Metroid Fusion` | Retrieved actual indexed box art. |
| NES | Noisy/revision-tagged `Super Mario Bros.` | Retrieved actual indexed box art. |
| SNES | Region/language-tagged `Super Metroid` | Retrieved actual indexed box art. |
| Genesis / Mega Drive | Region/revision-tagged `Sonic The Hedgehog` | Preserved the `genesis` alias and retrieved actual indexed box art. |
| Neo Geo Pocket | `Samurai Shodown! - Pocket Fighting Series` | Retrieved actual indexed box art. |
| Neo Geo Pocket Color | `Sonic The Hedgehog - Pocket Adventure` | Retrieved actual indexed box art. |
| Arcade | `1941.zip`, `dino.zip`, `dkong.zip`, `ffight.zip`, `galaga.zip`, `mshvsf.zip`, `bublbobl.zip` | All seven short names resolved through live ArcadeDB metadata and artwork. Bubble Bobble resolved as “Bubble Bobble (Japan, Ver 0.1)”. |

All 19 test items were saved in the isolated library and assigned to the
disposable handheld profile. Source fixture digests were unchanged. Actual
Libretro indexes were fetched cold, then recovered from the persistent cache
after the application/provider instance was restarted. Existing acquired art
was reused without a new index or artwork request. The manual-search dialog
rendered a downloaded result preview before selection. Application-level
network failure, zero results and cancellation were separately exercised
through actual Qt import/dialog interactions.

An additional read-only GUI run imported `Bubble Bobble.gb` and `Tetris.gb`
from the owner's mounted collection while the artwork provider network was
blocked. Both used their local `gamelist.xml` artwork, decoded it in Qt, and
were assigned in the disposable library. That run completed in 1.8 seconds
after changing XML source matching to avoid a remote filesystem probe for
every listed ROM. Original source files, artwork and gamelists were not
changed. The screenshot containing the owner's existing artwork is local-only.

## Independent collection and filename benchmarks

The read-only collection audit matched each direct ROM filename to the
adjacent gamelist path and checked that the associated image exists inside its
collection. This is a path/existence check; it is not a bulk Qt image decode
or an online retrieval result.

| Collection | ROMs | Existing gamelist image files |
|---|---:|---:|
| GB | 501 | 501 |
| GBC | 555 | 555 |
| GBA | 259 | 259 |
| NES | 152 | 147 |
| SNES | 279 | 279 |
| Genesis / Mega Drive | 84 | 84 |
| FBNeo | 200 | 200 |
| **Total** | **2,030** | **2,025** |

The independent Libretro filename benchmark used the owner's basic and
improved normalization rules against the six cartridge collections with
available indexes. Improved hits are additional titles found only after
basic matching:

| System | ROMs | Basic matches | Additional improved matches | Staged matches | Unmatched | Multiple indexed paths | Identity conflicts needing review |
|---|---:|---:|---:|---:|---:|---:|---:|
| GB | 501 | 425 | 42 | 467 | 34 | 181 | 0 |
| GBC | 555 | 482 | 33 | 515 | 40 | 191 | 2 |
| GBA | 259 | 238 | 10 | 248 | 11 | 184 | 0 |
| NES | 152 | 137 | 8 | 145 | 7 | 145 | 8 |
| SNES | 279 | 243 | 12 | 255 | 24 | 191 | 1 |
| Genesis | 84 | 80 | 2 | 82 | 2 | 72 | 0 |
| **Total** | **1,830** | **1,605** | **107** | **1,712** | **118** | **964** | **11** |

Basic matching covers 87.7%; staged basic-plus-improved matching covers 93.6%.
The 964 multiple-path cases include regional/revision variants, which the
matcher ranks using source region and edition information. The 11 improved
normalization collisions are review-only. These are filename-to-index
candidate counts, not verified downloads; only the 19 GUI cases above were
downloaded, decoded and selected in this acceptance run.

## Verification and evidence

Full deterministic Arch regression:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop KIDDOS_TEST_FFMPEG=/usr/bin/ffmpeg \
  build/phase5-arch/venv/bin/python -m unittest discover -s desktop/tests -v
```

Result: **113 tests passed; 7 opt-in or platform-specific cases skipped.**
The default run includes the existing dynamic device, library, preparation,
credential, GUI, platform-adapter and synchronization regressions. The live
online and owner-mounted collection cases are opt-in and were run separately.

Live synthetic-ROM GUI acceptance:

```sh
KIDDOS_LIVE_GAME_ARTWORK=1 QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop \
KIDDOS_GAME_ARTWORK_EVIDENCE_DIR=build/games-artwork-final-acceptance/screenshots \
  build/phase5-arch/venv/bin/python -m unittest \
  desktop.tests.test_game_artwork_live_gui.LiveGameArtworkQtAcceptance.test_live_qt_import_review_cache_restart_and_assignment_across_all_nine_systems -v
```

Read-only local-gamelist GUI acceptance was also run with
`KIDDOS_OWNER_NAS_ROM_DIR` pointing to the already-mounted ROM collection and
`KIDDOS_OWNER_NAS_GAMES=1`. The test blocks provider network calls. The live
failure/no-result/cancel dialog case also passed separately.

Qt screenshots were visually inspected. They and the JSON run results remain
in the ignored local directory `build/games-artwork-final-acceptance/screenshots/`:

- `bubble-bobble-library-result.png` — source title beside the downloaded
  Game Boy cover in the real library view.
- `manual-game-title-search.png` — corrected query, ranked candidates and
  actual retrieved artwork preview before selection.
- `restarted-persisted-game-artwork.png` — artwork still present after opening
  the same disposable database with a new application/provider instance.
- `owner-gamelist-example.png` — read-only local artwork discovery from the
  mounted collection. Do not redistribute this owner-library screenshot.

Screenshots are intentionally not committed: they contain commercial cover
artwork and one includes the owner's existing collection artwork. The
acceptance test and this report are committed; no source media or artwork was
uploaded.

## Owner launch and acceptance

These commands create a separate detached worktree at the Games checkpoint and
a new disposable library. They leave the development checkout and the owner's
existing Media Manager library untouched. Run them from the Arch workstation
where the project virtual environment is available:

```sh
cd /home/hawk/Projects/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch
acceptance_root="$(mktemp -d "$HOME/KiddOS-Games-Acceptance.XXXXXX")"
git fetch origin ux/dynamic-managed-devices-2026-12-08
git worktree add --detach "$acceptance_root/source" FETCH_HEAD
acceptance_library="$acceptance_root/library"
PYTHONPATH="$acceptance_root/source/desktop" \
  /home/hawk/Projects/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch/build/phase5-arch/venv/bin/python \
  "$acceptance_root/source/desktop/main.py" --library "$acceptance_library"
```

In the application, import individual ROMs from a local folder or mounted
share, review the automatically found box art, and assign selected games to a
disposable managed-device profile. To check persistence, close the application
and rerun the final three command lines in the same shell. This review does
not require or write to an SD card. The temporary library remains available in
`$acceptance_library` for that session.

## Limits and safety

- Hash-based game identification was not tested; synthetic cartridge headers
  do not prove a commercial ROM hash match.
- The 118 unmatched filenames need a corrected manual title, a suitable local
  image or a future provider entry. Fuzzy results require explicit selection.
- Seven ArcadeDB sets were live-tested; this does not guarantee a result for
  every arcade set or prove FBNeo compatibility.
- Windows physical acceptance was not performed. The shared path handling
  uses platform-aware `pathlib`; existing mocked Windows path and executable
  discovery tests passed. No new platform-specific dependency was added.
- No Movies, TV or Music behavior, physical SD card, owner's Media Manager
  database, credential store, handheld, firmware or factory image was accessed
  or changed.
