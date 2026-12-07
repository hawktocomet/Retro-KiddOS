# KiddOS stock-image builder

`build.sh` turns a checksum-pinned FunnyPlaying Retro Pixel Pocket V1.1.3
image into a flashable KiddOS image. It copies the stock image first, then
replaces only the SquashFS `SYSTEM` file in the disposable copy. The stock
input, recovery image and deployed devices are never written. The personal
Christmas candidate can also use the accepted Linux DTB as described below.

The builder installs the maintained ARM64 frontend, hardware service, Wi-Fi
helper, UI assets, Gambatte core, RetroArch profiles, ALSA/mpv settings,
startup units and the Aircrack overlay package. It removes the stock WebUI,
masks the stock rocker-volume service, and patches the stock autostart script
so it does not launch the legacy hardware daemon or reset KiddOS's mixer policy.

The stock RetroArch udev and SDL profiles map the volume-rocker input to R2
and fast-forward. The image disables both bindings in both profiles, and the
first-boot seeder selectively repairs existing profiles while preserving all
other mappings. RetroArch reads persistent profiles from `/storage/joypads`.
Gambatte's X/Y Turbo A/B inputs are redirected per core to unused L3/R3
controls. This keeps X/Y behavior independent of other emulator cores.

Audio from RetroArch and MPV uses the shared `alsa-output.conf` PCM named
`kiddos_guard`. The hardware service initializes its ALSA boolean mute gate
before the frontend starts. During output restoration it keeps the gate closed,
sets the parent-capped hardware mixer, restores the speaker/headphone route,
reapplies and verifies the mixer value, then releases the gate. The physical
Playback Path remains OFF at logical zero. The product owner accepted the
component behavior on Blue; cold-boot persistence and three-device validation
remain release qualification gates.

Normal display brightness is stored as a logical percentage in
`/storage/.config/kiddos/brightness.conf`, in fixed 10% steps from 10% through
100%. Older unaligned values are normalized on first startup. Logical levels
are mapped to the hardware backlight range; music inactivity dimming still uses
a temporary hardware value and wake restores the saved normal level.

## Build

Requirements are recorded in `build.sh`: ARM64 cross compiler and build
workspace, SquashFS 4.7.5, mtools, `sfdisk`, ext/fat filesystem checkers,
`modinfo`, `systemd-analyze`, and standard shell utilities. Provide the pinned
stock image and validated Aircrack module explicitly using
`KIDDOS_STOCK_IMAGE` and `KIDDOS_AIRCRACK_MODULE`; the builder verifies their
hashes and module metadata and has no machine-specific input paths.

```sh
tools/release-image/build.sh /path/to/build-workspace/christmas-image
```

The output directory must not already exist. It contains `kiddos-christmas-2026.img`
and `kiddos-christmas-2026.img.gz`, `manifest.txt`, `SHA256SUMS`, build logs,
the simulated initialized-runtime validation, and partition, filesystem and
content audits, plus bounded boot-diagnostics validation. The raw image ends at the second
partition after verifying that the stock tail is zero. Use the raw checksum for
read-back after flashing. The builder verifies the gzip stream against it.

For the owner-approved Christmas build, set `KIDDOS_ACCEPTED_LINUX_DTB` to
the retained Phase 4.5 Linux DTB. The builder verifies the exact accepted
checksum before build and from the resulting image, retains the stock kernel,
and checks the seed artwork and cheat-data trees against the accepted source
snapshot. Provide the exact accepted binaries with `KIDDOS_ACCEPTED_UI` and
`KIDDOS_ACCEPTED_HARDWARE` to avoid rebuilding them. The personal factory route
checks both payload hashes even when compiled locally. The default without
the DTB variable retains the stock Linux DTB.
See the [Christmas factory preparation notes](../../docs/phase5/FACTORY-IMAGE.md)
for artifact retrieval and the remaining image review.

The builder uses one marked, per-run scratch directory under
`$KIDDOS_IMAGE_SCRATCH_ROOT` (default:
`$KIDDOS_BUILD_WORKSPACE/.kiddos-image-scratch`). `TMPDIR`, expanded rootfs,
SquashFS files and filesystem-check copies are all kept there. The preflight
rejects tmpfs/ramfs, requires 20 GiB free on each involved filesystem and at
least 6 GiB of available RAM. SquashFS extraction is limited to two workers
and a 1 GiB cache; compression is limited to two workers and a 2 GiB cache.
These are explicit cache limits, not a claim that total process RSS cannot
exceed them. `/usr/bin/time` records maximum RSS and elapsed time for the large
SquashFS operations.

A `flock` lock in the shared Git directory prevents concurrent builder runs
across linked worktrees. On success the builder removes only its marked
per-run scratch directory; output image, build log, manifest, checksums and
resource timing reports remain. A failed build keeps the newest three marked
scratch directories. Pruning verifies the builder marker and never selects
output directories, unmarked folders, symlinks, stock inputs or recovery
images. Once it holds the shared lock, a new run marks any remaining marked
`running` directories as interrupted failures before applying the same
three-run retention bound. The host preflight can be run without building an image:

```sh
python3 tools/release-image/build-safety.py preflight \
  --path "$KIDDOS_BUILD_WORKSPACE"
```

The build is repeatable and normalizes the SquashFS timestamps. The manifest
records source commit and dirty-diff hashes, firmware/kernel/DTB/module hashes,
tool version and payload hashes. The Aircrack binary is an externally supplied,
validated module artifact; the builder deliberately does not claim a clean-room
source rebuild because the exact stock kernel build inputs and ABI metadata
are incomplete.

## First boot and storage

The image retains the stock first-boot resize marker and partition geometry.
Stock resize creates the GAMES partition and reboots before KiddOS seeding can
start. The factory drop-in makes systemd wait for the stock resize process to
finish and sets a volatile startup gate before it runs; KiddOS provisioning,
hardware, Wi-Fi policy, identity, and wireless health remain suppressed for
that boot if resize races its forced reboot request. `/run` clears at the next
boot, and ordinary boots never start provisioning just to clear the gate. Stock
`userconfig` uses staged rsync updates and publishes
`/storage/.configured` only after all checked work succeeds. The multi-user
KiddOS seed service explicitly requires that service and is ordered after stock
resize and GAMES mounting. The resize unit is waited through script completion;
an `After=` edge alone would not wait for the stock unit's original `Type=idle`
process to finish.

The seed service applies a build-generated runtime inventory. It atomically
replaces missing or checksum-invalid release-owned files, repairs invalid
catalog/preferences with clean defaults, and preserves valid parent settings
and existing user data. It verifies every mandatory target before atomically
publishing a versioned marker bound to the packaged inventory hash. Startup
services require this successful seed. Wireless health also waits for the
verified marker, so provisioning delays are not treated as driver failures.
Factory Wi-Fi starts disabled. The image includes no media or Wi-Fi
credentials. See [the provisioning repair record](PROVISIONING-REPAIR.md).
The accepted-DTB route adjusts only the stock first-boot geometry for cards
with at least 7 GiB and less than 8 GiB. STORAGE ends at 3 GiB and GAMES uses the
remainder after a 16 MiB gap. Other card sizes retain the stock resize policy.

That initial resize boot selects the untouched stock wireless module. After
storage seeding, the Aircrack choice is armed for the next boot. The guard then
selects it before the stock kernel-overlay merge. This avoids creating
`/storage/.config` or `.cache` before the vendor resize helper has run.

Stock `machine-id.service` generates a per-device ID on writable storage.
KiddOS derives and persists a unique hostname from that ID. The stock SSH
service generates host keys locally; no identity or host key is copied from a
development device.

## Validation boundary

The builder verifies partition geometry, FAT32, ext4, embedded SquashFS,
payload and initialized-runtime hashes, provisioning recovery, service syntax,
protected file modes, expected kernel/DTB
hashes, WebUI absence, and unchanged stock-input checksum. This verifies image
structure only. No output has been flashed or boot-tested on a physical card.

The release image is a derivative of vendor firmware and includes GPL software.
Before any public redistribution, confirm the vendor firmware redistribution
terms and provide the corresponding Aircrack-ng source and local patch/source
offer as required by its license.
