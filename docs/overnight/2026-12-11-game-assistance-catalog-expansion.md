# Game Assistance catalog expansion — December 11, 2026

The owner accepts Game Assistance as feature-complete for Christmas at this
catalog's current coverage and defers additional database expansion. That
acceptance does not imply physical testing of newly exposed in-game cheat
effects; those remain explicitly unverified below.

## Result

Built a reproducible, offline catalog from pinned
`libretro/libretro-database` commit `349eee8f742f3990570f210b2f15da7614acab88`.
The generator joins each supported CHT filename to the unique title and exact
MD5, byte size and SHA-1 in the No-Intro DAT files at the same commit. Runtime
matching additionally requires the canonical ROM directory, supported raw
extension, exact size and SHA-1, and the catalog's installed core mapping.
There is no title-only, fuzzy, cross-platform, compressed-ROM or arcade match.

Catalog package:

- Directory: `device/working-ui/cheat-data/catalogs/9c0cd76b83e4e2b786d56c192d5a4a16e3657964a603d2b7dea3383a6589dd58/`
- Catalog SHA-256: `9c0cd76b83e4e2b786d56c192d5a4a16e3657964a603d2b7dea3383a6589dd58`
- Cheat-data blob SHA-256: `114e85369485f18d191dc26d0893daf99481829c688508481d62215f2939a3f3`
- Records: 6,070 CHT source records, 6,021 deduplicated CHT blocks.
- The generated C++ trust header pins the catalog digest, blob digest/size,
  record count and upstream commit. Runtime validates the catalog digest,
  platform/core metadata and each selected CHT block before parsing it.
- Placeholder-only records such as NGP codes ending in `??` are not catalogued
  or shown as usable choices. Upstream code strings are otherwise retained;
  no cheat codes were authored or altered.
- The package retains upstream attribution and its CC BY-SA 4.0 license.
  The previous loose GB/GBC CHT files remain for older executable versions.

Reproduce with a clean checkout at the pinned commit:

```sh
python3 tools/game-assistance/generate-cheat-catalog.py \
  --source /path/to/libretro-database \
  --output-root device/working-ui/cheat-data \
  --trust-header device/working-ui/services/GameAssistanceCatalogTrust.hpp
```

`tools/game-assistance/validate-cheat-catalog.py` checks source pin, package
hashes, all records, raw metadata, core mappings, block hashes, CHT syntax,
attribution and compiled trust values. `build-owned-boot.py` now runs this
validation against the packaged runtime inventory and requires the exact
Bubble Bobble GB record. Full image construction was not run.

## Blue's 50-game audit

The previous curated set exposed three exact matches in the current test
library. The generated catalog adds usable exact-match choices for 22 more
games. Coverage below means the installed raw ROM matches a usable upstream
record and core mapping; it does not claim a physical cheat effect has passed.

| Platform | Before | After | Blue library titles with usable exact matches |
|---|---:|---:|---|
| Game Boy / Gambatte | 2/5 | 5/5 | Bubble Bobble, Kirby's Dream Land, Xenon 2, Jeopardy!, Super Off Road |
| Game Boy Color / Gambatte | 1/5 | 4/5 | Game & Watch Gallery 3, Top Gear Pocket, F-18 Thunder Strike, Pokémon Gold Version |
| Game Boy Advance / mGBA | 0/5 | 2/5 | Harvest Moon: More Friends of Mineral Town, Jet Grind Radio |
| NES / FCEUmm | 0/5 | 3/5 | Pirates!, Ninja Crusaders, Metal Gear |
| SNES / Snes9x | 0/5 | 5/5 | Final Fight 2, Flashback, Super Battletank 2, SimCity, Super Buster Bros. |
| Mega Drive / Genesis Plus GX | 0/5 | 5/5 | Ristar, Warsong, Sparkster, FIFA International Soccer, Gunstar Heroes |
| Neo Geo Pocket / Beetle NeoPop | 0/5 | 0/5 usable | Three titles have exact source identities, but every upstream CHT code is a `??` placeholder and is suppressed; two have no usable match. |
| Neo Geo Pocket Color / Beetle NeoPop | 0/5 | 1/5 | Shanghai Mini |
| FBNeo Arcade | 0/10 | 0/10 | Not catalogued; horizontal and vertical sets remain unsupported by Game Assistance. |
| **Total** | **3/50** | **25/50** | **25 exact, usable console matches** |

The five NGP source files contain only unknown-value templates such as
`0D81:??`; the parser previously allowed those strings to appear as choices.
They are now rejected in generator and C++ parser tests. NGP therefore has no
usable assistance claim until upstream provides codes with concrete values.

## Physical acceptance choices

The following exact upstream records are available in Parent Center. These
codes are candidates for owner testing, not claims of in-game validation. For
each test, turn Master Easy Mode and per-game assistance On, enable only the
named code(s), and restore the prior preferences afterward.

| Platform | Exact library title | Cheat(s) to select |
|---|---|---|
| GB | Bubble Bobble (USA, Europe) | **Infinite lives** — `C98-20F-7F6` |
| GBC | Game & Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible) | **Unlimited Lives/Misses** — `010082C1` |
| GBA | Harvest Moon - More Friends of Mineral Town (USA) | **Enabler Code** — `0000AB64+000A+1000026E+0007`; **Infinite Money** — `82004090+FFFF` |
| NES | Ninja Crusaders (USA) | **Infinite lives** — `SLKKAOVS` |
| SNES | Final Fight 2 (USA) | **Infinite lives** — `DDCE-1D6B` |
| Mega Drive | Gunstar Heroes (USA) | **MASTER CODE--MUST BE ENTERED** — `AJBT-AA5R`; **Always have 999 vitality (infinite vitality)** — `AM2T-AA4N` |
| NGPC | Shanghai Mini (World) (En,Ja) | **Infinite Time** — `0D19:01` |

No NGP physical cheat test is requested because the pinned source contains no
usable code values. Arcade is excluded pending separate validation.

## FBNeo evaluation

FBNeo is a separate unresolved track. Its CHT records use a different schema
from the KiddOS generic `cheatN_code` format. The pinned checkout has 72 files
in `cht/FBNeo - Arcade Games`, but its No-Intro metadata tree has no Arcade
DAT to bind those set-name CHT files to exact ROM revisions. Of the ten test
library archives, `1941.zip` has a same-name `1941.cht`; that name alone does
not establish that the archive's inner set and revision match the cheat data.
The other nine test set names have no same-name file in this pinned CHT folder.
KiddOS has not verified FBNeo's core-specific discovery and activation path
with exact set metadata, so no Arcade cheat support is catalogued or claimed.
An expansion would need a pinned authoritative FBNeo set DAT, parsing and
matching every archive's inner set and member CRCs, then target validation of
the CHT activation path. Libretro's
[FBNeo core documentation](https://docs.libretro.com/library/fbneo/) describes
its distinct native cheat support and core-option path.

## Storage, runtime, deployment

The catalog package is 15,923,217 bytes (about 15.19 MiB): catalog TSV
1,849,122 bytes, deduplicated CHT blob 14,052,683 bytes, license 20,137 bytes,
notice and checksum sidecars. Runtime reads the 1.85 MB catalog at Parent
Center store construction and reads/hashes only a selected CHT slice from the
blob; it does not load the 14 MB blob into memory. Exact ROM SHA-1 is computed
when resolving a game's assistance list, not during ordinary Home/library
startup. Target timing and peak memory are recorded in the deployment addendum
after the target probe.

The package is ordinary GAMES content at
`/storage/roms/.kiddos/cheat-data/catalogs/<catalog-sha256>/`. A dedicated
installer validates locally, stages the package on the same filesystem,
checks hashes/byte sizes and atomically renames it into place. It never edits
the immutable runtime-integrity policy. The matching executable is deployed
through the existing transactional authorized runtime updater and embeds the
catalog trust anchor; an interrupted data transfer leaves the old executable
active, and an unreferenced package is inert. Rollback is the previous
`runtime-overrides.json.rollback-<generation>` manifest printed by the runtime
deployer; the catalog directory may safely remain because the old executable
ignores it.

## Blue target validation and deployment

The ARM64 executable was deployed through the existing transactional runtime
updater as generation `20261211-130553-181558`; no factory integrity policy
was changed. Its active manifest SHA-256 is
`fa43de68cb0b3d376033aa15fcf4a1cedf13facca430ce5ff960c490f18bdaf8` and the
installed UI SHA-256 is
`e0e6e28b0cdfd91713520a2bb6fd68a555828b612d349c907a52961a4e5fc2ec`. The
integrity verifier reported 24 factory files and 95 authorized update files.
Its one recovery is expected: the new authorized manifest selected the new
UI executable, so integrity replaced the previous UI hash once. The installed
hash matches the new generation afterward. The previous executable is kept
at `/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261211-130553-181558`, and
the previous authorized manifest is
`/storage/.config/kiddos/runtime-overrides.json.rollback-20261211-130553-181558`.

The target-side ARM64 probe loaded and validated the pinned catalog in 326 ms,
then SHA-1 scanned all 40 raw console game files and prepared seven selected
cheat activation files in 2,601 ms (2,931 ms total). Peak resident memory was
12,552 KiB. It found 25 exact usable matches with per-platform counts matching
the audit table. All seven selected candidates produced a core-compatible
activation file with the selected code enabled. The probe wrote its temporary
settings and activation files only below `/tmp/kiddos-cheat-catalog-probe`,
then removed them. It did not launch RetroArch or change saved game settings;
these results do not verify in-game cheat effects.

The catalog package contains 15,923,217 bytes of files (about 15.19 MiB; the
device's `du -sb` includes 131,072 bytes of directory entries). At the handoff,
GAMES had 4,017,280 KiB free. All 226 pre-deployment content, settings,
artwork, ROM and progress checksums passed after deployment. Home, runtime
integrity, hardware, ConnMan and SSH were active, both storage mounts were
present, no failed systemd units were reported, and no RetroArch or MPV process
was running. Blue was left in Home.

Rollback without touching the application-data catalog:

```sh
ssh PRIVATE_DEVICE_ALIAS
/usr/libexec/kiddos-runtime-integrity --rollback-update /storage/.config/kiddos/runtime-overrides.json.rollback-20261211-130553-181558
systemctl restart kiddos-runtime-integrity.service
systemctl restart kiddos-home.service
```

The owner still needs to verify in-game effects for the seven exact candidates
in the acceptance table above. The catalog, target matching and generated
activation files are verified; physical cheat behavior remains pending.
