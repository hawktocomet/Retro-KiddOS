# KiddOS build storage inventory — December 8, 2026

## Decision

Available SSD space was approximately 47 GiB at assignment start. No existing
large candidate was proven obsolete, unique-free, inactive, and reproducible
enough to delete safely, so no pre-existing directory or artifact was removed.
The compact factory build produced a duplicate with local absolute paths in its
manifest; that unaccepted generated candidate was replaced with a portable
manifest and is the only generated candidate approved for cleanup after its
replacement checks pass. Accepted release images and recovery evidence remain
untouched.

## Btrfs-aware inventory

Approximate `btrfs filesystem du` accounting (logical total / exclusive /
shared extents) at inspection time:

| Location | Approximate usage | Retention reason |
| --- | ---: | --- |
| `~/Projects/Retro-Pixel-Pocket/Build-Workspace` | 29.41 / 20.05 / 1.23 GiB | Generated release candidates, source work, and shared extents; provenance and latest-working status were not sufficiently clear for deletion. |
| `~/Projects/Retro-Pixel-Pocket/KiddOS-Factory/build` | 7.02 / 5.04 / 0.71 GiB | Accepted full-size image, rollback inputs, and diagnostics. |
| `~/Projects/Retro-Pixel-Pocket/KiddOS-Audit` | 2.58 / 2.58 / 0 GiB | Audit reports and retained evidence. |
| `~/Projects/Retro-Pixel-Pocket/Reference` | 9.20 / 9.00 / 0.20 GiB | Stock root filesystem (~5.1 GiB), recovery (~4.1 GiB), driver experiment (~2.5 GiB), production backups (~229 MiB), and supporting data. |
| `~/Build-Workspace` | 5.54 / 0.40 / 1.62 GiB | Mixed shared build data; ownership and references uncertain. |
| `~/RetroPixel-Kernel-Investigation` | 4.38 / 4.28 / 0.10 GiB | Unique investigation inputs/results and recovery evidence. |

All six locations were retained. Physical-card diagnostics were not retrieved.
The accepted raw and compressed image checksums and the source commit remain
recorded in [the baseline report](2026-12-07-christmas-baseline.md).

## Build artifact policy

`tools/release-image/artifact_policy.py` provides a bounded, SSD-backed scratch
area at `build/kiddos-scratch/`. It checks that the filesystem has at least
15 GiB free (the compact build asks for an 18 GiB reserve), records build state,
removes its own successful scratch automatically, retains the five newest
failed scratch trees with their logs, and offers inventory plus dry-run cleanup.
Unmarked and symlinked directories are never removed. Accepted output is stored
under a separate build directory and scratch cleanup cannot target
`build/factory-release/`.

Commands from the repository root:

```sh
python tools/release-image/artifact_policy.py
python tools/release-image/artifact_policy.py --apply
```

The second command applies only the displayed retention policy to marked failed
scratch. It does not clean arbitrary `build/` output. Large images and extracted
filesystems must stay on SSD-backed `build/`, not RAM-backed `/tmp`.

## Space accounting

- Start: approximately 47 GiB available.
- Pre-existing candidate cleanup: 0 GiB recovered; no safe candidate identified.
- The first compact artifact build briefly consumed about 2.1 GiB; it was
  generated, unaccepted output with local absolute paths and is superseded by
  the portable rebuild.
- The three superseded compact bundles and the 8 GB virtual image released about
  8.4 GiB of generated allocated extents after verification. This was temporary
  build churn, not deletion of an existing user artifact.
- Final: approximately 45 GiB available (about 2 GiB less free than at start).
  The retained compact candidate accounts for about 2.03 GiB exclusive; the
  Arch environment accounts for about 252 MiB and the retained failure log about
  14 MiB. The remaining difference is Btrfs metadata/shared allocation and
  other small build files. The 15 GiB reserve remains comfortably met.
