# Audiobook Runtime Acceptance — December 12, 2026

## Accepted runtime component

The owner confirms Blue physical hardware acceptance for audiobook source
candidate `5ab4bfcbafb1eb30447904bbefcae5db6943c501`. All eight audiobook
acceptance criteria passed, including the Story Now Playing D-pad hint layout
correction. This is owner-reported physical acceptance. The acceptance report
did not include a target-side runtime generation, installed binary checksum,
or per-case transcript; the source candidate and host-built ARM64 artifact
below are the provenance anchors.

The source candidate is integrated as a fast-forward from Christmas runtime
baseline `74abf2db9490933416f85d9fdb5acc6085eb45fb` onto
`stabilization/wifi-ssh-recovery-2026-12-08`, preserving the previously
accepted runtime functionality. The UI is the only newly accepted runtime
component; the kernel, DTB, hardware service, MPV, and other runtime assets
are unchanged.

| Component | Value |
| --- | --- |
| Source candidate | `5ab4bfcbafb1eb30447904bbefcae5db6943c501` |
| ARM64 executable | `Build-Workspace/audiobook-story-layout-blue-20261212/build/arm64/kiddos-ui` |
| Executable size | 1,157,056 bytes |
| Executable SHA-256 | `6ad86f3cc308569f6447a3f255d7a9bbe2ce03393617d689753aa29d76e5fcf0` |
| Build toolchain | `aarch64-linux-gnu-g++` GCC 16.2.0; `-Wall -Wextra -Werror` |
| Display resolution checked | 720×720 rendered Story and Music Now Playing previews |

The Story hint remains centered and uses the existing muted footer style. It
is drawn at y=622, below the progress bar; the pause button remains at its
existing center y=670. The regular Music preview is pixel-identical to the
pre-fix render. Focused Story/Music workflow, controller, transport-layout,
track-list-layout, and navigation tests passed; the ARM64 link and ELF checks
passed.

`tools/release-image/build-owned-boot.py` now pins the accepted UI checksum
above for a future authorized image build. This pin is component provenance,
not an image build. The December 11 factory image, compact package, and their
existing `SHA256SUMS` remain historical and unchanged; they still contain the
pre-audiobook UI hash `ae9a0eefce8cec506f4ddb52de13d888ab4587cf3308b667fd0f9c073eea5be1`.
No factory image was rebuilt or flashed.

## Manual Story playlist setup

Story remains a playback mode of an existing Music playlist. On a computer,
create `playlist.conf` in the playlist folder with exactly:

```text
playback_mode=story
```

Single-file audiobook:

```text
/storage/roms/music/Bedtime Story/
  cover.jpg
  playlist.conf
  Bedtime Story.mp3
```

Multi-chapter audiobook:

```text
/storage/roms/music/The Hobbit/
  cover.jpg
  playlist.conf
  Chapter 01 - An Unexpected Party.mp3
  Chapter 02 - Roast Mutton.mp3
```

Use zero-padded chapter names when alphabetical order matters. Keep the
existing Music folder, artwork, and assignment. Safely eject the card and
restart KiddOS. Playlists without `playlist.conf` remain Music mode. The full
contract is in [`SD-CARD-DATA-CONTRACT-v1.md`](../SD-CARD-DATA-CONTRACT-v1.md).

## Purple deployment instructions — not executed

The persistent runtime updater is parameterized by `KIDDOS_DEVICE`; despite
its historical filename, it uses the supplied SSH destination. Purple was not
accessed or deployed as part of this acceptance. The last documented Purple
endpoint is `root@192.168.0.111`; verify the current address and physical
device identity before using it. The updater's preflight must confirm the
authorized runtime-update protocol, healthy Home/integrity/hardware/ConnMan/
SSH services, mounted storage, and no active RetroArch session.

From the accepted runtime worktree on the build host:

```bash
cd /home/hawk/kiddos-christmas-audiobook-acceptance/device/working-ui
KIDDOS_DEVICE=root@192.168.0.111 \
KIDDOS_UI_BINARY=/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/audiobook-story-layout-blue-20261212/build/arm64/kiddos-ui \
bash ./deploy-kiddos-runtime-blue.sh
```

Proceed only after confirming the SSH endpoint is Purple. The script prints
`ROLLBACK_UPDATE_MANIFEST` and `ROLLBACK_UI`; retain these values. The updater
automatically attempts transactional rollback if activation, integrity
verification, service restart, or postflight checks fail.

## Manual rollback

Use the exact `ROLLBACK_UPDATE_MANIFEST` printed by the deployment. If its
value is a path, pass that path. If it is `ABSENT`, pass the literal word
`ABSENT` to remove the update override and restore the packaged baseline.

```bash
KIDDOS_DEVICE=root@192.168.0.111
ROLLBACK_UPDATE_MANIFEST=/storage/.config/kiddos/runtime-overrides.json.rollback-<deployment-id>
ssh "$KIDDOS_DEVICE" \
  "/usr/libexec/kiddos-runtime-integrity --rollback-update '$ROLLBACK_UPDATE_MANIFEST' && systemctl restart kiddos-runtime-integrity.service && systemctl restart kiddos-home.service && systemctl is-active kiddos-runtime-integrity.service kiddos-home.service"
```

Replace `<deployment-id>` with the generation suffix from the saved deployment
output, or set the variable to `ABSENT` when that is what the updater printed.
The runtime-integrity service verifies and restores the prior authorized
payload on restart. The automated
`tools/release-image/tests/runtime-integrity-updates-test.py` covers authorized
activation and rollback. No Purple or Green deployment has been performed.
