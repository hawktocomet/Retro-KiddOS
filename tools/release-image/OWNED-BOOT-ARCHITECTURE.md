# KiddOS-owned boot and factory image

The factory image is assembled offline for the verified 7,948,206,080-byte card geometry. Its three filesystems are complete before the card reaches the handheld. The first boot does not resize a partition, copy a stock configuration tree, install the operating system, or reboot for installation.

## Startup sequence

```text
Boot ROM and retained U-Boot
  → retained Linux 4.4.189 kernel and accepted Linux device tree
  → retained initramfs mounts RETROPIXEL, STORAGE and GAMES
  → systemd machine identity and essential platform initialization
  → early persistent boot diagnostics and bounded startup monitoring
  → KiddOS runtime integrity check and recovery of verified runtime files
  → KiddOS hardware service
  → KiddOS Home
```

`default.target` resolves to `kiddos.target`, which requires the normal `multi-user.target`. Systemd, local filesystem handling, udev, kernel overlays, time services, battery monitoring, ConnMan, D-Bus, shutdown and standard mount handling remain available. KiddOS owns the frontend and its startup dependencies through explicit systemd units.

The accepted kernel and U-Boot are not rebuilt. The kernel executable prefix remains byte-identical. Its appended cpio initramfs is repacked narrowly to add KiddOS splash images, explicitly permit execution from the prebuilt GAMES volume, and save bounded, credential-filtered diagnostics to the boot FAT when STORAGE cannot mount. This makes the KERNEL file checksum change while preserving the kernel code and bootloader bytes.

## Filesystem contract

- **RETROPIXEL (FAT32):** retained bootloader files, boot configuration, accepted kernel and device trees, `SYSTEM`, generated boot logo, and a `KIDDOS-DIAGNOSTICS` fallback directory when an early STORAGE failure occurs.
- **STORAGE (EXT4):** complete factory configuration and defaults, empty KiddOS catalogs/configuration, fonts, logs, generated machine identity, runtime overlay work directories, the preprovisioned wireless selection, and no cloned credentials or host keys.
- **GAMES (exFAT):** media categories directly at the volume root, `gamedata/retroarch`, `.kiddos` executable/support files, `.kiddos-ui-assets`, and empty media folders. No personal media, saves, or settings are included.

All partition and filesystem identifiers are fixed to the verified factory geometry. Universal expansion is out of scope.

## Diagnostics and recovery

The early diagnostic service starts from `sysinit.target`, independently of KiddOS Home. It records the boot ID, kernel ring buffer, initramfs log, mount status, systemd failed units and pending jobs, essential service results, hardware readiness, recent journal output, and wireless state. KiddOS processes write directly to journald; the diagnostic snapshots include their exit codes and captured output. Journal and diagnostic files are bounded and credential-filtered. Writes are best effort, flushed after append, and never gate the Home executable.

With STORAGE mounted, logs live under `/storage/.kiddos-diagnostics` and the journal under `/storage/.cache/log/journal`. If initramfs cannot mount STORAGE, the initramfs saves its log and kernel tail to `RETROPIXEL:/KIDDOS-DIAGNOSTICS/` before entering its existing recovery console. If systemd continues without the EXT4 volume, the diagnostic service uses that FAT directory as a fallback. When STORAGE is unavailable, full journal history cannot be persistent; the FAT copy contains the bounded kernel/initramfs evidence and recent systemd snapshots. If boot stops before userspace/initramfs can access the boot FAT, only the visible boot output and volatile kernel buffer remain.

The runtime integrity service can restore only release-owned files whose hashes match a manifest packaged in `SYSTEM`. It does not perform operating-system installation or partition changes.

For offline Arch retrieval, see [`retrieve-boot-diagnostics.sh`](retrieve-boot-diagnostics.sh). It verifies the card's boot and STORAGE identifiers, reads the FAT fallback with mtools, and uses read-only `debugfs` against STORAGE when available. It does not mount, repair, or write to the card.

## Factory defaults and device identity

Wi-Fi is off by default. A network credential is never included. The accepted Aircrack driver is selected on the first boot from its already-present module overlay; there is no bootstrap reboot. Its one-boot health recovery falls back to the stock module after an unclean failed attempt.

The machine ID, SSH host keys, and hostname are generated on the handheld and persist on STORAGE. Factory images contain no generated machine ID, host key, saved ConnMan profile, or device hostname.

## Physical acceptance

Host validation covers the complete assembled filesystem contents, image geometry, boot files, unit dependencies, checksums, and compressed-image round trip. It does not prove physical bootability. First power-on, normal shutdown, cold boot, and a fresh reflash remain owner acceptance steps.
