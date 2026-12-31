# KiddOS service audit and Pass 10 runtime consolidation

The service inventory and historical hardware result below record the
validated Pass 8 architecture. The Pass 10 section at the end gives the
current candidate's runtime paths and decisions. Pass 10's assembled SYSTEM
passed `systemd-analyze verify`, but it has not been installed on Green. The
last supplied Green Home result is the Pass 8 measurement of 9.882 s.

## KiddOS-owned services and mounts

| Component | Decision | Function and reason |
|---|---|---|
| `storage.mount` | Keep in `local-fs.target` | Mounts the existing STORAGE EXT4 volume by UUID. All device data remains on that volume. |
| `storage-roms.mount` | Move into `local-fs.target` | Mounts the existing GAMES exFAT volume after `storage.mount`. It no longer waits for unrelated local filesystems. |
| `kiddos-runtime-integrity.service` | Keep in `sysinit.target` | Pass 8 required `/storage/roms` and verified/repaired factory copies there. Pass 10 retains the early gate but hashes the immutable SYSTEM inventory and requires only `/storage`; see the Pass 10 section. |
| `kiddos-hardware.service` | Keep in `sysinit.target` and KiddOS target | Preserves button, audio and hardware initialization. Pass 10 executes the verified binary from SYSTEM and no longer depends on GAMES. |
| `kiddos-home.service` | Keep in KiddOS target | Pass 8 launched the GAMES UI. Pass 10 launches the SYSTEM UI launcher; GAMES remains required for catalogs and user media. |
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

## Overnight follow-up

No service was removed or moved in the overnight profiling candidate. Green
was not reachable for a new service-level critical-path trace, and the local
GAMES loop device is a build template rather than the authorized device.
Existing keep/defer/on-demand decisions therefore remain the validated Pass 8
configuration. In particular, ConnMan and firewall startup remain on demand,
runtime integrity remains early and mandatory, persistent journal setup stays
ahead of journal flush, and the explicit marker recovery path is retained.

The profiling UI adds timestamps to distinguish SDL initialization, image and
font library setup, joystick probing, window/renderer creation, catalog join,
Home artwork, and first-frame draw/presentation. This should show whether an
apparent unit duration is actually on the path to Home before any dependency
or service is changed. The stock RTL8188EU driver remains unvalidated on Green;
the alternative selection and fallback are retained until the complete
physical Wi-Fi matrix passes. No new boot-performance measurement or physical
validation is claimed for the profiling candidate.

## Pass 9 follow-up

The latest user-supplied baseline is 9.887 s to interactive Home, with
runtime integrity at 2.121 s starting 0.946 s into userspace. The Pass 9
candidate makes no unit, target, generator, mount, firewall, network, journal,
or shutdown changes. Its compiled UI still starts only after mandatory
runtime integrity and hardware service ordering. ConnMan remains on demand;
the explicit offline recovery marker remains enabled and markerless boots
retain the Pass 8 fast path.

The 417 ms first-loop interval is now instrumented across input draining,
playback state, catalog-refresh polling, status polling and Home state
publication. Source review found the initial battery sysfs read to be the
only synchronous hardware read in that path. Pass 9 starts that read at
application entry and overlaps it with UI/catalog setup, then applies its
result before the first presented Home frame. This is a targeted candidate
change; Green timing is still required to confirm the amount saved.

Parent Center's nine icons are now loaded on first entry to Parent Center.
They remain mandatory for that screen and are ready before its first render;
their previous 49 ms Home-startup cost is moved off the Home path. No other
screen resources or service work were removed. SDL video and joystick are
still both initialized before input polling, with SDL events supplied by
video initialization. The build's X11, Wayland and KMSDRM driver availability
is recorded in the performance report; the actual driver in use on Green is
not known because SSH authentication failed.

The assembled Pass 9 SYSTEM passed `systemd-analyze verify` and runtime
integrity repair/update checks. No service-ordering cycle or deleted job was
reported. Physical cold boots, Wi-Fi, controller, media/game, save/resume and
shutdown validation remain outstanding for this candidate.

## Pass 10 runtime consolidation

Pass 10 changes only the runtime path and the mount dependency that was
needed to inspect writable GAMES copies. It keeps the existing systemd
ordering and recovery services.

| Component | Pass 10 decision | Startup and integrity behavior |
|---|---|---|
| `kiddos-runtime-integrity.service` | Keep, simplify input paths | Starts from `sysinit.target` after `/storage` is ready. It SHA-256 checks the version 2 SYSTEM inventory before Home and hardware; it no longer waits for `/storage/roms`. It emits the same persistent success/failure event. |
| `kiddos-hardware.service` | Keep, execute from SYSTEM | Runs `/usr/libexec/kiddos/retropixel-server --apply`, after integrity and udev. It no longer depends on the GAMES mount. |
| `kiddos-home.service` | Keep, execute from SYSTEM | Runs the SYSTEM launcher, which defaults to `/usr/bin/kiddos-ui`. GAMES remains required for user catalog/media access. A valid authorized UI generation can be selected through the integrity-generated `/run` EnvironmentFile. |
| SYSTEM frontend, hardware service, Wi-Fi helper, factory game core, UI assets and game-control overlay hook | Keep in read-only SYSTEM | Each has one factory copy, listed in the version 2 runtime inventory and fully SHA-256 checked before hardware or Home. |
| Fresh-card factory core in STORAGE | Remove from provisioning | New cards use SYSTEM's Gambatte fallback; user-installed cores in `/storage/cores` remain first in the existing search order. Existing STORAGE core files are not changed by the update. |
| `storage-roms.mount` | Keep | Still mounts GAMES after STORAGE and before Home. It is not a runtime executable source. |
| Parent Center Wi-Fi path | Keep unchanged | Firewall-first on-demand activation, ConnMan, WPA, saved credentials and authorized SSH behavior are unchanged. |
| Offline network recovery | Keep unchanged | Explicit FAT marker, validation, consumption and persistent diagnostics remain installed. |
| Shutdown branding, journal and diagnostics | Keep unchanged | Pass 6 branding and existing safe shutdown path remain; persistent bounded diagnostics remain. |
| Pass 8/Pass 9 files under GAMES | Migrate only exact matches | Bundle v3 removes only files that match the embedded old-release inventory by path, mode, size and SHA-256. Modified files, unknown files, saves, media and user artwork remain. None can override the Pass 10 service paths. |
| Update package v2 | Keep supported for rollback | The guarded installer restores legacy runtime files per file and preserves unrelated GAMES content. |

The builder provisions an empty `.kiddos` GAMES directory only as the Media
Manager card marker. It does not provision `.kiddos-ui-assets` or runtime
executables there. Fresh STORAGE does not receive a duplicate factory core.
`kiddos-runtime-integrity.service` verifies 19 immutable
SYSTEM entries: the UI, UI launcher, hardware service, Wi-Fi helper, game
control overlay hook, system Gambatte fallback and 13 UI artwork/license files. Mutable user settings, parental
controls, saves, playback state and diagnostics remain on STORAGE; media and
user-provided artwork remain on GAMES.

The verifier hashes those 19 direct SYSTEM files at boot; it does not cache
their hashes or weaken same-size change detection. A broken authorized
override falls back to the SYSTEM UI. A corrupted SYSTEM dependency fails
closed with persistent diagnostics and requires applying a verified OS update
or rollback package from a host. No change to on-demand Wi-Fi, firewall,
offline recovery, shutdown or boot branding was made. The assembled candidate
passes systemd verification; no Pass 10 boot-cycle or hardware result is
claimed.

## Pass 10.1 gameplay control overlay

The game-control hook is installed and integrity checked in SYSTEM at
`/usr/lib/kiddos/libkiddos-system-overlay.so`. The Pass 10.1 physical failure
showed that the old opt-in enable marker still gated child setup after the
path migration; only builds using `KIDDOS_TEST_GAME_OVERLAY=1` provisioned
that marker. Pass 10.2 makes injection default-on with no marker gate. The
launcher logs activation and child environment status, then confirms the hook
appears in the running RetroArch process map
when a control card is first needed. If it is absent, it logs the reason and
uses the native RetroArch message fallback. Exact known GAMES hook copies
remain eligible for checksum-gated cleanup. Hardware control input, Hold
Select, media playback, music controls, Wi-Fi, systemd ordering and boot
dependencies are unchanged. Host process-level tests pass. The user reports
that Green confirmed direct SYSTEM execution, non-destructive updating, visible
volume and brightness overlays, and the expected RetroArch preload and IPC.
This session did not independently repeat hardware checks; shutdown validation
is not newly reported for Pass 10.2.

## Pass 11 audit decisions

| Component | Pass 11 decision | Evidence and reason |
|---|---|---|
| `kiddos-runtime-integrity.service` | Keep | The retained initramfs mounts SYSTEM but does not verify the installed image on normal boot. Its update MD5 path only checks staged updates. SquashFS is not a cryptographic trust root. The existing 19-file SHA-256 check remains the on-device corruption and unauthorized-change detector for mandatory components. |
| Authorized UI overrides | Keep verification before use | The root-owned, private STORAGE manifest constrains UI and artwork update paths and hashes each staged file. The UI launcher receives an override only after this validation. Package checks alone do not validate a later mutable override. |
| `kiddos-home.service` | Keep current startup behavior | First-frame markers already isolate input, catalog, playback, status, state publication and drawing. Green phase timings are unavailable; no Home work was removed based on source-level guesses. |
| SDL2 KMSDRM backend | Keep; no explicit override | Production SDL includes KMSDRM and offscreen; Green reports KMSDRM in use. SDL initializes video only in `SDL_Init`; joystick is initialized separately. Forced KMSDRM selection has no measured Green benefit and may narrow fallback behavior. |
| SDL GBM/EGL window setup | Keep | Source places GBM/EGL surface setup in window creation rather than the full `SDL_Init` interval. Existing measured window and renderer creation were 41 ms and 76 ms; no renderer rewrite is justified. |
| Pass 10.2 overlay hook and launch environment | Keep unchanged | Production injection, inherited preload retention, themed IPC, and native fallback remain as validated in Pass 10.2. No legacy GAMES copy is added. |
| Kernel, initramfs, bootloader and systemd graph | Keep unchanged | Changing integrity trust anchoring would need a separate signed-boot or verity architecture. Pass 11 retains the validated startup graph and pinned boot payloads. |

No Pass 11 service or unit was removed, deferred, or added.
`systemd-analyze verify` passed against the assembled Pass 10.2 SYSTEM; there
are no new startup jobs or ordering changes in this audit-only pass.

## Pass 12 Green startup evidence

| Component | Decision | Green evidence |
|---|---|---|
| `kiddos-runtime-integrity.service` | Keep, mandatory and unchanged | One boot measured a 2.012 s service window; the verifier operation timer reported 184 ms. It completed before Home and is absent from the displayed Home chain. The 19-file SHA-256 checks and authorized override validation remain required. |
| `systemd-udev-trigger.service` | Keep | It was the measured Home-chain predecessor through hardware at 729 ms; deferring it was not tested and could risk device readiness. |
| `kiddos-hardware.service` | Keep | It took 15 ms after udev and remains required before Home. |
| `kiddos-home.service` | Keep | One boot sample reached the first interactive frame at 9.543 s. |
| SDL video backend | Keep automatic selection | Five warm automatic runs had 141 ms median SDL_Init and 838 ms median application-entry-to-Home. Forced KMSDRM measured 139 ms and 838 ms; no meaningful gain was found and the override was removed. |
| ConnMan, firewall and on-demand Wi-Fi services | Keep unchanged | No networking state or activation policy was changed. |
| Pass 10.2 gameplay overlay injection | Keep unchanged | SYSTEM library, production LD_PRELOAD injection and overlay IPC were not changed. |
| Kernel, initramfs, bootloader, mounts and remaining services | Keep unchanged | No package or dependency change was justified by the measured critical path. |

Temporary systemd drop-ins and trace files were removed. The normal
`kiddos-home.service` command was restored and Green was confirmed active with
`/usr/libexec/kiddos-ui-launch`. No reboot, Wi-Fi toggle, image rebuild or
update installation was performed. Since SYSTEM was not changed, there is no
new systemd graph to verify; the previous assembled SYSTEM verification
remains applicable.

## Pass 13 Wi-Fi and boot service findings

| Component | Decision | Pass 13 evidence and rationale |
|---|---|---|
| `kiddos.target`, `kiddos-home.service`, and early hardware/integrity units | Keep unchanged | Wi-Fi changes do not add a boot dependency or a normal-boot ConnMan activation. Existing cold-boot ordering and runtime checks remain intact. |
| ConnMan, D-Bus and firewall startup helpers | Keep on demand | Parent Center requests service startup; the existing asynchronous helper starts firewall protection before D-Bus/network services. The UI waits for ConnMan's real technology state before issuing the radio request. No radio is enabled by the UI at boot. |
| ConnMan status monitoring | On demand, event driven | A single `wifi_helper.py watch` child subscribes to ConnMan Manager, Technology and Service signals after Parent Center initializes networking. Green read-only validation observed readiness and an online/powered event. It is not started on the normal Home boot path. |
| Network list and saved-network forget operations | On demand, asynchronous | UI operations use a bounded child task and are polled without blocking SDL input. List selection is restored by ConnMan service path when the result set changes. |
| Connect helper | On demand, bounded | Connection helper progress is read asynchronously, with a 60 s backend deadline and a 65 s UI watchdog. Automatic retries are bounded to three delays (2, 5 and 10 s); an explicitly identified incorrect password does not retry automatically. |
| Wi-Fi state rendered by Home and Parent Center | One shared model | Both surfaces derive from the same requested-radio, observed-radio, service, scan, connection, failure and retry state. The UI no longer forks a synchronous `connmanctl technologies` probe during refresh. |
| Wi-Fi policy, recovery marker and wireless fallback units | Keep unchanged | Pass 13 changes do not remove marker handling, the consumed-marker logic, fallback-driver machinery, firewall order or configured SSH path. Existing offline recovery regression tests pass. |
| CPU policy | Keep normal `ondemand` | Green's reversible warm comparison had a 7 ms median difference with overlapping ranges. There is no boot performance service or persistent cpufreq override. |
| SYSTEM SquashFS | Keep LZO image settings | Green's pinned kernel accepted gzip and LZO probes but rejected LZ4, XZ, Zstandard and LZMA. No full-system performance comparison supports changing compression or block size. |
| Kernel, initramfs, bootloader, DTB, loglevel and systemd graph | Keep unchanged | Pass 13 makes no unit, dependency, accepted boot-argument or pinned firmware change. The package build verifies the same assembled SYSTEM unit graph. |

Host tests exercise the on-demand state model, service startup from stopped
ConnMan with no recovery marker, event stream parsing, bounded asynchronous
tasks, cancellation, timeout and saved-network metadata. Green's event monitor
was probed read-only; no radio action, restart, reboot or candidate installation
was attempted. Physical connection UX and post-install validation remain open.

## Pass 15 media radio lifecycle

| Component | Pass 15 decision | Evidence and reason |
|---|---|---|
| `connman.service`, firewall and Wi-Fi policy | Keep on demand | No normal-boot service dependency changed. A never-initialized default-off radio does not start networking after a media return. |
| UI-owned ConnMan monitor and child operations | Cancel at SDL teardown; reattach on return | Their process handles belong to the old UI instance. The common game/movie/TV boundary snapshots the parent target before cancelling them. Home starts a monitor or restarts an interrupted startup, then reconciles the actual radio state asynchronously. |
| Music playback | Keep live UI ownership | Music runs its player child while KiddOS remains in the SDL loop, so it does not cross the UI teardown boundary or cancel Wi-Fi observation. |
| `kiddos-home.service` and cold-boot graph | Keep unchanged | Pass 15 adds no units, dependencies, waits, radio startup or boot arguments. No new boot measurement is claimed. |

Source inspection found no media launcher call to `connmanctl disable wifi`,
rfkill, or a systemd stop of the network stack. The shared UI teardown does
kill outstanding ConnMan and service-start child process groups, and the old
Home instance did not re-observe the radio after returning from a player. This
explains how an incomplete toggle could be abandoned and why the UI could
retain stale radio state. The first Pass 15 source investigation had no SSH
session; a later read-only ConnMan query succeeded, but no radio action or
media-return transition was performed. The handoff preserves a pending user
target and reconciles it from ConnMan when Home returns.

## Pass 15 physical-feedback correction

| Component | Decision | Corrected behavior and evidence |
|---|---|---|
| ConnMan and firewall services | Keep on demand | When ConnMan is already ready, media return attaches the event monitor and reads live radio/service state. It does not rerun service startup. Discovery stays deferred while the backend reports an active connection. |
| Wi-Fi-off media return | Keep stopped/uninitialized | An interrupted initialization with a parent-selected off state is observed without restarting the service transaction. The UI clears the stale initializing phase, so Home reports Off while it reconciles actual radio state. |
| `kiddos-hardware.service` | Keep; add pre-game readiness command | Before RetroArch is forked, the UI requests a bounded acknowledgement. The service reloads current settings and applies the guarded, verified mixer transition; failure leaves the audio output muted and prevents launch. |
| ALSA output guard and parent audio settings | Keep | Settings, parent volume cap, mute policy and fail-closed mixer behavior are preserved. The command is only on game launch and does not add boot work. |

These changes add no systemd units or dependencies. Host state-machine,
process-level IPC, production-launch-order, hardware-policy, overlay and media
regressions pass. The owner reports that the corrected Pass 15 was physically
validated on Green, including gameplay overlays, Select-hold behavior, audio
initialization and the other tested functionality. The USB WLAN interruption
at media/display transitions remains unresolved; this observation-only return
path does not claim to prevent device disconnect/re-enumeration. No cold-boot
count or timing was supplied.

## Pass 15 Green regression re-audit

| Component | Decision | Green evidence and corrected behavior |
|---|---|---|
| `kiddos-hardware.service` pre-game audio handshake | Keep; no control-channel state broadcast | The handshake re-reads and verifies the parent audio policy before RetroArch is forked. The Pass 15 handler also sent `sendAudioState()`, placing an Audio event on the UI control socket before RetroArch had loaded `LD_PRELOAD`. Remove that unrelated event; the readiness ACK and guarded volume application remain. |
| RetroArch overlay-map probe | Keep; make asynchronous and bounded | Green's journal showed `loaded=no` before RetroArch startup lines, then `prepared=yes` with the system preload configured. The first absent `/proc/<pid>/maps` result was incorrectly cached as final. The launcher now polls at 50 ms intervals for up to three seconds, then uses its existing fallback only if the SYSTEM hook remains absent. |
| Media-return radio command path | Observe only | The prior Pass 15 code could replay a captured target with `connmanctl enable/disable wifi`. The corrected candidate attaches the ConnMan monitor without replaying that snapshot, and does not start services or scans on return. Network discovery/retry resumes when Parent Center Wi-Fi Settings is opened. |
| ConnMan and systemd services | Keep unchanged | Read-only Green logs showed ConnMan and network services stayed active; no disable command was issued on the captured `radio-target=on` game return. No service stop/restart or dependency change is added. |
| USB WLAN device and DRM transition | Physical follow-up required | Kernel logs showed USB 0bda:8179 disconnect, Realtek `SurpriseRemoved`, and re-enumeration at the same timestamp as DRM panel shutdown. ConnMan later reconnected. The causal hardware/kernel/power mechanism is not established; this candidate does not claim to prevent the USB interruption. |

Green was inspected read-only. Host builds and focused regression tests cover
the audio request ordering, late preload visibility, observe-only return and
no-default-Wi-Fi-work behavior. Physical overlay restoration and the USB/DRM
radio continuity behavior remain unvalidated until the candidate is installed.

## Pass 17 wireless reliability audit

The Pass 17 binary and timeline evidence below supersede the earlier Pass 15
re-audit's statement that the USB/DRM cause was not established. The DTB fix
remains a candidate until Green confirms rail continuity and normal shutdown.

| Component | Decision | Pass 17 finding or change |
|---|---|---|
| Pinned 8188eu module and stock fallback | Keep | Green has vendor `8188eu` bound to the USB NIC (version `v5.2.2.3_24783.20171030`); stock staging `r8188eu` is loaded but not bound. The detach occurs below ConnMan, so the driver selection is not changed. |
| DWC2 host controller | Keep | Host mode remains unchanged. At the read-only snapshot the controller is `active` with runtime policy `auto`, and the USB child is `active` with policy `on`. The 5 V rail was not represented as a controller regulator dependency. No systemd or application lifecycle change is used to address continuity. |
| DRM panel power GPIO | Transfer ownership in the candidate DTB | The pinned panel driver parses `vcc5v_en_gpio` (GPIO3 line 19 / GPIO 115) and its unprepare routine drives the corresponding panel field low. The USB 0bda:8179 disconnect follows that DRM unprepare in the saved trace. Pass 17 removes this line from panel ownership and holds the observed active-high state with a GPIO hog. Green must confirm VBUS and enumeration stay present through display handoff. |
| Wi-Fi 3.3 V regulator `vcc_wifi` | Keep | The existing PMIC regulator remains unchanged. It is not the GPIO3 5 V enable line, and its debug summary showed no active consumer for the USB adapter. |
| ConnMan, D-Bus, firewall and policy | Keep on demand | Pass 17 adds no boot activation or service restart. Existing Parent Center initialization and firewall-first ordering remain. |
| Parent Center scan/connection retry | Expose existing bounded retry path | A failed scan now labels the scan row `RETRY NETWORK SCAN`; A reruns the asynchronous ConnMan scan. A failed selected network displays `FAILED - PRESS A TO RETRY` and an explicit footer. No automatic service restart or radio power cycle is added. Persistent diagnostics record operation kind and outcome without SSIDs or credentials. |
| Offline recovery marker and fallback | Keep unchanged | Existing explicit marker processing and wireless fallback remain. The pass does not alter their conditions or persistent state. |

The GPIO hog is a board-level candidate because the pinned kernel source is
not present in the repository. The shipped KERNEL binary was inspected: its
panel probe maps the custom GPIO property to a structure field, and its
`panel_simple_unprepare` machine code drives that field low. The source-level
and DTB regression tests confirm that only GPIO3 line 19 changes ownership.
The package is not a stable wireless release until physical Green validation
confirms no USB detach, same-session retry recovery, normal display handoff,
and normal shutdown/power-on.
