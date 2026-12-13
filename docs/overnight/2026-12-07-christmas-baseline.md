# KiddOS Christmas OS baseline acceptance report

**Status:** Provisional Christmas OS baseline. The corrected candidate passed a targeted physical deployment and owner-reported boot acceptance. A complete fresh-image flash and broad functional acceptance remain pending.

**Source:** `factory/kiddos-owned-boot` at `faba14982c7dfaa7e21401961ab15bcec97c6781`.
**Milestone tag:** `kiddos-owned-boot-provisional-2026-12-07` (points to the source commit above; does not mark a full-image flash as accepted).

## Decision and recovery history

The original stock first-boot installer and handheld-side partition resize path was not retained. Earlier factory work exposed multiple independent boot and provisioning failures. The first factory candidate displayed its boot logo but did not reach Home. Read-only card inspection showed that partition expansion and GAMES creation had occurred, so the logo stall alone did not identify a bootloader failure. Investigation then found a shell syntax defect in the transformed stock startup script and a seeder lookup that expected the wireless payload in the wrong directory. Both were corrected in later candidates.

The release architecture now prepares RETROPIXEL, STORAGE, and GAMES completely on the host. The retained U-Boot and stock kernel boot KiddOS through systemd. First boot creates device identity locally; it does not install the OS, resize partitions, copy a stock configuration tree, or reboot to finish setup.

A repacked-kernel experiment at `95e0abb` failed to boot. In the controlled A/B test, replacing only its KERNEL with the original stock file restored boot to KiddOS Home. The stock kernel then passed navigation, brightness, volume, Parent Center, normal shutdown, and a subsequent cold boot. Those tests apply to that A/B candidate and are not attributed to the final corrected image.

The repack experiment also damaged the initramfs `/dev/console` entry: stock contains a character device (major 5, minor 1, mode 0600), while the repacked archive contains a zero-length regular file at the same path. The repack changed additional cpio metadata and payloads. This is a credible explanation for an early startup or diagnostic failure, but the evidence does not prove it was the sole cause. Broad initramfs repacking remains prohibited.

The accepted path therefore retains the stock KERNEL byte-for-byte and adds the supported `nosplash` argument to the selected boot configuration. `nosplash` suppresses the stock secondary splash while preserving the custom U-Boot logo. STORAGE was reformatted with the stock-checker-compatible EXT4 feature set; filesystem checks remain enabled. Wireless diagnostics were moved off early initialization so they do not gate the normal Home startup path.

Continuous branding was investigated and deferred. The unchanged initramfs clears the console before it processes `nosplash`; removing that argument restores the stock splash, not the KiddOS logo. SYSTEM has no suitable existing early framebuffer renderer. Replacing the embedded splash would require changing KERNEL, which is outside the accepted constraints.

## Corrected image and physical evidence

The owner deployed the corrected candidate to the disposable 8 GB card by replacing STORAGE and selected FAT files. This was not a fresh write of the whole image. Read-back checks passed for SYSTEM, SYSTEM.MD5, KERNEL, KERNEL.MD5, the STORAGE partition hash, and the `nosplash` boot configuration. FAT32 and EXT4 checks passed; the card was safely removed.

The owner observed the custom KiddOS bootloader logo, no secondary stock branding, a black screen between the logo and KiddOS Home, and a successful normal shutdown and repeated cold boots. The initial boot took about 120 seconds; the second and third cold boots took about 20 seconds each. The owner accepts repeatable 20-second startup as satisfactory for Christmas. The initial delay is unexplained. No navigation, brightness, volume, or Parent Center test is attributed here to the final corrected candidate.

Host-side image, filesystem, runtime inventory, boot dependency, and checksum validation passed. These results do not establish physical acceptance of a full raw-image write. The corrected candidate remains the **provisional** Christmas OS baseline pending a complete fresh-image test and consolidated owner acceptance.

## Artifact manifest

| Item | Value |
| --- | --- |
| Source commit | `faba14982c7dfaa7e21401961ab15bcec97c6781` |
| Raw image | `build/factory-release/20261207-kiddos-owned-boot-faba149/kiddos-owned-boot-2026-12-07.img` |
| Raw bytes / SHA-256 | `7948206080` / `e0b4b14ad3326a9486781c597dbdf08ab7b04eee2bceaeb29edee1a5a17387af` |
| Compressed image | `build/factory-release/20261207-kiddos-owned-boot-faba149/kiddos-owned-boot-2026-12-07.img.gz` |
| Compressed bytes / SHA-256 | `2183650937` / `f4d49838575a84e069b332d1c4ebdf105ab4fa0be813a43026aa2b69c8d7de2b` |
| Original stock KERNEL SHA-256 | `3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be` |
| Accepted Linux DTB SHA-256 | `72a9e2edb56ddf5f1fb9d96c67278597683b1a5944fbdfa9462f0c3cfd1bd782` |
| Original stock image SHA-256 | `5239be9be3de5fe0cb41451de4ae478acb574f2e9e96420b3e956127e5504acd` |
| Accepted UI SHA-256 | `4115713ab5a4c1615a522e76aee88b3f97da59bf6caea37fd99a40f664970cc1` |
| Accepted hardware-service SHA-256 | `b7798907ca044ea1cad9e130900a4dc0ccd0524729adfc4de2435eb5e24f8c24` |

The authoritative machine-readable record is [`baseline-manifest.txt`](baseline-manifest.txt). `SHA256SUMS`, `manifest.txt`, `architecture.md`, `filesystem-validation.txt`, `physical-test-deployment.md`, runtime inventory, and diagnostic retrieval script remain beside the image. The raw and compressed image checksums were recomputed during this assignment and match the recorded values. The pinned KERNEL value is also recorded in the build manifest and retained A/B evidence.

## Known limitations and deferred engineering

- A complete fresh-image raw write and complete physical functional acceptance remain pending.
- First boot once took about two minutes; the cause is unknown. Repeatable later boots were about 20 seconds and accepted by the owner.
- The black interval between the custom logo and Home remains; continuous branding is deferred.
- Persistent STORAGE journal service failure was observed during earlier testing; the FAT diagnostic fallback worked. No new card diagnostics were retrieved overnight.
- Wireless shutdown certification remains an open observation.
- No sub-15-second startup work, initramfs modification, kernel work, or cosmetic boot engineering is planned.
- Physical media, gameplay, display, audio, controls, and save acceptance are separate owner tests.

## Outstanding physical acceptance checklist

1. Confirm the preserved image checksums and retrieve the retained boot diagnostics from the disposable card using the command below after independently identifying the card.
2. Use the disposable test card for the upcoming compact candidate. Confirm full partition geometry and filesystem checks on the host before safe removal.
3. Perform a complete fresh-image boot. Confirm KiddOS Home, repeat cold boot, shutdown, and absence of a first-boot installer or resize reboot.
4. Review boot timing and the black transition in one consolidated report. Test navigation, brightness, volume, Parent Center, offline default, and normal shutdown.
5. Keep the original working cards intact until the compact candidate passes acceptance.

The existing retrieval script validates the 7,948,206,080-byte card capacity, MBR identifier, partition geometry, boot UUID, and STORAGE UUID. From the repository root, set `CARD` to the independently verified **whole disposable card** device path and run:

```sh
CARD=/dev/disk/by-id/VERIFIED_DISPOSABLE_CARD
OUT="$HOME/kiddos-boot-diagnostics-retrieved-$(date +%Y%m%d-%H%M%S)"
sudo build/factory-release/20261207-kiddos-owned-boot-faba149/retrieve-boot-diagnostics.sh "$CARD" "$OUT"
```

The placeholder must be replaced only after checking `lsblk` model, serial, transport, capacity, and partition identity. The script reads without mounting or repairing the card. Existing evidence under `~/kiddos-boot-evidence-20261207`, `~/kiddos-boot-evidence-success-20261207`, `~/kiddos-kernel-ab-test`, `~/kiddos-cleanup-logs`, and `~/kiddos-faba149-rollback-*` is retained; no new card diagnostics were fetched.
