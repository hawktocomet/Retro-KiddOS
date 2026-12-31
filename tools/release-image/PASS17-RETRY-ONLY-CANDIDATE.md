# Pass 17 retry-only milestone — Pass 15 hardware configuration

This candidate separates the Parent Center retry feedback from the failed
GPIO3 line 19 experiment. It is assembled against the exact validated Pass 15
KERNEL, DTB, extlinux configuration and boot branding. Its only payload change
from Pass 15 is the rebuilt KiddOS SYSTEM containing the Wi-Fi retry UI and
its matching runtime inventory. It does not contain the GPIO hog and does not
modify the kernel, boot arguments, services, pin ownership or board power
sequence.

## Failed Pass 17 retained separately

The original failed hardware experiment remains untouched:

- `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass17-wireless-green/kiddos-os-update.zip`
- SHA-256 `7bbcae8e0ce0515de5089d431686c04802be25bdc5a29de860d31ce4a8af64b8`
- Source commit `6cd904c`, annotated tag `pass17-gpio3-19-failed-experiment`

Do not install that bundle. Its GPIO hog candidate was physically associated
with loss of all audio and inability to enable Wi-Fi on Green.

## Retry-only bundle

- ZIP: `/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass17-retry-only-green/kiddos-os-update.zip`
- SHA-256 `789e4eafa64a14e6b9d009afbf286faca08f85b2d7174427a067d5bb8b65f393`
- SYSTEM SHA-256 `4655e86917aba730ae60623c36a51bbee5ea48b7acc86cb8353a14723e754ead`
- Pass 15 DTB SHA-256 `e17ee4d84bf25464bb0a784c88e40bec433d03ebff7e8052c6cfe11d54a404c1`
- Pass 15 kernel SHA-256 `3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be`
- Compiled and SYSTEM-embedded UI SHA-256 `30b5c3c2085b334bf566f21244587f7e66d771e0c075e048703952c0a1707535`

The bundle passes v3 manifest, payload checksum/size/mode, ZIP CRC,
`SYSTEM.MD5`, and runtime-inventory/UI coherence checks. Every boot hardware
configuration file except `SYSTEM` and `SYSTEM.MD5` is byte-identical to the
Pass 15 ZIP. The SYSTEM dependency graph passes `systemd-analyze verify` with
no ordering cycle. Host retry UI, Wi-Fi service/helper, session, startup
recovery, gameplay overlay, audio-launch and updater regression tests pass.

## Installation and rollback

The attached Green card was verified to contain the failed Pass 17 SYSTEM and
DTB. No data on the card was changed while collecting the available evidence.
STORAGE was inspected read-only with journal replay disabled. The host's
guarded updater requires local sudo authorization, which is unavailable to
this session; therefore the card remains on Pass 17 until an authorized
rollback is run.

To restore the validated Pass 15 hardware configuration while keeping the
retry UI, run the guarded updater from the Arch host. Its normal transaction
backs up STORAGE and retains rollback files:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass17-retry-only-green/kiddos-os-update.zip
```

To return to the unmodified Pass 15 package instead:

```sh
sudo /home/hawk/Projects/Retro-Pixel-Pocket/Retro-KiddOS/tools/kiddos-update /dev/mmcblk0 /home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/kiddos-pass15-green/kiddos-os-update.zip
```

## Green physical validation — passed

On 2026-12-31, the owner reported that the retry-only bundle passed physical
validation on Green. Audio and Wi-Fi work again, and the existing tested
functionality is working. This validates the retry-only package using the
Pass 15 hardware configuration; it does not validate or revive the separate
GPIO3 line 19 experiment.

The USB Wi-Fi adapter disconnect during display handoff remains an acknowledged
limitation. It has not been independently verified as resolved by this
validation, so no USB continuity fix is claimed.

The update ZIP was rechecked after the physical report: its SHA-256 remains
`789e4eafa64a14e6b9d009afbf286faca08f85b2d7174427a067d5bb8b65f393`, and the
ZIP integrity and payload manifest checks pass. The validated bundle is
preserved at the path listed above. Pass 15's rollback ZIP and the failed Pass
17 GPIO bundle remain preserved separately with their recorded checksums.

The original Pass 17 GPIO experiment must not be retried until the actual
GPIO3 line 19 rail fanout and required power-up/down sequence are confirmed
from a board schematic or direct electrical measurement. The source DT names
the line `vcc5v_en_gpio`, but do not infer from that name alone which physical
loads it serves.
