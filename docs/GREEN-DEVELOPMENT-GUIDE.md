# Green development and hardware regression guide

Updated 2026-12-13. Green is the only future hardware regression target.
Blue and Purple are permanently out of scope. No device was contacted and no
SD card was accessed for this guide.

## Starting point and independent workspace

The authoritative starting point is KiddOS `main` at
`370a5802ef9143735f533997e2cdda52801034b0`. The fresh clone used for host
validation is `/home/hawk/Projects/Retro-Pixel-Pocket/KiddOS-Green`; its
`main` and `origin/main` both matched that commit before testing. Build output
is under this clone's ignored `build/` directory. The source and tests do not
read old development worktrees or their build artifacts.

## Host build dependencies

For a Debian/Ubuntu host, install the UI build and regression dependencies:

```sh
sudo apt-get update
sudo apt-get install -y git ca-certificates cmake g++ pkg-config python3 python3-pil \
  libsdl2-dev libsdl2-image-dev libsdl2-ttf-dev mpv ffmpeg
```

The working UI uses C++17, CMake, a C++ compiler, pkg-config, SDL2,
SDL2_image, SDL2_ttf, Python 3, and Pillow (for generated bezel metadata).
`mpv` and `ffmpeg` enable the movie playback integration/regression checks;
without them, some existing movie checks can skip. Shared-control and
hardware-service suites compile their tests with a C++17 compiler and Make.
The CI workflow installs the corresponding build packages.

The host was observed with CMake 4.4.4, g++ 16.2.1, pkg-config 3.0.10,
Python 3.14.8, SDL2 2.32.74, SDL2_image 2.8.12, SDL2_ttf 2.24.0, Pillow
13.0.0, mpv 0.41.0, and FFmpeg available. The AArch64 cross-compiler was GCC
16.2.0. These are observations, not a checked-in lockfile: distro package
updates can change exact build outputs. Capture package versions with
`cmake --version`, `g++ --version`, `pkg-config --modversion sdl2 SDL2_image SDL2_ttf`,
`python3 --version`, `python3 -m pip show Pillow`, `mpv --version`, and
`ffmpeg -version` when recording a future validation run.

## Reproducible host commands

From the clone root:

```sh
git switch main
git pull --ff-only
git rev-parse HEAD
git status --short
cmake -S device/working-ui -B build/green-host -DCMAKE_BUILD_TYPE=Release
cmake --build build/green-host --parallel 2
for test in device/working-ui/tests/run-*-tests.sh; do bash "$test"; done
bash device/shared/tests/run-shared-control-tests.sh
make -C device/hardware-service test
```

The test loop runs the UI's existing suite. Keep optional movie tools installed
to exercise the MPV Watch Later resume integration instead of accepting a
skip. These commands build and test on the host; they do not make a firmware
image or prove device behavior. `build/` and test executables are generated
locally and are not source inputs.

## Fresh-clone validation already completed

On 2026-12-13, the fresh clone above was checked out at
`370a5802ef9143735f533997e2cdda52801034b0`, which matched `origin/main`.
The complete host frontend configured and built. All 35 UI test scripts
passed, including the MPV movie resume integration. Shared-control tests and
`make -C device/hardware-service test` passed. No suite skipped. The clone was
clean after validation. The captured host log is outside the repository at
`/tmp/kiddos-green-validation-370a580.log`.

This verifies that the baseline can build and run its host tests from a fresh
clone without historical worktrees. It does not establish a pinned,
bit-for-bit toolchain or an image build. The tracked ARM64 service executable
does not match the available clean cross-build; its provenance remains a
release blocker in the [licensing and distribution review](LICENSING-AND-DISTRIBUTION-STATUS.md).

## Green bring-up gate

Do not connect or write anything until the owner explicitly identifies Green
and authorizes that hardware session. Positive identity requires the owner's
identification plus an on-device physical label/serial match. A network name,
address, or remembered configuration alone is not positive identity. If the
physical and software identity do not agree, stop. Keep serials, addresses,
user data, and raw inventories in a private local record; do not put them in
GitHub or this repository.

### 1. Establish identity and baseline

- Record the owner-confirmed Green identity privately and match it to the
  physically inspected unit before connection.
- Record current OS/firmware versions, boot mode, storage device models and
  capacities, partition table, filesystem types, free space, UI/service
  versions, and hashes of files that will be replaced.
- Use read-only inspection first. Do not infer the present hardware state from
  source history or host build artifacts.

### 2. Back up storage and prove recovery

- Power down through the current supported shutdown path before removing media.
- Identify the SD card by physical removal/reinsertion plus model, capacity,
  and stable local device path. Never select a disk based only on its current
  `/dev/sdX` name.
- Prefer a hardware write blocker for the original. Verify the source device
  and that all its partitions are unmounted before imaging.
- Save a full raw image, partition-table dump, filesystem inventory, image
  byte count, and SHA-256 on a separate host disk. Read the image back and
  verify its hash; retain a second copy on separate storage.
- Test recovery on a spare card of sufficient capacity before changing
  Green's original card. Preserve the verified original image as rollback.

Prepared host-side inventory/backup command template (fill the variables only
after identity is verified; do not run this template against an unverified
device):

```sh
export GREEN_SD_DEVICE=/dev/disk/by-id/REPLACE_WITH_VERIFIED_CARD
export GREEN_BACKUP_DIR=/path/on/separate/storage/green-baseline
test -b "$GREEN_SD_DEVICE"
mkdir -p "$GREEN_BACKUP_DIR"
lsblk -o NAME,MODEL,SERIAL,SIZE,RO,TRAN,MOUNTPOINTS "$GREEN_SD_DEVICE"
sudo sfdisk --dump "$GREEN_SD_DEVICE" > "$GREEN_BACKUP_DIR/partition-table.txt"
sudo dd if="$GREEN_SD_DEVICE" of="$GREEN_BACKUP_DIR/green-before.img" \
  bs=4M iflag=fullblock status=progress conv=fsync
sha256sum "$GREEN_BACKUP_DIR/green-before.img" \
  > "$GREEN_BACKUP_DIR/green-before.img.sha256"
```

Keep the resulting identity and storage metadata private. Do not run the
restore/write form of `dd` until the owner separately authorizes that exact
recovery action and the destination is re-identified. Restore only to a spare
card during rehearsal; verify the written-card hash and boot/recovery before
relying on it.

### 3. UI deployment and rollback

- Finish the identity, baseline, verified backup, and spare-card recovery
  gates first.
- Build and pass the host checks above at the reviewed commit. Record the
  exact commit and artifact hashes privately.
- Inspect and validate Green's supported UI deployment path. Keep its existing
  hardware service unchanged during UI acceptance; the tracked service ELF is
  a separate licensing/distribution blocker in issue #11 and must not be
  packaged or deployed until that review is cleared. Reconstructing the exact
  historical service binary is not a Green bring-up requirement.
- Stage the UI without overwriting the known-good copy, verify transferred
  hashes, retain the prior UI and configuration, and agree on a tested
  recovery route before the first write. Stop if any path or artifact differs
  from the reviewed manifest.
- For rollback, restore the previous UI/configuration and, if needed, the
  verified SD baseline using the rehearsed recovery process. Confirm normal
  boot and shutdown before resuming tests.

### 4. Hardware regression acceptance matrix

Run each case against the recorded baseline and the candidate commit. Capture
pass/fail, steps, expected/observed behavior, logs, and relevant private
measurements. Keep personal content out of evidence uploaded to GitHub.

| Area | Acceptance checks |
| --- | --- |
| Controls and navigation | D-pad, confirm, back, shoulder/select controls; focus order, hold/repeat, overlays, recovery from rapid input, and return paths. |
| Game playback | Launch representative single-player games, controls/audio, suspend/resume if supported, exit to UI, saves, and no multiplayer-dependent flow. |
| Movie playback | Start/pause/seek/resume/stop, Watch Later state, audio/video sync, decoder failure, and return to UI. |
| TV playback | Browse/select episodes, playback, episode transitions, resume/stop behavior, and error recovery. |
| Music playback | Browse, play/pause/seek, playlists, repeat/shuffle behavior, track transitions, pocket/sleep behavior, and return to UI. |
| Story and audiobooks | Browse Story items, playback controls, progress persistence/resume, missing/corrupt media handling, and return to UI. |
| Parent Center | Authentication/PIN flow, settings display and persistence, child-safe return paths, and lockout/error behavior without recording private PINs. |
| Sleep, shutdown, restart | Enter/exit sleep, supported shutdown and restart paths, audio stop, process cleanup, and a clean subsequent boot. |
| Artwork and UI performance | Representative library scrolling, image decode/fallback, correct aspect fit, no upscaling above the 720 px source limit, memory/cache behavior, and measured responsiveness. |
| Recovery and rollback | Restore the known-good UI/configuration or rehearsed spare-card image and verify normal startup. |

Issue #7 tracks the identity/storage/recovery gate. Issue #10 tracks artwork
quality, cache, memory, and performance acceptance. Issue #3's true-mute
investigation also requires Green hardware evidence. A host test pass does not
close any physical acceptance item.
