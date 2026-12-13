# KiddOS Christmas 2026 — Phase 4 implementation handoff

**Prepared:** December 5, 2026
**Worktree:** `KiddOS-release-christmas-2026`
**Branch:** `release/christmas-2026`
**Starting commit:** `8d59c1638efd84e492c8ba982714dc272ac09ff3`
**Implementation status:** Phase 4 and Phase 4.25 deployed and physically
accepted by the product owner. The owner confirmed all nine Phase 4.25
acceptance checks passed and reported that everything works great. Accepted
baseline UI SHA-256:
`e207898a8e15252eae9dcdbdc7b77cbfac0d6cf092201aa29b703a06d4697f7c`.

This handoff records the Phase 4 implementation and its evidence. Automated
tests and passive device checks remain separate evidence from
physical acceptance. The owner has physically reviewed the deployed screens
and parent workflows and accepted all nine checks.

## Work packages

### Parent Center navigation

The compact settings view is now a vertical, grouped menu with Content, Device,
and Security & Information sections: Games, Movies, Music Playlists, TV Shows,
Wi-Fi, Sound & Display, Appearance, Change PIN, and Device Information. Rows
use the shared palette and selection treatment. A confirms and B backs out;
the existing PIN entry and Wi-Fi credential workflows remain in use.

### Content management — superseded by Phase 4.25

Each category independently stores Direct Play or Choose & Play. The
Phase 4.25 correction removes handheld approval, hidden-content, bulk, platform
filter, and sorting-mode controls. Direct Play exposes one artwork-based
installed-item picker; Choose & Play exposes an artwork-based Arrange list.
Every valid installed item is available to Choose & Play, with game platform
retained as informational metadata. A picks up or places an item; Up/Down
moves/navigates; B cancels an unfinished move. New valid installs append to
existing order. Home remains fixed and empty categories stay disabled.

The active configuration is `KIDDOS_EXPERIENCE_V5`: category modes, full
collection order, and music shuffle preference, with no approval or repeat
state. V1/V2/V3/V4 migrate to V5, retain existing order where possible, append other
valid installed content deterministically, and keep Direct Play assignments in
`slots.conf`. Before a V1–V4 upgrade, `experience.conf.pre-v5` is retained.
Switching modes preserves both the Direct Play selection and collection order.
See the [SD-card data contract](SD-CARD-DATA-CONTRACT-v1.md).

### Individual game settings

The Games category menu exposes a visible Game Settings action. An artwork
list selects each game; A opens Resume/Fresh Start, confirmed Reset Resume
Point, individual assistance, and visual-style override. Master Easy Mode is a
separate Games menu setting. It stays off by default; turning it off retains
selections and suppresses them on the next launch. The accepted Phase 3
checkpoint resolver and reset implementation remain in use.

No shader effect beyond Original is exposed. Every system default is Original;
the per-game choices are Use System Default and Original. Installed
RetroArch filters and performance were not tested during deployment.
LCD/CRT/soft-pixel candidates remain unavailable until capability and
performance checks on representative games.

### Sound, display, and Wi-Fi

Maximum volume reuses the persisted shared audio policy and hardware-service
reload path. Maximum brightness is persisted in
`brightness-limit.conf` and enforced by the hardware service on startup,
rocker input, and policy reload. Lower limits clamp current output; raising a
limit does not raise current output. Brightness defaults to 100% when no
setting exists. Audio percentages are logical control values, not sound
pressure measurements. Existing mute routing and audio guard behavior are
preserved. The simplified screen uses Up/Down to select the vertical setting
and Left/Right to adjust its percentage bar.

Parent Wi-Fi controls show radio/connection state, saved and available
networks, signal where ConnMan reports it, IP address, and MAC address. The
existing credential flow remains; forgetting a saved network requires
confirmation. Turning Wi-Fi off preserves credentials. `wifi-enabled.conf`
stores the parent preference. A missing preference is deliberately a no-op,
so the release startup policy will not change development Blue unless it has a
preference. The release unit applies it after ConnMan and storage seeding;
the existing early-start script also applies it for devices using the stock
startup hook. Wireless recovery treats `wifi-enabled=0` as an intentional
offline state after driver/service health checks pass. Clean release
provisioning seeds Wi-Fi disabled. No router, kernel, or wireless-driver
changes were made.

### PIN, Device Information, and themes

The four-digit PIN remains a salted SHA-512 crypt hash. Parent Center locks
when it returns to Home and after five minutes without controller activity.
After five incorrect attempts it enforces a five-second retry delay. Changing
the PIN requires current-PIN verification and new-PIN confirmation.

Device Information uses a themed summary for the actual hostname/build
version, battery, `/storage` and `/storage/roms` filesystem capacity, and
counts from the installed catalogs. It does not label a filesystem figure as
total SD-card capacity; unavailable readings are labeled unavailable.

The shared palette supports Blue, Purple, Green, Pink, Red, Orange, Teal, and
Graphite across Home, media and music screens, Parent Center, PIN screens,
panels, selection accents, icons, and indicators. Artwork is unchanged. Blue
uses the existing accepted UI colors. Core palette values
(`background / panel / selection / accent / text`) are:

| Theme | RGB values |
|---|---|
| Blue | `12,18,42 / 28,38,68 / 42,58,88 / 80,190,255 / 245,248,255` |
| Purple | `22,16,40 / 43,32,70 / 75,55,112 / 190,145,255 / 245,248,255` |
| Green | `12,30,25 / 24,55,45 / 37,83,65 / 105,220,150 / 245,248,255` |
| Pink | `38,18,33 / 67,33,57 / 105,49,83 / 255,135,190 / 245,248,255` |
| Red | `37,17,23 / 67,30,38 / 105,42,52 / 255,120,130 / 245,248,255` |
| Orange | `37,25,13 / 67,46,24 / 105,70,32 / 255,175,85 / 245,248,255` |
| Teal | `10,31,34 / 21,56,61 / 32,86,91 / 82,220,210 / 245,248,255` |
| Graphite | `22,24,29 / 41,44,52 / 65,71,82 / 185,195,210 / 245,248,255` |

Each palette also defines muted, success, warning, error, and artwork-frame
colors centrally in `ui/ThemePalette.hpp`. Muted is `155,177,215` across the
themes; artwork-frame repeats the theme accent. Status values are:

| Theme | Success / warning / error RGB |
|---|---|
| Blue | `110,230,160 / 255,190,110 / 255,115,115` |
| Purple | `132,226,180 / 255,202,130 / 255,135,160` |
| Green | `125,238,170 / 246,211,125 / 255,130,125` |
| Pink | `135,230,170 / 255,207,130 / 255,132,145` |
| Red | `130,225,155 / 255,198,118 / 255,120,120` |
| Orange | `145,225,150 / 255,212,120 / 255,128,110` |
| Teal | `116,232,177 / 248,210,125 / 255,127,130` |
| Graphite | `130,220,170 / 238,200,130 / 245,130,135` |

A host contrast regression checks the palette text treatment.

## Configuration and Phase 5 contracts

- `experience.conf`: active V5 stores, for each of Games, Movies, Music, and
  TV, a mode (`D` or `C`) and quoted ROM-root-relative collection references
  in presentation order, followed by music shuffle only. V1–V4 are migration
  inputs only; legacy repeat is ignored. A pre-V5 rollback copy is retained as
  `experience.conf.pre-v5`; malformed input or failed writes fail closed.
- `brightness-limit.conf`: `version=1` and `maximum=10` through `maximum=100`
  in ten-point steps. Missing means 100%. Hardware service applies this limit.
- `audio.conf`: existing shared audio settings contract, with
  `version=1`, `volume=<0..100>`, `maximum=<0..100>`, and
  `muted=<true|false>`. The existing clean-setting defaults remain maximum
  40%, current volume 25%, unmuted; existing device values are preserved.
  Parent controls adjust the maximum in five-point steps, and the limit is
  shared by speaker and headphone output.
- `wifi-enabled.conf`: one line, `wifi-enabled=0` or `wifi-enabled=1`.
  Missing means leave current radio state unchanged. Release provisioning
  writes `wifi-enabled=0`; saved credentials remain under ConnMan control.
- `theme.conf`: `version=1` and `theme=<Blue|Purple|Green|Pink|Red|Orange|Teal|Graphite>`.
  Missing means Blue.
- `game-visual-styles.conf`: header `KIDDOS_GAME_VISUAL_STYLES_V1`, one
  `system "<group>" "original"` row for each of `gb`, `gbc`, `gba`, `nes`,
  `snes`, `genesis`, `ngp`, `ngpc`, and `arcade`, and optional
  `game "<ROM-root-relative path>" "default|original"` rows. Unsupported
  effects are not accepted by the parser.
- PIN: `/storage/.config/kiddos/pin.hash` contains one OpenSSL SHA-512 crypt
  (`$6$`) hash line, salted, mode `0600`. The KiddOS configuration directory
  is mode `0700`. The file never contains a plaintext PIN. The first-use
  default is `1234`. For Phase 5 offline reset, with the SD card mounted on the
  desktop, remove only `/storage/.config/kiddos/pin.hash` (the corresponding
  path on the mounted Storage partition). Next initialization creates the
  default PIN. Preserve every other configuration file and directory. Do not
  clear KiddOS configuration, content, restrictions, identity, or progress.
  The desktop Media Manager is not part of Phase 4.
- Theme provisioning contract: write a valid `theme.conf` atomically before
  first boot; an absent file keeps Blue. Device name and unique identity
  provisioning remain Phase 5 work.
- The Media Manager owns the computer-side master library and decides what
  valid content is installed. It must not synchronize handheld approval lists.
  See the Phase 5 handoff and SD-card contract for identity/name, theme
  provisioning, and safe offline PIN reset.

Settings are written by the application with temporary files and rename where
practical. Changes that could destroy or disconnect saved state ask for
confirmation; ordinary settings save on selection. Failed persistence is
reported and does not claim success.

## Verification evidence

- Host KiddOS UI CMake build: passed at `/tmp/kiddos-phase4-build`.
- Host hardware-service build and test suite: passed, including brightness
  limits, volume policy, and existing audio behavior.
- ARM64 KiddOS UI build: passed; SHA-256
  `f0d2234705df6103669d2ec7ae0e2690ee2fca9f4c3b04093794ee819515091e`.
- ARM64 hardware-service build: passed; SHA-256
  `c504e8cd87cf94cf9bffe39ac1f36e8db1d4ed621f3961a111378d51b6e3e73a`.
- All 27 `device/working-ui/tests/run-*.sh` suites passed, including content
  schema/migration, navigation, parent menu/content, PIN, Wi-Fi, and existing
  game, media, and music regressions.
- Final Phase 4.25 rerun: all 27 working-UI suites and all four
  `tools/release-image/tests/*.sh` suites passed (31 total). The final host
  build at `/tmp/kiddos-phase425-host` and final ARM64 UI build passed.
- Incremental-deploy dry-run tests passed, including the device-remap
  preservation mode. All four release-image regression scripts passed,
  including intentional Wi-Fi-off startup/recovery handling. Final
  `git diff --check`, shell syntax checks, and image-builder shell parsing
  passed.
- Workstation and build workspace had about 54 GiB free before build work.
  No full firmware image was built.

ARM64 artifacts and rollback copies are local in the external
`Build-Workspace`:

- Final Phase 4.25 UI: `build/arm64/kiddos-ui`, SHA-256
  `e207898a8e15252eae9dcdbdc7b77cbfac0d6cf092201aa29b703a06d4697f7c`; the
  prior Phase 4 artifact remains at
  `build/arm64/kiddos-ui.pre-build-20261205-214010`, and the intermediate
  Phase 4.25 build remains at
  `build/arm64/kiddos-ui.pre-build-20261205-230700`.
- Hardware service: `build/arm64/hardware-service/retropixel-server`; previous
  artifact retained at
  `build/arm64/hardware-service/retropixel-server.pre-phase4-20261205`.

The Phase 4.25 deployment script verified the installed UI checksum against
the final ARM64 build. The hardware service was unchanged and remains at
SHA-256 `c504e8cd87cf94cf9bffe39ac1f36e8db1d4ed621f3961a111378d51b6e3e73a`.

Implementation commits on `release/christmas-2026`:

- `69d99d7` — implement Phase 4 Parent Center.
- `9a8ad34` — persist parent Wi-Fi policy across startup.
- `f1bba9e` — preserve device remap during incremental deployment.
- `81122cf` — simplify Phase 4 Parent Center content controls and migration.

## Blue deployment and physical acceptance

### Blue preflight and deployment

The deployment started from clean worktree commit
`a00633ae8914720116762c3513741a16fcee9631`. Preflight confirmed `/storage` had
4.0 GiB free, `/storage/roms` had 20.0 GiB free, and the writable `/tmp`
staging filesystem had about 460 MiB free. The UI, hardware service, ConnMan,
and SSH were active. ConnMan reported online; Wi-Fi was powered and connected.
`wifi-enabled.conf` was absent, so startup policy leaves Blue's radio state
unchanged. No game or media process was running.

The existing experience configuration was V2 (SHA-256
`5bd2a79771c8bbdce155e2f1b2b206aa9deb18afd2deaece9eed5a1f901f66a3`). A
verified copy was retained at
`/storage/.config/kiddos/experience.conf.pre-phase4-a00633a-20261205` before
the UI started. The UI migrated it to V3; `slots.conf` remained unchanged.
The PIN hash, audio settings, brightness setting, game progress metadata,
automatic checkpoint, and controller configuration were checksummed before
and after deployment. Audio remained at volume 30%, maximum 40%, unmuted;
brightness remained at 10%. No tighter brightness limit was present.
The migrated V3 experience checksum is
`e9540f9b2c6582df557ac97ff24ca5a577114012694c4a981fb6bc2657dd00b7`;
unchanged `slots.conf`, `audio.conf`, `brightness.conf`, and `pin.hash` have
SHA-256 values `e719231e127c447a9084baebee344b5a8ef107117afd81302b5fba59f044eea5`,
`b54257de0b627797217c735e8c38d3cef1f9f2592b493dda9e822c3e41dc3615`,
`387a1a2fb807f3b82c59dc8faf5495b317a06f3fd8e7b5624f01596c6feecdc6`, and
`bdc259b513d78b2f82b71ca70b50a2460479aa435e8624f49ca9a9f39e68387d`,
respectively.

The hardware service was transferred in 24 KiB chunks using the existing
deployment script's `send` command, verified before install, atomically
replaced, and restarted. Installed SHA-256 is
`c504e8cd87cf94cf9bffe39ac1f36e8db1d4ed621f3961a111378d51b6e3e73a`. Its
previous executable is retained at
`/storage/.config/kiddos/retropixel-server.pre-deploy-phase4-a00633a-20261205`
(previous SHA-256
`b68e3e7293c7dacda9dc562a0c73dc708453c137a5dfa52358738f292f8795e2`).

The UI incremental deployment used
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1`. It installed three changed files (UI,
Wi-Fi helper, and early-start script), transferred 803,891 bytes in 34 chunks,
and skipped 24 unchanged files. Installed UI SHA-256 is
`f0d2234705df6103669d2ec7ae0e2690ee2fca9f4c3b04093794ee819515091e`.
Installed Wi-Fi helper SHA-256 is
`445999df314313e235db4ea2067096c3203ad3784224794c17f067bebf4b1001`; the
early-start script SHA-256 is
`5e97d5f786b0d447fee84bce740411b261269481e8287a6a642430218408f348`. The
previous UI is retained at
`/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-215917-94407` (previous
SHA-256
`d78923c76153a9c92574f3df17f62c1d85731c6cef6ece35c46cdda34aaa05d0`).
Wi-Fi helper and early-start-script rollback copies remain alongside their
installed files with the same deployment suffix.

The device-specific Gambatte remap remained SHA-256
`2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`; the
deployer verified it unchanged. GB/GBC profiles and the active/runtime
controller profile also matched their pre-deploy hashes. The known automatic
checkpoint remained SHA-256
`8d6c0c9ffd5dd9e153ec8ee2562a521a67a0d12b94e26b0c6fe9382e6b435cfa`;
six native/automatic save files totaling 196,386 bytes remained present.

Post-deployment, the UI and hardware service, ConnMan, and SSH were active.
The two KiddOS units reported `NRestarts=0` (the service restarts were the
intentional deployment actions). The UI PID stayed constant across a
12-second stability window; its startup log showed all catalogs and artwork loaded.
ConnMan remained online with Wi-Fi powered and connected. `/storage` and
`/storage/roms` were writable with 4.0 GiB and 20.0 GiB free, respectively.
No priority errors were found in the last ten minutes. The boot ID was
unchanged, so Blue was not rebooted. No game or media playback was started.
Blue is running KiddOS after startup; a visual screen inspection was not
performed, so normal Home appearance and interaction remain for owner review.

### Phase 4.25 simplification deployment

Phase 4.25 implementation started from commit
`926bb39591104e86a3c6e781949f72c55da58719`, with the already deployed Phase 4
UI above as its device baseline. The final ARM64 UI was built from the
corrected source (SHA-256
`e207898a8e15252eae9dcdbdc7b77cbfac0d6cf092201aa29b703a06d4697f7c`). The
incremental deploy used `KIDDOS_PRESERVE_GAMBATTE_REMAP=1`, transferred one UI
file in 32 chunks (761,304 payload bytes), skipped 26 files by SHA-256, and
reported `DEPLOYMENT SUCCESS`. Its installed-file checksum verification
matched the build. The device-specific Gambatte remap was verified unchanged
at SHA-256 `2d6261d1cbba3f4f01495879e72e115d22f19bc53b00bbd001f89ac7ca06d371`.

The deploy retained both rollback UI copies: the pre-Phase-4.25 UI at
`/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-230514-98107` (SHA-256
`f0d2234705df6103669d2ec7ae0e2690ee2fca9f4c3b04093794ee819515091e`) and the
intermediate Phase 4.25 build at
`/storage/roms/.kiddos/kiddos-ui.pre-deploy-20261205-230752-98638` (SHA-256
`5cd9831b80d27f1da52da68ce62782d88c2aee77dc14bf40f2ab0204d7bc6275`). The
existing hardware service, Wi-Fi configuration, media, saves, device settings,
and controller remap were not deployment payloads.

The initial Phase 4.25 launch migrated `experience.conf` from V3 to V4,
retaining the original V3 file at
`/storage/.config/kiddos/experience.conf.pre-v4` with its original SHA-256
`38b4dd387f7aa83c610e2aa9095e2766a8e790479836ad090d78f14b98a8a304`. The
migrated V4 file then had SHA-256
`1b845a7950dbc8e642fbe7746cba3d114735c0dadd0cbed060b236084ca1fb4c`; slots,
audio, brightness, theme, and PIN hashes matched their pre-migration values.
The final one-file UI deployment completed successfully. A follow-up SSH
connection to Blue then timed out on port 22, so the final post-deployment
service, writable-storage, connectivity, and stable-Home checks could not be
repeated. Before that timeout, the first Phase 4.25 post-deployment check had
reported the UI and hardware service, ConnMan, and SSH active, Wi-Fi connected,
storage writable, and no recent UI errors. No reboot or playback was performed.
The final physical Home appearance and interaction remain for owner review.

### Phase 4.25 owner physical acceptance record

The product owner reports that all nine physical acceptance checks passed
and that everything works great. The accepted baseline is commit
`7cdcd5f07b14d519ebfb556813e298798f270632`, with installed UI SHA-256
`e207898a8e15252eae9dcdbdc7b77cbfac0d6cf092201aa29b703a06d4697f7c`.
The checklist below records the tested behavior; it is historical acceptance
evidence, not a request to repeat the checks.

- Parent Center: PIN entry, incorrect-PIN feedback and retry delay, visible
  A/B navigation, Up/Down menu navigation, Left/Right value adjustment, PIN
  change, Home-return lock, and inactivity lock.
- Content: Direct Play and Choose & Play for Games, Movies, Music Playlists,
  and TV Shows; distinct mode-dependent menus; Direct Play assignment
  preservation; artwork, title, and game-platform presentation; Arrange
  pickup, movement, placement, B cancellation, and persisted order; new valid
  installs appended; empty fixed Home tiles visibly disabled.
- Games: Resume, Fresh Start, confirmed Reset Resume Point and checkpoint
  recreation; Easy Mode master/individual assistance behavior; Original style
  defaults and per-game override reset.
- Sound & Display: maximum volume and brightness, immediate clamp when lowered,
  no automatic increase when raised, mute, rocker controls, and persistence
  through a later normal power cycle if independently authorized.
- Wi-Fi: status, available/saved networks, signal/IP/MAC information where
  available, credential entry, confirmation before forgetting, and offline
  child content. Do not turn off Blue Wi-Fi during this review.
- Appearance and information: all eight themes across representative screens,
  artwork unchanged, readable contrast, and actual Device Information values.
- Phase 3 smoke check: fixed Home/collection layouts and transitions, game
  controller behavior, music track selection/shuffle/repeat, movie/TV controls
  and episode progression, volume/mute/brightness/Home controls, and legacy
  START+SELECT exit behavior.

All Phase 4 and Phase 4.25 features in the checklist above are physically
accepted. New Phase 4.5 music changes require their own acceptance.

## Limitations and carried release gates

- A final passive device-health check after the Phase 4.25 redeploy was blocked
  by an SSH timeout. The product owner's subsequent physical review passed all
  nine acceptance checks; this does not establish a new SSH/service health
  sample after the final redeploy.
- Shader capabilities, representative ROMs, and performance are unverified;
  only Original is available. Candidate styles remain deferred until
  validated.
- Phase 3 outstanding items remain open: additional console compatibility,
  independent TV-season acceptance, legacy checkpoint migration behavior,
  music pocket mode, deferred music icon polish, and release endurance.
- Christmas qualification remains open for full movie/episode endurance,
  final storage integrity, release regression, clean firmware build/boot when
  authorized, first-boot identity provisioning, wireless recovery/reboot,
  cold-boot audio, and provisioning/acceptance across all devices.
- Deferred Phase 4/5 scope remains deferred: multiplayer, music pocket mode,
  desktop Media Manager, firmware/kernel development, wireless performance,
  new platforms, and full image construction.

## Decisions made within the approved scope

- Wi-Fi is seeded off only for clean release provisioning. A missing setting
  on existing development Blue means no action, preserving connectivity.
- Brightness cap defaults to 100%, which introduces no new restriction.
- Volume cap retains the pre-existing 40% default; no new restrictive volume
  default was introduced.
- Every per-system visual default remains Original. Candidate effects remain
  unavailable until device validation rather than guessing at installed
  assets or performance.
- The proposed security defaults are implemented as a five-minute inactivity
  lock and five-second delay after five bad PIN attempts.

The previous handoff's Phase 3 acceptance is preserved in
[PHASE3-HANDOFF.md](PHASE3-HANDOFF.md); Phase 2 acceptance remains in
[PHASE2-ACCEPTANCE-2026-12-05.md](PHASE2-ACCEPTANCE-2026-12-05.md).
