# KiddOS appliance boot architecture

KiddOS is a dedicated gaming and media appliance built on the pinned vendor
platform. The image builder keeps the accepted U-Boot, kernel, initramfs,
device tree, system libraries, emulator and media binaries. Pass 8 changes
systemd configuration and the KiddOS UI service request path; Pass 10 also
consolidates the mandatory KiddOS runtime into read-only SYSTEM. It does not
replace the kernel or bootloader.

## Startup sequence

```text
Retained U-Boot and native KiddOS boot logo
  → retained kernel, initramfs and accepted DTB with loglevel=4 / nosplash
  → STORAGE mount
  → GAMES mount after STORAGE, as part of local-fs.target
  → runtime integrity starts when STORAGE is ready and validates direct SYSTEM runtime files
  → udev completes, then KiddOS hardware service applies hardware policy
  → KiddOS UI and hardware start from SYSTEM after runtime, udev and mount gates
  → catalog batch and SDL setup overlap before a real interactive Home frame
```

The partitions are prepared by the host image workflow. Pass 8 does not run
an on-device partition resize, format media, or change the existing three
partition layout. `storage.mount` uses the established STORAGE UUID.
`storage-roms.mount` uses the GAMES label, depends on STORAGE, and no longer
waits for `local-fs.target` before mounting. Both mounts remain members of
`local-fs.target`.

Runtime integrity is mandatory. `RequiresMountsFor=/storage` supplies its
only persistent-data dependency; the service is wanted by `sysinit.target`
and remains `Before=basic.target`. It validates the UI, hardware service,
Wi-Fi helper, core fallback and immutable UI assets directly in SYSTEM.
Hardware still requires completed udev triggers and runtime integrity. Home
still requires hardware and the GAMES mount for user catalogs. The existing
deferred swap dependency remains after Home; the Pass 3 regression test
continues to reject an edge back to early `swap.target`.

Startup catalog setup discovers Games, Movies, Music and TV Shows in one
shared pass. Parent Center and Home use the resolved catalog snapshot while
SDL initialization runs in parallel. Home continues to wait for actual
catalog data and artwork before its first interactive frame.

## Wireless

Wi-Fi defaults to disabled. Ordinary KiddOS startup no longer requires or
follows `multi-user.target`; ConnMan, firewall, policy, SSH and wireless
health checks remain dormant until the Wi-Fi page opens in Parent Center.
The UI starts the firewall first, then the network services. The policy
preserves the saved preference, waits for ConnMan's Wi-Fi technology, and
confirms the requested radio state before the UI lists or scans networks.
While Wi-Fi is off, the UI lists saved networks without requesting a scan.
SSH still requires the vendor authorization conditions. A marker on
RETROPIXEL is the only boot-time network recovery request. Successful
recovery records its request ID, removes the consumed marker, and returns
RETROPIXEL to read-only.

Factory STORAGE selects the alternative Aircrack RTL8188EU module. Pass 8
retains its overlay selector, health monitor and fallback because Green's
loaded module and stock driver reliability were not observable during this
pass. See [WIRELESS-ARCHITECTURE.md](../../docs/WIRELESS-ARCHITECTURE.md)
for details and the required Green validation.

## Display and branding

The pinned kernel and initramfs are unchanged. The initramfs contains the
vendor `splash-640.png`; Pass 6 keeps the U-Boot KiddOS logo only, derives a
DTB without `logo,kernel`, and uses Extlinux `nosplash` while retaining
`loglevel=4`. SDL does not decode a duplicate splash on the Home path. The
shutdown oneshot writes the native KiddOS logo through the framebuffer after
Home stops and does not take DRM ownership.

Pass 6 physical validation reported no Retro Pixel Pocket logo, correct
KiddOS shutdown branding, a black interval of about 5–6 seconds and a brief
KiddOS logo before Home. Pass 8 preserves those boot payloads and shutdown
branding. It does not change splash durations or display ownership.

## Data, integrity and diagnostics

- **RETROPIXEL:** bootloader data, Extlinux, byte-identical pinned KERNEL,
  accepted DTB, SYSTEM, KiddOS boot logo and the FAT diagnostics directory.
- **STORAGE:** persistent saves, settings, ConnMan profiles, machine
  identity, Wi-Fi preference, logs, recovery records and the GAMES mount
  point. Pass 8 does not write or reformat the user's STORAGE volume.
- **GAMES:** ROMs, movies, TV shows, music, audiobooks, user artwork and media
  metadata. The empty `.kiddos` directory remains only as the legacy card
  marker used by Media Manager. Factory executables and system UI artwork no
  longer live on this writable partition.

The version 2 runtime inventory verifies the direct SYSTEM runtime files by
SHA-256, size, mode and canonical path before execution. Full hashing remains
enabled; same-size corruption is detected. Authorized UI and asset update
generations still use a private STORAGE manifest and checksum-verified GAMES
payloads. The integrity service writes a root-owned EnvironmentFile, and the
SYSTEM launcher uses an override only after that validation; invalid or
missing overrides fall back to the SYSTEM UI. No normal-boot runtime copy or
repair is written to GAMES.

Pass 10 update bundles use format v3 and contain the accepted SYSTEM and boot
payloads without a duplicate `runtime/` UI payload. The bundle records exact
Pass 8 and Pass 9 legacy hashes. The guarded installer backs up and removes
only files whose current path, size, mode and SHA-256 match that allowlist;
modified or unknown files remain, and service paths cannot execute them. The
older v2 bundle format remains installable and can restore its GAMES runtime
files for rollback. STORAGE and media are never moved or rewritten.

SquashFS read-only mounting is not a cryptographic trust root. The installer
checks bundle payloads and SYSTEM readback against SHA-256, while the runtime
inventory detects runtime file corruption. Bundles are checksummed but not
signed. If a SYSTEM runtime file fails on-device validation, Home remains
gated and persistent diagnostics record the failure; reapply the verified
update or the retained Pass 8 bundle from a host. Authorized UI overrides
that fail validation fall back automatically to the SYSTEM frontend.
Persistent diagnostics and bounded journal snapshots remain enabled. The
expensive journal, mount, unit and hardware snapshot begins at 60 seconds,
outside the Home critical path. The explicit network recovery marker remains
available when SSH cannot be reached.
Persistent diagnostics and bounded journal snapshots remain enabled. The
expensive journal, mount, unit and hardware snapshot begins at 60 seconds,
outside the Home critical path. The explicit network recovery marker remains
available when SSH cannot be reached.

The non-destructive update ZIP contains file payloads only. It has no raw
image, partition table, STORAGE, GAMES media, saves or settings. Kernel and
bootloader payloads are retained byte-for-byte.

## Physical acceptance

Pass 8 has not been installed on Green. SSH to Green was reachable but
authentication was denied. The new unit graph and UI service-start code can
be checked offline, but actual startup timing, five cold boots, Wi-Fi and
SSH behavior, shutdown/power-on, all media categories, games, controller
operation, save/resume behavior and visual branding still require physical
Green validation. Blue and Purple are not part of this work.
