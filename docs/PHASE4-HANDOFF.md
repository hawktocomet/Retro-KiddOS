# KiddOS Christmas 2026 — Phase 4 implementation handoff

**Prepared:** December 5, 2026
**Worktree:** `KiddOS-release-christmas-2026`
**Branch:** `release/christmas-2026`
**Starting commit:** `8d59c1638efd84e492c8ba982714dc272ac09ff3`
**Implementation status:** implemented and host/ARM64 checked; deployment and
physical acceptance are pending.

This handoff records the Phase 4 implementation and its evidence. Automated
tests do not establish handheld acceptance. Blue could not be reached during
this session, so no Phase 4 component was installed and no fresh device health
or storage state is claimed.

## Work packages

### Parent Center navigation

The compact settings view is now a vertical, grouped menu with Content, Device,
and Security & Information sections: Games, Movies, Music Playlists, TV Shows,
Wi-Fi, Sound & Display, Appearance, Change PIN, and Device Information. Rows
use the shared palette and selection treatment. A confirms and B backs out;
the existing PIN entry and Wi-Fi credential workflows remain in use.

### Content management

Each category independently stores Direct Play or Choose & Play. The parent
library exposes All, Approved, and Hidden filters; games also have platform
filtering. Rows show artwork, title, approval state, and game platform where
applicable. Bulk actions report the count and affect only the filtered rows;
the operation fails as a whole if hiding would hide a Direct Play assignment.
Choose & Play ordering defaults alphabetically. The order editor supports A
to pick/drop, Up/Down to move, and B to cancel an unfinished move. Newly
approved content is appended when a manually ordered collection already
exists. The four Home categories retain their fixed 2×2 positions and empty
categories are visibly disabled.

New configuration uses `KIDDOS_EXPERIENCE_V3`. Existing V1/V2 settings migrate
without discarding assignments or approved membership. Existing approved
order is retained as manual order; previously assigned Direct Play content is
included in the accepted content set. New catalog items are hidden until a
parent approves them. Switching playback modes preserves the Direct Play
assignment and collection membership independently. Details are in the
[SD-card data contract](SD-CARD-DATA-CONTRACT-v1.md).

### Individual game settings

Games exposes a visible `X GAME SETTINGS` action. Per-game settings retain
Resume/Fresh Start, confirmed Reset Resume Point, the Easy Mode master switch,
individual assistance selection, and a visual-style override. Easy Mode stays
off by default; turning it off retains selections and suppresses them on the
next launch. The accepted Phase 3 checkpoint resolver and reset implementation
remain in use.

No shader effect beyond Original is exposed. Every system default is Original;
the per-game choices are Use System Default and Original. The device's
installed RetroArch filters and their performance could not be inspected or
tested while Blue was unreachable. LCD/CRT/soft-pixel candidates remain
unavailable until capability and performance checks on the handheld.

### Sound, display, and Wi-Fi

Maximum volume reuses the persisted shared audio policy and hardware-service
reload path. Maximum brightness is persisted in
`brightness-limit.conf` and enforced by the hardware service on startup,
rocker input, and policy reload. Lower limits clamp current output; raising a
limit does not raise current output. Brightness defaults to 100% when no
setting exists. Audio percentages are logical control values, not sound
pressure measurements. Existing mute routing and audio guard behavior are
preserved.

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

Device Information reads hostname, build version, battery, `/storage`
capacity/free space, and counts from the actual game, movie, playlist, and TV
catalogs. Unavailable readings are labeled unavailable.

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

- `experience.conf`: V3 stores, for each of Games, Movies, Music, and TV, a
  mode (`D` or `C`), ordered Choose & Play membership, approved/hidden state
  references, and order mode (`A` or `M`), followed by legacy music options.
  Paths are validated ROM-root-relative references. Older versions migrate in
  place; malformed files fail closed.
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
- PIN: `/storage/.config/kiddos/parent-pin/pin.hash` contains one OpenSSL
  SHA-512 crypt (`$6$`) hash line, salted, mode `0600`; its directory is mode
  `0700`. It never contains a plaintext PIN. The first-use default is `1234`.
  For Phase 5 offline reset, with the SD card mounted on the desktop, remove
  only `parent-pin/pin.hash`; next initialization creates the default PIN.
  Preserve all other files and directories. Do not clear the KiddOS config,
  content, restrictions, identity, or progress. The desktop Media Manager is
  not part of Phase 4.
- Theme provisioning contract: write a valid `theme.conf` atomically before
  first boot; an absent file keeps Blue. Device name and unique identity
  provisioning remain Phase 5 work.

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
- Incremental-deploy dry-run tests passed, including the device-remap
  preservation mode. All four release-image regression scripts passed,
  including intentional Wi-Fi-off startup/recovery handling. Final
  `git diff --check`, shell syntax checks, and image-builder shell parsing
  passed.
- Workstation and build workspace had about 54 GiB free before build work.
  No full firmware image was built.

ARM64 artifacts and rollback copies are local in the external
`Build-Workspace`:

- UI: `build/arm64/kiddos-ui`; previous artifact retained at
  `build/arm64/kiddos-ui.pre-build-20261205-214010`.
- Hardware service: `build/arm64/hardware-service/retropixel-server`; previous
  artifact retained at
  `build/arm64/hardware-service/retropixel-server.pre-phase4-20261205`.

These are build checksums only, not installed-device checksums.

Implementation commits on `release/christmas-2026`:

- `69d99d7` — implement Phase 4 Parent Center.
- `9a8ad34` — persist parent Wi-Fi policy across startup.
- `f1bba9e` — preserve device remap during incremental deployment.

## Blue deployment and physical acceptance

SSH to Blue using the locally configured `KIDDOS_DEVICE` timed out on
connection. The UI and hardware service were not
deployed. No fresh service, ConnMan/SSH, storage, recent-error, installed
checksum, or controller-remap check could be made. Historical Phase 3 health,
capacity, and remap values in the earlier handoffs are not fresh Phase 4
verification. The device was not rebooted, Wi-Fi was not disabled, and no
physical content or settings were changed.

Deployment remains an outstanding gate. When Blue is reachable, the next
operator must first capture current files/services and storage, retain
rollback, verify SSH, deploy incrementally with checksums, confirm the
installed controller remap is unchanged (use
`KIDDOS_PRESERVE_GAMBATTE_REMAP=1` with the incremental deployer), then check
the UI/hardware services, ConnMan, SSH, storage writability/capacity, and
recent storage errors. Leave Blue at normal KiddOS Home. Do not reboot it.

The owner should then evaluate the combined experience in one independent
session:

- Parent Center menu, PIN entry/change/lock, and visible A/B navigation.
- Direct Play and Choose & Play for all four categories; approval filters,
  bulk scope, manual order, new-content visibility, and empty Home tiles.
- Game Resume, Fresh Start, confirmed reset and checkpoint recreation, Easy
  Mode/cheat selection, and Original visual styles.
- Volume/brightness caps, mute, rocker controls, and persistence after a
  later normal power cycle (only if independently authorized).
- Wi-Fi status/scan/connect/forget and offline child playback; do not disable
  Blue Wi-Fi during unattended checks.
- All eight themes across representative screens, plus Device Information.

Record owner feedback as physical acceptance only after it is supplied. No
Phase 4 feature is physically accepted yet.

## Limitations and carried release gates

- The new screens and input paths are automated-tested and compile at ARM64,
  but have not been inspected on Blue at 720×720. Visual clipping, actual
  theme readability, device-specific ConnMan metadata, service enforcement,
  and persistence need physical review.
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
