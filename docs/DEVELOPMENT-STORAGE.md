# Development storage policy

KiddOS-Green is the primary active development repository and remains local at
`~/Projects/Retro-Pixel-Pocket/KiddOS-Green`. Foundation and every registered
Git worktree stay intact. Do not move a worktree root or remove its `.git`
administrative metadata to reclaim build space.

## Active Green inputs

Keep the latest corrected Green image, its reports, and the pinned inputs
needed to rebuild it on the laptop:

- Corrected image workspace:
  `~/Projects/Retro-Pixel-Pocket/KiddOS-Green-ImageWorkspace-20261213/`
- Pinned UI, hardware service, accepted DTB, and Wi-Fi module:
  `~/Projects/Retro-Pixel-Pocket/KiddOS-Green-ImageWorkspace-20261213/active-inputs/`
- Pinned stock V1.1.3 image:
  `~/Projects/Retro-Pixel-Pocket/Archives/RETRO-PIXEL-POCKET-V1.1.3.img`

The local active-inputs manifest records the accepted SHA-256 values. Keep
these paths available to Factory build commands; the basement share is not a
build-time dependency for the active Green workspace.

## Historical and inactive data

Use `/mnt/basement-d/KiddOS-Archives/` as the default location for historical
firmware images, superseded image candidates, completed build outputs, large
generated root filesystems, and inactive workspaces. Preserve source snapshots,
logs, manifests, and Git metadata in the archive. Reclaim local space only
after the destination copy has been read back and its SHA-256 checksum matches
the recorded archive checksum.

Archive generated `build/` subdirectories while leaving registered worktree
roots, source trees, uncommitted changes, branch references, and Git
administrative files in place. Before archiving a whole inactive repository,
check its worktree registrations and include the full repository metadata.

## Private recovery and diagnostics

The basement share currently mounts as CIFS with local mode bits `0755`; treat
it as unsuitable for private recovery material. Keep device recovery images,
private backups, Green boot-failure evidence, and diagnostic logs that may
contain device identifiers or personal data on the laptop unless the owner
confirms a protected/encrypted destination. Never use the share for Blue or
Purple material. Preserve both Green boot failure evidence and diagnostic logs
when archiving adjacent build outputs.

For each archive, record the source path, included files, archive SHA-256, and
verification result. Never delete the only copy of source, an uncommitted
change, a diagnostic record, or recovery data.
