# KiddOS Boot Optimization Pass 8 — stable physical milestone

## Result

The corrected Pass 8 build is now a stable physical milestone on Green:
multiple cold boots succeeded, on-demand Wi-Fi worked during testing, the
installed UI checksum matched the packaged artifact, command-line OS updates
worked, and boot and shutdown branding were correct. The user-reported first
interactive Home time is **9.882 s**. The exact cold-boot count and a complete
per-boot timing sample set were not supplied.

The validated phase breakdown is kernel and initramfs **3.582 s**, pre-
application userspace **3.363 s**, and application startup **2.937 s**. Total
systemd startup was **9.968 s**. The application phase detail and its overlap
with catalog work are recorded below. This is the fastest measured Home time
in the current report; the earlier 10.417 s preliminary run had explicit
emergency recovery active and is not a controlled comparison.

The earlier failed Wi-Fi attempt did not validate its newer UI. The ZIP
installed UI `6b1d…` while SYSTEM's immutable runtime and inventory contained
`e1cd…`, so runtime integrity correctly restored the older embedded binary.
The corrected package uses one compiled ARM64 UI (`efdcbf…`) in SYSTEM, its
inventory, and the update ZIP. The later physical validation confirms that
this package's UI was installed and on-demand Wi-Fi worked.

The packaging defect was that the exporter checksummed ZIP files separately
without comparing the external UI to SYSTEM's embedded runtime and inventory.
The release build now uses the freshly compiled UI as its sole UI input,
validates the SYSTEM fallback and inventory during assembly, and the update
exporter rejects UI/runtime mismatch. The new update format records the
verified relationship for the bundle reader.

The candidate moves runtime integrity into `sysinit.target`, where its exact
STORAGE and GAMES mount dependencies can run alongside unrelated local mount
work. GAMES is now a member of `local-fs.target` without waiting for the whole
target first. Integrity remains mandatory and still completes before the
normal boot target. This is intended to overlap the measured 1.849 s integrity
phase with part of the 2.742 s local-filesystem phase; the critical-path gain
must be measured on Green.

Normal startup no longer follows `multi-user.target`. ConnMan, firewall,
Wi-Fi policy, SSH, device identity and wireless health checks are started only
when Parent Center opens Wi-Fi or an explicit recovery marker is processed.
Parent Center starts that sequence asynchronously, keeps controller input
responsive, and queues an enable request until ConnMan reports power state.
The policy preserves the saved preference and confirms its applied state.
Wi-Fi remains off by default. The existing Aircrack module selection and
fallback remain because stock-driver behavior could not be verified on Green.

## Measured performance history

All Home timings are relative to kernel startup, not physical power-on. The
Pass 8 preliminary numbers were measured with emergency recovery active;
the current control-path fix is not installed on hardware.

| Measurement | Pass 1 | Pass 2 | Pass 3 | Pass 4 | Pass 5 | Pass 6 physical | Pass 7 reported | Pass 8 preliminary, marker active | Pass 8 stable physical |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Kernel and initramfs | 5.338 s | 3.557 s | 3.563 s | 3.682 s | 3.758 s | 3.599 s | 3.596 s | 3.585 s | **3.582 s** |
| Pre-application userspace | 9.399 s | Not supplied | 7.697 s | 7.657 s | 8.201 s | 7.830 s | 7.895 s | Not supplied | **3.363 s** |
| Total systemd startup | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | 11.339 s | Not supplied | **9.968 s** |
| Integrity start, into userspace | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | 0.952 s | Not supplied |
| Runtime integrity duration | 1.735 s | Not supplied | 1.568 s | Not supplied | Not supplied | Not supplied | 1.849 s | Not supplied | Not supplied |
| Hardware service | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | 14 ms | Not supplied | Not supplied |
| Application entry | Not supplied | Not supplied | 10.130 s | Not supplied | Not supplied | Not supplied | 8.711 s | 6.911 s | **6.945 s** (derived) |
| Application startup | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | 2.538 s | 3.506 s (derived) | **2.937 s** |
| Catalog scan | Not supplied | Not supplied | 1.091 s | Not supplied | Not supplied | Not supplied | Not supplied | Not supplied | **about 1.466 s**, overlapped |
| First genuinely interactive Home frame | 14.507 s | 12.717 s | 11.604 s | **10.740 s** | 11.857 s | 11.130 s | 11.249 s | 10.417 s | **9.882 s** |

Pass 7 is 119 ms slower than the Pass 6 physical Home result and 509 ms
slower than the Pass 4 best measurement. The supplied Pass 7 critical path
also reports `local-fs.target` at 2.742 s, integrity at 1.849 s, hardware at
14 ms, and application startup at 2.538 s. The phase definitions are not
strictly additive: Pass 7 kernel plus userspace is 11.491 s while the reported
Home frame is 11.249 s. Comparisons retain the source's measurement labels;
they do not infer a new timing boundary.

The Pass 8 preliminary Home frame is 832 ms faster than Pass 7 and 323 ms
faster than the prior Pass 4 best. The stable physical Home frame is another
535 ms below that preliminary value, but the preliminary run had emergency
recovery active and no controlled marker-state comparison is available. The
stable phase values are user-reported; they sum to the Home time within the
reported millisecond rounding.

Emergency recovery and Home are both wanted by `kiddos.target`; recovery is
ordered after integrity but not after Home. A marker-triggered run starts
iptables, D-Bus, network-base, ConnMan, the Wi-Fi policy, health checks,
identity and SSH alongside catalog and UI work. CPU and SD-card contention
could affect application startup, but neither the preliminary 10.417 s run nor
the 9.882 s stable measurement isolates marker-driven contention. A
marker-free Green run with a complete phase trace is still needed to measure
ordinary startup costs.

Pass 8 did not make changes to the pinned kernel, bootloader area or logo
profile. It retains the Pass 6 bootloader-only KiddOS logo, `nosplash`,
`loglevel=4` and shutdown branding.

## Stable application cost profile

| Application phase | Measured duration |
|---|---:|
| SDL library initialization | **1.557 s** |
| Renderer initialization | 130 ms |
| Home controls | 108 ms |
| Parent icons | 48 ms |
| Fonts | 22 ms |
| Text and theme | 180 ms |
| Home artwork | 343 ms |
| Final frame preparation/presentation | 546 ms |
| Application startup total | **2.937 s** |
| Catalog work, overlapping UI setup | about **1.466 s** |

SDL initialization is the largest measured application subphase. Catalog work
overlaps UI setup, so its wall-clock duration cannot be added to application
startup. No measurement yet shows whether reducing catalog work shortens the
critical path. The next investigation should profile SDL's enabled subsystems
and dynamic-library loading, then measure any deferred-subsystem change
against the first real Home frame while preserving controls, audio, renderer
creation and category access.

## Runtime-integrity profile

The runtime inventory contains 17 factory files totaling 7,154,233 bytes.
The verifier's built-in profile was run five times against the staged runtime
tree on the build host's tmpfs. This measures script work and does not model
Green's SD-card latency or mount scheduling.

| Local staged run | Verifier total | Package SHA-256 pass | Live SHA-256 / repair pass | Outer Python process |
|---|---:|---:|---:|---:|
| First full verification | 100 ms | 15 ms | 15 ms | 140 ms |
| Four cached verifications | 68 ms each | Skipped after identity match | Skipped after identity match | 107–108 ms each |

Inventory parsing, override checks, metadata cache validation and stamp writes
each rounded below 1 ms. Same-size edits change file identity and invalidate
the stamp; the existing regression test still exercises same-size tampering,
authorized updates, corruption and repair. The verifier was not weakened.

These local measurements show that a native rewrite has little demonstrated
headroom in the verifier itself: the cached path takes 68 ms inside the
process on tmpfs. They do not explain the 1.849 s Pass 7 service duration,
which includes mount scheduling and physical storage conditions. The
sysinit/mount dependency change is the current optimization; Green's next
trace must show whether it reduces the Home critical path.

## Changes in the Pass 8 candidate

- The default KiddOS target no longer follows `multi-user.target`; Parent
  Center starts the network services on request, firewall first.
- Markerless boot recovery exits by condition without starting its Python
  body. A completed recovery request is stored on STORAGE and its marker is
  consumed, preventing repeat recovery work on later boots.
- GAMES starts with local filesystem work; runtime integrity is wanted from
  `sysinit.target` and is ordered only on the storage it actually needs.
- Pass 7 shared catalog batching remains. The game-launch regression wrapper
  no longer depends on an absent bezel generator or removed generated header;
  it tests the current launcher behavior.
- Existing controller, media, Parent Center and UI behavior is retained by
  the source regression suite. No kernel, bootloader or partition geometry
  was changed.
- The alternative wireless selector and fallback remain pending physical
  validation. The image includes the stock RTL8188EU module, but the running
  Green module and stock-driver scan/connect/DHCP reliability are unknown.
- On-demand policy no longer resets a saved enabled preference to off. It
  waits for ConnMan Wi-Fi technology, applies the saved state and confirms
  `Powered` before the service reports ready; technology and power waits are
  bounded by a 20 s service timeout. A marker recovery with no Wi-Fi
  technology now fails explicitly instead of appearing ready.
- The failed UI candidate treated an unknown ConnMan power reading as a hard
  error and returned before dispatching the enable request. The current fix
  separates uninitialized, initializing, ready and failed states, starts the
  systemd transaction asynchronously with a 30 s bound, queues an enable
  request during startup, and confirms power changes before saving preference.
  Status reads and power commands are bounded. A replayed explicit recovery
  marker whose completion ID exists now restores services for the new boot
  before retrying marker consumption.
- The current ARM64 UI records raw controller input, mapped action, toggle
  callback decisions, both systemd start stages and exit statuses, radio
  command status and ConnMan probe state in a bounded, fsynced offline log at
  `/storage/.kiddos-diagnostics/wifi-control.log` and the system journal.
  Home and Parent Center now share one power-state formatter.
- Packaging regression tests reject UI hashes that differ between the update
  payload, SYSTEM embedded runtime and immutable runtime inventory. The
  packaging root cause was that the exporter accepted the external UI and
  SYSTEM independently; runtime integrity then correctly restored the older
  embedded UI. The update extractor also dropped executable mode bits, which
  could make runtime integrity reject otherwise matching files. Export now
  checks the compiled UI against SYSTEM and its inventory, records file modes,
  and update application checks the actual extracted SYSTEM/UI pair before
  backup or commit. The corrected package rebuilds only SYSTEM and the update
  ZIP; its kernel, bootloader and partition layout are unchanged.
- The failed-boot diagnostic directory contains no SDL/UI phase timing
  markers. It does contain a 00:49 recovery invocation with a matching
  completion record and a later snapshot of inactive network services. That
  record is separate from the reported marker-free UI failure, so it cannot
  supply a clean-boot timing or split the 3.506 s UI interval.
- Parent Center lists saved networks without issuing a scan while Wi-Fi is
  off. The UI now timestamps SDL library startup, renderer creation, Home and
  controller icon setup, Parent Center icons, font setup, and text/theme
  setup. Existing catalog-worker and real Home-frame markers remain.
- Pass 6 branding remains in the payload: no vendor logo, native KiddOS
  shutdown logo, bootloader-only logo profile, and no artificial splash wait.

## Validation

- `systemd-analyze verify` passed against the extracted assembled SYSTEM unit
  graph with no ordering cycle and no deleted startup job.
- The prior Pass 8 25-command suite remains passed. This pass also passed the
  Wi-Fi on-demand, recovery replay, runtime integrity, deferred swap,
  first-boot/storage, journal, boot argument/logo, service audit, Parent Center,
  navigation, game-launch and Media Manager regressions. The `tools/tests`
  unittest suite passed 45 tests, including package mismatch rejection and
  executable mode preservation.
- Wi-Fi policy and Parent Center service-start tests passed, including a
  stopped ConnMan with no recovery marker, nonblocking firewall-first service
  activation, queued enable intent, async radio command, saved preference
  preservation, ConnMan readiness timeout and the Wi-Fi-off default.
- Offline recovery tests passed for both clean marker consumption and a
  still-present marker whose completion record already exists; replay restores
  services, then consumes the marker. A markerless boot makes no recovery
  service calls.
- Catalog batching/refresh, Parent Center menus, navigation, UI architecture,
  startup artwork, UI-only deployment and game-launch profile tests passed.
- CMake configure/build and the final ARM64 UI build passed. Packaging tests
  pass for coherent inputs and a deliberately mismatched UI bundle.
- The SYSTEM runtime-payload test confirms that the generated inventory and
  immutable fallback match the authoritative staged UI, and rejects a
  modified embedded copy. `kiddos_os_bundle` rejects a ZIP/runtime mismatch.
- The final image runtime inventory passed the real integrity verifier with
  17 entries. The packaging test confirmed the compiled ARM64 UI, embedded
  SYSTEM UI, inventory checksum, and ZIP runtime UI all have the same
  SHA-256, `efdcbffe61627a15b2b06af6cb0a6f3a0c90b9f7ba5136ebaa23d981197d7398`,
  and the same executable mode (`0755`).
- The SYSTEM payload was rebuilt from the prior Pass 8 SYSTEM with the pinned
  reproducible SquashFS options and `-repro-time 1796601600`; `unsquashfs -s`
  confirmed LZO, 512 KiB
  blocks, no xattrs and the expected exportable filesystem.
- The update ZIP retains the byte-identical KERNEL, accepted DTB, selected
  Extlinux configuration and existing non-UI runtime payloads. The selected
  Extlinux command line and decoded DTB both retain `loglevel=4`. The bundle
  contains no bootloader sectors, raw image, partition table, STORAGE or GAMES
  media data, so applying it does not write the bootloader or user partitions.
- The 9.882 s result, successful multiple physical cold boots, working
  on-demand Wi-Fi, successful command-line update and matching installed UI
  checksum are user-reported physical validation. Exact boot count and
  detailed Wi-Fi/driver test results were not supplied. The earlier 10.417 s
  preliminary result had emergency recovery active, and the older failed
  Wi-Fi attempt ran a different embedded UI.

The complete service and inherited-unit review is in
[SERVICE-AUDIT.md](SERVICE-AUDIT.md). Wireless behavior and the Green-only
driver validation gate are documented in
[WIRELESS-ARCHITECTURE.md](../../docs/WIRELESS-ARCHITECTURE.md).

## Remaining bottlenecks and physical work

The fastest measured Home time is 9.882 s. The immediate benchmark is a
repeatable marker-free cold boot with a full phase trace. Confirm whether the
recovery marker was active during the latest milestone, then record
`local-fs.target`, integrity start/finish, hardware readiness, application
entry, SDL subphases, catalog completion and the first real Home frame. SDL
initialization is the largest measured application subphase at 1.557 s.

The user reports multiple successful physical cold boots, working on-demand
Wi-Fi, command-line updating and correct boot/shutdown branding. A five-boot
count was not supplied. Remaining physical checks include five consecutive
cold boots with recorded timings, shutdown and power-on, all four media
categories, game/controller operation, save/resume, detailed Wi-Fi
scan/connect/DHCP/reconnect/off/on and authorized SSH results, and explicit
offline recovery. The stock RTL8188EU driver must pass its test matrix before
the Aircrack selection or fallback is retired. Green is the only authorized
device; Blue and Purple were not accessed.

## Update artifact

- ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass8-wifi-on-demand-fix-green/kiddos-os-update.zip`
- SHA-256: `2b9a8a649e2ef4e419c2694e4f25fa679969dec5a811da5723819236b660e452`
- SYSTEM payload SHA-256: `74ef8f9697093621420fe4866583bfe140bc14032aed4746b48cf1263b24fc08`
- Compiled, embedded, inventory and ZIP UI SHA-256: `efdcbffe61627a15b2b06af6cb0a6f3a0c90b9f7ba5136ebaa23d981197d7398`
- Update bundle format: `kiddos-os-update-v2`, with SYSTEM/UI coherence metadata
- Payload count: 13
- The earlier mismatched ZIP is preserved as `kiddos-os-update-inconsistent-ui-v1.zip`; the intermediate mode-invalid v2 ZIP is preserved as `kiddos-os-update-mode-invalid-v2.zip` alongside the corrected archive.
- Recovery images: previous verified Pass 4 and Pass 5 images retained

## Overnight profiling candidate

The corrected physical Pass 8 checkpoint is preserved unchanged at the ZIP
and SYSTEM paths above. Its UI remains `efdcbf…`. The new candidate is a
profiling-only update built from that exact SYSTEM; it changes no systemd
units, kernel, bootloader, DTB, boot arguments, wireless policy, partition
geometry, or media payload. Its ARM64 UI keeps the validated SDL video,
joystick and event initialization flags and adds monotonic boundaries for
`SDL_Init`, PNG/JPEG/TTF initialization, joystick probing, window and renderer
creation, catalog join, Home artwork, first-frame setup, drawing and
presentation. These markers separate the 1.557 s aggregate SDL/library phase
without changing the Home completion definition.

No new physical timing is claimed. SSH authentication to Green failed during
this investigation, and the only locally visible GAMES device was a loop
template, which was not treated as Green. Therefore the supplied **9.882 s**
baseline remains the performance result; the profiling candidate must be
measured on Green before any speed change is accepted. The 3.363 s
pre-application userspace interval cannot be split with the available Green
logs. The existing service graph retains its mandatory integrity, hardware,
udev, journal, storage and recovery gates. No service was removed based on
`systemd-analyze blame` alone.

The target ARM UI's ELF dependency table includes SDL2, SDL2_image, SDL2_ttf,
libstdc++, libc, libm and libgcc_s. SDL2 itself has a `libasound` dependency,
but the UI does not request `SDL_INIT_AUDIO`; removing or changing that
dependency without a Green trace could affect platform compatibility. Kernel
and initramfs remain pinned. No evidence isolated an unnecessary kernel probe
or bootloader delay, so the potential saving from rebuilding that legacy
kernel is unproven and the risk to DRM handoff, storage, controls and Wi-Fi is
not justified in this pass.

The Linux `kiddos-update` host command was added as a thin frontend to the
existing guarded installer. It requires an explicit removable `/dev` disk,
validates the bundle before touching mounts, defaults to a STORAGE backup,
and delegates identity checks, rollback, payload verification, flush and safe
eject to the existing installer. Five mock-device tests pass. It has not been
used on Green.

- Candidate ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass8-sdl-startup-profile-candidate/kiddos-os-update.zip`
- Candidate ZIP SHA-256: `c47df0e881326fa4e79b2903cce617b2a123b910b341e7211351f9d700384348`
- Candidate SYSTEM SHA-256: `5ef52d260bfdcfd65281dd3cf2cecd6b433b4cfd4616d0a5ad52c53c2a4a27d2`
- Candidate compiled, embedded, inventory and ZIP UI SHA-256: `aee28970f4e817982ad241d2be26bfaaf4ad9eb1c4a6e6609e7d436a82c8431b`
- Candidate validation: ARM64 compile, 50 tools tests, 23 Wi-Fi service tests, artwork and SDL timing contracts, recovery tests, runtime inventory repair, bundle coherence, and extracted SYSTEM systemd verification passed.
- Physical status: not installed or tested on Green.

## Pass 9 candidate

The user-supplied Pass 9 baseline is the latest measured result:

| Phase | Baseline | Pass 9 candidate result |
|---|---:|---|
| Kernel/initramfs | 3.611 s | Not remeasured |
| Systemd userspace | 6.194 s | Not remeasured |
| Total systemd startup | 9.805 s | Not remeasured |
| Application entry | 6.867 s | Not remeasured |
| First interactive Home | 9.887 s | Not remeasured |
| Runtime integrity | 2.121 s, starts 0.946 s into userspace | Verifier unchanged; no Green trace |
| SDL initialization | 1.549 s combined video/joystick call | Split phase timestamps added; no Green trace |
| Parent Center icons | 49 ms before Home | Deferred until Parent Center entry; expected 49 ms off Home path |
| First loop setup | 417 ms from loop-ready to draw-start | Subphases logged; initial battery sysfs read overlaps UI setup |
| Catalog | 1.443 s, overlaps UI initialization | Existing asynchronous scan retained |

Pass 9 makes three targeted UI changes. Parent Center icons are decoded only
when that screen opens, moving the previously measured 49 ms off the Home
path. The first battery probe starts at application entry and runs alongside
catalog/UI initialization; its result is joined before the first Home frame,
so the battery indicator is populated before presentation. The first input,
playback, catalog-refresh, status-poll and state-publish sections now have
separate monotonic timestamps to identify any remaining part of the 417 ms
interval.

The Home selection-frame rasterizer replaces square-root distance checks with
an equivalent squared-distance comparison. A full 358 by 320, 4x supersample
coverage regression test confirms the generated border coverage is identical
to the previous implementation. The ARM64 UI compiled with the existing
Cortex-A35 `-O2` flags. This host regression proves pixel coverage, not a
Green timing improvement.

The UI still initializes video, events (as part of SDL video), and joystick
input; it does not initialize SDL audio. The pinned SDL 2.30.3 build enables
X11, Wayland and KMSDRM. The KiddOS unit supplies no X11/Wayland session
environment, making KMSDRM the likely active driver, but SSH access failed so
the selected Green driver could not be observed. The candidate records
`SDL_GetCurrentVideoDriver()` and separate video/joystick durations. It does
not force a video backend or change SDL's KMSDRM/DRM ownership.

The runtime-integrity implementation and systemd dependencies are unchanged.
SHA-256 validation, authorized UI updates, repair, factory fallback and the
same-size tampering checks remain active before the UI and hardware runtime
are launched. Host integrity tests completed in 42–44 ms in this run; those
host figures are functional-test timings only and are not comparable to
Green's 2.121 s result. No service was removed or reordered. This preserves
the Pass 8 early-integrity ordering, on-demand Wi-Fi, recovery marker, journal
storage, shutdown path and ordering-cycle fix.

Green rejected the available SSH key (`Permission denied`); STORAGE was not
mounted locally, and the visible loop-backed GAMES volume was not treated as
Green. Therefore no Pass 9 cold-boot improvement, SDL backend identity,
runtime-integrity timing, Wi-Fi result, game/media result or shutdown result
is claimed. The candidate is ready for non-destructive update and physical
measurement. The supplied 9.887 s remains the only Pass 9 timing baseline;
the 7–8 s target is not yet reached.

### Pass 9 artifacts and rollback

- Update ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass9-green/kiddos-os-update.zip`
- ZIP SHA-256: `2594c88ac64a9f5f21dd6141150da95ae16bdc1e4426f5b104a95c2f0e25ca77`
- SYSTEM SHA-256: `4f30951a95db218ad4d6030b8a38fdbb9ec95a384072a2176d2618c35fb11a5b`
- Compiled, embedded, inventory and ZIP UI SHA-256: `6edc2dbf808afbc6f30ff317afb061b27b95b05c9ce572e1bc34ee8bb57d3ea9`
- ZIP payload validation: all 13 files passed `unzip -t`; runtime UI mode is `0755`; compiled, SYSTEM-embedded, inventory and ZIP UI bytes match.
- Boot assets: KERNEL, accepted DTB, Extlinux configurations, logo, kernel checksum and other runtime payloads match the retained Pass 8 update. The selected Green Extlinux configuration and the accepted DTB both retain `loglevel=4`. No partition table or user media is included.

Install with the guarded updater after confirming the host's removable SD
device path:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass9-green/kiddos-os-update.zip
```

To roll back, run the same command with the retained Pass 8 ZIP:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass8-wifi-on-demand-fix-green/kiddos-os-update.zip
```

Both commands use the existing verified installer, default STORAGE backup,
payload checks, identity checks, readback verification, flush and safe eject.
The Pass 9 ZIP does not write raw SD sectors, the partition table, STORAGE,
or media files.

## Pass 10 candidate

Green's supplied pre-change measurements are the Pass 10 baseline. The
candidate has not been installed on Green, so every post-change timing remains
unmeasured.

| Phase | Before Pass 10, Green | Pass 10 candidate |
|---|---:|---|
| Kernel startup | 3.613 s | Not measured |
| Systemd userspace | 6.374 s | Not measured |
| First interactive Home | 10.010 s | Not measured |
| Runtime integrity | 2.231 s | Not measured; still full SHA-256 verification of 18 SYSTEM files |
| Application entry | 7.040 s | Not measured |
| SDL video initialization | 1.395 s, KMSDRM | No SDL/backend change |
| SDL joystick initialization | 0.087 s | No SDL/backend change |
| First Home draw | 0.468 s | No first-frame rendering change |

### Changes and likely critical-path effects

The UI now resolves immutable artwork in `/usr/share/kiddos/ui-assets` and
uses the SYSTEM Wi-Fi helper. The Home launcher and hardware service execute
SYSTEM files. Hardware no longer needs GAMES mounted; runtime integrity needs
only STORAGE and still runs before hardware/Home. GAMES remains required for
catalogs and user media.

Pass 10 removes runtime copies from fresh GAMES templates and omits the
duplicate `runtime/` payload from bundle v3. During an update, the installer
removes only release-matched legacy files after host backup; it leaves changed
and unknown files. No user media or state paths change. An empty `.kiddos`
folder remains as the Media Manager card marker.
Fresh-card provisioning also stops copying the factory Gambatte core into
`/storage/cores`; the SYSTEM copy is the fallback and user-installed STORAGE
cores retain precedence. Existing STORAGE cores are left untouched.

The 2.231 s integrity measurement is not assumed to disappear. The new
verifier still SHA-256 checks every managed executable and asset from SYSTEM
before use; it no longer checks/repairs mutable GAMES factory copies. The
service can start without waiting for GAMES, and the app no longer opens its
factory icons from GAMES. Green timing must show how much these changes affect
the critical path and whether SYSTEM decompression offsets any saved I/O.

KMSDRM is confirmed on Green at 1.395 s SDL video initialization. Pass 10
keeps SDL and its graphics backend unchanged; there is no evidence that
forcing KMSDRM explicitly or replacing SDL would reduce that cost while
preserving the required display fallback. The measured 0.468 s first draw is
also unchanged by this architecture pass.

Source review confirms the frontend calls `SDL_Init(SDL_INIT_VIDEO)`, then
`SDL_InitSubSystem(SDL_INIT_JOYSTICK)`. It does not explicitly initialize SDL
audio, game-controller or timer subsystems at Home startup; media audio
continues through the existing playback path. The reported 1.395 s is inside
SDL's video initialization call. Current markers do not separate DRM device
and connector discovery, GBM, or EGL/Mali setup, so the available evidence
does not justify changing backend selection or graphics ownership. Fine-grain
KMSDRM profiling and any timing result require Green.

### Validation

- ARM64 frontend build completed; compiled UI SHA-256 is
  `93447e55aac10cb396520e8a39382e0953152ba8a69fa50176c9a49a293cc792`.
- SYSTEM runtime inventory contains 18 direct files; all paths, file modes,
  sizes and hashes agree with the staged files.
- `systemd-analyze verify` passed against the assembled Pass 10 SYSTEM root;
  no ordering cycle or missing startup job was reported.
- Pass 8 v2 and Pass 10 v3 bundle compatibility, migration allowlist,
  rollback, media/settings preservation, path safety and SYSTEM coherence
  regression tests passed.
- Full runtime integrity tests still cover v1 repair/authorized rollback;
  Pass 10's v2 test rejects missing/corrupt SYSTEM files and validates
  authorized UI overrides.
- Only SYSTEM and the non-destructive update ZIP were rebuilt; no whole-disk
  image was assembled or flashed. All seven non-SYSTEM boot payloads match
  the retained Pass 8 package byte-for-byte, including the pinned kernel,
  accepted DTB, extlinux arguments with `loglevel=4`, and boot artwork. No
  bootloader payload is included in the update. On-demand Wi-Fi, recovery
  marker, firewall and shutdown branding remain unchanged.

Green rejected SSH authentication during this pass. The candidate therefore
has no physical boot, Wi-Fi, controller, game, media, save/resume or shutdown
result. The 7–8 s target is not claimed as achieved. Five consecutive cold
boots and a shutdown/power-on cycle remain required before calling this a
stable performance milestone.

### Pass 10 package and rollback

- Update ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10-green/kiddos-os-update.zip`
- ZIP SHA-256: `eab358c8f39e1cea725d3bb83010e6ec02ed36de2352c93d46f8b53a1707c4f8`
- SYSTEM SHA-256: `0ea19311dddb0758c2f42341ce627f46e2480da103af8cc461f06687b4adad3d`
- Compiled and SYSTEM-inventory UI SHA-256: `93447e55aac10cb396520e8a39382e0953152ba8a69fa50176c9a49a293cc792`
- Update bundle format: `kiddos-os-update-v3`, containing boot files and SYSTEM, without duplicated runtime executables/assets.
- Archive validation: `unzip -t` passed; all manifest payload checksums and executable modes passed.
- The v3 bundle carries only boot files and SYSTEM; it contains no duplicate
  `runtime/kiddos-ui` or hardware executable payload.

Install with the guarded host updater:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10-green/kiddos-os-update.zip
```

Rollback to the retained Pass 8 package with:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass8-wifi-on-demand-fix-green/kiddos-os-update.zip
```

The updater is non-destructive to media and settings and retains host-side
rollback copies. Green has not yet received either command during Pass 10;
physical installation and the subsequent cold-boot checks remain outstanding.

## Pass 10.1 gameplay overlay correction

Green's latest supplied Pass 10 measurements are:

| Phase | Pass 10 on Green | Pass 10.1 candidate |
|---|---:|---|
| Kernel startup | 3.578 s | Not measured |
| Systemd userspace | 6.046 s | Not measured |
| Total systemd startup | 9.624 s | Not measured |
| First genuinely interactive Home | 9.755 s | Not measured |

This correction changes the frontend game-launch path and adds one 72,544-byte
shared object to SYSTEM. It does not change systemd dependencies, the kernel,
boot arguments, startup services or Home initialization. No boot-time saving
is expected or claimed.

### Root cause

Pass 10.1 changed the library lookup to SYSTEM but did not remove the
`GameControlCardSession` enable-marker gate. Its constructor still required
either `/storage/.config/kiddos/diagnostics/game-system-overlay` or
`/storage/roms/.kiddos/experimental-game-system-overlay`, as well as a
readable hook and absence of the explicit disable marker. The builder created
the GAMES marker only when `KIDDOS_TEST_GAME_OVERLAY=1`; normal Pass 10.1
production builds did not set that flag. The constructor therefore returned
disabled before `configureChild()` ran, so RetroArch inherited neither
`LD_PRELOAD` nor `KIDDOS_CONTROL_CARD`. The library's presence in SYSTEM was
not enough.

Green's physical inspection confirms the failure was before rendering:
RetroArch had no KiddOS mapping or overlay environment while a game was
running. Green also confirmed volume and brightness still changed hardware
values and Hold Select still worked. Those paths do not depend on the themed
hook. The user supplied these observations; no Pass 10.2 hardware result is
claimed.

The Hold Select exit ring is generated into `/tmp` and configured through
RetroArch's ordinary overlay profile; it does not use the preloaded hook.
Movie/TV overlays use MPV IPC, and music, Home and Parent Center controls use
their existing UI rendering paths. Theme palette and card geometry are
unchanged.

### Correction and validation

Pass 10.1 resolves the hook from `/usr/lib/kiddos/libkiddos-system-overlay.so`.
Its assembly reproducibly compiles the AArch64 library into SYSTEM and records
it in the integrity inventory, but the leftover marker gate made that fix
insufficient. This is why the earlier passing host tests did not catch the
physical failure: they checked path and preload composition, not a process
launched through the production session without an experimental marker.

Pass 10.2 removes all marker-based activation requirements. The session is
enabled whenever the SYSTEM library is readable; stale enable or disable
markers have no effect. `KIDDOS_TEST_GAME_OVERLAY` and special GAMES marker
provisioning are removed from production and overlay-update build paths.
`GameControlCardSession` logs activation/skip reason, selected
library, IPC card path and child environment setup. On the first control
event, GameLauncher checks the RetroArch process map. If the library is not
mapped, it clears the card and falls back to RetroArch `SHOW_MSG`.

The v3 bundle still has no duplicate executable payload and removes an old
GAMES hook only when its bytes, size and mode match the recorded Pass 8
themed-overlay build. Unknown or modified GAMES files and all user data
remain.

The new hook build matches the retained ARM64 artifact byte-for-byte
(`22f9c9b18ccb91876e1d0148f1babf0be008766d4cdbdcdc09ed61473fedac4f`). The
frontend compiled as AArch64. Pass 10.1 host tests covered direct SYSTEM path
resolution and preload composition, but did not launch a representative child
through the production session without an experimental marker. Pass 10.2 adds
that process-level integration check.

### Pass 10.1 package and host validation

- Update ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10.1-green/kiddos-os-update.zip`
- ZIP SHA-256: `5a99c27b7d6f468e0d27348930ffe8001e7f71f750359e7c1e8ea293d7611641`
- SYSTEM SHA-256: `1033eccb08646c9028f9f22c8f329cb94805cf539994ca58d050970fb35fb950`
- Compiled UI, SYSTEM UI, and runtime-inventory UI SHA-256: `67b2089833904248729172131de11fa517350f48fcaba0322a321687add0a50b`
- Compiled SYSTEM overlay hook, SYSTEM hook, and inventory hook SHA-256: `22f9c9b18ccb91876e1d0148f1babf0be008766d4cdbdcdc09ed61473fedac4f`
- Bundle format: v3, 9 boot payloads, no duplicated GAMES runtime payload.
- `unzip -t`, all 9 payload SHA-256 and mode checks, embedded UI/hook inventory checks,
  and Pass 10 kernel/DTB/boot configuration comparisons passed.
- The assembled SYSTEM inventory contains 19 direct records. Runtime integrity,
  authorized override fallback, corruption detection, package compatibility,
  and `systemd-analyze verify` passed on the host.
- The full Python tools suite passed (55 tests). Gameplay overlay injection,
  game launch/theme/save progress, Hold Select policy and 720x720 frame render,
  movie/TV playback controls, music workflow, Parent Center and Wi-Fi host tests
  passed.

Install on Green with the guarded updater:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10.1-green/kiddos-os-update.zip
```

To return to the preceding Pass 10 system image:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10-green/kiddos-os-update.zip
```

Subsequent physical Green testing of Pass 10.1 confirmed the library file was
present but absent from RetroArch's process maps and environment. Volume and
brightness changed actual hardware values, Hold Select worked, and games
launched normally, but themed volume/brightness cards did not appear. Pass
10.1 therefore did not resolve the regression. The user-supplied Pass 10
timing remains the latest measured performance result; Pass 10.1 boot timing
was not measured in this task.

## Pass 10.2 gameplay overlay activation

### Confirmed cause

Pass 10.1 changed the library path but left an opt-in condition in
`GameControlCardSession`. Session creation required a readable hook, no
explicit disable marker, and either a STORAGE diagnostics enable marker or
the old `.kiddos/experimental-game-system-overlay` GAMES marker. The image
builder wrote that GAMES marker only under `KIDDOS_TEST_GAME_OVERLAY=1`.
Normal production builds did not set the flag. Without a separately created
enable marker, the session stayed disabled, never called its child environment
setup, and RetroArch received neither `LD_PRELOAD` nor `KIDDOS_CONTROL_CARD`.
This matches Green's supplied `/proc` evidence. The hook file itself and
hardware control path were not the cause.

### Implementation

Pass 10.2 enables the SYSTEM hook whenever it is readable; there are no
enable or disable markers. The test-only build flag and GAMES marker creation
were removed from the image builder and the overlay update script.
`GameLauncher` now calls the shared
`execWithGameControlOverlay()` helper, which configures `KIDDOS_CONTROL_CARD`
and prepends the SYSTEM hook to `LD_PRELOAD` while retaining existing entries.
The SYSTEM UI launcher and authorized override launcher continue to use
`exec` without clearing the environment.

The session logs default-on activation or skip reason, selected hook, IPC card
path, environment setup result and inherited preload status. On the first
control card, GameLauncher inspects RetroArch's `/proc/<pid>/maps`. If the hook
did not load, it logs that result, clears the themed card, and falls back to
RetroArch `SHOW_MSG`. Card placement, duration, rendered theme palette,
hardware control input and Hold Select behavior are unchanged. No boot,
kernel, systemd or splash changes were made.

### Host validation

- Process-level test uses the same production `GameControlCardSession` and
  `execWithGameControlOverlay()` helper. With no experimental flag or opt-in
  marker, a representative host child inherited the IPC path and two preload
  entries, mapped both host test shared objects, and read the themed-card
  payload. This does not substitute for checking the ARM64 overlay mapping on
  Green.
- Marker-free default activation passed.
- Production source/build contract tests confirm the SYSTEM path is selected,
  `KIDDOS_TEST_GAME_OVERLAY` is absent from production build scripts, runtime
  overrides still use the environment-preserving `exec` wrapper, and missing
  maps trigger the message fallback.
- The full Python tools suite passed (55 tests). Game launch/theme/save,
  Hold Select, system-control, movie/TV, media gamepad, Parent Center, Wi-Fi,
  direct SYSTEM inventory and authorized runtime integrity tests passed.
- AArch64 UI compilation passed. SYSTEM inventory validation and
  `systemd-analyze verify` passed; all 9 ZIP payload hashes and modes passed.
- The user reports physical Green validation of Pass 10.2: direct SYSTEM
  execution, non-destructive OS updating, working volume and brightness
  controls, visible themed gameplay overlays, and correct RetroArch preload
  and overlay IPC configuration. No Pass 10.2 boot timing was supplied.
- SSH access to Green (`192.168.0.153`) was denied by authentication in this
  session. The observations above are user-reported; this session did not
  independently inspect the device or repeat those checks.

### Pass 10.2 package

- Update ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10.2-green/kiddos-os-update.zip`
- ZIP SHA-256: `90511df13a751a55af8e3e64b151fa7c6a76e9efefe5dc46dd932641ca86eef8`
- SYSTEM SHA-256: `93562e4f063d13a52900aa95844248cfeba53da2eb0f9d45ad7913201dd4eca0`
- Compiled/SYSTEM/inventory UI SHA-256: `2e2a328f3abc54156e4d57ed8799f39fd5e630f2f57916c767e7a33a9049b2fc`
- SYSTEM runtime-inventory SHA-256: `6527d0e9afbe3cf5fc13ed44be2502f370ad03a5ed9ba6c5e4954b92c5aa4628`
- SYSTEM overlay hook SHA-256: `22f9c9b18ccb91876e1d0148f1babf0be008766d4cdbdcdc09ed61473fedac4f`
- Bundle: v3, 9 boot payloads plus manifest, no duplicated GAMES runtime.
- Kernel, DTB, boot arguments, logo, boot configuration and systemd units match
  Pass 10.1. Pass 10.1 and Pass 8 recovery ZIPs were rehashed and remain
  unchanged.

Install on Green with the guarded updater:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10.2-green/kiddos-os-update.zip
```

Rollback to the previous Pass 10.1 package:

```sh
sudo ./tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10.1-green/kiddos-os-update.zip
```

The user subsequently confirmed on Green that the production RetroArch
process uses the SYSTEM hook and overlay IPC, and that themed volume and
brightness cards are visible. This session could not independently inspect
Green because SSH authentication was denied. Save/resume, Wi-Fi, cold boot,
and shutdown results were not newly supplied for this checkpoint.

## Pass 11 integrity and graphics audit

### Baseline and result

The supplied best Home result remains **9.755 s** from kernel startup. The
supplied kernel result is approximately **3.55 s**, runtime integrity is
**1.985 s**, and SDL KMSDRM initialization is approximately **1.4 s**. This
pass produced no new hardware timing and claims no performance improvement.
Pass 10.2 was checkpointed on `main` at `9f17d42`; its recovery ZIP remains
unchanged.

### Runtime integrity decision

The pinned kernel contains a gzip-compressed initramfs. I extracted its cpio
archive and inspected the `init` script. Normal startup mounts `/flash/SYSTEM`
as the loop-mounted SquashFS root. The initramfs does not hash the installed
SYSTEM on normal startup and does not configure dm-verity. Its `md5sum` checks
apply to staged update KERNEL and SYSTEM files when an update is present.

The v3 updater validates the ZIP manifest and each payload before writing,
backs up required state, and checks installed readback. That protects the
update transaction. It does not protect against later bit corruption or
unauthorized edits to the FAT-resident SYSTEM image. SquashFS is read-only
after mount and catches structural or decompression failures, but it is not a
cryptographic authenticity check or a per-block hash tree. The boot path has
no trusted signed root hash.

The runtime verifier therefore keeps SHA-256 checking all 19 mandatory SYSTEM
runtime files before hardware and Home can execute. It also validates the
private STORAGE authorization manifest and hashes each allowed UI override
before exporting its path to the UI launcher. The override check remains
necessary even though normal UI execution uses SYSTEM. Metadata-only stamps
would miss same-size changes to SYSTEM contents while preserving SquashFS
metadata, so Pass 11 did not add one or remove any checks. Lower-cost
cryptographic verification needs a trusted boot root, such as signed boot
artifacts or dm-verity with a root hash anchored outside writable FAT. That
would change the pinned boot architecture and needs a separate design and
recovery plan.

### SDL KMSDRM and first-frame findings

The production SDL library contains KMSDRM and offscreen backend code; a
string scan found no X11 or Wayland backend markers. Green's measured backend
is KMSDRM. `openUI()` calls `SDL_Init(SDL_INIT_VIDEO)`; joystick initialization
is a separate later call, and audio is not initialized there. No
`SDL_VIDEODRIVER` is set by the Home service. SDL 2.30.3 source shows automatic
driver selection and KMSDRM probing. KMSDRM scans DRM devices, loads libdrm and
GBM symbols, and enumerates connectors and modes in video initialization.
GBM/EGL surface creation is deferred to window creation; the last supplied
window and renderer timings were 41 ms and 76 ms. The 1.4 s SDL phase has not
been split between backend probing, DRM enumeration, and library/device work.
Forcing `SDL_VIDEODRIVER=kmsdrm` is unbenchmarked and was not adopted because
it may remove SDL's fallback path.

Home already emits separate markers for first input polling, catalog refresh,
playback update, status polling, state publication, and drawing. Source review
shows the first loop includes controller/SDL event polling, a conditional
catalog refresh, battery sysfs reads, and Wi-Fi polling. Wi-Fi starts in the
`Uninitialized` page phase, so the first Home loop does not start networking or
run the ConnMan status query. Earlier traces measured 417 ms between first
loop readiness and draw start and 156 ms for the draw/presentation phase, but
did not identify the interval's internal cost. Without a Green trace from the
new phase markers, removing work risks hiding real status or catalog state;
Pass 11 made no UI behavior change.

SSH to Green (`192.168.0.153`) was denied by authentication. Source and host
validation continued, but KMSDRM subphase timings, first-frame phase timings,
and any cold-boot improvement require a physical Green measurement.

### Pass 11 package

The audit found no safe measured OS change under the pinned boot and
integrity requirements. The Pass 11 ZIP is therefore an independent copy of
the validated Pass 10.2 v3 bundle, with identical payloads and SHA-256. It is
provided for the requested path but is not a speed update; installing it does
not alter the OS. Do not treat the repeated package as new hardware
validation.

- ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass11-green/kiddos-os-update.zip`
- SHA-256: `90511df13a751a55af8e3e64b151fa7c6a76e9efefe5dc46dd932641ca86eef8`
- Pass 10.2 checkpoint ZIP SHA-256: `90511df13a751a55af8e3e64b151fa7c6a76e9efefe5dc46dd932641ca86eef8`
- Bundle format and payload set: v3, 9 boot payloads plus manifest; no GAMES runtime copies.
- No kernel, bootloader, DTB, systemd, integrity-verifier, or UI payload changed.

## Pass 12 — Green hardware experiments

A Green boot captured during this pass reached the first genuinely interactive
Home frame at **9.543 s** from kernel startup. `systemd-analyze time` reported
kernel **3.555 s**, userspace **6.264 s**, total **9.820 s**, with `kiddos.target`
reached at 9.483 s. The single 9.543 s sample is 212 ms below the Pass 10.2
reported 9.755 s, but does not establish a repeatable improvement. No reboot
was performed during the experiments.

Measured critical chain:

```text
kiddos-home.service                 +23 ms
└─kiddos-hardware.service @3.012 s +15 ms
  └─systemd-udev-trigger.service @2.275 s +729 ms
```

Runtime integrity was not on this displayed Home chain. Its actual service
window was 4.499–6.511 s after kernel startup (**2.012 s**), while the
verifier operation timer reported **184 ms**. A five-run Green microbenchmark
of Python startup with the verifier standard-library imports took
**350.76–361.26 ms** (median **357.33 ms**). That does not explain the entire
service interval. The service had completed about 3.0 s before the first Home
frame. Integrity checks remain mandatory and unchanged.

### SDL KMSDRM experiments

Five warm Home service restarts were measured for each setting. Both automatic
and forced selection used KMSDRM; these are not cold-boot samples.

| Setting | SDL_Init samples | min / median / max | Application entry to interactive Home samples | min / median / max |
|---|---|---:|---|---:|
| Automatic | 141, 135, 118, 146, 148 ms | 118 / 141 / 148 ms | 838, 831, 812, 864, 891 ms | 812 / 838 / 891 ms |
| Forced KMSDRM | 153, 139, 134, 128, 144 ms | 128 / 139 / 153 ms | 897, 846, 827, 838, 838 ms | 827 / 838 / 897 ms |

SDL medians differ by 2 ms and Home medians are equal, with overlapping
ranges. The explicit override was removed and automatic selection restored.
The one cold sample had SDL initialization at **1.388 s**; it does not show
that backend selection can reliably remove that cost.

A bounded warm syscall trace opened `/dev/dri/card0` and observed repeated
DRM resource, connector and property queries during probing and video setup.
Recorded DRM ioctls completed in tens to hundreds of microseconds. A separate
selected-syscall summary counted 53 ioctls totaling 2.128 ms; file opens
totaled 33.935 ms and metadata calls 17.560 ms. No long DRM ioctl or polling
wait appeared. Tracing perturbed startup (traced SDL_Init was 664 ms), so
trace timings are diagnostic only. The evidence does not isolate the cold
1.388 s interval to connector enumeration; library/driver initialization and
cold file-cache effects remain unresolved.

### Home first-frame measurements

The boot entered the application at **6.741 s** and presented the first
interactive frame at **9.543 s**. Cold phases: SDL video **1.388 s**, joystick
**81 ms**, window **61 ms**, renderer **76 ms**, Home controls **111 ms**, fonts
**20 ms**, text/theme **254 ms**, and Home artwork **316 ms**. Catalog work was
about **1.45 s** and overlapped UI initialization.

The first loop took **91 ms** from loop-ready to input-poll-ready. Drawing
started 96 ms after loop readiness and completed **360 ms** later; warm first
draws were about 120 ms. No Home work was removed and no incomplete screen
was counted as interactive.

### Decision

No source or service optimization passed the evidence threshold. Explicit
KMSDRM selection had no measured gain, runtime integrity finished outside the
displayed Home critical chain, and the cold draw cost is not tied to a
specific blocking operation. No system payload changed, so no new update ZIP
was built. The Pass 10.2 recovery ZIP remains the rollback checkpoint at
SHA-256 `90511df13a751a55af8e3e64b151fa7c6a76e9efefe5dc46dd932641ca86eef8`.

Outstanding work: repeated physical cold-boot samples and a trace that
isolates cold SDL/EGL initialization and first texture upload without
materially perturbing them. Overlay, media, Wi-Fi, save and shutdown were not
retested because no functional changes were made; Pass 10.2 Green validation
remains the applicable checkpoint.

## Pass 13 — CPU scaling, SYSTEM storage and Wi-Fi state work

### Preserved startup baseline

The six supplied Pass 10.2 physical cold-boot samples remain the performance
baseline. First genuinely interactive Home was **9.809, 9.862, 9.627, 9.711,
9.740 and 9.890 s** from kernel entry: median **9.775 s**, minimum **9.627 s**,
maximum **9.890 s**, range **263 ms**. No Pass 13 candidate was installed for a
cold-boot run, so these values are not presented as post-change measurements.
The UI and Wi-Fi code changes do not change kernel, initramfs, units, startup
ordering or boot arguments.

### Green CPU frequency experiment

Read-only inspection on Green confirmed Linux **4.4.189**, `cpufreq-dt`, one
policy covering CPUs **0–3**, all four cores online, stock policy limits
**1.008–1.296 GHz**, and the normal `ondemand` governor. The advertised governors
were `interactive`, `conservative`, `userspace`, `powersave`, `ondemand`,
`performance` and `schedutil`. Early-boot frequency transitions were not
sampled: adding a boot-path sampler would perturb the path under investigation.
During five warm Home service restarts with `ondemand`, 100 ms policy samples
reached the stock 1.296 GHz maximum in every trial.

The reversible `performance` test kept the same stock minimum and maximum and
restored `ondemand` after the test. Application-entry-to-interactive-Home
samples were:

| Governor | Samples (ms) | Min / median / max |
|---|---|---:|
| `ondemand` | 820, 836, 817, 815, 822 | 815 / 820 / 836 |
| `performance` | 832, 796, 801, 841, 813 | 796 / 813 / 841 |

The median difference was **7 ms** and the ranges overlap by 21 ms. That is no
reliable gain. The policy was restored to `ondemand`; Green was later read back
at 1.200 GHz with the same 1.008–1.296 GHz limits. Thermal samples were about
57–59 °C before the short trials and rose to about 65.4 °C afterward. No
overclock, voltage-table change, thermal-control change or persistent governor
unit was made. A temporary boot performance policy is not justified by these
results.

### SYSTEM SquashFS and cold storage

The preserved SYSTEM is **1,118,568,448 bytes** and uses LZO `lzo1x_999`, level
9, 512 KiB blocks, fragments and no tailends. The build uses the same fixed
`mksquashfs` command and reproducible timestamp as the Pass 10.2 image. Green's
boot partition is 2.0 GiB with about 950.3 MiB free at inspection; no partition
layout or capacity change was attempted.

I mounted small, temporary SquashFS probes on Green using its actual 4.4.189
kernel and read back each payload. Gzip and LZO mounted and verified. LZ4, XZ,
Zstandard and LZMA were rejected by that kernel. These probes establish kernel
support only; they do not measure full-image startup performance. No candidate
SYSTEM image, alternate block size, cache-drop run, raw partition read
benchmark or file-ordering experiment was performed. The Pass 10.2 LZO image is
therefore retained. The host's broader `mksquashfs` compressor list is not
evidence of Green kernel support.

### Cold graphics path

The established cold video initialization measurement is about **1.449 s** on
KMSDRM, while warm initialization is about **141 ms**. Pass 12's traced warm
DRM operations completed in microseconds to hundreds of microseconds and its
selected ioctl sum was **2.128 ms**; the trace itself changed SDL startup and
was not used as a normal timing. Automatic backend selection remains in place.
Pass 13 did not isolate the remaining cold gap into dynamic-linker cache misses,
Mali/EGL initialization or hardware readiness. That causal split remains open;
no SDL or graphics-stack change is claimed.

### Wi-Fi work and startup impact

Wi-Fi status and scan work now starts only after Parent Center requests
networking. The normal cold-boot path remains Wi-Fi-off and unchanged. Host
tests cover the asynchronous state stream and state transitions; the updated
event monitor was also run read-only on Green and emitted ConnMan readiness and
an online/powered state without exposing the SSID. No radio toggle, service
restart, reboot or cold boot was used for this probe. The Pass 13 image has not
been installed on Green, so no Pass 13 physical Wi-Fi UX or startup timing is
claimed. The Pass 10.2 six-run startup baseline remains the before/after
comparison; no measurable boot-time gain was established.

### Remaining performance work

The largest known cold-only interval remains SDL KMSDRM/video startup. The
available warm CPU results rule out a material governor benefit in that test,
but cannot partition the cold graphics cost. A meaningful next measurement
needs a low-overhead cold library/driver trace or a candidate comparison with
repeated physical cold boots. Do not infer a 7–8 s result from the warm numbers.

### Pass 13 update package

The Wi-Fi behavior update is a v3 non-destructive bundle at
`/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass13-wifi-green/kiddos-os-update.zip`
with SHA-256
`0f551667bc8b432facb7733770d95e0078a4227eef85e3d926b1e24db2935b2f`.
Its SYSTEM payload is 1,118,584,832 bytes; the compiled and SYSTEM-embedded
UI SHA-256 is
`e423c581af0e139687097fa81842dac3020d1a9026483f3108233921a88126a0`.
All nine payloads passed manifest SHA-256, size, ZIP CRC and mode checks.
The image was not installed on Green, so this package has no post-change
cold-boot or physical Wi-Fi interaction result.

Install from Linux with:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass13-wifi-green/kiddos-os-update.zip
```

Rollback to the preserved Pass 10.2 checkpoint with:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-boot-optimization-pass10.2-green/kiddos-os-update.zip
```

## Pass 15 — Wi-Fi media continuity; boot investigation unchanged

Pass 15 retains the Pass 13 six-cold-boot performance baseline carried
through Pass 14: **9.809, 9.862, 9.627, 9.711, 9.740 and 9.890 s** from kernel
entry to a genuinely interactive Home frame. The median is **9.775 s**, the
minimum **9.627 s**, maximum **9.890 s**, and range **263 ms**. Green physically
exercised the first Pass 15 candidate, but no new cold-boot timing series was
reported; these remain the measured baseline, not after-change results.

| Known baseline phase | Min / median / max | Evidence and limit |
|---|---:|---|
| Kernel and initramfs | 3.560 / 3.570 / 3.597 s | Six recorded startup summaries; the pinned kernel and boot path are unchanged. |
| systemd userspace | 6.040 / 6.103 / 6.210 s | Six startup summaries; this interval overlaps some application work. |
| Pre-application userspace | 3.112 / 3.222 / 3.396 s | Kernel-relative app-entry markers. Runtime integrity's approximately 2 s systemd service window includes work outside its measured 184 ms verifier execution and is not entirely on the observed Home critical chain. |
| Application startup | 2.923 / 2.955 / 3.088 s | App entry to interactive Home; includes cold SDL/KMSDRM work and first-frame preparation. UI initialization and catalog discovery overlap. |
| SDL cold video initialization | 1.401 / 1.449 / 1.463 s | Prior Green cold measurements. Warm service restarts were about 141 ms; prior syscall tracing perturbed the measurement. |
| First Home draw | 144 / 177 / 307 ms | Prior Green draw-start to presentation measurements; this is not the entire application interval. |
| Interactive Home | 9.627 / 9.775 / 9.890 s | Six physical cold boots, kernel-relative rather than power-on time. |

### Pass 15 experiments and decision

The initial Pass 15 performance investigation could not reach Green, so no
live CPU, storage, graphics, systemd or radio experiment was made at that
time. A later read-only SSH check confirmed the expected Green hostname and
queried ConnMan without changing radio or service state. No reboot, Wi-Fi
toggle or service change was attempted. The already collected Green CPU experiment
compared stock `ondemand` and `performance` policies over five warm launches:
Home medians differed by 7 ms with overlapping 815–836 ms and 796–841 ms
ranges. The performance policy was restored; this does not justify a boot
governor change. The actual 4.4.189 kernel accepted LZO and gzip SquashFS
probes and rejected LZ4, XZ, Zstandard and LZMA. No full-image timing result
supports a different compressor or block size. The existing reproducible LZO
SYSTEM and automatic KMSDRM backend remain.

The Pass 15 changes run after Home is already interactive and add no startup
services, boot waits, or normal-boot Wi-Fi initialization. No boot-time
improvement is claimed. Reaching the long-term under-5-second goal
would require reducing the measured roughly 3.57-second kernel/initramfs
floor and most of the remaining early userspace and cold graphics path. The
available experiments do not support achieving that safely with a governor,
compressor or backend flag change. A smaller result needs new controlled
Green measurements and likely a separately justified kernel/initramfs or
graphics architecture phase.

### Wi-Fi radio continuity

Source inspection found no radio-disable command in the game, movie, TV or
music launcher. The shared full-screen media transition did cancel an active
UI-owned ConnMan power command and monitor, then created a new Home UI without
re-observing actual ConnMan power. Pass 15 preserves the requested target
(including a pending toggle) and starts a monitor or restarts an interrupted
on-demand service transaction after the media child exits. ConnMan's actual
radio observation decides whether to dispatch a corrective enable or disable.
The never-initialized default-off state takes no action. This root cause is
source-level; physical confirmation of the reported radio-off behavior still
requires Green.

**Superseded after Green physical feedback:** the replayed-target correction
above was not sufficient. It could issue a stale enable/disable command and
could initiate scan/reconnect work on Home return. The current candidate
attaches a read-only monitor only, reports live ConnMan/supplicant/radio state,
and leaves discovery/retry deferred until Parent Center Wi-Fi Settings is
opened. It does not issue a radio command or launch a scan just because media
ended.

Green's latest read-only log captured an enabled/connected radio before a game
and an `on` handoff target on return. No `connmanctl disable wifi` command was
logged. At the return, kernel logs recorded a USB disconnect for the Realtek
0bda:8179 Wi-Fi NIC, driver `SurpriseRemoved`, and device re-enumeration during
the same DRM panel shutdown interval. ConnMan subsequently associated and
obtained DHCP. This proves a real USB-device interruption and connection loss
in that trace, but not its cause. The adapter currently reports
`power/control=on`; its USB host reports `auto`. No write or experiment was
performed on Green. The candidate does not claim to prevent that kernel/USB
event, so physical Wi-Fi continuity still requires validation and may need a
separate kernel/DTB or hardware power investigation.

### Initial Pass 15 package (superseded)

The first Pass 15 v3 bundle at
`/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip`
had SHA-256 `15dd90b9283efb1afcfc5e2f787f9b14a0dcf8b98c4ab94396087c0d7918fd98`
and UI SHA-256 `458f211b49e30c3ab557816735ddd45602aec9a7cc38a60e6c7fd1983ebb0160`.
Green feedback found audio and Wi-Fi return issues, so this file is retained
under the build workspace's non-release intermediate archive and is not the
install candidate. The corrected package and checksum are recorded below.

### Pass 15 correction after Green physical feedback

The Pass 15 candidate was reported to preserve the Wi-Fi radio choice, but
Home return could still initiate connection work and briefly show `Starting`
when the selected state was off. The media teardown cancelled the old UI's
ConnMan monitor, while the first implementation could reuse a cached state or
restart an interrupted startup. The corrected path reattaches a read-only
monitor to an already-ready ConnMan service, checks live technology and
service state, and suppresses discovery while a connection remains active.
When the selected state is off, an interrupted startup is observed without
starting network services or showing a synthetic `Starting` phase. Default-off
Wi-Fi remains uninitialized on a normal boot.

Green feedback also found that a game could begin audio before the currently
stored parent volume was re-established. The launch path had no hardware
readiness handshake, and the shared policy documents that enabling the route
can reset mixer gain. GameLauncher now waits for a bounded hardware-service
acknowledgement before it forks RetroArch. The service reloads authoritative
settings, closes the shared ALSA guard, applies the parent-capped mixer value,
verifies it, and opens the guard last. Any failure keeps output fail-closed
and prevents the game launch.
This is a safety/readiness correction; no audio timing or cold-boot gain is
claimed from host tests.

The corrected image changes no boot unit, kernel, initramfs, boot argument,
systemd dependency, Wi-Fi boot policy, or media feature. Startup remains
compared against the preserved **9.775 s Pass 13/14 median**; a new cold-boot
measurement requires installing and physically validating this bundle on
Green. Host coverage includes a real Unix-datagram request/reply integration
test, production launch ordering, radio handoff state cases, active ConnMan
state classification, and existing Wi-Fi/gameplay regressions.

Green subsequently reported that gameplay overlays were absent and Wi-Fi
still dropped on return. The overlay root cause is now identified from the
device journal: the hardware service's new `PREPARE_GAME_AUDIO` handler sent
an Audio control event before RetroArch startup. GameLauncher performed its
single `/proc/<pid>/maps` check on that event and cached the not-yet-loaded
preload as permanently absent. The corrected candidate removes only the
unneeded `sendAudioState()` event, retains the verified volume handshake, and
allows a bounded 3 s loader grace with 50 ms map checks.

For Wi-Fi, source review found a stale-target replay and an early release of
the post-media discovery deferral. Both are removed in the corrected
candidate. It does not issue a radio command, scan, or retry as part of Home
return. The observed Green trace did not contain a disable command; it showed
the USB NIC disconnecting/re-enumerating at the DRM transition. That hardware
event remains unresolved and this update cannot be called physically
validated for radio continuity.

### Corrected Pass 15 package

- Update ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip`
- ZIP SHA-256: `56364ebaddabcac171857a712267089c86a6b550bdacaf2f7bafb8210aea58fe`
- SYSTEM SHA-256: `c19430edd3a996c6ebe28c8be09bb05b357204f3572e9b39a913ff62463b3375`
- Compiled and SYSTEM-embedded UI SHA-256: `17c02c29fac216ffdc34411d26495eba81651c644b13f70ffb9a2b93f81cb564`
- Hardware service SHA-256: `d2a91d15b54816b98c59f521f3720763b656e50af342b0c0702b0dbb9c13750b`
- Runtime inventory SHA-256: `efa4f8d7e54ed54742985f1c9397be71b045deb452b0f663c256c8835d0dbce4`
- SYSTEM size: 1,118,593,024 bytes, LZO with 512 KiB blocks
- Pass 14 rollback ZIP SHA-256: `4556fa9e71e51774449c25d40de9fec0516c5767f4d1db35220f0527319016d6`

The bundle contains nine v3 payload entries, no duplicate `runtime/` tree,
and passes ZIP CRC, payload size/hash/mode, runtime inventory and UI coherence
checks. Kernel, DTB, extlinux files and boot logos match the Pass 14 rollback
bundle byte for byte. `systemd-analyze verify` passes against the assembled
SYSTEM dependency graph. The owner reports physical Green validation of the
corrected Pass 15: gameplay overlays, Select-hold behavior, pre-game audio
initialization and the other tested functionality passed. No cold-boot count
or new timing was supplied. The read-only Green trace showed a USB WLAN
disconnect during DRM panel shutdown; that bus-level interruption remains
unresolved and is not claimed as fixed by the observation-only Wi-Fi change.

Install on the validated Green card from Linux:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip
```

Rollback to Pass 14:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass14-wifi-gameplay-green/kiddos-os-update.zip
```

## Pass 16 candidate — early Home overlap and USB WLAN investigation

The owner reports that the corrected Pass 15 bundle is physically validated
for gameplay overlays, Select-hold, pre-game audio volume and the other tested
features. Its recovery ZIP remains unchanged at
`/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip`
(SHA-256 `56364ebaddabcac171857a712267089c86a6b550bdacaf2f7bafb8210aea58fe`).
No new Pass 15 cold-boot timing or boot count was supplied. The prior measured
median remains 9.775 s to interactive Home, with kernel/initramfs 3.570 s,
pre-application userspace 3.222 s, application startup 2.955 s and cold SDL
video initialization 1.449 s.

One read-only Green sample reported kernel 3.591 s and systemd userspace
6.354 s (9.945 s to systemd completion, not the interactive Home frame).
`systemd-analyze critical-chain kiddos-home.service` showed the chain through
`systemd-udev-trigger.service` at 2.289 s for 738 ms, hardware at 3.040 s for
16 ms, then Home. Runtime-integrity's 2.067 s systemd wall interval is not
equivalent to verifier execution; the earlier device-side profiler measured
184 ms of verifier work. These are one current-boot service measurements,
not a new cold-boot sample and not comparable to the six-boot Home median.

The Pass 16 host candidate starts Home as a want of `local-fs.target`, after
its specific `/storage/roms` and `/tmp` mounts, mandatory integrity, hardware
service (after kernel modules and the udev daemon), and persistent-journal
setup. The service is not ordered after the global target, so this permits it
to run while unrelated local mounts are still finishing. Udev itself and its
jobs remain enabled. A new SDL joystick device add/remove path handles
controllers that appear after the UI starts. Tests validate the dependency
graph and hotplug behavior. This can overlap unrelated mount and coldplug
work, but no hardware timing has yet measured a gain. The 738 ms udev interval
is an observed predecessor interval, not a promised or additive saving.
Starting KMSDRM before coldplug completes is the principal physical risk to
qualify; root access, devtmpfs nodes and joystick hotplug address the known
interfaces, but only Green can establish first-frame reliability.

Previous CPU experiments found only a 7 ms median difference between warm
`ondemand` and `performance` service starts (820 ms and 813 ms, overlapping
ranges). Green currently uses the stock `cpufreq-dt` ondemand governor, stock
policy 1.008–1.296 GHz, all four CPUs online, and the observed SoC/GPU
temperature was 59.545 C. No boot-time governor override is included. The
previously probed 4.4.189 kernel supports LZO and gzip SquashFS but not LZ4,
XZ or Zstandard; there is no controlled image-size/read-time comparison to
justify a different compressor. LZO 512 KiB remains. Automatic vs forced
KMSDRM likewise showed no meaningful warm-start gain. The cold 1.449 s SDL
interval versus 141 ms warm remains unexplained between storage, driver and
display readiness; traced timings were excluded due instrumentation overhead.
Reaching under 5 s would require major verified reductions in the measured
kernel/initramfs and cold application paths; this candidate is intentionally
limited to a reversible systemd overlap and safe late-controller discovery.

### USB Wi-Fi interruption evidence

Green's kernel log records `panel_simple_disable`, then a USB disconnect of
the Realtek `0bda:8179` adapter and driver `rtw_ndev_uninit`, followed by
`panel_simple_unprepare` / `panel_simple_regulator_disable`. The panel later
prepares and the adapter re-enumerates as a new USB device about one second
later. ConnMan stayed running, no `connmanctl disable wifi` appeared, the
observed radio target remained on, and ConnMan later associated and obtained
DHCP. This establishes a real USB bus detach/re-enumeration at the display
transition, rather than only stale UI state or an application disable request.

Read-only after-state showed USB adapter `power/control=on` and
`runtime_status=active`; its DWC2 parent was `power/control=auto`. The device
tree has a panel `wifi_vcc_en_gpio` declaration and an RK817 3.3 V `vcc_wifi`
regulator marked always-on/boot-on, but that regulator had no users in the
debug view, the panel-related GPIO was unclaimed, and USB consumers used a
dummy regulator. These are after-event snapshots and do not prove a transient
rail drop. The available evidence therefore localizes the symptom to USB
device/host enumeration during panel shutdown but does **not** distinguish
kernel/host-controller behavior, firmware/driver reset, electrical rail or
board-level coupling, or an adapter limitation. No application reconnect
workaround is added. SSH briefly returned `No route to host`; a later
read-only connection succeeded. No reboot, radio toggle or write was attempted.
Resolve causality with timestamped USB/DRM,
PM and regulator traces across repeated media transitions, and physical VBUS
measurement if software state remains inconclusive.

The candidate image and update bundle are host assembled only and have not
been installed or physically validated. See `PASS16-INVESTIGATION.md` for
artifact hashes, exact update/rollback commands, test status, and the single
coordinated Green qualification checklist.
