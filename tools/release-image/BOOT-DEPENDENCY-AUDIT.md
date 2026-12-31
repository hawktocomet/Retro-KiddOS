# KiddOS boot dependency audit

| Area | Current dependency | Decision |
|---|---|---|
| Boot ROM / U-Boot | Pinned board bootloader reads RETROPIXEL and the 720×720 `logo.bmp`. | Keep unchanged. Pass 6's KiddOS boot logo profile remains selected. |
| Kernel / DTB | Pinned Linux 4.4.189 KERNEL and accepted panel, backlight, input, audio and wireless DTB. | Keep kernel and bootloader byte-identical. Reproducibly derive the DTB from the pinned input with `loglevel=4` and the Pass 6 no-kernel-logo route. |
| Initramfs | Vendor splash is embedded in the retained kernel cpio image. | Keep pinned bytes. Pass 6 Extlinux `nosplash` avoids the vendor splash without repacking initramfs. |
| SYSTEM | LibreELEC systemd, libc, SDL, DRM/framebuffer, audio, input, power, media and emulator support. | Keep compatible platform payloads; replace only startup ownership and KiddOS-owned configuration. |
| `local-fs.target` | STORAGE, GAMES, `/tmp`, `/var`, kernel overlays. | Keep required filesystems and overlays. GAMES now follows STORAGE directly and is ordered as a local filesystem so its mount can overlap other local filesystem setup. |
| Runtime integrity | `sysinit.target` wants `kiddos-runtime-integrity.service`; the service requires `/storage/roms` and stays before `basic.target`. | Start at the earliest required mount readiness. Retain all checks, authorized update handling, repair, atomic writes and failure diagnostics. |
| Udev and modules | udev sockets, daemon, trigger, module load, kernel overlays. | Keep. Panel, input, storage and wireless device discovery remain mandatory; the hardware service still waits for completed coldplug. |
| KiddOS hardware and Home | Hardware server and UI are wanted by `kiddos.target`; Home requires hardware and integrity. | Keep. Home is not ordered before hardware, runtime validation or GAMES. Catalog batching and SDL/catalog overlap remain intact. |
| Database and tmpfs paths | `tmp-assets`, `tmp-cores`, `tmp-database`, `tmp-joypads`, `tmp-overlays`, `tmp-shaders`, and `/tmp`. | Keep emulator paths and mounts. They retain runtime behavior and are not replaced with speculative lazy mounts. |
| Network startup | ConnMan, firewall, network base, Wi-Fi preference, health timer, identity and conditional SSH. | Start from Parent Center after Home. Firewall starts before the ConnMan transaction. `multi-user.target` no longer gates KiddOS startup. |
| D-Bus and logind | D-Bus socket activation and logind. | Keep sockets; start logind in KiddOS target for input, power and inhibitor compatibility. D-Bus service starts for network requests. |
| Wireless driver | Stock and alternative RTL8188EU modules coexist; factory selector currently selects Aircrack. | Keep selection, health and fallback until Green validates stock scan, connect, DHCP, reconnect and radio toggling. Loaded driver on Green is unknown because SSH authentication failed. |
| Offline recovery | FAT marker `KIDDOS-DIAGNOSTICS/RESTORE-NETWORK`; recovery code checks both mount UUIDs. | Keep as an explicit path. On success record its request ID, remove the marker with RETROPIXEL temporarily writable, sync, then restore read-only. No marker means no network service startup. |
| Persistent journal and diagnostics | Journal storage in sysinit before journal flush; diagnostic events and a 60-second snapshot timer. | Keep persistent failures and filesystem safety. Keep expensive snapshots off the first-frame path. |
| Swap | Vendor swap helper enabled only through `kiddos.target`, after Home and local filesystems. | Keep the validated deferred ordering. Reject a dependency on early `swap.target`. |
| Shutdown | Storage sync, random seed and KiddOS logo services. | Keep. The shutdown logo still writes through the framebuffer after Home stops. |
| Generators | `systemd-debug-generator`; user `systemd-xdg-autostart-generator`. | Keep installed. Debug generator needs an explicit argument; user generator does not run in normal system startup. |
| Legacy appliance services | AmberELEC/EmulationStation, filesystem resize, userconfig/usercache, WebUI, Samba/Avahi/WS-Discovery, duplicate audio/input/volume helpers, debug shell. | Remove or mask. KiddOS owns the frontend and hardware policy; media, saves and user settings remain on their existing data partitions. |
| ConnMan VPN / standalone supplicant | Unit files exist but are not enabled. | Keep disabled. KiddOS has no VPN feature; ConnMan owns the normal Wi-Fi flow. Do not remove shared wireless dependencies before Green validation. |

## Enabled startup groups

The assembled default target is `kiddos.target`. Its direct wants are KiddOS
hardware and Home, battery monitoring, logind, explicit network recovery,
shutdown tracking, storage sync, deferred swap, GAMES, and the six emulator
tmpfs mounts. It no longer requires or follows `multi-user.target`, and it
does not start the Wi-Fi policy or wireless health timer.

`local-fs.target` wants `storage.mount`, `storage-roms.mount`, `tmp.mount`,
`var.mount` and `kernel-overlays.service`. `sysinit.target` wants runtime
integrity, hardware, journal storage, boot diagnostics, the bounded diagnostic
timer, udev, module loading, sysctl, machine identity, time setup and the
systemd filesystem/device setup services. `basic.target` still wants entropy
and the condition-gated version banner. The D-Bus, journal, initctl, sysext
and udev sockets remain under `sockets.target`; tmpfiles cleanup remains
timer-driven.

The image builder clears `multi-user.target.wants`. Parent Center starts
`iptables.service` first, then D-Bus, `network-base.service`, ConnMan, the
saved Wi-Fi policy, the wireless health timer and the identity/authorized SSH
units. The network target pulls its base configuration only after ConnMan
starts. The offline marker follows the same service path but only when its
condition is present.

## Ordering checks

`storage-roms.mount` has `Requires=storage.mount` and `After=storage.mount`,
with no `After=local-fs.target`. `kiddos-runtime-integrity.service` now uses
`RequiresMountsFor=/storage`, is wanted by `sysinit.target`, and remains
before `basic.target`; its SYSTEM-only verifier does not wait for GAMES.
KiddOS hardware remains after local filesystems, udev trigger and runtime
integrity. Home remains after local filesystems and hardware. The swap
regression test reproduces the historical early-swap cycle and rejects
reintroduction. The image builder runs
`systemd-analyze verify` against the assembled SYSTEM and rejects cycle,
missing-unit and startup-inventory errors.

See [SERVICE-AUDIT.md](SERVICE-AUDIT.md) for individual unit and generator
decisions, and [WIRELESS-ARCHITECTURE.md](../../docs/WIRELESS-ARCHITECTURE.md)
for the on-demand network and recovery paths.
