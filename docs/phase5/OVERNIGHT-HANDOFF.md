# Phase 5 overnight engineering handoff

The December 7 owner authorization and factory integration status are
tracked in the [factory image handoff](FACTORY-IMAGE.md).

**Desktop UX follow-up — December 8:** the current Arch source now has dynamic
managed-device profiles and a parent-oriented Qt redesign. Its migration,
verification, Windows limits, and physical acceptance status are recorded in
the [desktop UX handoff](../desktop-ux-architecture-2026-12-08.md). The Windows
package listed in this historical handoff predates that redesign.

**Result: Windows personal release candidate built, tested and pushed; factory provisioning repair built on Arch.** The accepted handheld runtime source, firmware and device binaries received no changes. The provisioning repair and native image construction are complete. The new factory image has not been flashed; physical first boot, SD synchronization, playback and rollout remain open. No device was deployed.

The latest factory candidate is documented in [factory image integration](FACTORY-IMAGE.md). Its raw image is `build/factory-release/20261207-provisioning-repair/kiddos-christmas-2026.img` (SHA-256 `4c0b640426c929f9199ce9a5a1094045180b3dd5a5ff72968d1e6101ddf93be1`); the compressed image is beside it (SHA-256 `aee8764f45d5f364e301ffcc773b8e9c41fe35816fafcacccaf7816cca2198fc`). Checksums and image-structure checks passed. The production initializer passed simulated interrupted-copy, retry, runtime-inventory, settings-preservation, resize-gating and wireless-policy tests. Physical bootability is not established.

## Candidate artifact

- Executable: [KiddOS Media Manager.exe](<../../build/phase5g/package-20261206-225459/dist/KiddOS Media Manager/KiddOS Media Manager.exe>)
- Folder: build/phase5g/package-20261206-225459/dist/KiddOS Media Manager. Keep the entire one-directory package together, including _internal and notices.
- Executable SHA-256: 5AACEB7AC54B6FCE3EB932B998C4D33CB16AB07990C64B67F18F6AAC262C5814.
- Built on Windows x64 with CPython 3.14.0, Qt/PySide6 Essentials 6.12.1, SQLite 3.50.4, PyInstaller 6.22.3, and checksum-verified bundled Gyan FFmpeg/FFprobe 9.1. The frozen application launched and used those bundled binaries to prepare and validate a synthetic AAC track.
- The package lives in ignored build output. [Build and operating instructions](../../desktop/README.md)

## Milestones and branch

| Phase | Result | Commit |
| --- | --- | --- |
| 5A | Accepted feasibility and architecture pushed before implementation | b3f94c3 |
| 5B | Qt Widgets shell, SQLite library, manually selected sources, activity, artwork and title review | 85c5ae6 |
| 5C | Background import/preparation, media selection policy, permanent cache, integrity validation, retries and candidate statuses | ee24d98 |
| 5D | Independent Blue/Purple/Green collections, playlist and season workflows, cartridge classification and exception review. FBNeo qualification remains open. | 12d6120 |
| 5E | Registration and Windows recognition, explicit sync confirmation, verified ownership, resume and staging discard, simulated qualification | 96aa441 |
| 5F preparation | Offline builder accepts exact approved DTB and checks factory seed assets. Physical validation and authorization remain open. | a03f123 |
| 5G candidate | Windows package, bundled tools, notices, local frozen integration smoke and optional artwork lookup. Clean-machine qualification remains open. | 8c29834 |

All listed milestones are pushed to origin/feature/phase5-media-manager. This handoff is committed and pushed as a follow-up on that branch. The feature branch descends from the accepted d7dd7001cfb22c61d16e412bbd3bafd27647a933. No release or main merge or push occurred. Windows Git commit identity was provided at command scope.

## Automated evidence

- **24 desktop tests passed**, including SQLite rollback and reopening, source preservation, ROM review, ordered export and shared artwork, invalid/corrupt preparations, direct and remux reuse, anamorphic video proportions, audio conversion, offline provider matching and a Qt import-to-sync integration test. The Qt test covered cancelled and confirmed previews on a simulated card.
- **Sync safety passed on simulated NTFS.** Tests covered duplicate and wrong identities, unavailable destinations, insufficient space, path traversal, Windows junctions and path limits, foreign files and saves, unowned identical files, modified managed files, missing files, checksum corruption, stale stage metadata, registration retry, and restart recovery after staging, old-file move, publication, manifest and receipt boundaries. Verified 4,295,032,832 bytes in 13.97 seconds including an independent read-back hash. This is a workstation measurement.
- **Eight native WSL suites passed** for catalog, refresh, Parent Center, music and movie/TV launch behavior. The image resource-safety suite passed all six tests and Bash syntax passed for the modified builder.
- **Read-only exFAT scan passed.** The Windows adapter identified the healthy GAMES volume and read its marker state. The first handle-info API failed on the exFAT root with WinError 87 and was replaced by the compatible handle query.
- **Packaging failures resolved.** Windows PowerShell ended the initial version subprocess early when piping to Select-Object, and a later invocation lost embedded Python quoting. The final packaging run used complete subprocess output, verified bundled checksums and passed the frozen application preparation test.
- **Unperformed:** real exFAT write and recovery, physical ejection, full game/music/movie/episode playback and thermal acceptance, clean Windows machine install, live metadata providers, visual native picker selection, and factory-image physical boot. The Arch image build and simulated initialized-runtime checks are complete; device bootability remains unverified. Blue passive SSH metadata collection timed out at the known endpoint. No physical acceptance is claimed.

## Decisions and remaining risks

- The approved architecture is implemented for the core workflow. Windows currently uses read-only volume polling, volume-GUID binding and filesystem checks, with ejection delegated to Windows. The library uses local fixed NTFS. An exact clone can remain indistinguishable if it is the only observed card and Windows exposes identical evidence. The staging journal is forward-recovery oriented. Unpublished staging can be discarded; a conflicting publish stops and preserves the evidence for review.
- The software-first profile is provisional. It encodes H.264 Main Level 3.1 and accepts eligible Main or Baseline streams within candidate limits of 8-bit 4:2:0, 640 pixels per axis and 30 fps, with AAC-LC for video and MP3/AAC for music. It preserves display proportions. HDR sources require an SDR version. Preparation selects default picture and audio streams and discloses when extra streams are omitted. No final decoder, performance or thermal limits were established.
- Playlist reordering is implemented with ordinal filenames and can invalidate a previously checkpointed track path. The accepted handheld owns resume, settings, presentation and saves. No desktop preference sync or handheld aspect-mode change was made.
- Local NFO titles, sidecars, embedded track metadata/art and manual correction work offline. Optional TMDB exact-title/year, Libretro cartridge artwork and Cover Art Archive release-ID matching are built in and tested without live credentials. Access and matching in real libraries remain unqualified. ScreenScraper, fuzzy matching and broader title metadata services are deferred. Manual art keeps the personal workflow available.
- Arcade sets remain in review until there is a verified deployed FBNeo revision, corresponding DAT and dependencies. Representative console platform playback remains a physical gate. Before hardware work obtain the exact MPV build and SDL scaling support, X/Y evdev codes for any future aspect change, effective RetroArch native save paths and available historical decoder and thermal records from Arch or a later passive capture.
- Public redistribution clearance, corresponding-source bundling and unrelated vendor rebuilds are stretch work. The local package retains original notices and binary provenance.

## Physical qualification after owner authorization

Use a designated disposable SD card and separate temporary Media Manager library for the first pass. Preserve original cards. The owner can evaluate the following as one session and return consolidated results.

1. Follow [factory preparation](FACTORY-IMAGE.md) to inspect and checksum the already-built clean candidate. Flash only the designated disposable card after independently verifying its physical identity. Verify first boot/resize, the new GAMES volume, Home, default offline Wi-Fi, accepted controls and an ordinary cold boot before any personal media is installed.
2. With the qualified card in Windows, confirm the displayed GAMES volume, register it to the designated device, and sync a small synthetic or explicitly authorized mix of one supported cartridge game, movie, playlist and multi-episode season. Review expected files and storage, verify completion, and safely eject using Windows. Boot normally and verify artwork, ordering, launchability and startup discovery.
3. On the disposable card, validate repeated no-op sync, changing a collection, removal without altering an unrelated save/file or Parent Center preferences, and the expected playlist resume behavior after a reorder. Under a separately controlled destructive-test window for this disposable card, test a >4 GiB write and a bounded interrupted copy during staging, then reinsert, verify recovery and use Windows safe removal. Preserve the prior verified candidate and stop on unexpected writes or hash conflicts.
4. Qualify complete movie and unaltered TV episode playback, episode progression, representative playlists and game cores. Record dropped frames, A/V sync and temperature and review seeking and resume. Validate FBNeo only with a matching DAT and known valid sets. Advance the prepared profile from candidate only after these physical results. A separately approved X/Y aspect enhancement has its own gate.
5. Once the designated card passes, flash/verify the approved factory candidate on the authorized Blue, Purple and Green target cards, register each independently, assign personal collections, apply presentation and settings on each handheld and verify cold start. Preserve the clean factory image, checksums, rollback instructions, original media and owner-approved final backups outside Git.

**Remaining owner evaluation:** flash the verified candidate only to the designated disposable acceptance card, then return consolidated first-boot and functional feedback. The December 25 critical path continues through designated-card qualification, playback/profile validation, registration and personalized provisioning of the authorized handhelds, and final backup/recovery verification. Public distribution is outside that path.
