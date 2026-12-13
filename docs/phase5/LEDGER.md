# Phase 5 engineering ledger

## 5A in progress

- Entry: clean feature/phase5-media-manager at accepted d7dd700, verified with git status and merge-base.
- Scope: repository audit, isolated Windows experiments and architecture review. Physical writes and playback are deferred.
- Next: inventory storage, install isolated Qt and FFmpeg, audit scanner and launch rules, measure generated fixtures.

- Audited native catalog, launchers, controls, absolute resume paths and GAMES mapping. Playlist export order is path-based.
- Initial FFmpeg fixture passed both software and AMF encode and read-back validation. Qt native window creation/cancellation, SQLite and worker passed. Simulated interruption and duplicate marker observations passed.
- Initial regression command suffered shell quoting, and the first packaging command hit PowerShell brace parsing. Reran both with corrected commands. All eight focused regression scripts passed.
- Next: verify a minimal locked environment and record packaging, provider and physical acceptance boundaries.

## 5A ready for architecture review

- Commands: git status/rev-parse/merge-base, Windows read-only Get-Disk/Get-Partition/Get-Volume and workstation inventory, py -3.14 -m venv, pip install/check, publisher ZIP hash verification, Qt/media/transfer probes, PyInstaller one-directory, and eight native host regression scripts. Rerun instructions are in ../../tools/phase5a/README.md.
- Fresh version-pinned Essentials environment and frozen executable both passed Windows Qt, SQLite and native dialog-open/cancel smoke tests. A packaging rerun initially treated PyInstaller's ordinary stderr logging as a terminating PowerShell error. Retried without that redirection with successful package and execution.
- Complete: 20 decisions, native media contract, architecture, roadmap, provider screen, measurements and risks. No production implementation or device writes.
- Pending gates: successful native selections through the packaged app, provider qualification, exact deployed MPV/FBNeo/save-path evidence, exFAT transfer and recovery, and physical compatibility and acceptance. No blocker to architecture review.
- Next action: owner reviews the handoff and authorizes 5B explicitly.

- Commit note: Windows Git had no configured author identity. Use a command-scoped Codex identity for the local Phase 5A commit.

## Overnight execution

- Phase 5A approved and pushed at b3f94c3. Working tree was clean and accepted baseline verified.
- 5B in progress. Build a standalone local application and test with generated inputs. Physical writes, firmware builds, and deployment are excluded.

- 5B tested: source references, duplicate import, database reopen, membership rollback, and Qt startup. Credentialed metadata deferred; local sidecar art and manual edits implemented.

- 5B foundation pushed at 85c5ae6.
- 5C implemented provisional FFmpeg policy and immutable cache, background import preparation, retry and error reporting. Python unittest with generated fixtures passed 4 tests (conversion, direct, remux, cache reuse, audio, corrupt/invalid output and DB checks). Physical profile stays pending.

- 5C pushed at ee24d98.
- 5D collections, ordered playlists and season layouts implemented and exercised by six automated tests plus Qt startup. ROM review uses header evidence and manual confirmation; exact FBNeo DAT/core remains a blocker to arcade readiness.

- 5D pushed at 12d6120.
- 5E simulated sync and desktop integration: 23 Python tests passed, including interrupted staging, publish boundaries, duplicate and incorrect destinations, source corruption, reparse paths, long paths, ownership and 4,295,032,832-byte NTFS transfer (14.21 s including independent read-back hash). The eight existing handheld host suites passed. Read-only GAMES inventory found the expected volume. Replaced the exFAT-incompatible FileAttributeTagInfo call after observing WinError 87; read-only handle and marker lookup passed with GetFileInformationByHandle. Physical writes, eject, boot and playback remain pending.

- 5E pushed at 96aa441.
- 5F factory-image software preparation: opt-in checksum-pinned Linux DTB in an eventual disposable output image, unchanged stock kernel, and accepted seed-asset guard. WSL Bash syntax and six image resource-safety tests passed. Full build, read-back, physical boot, aspect change and physical playback remain outside overnight execution.

- Factory preparation pushed at a03f123. Blue metadata-only SSH timed out. The exact deployed MPV, FBNeo DAT/revision and RetroArch save-path evidence are still needed from Arch or a later passive capture.
- 5G personal package verified. Initial package checks uncovered a PowerShell native pipeline early-exit and a quoted Python argument issue; both were corrected. The final build started and completed a bundled FFmpeg/FFprobe preparation job; notices and executable SHA-256 retained. Final suite: 24 tests passed, including >4 GiB transfer in 13.97 s on simulated NTFS. Live providers and clean-machine packaging acceptance remain pending.

- 5G pushed at 8c29834. Final executable: build/phase5g/package-20261206-225459/dist/KiddOS Media Manager/KiddOS Media Manager.exe.
- Overnight software checkpoint delivered. Remaining Christmas gates and consolidated acceptance procedure are in OVERNIGHT-HANDOFF.md. Next owner authorization: Arch factory build and designated physical test card.

## December 7 factory integration

- Authorized factory build and flash of the designated 7,948,206,080-byte USB disposable only. Verified Windows metadata and blank FAT32 layout. Current Windows token is not elevated. No writes attempted.
- Inventorying pinned inputs and preparing independent builder validation and flash safeguards.

- Downloaded public stock V1.1.3 and verified pinned SHA-256. Stock MBR and STORAGE passed inspection. The normalized, compacted stock-only fixture passed FAT/ext4 checks, preserved the boot prefix and fits at 2,197,815,296 bytes. The real stock resize script was patched in a disposable copy and checked with sh -n. Parted simulation for 7,948,206,080 bytes allocated 9,199,616 sectors to GAMES.
- WSL native workspace now has an isolated Linux toolchain including SquashFS 4.7.5 and LZO. The mksquashfs/unsquashfs fixture verified protected metadata. Six factory tests, six build-safety tests, four existing release integration runners and Bash syntax passed. Stock/reference evidence retained under build/factory-validation.
- Factory run stopped in preflight before output creation. Exact accepted UI, hardware service, Linux DTB and Aircrack module are absent locally. Read-only Blue SSH timed out. The factory image, compressed image, final manifest, flash and physical read-back remain pending. Windows token was not elevated. Next action: make the four hash-pinned Arch inputs available, then build and validate before any presentation of the disposable card to an elevated writer.

- Factory integration resumed at 709e901. Independently matched all five Windows input SHA-256 values. Verified the authorized card is still present and the Windows process is unelevated.

- First full WSL run reached complete FAT/ext4 checks. The boot filename audit rejected a case-only SYSTEM.md5 spelling difference. Preserved the vendor name on write and applied case-insensitive FAT inventory comparison. The replacement build retains the failed run logs separately.
- Added a Windows writer with a unique reader and FAT volume binding, last-moment target revalidation, volume locking, and unbuffered SHA-256 read-back. Privileged I/O remains unperformed pending an administrator token.

- The second WSL build passed payload extraction and exposed a host-specific D-Bus group-name check. The same SquashFS showed the required mode 4750 and numeric owner 0:81. Changed the check to numeric IDs and verified the stored SYSTEM checksum, stock boot files, kernel and accepted DTB directly from the second image before the final rerun.

- Full WSL build passed at builder commit 7211d3d. The 2,197,815,296-byte raw and 1,942,078,163-byte gzip artifacts, manifest, checksums, and audit logs are copied to build/factory-release/20261207 and both artifact hashes were reverified after copying. Gzip expansion matched the raw hash. The raw image fits with 5,750,390,784 bytes to spare.
- Windows preflight passed against the actual image and authorized disk 4, and rejected a wrong reader/FAT volume binding without opening a raw device. Aligned write/flush/read-back passed on a disposable regular NTFS file. The session lacks elevation, so no physical write or read-back took place. Owner has the exact elevated command in FACTORY-IMAGE.md, followed by the clean media-free first-boot gate.

## Factory physical boot failure

- Flash and complete image-sized read-back matched a6cef828. Owner observed persistent splash and no Home. Windows reidentified the same disposable USB card; post-boot p2 grew to 1,056,965,120 bytes and p3 GAMES exFAT appeared at byte 3,238,002,688. Both on-card accepted binaries, the kernel and Linux DTB hash-match. First-boot partitioning and media seeding ran.
- Read-only FAT file capture completed. GAMES copy retained 815 readable files and Windows returned ERROR 1392 for 193 entries. Do not run repair. Full raw capture and STORAGE logs require an administrator token.
- Extracted stock and factory startup scripts. Bash syntax passes for stock autostart and fails on factory line 253: removing the volume command left a comment-only if body. Corrected that body with a shell no-op and added syntax gates for the transformed startup scripts. This is a confirmed startup defect; physical logs are still needed to establish the full failure sequence.
