# Pass 17 — Wireless Reliability Failed Hardware Experiment

Pass 17's GPIO3 line 19 DTB experiment failed physical validation on Green:
the owner reports no audio anywhere on the handheld and Wi-Fi cannot be
enabled. Pass 17 is a failed hardware experiment, not a release. The failed
source, bundle, measurements and diagnostic evidence are retained. No further
hardware workaround is accepted until the board power path is understood.
Boot optimization remains suspended.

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
was inspected. Its panel probe initializes the `vcc5v_en_gpio` to raw low;
`panel_simple_prepare` sets it raw high, and `panel_simple_unprepare` sets it
raw low. This is the vendor panel's power sequence. The panel node separately
declares an amplifier-enable GPIO on GPIO3 line 21 and a
`wifi_vcc_en_gpio` on GPIO2 line 9. The pinned kernel has no handler for the
`wifi_vcc_en_gpio` property. The DWC2 regulator model also does not describe a
dedicated VBUS supply.

Pass 17 removed `vcc5v_en_gpio` from the panel node and set GPIO3 line 19
high as a hog from GPIO-controller startup. That bypassed the vendor's
low-at-probe / high-at-prepare sequencing and left no panel-managed
power-cycle for this 5 V enable line. Green then lost both audio and Wi-Fi.
The common failure is consistent with this line being part of a shared board
power domain or required reset sequence. The DT names it as a 5 V enable and
the panel node also names the amplifier enable, but the board schematic and
live electrical measurements are not available here; the exact physical net
fanout must not be asserted from software names alone. This is sufficient to
reject the Pass 17 GPIO hog and restore Pass 15's vendor-controlled sequence.

The same pinned kernel contains GPIO-hog support and Green's live symbol table
exposed `gpiod_hog`; the experiment failed because support for the mechanism
did not establish that overriding this board-level power sequence was safe.

## Failed hardware experiment and independent retry UI

The failed bundle derived a DTB that removed the panel mapping for GPIO3 line
19 and added an `output-high` hog. That experiment is retained in the source
history and failed bundle only. The default image builder has now been
restored to the Pass 15 DTB derivation; no GPIO ownership change remains in
the corrected candidate.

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

## Preserved failed bundle and rollback

Do not install this failed experiment again:

- `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass17-wireless-green/kiddos-os-update.zip`
- SHA-256 `7bbcae8e0ce0515de5089d431686c04802be25bdc5a29de860d31ce4a8af64b8`
- SYSTEM SHA-256 `4655e86917aba730ae60623c36a51bbee5ea48b7acc86cb8353a14723e754ead`
- Derived DTB SHA-256 `6c36befadf0e50be0f76dc68eda3e42102968c879633fd28d691cfb3ec14c964`
- Unchanged kernel SHA-256 `3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be`

After reviewing the backed-up failure diagnostics, restore Pass 15 with the
guarded installer (which preserves and backs up STORAGE):

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip
```

## Physical failure and preserved diagnostics

The owner reported complete audio loss and inability to enable Wi-Fi. The
attached card was identified as `/dev/mmcblk0`, serial `0x00000117`, with the
expected RETROPIXEL / STORAGE / GAMES layout. Installed SYSTEM SHA-256
`4655e86917aba730ae60623c36a51bbee5ea48b7acc86cb8353a14723e754ead` and
installed DTB SHA-256
`6c36befadf0e50be0f76dc68eda3e42102968c879633fd28d691cfb3ec14c964` match
the failed Pass 17 bundle. No card data was changed. STORAGE was mounted
`ro,noload` for inspection; its diagnostics directory is root-only and could
not be read without local sudo authorization. SSH to Green had no route and
no UART adapter was present.

Accessible RETROPIXEL boot diagnostics and boot metadata were copied before
any card update to:

`/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass17-green/physical-failure-2026-12-31/`

The copied `factory-boot.log`, `.1`, and `.2` have SHA-256 values recorded in
that directory's evidence manifest. The latest accessible boot-start record
was 2026-12-31 19:18:50 UTC (`c6893899-995c-4734-9366-3e2141b36fb6`). The
available FAT logs contain no post-boot ALSA mixer snapshot or live GPIO
readback, so no ALSA state or regulator consumer state is claimed from this
card capture. At the time of evidence collection, the card remained on Pass
17 pending an authorized update; the later owner-reported installation and
validation of the retry-only bundle is recorded below.

The separate Parent Center retry UI was packaged using the exact Pass 15 DTB
and Pass 15 hardware configuration. The owner subsequently reported that this
retry-only package passed physical validation on Green: audio, Wi-Fi, and
existing functionality work again. See `PASS17-RETRY-ONLY-CANDIDATE.md` for
the stable milestone and package checksum. This does not establish that the
USB disconnect during display handoff is resolved. No GPIO3 line 19 hardware
remedy is claimed; the failed experiment and its diagnostics remain preserved.
