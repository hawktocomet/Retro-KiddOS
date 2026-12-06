# KiddOS Phase 3 correction handoff

**Updated:** December 5, 2026
**Status:** Round 3 Choose & Play and music icon corrections are deployed to
Blue. The owner confirmed the remaining Reset Resume Point failure after
Round 2. Its actual runtime state path is not established yet; opt-in tracing is
deployed for one owner-assisted reproduction. Phase 3 physical acceptance
remains open.

## Baseline and current revision

- Worktree: `KiddOS-release-christmas-2026`
- Branch: `release/christmas-2026`
- Accepted Phase 2 baseline: `f867e131041bcff2cec4569f213125fd5609781a`
- Phase 3 implementation: `624e2c17588b680b728e55d84a5cc188f827d747`
- Phase 3 correction commits: `eaafc639dc5d23037054ef988450c263dff5fb34`
  (3R-A) and `257eece` (music experience, game progress and assistance
  corrections)
- Round 2 implementation commit: `8886bca1971b3515b793768070290a2ef2491102`
  (`Refine Phase 3 media experience and resume reset`).
- Round 2 handoff update: this document records the deployment and acceptance
  status for that commit.
- Round 3 correction commit: `c7aadcb` (`Align Phase 3 collection visuals and
  trace resume lifecycle`).
- No merge, push, tag, release publication, or full firmware image build.
- Blue was the only device inspected and deployed. Purple and Green remain
  untouched. No ROMs were downloaded and multiplayer was not reintroduced.

## Correction package status

| Package | Implementation and evidence | Remaining acceptance |
|---|---|---|
| **3R-A — Choose & Play visuals** | Collection pages use the same Home header only, with no category title, page numbering, or extra page-specific hints. Category badges now use the exact shared Home helper and bottom-right geometry (68×68 badge, 80 px inset; 48×48 icon). Artwork tiles, transitions, navigation, and selection styling are unchanged. | Owner should review lower-right icon alignment and confirm no header overlap in each category. |
| **3R-B — music presentation/art** | Now Playing retains its approved rounded artwork, layout, START shortcut, shuffle/repeat, and navigation. Transport icon geometry now points the L/previous control left and the R/next control right; playback behavior is unchanged. | Owner should confirm the corrected icon directions and their L/R correspondence. |
| **3R-C — music controls/pocket mode** | A toggles play/pause; B stops and returns Home; X toggles shuffle; Y toggles repeat; START opens Track Selection after a 180 ms Start+Select chord grace period; all D-pad directions are inactive on Now Playing; L/R change tracks on both music screens. The legacy double Start+Select exit chord cancels a pending track-selection shortcut and remains active. Track-grid A selects and B returns without changing the playing track. Shuffle defaults off and repeat-all on; each playlist stores its options and resume bookmark separately. Repeat off returns Home at playlist end. Manual music seeking is removed; movie/TV seek paths are unchanged. Home hold stops music. | **Pocket mode is deferred.** Previous bounded evidence remains current: short power presses suspend through systemd-logind, and no reliable display-only power path was demonstrated. This correction round did not repeat or extend that investigation. Existing automatic dimming remains. |
| **3R-D — cheats and progress protection** | Enabled cheat effects, Easy Mode off, Resume, and Fresh Start remain owner-confirmed passes. The Round 2 reset path inference did not explain the owner's second physical failure and is withdrawn as a confirmed runtime diagnosis. Round 3 adds opt-in lifecycle tracing only; it does not change reset paths or claim the reset defect fixed. | Establish the actual file loaded and removed with one disposable-game reproduction. See the runtime investigation below. Do not reset valued progress. Per-core save-state behavior remains unverified on additional systems. |
| **3R-E — installed systems/content** | Blue has readable AArch64 core files for all seven supported groups: Gambatte, mGBA, FCEUmm, Snes9x, Genesis Plus GX, Beetle NeoPop, and FinalBurn Neo. Runtime launch resolves the core by platform, uses the `GO-Super Gamepad` RetroPad mapping, and falls back to the GB Kid Mode safety profile where a platform-specific profile is absent. Directory names determine ambiguous ZIP/BIN platform identity. ROMs require same-stem recognizable artwork. | Core presence and launch configuration are verified; gameplay, speed, square stretch, per-core saves, controls, and FBNeo set/BIOS compatibility are not. Blue has no representative files for GBA, NES, SNES, Genesis/Mega Drive, or Neo Geo Pocket/Color. Only Season 01 of the existing TV show is present. See content request below. |

## Game-assistance diagnosis

The owner had selected a cheat for an exact-matched installed GB ROM and Easy
Mode was enabled. Blue's generated per-game `.cht` had an enabled flag, so the
parent UI and data file looked correct, but gameplay showed no effect. The
launch path appended KiddOS's active `cheat_database_path` and
`apply_cheats_after_load=true` after copying a base profile that already
contained the disabled path and `apply_cheats_after_load=false` in the **same
config file**. RetroArch 1.20.0's config parser keeps the first occurrence of a
key in one file, so those first disabled values won. The launcher now removes
all KiddOS-managed keys from the copied profile and writes one authoritative
value for each. Focused host tests verify active/inactive cheat paths, apply
flags, and automatic-state flags. The owner later confirmed enabled cheat
effects and that Easy Mode Off suppresses them while retaining selections on
Blue. Cheat support is still only claimed for exact-matched Gambatte ROMs.

Official RetroArch v1.20.0 parser source:
[config_file.c](https://github.com/libretro/RetroArch/blob/v1.20.0/libretro-common/file/config_file.c).
The installed Gambatte documentation lists RetroArch Cheats as supported:
[Libretro Gambatte core](https://docs.libretro.com/library/gambatte/).

## Reset Resume Point runtime investigation

The previous analysis derived a plausible KiddOS-managed path from source and
synthetic tests but did not establish the actual Blue runtime path. The owner
then physically confirmed the same old position after Reset Resume Point, so
the prior claim that the reset was corrected is withdrawn.

Read-only evidence collected on Blue before Round 3 deployment:

- Installed Round 2 UI SHA-256 was
  `aca03d60056237ac44bcc7051ece8ee27615499c7ce4979c6a180befb3bed6fb`.
- Recent KiddOS journal entries identify `Kirby's Dream Land`, platform `gb`,
  core `gambatte_libretro.so`. The existing progress setting file
  `8d97699ab238e8f1.conf` contains `RESUME`; its ID corresponds to the ROM path
  `gb/Kirby's Dream Land.gb`. Parent Center's exact prior selection/reset action
  was not logged, so that correspondence does not prove which item was reset.
- `/storage/.config/kiddos/game-progress/states` was empty, and a read-only scan
  found no `.state*`/`.auto` files under `/storage` or `/root` at that snapshot.
- The base RetroArch config sets `savestate_auto_load`, `savestate_auto_save`,
  and `savestate_auto_index` false; `savestate_directory` is
  `~/roms/savestates/arcade`; `sort_savestates_enable` is true. KiddOS's
  per-launch append profile is temporary and was not retained by the old logs.
- Blue's own `retroarch --help` marks `--savestate=PATH` deprecated and directs
  callers to `--appendconfig` and `savestate_directory`. This flags a runtime
  path/configuration discrepancy to verify; it does not establish which state
  file the previous launch actually loaded.
- Existing logs recorded game title/core and shutdown requests, but not the
  Parent Center target, process arguments, effective state settings, file
  removal result, or post-exit state creation. No game progress was changed by
  the read-only investigation.

The deployed opt-in trace records Parent Center ROM/title/identity, the
launcher ROM/core/identity/mode, base and generated overlay state settings,
`/proc` command-line arguments, RetroArch verbose output, child exit status,
expected state and metadata paths with existence/size/mtime ticks, and the
reset remove attempt/error/result plus before/after file details. It enables
RetroArch verbose logging only while
`/storage/.config/kiddos/diagnostics/game-progress` exists. The marker is armed
for the upcoming owner reproduction and should be removed after logs are
collected. Source inspection shows that the current reset routine can return
success when the targeted state is absent; whether that occurred in the
owner's failed reset is not yet recorded. No reset path change is claimed.

## Artwork association for tracks

For a future desktop Media Manager, associate artwork using an adjacent file
whose name appends `.cover.jpg` or `.cover.png` to the **full** track filename.
For example, `Track 01.mp3.cover.jpg`. KiddOS resolves explicit sidecar first,
embedded MP3 ID3v2 APIC or FLAC PICTURE art second, and the playlist cover last.
Only local files are used; there is no online artwork retrieval. The hand-held
implementation accepts JPEG/PNG and caches extracted embedded art beneath
`/storage/.config/kiddos/music-artwork/`.

## Verification

- Focused frontend suite: **20 scripts passed**, covering architecture/input,
  catalog refresh, artwork/grid and collection navigation, game assistance,
  launch-profile generation, progress store, library data/migrations, media
  controls/workflow, music artwork/browser/playback/workflow, navigation,
  Parent Center, and PIN flows.
- Host application CMake build: passed at `/tmp/kiddos-phase3-host-build`.
- ARM64 application build: passed with GCC 16.2.0; output is AArch64 and links
  the expected SDL2 image/text/render libraries.
- Round 3 focused regressions passed: game-progress store, artwork-grid badge
  geometry, collection paging/selection, Parent Center menu, and music playback
  controller behavior. Navigation and Start+Select chord regressions also
  passed during this correction round.
- Round 3 host build passed at `/tmp/kiddos-phase3-host-build`. ARM64 build
  passed; output SHA-256:
  `2d1a1ddbab16f8463663976e041242d9a29b8ea1152a8c56eb594581407d063d`.
- Round 2 focused regressions passed: game-progress store (runtime `.state.auto`
  path, reset isolation and failure), navigation/START chord gate, artwork
  layout/130 ms transition, collection navigation and retained selection,
  Parent Center, music playback labels/state, and double-chord policy.
- Round 2 host and ARM64 builds passed. ARM64 output SHA-256:
  `aca03d60056237ac44bcc7051ece8ee27615499c7ce4979c6a180befb3bed6fb`.
- Hardware-service brightness, volume, timeout, and brightness-store tests:
  passed. Shell syntax and `git diff --check`: passed.
- Progress protection tests use isolated temporary data; no Blue game state or
  native save was reset or modified for testing.
- No playback was started and no audio setting was increased during this work.

## Round 3 Blue deployment and health

The final incremental deployment replaced the intermediate Round 3 UI
`97b457366a5f4beff8cc86e5cbfd5b9cd4843cb3b559ffe0550bf1faa2fadb90` with the
ARM64 output above. It transferred 613,541 bytes in 26 UI chunks plus one small
managed remap, skipped 26 unchanged files, and verified staged/installed
checksums. Rollbacks retained:

- Immediate UI rollback (intermediate Round 3 build):
  `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-190903-81295`
- Prior Round 2 UI rollback:
  `/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-190331-80707`
- Gambatte remap rollback:
  `/storage/.config/kiddos/retroarch/remaps/Gambatte/Gambatte.rmp.pre-deploy-20261205-190903-81295`

Final Blue checksums:

- UI: `2d1a1ddbab16f8463663976e041242d9a29b8ea1152a8c56eb594581407d063d`
- Gambatte remap:
  `2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`

The Round 3 deployer briefly installed the repository Gambatte remap, so the
exact retained device-specific pre-deploy copy was restored and verified by
SHA-256. It preserves Blue's additional P2–P8 mappings; the repository remap
was not left on the device. The diagnostic marker is currently armed at
`/storage/.config/kiddos/diagnostics/game-progress`; remove it after collecting
the reproduction logs to disable tracing and RetroArch verbose mode.

Final passive check: KiddOS UI, hardware service, ConnMan, and SSHD were active
with zero restarts. No RetroArch or MPV process was running. `/storage` (ext4)
and `/storage/roms` (exFAT) were read-write and writable, with 4.0 GiB free on
`/storage`. No priority errors were recorded after the final deployment. SSH
remained available. No playback or game was started by the engineer. Blue is
idle in the normal UI; no visual acceptance is claimed.

## Blue test-content request

No copyrighted ROMs or BIOS files should be downloaded. Please provide
owner-supplied legally usable test files, preferably homebrew or otherwise
authorized. Put each ROM directly under the named folder and give it adjacent
recognizable artwork with the same filename stem (`.png` preferred, also
`.jpg` or `.webp`). Keep the platform folder because ZIP and BIN extensions
are ambiguous.

| Missing platform sample | Folder and accepted game extensions |
|---|---|
| Game Boy Advance | `/storage/roms/gba/` — `.gba`, `.zip` |
| NES | `/storage/roms/nes/` — `.nes`, `.zip` |
| SNES | `/storage/roms/snes/` — `.sfc`, `.smc`, `.zip` |
| Genesis / Mega Drive | `/storage/roms/genesis/` or `/storage/roms/megadrive/` — `.gen`, `.md`, `.bin`, `.smd`, `.zip` |
| Neo Geo Pocket | `/storage/roms/ngp/` — `.ngp`, `.zip` |
| Neo Geo Pocket Color | `/storage/roms/ngpc/` — `.ngc`, `.zip` |
| FBNeo arcade (if the present set does not pass launch) | `/storage/roms/arcade/` — exact matching `.zip`/`.7z` set/revision, with its matching parent/support ROMs and any BIOS ROM sets required by that game |

No BIOS is needed for ordinary GB/GBC/GBA, NES, SNES, Genesis/Mega Drive, or
Neo Geo Pocket/Color cartridge test content. Optional/feature-specific files:
Gambatte `gb_bios.bin`/`gbc_bios.bin` for the official bootloader; mGBA
`gba_bios.bin` only when “Use BIOS file if found” is enabled; FCEUmm
`disksys.rom` for Famicom Disk System (not included in the current catalog's
accepted extensions); Snes9x `BS-X.bin`/`STBIOS.bin` for Satellaview/Sufami
Turbo; Genesis Plus GX `bios_MD.bin` for the optional startup boot ROM. The
Neo Geo Pocket core page does not list an external firmware file. Sega CD is
outside this release's supported platform scope. FBNeo BIOS requirements
depend on the exact set; matching support ROMs belong beneath the RetroArch
system directory's `fbneo/` folder. Blue's configured system directory is
`/storage/.config/retroarch/system`. Check the
[Gambatte BIOS guidance](https://docs.libretro.com/library/gambatte/),
[mGBA BIOS guidance](https://docs.libretro.com/library/mgba/),
[FCEUmm BIOS guidance](https://docs.libretro.com/library/fceumm/),
[Snes9x BIOS guidance](https://docs.libretro.com/library/snes9x/),
[Genesis Plus GX BIOS guidance](https://docs.libretro.com/library/genesis_plus_gx/),
[Beetle NeoPop core documentation](https://docs.libretro.com/library/beetle_neopop/), and
[FBNeo set/BIOS guidance](https://docs.libretro.com/library/fbneo/) for those
content-specific cases. BIOS files are owner-supplied; do not download them.

For TV season acceptance, add at least two ordered episodes for another season
under the existing show, for example:
`/storage/roms/tvshows/<show>/Season 02/`, named with season/episode numbers
such as `S02E01` and `S02E02`. The show-root poster is shared across seasons;
provide `poster.jpg`/`.png` or `cover.jpg`/`.png` if the new show has different
art. A sidecar track-art sample such as `song.mp3.cover.jpg` (or supported
embedded MP3/FLAC art) would also allow visual acceptance of individual music
artwork; playlist cover fallback already works.

For non-destructive game-progress/cheat acceptance, use an exact-matched
GB/GBC test game with no valued in-game progress or a dedicated test copy.
Do not reset or use a valued automatic resume point or native save. Confirm
cheat effects during a controlled owner session; no unattended playback is
needed.

Prefer direct SD-card ingestion for substantial content rather than copying
large media collections over Wi-Fi. No SD-card operation was performed here.

## Consolidated owner acceptance checklist

On Blue, freely evaluate and return one consolidated set of feedback:

1. On Choose & Play, confirm each category icon is in the bottom-right corner
   like Home, the Home header is unobstructed, and no category/page header or
   extra page hints remain. Page navigation and transitions remain unchanged.
2. On Now Playing, confirm the previous icon points left on the L side and the
   next icon points right on the R side. The approved artwork, START shortcut,
   inactive D-pad, shuffle/repeat, and Start+Select behavior are unchanged.
3. To capture the reset lifecycle once, use a disposable game or one whose
   automatic resume point you are prepared to clear: launch it, play to an
   identifiable point, and exit normally; use Parent Center to Reset Resume
   Point for that same game; launch it with Resume and observe whether the old
   point returns. If safe, continue to a different point, exit normally, then
   Resume once more to verify a new checkpoint can be created. Native saves
   must remain intact. No terminal commands are needed; KiddOS/RetroArch logs
   will be collected over SSH after this single sequence. Do not reset valued
   progress.
4. Previously accepted on Blue: enabled cheat effect, Easy Mode off preserving
   selections while suppressing cheats, Resume/Fresh Start, and the existing
   media/game input behaviors. Do not repeat these checks unless the owner
   detects a regression.
5. Pocket mode remains deferred; a short power press may still suspend and
   stop music. Existing automatic dimming remains.
6. After test ROMs arrive, check the remaining platform launch/scale/control
   paths. After another TV season arrives, verify its independent assignment,
   artwork, resume, episode order/advance, L/R controls, and season-end return.

Do not mark Phase 3 physically accepted until the owner has reviewed the
corrected build. Automated tests and device health checks are not physical
acceptance.

## Future roadmap and remaining release gates

The approved Phase 4 Parent Center, game visual styles, and centralized theme
requirements, plus Phase 5 Media Manager and provisioning requirements, are
recorded in [Product and Technical Roadmap](PRODUCT-AND-TECHNICAL-ROADMAP.md).
The Phase 4 redesign and theme selector were not implemented in this correction
assignment.

The broader Christmas release gates remain open:

- Full-length movie endurance.
- Unaltered full-episode TV endurance.
- Final firmware image build and physical boot.
- First-boot provisioning and unique device identities.
- Wireless fallback and reboot validation.
- Cold-boot audio persistence.
- Three-device provisioning and acceptance.
- Final storage-integrity and release regression checks.

The two failed Phase 2 TV acceptance supervisor units visible on Blue remain
recorded unrelated issues; they were not restarted or investigated.
