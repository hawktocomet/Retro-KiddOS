# Personal Christmas factory image preparation

The full build and any flash were outside overnight authorization. No image was generated or written to media. The working feature branch adds an opt-in path for the exact accepted Linux DTB in a future disposable image. The accepted handheld sources and deployed binaries received no changes.

## Arch inputs and offline build gate

- Keep the development installation, stock inputs, recovery images and prior candidates intact. Use the pinned V1.1.3 stock image and validated Aircrack binary required by the [existing builder](../../tools/release-image/README.md). A source rebuild undertaken only for public redistribution is outside the personal critical path.
- Locate the Phase 4.5 DTB under build/backlight-investigation-20261206/candidate-pwm-owned-backlight-linux.dtb on the Arch workstation. Verify SHA-256 72a9e2edb56ddf5f1fb9d96c67278597683b1a5944fbdfa9462f0c3cfd1bd782 and retain the paired rollback. Use KIDDOS_ACCEPTED_LINUX_DTB for the future personal build. The stock KERNEL must retain SHA-256 3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be. The U-Boot DTB remains stock.
- Verify the source tree against d7dd700 for the accepted handheld components. The builder compiles fresh payloads, so compare their hashes against the owner-accepted UI and hardware-service hashes and record any toolchain/build-path drift before boot qualification. Keep the exact accepted binaries as reference. The new guard rejects drift and extra untracked files in the two trees copied wholesale by the builder.
- When separately authorized, build into a new output directory using the pinned Arch tools and documented input variables. Review manifest and SHA256SUMS, verify boot, Linux STORAGE and eventual GAMES layout, validate extracted SYSTEM and stock image checksum, and retain the exact flash candidate as an artifact.
- Inspect the unbooted image read-only. Review the seed file list, stock read-only defaults and writable partition root. Reject any personal media or artwork, saved game or state, Wi-Fi credentials, personalized settings, identity markers, SSH host keys or development artifacts. Runtime assets and built-in defaults are expected. First boot must create distinct runtime identities and a clean GAMES partition. Later register each card individually in Media Manager. Keep the canonical factory image media-free.

## Owner-only physical release sequence

1. Retain original cards and verified rollback inputs. Select an authorized disposable card and verify its physical identity independently of the Windows drive letter. Flash only the approved factory candidate to that card once authorized, and verify read-back before boot.
2. Observe first boot and stock resize, unique hostname and media partition creation, Home with empty categories, offline-by-default Wi-Fi and the accepted control baseline. Verify a normal cold start and recovery with the retained rollback path.
3. After the designated-card sync and playback checks in the [overnight handoff](OVERNIGHT-HANDOFF.md) pass, repeat a verified flash for each authorized target card. Register and personalize one handheld at a time. Keep settings in Parent Center and record accepted device/card associations.
4. Preserve copies of the verified factory image, its manifest/checksums, known-good rollback inputs and the personal operational records. Arrange owner-approved per-device data backups and restore checks separately from Media Manager. Keep backups and personal media outside Git.
