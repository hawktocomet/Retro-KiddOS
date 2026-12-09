# Morning Handoff — Recovery and Stabilization — 2026-12-09

## Executive summary

The interrupted build did finish assembling a raw Wi-Fi/SSH recovery candidate.
After restart, its SHA-256 matched the saved checksum and `sfdisk --verify`
reported no partition-table errors. It is a verified **candidate**, not a
physically accepted release: no SD card was written, and Wi-Fi association,
SSH, game launch, and media playback remain unaccepted on hardware.

Offline evidence establishes a Wi-Fi startup race that could revert the
validated wireless driver. Commit `76ecaa4` corrects that ordering, repairs
diagnostics, and adds a local recovery path. The evidence does not establish
that this race alone caused the owner's connection failure. The game-launch
source and packaged emulator/core files appear intact, but no physical launch
record identifies the runtime failure. Leave the failing and known-working
cards unchanged until an owner test on a separate candidate card.

The 4 GiB obsolete diagnostics-only scratch run was inspected and removed. The
retained 7.3 GiB partition read-back workspace and all firmware inputs remain
untouched. Available host space is 35 GiB, above the 15 GiB floor. The manual
Christmas content fallback and Media Manager checkpoints are ready for review.

## Restart recovery and storage

- Factory worktree: `stabilization/wifi-ssh-recovery-2026-12-08`, clean at
  `35f279d` except for a pre-existing untracked `--help/` path, which was left
  untouched.
- The 4 GiB run under `build/overnight-image-scratch` was an earlier failed,
  diagnostics-only build that stopped on a host `systemd-analyze` sandbox
  error. It was not used for the recovery candidate. Its contents had already
  been removed; the now-empty directory was removed with `rmdir`.
- The separate 7.3 GiB workspace at
  `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/.kiddos-image-scratch-wifi-ssh-20261208/`
  remains because it contains final partition read-backs used to validate the
  candidate. The original stock image, original Christmas release, failing
  card, and recovery evidence were preserved.
- Current `df -h /home`: 35 GiB available. Work in this resumed session used
  small temporary test data; no full image copy was made.

## Phase A — Handheld recovery

### Wi-Fi and SSH findings

The read-only failing-card evidence recorded this sequence: the validated
Aircrack driver was selected; the wireless health check ran before
`kiddos-runtime-integrity.service` was active and deferred; the following boot
had no certified marker and reverted to the stock driver. Later boots showed
ConnMan and `sshd` active and `wlan0`/`p2p0` present. Those observations do not
prove that the handheld associated with the home network or accepted SSH.
The persistent journal unit also failed because `/usr/bin/findmnt` is absent
from the supplied firmware.

Commit `76ecaa40249c9142a76395e72aa8482feb2501ad`:

- Orders wireless health checks after runtime-integrity verification.
- Uses `/proc/self/mountinfo` for mount identity instead of the unavailable
  `findmnt` executable.
- Adds bounded, credential-filtered boot and launch diagnostics.
- Adds an explicit local FAT-marker recovery path to enable the Wi-Fi
  preference and start D-Bus, ConnMan, and SSH; it does not reboot the device
  or discard saved ConnMan profiles.
- Only re-arms the validated Aircrack module if its installed checksum
  matches.

This is an evidence-backed correction for the observed driver fallback and
diagnostic failure, not proof that the Wi-Fi problem is fully solved. No
recovery marker was put on the failing card.

### Candidate image and verification

- Image:
  `build/factory-release/20261208-wifi-ssh-stabilization-76ecaa4/kiddos-owned-boot-2026-12-07.img`
- Size: `7,948,206,080` bytes.
- SHA-256:
  `f0ee2ca8959c5938d9f59a6404e07f6b6e741141f6fb2d326c850e411a479e54`.
- Post-restart `sha256sum -c SHA256SUMS`: **OK**.
- Post-restart `sfdisk --verify`: **No errors detected**.
- The saved image validation also records byte-for-byte partition read-backs,
  read-only FAT/ext4/exFAT checks, embedded SYSTEM/KERNEL/DTB hashes, and
  Wi-Fi configuration checks. Details are in
  [candidate validation](2026-12-09-wifi-ssh-image-validation.md).
- The interrupted packager did not create its compressed image, normal
  builder manifest, or build-success record. The verified raw image is
  available as a candidate; do not describe it as a finished or accepted
  Christmas release.

### Game launch investigation

The launch path from slot references through `GameCatalog`,
`GameLauncher`, RetroArch, and process exit was traced. The accepted launcher
and catalog source files are unchanged from `release/christmas-2026`. The
candidate contains RetroArch, seven cores and their `.info` files, and the
required configuration/profile files. Host launch-profile, catalog, and input
tests pass. The existing native library-data suite also passes.

There is no retained physical launch log with the selected game, platform,
ROM path, failed unit, or RetroArch exit code. A mount issue, content/core
mismatch, or runtime-only emulator error cannot yet be distinguished. No
services, kernel, DTB, or emulator settings were changed speculatively. See
[game-launch investigation](2026-12-09-game-launch-investigation.md).

### Offline evidence retrieval and physical gate

Candidate diagnostics are bounded and credential-filtered. After a separate
candidate card has been used for owner testing, retrieve logs read-only with
the generic whole-card reader (it checks capacity and partition identity and
does not mount or repair filesystems):

```sh
cd ~/Projects/Retro-Pixel-Pocket/KiddOS-Factory
sudo bash tools/release-image/retrieve-boot-diagnostics.sh \
  /dev/disk/by-id/REPLACE_WITH_THE_CANDIDATE_CARD_ID \
  "$HOME/kiddos-owner-evidence-2026-12-09-candidate"
```

Use a new output directory. Do not substitute the original working card or
the failing card. For the offline Wi-Fi recovery marker and its exact contents,
see [offline recovery instructions](../../tools/release-image/OFFLINE-WIFI-RECOVERY.md);
that marker is for a separately authorized candidate card only.

Owner acceptance on a separate candidate remains necessary: confirm boot to
KiddOS Home; connect to the home Wi-Fi from KiddOS; verify association, an IP
address, and SSH; launch one known-supported GB/GBC game; then collect the
diagnostics before safely removing that card. Movie, music, and TV playback
also remain unverified. Automated image and host tests are not physical
acceptance. No imaging or physical-card command was run during this work.

### Christmas fallback

The previous working Christmas release remains the recovery fallback. The
manual guide documents content paths and same-stem artwork for games and
movies, numbered playlist tracks and cover art, and show/season/ordered
episode layouts. KiddOS Parent Center continues to own featured/hidden
content, Direct Play versus Choose & Play, and on-device ordering. It instructs
the owner to copy selected entertainment onto a separate card and preserve
the original sources and cards. See
[manual content fallback](2026-12-09-christmas-manual-content-fallback.md).

## Phase B — Handheld/desktop contract

Media Manager assigns entertainment and publishes handheld-compatible files;
KiddOS remains the owner of visibility, featured content, and playback mode.
The new `test_handheld_catalog_integration.py` creates a disposable library,
publishes one game, movie, playlist, and TV season, and loads those paths
through the actual native KiddOS `loadConfiguredItems` catalog reader. It
checks generated artwork/content paths and confirms original source hashes
are unchanged. Its fake core file verifies catalog presence checks only; it
does not launch an emulator or use physical owner media.

## Phase C — Media Manager functional stabilization

The functional branch retains the indexed Libretro artwork resolution,
persistent cache, safe `gamelist.xml` discovery, NAS artwork discovery,
manual candidate search, ArcadeDB lookup, and review of ambiguous results.

This checkpoint also includes:

- Deterministic full-stem filename generation with Unicode normalization,
  Windows/exFAT-invalid character handling, readable hash suffixes for
  truncation collisions, and preserved numbering/extensions. Generated
  movie, episode, playlist, track, and sidecar paths are checked by the real
  publication validator.
- Preflight that names blocking items and reasons, distinguishes drafts and
  preparation in progress, and offers an explicit ready-items sync. Partial
  sync preserves existing content and does not silently replace/remove it.
- R-Type's unresolved FBNeo/DAT/dependency requirement remains a review
  blocker; the UI now exposes the item and its detail and lets ready items be
  synchronized without marking R-Type valid.
- Linux safe removal flushes writes, revalidates card identity, unmounts every
  card partition, verifies unmount completion, and refuses busy or changed
  devices without force. The UI also refuses removal during a pending sync
  recovery transaction. Automated tests use disposable virtual devices, not
  physical SD cards. Windows still relies on the native Safely Remove Hardware
  flow; app-driven Windows ejection and Windows physical acceptance remain
  deferred.
- The C++ catalog integration test described above. On the functional branch,
  the complete desktop suite passed **121 tests** with **13 skips**.

## Phase D — Frontend redesign

The separate UX branch presents a branded four-category dashboard, device
cards, artwork grids, discoverable playlist/season editing, and persistent
background activity status while allowing browsing during preparation. The
branch retains the functional backend base and includes the same native
catalog integration test. Its complete desktop suite passed **122 tests**
with **13 skips**.

Representative host-rendered screenshots are in the ignored local directory
`build/overnight-ux-screenshots/`, including
[empty dashboard](../../build/overnight-ux-screenshots/consumer-dashboard-empty.png),
[device dashboard](../../build/overnight-ux-screenshots/consumer-dashboard-device.png),
[Games browse](../../build/overnight-ux-screenshots/06-shared-library-games.png),
[music playlists](../../build/overnight-ux-screenshots/09-music-playlist-management.png),
and [TV season editing](../../build/overnight-ux-screenshots/10-tv-season-management.png).
These synthetic Qt screenshots and tests do not establish owner usability
acceptance. Activity still uses one worker rather than a general task queue;
not every operation supports cancellation or retry.

## Phase E — Provider proof of concept

No new movie/music/TV provider proof-of-concept or owner-NAS sample benchmark
was run. This remains deferred because Wi-Fi and game-launch physical
acceptance are open. Existing provider unit tests use synthetic/mocked cases;
the optional live Games artwork and NAS checks were not treated as evidence of
general-purpose media identification. Do not claim the owner's NAS has been
bulk imported.

## Verification and skipped tests

Factory recovery checks recorded in the candidate validation report passed,
including `offline-network-recovery-test.py`,
`factory-boot-diagnostics-test.py`, `wifi-startup-recovery-test.sh`,
`retroarch-input-regression-test.sh`, `factory_audit_test.py` (6 tests), and
`build_safety_test.py` (6 tests). The existing native
`device/working-ui/tests/run-library-data-tests.sh` suite passed. These are
host checks, not hardware acceptance.

The 13 Media Manager suite skips were opt-in or platform/environment gated:

- Five media preparation tests and one media end-to-end test require an
  explicitly supplied `KIDDOS_TEST_FFMPEG`.
- One 4 GiB transfer test is opt-in (`KIDDOS_TEST_LARGE=1`).
- One Windows junction test only runs on Windows.
- The exFAT synchronization integration test and Qt exFAT acceptance each
  require an explicitly supplied disposable exFAT loop image/mount; the Qt
  acceptance additionally requires FFmpeg and a normal desktop user.
- Three live Games artwork/NAS acceptance tests require the explicit live-test
  flag and, for owner files, an explicitly supplied ROM directory. No live
  provider benchmark was run.

The Qt widget workflow did run available local FFmpeg synthetic movie, music,
and TV preparation. It does not substitute for real owner media or a physical
handheld test.

## Branches, commits, and pushes

Factory branch `stabilization/wifi-ssh-recovery-2026-12-08` is pushed to the
configured GitHub origin:

- `76ecaa40249c9142a76395e72aa8482feb2501ad` — recovery and diagnostics fixes.
- `2c709a8` — candidate image verification record.
- `476fddc` — game-launch investigation.
- `35f279d` — Christmas manual fallback guide.

Media Manager functional branch `fix/functional-stabilization-2026-12-08` is
at `e4dc300e36b381c040901b7c0bab334fb04b2d16`. UX branch
`ux/consumer-dashboard-2026-12-09` is at
`2680f4e353187057c3bcb75df5ffecd75c514c23`. Both were pushed to the clone's
configured `origin`, which is the local repository
`/home/hawk/Projects/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch`; this is not
an external hosting push.

## Next steps in priority order

1. Owner tests Wi-Fi association and SSH on a separate candidate card; retain
   diagnostics if either fails.
2. On that same candidate, test one supported GB/GBC game and inspect its
   recorded path/core/RetroArch exit status if it returns to Home.
3. Complete owner movie, music, and TV playback checks using a small known
   supported sample of each.
4. Resolve R-Type against the exact deployed FBNeo revision and authoritative
   matching DAT/dependencies; leave it pending until verified.
5. Continue Media Manager provider proof-of-concept, activity queue, and
   usability work only after the handheld release gate is stable.

The project is **not physically recovered or release-accepted** as of this
handoff.
