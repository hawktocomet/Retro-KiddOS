# KiddOS compact expandable factory image

Factory output contains the validated KiddOS payload from main `e6331384cd854bb4aff32da4c53098c76fc8af05` in a raw image that ends at the initial STORAGE partition. No physical SD capacity is embedded in the image. The host build retains the accepted stock U-Boot, KERNEL, initramfs, device tree, platform libraries, RetroArch and emulator support; it does not rebuild those binaries.

## Startup sequence

```text
Boot ROM and retained U-Boot
  → retained Linux 4.4.189 kernel, initramfs and accepted Linux DTB
  → RETROPIXEL and compact STORAGE mount
  → first boot only: expand STORAGE, create and verify GAMES, reboot once
  → later boot: mount capacity-sized GAMES at /storage/roms
  → systemd machine identity and essential platform initialization
  → checksum-verified runtime recovery from immutable SYSTEM to GAMES
  → KiddOS hardware service
  → KiddOS Home
```

`storage.mount` mounts the established STORAGE UUID during local-filesystem setup. `kiddos-firstboot-resize.service` runs after local mounts and before KiddOS startup and the GAMES mount. The persistent resize marker gates KiddOS writers and launchers while provisioning runs; a volatile per-boot gate keeps the current boot held if the requested reboot fails. The service only runs while the marker exists. It verifies RETROPIXEL/STORAGE geometry and UUIDs, STORAGE EXT4 identity, 512-byte sectors and supported card bounds before changing partitions. STORAGE grows to its established 2,064,385-sector partition size. GAMES starts at sector 6,324,224 and consumes the remaining card sectors. The service preserves a small recovery-state file, resumes if STORAGE growth or GAMES creation was interrupted, and formats only a blank GAMES partition with the expected geometry. It will not reformat a valid GAMES filesystem. After verifying GAMES, it removes the resize marker and state, syncs and requests the one-time reboot. Later boots skip the service.

Every service that can write to STORAGE is gated by both the persistent first-boot marker and the volatile in-progress marker. This includes `kiddos-journal-storage.service`, which runs from `sysinit.target` before journal flush on normal boots. During the provisioning boot, journald stays on volatile storage and cannot hold `/storage` busy while the partition helper performs its checked offline EXT4 resize. Persistent journal storage is enabled on the reboot after expansion.

The supported MBR capacity is 4,311,744,512 bytes through 0xFFFFFFFF 512-byte sectors; capacities below that limit are rejected before unmounting STORAGE. An 8 GB or larger SD card is the practical choice. Partition starts and filesystem identifiers remain part of the KiddOS storage contract; only the card-dependent GAMES length varies.

The retained KERNEL and U-Boot are byte-for-byte pinned. No initramfs bytes or metadata are repacked. The selected extlinux APPEND line adds the initramfs-supported `nosplash` argument; the custom U-Boot FAT logo remains in place and the stock secondary splash renderer is skipped.

## Filesystem contract

- **RETROPIXEL (FAT32):** retained bootloader files, boot configuration, byte-identical stock KERNEL and accepted device trees, `SYSTEM`, generated boot logo, and a `KIDDOS-DIAGNOSTICS` fallback directory for systemd-time STORAGE failures.
- **STORAGE (EXT4):** begins as 512 MiB and expands to the existing 2,064,385-sector geometry. The compact partition has enough room for the preserved Factory defaults, empty KiddOS catalogs, fonts, logs, runtime-overlay work directories, a generated-on-device identity layout, the disabled Wi-Fi preference, and the first-boot marker/recovery state. It contains no cloned credentials or host keys. The empty `roms` directory is the GAMES mount point.
- **GAMES (exFAT):** created at first boot with label `GAMES` by the legacy `mkfs.exfat` utility inherited from stock firmware (`-n GAMES -s 256`, or 128 KiB clusters). It spans from sector 6,324,224 to the actual card end. The raw image does not contain this partition. The firmware formatter assigns its volume serial; systemd mounts by label and does not require the host template's deterministic volume GUID. The immutable SYSTEM runtime inventory repairs `.kiddos` executables, cores, cheat data and UI assets after GAMES mounts. tmpfiles recreates empty game and media categories. No personal media, saves, settings or artwork are included.

The standalone 128 MiB `GAMES.template.exfat` is for filesystem inventory and exFAT validation only. It is not included in the raw image and is not a flash source.

## Diagnostics and recovery

The early diagnostic service starts from `sysinit.target`, independently of KiddOS Home. It records the boot ID, kernel ring buffer, initramfs log, mount status, systemd failed units and pending jobs, essential service results, hardware readiness, recent journal output, and wireless state. KiddOS processes write directly to journald; diagnostic snapshots include their exit codes and captured output. Journal and diagnostic files are bounded and credential-filtered. Writes are best effort and do not gate the Home executable after first-boot expansion completes.

After first-boot expansion, logs live under `/storage/.kiddos-diagnostics` and the journal under `/storage/.cache/log/journal`. During that one provisioning boot, persistent journal setup is skipped so STORAGE can be safely unmounted for the offline filesystem check and resize. If systemd starts without usable STORAGE, the diagnostic service uses `RETROPIXEL:/KIDDOS-DIAGNOSTICS/` as a best-effort fallback. The stock initramfs remains unchanged and does not persist a FAT diagnostic before systemd. If boot stops before the systemd diagnostic service starts, evidence is limited to visible output and the volatile kernel buffer.

The runtime integrity service keeps the immutable factory inventory and recovery payload in `SYSTEM` as its baseline. A private, root-owned update manifest on STORAGE may authorize a complete generation staged under `.kiddos-runtime-updates` on GAMES. Entries may replace factory-inventoried runtime files or add UI assets in `.kiddos-ui-assets`; paths, generation IDs, permissions and hashes are validated before use. Other content paths cannot be authorized through this mechanism.

Development deployment stages every payload first, verifies it, renames the finished generation into place, then atomically promotes the manifest on STORAGE. The boot verifier validates the whole generation before applying any override. Corrupt or incomplete update data is ignored and the immutable factory payload repairs the baseline. Each live-file repair uses a same-directory temporary file, flush, checksum verification and atomic rename. Home remains ordered after integrity verification. The activation command retains the prior manifest (or records the initial absent state) for rollback.

For offline Arch retrieval, see [`retrieve-boot-diagnostics.sh`](retrieve-boot-diagnostics.sh). It is read-only and does not mount, repair or write to the card.

## Factory defaults and acceptance

Wi-Fi is off by default. No network credential is included. The accepted Aircrack driver is selected from its already-present module overlay after first boot; no bootstrap reboot is required. The machine ID, SSH host keys and hostname are generated on the handheld and persist on STORAGE.

Host validation covers the compact raw image, its FAT32/EXT4 filesystems, the separate exFAT validation template, systemd ordering, first-boot capacity simulations, checksums and a full compressed-image round trip. It does not establish physical bootability. Flashing, first boot, normal shutdown, cold boot and media playback remain hardware acceptance checks. The current image has not been flashed or booted on Green.
