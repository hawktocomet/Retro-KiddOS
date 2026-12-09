# KiddOS Factory Stabilization — 2026-12-09

This handoff supersedes the pre-acceptance status in
[`2026-12-09-morning-handoff.md`](2026-12-09-morning-handoff.md). Owner
observations below are kept separate from host validation of the corrected
candidate.

## Executive summary

The owner physically accepted the earlier Wi-Fi recovery candidate on the
disposable card: direct KiddOS boot, Wi-Fi/SSH, reconnect after reboot, manual
content installation, game launch and save/resume, and movie, music, and TV
playback were reported working. That is acceptance of the earlier candidate
only.

The game-launch failure is now explained: the writable RetroArch configuration
was missing `savestate_directory`. The launcher had reported an unrelated ROM
root failure. The factory builder now provisions and validates a save-state
directory inside the documented KiddOS game-progress area. Movie playback
already requested MPV resume; movie startup now also creates and validates its
watch-later directory. The journal boot failure remains unresolved at root
cause because device logs could not be read.

A corrected candidate image, compressed image, and empty GAMES partition
template are available and pass host validation. **The corrected candidate has
not been written to an SD card or physically accepted.** No handheld or card
was modified during this work. Host free space is 24 GiB, above the 15 GiB
minimum.

## Findings and changes

### Games and progress

- Confirmed cause from the owner’s manual recovery: RetroArch lacked
  `savestate_directory` in `/storage/.config/retroarch/retroarch.cfg`; creating
  the directory and adding that setting restored launch and progress.
- The factory now sets
  `/storage/.config/kiddos/game-progress/states`, creates the directory, and
  validates that setting and `sort_savestates_enable` both in the writable
  STORAGE defaults and in the assembled ext4 read-back.
- `GameProgressStore` now distinguishes an unverified ROM path, missing core,
  missing/invalid save-state directory, and missing core information. The
  launcher reports the actual issue instead of always blaming the ROM root.
- Existing progress fingerprints, preservation behavior, Reset Resume Point
  safeguards, and native save routing remain in place. The chosen location is
  documented in [`GAME_LIBRARY.md`](../GAME_LIBRARY.md) and the SD-card data
  contract.

### Persistent journal

- Root cause is **not confirmed**. Owner reported a boot-time status 1 and a
  successful manual restart. The UUID symlink race remains a hypothesis.
- The service now orders after `var.mount`, `local-fs.target`, and
  `storage.mount` without requiring STORAGE, so the best-effort service does
  not pull in a mount or gate KiddOS Home. Its failure messages distinguish an
  absent mount, wrong filesystem, UUID mismatch, and filesystem error.
- Read-only SSH inspection was attempted through `kiddos-blue` and denied by
  host authentication. No device credentials were read or changed, and no
  device logs were available to establish the boot failure’s cause.

### Movies

- The documented product behavior already intends movie resume. The launcher
  already supplied MPV’s `--save-position-on-quit=yes`,
  `--resume-playback=yes`, and a dedicated watch-later path.
- Movie startup now creates and checks that directory before starting MPV,
  matching the TV launcher’s preparation behavior. Failure is reported
  explicitly. This is a targeted candidate correction; physical root cause
  and physical movie resume after the change remain unverified.
- The host MPV 0.41 integration test saved and resumed a synthetic 60-second
  clip at 20 seconds. An additional host run resumed from 20, 50, 55, and 58
  seconds. These runs do not establish behavior of the handheld’s packaged
  MPV or physical acceptance. TV’s current saved resume is the selected
  episode index, so it is not identical to movie timestamp resume.

## Candidate artifacts

Directory:

`build/factory-release/20261209-final-stabilization-aa217b0/`

| Artifact | Bytes | SHA-256 |
| --- | ---: | --- |
| `kiddos-owned-boot-2026-12-07.img` | 7,948,206,080 | `c29d182b045911c415d630915fac69e2317298b376eb00eecbb9e299027a668d` |
| `kiddos-owned-boot-2026-12-07.img.gz` | 2,188,502,983 | `7a89db87033d1fc852c1cef49ee1a8a2e02a8672190bc8164f3771ea08c63c4d` |
| `GAMES.template.exfat` | 4,710,203,392 | `29dc226802c8805b39d46eaa1c37e06cd91fc40ae84aa29ce018bfe2b4a2504f` |

[`SHA256SUMS`](../../build/factory-release/20261209-final-stabilization-aa217b0/SHA256SUMS)
passes for all three files. The compressed stream was fully decompressed and
its digest matched the raw image. The GAMES template digest matches partition
3; its entertainment category directories are empty. The manifest records the
payload source commit (`aa217b0`) and final validation commit (`7b9d9d4`), and
states `device_bootability=not-tested` and `physical_acceptance=pending-owner`.

The initial builder run stopped before packaging because a stale static
predicate expected `--mountpoint` while the shipped diagnostics use the
shared `describe_mount()` helper. That validator was corrected, the assembled
raw image and saved SYSTEM/STORAGE read-backs were revalidated, and packaging
resumed without repeating filesystem assembly. The recovered scratch is
retained and marked `recovered`. Build-log provenance buffering was corrected
as well.

Earlier recovery candidate, retained unchanged:

`build/factory-release/20261208-wifi-ssh-stabilization-76ecaa4/kiddos-owned-boot-2026-12-07.img`

SHA-256: `f0ee2ca8959c5938d9f59a6404e07f6b6e741141f6fb2d326c850e411a479e54`.
It matches its saved checksum. Owner’s raw card read-back and physical
acceptance apply to that earlier candidate, not the corrected candidate above.

## Automated verification

Passed focused tests and build checks:

- `bash device/working-ui/tests/run-game-progress-store-tests.sh`
- `bash device/working-ui/tests/run-game-launch-profile-tests.sh`
- `bash device/working-ui/tests/run-movie-watch-later-directory-tests.sh`
- `bash device/working-ui/tests/run-mpv-output-config-regression-test.sh`
- `python3 tools/release-image/tests/factory-provisioning-test.py`
- `python3 tools/release-image/tests/factory-boot-diagnostics-test.py`
- `python3 tools/release-image/tests/journal-storage-startup-test.py`
- `python3 tools/release-image/tests/build_safety_test.py` — 7 tests passed
- ARM64 KiddOS UI cross-compile with `-Wall -Wextra -Werror`; output hash
  `e88c5b7ea09c1e0d5510163e3fc68738ec13aaaefa010ec133bdc7dc4cacddd5`
- Factory input hashes, source-tree pin, host tools, and image geometry
  preflight.
- Final image partition geometry, boot FAT, kernel/DTB/boot configuration,
  ext4, exFAT, SquashFS, systemd dependencies, runtime inventory, STORAGE
  RetroArch configuration, save-state directories, content-free GAMES
  template, and compressed-image round trip.
- `sha256sum -c SHA256SUMS` — all three artifacts `OK`.

No tests were skipped in these focused runs. The complete repository test suite
was not run. Automated host checks and the earlier owner acceptance do not
establish physical acceptance of the corrected candidate.

## Storage and preservation

- `build/overnight-image-scratch` was absent after restart; there was no data
  at that named path to reuse or remove.
- The build’s existing `keep=3` failed-run retention removed the oldest
  generated scratch marked failed when the new failed run was recorded. No
  release image, stock input, original Christmas release, or physical card was
  targeted. The current recovered build scratch and the separate Wi-Fi
  recovery-candidate scratch remain preserved.
- Current free space: 24 GiB. The original stock image, known-working
  Christmas release, earlier recovery candidate, and failing physical card
  remain unchanged. Media Manager and entertainment source files were not
  modified.

## Commits and push

Branch: `stabilization/wifi-ssh-recovery-2026-12-08`

All commits below were pushed to `origin`:

- `aa217b00f9e3498531e5f7a20d4d39819285240a` — game-progress, movie resume
  preparation, journal ordering/diagnostics, factory defaults and GAMES
  template.
- `594fb48` — align assembled mount-diagnostic validation with the shipped
  mount helper.
- `e2b5537` — preserve recovered build scratch evidence.
- `7b9d9d4` — flush build provenance into the release log.

The pre-existing untracked `--help/` path remains untouched.

## Owner verification steps

1. Verify the release artifacts on the workstation:

   ```sh
   cd ~/Projects/Retro-Pixel-Pocket/KiddOS-Factory/build/factory-release/20261209-final-stabilization-aa217b0
   sha256sum -c SHA256SUMS
   ```

2. When ready to provision, use **only the disposable 8 GB test card**. Keep
   the previously working card and failing original card unchanged. Identify
   the target after inserting the disposable card with `lsblk` and use its
   stable whole-card `/dev/disk/by-id/...` path. The image is exactly
   7,948,206,080 bytes. After independently confirming that device path, write
   the raw `.img` and flush it:

   ```sh
   sudo dd if=kiddos-owned-boot-2026-12-07.img \
     of=/dev/disk/by-id/REPLACE_WITH_DISPOSABLE_CARD bs=4M conv=fsync status=progress
   sync
   ```

   Verify the whole image read-back before booting:

   ```sh
   sudo cmp -n 7948206080 kiddos-owned-boot-2026-12-07.img \
     /dev/disk/by-id/REPLACE_WITH_DISPOSABLE_CARD
   ```

3. Boot that disposable card on Blue and freely evaluate direct boot to Home,
   KiddOS Wi-Fi connection, SSH, clean-reboot Wi-Fi reconnection, a supported
   Gambatte game with automatic save and resume, controller exit, movie
   mid-play exit and resume, music playlist playback, and TV episode playback
   and resume. For the short movie sample, leave it mid-play rather than at
   completion so the test checks resume away from the end of the file.

4. If SSH is available, collect only non-secret status and journal evidence:

   ```sh
   KIDDOS_DEVICE=kiddos-blue
   ssh "$KIDDOS_DEVICE" 'systemctl is-active connman.service sshd.service kiddos-home.service kiddos-journal-storage.service; systemctl --failed --no-pager; journalctl -b -u kiddos-journal-storage.service --no-pager; grep -F "savestate_directory = \"/storage/.config/kiddos/game-progress/states\"" /storage/.config/retroarch/retroarch.cfg; test -d /storage/.config/kiddos/game-progress/states'
   ```

5. If Wi-Fi/SSH is unavailable, safely shut down and remove only the
   disposable card. Retrieve its bounded diagnostics offline with the
   read-only helper from an Arch workstation:

   ```sh
   sudo ~/Projects/Retro-Pixel-Pocket/KiddOS-Factory/tools/release-image/retrieve-boot-diagnostics.sh \
     /dev/disk/by-id/REPLACE_WITH_DISPOSABLE_CARD \
     "$HOME/kiddos-owner-evidence-2026-12-09"
   ```

Report corrected-candidate physical acceptance only after these checks are
performed on that candidate. Until then it remains a host-validated,
physically unaccepted release candidate.
