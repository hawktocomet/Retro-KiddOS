# KiddOS Pass 8 service audit

This audit is based on the validated Pass 8 SYSTEM and the current unit
configuration in this checkout. The corrected build passed multiple physical
cold boots on Green, on-demand Wi-Fi worked during testing, and the installed
UI checksum matched its packaged artifact. The supplied interactive Home time
was 9.882 s. The exact cold-boot count and detailed driver/network matrix were
not supplied. Pass 8 keeps hardware and integrity gates,
starts GAMES with the local filesystem set, moves runtime integrity into
`sysinit.target`, and leaves ConnMan, firewall, Wi-Fi policy, SSH and the
wireless health timer dormant until Parent Center requests Wi-Fi or an
explicit recovery marker is present.

## KiddOS-owned services and mounts

| Component | Decision | Function and reason |
|---|---|---|
| `storage.mount` | Keep in `local-fs.target` | Mounts the existing STORAGE EXT4 volume by UUID. All device data remains on that volume. |
| `storage-roms.mount` | Move into `local-fs.target` | Mounts the existing GAMES exFAT volume after `storage.mount`. It no longer waits for unrelated local filesystems. |
| `kiddos-runtime-integrity.service` | Move into `sysinit.target` | Requires `/storage/roms`, keeps `Before=basic.target`, and verifies or repairs the immutable runtime baseline before hardware and Home. It can overlap unrelated local filesystem startup. |
| `kiddos-hardware.service` | Keep in `sysinit.target` and KiddOS target | Preserves button, audio and hardware initialization. It still waits for udev, local filesystems and runtime integrity. |
| `kiddos-home.service` | Keep in KiddOS target | Starts the verified KiddOS UI after local filesystems and hardware readiness. The UI continues to wait for real catalog data before its first interactive frame. |
| `battery.service` | Keep in KiddOS target | Retains the vendor battery and low-power monitor without starting the network target. |
| `systemd-logind.service` | Keep in KiddOS target | Retains logind seat, input, power and inhibitor behavior used by the appliance. Its D-Bus socket remains available. |
| `kiddos-offline-network-recovery.service` | Keep behind the explicit FAT marker | Its condition is `/flash/KIDDOS-DIAGNOSTICS/RESTORE-NETWORK`. Without the marker, its service body and network stack do not run. A completed request is recorded on STORAGE and the marker is removed after RETROPIXEL is returned to read-only. |
| `kiddos-wifi-policy.service` | Start on demand | Parent Center starts it with ConnMan. It preserves the saved preference, waits for ConnMan's Wi-Fi technology and confirms the requested power state before returning. Its readiness wait is bounded by a 20 s unit timeout. |
| `rpp-wireless-health.timer` | Start on demand | Parent Center or explicit recovery starts it only after networking is requested. It retains driver health and fallback checks while avoiding normal boot work. |
| `rpp-wireless-select.service` | Keep before `kernel-overlays.service` | Selects and validates the requested module before the kernel overlay merge. Its removal depends on Green validation of the stock driver and recovery path. |
| `rpp-wireless-consume.service` | Keep after KiddOS target activation | Records one-boot selector consumption after overlay and module initialization; it does not gate Home. |
| `rpp-wireless-clean-shutdown.service` | Keep | Persists the existing clean-shutdown state needed by wireless fallback selection. |
| `kiddos-storage-sync.service` | Keep for shutdown | Flushes writable filesystems before unmount and poweroff. |
| `kiddos-journal-storage.service` | Keep in `sysinit.target` | Places persistent journald data on STORAGE before `systemd-journal-flush.service`; it retains failure evidence and safe shutdown behavior. |
| `kiddos-boot-diagnostics.service` | Keep, best effort | Records a small boot-start event and persistent diagnostics without requiring the UI. |
| `kiddos-boot-diagnostics.timer` | Keep | Starts expensive systemd, journal, mount and hardware snapshots after 60 seconds and repeats within its bounded monitoring window. |
| `kiddos-shutdown-logo.service` | Keep in `shutdown.target` | Preserves the physically validated KiddOS shutdown logo without taking DRM ownership during Home. |
| `kiddos-identity.service` | Start with requested Wi-Fi/SSH | Creates device-specific hostname and SSH identity on STORAGE. It is started before `sshd` when networking is requested. |
| `swap.service` | Keep deferred after Home | Retains the LibreELEC swapfile helper and its existing post-Home ordering. The Pass 3 ordering-cycle regression continues to reject an early `swap.target` edge. |
| `tmp-assets.mount`, `tmp-cores.mount`, `tmp-database.mount`, `tmp-joypads.mount`, `tmp-overlays.mount`, `tmp-shaders.mount` | Keep in KiddOS target | Retain the tmpfs-backed emulator paths and performance behavior. Home and game launch depend on these paths. |

## Network services

| Component | Decision | Function and reason |
|---|---|---|
| `connman.service` | Start on Parent Center request | Provides Wi-Fi scan, connection and reconnection through the existing ConnMan interface. It is no longer pulled into ordinary KiddOS startup. |
| `network-base.service` | Start through `network.target` on request | Creates vendor network base configuration when ConnMan starts. |
| `iptables.service` | Start before ConnMan | Enables the vendor firewall before Parent Center opens the network stack. Offline recovery uses the same order. |
| `dbus.service` / `dbus.socket` | Keep socket activation | The socket is enabled under `sockets.target`. `systemd-logind` may activate D-Bus during normal startup; ConnMan and the wireless stack remain on demand. |
| `sshd.service` | Start on request, subject to vendor authorization conditions | Keeps authorized maintenance access. Its kernel-command-line and STORAGE configuration conditions remain intact. |
| `wpa_supplicant.service` | Leave disabled | No explicit unit link starts it. ConnMan owns the existing Wi-Fi path; stock-driver behavior must be verified on Green before changing drivers. |
| `connman-vpn.service` | Leave disabled | KiddOS has no VPN feature or dependency. The ConnMan package remains for normal Wi-Fi. |

The normal KiddOS target no longer requires or follows `multi-user.target`.
It directly retains battery monitoring and logind. Logind may activate D-Bus,
but that does not start ConnMan or initialize Wi-Fi. Parent Center starts the
firewall, D-Bus, network base, ConnMan, Wi-Fi policy, wireless health timer,
device identity and conditionally authorized SSH when the Wi-Fi page opens.
The systemd request runs asynchronously with a deadline, and the UI queues an
enable action pressed before ConnMan is ready. The regression test starts with
ConnMan stopped and no recovery marker, then verifies firewall-first service
activation and the queued enable command.

Collected boot diagnostics show a recovery marker whose saved completion ID
matched while its network services were inactive in the current boot. The
recovery replay path now restores those services before consuming the still-
present marker. Once marker removal succeeds, later markerless boots still
skip all recovery work.

The factory state selects the alternative Aircrack RTL8188EU module. SYSTEM
contains both the stock `r8188eu.ko` staging module and the alternative
`8188eu.ko` overlay. That describes the image's intended selection; it does
not prove which module Green currently has loaded. Later physical testing
confirmed on-demand Wi-Fi works, but did not provide the loaded module
identity, exact scan/connect/DHCP/reconnect results or an exact cold-boot
count. The alternative driver, selector, health fallback and recovery state
therefore remain until the stock driver passes its full Green test matrix.

The UI does not request a scan while ConnMan reports Wi-Fi powered off. When
the radio is on, the Parent Center scan action runs after the policy service
has observed the expected ConnMan `Powered` value. A missing Wi-Fi technology
or a power-state timeout fails the on-demand service instead of reporting a
ready screen prematurely.

Home and Parent Center now call the same Wi-Fi power-state formatter. The UI
also writes a bounded offline trace to
`/storage/.kiddos-diagnostics/wifi-control.log` and the system journal. It
records controller dispatch, toggle callback decisions, firewall/network
systemd child status, radio-command status and ConnMan probe state, without
recording network names or credentials. The trace is fsynced and available
from STORAGE when network access is unavailable.

## Systemd startup services

| Enabled group | Decision | Function and reason |
|---|---|---|
| `systemd-journald.service`, `systemd-journald.socket`, `systemd-journald-dev-log.socket` | Keep | Journal and `/dev/log` are required for diagnostics and persistent failure records. Journal flush remains ordered after KiddOS journal storage. |
| `systemd-journal-flush.service` | Keep | Flushes volatile early records after persistent journal storage is ready. |
| `systemd-tmpfiles-setup-dev-early.service`, `systemd-tmpfiles-setup-dev.service`, `systemd-tmpfiles-setup.service` | Keep | Creates device nodes and runtime/storage directories required by udev and KiddOS. The general tmpfiles unit already follows `local-fs.target`; it is not moved ahead of its paths. |
| `systemd-tmpfiles-clean.timer` | Keep as timed maintenance | Cleans temporary files on its timer, not on the Home critical path. |
| `systemd-udevd.service`, `systemd-udevd-control.socket`, `systemd-udevd-kernel.socket`, `systemd-udev-trigger.service` | Keep | Device discovery and coldplug are required for the panel, controls, storage and Wi-Fi adapter. Hardware still waits for completed udev trigger work. |
| `systemd-modules-load.service`, `kmod-static-nodes.service`, `kernel-overlays.service` | Keep | Load platform modules and merge retained platform overlays. Wireless selection remains a required overlay prerequisite. |
| `machine-id.service`, `openssl-config.service`, `systemd-sysctl.service`, `tz-data.service` | Keep | Preserve device identity, trust-store setup, kernel parameters and local time configuration. |
| `systemd-timesyncd-setup.service`, `systemd-timesyncd.service` | Keep, outside the Home dependency | Time sync can proceed without delaying the UI. Its failure is not a Home gate. |
| `systemd-update-utmp.service`, `systemd-update-utmp-runlevel.service` | Keep | Retain boot/shutdown accounting. The runlevel helper is not enabled by the KiddOS target after multi-user removal. |
| `systemd-ask-password-console.path`, `systemd-ask-password-wall.path` | Keep path activation | Password prompts are event-driven and do not execute normal startup work. The wall path is not enabled by the KiddOS target. |
| `systemd-initctl.socket`, `systemd-sysext.socket` | Keep installed socket behavior | Preserve vendor compatibility and systemd extension activation; neither launches a pre-Home service in ordinary use. |
| `add-entropy.service` | Keep in `basic.target` | Adds saved entropy after tmpfiles. No blocking entropy wait is introduced. |
| `show-version.service` | Keep with the vendor quiet condition | The `morequiet` kernel argument skips console output; this remains outside the Home service's own dependency chain. |
| `add-random-at-shutdown.service` | Keep for reboot and poweroff | Preserves the vendor random-seed shutdown write. |
| `systemd-battery-check.service` | Keep for initramfs target only | Its link is under `initrd.target.wants`; it is not part of the running-system KiddOS target. |

`multi-user.target.wants` is cleared in the assembled image. This removes the
old activation links for ConnMan, SSH, iptables, identity, logind, battery and
runlevel accounting. KiddOS explicitly retains logind and battery in its own
target; the network stack is started from Parent Center. The D-Bus socket is
still enabled and logind can activate its service. The
`network.target.wants/network-base.service` link remains; the KiddOS boot
target has no dependency that starts `network.target` before networking is
requested.

## Exact activation inventory

The assembled image's nonempty target links were enumerated. This list records
the activation points, including vendor links that do not belong to the
KiddOS target:

| Target or dependency directory | Enabled units |
|---|---|
| `basic.target.wants` | `add-entropy.service`, `show-version.service` |
| `graphical.target.wants` | `systemd-update-utmp-runlevel.service` (not reached by the KiddOS default target) |
| `halt.target.wants`, `poweroff.target.wants`, `reboot.target.wants` | `add-random-at-shutdown.service` |
| `initrd.target.wants` | `systemd-battery-check.service` (initramfs only) |
| `kiddos.target.wants` | `battery.service`, `kiddos-hardware.service`, `kiddos-home.service`, `kiddos-offline-network-recovery.service`, `kiddos-storage-sync.service`, `rpp-wireless-clean-shutdown.service`, `rpp-wireless-consume.service`, `swap.service`, `systemd-logind.service`, and `tmp-assets.mount`, `tmp-cores.mount`, `tmp-database.mount`, `tmp-joypads.mount`, `tmp-overlays.mount`, `tmp-shaders.mount` |
| `local-fs.target.wants` | `kernel-overlays.service`, `storage-roms.mount`, `storage.mount`, `tmp.mount`, `var.mount` |
| `network.target.wants` | `network-base.service` (network target is not pulled into ordinary KiddOS startup) |
| `rescue.target.wants`, `textmode.target.wants` | `systemd-update-utmp-runlevel.service`, `shell.service` (alternate targets only) |
| `shutdown.target.wants` | `kiddos-shutdown-logo.service` |
| `sockets.target.wants` | `dbus.socket`, `systemd-initctl.socket`, `systemd-journald-dev-log.socket`, `systemd-journald.socket`, `systemd-sysext.socket`, `systemd-udevd-control.socket`, `systemd-udevd-kernel.socket` |
| `sysinit.target.wants` | `dev-hugepages.mount`, `dev-mqueue.mount`, `kiddos-boot-diagnostics.service`, `kiddos-boot-diagnostics.timer`, `kiddos-hardware.service`, `kiddos-journal-storage.service`, `kiddos-runtime-integrity.service`, `kmod-static-nodes.service`, `machine-id.service`, `openssl-config.service`, `sys-fs-fuse-connections.mount`, `sys-kernel-config.mount`, `sys-kernel-debug.mount`, `sys-kernel-tracing.mount`, `systemd-ask-password-console.path`, `systemd-hwdb-update.service` (masked), `systemd-journal-catalog-update.service`, `systemd-journal-flush.service`, `systemd-journald.service`, `systemd-modules-load.service`, `systemd-sysctl.service`, `systemd-timesyncd-setup.service`, `systemd-timesyncd.service`, `systemd-tmpfiles-setup-dev-early.service`, `systemd-tmpfiles-setup-dev.service`, `systemd-tmpfiles-setup.service`, `systemd-udev-trigger.service`, `systemd-udevd.service`, `systemd-update-utmp.service`, `tz-data.service` |
| `timers.target.wants` | `systemd-tmpfiles-clean.timer` |
| `kernel-overlays.service.requires` | `rpp-wireless-select.service` |

The symlink inventory was checked against the Pass 8 assembled SYSTEM. Masked
units remain masked even if an inherited wants symlink points at them.

## Generators, scripts and inherited units

Installed system generators were also enumerated: `nm-initrd-generator.sh`,
`ostree-system-generator`, `podman-system-generator`,
`systemd-bless-boot-generator`, `systemd-clonesetup-generator`,
`systemd-cryptsetup-generator`, `systemd-debug-generator`,
`systemd-factory-reset-generator`, `systemd-fstab-generator`,
`systemd-getty-generator`, `systemd-gpt-auto-generator`,
`systemd-hibernate-resume-generator`, `systemd-imds-generator`,
`systemd-import-generator`, `systemd-integritysetup-generator`,
`systemd-run-generator`, `systemd-ssh-generator`,
`systemd-system-update-generator`, `systemd-tpm2-generator`,
`systemd-veritysetup-generator`, and `zram-generator`. They remain installed
because they are conditional systemd compatibility hooks. No KiddOS-specific
generator configuration creates a pre-Home network service. The installed
`systemd-ssh-generator` can create a local AF_UNIX socket and binds additional
network sockets only when an explicit `systemd.ssh_listen=` option or SSH
credential requests them; the KiddOS boot arguments contain no such option.
The fstab, debug, zram, podman and update generators only add their matching
conditional jobs. See the [systemd 256 generator manual](https://www.freedesktop.org/software/systemd/man/256/systemd-ssh-generator.html)
for the SSH generator behavior.

| Component | Decision | Function and reason |
|---|---|---|
| `systemd-debug-generator` | Keep installed, conditional | Only changes startup for explicit debug kernel arguments. The debug shell service and debug configuration are masked. |
| `systemd-xdg-autostart-generator` | Keep installed, user-session only | No KiddOS user desktop session runs it during boot. |
| `rpp-wireless-select`, `rpp-wireless-consume`, `rpp-wireless-health`, `rpp-wireless-clean-shutdown` scripts | Keep pending driver validation | These are the retained Aircrack selection, health/fallback and shutdown transaction. Multiplayer is gone; these files preserve wireless reliability and emergency recovery. |
| KiddOS Wi-Fi policy and offline recovery scripts | Keep | Apply Parent Center's saved preference or handle the explicit FAT marker. The recovery code validates RETROPIXEL and STORAGE UUIDs before writing. |
| `/etc/profile.d/*` scripts | Keep as interactive shell setup | These do not run the KiddOS UI or block systemd boot. `99-pulseaudio.sh` is shell-environment compatibility only; the duplicate PulseAudio service is masked. |
| `/usr/lib/systemd/system-sleep/sleep` | Keep, suspend/resume only | Not run during a normal cold boot. |
| `fs-resize.service`, `fs-resize.target`, `kiddos-firstboot-resize.service`, `userconfig.service`, `usercache.service`, `amberelec.target`, `amberelec-autostart.service`, `emustation.service`, `emulationstation.service`, `retroarch.service`, `webui.service` | Remove or mask | Their work is replaced by host-provisioned fixed partition geometry and the KiddOS UI/runtime. No on-device resize or vendor frontend is part of normal startup. |
| `avahi-daemon.service`, `smbd.service`, `nmbd.service`, `wsdd2.service`, `syncthing.service` | Mask | No LAN discovery, file sharing or synchronization service is required for KiddOS. Parent Center and authorized SSH cover device networking. |
| `volume.service`, `pulseaudio.service`, `fan_control.service`, `headphones.service`, `joyled.service`, `adckeys.service`, `jslisten.service`, `sixaxis@.service`, `lastgame.service` | Mask | Duplicate stock input, volume, audio and frontend helpers are replaced by the KiddOS hardware service or are unused on this device. |
| `systemd-hwdb-update.service`, `debug-shell.service`, `debugconfig.service` | Mask | The hwdb refresh and debug shell are not required on the pinned image; udev itself remains enabled. |

## Validation

The Pass 8 source regression checks cover the Parent Center network start,
firewall-first service activation, explicit recovery marker consumption,
Wi-Fi preference behavior, mount dependencies, runtime integrity ordering,
and the existing deferred-swap cycle. The corrected assembled SYSTEM passed
`systemd-analyze verify` with no ordering cycle or deleted startup job. Green
has physically confirmed multiple cold boots and working on-demand Wi-Fi.
Five consecutive timed boots, the detailed driver/network matrix, shutdown
followed by power-on, and full media/game/save validation remain hardware
checks.
