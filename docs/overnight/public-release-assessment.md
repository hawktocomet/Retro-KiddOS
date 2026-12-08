# KiddOS public release readiness — December 8, 2026

## Decision

The source repository's top-level license is GPL-3.0-or-later. A public source
release is not ready. No public release or firmware redistribution was made.
Personal Christmas-device preparation can continue independently using the
owner's original stock firmware.

## Identified license records

| Component | Evidence found | Release action |
| --- | --- | --- |
| KiddOS source | Root `LICENSE`: GPL-3.0-or-later. | Keep source notices and identify the exact files covered by this license. |
| Libretro Gambatte core | Runtime inventory contains `gambatte_libretro.so`; Libretro identifies Gambatte as GPLv2 and links its source repository. | Match the shipped binary to an exact source revision/build recipe and include its license/source offer. [Libretro Gambatte](https://docs.libretro.com/library/gambatte/) |
| Cheat database files | `device/working-ui/cheat-data/LICENSE` and `NOTICE.md` identify libretro-database revision `349eee8f742f3990570f210b2f15da7614acab88` and CC BY-SA 4.0. | Preserve attribution and share-alike terms; separately review whether all selected entries should be distributed. |
| UI icon sets | CC0, ISC (Lucide), and MIT (Tabler) notices are present in their asset directories. | Preserve notices in any image or source package. |
| Cabin font | The mandatory font originates from stock firmware; upstream Cabin is published under SIL OFL 1.1. The source repo does not keep the exact font file with its OFL/FONTLOG records. | Verify the installed font's identity and include its matching OFL/FONTLOG with the font. [Cabin upstream](https://github.com/impallari/Cabin) |
| Qt for Python | Arch development pins PySide6 Essentials 6.12.1. Qt for Python documents LGPLv3/GPLv3 and commercial distributions. | Preserve the selected community-license materials and verify the packaged Qt libraries and notices against the Windows package. [Qt for Python licenses](https://doc.qt.io/qtforpython-6/licenses.html) |
| FFmpeg | Windows personal packaging uses a Gyan FFmpeg/FFprobe 9.1 Essentials GPLv3 build with libx264; package code retains publisher notices. | Public binary distribution needs the exact corresponding source, build configuration, modifications, and license notices. The current source repo does not include that full source bundle. FFmpeg's obligations depend on configure options. [FFmpeg legal guidance](https://ffmpeg.org/legal.html) |
| exfat-resize | Virtual growth tests used upstream v2.1.2 at source commit `4fa6385d6c53d2bcd8e34e4d72a3eb701facacc1`; the project is MIT-licensed. | If redistributed, retain its MIT license and version/source provenance. [exfat-resize](https://github.com/huven/exfat-resize) |
| Original stock firmware, KERNEL, and vendor components | These are preserved owner-supplied inputs. No redistribution permission or complete vendor-license inventory was established. | Do not publish them. Prefer a builder that accepts a user-supplied stock image and emits only authorized components. |

## Remaining clearance

- Produce a complete SBOM for the entire SYSTEM image, U-Boot and firmware,
  Python wheels, frozen Qt package, FFmpeg binary and all emulator cores.
- Match each binary to its source revision, license, build flags and required
  corresponding-source delivery. Verify GPL/LGPL combination and packaging
  obligations with a qualified reviewer before distributing binaries.
- Confirm the rights for factory artwork, theme content, game-associated cheat
  entries, copied fonts, and any user-selected media examples. Synthetic media
  used by this assignment is temporary and is not in Git or the compact bundle.
- Inspect the actual public repository contents for private development data,
  backups, stock firmware, credentials and ignored build artifacts before a
  public release.
- Keep the compact image as a local, physically unaccepted candidate. The
  portable manifest includes hashes and paths for bundled runtime files, not
  personal media or credential values.
