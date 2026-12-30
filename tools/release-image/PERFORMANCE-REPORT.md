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
