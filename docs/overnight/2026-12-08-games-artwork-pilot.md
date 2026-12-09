# Games Artwork Pilot — Phase 1 Acceptance

> **Superseded by owner acceptance failure.** This checkpoint's automated
> report did not prove ordinary ROM filename matching. The live test used
> selected synthetic filenames and a Skyscraper fallback, so it missed that
> the Libretro provider guessed filenames instead of consulting the repository
> index. See the [final Games acceptance report](2026-12-08-games-artwork-final-acceptance.md)
> for the reproduced 404s and corrected, indexed implementation.

**Date:** 2026-12-08
**Branch:** `ux/dynamic-managed-devices-2026-12-08`
**Scope:** Games only. Movie, TV and music provider implementations were not
rewritten.

## Result

The games pilot passed live online Qt acceptance across every current KiddOS
gaming system. The test exercised the real shared-library import workflow,
platform selection, artwork lookup, image decoding, persistence, assignment to
a newly created disposable handheld profile, and source-file preservation.
No real ROM content was used: cartridge files contain only synthetic platform
headers and arcade ZIPs contain synthetic placeholder data.

The previous `bublbobl.zip` failure is resolved for the intended workflow:
select Arcade as the system, import the ROM, and the exact MAME set name is
looked up in ArcadeDB. The returned game title and authentic arcade flyer are
shown and retained in the shared library. Arcade searches no longer depend on
guessing a Libretro image filename. Corrected titles entered in **Search
artwork** are passed through as explicit provider queries rather than being
replaced by the inferred ROM stem.

## Provider design

| Role | Implementation |
|---|---|
| Console fast path | Exact Libretro `Named_Boxarts` paths for GB, GBC, GBA, NES, SNES, Mega Drive/Genesis, NGP and NGPC. Credential-free. |
| Arcade identification/art | Exact MAME short-name lookup through ArcadeDB. Its authentic promotional flyer is preferred, with the provider title image as fallback. Provider attribution is retained. |
| Optional all-system fallback | Maintained Skyscraper executable, when present on `PATH` or supplied by `KIDDOS_SKYSCRAPER`. Per-ROM only; console uses TheGamesDB and arcade uses ArcadeDB. It is not required for ordinary retrieval. |
| Optional legacy fallback | Existing configured ScreenScraper provider remains available but is not required. KiddOS does not obtain or reuse developer credentials from another application. |

Skyscraper is invoked with an isolated temporary config/cache and the selected
source path. Only the selected ROM's `cover` resource is accepted. Temporary
configuration, cache and profile directories are removed after the lookup;
the original source is never modified. KiddOS retains its cross-platform
Python/PySide core. The optional Skyscraper process is discovered at runtime;
this pilot does not bundle it. The upstream project documents Linux and Windows
build support and is licensed GPL-3.0. TheGamesDB currently documents a
1,000-request-per-IP monthly limit; its service policy may require a personal
API key for higher limits. Such a key is not needed or included in KiddOS.

The shared Qt artwork chooser now has an editable query, **Search artwork**
button and Enter submission. It shows progress, provider failures and zero
results inline, presents selectable candidates with preview/source details,
and preserves current/manual art when a search fails or is cancelled.

## Nine-system coverage matrix

| KiddOS system | Example imported source | Live result | Provider | Notes |
|---|---|---|---|---|
| Game Boy | `Kirby's Dream Land (USA, Europe).gb` | Retrieved and selected | Libretro | Synthetic header only; exact name artwork path. |
| Game Boy Color | `Legend of Zelda, The - Link's Awakening DX (USA, Europe) (SGB Enhanced) (GB Compatible).gbc` | Retrieved and selected | Libretro | Exercises noisy region/compatibility tags. |
| Game Boy Advance | `Metroid Fusion (USA).gba` | Retrieved and selected | Libretro | Also searched through the Qt dialog and retrieved through live Skyscraper/TheGamesDB fallback. |
| NES | `Super Mario Bros. (World).nes` | Retrieved and selected | Libretro | Synthetic header only. |
| SNES | `Super Metroid (Japan, USA) (En,Ja).sfc` | Retrieved and selected | Libretro | Synthetic placeholder; does not establish ROM identification or hash matching. |
| Mega Drive / Genesis | `Sonic The Hedgehog (USA, Europe).md` | Retrieved and selected | Libretro | `genesis` platform alias preserved. |
| Neo Geo Pocket | `Samurai Shodown! - Pocket Fighting Series (Japan, Europe) (En,Ja).ngp` | Retrieved and selected | Libretro | Exercises region tags. |
| Neo Geo Pocket Color | `Sonic The Hedgehog - Pocket Adventure (World).ngc` | Retrieved and selected | Libretro | Exercises color-system mapping. |
| Arcade | `bublbobl.zip`, `twinbee.zip`, `tmnt.zip`, `sailormn.zip` | Four titles and artworks retrieved and selected | ArcadeDB | Exact set-name matching; result titles: Bubble Bobble, TwinBee, Teenage Mutant Ninja Turtles, Sailor Moon. |

All 12 imported records were assigned to the disposable test handheld. Qt
successfully decoded each selected image; each source digest matched its
pre-import digest. The live run used no stored credentials or keyring access.

The GUI regression suite also exercises manually corrected search terms,
Enter/button submission, no-result handling, provider failure feedback,
manual image fallback, cache reuse and preserving existing artwork. The
corrected-search workflow is deterministic in these regression cases; the live
Skyscraper query additionally proves a manual title reaches its real backend.

## Evidence and verification

Automated/live commands used the project's disposable Arch venv and an
offscreen Qt platform:

```sh
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop \
  build/phase5-arch/venv/bin/python -m unittest \
  desktop.tests.test_artwork_providers desktop.tests.test_artwork_gui -v

QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop \
KIDDOS_TEST_FFMPEG="$(command -v ffmpeg)" \
  build/phase5-arch/venv/bin/python -m unittest discover -s desktop/tests -v

TMPDIR="$PWD/build/artwork-pilot-20261208/tmp" \
QT_QPA_PLATFORM=offscreen PYTHONPATH=desktop \
KIDDOS_LIVE_GAME_ARTWORK=1 \
KIDDOS_SKYSCRAPER="$PWD/build/artwork-pilot-20261208/bin/Skyscraper.AppImage" \
KIDDOS_GAME_ARTWORK_EVIDENCE_DIR="$PWD/build/artwork-pilot-20261208/screenshots" \
  build/phase5-arch/venv/bin/python -m unittest \
  desktop.tests.test_game_artwork_live_gui -v
```

The live run passed for 12 imports across nine systems. Representative local
screenshots and machine-readable per-item results are retained under the
ignored `build/artwork-pilot-20261208/screenshots/` directory:

- `live-bubble-bobble-arcade.png` — actual KiddOS shared-library view with the
  Bubble Bobble source title and live ArcadeDB flyer visible.
- `live-games-library-nine-systems.png` — actual GUI with retrieved game art.
- `live-game-artwork-results.json` — source, system, selected provider, Qt
  decode, assignment and source-preservation results.

The full deterministic desktop suite passed 104 tests. Five tests were
skipped by their existing opt-in gates: loop-mounted exFAT integration, the
live game-art run (run separately above), disposable exFAT Qt acceptance, the
4 GiB copy test and Windows junction behavior. The focused provider/Qt suite
passed 39 tests. Python `compileall` passed.

The images contain provider-owned commercial artwork; they remain local test
evidence and are intentionally not committed or redistributed. The acceptance
report itself and all regression tests are committed.

### Limits

- Hash-based game identification is **not verified**. Synthetic cartridges do
  not represent valid commercial ROM hashes, and no lawful test ROM content was
  used.
- ArcadeDB was live-tested for the four named arcade sets. Coverage for every
  arcade set is not guaranteed; a miss or provider outage is reported as such.
- Skyscraper live acceptance covered Metroid Fusion via TheGamesDB only. Its
  other eight mappings are exercised by mocked adapter tests, not all by live
  fallback queries. No personal or developer ScreenScraper credentials were
  used.
- Windows CLI execution and physical Windows acceptance remain pending. The
  shared backend contains no Linux-only invocation assumption, but packaging
  and Windows process behavior need future validation.
- Physical SD synchronization and owner-library acceptance were not part of
  this pilot.

## Safety

No owner media library, keyring, personal credential, physical SD card,
handheld, firmware or factory image was accessed or changed. Live tests used a
temporary SQLite library and local synthetic media sources.
