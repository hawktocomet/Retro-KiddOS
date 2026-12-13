# KiddOS development roadmap

This backlog follows the single-player product boundaries in
[`CURRENT-PRODUCT-DIRECTION-2026-11-30.md`](CURRENT-PRODUCT-DIRECTION-2026-11-30.md).
Host evidence, Green hardware acceptance, and distribution clearance are
separate gates.

## 1. Green development console bring-up

- Record hardware identity and storage state without copying identities or
  personal state from another console.
- Establish recovery, read-only inspection, safe deployment, and rollback
  procedures for Green.
- Validate the current single-player baseline on Green before testing new
  branches. Record version, hashes, firmware inputs, test cases, and rollback
  evidence.
- Keep finished Christmas consoles out of deployment scripts and default
  targets.

## 2. Content-free factory validation

- Pin source commits, toolchain, package versions, firmware inputs, and build
  environment.
- Accept proprietary firmware only as a user-supplied input where required;
  do not redistribute vendor binaries without permission.
- Exclude ROMs, personal media, credentials, SSH keys, parent PINs, device
  identities, saves, and personal settings.
- Validate image assembly, filesystem geometry, provisioning, recovery, and
  readback on host-generated media before Green boot testing.
- Run content-free build and validation checks automatically in CI from pinned
  inputs; publish an input/version manifest and output hashes with each
  candidate. Keep regression results and licensing clearance as separate
  release gates.
- Record input manifests and artifact hashes. Call a build reproducible only
  after an equivalent rebuild is demonstrated.

## 3. Media Manager and the SD-card contract

- Reconcile the preserved local-only Media Manager branches and acceptance
  work before implementation resumes.
- Define import, copy, rename, replace, delete, artwork, and error recovery
  against one versioned SD-card contract.
- Keep content management in Media Manager and content visibility and launch
  behavior in KiddOS.
- Decide on a separate repository only if independent release cadence or
  platform support justifies it.

## 4. Artwork and performance

- Set a 720-pixel longest-edge limit, preserve aspect ratio, and never upscale.
- Specify formats, alpha/animation policy, filenames, and folder association
  for games, movies, TV, playlists, tracks, and albums.
- Test decoding errors, orientation, transparency, color profiles, and large
  inputs.
- Measure memory and scrolling performance with representative libraries on
  Green; bound cache size and verify replacement invalidation.

## 5. Open-source release readiness

- Produce an SBOM for source and shipped components, including firmware,
  emulator cores, Qt/Python packages, FFmpeg, fonts, artwork, and generated
  catalogs.
- Match each distributed binary and asset to its exact source, build recipe,
  license, and required notices or corresponding-source offer.
- Resolve redistribution rights for firmware and vendor inputs.
- Publish source-only or content-free artifacts only after the matching
  license review is complete. Do not publish a firmware image, proprietary
  binary, or unreviewed artwork.

## 6. Product regression backlog

- Track existing UI issues against explicit acceptance criteria and host tests.
- Resolve hardware-dependent behavior only on Green after its bring-up gate.
- Keep Story and audiobook behavior in the single-player product baseline;
  record any further changes on reviewed short-lived branches.
- Multiplayer is retired from the active backlog. Its historical branches and
  records remain preserved without further product development.
