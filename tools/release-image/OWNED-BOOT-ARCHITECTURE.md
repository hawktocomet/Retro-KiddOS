# KiddOS-owned boot and factory image

The factory image is assembled offline for the verified 7,948,206,080-byte card geometry. Its three filesystems are complete before the card reaches the handheld. The first boot does not resize a partition, copy a stock configuration tree, install the operating system, or reboot for installation.

## Startup sequence

```text
Boot ROM and retained U-Boot
  → retained Linux 4.4.189 kernel and accepted Linux device tree
  → retained initramfs mounts RETROPIXEL, STORAGE and GAMES (`nosplash`)
  → systemd machine identity and essential platform initialization
  → early persistent boot diagnostics and bounded startup monitoring
  → KiddOS runtime integrity check and recovery of verified runtime files
  → KiddOS hardware service
  → KiddOS Home
```

`default.target` resolves to `kiddos.target`, which requires the normal `multi-user.target`. Systemd, local filesystem handling, udev, kernel overlays, time services, battery monitoring, ConnMan, D-Bus, shutdown and standard mount handling remain available. KiddOS owns the frontend and its startup dependencies through explicit systemd units.

The accepted KERNEL and U-Boot are retained byte-for-byte. The builder pins and verifies the stock KERNEL SHA-256. No initramfs bytes or metadata are repacked. The selected extlinux APPEND line adds the initramfs-supported `nosplash` argument; the custom U-Boot FAT logo remains in place and the stock secondary splash renderer is skipped.

## Filesystem contract

- **RETROPIXEL (FAT32):** retained bootloader files, boot configuration, byte-identical stock KERNEL and accepted device trees, `SYSTEM`, generated boot logo, and a `KIDDOS-DIAGNOSTICS` fallback directory for systemd-time STORAGE failures.
- **STORAGE (EXT4):** complete factory configuration and defaults, empty KiddOS catalogs/configuration, fonts, logs, generated machine identity, runtime overlay work directories, the preprovisioned wireless selection, and no cloned credentials or host keys.
- **GAMES (exFAT):** media categories directly at the volume root, `gamedata/retroarch`, `.kiddos` executable/support files, `.kiddos-ui-assets`, and empty media folders. No personal media, saves, or settings are included.

All partition and filesystem identifiers are fixed to the verified factory geometry. Universal expansion is out of scope.

## Diagnostics and recovery

The early diagnostic service starts from `sysinit.target`, independently of KiddOS Home. It records the boot ID, kernel ring buffer, initramfs log, mount status, systemd failed units and pending jobs, essential service results, hardware readiness, recent journal output, and wireless state. KiddOS processes write directly to journald; the diagnostic snapshots include their exit codes and captured output. Journal and diagnostic files are bounded and credential-filtered. Writes are best effort, flushed after append, and never gate the Home executable.

With STORAGE mounted, logs live under `/storage/.kiddos-diagnostics` and the journal under `/storage/.cache/log/journal`. If systemd starts without STORAGE, the diagnostic service uses `RETROPIXEL:/KIDDOS-DIAGNOSTICS/` as a best-effort fallback. The stock initramfs is intentionally unchanged and does not persist a FAT diagnostic before systemd. If boot stops before the systemd diagnostic service starts, evidence is limited to visible output and the volatile kernel buffer. Full journal history cannot persist when STORAGE is unavailable.

The runtime integrity service keeps the immutable factory inventory and recovery payload in `SYSTEM` as the baseline. A private, root-owned update manifest on STORAGE may authorize a complete generation staged under `.kiddos-runtime-updates` on GAMES. Entries may replace factory-inventoried runtime files or add UI assets in `.kiddos-ui-assets`; paths, generation IDs, permissions and hashes are validated before use. Other content paths cannot be authorized through this mechanism.

Development deployment stages every payload first, verifies it, renames the finished generation into place, then atomically promotes the manifest on STORAGE. The boot verifier validates the whole generation before applying any override. Corrupt or incomplete update data is ignored and the immutable factory payload repairs the baseline. Each live-file repair uses a same-directory temporary file, flush, checksum verification and atomic rename. Home remains ordered after integrity verification. The activation command retains the prior manifest (or records the initial absent state) for rollback. A deployment interrupted before activation leaves the previous generation selected; an interruption after activation leaves a complete package that boot recovery can apply.

This support is part of the immutable factory SYSTEM payload. An older installed verifier cannot honor the STORAGE update manifest; deployment tooling must detect that and stop before changing files. The runtime integrity service remains enabled and continues recovering missing or corrupted factory files. It does not perform operating-system installation or partition changes.

For offline Arch retrieval, see [`retrieve-boot-diagnostics.sh`](retrieve-boot-diagnostics.sh). It verifies the card's boot and STORAGE identifiers, reads the FAT fallback with mtools, and uses read-only `debugfs` against STORAGE when available. It does not mount, repair, or write to the card.

## Factory defaults and device identity

Wi-Fi is off by default. A network credential is never included. The accepted Aircrack driver is selected on the first boot from its already-present module overlay; there is no bootstrap reboot. Its one-boot health recovery falls back to the stock module after an unclean failed attempt.

The machine ID, SSH host keys, and hostname are generated on the handheld and persist on STORAGE. Factory images contain no generated machine ID, host key, saved ConnMan profile, or device hostname.

## Physical acceptance

Host validation covers the complete assembled filesystem contents, image geometry, boot files, unit dependencies, checksums, and compressed-image round trip. It does not prove physical bootability. First power-on, normal shutdown, cold boot, and a fresh reflash remain owner acceptance steps.
