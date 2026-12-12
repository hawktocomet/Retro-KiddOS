# Christmas Release Build and Parity Handoff — December 12, 2026

> Post-build Story playback acceptance and current runtime component provenance
> are recorded in the [audiobook runtime acceptance addendum](2026-12-12-audiobook-runtime-acceptance.md).

## Result

The compact, content-free Christmas package is built and host-validated. The
complete functional software inventory reconciles to Blue's physically
accepted runtime generation `20261211-163639-195078`; there are zero
unresolved functional file discrepancies. The permanent 32 GB SD card was
**not written**. Physical provisioning stopped safely because the card
partitions were mounted and this host session has no passwordless root
authorization. The owner explicitly authorized the card contents to be
erased, but that authorization does not grant host block-device privileges.

The new card has not booted and has no physical acceptance result. Blue's
independent 8 GB development card, Purple, Green, and Connor's staged media
were not modified.

## Source and build provenance

Factory branch: `stabilization/wifi-ssh-recovery-2026-12-08`.
The December 9 intermediate baseline is `d26ffb40cfc2302270839d29d32defa57dd279c5`;
the following complete commit chain carries that accepted baseline through
the release inputs used here.

| Commit | Purpose |
| --- | --- |
| `df8bda3f54d87d4a61b4c59edfcf6a2254b8b817` | Persistent runtime updates and stabilization baseline |
| `37ed53d0102cea39d7c32c58920aa1b40ea91c39` | Factory/release integration corrections |
| `4f453bce50e3e217cbefbb4a92db13e7008db57a` | Accepted interface handoff and validation |
| `b728b3f15fefdfd5f448ab7d2cc7cadf60a194c0` | Final accepted KiddOS runtime and asset baseline |
| `34d7375ab0d0f2851f519513bf43d86800e13f8b` | Christmas stabilization and card workflow documentation |
| `a54ab0c244fb0b73ac9f1a14903a4298592dcb95` | Independent per-game Game Assistance control |
| `b509c78977e1ba1a3e648fb79542becb9a7e4567` | Game Assistance acceptance and coverage plan |
| `97a19915477e27953d43c95a3cde4a25b9c07cd2` | Pinned exact-match cheat catalog and Bubble Bobble data |
| `6789fba267ac75b2a705dd69d61fb92d9c843941` | Physically accepted Arcade presentation simplification |
| `168510d8f1cafb6377516e14bebba615afbc6a8a` | Pin the Christmas image inputs to accepted runtime hashes |
| `4bcaa127dc57be37b080bd995d58667b61de0632` | Record component hashes in compact release manifest |

The factory build used the exact accepted UI executable already on Blue
(`ae9a0eefce8cec506f4ddb52de13d888ab4587cf3308b667fd0f9c073eea5be1`) and
hardware service
(`b7798907ca044ea1cad9e130900a4dc0ccd0524729adfc4de2435eb5e24f8c24`). The
build began with `6789fba` as HEAD while the already-reviewed image input pins
were in the worktree and later committed as `168510d`; the payload records
that exact source commit. `4bcaa12` changes manifest provenance only and does
not change image payload bytes. The compact tool records MediaManager commit
`9584fee6efddbdb4b812db841df5d7c5cf0a3eef` and its script hashes.

No kernel or DTB was rebuilt. The image uses the exact accepted stock kernel,
DTB and Aircrack module hashes listed in the manifest. The pinned device
source tree is `7a01e72f7f87d2db9052c5cd3a7336645b4813f1`.

## Release artifacts

Factory directory:
`build/factory-release/20261211-christmas-release-6789fba/`

| Artifact | Size | SHA-256 |
| --- | ---: | --- |
| `kiddos-christmas-release-2026-12-11.img` | 7,948,206,080 | `e3268af46e859a65a13ab2ff5ee9c4f80be15aeca7a365ce6bf2866ef3ccaa36` |
| `kiddos-christmas-release-2026-12-11.img.gz` | 2,202,708,388 | `c17ce7812dcbdf0e58faedda6516041c9605adad81e8a3f0dcdadfadb93b0e78` |
| `GAMES.template.exfat` | 4,710,203,392 | `0acbbb7a93ec56d9528448bb2184e1a47e597d129b333a76d4c0e132b7e27fcb` |

Compact package directory:
`$HOME/Projects/Retro-Pixel-Pocket/KiddOS-MediaManager-Arch/build/compact-release/20261212-christmas-release-168510d/`

| Artifact | Size | SHA-256 |
| --- | ---: | --- |
| `compact-os.img.gz` | 2,166,128,159 | `ba83d21710d0842cfc548e59dd4dd8d4de4f56fcfc2b6cc76c344a8c1602e4c9` |
| `games-template.exfat.gz` | 36,030,954 | `0bb411d4c356242762702233f61e202af1c68820a82dbd2aedc17aacd47749bc` |
| `manifest.json` | 29,505 | `a6a0513baab7059cb23cb0a651672a2c99fc43b857b99fc39cdecddec174e2ab` |

Both `SHA256SUMS` files passed. The compact package derives from the complete
factory image; it is not a clone of Blue. The image's SYSTEM, STORAGE and
GAMES component hashes are recorded in the factory manifest.

## Blue-to-image functional parity

Blue reference: `kiddos-blue`, generation `20261211-163639-195078`; UI hash
`ae9a0eefce8cec506f4ddb52de13d888ab4587cf3308b667fd0f9c073eea5be1`.
Read-only comparison inspected all 17,550 entries in the Blue SYSTEM tree and
all 17,652 entries in the release SYSTEM tree. The release has zero removed
paths, 102 added paths and five changed existing paths. Every path-level
difference has been classified below; all remaining common SYSTEM entries
match in type, mode, size, hash or symlink target.
Blue's SYSTEM image hash is `23089939a351d764ae734fb5746a7e7b5ba625c951c2be1df1f8dc980cb82418`;
the release SYSTEM hash is `07373a841c47ab87a3ccab021d810cf2411a789d2fa2c78974b45aa770e89516`.
The bytewise tree differences below account for the complete hash difference.

| Component | Status | Evidence / explanation |
| --- | --- | --- |
| Stock Linux kernel 4.4.189 | MATCH | SHA-256 `3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be` |
| Accepted Linux DTB | MATCH | SHA-256 `72a9e2edb56ddf5f1fb9d96c67278597683b1a5944fbdfa9462f0c3cfd1bd782` |
| Aircrack 8188eu v5.3.9 module | MATCH | Release STORAGE seed and Blue wireless state use SHA-256 `2c151d52a9cf120653cdd04e58cacaa497f5ce0c12cda22714771f4948d136cf`; version/srcversion are pinned and checked by health tooling. SYSTEM retains vendor module files as fallback. |
| RetroArch and installed cores | MATCH | RetroArch SHA-256 `d93b4b57a7f3269011558cf1ef8c76e840a468226f4075158df25951b177a14a`; Gambatte, mGBA, FCEUmm, Snes9x, Genesis Plus GX, Beetle NGP and FBNeo hashes match Blue. |
| MPV playback runtime | MATCH | MPV 0.35.0-UNKNOWN, SHA-256 `eeb13262068bed5552abbfcf0279e3c3ed19c16e654966701b53b10c9dc6713a`; playback launchers and libraries are unchanged. |
| KiddOS UI and hardware service | MATCH | Accepted binary hashes above match both Blue and the GAMES fallback package. |
| Runtime integrity and authorized recovery | MATCH | The image includes the same verification/recovery mechanism; the image contains the current 124-file recovery payload. Factory regression tests cover authorized updates, corruption recovery, incomplete staging, invalid payloads and rollback. |
| RetroArch joypad config files (2) | INTENTIONAL DIFFERENCE | Both release files replace the short legacy mappings with the complete accepted controller mapping and disable inherited native RetroArch hotkeys. This preserves gameplay buttons while preventing the native menu and unintended shortcuts. Each differs from the older file on Blue; KiddOS's active accepted launch profile already enforces the corrected behavior. |
| SYSTEM fallback runtime (102 added paths; 3 changed runtime paths) | INTENTIONAL DIFFERENCE | All added paths are under `/usr/share/kiddos-release/runtime/roms/` and form the current complete factory recovery payload, including approved UI/assets and exact-match Game Assistance catalog data. Fallback KiddOS UI is updated from `1f997f…` to the accepted `ae9a0eef…`; its inventory is updated to 124 files; cheat-data NOTICE carries current attribution. No Blue SYSTEM path is removed. |
| STORAGE device identity, credentials, preferences and mutable progress | INTENTIONAL DIFFERENCE | Blue's generated machine identity, SSH keys, local Wi-Fi selection/credentials, Parent PIN, personal preferences, saves and watch/resume state are device-specific. The fresh image creates identity on-device, defaults Wi-Fi off, and includes no secrets or personal state. |
| GAMES entertainment content | INTENTIONAL DIFFERENCE | The release GAMES template contains the required 124 runtime files and empty content-category directories, not Blue's private development library or Connor's staged Christmas media. Runtime functionality and data contract are present. |
| Boot configuration and service graph | MATCH | Current factory service units, dependencies, startup policy, health/recovery services and storage configuration are present; systemd dependency validation passed. Wi-Fi defaults off until configured by a parent. |
| Personal logs, machine ID and transient state | INTENTIONAL DIFFERENCE | Omitted from the release and regenerated/created at runtime where appropriate. |

The five modified SYSTEM paths are the two joypad autoconfigurations, the
fallback UI binary, fallback runtime inventory, and cheat-data NOTICE. The 102
added SYSTEM paths are the current fallback runtime payload. No functional
component is unresolved. Differences in mutable per-device state are
intentional and the content-free release preserves the code that creates and
manages that state.

## Build and host validation

- Factory image: partition geometry, FAT32, EXT4, exFAT and SquashFS checks
  passed; full SquashFS extraction and runtime-integrity recovery tests passed.
- Empty STORAGE and GAMES content audit passed. No private ROMs, artwork,
  copyrighted media, SSH credentials or Wi-Fi credentials were packaged.
- Factory release Python tests: 13 passed; factory provisioning test passed;
  RetroArch mapping, Wi-Fi policy and wireless-startup recovery shell tests
  passed.
- Compact artifact tests: 3 passed. Compact provision tests: 18 passed, one
  existing integration test skipped because its old artifact fixture is not
  present. `git diff --check` passed in both repositories.
- End-to-end 31,268,536,320-byte marked virtual-disk provisioning passed:
  identity boundary, partition geometry, exFAT capacity growth, filesystem
  check, required runtime hashes and readback. Temporary virtual test image
  was removed after validation; compact package retained.
- Host free space after cleanup: 35 GiB, above the 15 GiB requirement.

These checks establish artifact integrity and functional file parity. They do
not establish hardware bootability or physical acceptance.

## Permanent 32 GB card status and provisioning blocker

The inserted card was identified read-only as:

- Stable path: `/dev/disk/by-id/mmc-SDABC_0xaa00041b`
- Device: `/dev/mmcblk0`, native MMC transport
- Serial: `0xaa00041b`; CID: `6f0303534441424310aa00041b01a701`
- Capacity: `31,268,536,320` bytes; logical sector: 512 bytes
- At inspection, p1 and p3 were mounted as `/run/media/hawk/RETROPIXEL` and
  `/run/media/hawk/GAMES`.

No unmount, preflight against the raw device, write, readback or reboot was
performed. `sudo -n true` failed with “a password is required”; `hawk` is not
in the `disk` group and the device node is root-owned. The default Blue SSH
password is not a host credential and was not used. Device permissions were
not weakened. The exact unmount, read-only preflight and apply commands are
in [`CHRISTMAS-SD-PROVISIONING.md`](../CHRISTMAS-SD-PROVISIONING.md). Use the
stable by-id path and require a clean preflight before adding `--apply`.

## Source control

At the factory image build, the source branch contained accepted source
commits through `4bcaa12`; its source and tests were committed. The runtime
branch subsequently advanced through the audiobook candidate recorded below.
The MediaManager branch
`ux/dynamic-managed-devices-2026-12-08` contains compact-tool commits `cc346f4`
(`cc346f4838f0d22b2822bd3b8a896b6f0a691d36`) and `9584fee`
(`9584fee6efddbdb4b812db841df5d7c5cf0a3eef`). The source-control status in
this original image-build handoff is historical; the later audiobook source
integration and publication are recorded separately. Build outputs remain
ignored artifacts. Unrelated untracked evidence/test files were not staged.

## Tomorrow's physical acceptance gates

After provisioning succeeds, the owner should boot the permanent card and
check:

1. First boot reaches KiddOS Home; storage and runtime integrity report
   healthy; no recovery loop or unexpected reboot occurs.
2. Parent Center/PIN, theme, Wi-Fi opt-in, SSH, brightness and volume operate
   on the new card without inheriting Blue's identity or preferences.
3. Representative games launch on all supported platforms; include vertical
   Arcade Fit/Stretch, bezel and controller behavior. Test save/resume and
   Select-hold exit.
4. Game Assistance exact-match Bubble Bobble and a GBC title expose only
   verified cheats and preserve Master/Game/Cheat settings. Cheat effects
   have not been marked physically verified by this build.
5. Music and Pocket Mode, movies, and TV playback/resume work. Complete
   full-length movie and TV endurance checks separately.
6. Safe shutdown, cold boot, audio and preference persistence, and normal
   wireless reconnect. Qualify Blue and Purple independently with their own
   selected media and progress.

Do not mark any of these passed until the owner confirms physical testing.

## Post-build Story runtime acceptance — December 12, 2026

The owner subsequently confirmed physical acceptance of the Story-enabled
runtime on Blue: all eight audiobook acceptance criteria passed, including
the Now Playing D-pad seek hint's separation from the pause button. The
accepted source candidate is `5ab4bfcbafb1eb30447904bbefcae5db6943c501`.
This post-build feature acceptance does not change the historical factory
image, compact package, or their checksums above. Their embedded UI remains
the pre-audiobook `ae9a0eefce8cec506f4ddb52de13d888ab4587cf3308b667fd0f9c073eea5be1`
component; no image or compact package was rebuilt.

The current runtime source, accepted ARM64 executable checksum, manual Story
playlist setup, Purple deployment command, and rollback procedure are in the
[audiobook runtime acceptance addendum](2026-12-12-audiobook-runtime-acceptance.md).
