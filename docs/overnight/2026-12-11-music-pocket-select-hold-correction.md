# Music Pocket Mode Select-hold correction — December 11, 2026

## Change

Select hold-to-Home is disabled while Music Pocket Mode is active. Entering or
leaving Pocket Mode resets the shared Select-hold policy and clears its visible
progress. The monitor continues tracking key state while Pocket Mode is active;
if Select remains held across wake, its release is required before a fresh hold
can start. The two-second duration and 300 ms overlay activation delay are
unchanged for normal Music, Movie, TV, and Game use.

The existing power-switch Pocket Mode entry and wake behavior is unchanged. No
physical switch test was performed during this deployment. In normal music,
header hints remain Hold Select — Exit and Pocket Mode. While pocketed, music
screens show L/R Tracks and the switch action Wake Screen; other screens show
only Wake Screen because their controls are locked.

## Verification

Focused Select-hold policy, shared-header, music Pocket Mode policy, media
gamepad/overlay, music playback controller, navigation, and shared control
tests passed. ARM64 cross-build passed. The build SHA-256 is
`c659792c7f9bc4725e67fdcd16a0a5dff3a6729f95038ef4aab01a5886ebea41`.

Blue's pre-deployment UI was generation `20261210-214534-148028`, hash
`2a32fc7e76cce015dc4f2c4d2b1bfc83f22020dd8a63fca7744b3e254454738d`.
The new persistent runtime generation is `20261210-222526-150403`, with 95
authorized files. The installed UI hash matches the build. The approved badge,
platform icon sheet, and bezel asset hashes are unchanged.

After deployment, KiddOS Home, runtime integrity, hardware controls, ConnMan,
SSH, and journal storage were active; `/storage` and `/storage/roms` were
mounted; ConnMan reported online; and no MPV or RetroArch process was running.
The Home service's main process was running from the installed UI path. The
runtime-integrity service reported `verified 24 factory runtime files;
authorized updates 95; recovered 1`, the same recovery count seen before this
deployment; the installed UI checksum still matches the active manifest.
Blue's game library and save files remain present. The device was left at Home.
No image build, SD write, or reboot was performed. Host free space is 36 GiB.

## Rollback and acceptance

The previous UI is retained at
`/storage/roms/.kiddos/kiddos-ui.pre-ui-update-20261210-222526-150403` and the
previous authorized manifest at
`/storage/.config/kiddos/runtime-overrides.json.rollback-20261210-222526-150403`.
To restore that generation over SSH:

```sh
/usr/libexec/kiddos-runtime-integrity --rollback-update /storage/.config/kiddos/runtime-overrides.json.rollback-20261210-222526-150403
systemctl restart kiddos-runtime-integrity.service
systemctl restart kiddos-home.service
```

## Physical acceptance record

The owner reports that all eight Pocket Mode checks passed on Blue. Generation
`20261210-222526-150403` is physically accepted for Pocket Mode Select-hold
suppression, overlay cancellation/reset, fresh-press handling, existing switch
entry/wake behavior, and Pocket Mode hints. No additional implementation or
deployment followed this acceptance. The accepted box-art update at generation
`20261211T012400Z-boxart` remains physically accepted and unchanged.
