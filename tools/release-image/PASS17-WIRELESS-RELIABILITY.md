# Pass 17 — Wireless Reliability Candidate

Pass 17 is a host-verified update candidate for coordinated physical
qualification on Green. It is not yet a physically validated release. Boot
optimization is suspended; the bundle contains no intentional startup-time
optimization.

## Pass 16 disposition and preserved baseline

Pass 16 is recorded as a physical performance experiment, not a stable
release, in [PASS16-PHYSICAL-QUALIFICATION.md](PASS16-PHYSICAL-QUALIFICATION.md).
Its source commit `23bb68c` remains tagged `pass16-physical-experiment`; the
revert commit `1f56456` restores the Pass 15 source baseline before Pass 17.
The Pass 16 ZIP and handoff journal remain in the build workspace with their
checksums recorded in the qualification report. Pass 16's five measured Home
starts had a 9.887 s median versus Pass 15's 9.775 s median, so the experiment
showed no improvement.

Validated Pass 15 recovery bundle:

- `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip`
- SHA-256 `56364ebaddabcac171857a712267089c86a6b550bdacaf2f7bafb8210aea58fe`

## USB interruption: evidence and cause

The saved Pass 16 Green journal shows the DSI panel's DRM `disable` and
`unprepare` immediately before USB device `1-1` disconnects. On the recorded
game-to-Home handoff, panel unprepare was at about 190.352 s and USB disconnect
at 190.404 s. The USB Wi-Fi device was `0bda:8179`; the bound vendor module was
`8188eu` version `v5.2.2.3_24783.20171030`. It re-enumerated about 0.8 s later.
The same display/USB sequence appeared while Wi-Fi was explicitly Off, while
ConnMan then correctly reported the radio soft-blocked. That separates the
physical USB interruption from Wi-Fi connection policy.

Additional Green observations showed the USB child set to `power/control=on`
and `runtime_status=active`; USB runtime autosuspend was not the reason for
this detach. The DWC2 parent was active in the captured snapshot, although its
policy was `auto`. The kernel regulator summary showed dummy regulators for
DWC2 and no modeled VBUS supply. Device tree names GPIO3 line 19 (global GPIO
115) as the panel's `vcc5v_en_gpio`; that line was high while the device was
running. The shipped kernel did not contain a handler for the DT's separate
`wifi_vcc_en_gpio` property.

The exact pinned kernel (`3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be`)
was inspected on Green. Its `panel_simple_probe` reads the
`vcc5v_en_gpio` property into the panel structure. Its
`panel_simple_unprepare` loads that GPIO and calls `gpiod_set_raw_value` with
zero. The call is followed by the USB detach in the physical journal. This
establishes the direct software control path: DRM panel unprepare drives the
GPIO low, and the USB host device then disconnects. The vendor driver is
cleaned up after USB reports the detach; that cleanup is not the initiating
event. Evidence does not establish whether board wiring shares that switched
rail with USB VBUS or whether a power-integrity issue also contributes, so
physical continuity after this DT change remains a required Green test.
The same pinned kernel image contains its GPIO-hog support string, and Green's
live `/proc/kallsyms` exposes `gpiod_hog`, confirming this mechanism is
implemented in the unchanged vendor kernel.

## Implemented candidate

`build-owned-boot.py` now derives a DTB from the pinned vendor input. It
removes only the exact panel mapping for GPIO3 line 19 and adds a GPIO hog on
that line configured `output-high`. This transfers ownership away from panel
DRM modesets, keeping the observed active-high rail state independent of
game-to-Home display handoffs. The pinned kernel and bootloader remain byte for
byte unchanged; boot arguments retain `loglevel=4`. The derivation rejects
unexpected source mappings, validates the resulting DTB and is covered by a
deterministic DTB regression test. No Wi-Fi-specific application action is
used to hide or mask the bus disconnect.

The separate recovery failure was that the Green user saw
`Network Request Failed - RETRY` after the USB adapter returned, but could not
find a retry control. Parent Center now gives failed scans an explicit
`RETRY NETWORK SCAN` row action. A failed selected network shows
`FAILED - PRESS A TO RETRY` and a footer that identifies the A action. Both
paths use existing bounded asynchronous ConnMan operations; the UI remains
responsive and does not restart ConnMan or power-cycle the radio. Persistent
diagnostics record network task kind, start, result, and retry availability
without recording SSIDs or credentials. Thus a real adapter recovery and an
explicit connection retry are separate observable operations.

## Host validation

Passed:

- `python3 tools/release-image/tests/boot-arguments-test.py` — boot arguments,
  deterministic DTB derivation, changed-pin rejection and GPIO hog checks.
- `python3 tools/release-image/tests/wifi-session-ui-contract-test.py`.
- `bash device/working-ui/tests/run-wifi-ui-layout-tests.sh`.
- `bash device/working-ui/tests/run-wifi-service-tests.sh`.
- `bash device/working-ui/tests/run-wifi-helper-tests.sh` — 25 tests.
- `bash device/working-ui/tests/run-wifi-media-launch-tests.sh` — overlay,
  audio and live Wi-Fi return contracts remain intact.
- `bash tools/release-image/tests/wifi-startup-recovery-test.sh`.
- `python3 tools/release-image/tests/direct-system-runtime-test.py`.
- `python3 tools/release-image/tests/runtime-payload-coherence-test.py`.
- `python3 tools/release-image/tests/game-overlay-system-runtime-test.py`.
- `python3 tools/release-image/tests/runtime-integrity-updates-test.py`.
- `python3 tools/release-image/tests/wifi-media-launch-contract-test.py`.
- `python3 -m unittest tools.tests.test_kiddos_os_bundle_v3 tools.tests.test_kiddos_update`
  — 9 tests.
- `bash tools/release-image/tests/wifi-policy-test.sh`.
- `systemd-analyze verify` against the assembled SYSTEM dependency graph —
  passed, with no ordering-cycle breakage or missing required startup units.
- Production UI cross-build for ARM64.
- Update ZIP CRC, v3 manifest structure, all payload hashes/sizes/modes,
  `SYSTEM.MD5`, and direct-SYSTEM runtime inventory checks.

The compiled UI and the SYSTEM `usr/bin/kiddos-ui` both have SHA-256
`30b5c3c2085b334bf566f21244587f7e66d771e0c075e048703952c0a1707535`; the
embedded runtime inventory records and verifies those exact bytes. The update
contains no duplicate `runtime/` payload tree. KERNEL is byte-identical to
Pass 15. SYSTEM is 1,118,597,120 bytes, 4,096 bytes larger than Pass 15.

## Bundle and commands

Candidate update ZIP:

- `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass17-wireless-green/kiddos-os-update.zip`
- SHA-256 `7bbcae8e0ce0515de5089d431686c04802be25bdc5a29de860d31ce4a8af64b8`
- SYSTEM SHA-256 `4655e86917aba730ae60623c36a51bbee5ea48b7acc86cb8353a14723e754ead`
- Derived DTB SHA-256 `6c36befadf0e50be0f76dc68eda3e42102968c879633fd28d691cfb3ec14c964`
- Unchanged kernel SHA-256 `3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be`

Install only after the coordinated Green card/device check and owner go-ahead:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass17-wireless-green/kiddos-os-update.zip
```

Rollback to the validated Pass 15 implementation with the same guarded
installer:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip
```

## Required physical qualification on Green

Pass 17 has not been installed or physically tested. On the confirmed Green
card, record the candidate DTB and update checksums first. Then test multiple
game, movie, TV and music transitions while observing USB enumeration and
GPIO115; confirm no USB disconnect/re-enumeration at each DRM handoff. Test
Wi-Fi Off remains Off across transitions, then enable Wi-Fi, scan, connect,
disable and re-enable it. Force or observe a recoverable connection failure
and confirm Parent Center visibly offers scan retry and selected-network
retry without a reboot. Verify SSH only after a connection is confirmed,
controller navigation, gameplay overlays, Hold-Select exit, audio volume,
saves/resume, media controls, shutdown logo, normal shutdown and subsequent
power-on. The DT hog also needs a shutdown/power test to confirm the board's
power sequencing remains correct.

Do not describe physical USB continuity or Pass 17 functionality as validated
until those checks are completed. No boot-time improvement is claimed.
