# KiddOS Pass 16 — overnight investigation and qualification record

## Status and scope

Pass 15 is the validated functional baseline. The owner reports that overlays,
Select-hold, game audio initialization and the other tested behavior work; USB
Wi-Fi interruption at DRM/media transitions remains a known issue. Pass 16 is
an uninstalled host-built candidate. It changes only systemd startup overlap
and late joystick discovery. It does not change Wi-Fi logic, DRM/USB behavior,
graphics ownership, kernel, initramfs, DTB, bootloader, partition layout or
compression settings.

The repository baseline for this work is local commit `e1fa3cb` (Pass 15
validated milestone). PR #118 is open at
https://github.com/hawktocomet/Retro-KiddOS/pull/118. Direct push to protected
`main` was rejected by GitHub; the milestone was pushed to its PR branch, not
merged to remote `main`. No protection bypass was attempted.

## Pass 15 recovery artifacts

| Artifact | Absolute path | SHA-256 |
|---|---|---|
| Physically validated Pass 15 update | `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip` | `56364ebaddabcac171857a712267089c86a6b550bdacaf2f7bafb8210aea58fe` |
| Pass 14 rollback update | `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass14-wifi-gameplay-green/kiddos-os-update.zip` | `4556fa9e71e51774449c25d40de9fec0516c5767f4d1db35220f0527319016d6` |
| Superseded pre-correction Pass 15 archive | `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/build/intermediate-non-release/pass15-before-overlay-wifi-regression-fix-20261231.zip` | `7bc56df49d5f71118212588dd68669dc4d46757d64df5e06785eeaa33e58a25d` |

All three retained ZIPs passed `unzip -t`. The first two remain untouched.

## Wi-Fi interruption: evidence and limits

Read-only Green evidence showed a true USB device detach, not just ConnMan or
Home losing a status value. The current boot log recorded two more events:

1. A current Green journal captured the full game-return lifecycle: Hold Select
   requested Home at 25.808 s; RetroArch saved its state and exited by 26.117 s;
   the kernel logged panel disable at 26.159 s and unprepare at 26.438 s; USB
   `1-1` disconnected at 26.438 s; the panel regulator-disable message followed
   at 26.650 s; DWC2 re-enumerated the NIC at 27.146 s. This directly ties one
   detach to releasing the media application's display ownership. The UI
   journal later reported the radio target off and ConnMan uninitialized, so
   no application disable or active-network reconnect can explain that
   physical bus event. The same boot then showed this sequence again at 33 s
   and 45 s. At monotonic 33.110 s, panel disable/unprepare began; USB `1-1` disconnected
   at 33.134 s. The panel regulator-disable message followed at 33.318 s; DWC2
   re-enumerated the same `0bda:8179` adapter at 33.802 s and the panel enabled
   at 33.930 s. At 45.264 s panel disable began, USB disconnected at 45.534 s,
   panel unprepare followed at 45.542 s and regulator disable at 45.750 s; the
   adapter re-enumerated at 46.246 s. This rules out the logged
   `panel_simple_regulator_disable` call itself as an action that happened
   before USB removal. It does not rule out shared power effects or a side
   effect earlier in display shutdown.
2. ConnMan remained running. The captured trace had the radio target on and no
   `connmanctl disable wifi` request. After re-enumeration, ConnMan associated
   and acquired DHCP.
3. The active interface is bound to `rtl8188eu`, module `8188eu` v5.2.2.3
   (2017-10-30); stock `r8188eu` v4.1.4 is present but is not the bound driver.
   During later association events, the selected module logged
   `invalid macid:255` and a cfg80211 warning/call trace. These show driver-side
   problems during Wi-Fi activity, but are not timestamped with the earlier
   USB disconnects and do not establish the disconnect cause.
4. Read-only after-state: adapter `power/control=on`, runtime state `active`;
   DWC2 parent `power/control=auto`. These values cannot rule out a transient
   controller/runtime-PM event during the disconnect.
5. The loaded DTB describes a panel `wifi_vcc_en_gpio` and RK817 `vcc_wifi`
   3.3 V regulator marked `always-on`/`boot-on`. The regulator debug snapshot
   showed no users, the described panel Wi-Fi GPIO was unclaimed, and the USB
   host consumer showed a dummy regulator. This snapshot occurred after the
   event and does not show VBUS or rail voltage during panel shutdown.

**Established:** the adapter is actually removed and re-enumerated at the USB
bus/driver level around DRM panel shutdown; no application-level disable was
observed. The panel regulator-disable log follows USB removal, while the
active vendor driver has separate Wi-Fi warnings. **Not established:** whether
the initiating mechanism is DWC2 or other kernel USB behavior,
firmware/driver reset, runtime PM, electrical/rail coupling, cable/adapter
behavior, or another board limitation. The evidence does not prove that the
driver warnings cause the earlier USB detach.
No reconnect workaround was added. SSH briefly returned `No route to host`,
then later read-only SSH succeeded again. No reboot, radio toggle, service
restart or write was performed. A causal result
needs repeated transition traces with monotonic kernel timestamps and
simultaneous USB PM/regulator/GPIO state; physical USB VBUS measurement is
needed if software snapshots cannot distinguish a rail interruption.

## Boot chain measurements

| Measurement | Existing measured baseline | Latest read-only Green sample | Pass 16 candidate |
|---|---:|---:|---:|
| Physical cold boots to real Home | six boots; median 9.775 s; min 9.627; max 9.890 | not measured | not measured |
| Kernel/initramfs | 3.570 s median | 3.591 s | not measured |
| Systemd userspace | 6.205 s, derived as 9.775 minus 3.570; phase boundaries are not exact | 6.354 s | not measured |
| Systemd completion | not reported in the six-boot sample | 9.945 s total from kernel plus userspace; not Home timing | not measured |
| Home startup | 2.955 s baseline application phase | no Home marker captured | not measured |
| SDL cold video init | 1.449 s baseline | no new SDL timing | not measured |
| Home critical chain | prior evidence retained in PERFORMANCE-REPORT | udev-trigger 738 ms at 2.289 s; hardware 16 ms at 3.040 s; then Home | no hardware measurement |

The systemd `kiddos-home.service` chain is distinct from systemd's total
startup and from the first genuinely interactive frame. The 2.067 s runtime
integrity unit wall time in the latest sample must not be treated as 2.067 s
of executable verifier work; the earlier Green internal timer measured
184 ms. `systemd-analyze blame` services run in parallel and are not summed.

### Implemented candidate

Home now starts as a want of `local-fs.target` and has no ordering edge after
that global target. It is gated on specific `/storage/roms` and `/tmp`
readiness, mandatory hardware/integrity ordering, and persistent journal
storage. Hardware readiness still waits for
`systemd-modules-load.service` and the udev daemon before accessing ALSA or
input. It no longer waits for the entire `local-fs.target` or the full
udev-trigger job. Those services and jobs are kept. SDL joystick add/remove
events attach or release late-discovered
controllers without restarting the frontend. Builder validation and
regression tests check the mount gates, integrity/hardware order, journal
order, local-fs activation link, absence of a dependency cycle, and late
controller arrival/removal. An initial prototype linked Home from
`sysinit.target`; inspection of the shipped unit showed sysinit is itself
`After=local-fs.target`, so that prototype could not overlap the global mount
target. The final candidate moves the activation link to `local-fs.target`
and adds an explicit best-effort journal-storage want before image assembly.

The measured 738 ms udev predecessor interval bounds a possible overlap
opportunity; it is not a measured saving or a guaranteed 738 ms reduction.
Other local mount work can overlap too, but CPU/storage contention can reduce
or reverse the benefit. KMSDRM launch before udev completion is the main risk
and requires a physical boot test. No incomplete or placeholder frame is
counted.

### Investigations retained without speculative changes

- **CPU:** Green previously used `cpufreq-dt`, ondemand, supported stock policy
  1.008–1.296 GHz with all four CPUs online. A warm five-run comparison had
  820 ms median under ondemand and 813 ms under performance with overlapping
  ranges. No persistent governor change is warranted. Observed SoC/GPU
  temperature was 59.545 C; no thermal limit was changed.
- **SquashFS:** pinned kernel 4.4.189 accepted tested LZO and gzip mounts and
  rejected LZ4, XZ and Zstandard. No complete cold boot comparison exists for
  gzip vs LZO, block sizes or file ordering. Pass 16 retains LZO 1.1.1,
  512 KiB blocks, existing image size/headroom and reproducible build epoch.
- **KMSDRM:** active backend is KMSDRM. Forced backend selection did not
  materially change warm startup. Cold SDL video was about 1.449 s vs 141 ms
  warm. Previous syscall tracing changed the timing substantially, so traced
  numbers are not treated as normal. Storage, decompression, Mali/GBM/EGL,
  connector readiness and contention are not isolated by current evidence.
- **Integrity:** verification remains mandatory and unchanged. Existing
  profiling found 184 ms verifier execution; service wall duration also
  includes dependency/scheduling effects. No verification was removed.
- **Target feasibility:** the 9.775 s median includes about 3.57 s before
  userspace and roughly 2.955 s of application startup. A sub-5 s result
  requires substantial kernel/initramfs and cold graphics/application
  improvements. No such changes are supported by current measurements.

## Candidate artifact and coherence

| Item | Value |
|---|---|
| Update ZIP | `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass16-green/kiddos-os-update.zip` |
| Update ZIP SHA-256 | `2b4dc4dd5c269f33816dca97e563fd81071a0a311e2206e977e74a8c40aca5dc` |
| Standalone SYSTEM image | `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass16-green/SYSTEM.pass16.2.squashfs` |
| Packaged SYSTEM SHA-256 | `c3e16fec588a8c1089a9de5bb1635e8daea531df4ada6aa17ee58f9955da0de5` |
| SYSTEM size | 1,118,597,120 bytes (1,066.77 MiB) |
| SYSTEM format | SquashFS 4, LZO `lzo1x_999`, level 9, 512 KiB blocks, no xattrs, reproducible timestamp `1796601600` |
| Compiled ARM64 UI SHA-256 | `f9db0ecdc3a515b5525d2455835e45fdf30322bb2ebd4b49a9cac771566f77cf` |

The update exporter validated the Pass 10 direct-SYSTEM v3 runtime inventory,
all inventoried runtime file hashes, embedded UI and legacy cleanup manifest.
ZIP CRC passed. The payload includes only the guarded boot update files and
does not include a raw image, partition table, STORAGE or GAMES user data.
Pass 16 KERNEL, DTB, all three Extlinux configuration files and boot logo
were compared byte-for-byte to Pass 15 and match. The compiled UI,
`usr/bin/kiddos-ui` in SYSTEM and inventory size/hash/mode agree at SHA-256
`f9db0ecdc3a515b5525d2455835e45fdf30322bb2ebd4b49a9cac771566f77cf`, size
1,174,680 bytes, mode `0755`. The update has not been installed.

The exact input tree is preserved at
`/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass16-green/system-root`.
The SYSTEM can be reproduced with:

```sh
mksquashfs /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass16-green/system-root /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass16-green/SYSTEM.rebuild.squashfs -noappend -all-root -no-xattrs -comp lzo -Xalgorithm lzo1x_999 -Xcompression-level 9 -b 524288 -no-tailends -processors 2 -mem 2G -repro-time 1796601600
```

It must then pass `systemd-analyze verify` through the builder's
`validate_units()` check before creating an update bundle. The original Pass
15 package is preserved; `package-stage/boot` is the Pass 16 staging tree.

Install on the confirmed Green card from Linux only after owner approval:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass16-green/kiddos-os-update.zip
```

Rollback to the physically validated Pass 15 bundle:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip
```

Pass 14 remains available at the path in the recovery-artifact table.

## Host validation status

The following all passed on the host; none constitute Green validation:

- ARM64 UI compiled and linked against the pinned SDL inputs.
- Pass 16 assembled root passed `systemd-analyze verify`. Graph tests passed
  mount/integrity/hardware/journal gates, local-fs Home activation, and the
  deferred-swap cycle regression. Factory audit passed five tests.
- Runtime SYSTEM inventory/payload coherence, direct execution, corruption
  detection, authorized update/rollback, offline recovery and v3 update
  packaging tests passed. The combined bundle/update/install/card Python
  suite ran 41 tests successfully. ZIP CRC passed and hashes were checked.
- SDL virtual joystick hotplug add/remove test passed. Game launch tests,
  production overlay process integration (default-on, inherited preload,
  selected SYSTEM library, themed IPC), overlay runtime resolution and system
  control overlay tests passed.
- Select-hold policy tests passed; its SDL render preview completed using the
  shipped Liberation Sans test font.
- Wi-Fi service, media handoff, UI layout, helper, policy and offline recovery
  tests passed; Wi-Fi helper suite ran 25 tests. Existing Pass 15 tests
  confirmed no power replay during return and no default network startup.
- Hardware-service test target passed all policy/settings checks, and the
  architecture/navigation suite passed.
- `git diff --check` and Python syntax compilation passed. One initial
  Select-hold render invocation omitted the font/output arguments required by
  the wrapper; it was rerun with both arguments and exited successfully.

There was no physical Pass 16 install, cold boot, media transition, shutdown,
or timing measurement. The USB interruption is still unresolved.

## One coordinated Green physical qualification

1. Before installation, verify the intended card is Green, capture current
   Pass 15/Pass 14 recovery ZIP hashes, preserve media/settings/saves, and
   retain reliable physical access to the card. Install the Pass 16 v3 ZIP
   using the command above; do not raw-flash or change partitions.
2. Run five physical cold boots. For each, record kernel start and the first
   complete, responsive Home frame; record min/median/max, systemd critical
   chain, controller input availability, and whether KMSDRM had any blank,
   retry or startup failure. Do not count a splash or placeholder.
3. With Wi-Fi enabled and connected, perform repeated game, movie and TV
   enter/return transitions while capturing monotonic `dmesg`, USB device
   identity, DWC2 and adapter runtime-PM state, ConnMan state, and panel
   events. Confirm whether disconnect/re-enumeration repeats. Repeat with
   Wi-Fi disabled and confirm no automatic enable. Do not call it fixed if
   Home merely hides the disconnection or reconnects later.
4. Verify game audio starts at the stored parent volume; game volume and
   brightness overlays; Hold Select completion/release/reset; game launch,
   save and resume; controller behavior; Movies/TV playback overlays; Music
   and audiobook controls; Parent Center and Wi-Fi state.
5. Check shutdown branding, shutdown, and subsequent power-on. If any
   regression occurs, install the preserved Pass 15 rollback ZIP with the
   same guarded updater and report the failure trace.

Until this checklist passes, Pass 16 is a host-tested candidate, not a stable
or physically validated milestone.
