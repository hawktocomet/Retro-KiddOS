# Wi-Fi and SSH Recovery Candidate Validation — 2026-12-09

## Result

The interrupted build completed assembly of a raw candidate image, but the
build process did not reach its normal finalization. It stopped after the
final RETROPIXEL partition had been extracted for validation. It did not write
the builder manifest, compressed image, or normal build-success record.

The raw image was independently checked against the saved build components
and passes the checks recorded below. It is a verified **candidate** image;
physical boot, home-network association, SSH reachability, and owner acceptance
remain pending. No physical SD card was written or changed.

## Image identity

- Source branch: `stabilization/wifi-ssh-recovery-2026-12-08`
- Source commit: `76ecaa40249c9142a76395e72aa8482feb2501ad`
- Image: `build/factory-release/20261208-wifi-ssh-stabilization-76ecaa4/kiddos-owned-boot-2026-12-07.img`
- Size: `7,948,206,080` bytes
- SHA-256: `f0ee2ca8959c5938d9f59a6404e07f6b6e741141f6fb2d326c850e411a479e54`
- The raw-image checksum is also recorded in the adjacent `SHA256SUMS` file.

## Read-back checks

- `sfdisk --verify` found no partition-table errors. The DOS MBR identifier is
  `0xc2d0771b`; the three partitions have the expected starts and sizes:
  RETROPIXEL `(32768, 4194304)`, STORAGE `(4227072, 2064385)`, and GAMES
  `(6324224, 9199616)` sectors. The raw image is exactly the expected card
  capacity.
- The image's RETROPIXEL, STORAGE, and GAMES regions match the retained
  `RETROPIXEL.final.fat`, `storage.ext4`, and `games.exfat` build files byte for
  byte. Their respective SHA-256 values are
  `778e3af11c0da233a2dcbf68a25bc58fb7136c746b7defc2ce4ec1a86697faf6`,
  `39315da3b230ec09f39ad44efdf0d19c9636a26b2c3eb4760e0dbec947df60a4`, and
  `e210c63cdd59dcd317f9ad2bfb4be02c3526bf1a0379f7aa41776f4b4c700b9e`.
- Read-only filesystem checks passed: `fsck.vfat -n`, `e2fsck -fn`, and
  `fsck.exfat -n`. Labels and identifiers match RETROPIXEL FAT32 UUID
  `1212-3801`, STORAGE ext4 UUID
  `66a1cba6-bd6c-4d85-8545-c508246ae2ee`, and GAMES exFAT GUID
  `2d5d765b-f0b0-4b5d-8e49-2dd77c6d5e5f`.
- The FAT-installed SYSTEM, KERNEL, and accepted DTB read back with SHA-256
  values `8e6dc5af0d37c7a179476297cf321a5e97ac3e9938993db39b2a6704bfc05bac`,
  `3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be`, and
  `72a9e2edb56ddf5f1fb9d96c67278597683b1a5944fbdfa9462f0c3cfd1bd782`.
  The installed SYSTEM and KERNEL MD5 sidecars also match their files. The
  selected no-splash boot configuration matches the generated expected copy,
  and the pre-partition bootloader region matches the accepted stock image.
- The installed SYSTEM hash matches the verified SquashFS build output. The
  image contains the offline recovery executable, mount-identity module,
  systemd unit, and target enablement. The recovery executable and unit hashes
  match their sources in commit `76ecaa4`. The build's systemd verification
  record reports success.
- Read-only STORAGE checks confirmed the expected Wi-Fi default, KiddOS slot
  and experience defaults, preselected validated Aircrack module, private
  diagnostics directory, required font, no cloned ConnMan profiles, and no
  generated SSH host keys.
- The Wi-Fi-focused host checks passed:
  `offline-network-recovery-test.py`, `factory-boot-diagnostics-test.py`,
  `wifi-startup-recovery-test.sh`, `retroarch-input-regression-test.sh`,
  `factory_audit_test.py` (6 tests), and `build_safety_test.py` (6 tests).

## Physical evidence and remaining limits

Read-only evidence from the failing card, documented in
`tools/release-image/OFFLINE-WIFI-RECOVERY.md`, confirms a startup race: the
wireless health check could run before runtime-integrity verification. A boot
without a certified marker then caused the next boot to revert from the
validated Aircrack module to the stock driver. Later captured boots showed
ConnMan, `sshd`, and wireless interfaces active, but did not prove association
to the home network or SSH reachability. This explains the observed wireless
driver fallback; it does not prove that the race was the only cause of the
connection failure.

Commit `76ecaa4` orders the wireless health check after runtime-integrity
verification, repairs offline diagnostics that depended on unavailable
`findmnt`, and adds an explicit FAT-marker recovery path that enables the Wi-Fi
preference and starts D-Bus, ConnMan, and SSH. It does not reboot the handheld.
No recovery marker has been put on the failing card. Applying this procedure
and confirming association and SSH require owner-directed physical acceptance
on an authorized card; a successful image check is not that acceptance.

The reusable 7.3 GiB work directory under
`/home/hawk/Projects/Retro-Pixel-Pocket/Build-Workspace/.kiddos-image-scratch-wifi-ssh-20261208/`
was retained because its final partition read-backs supplied the independent
image validation. The separate 4 GiB scratch run in this repository was a
failed, earlier diagnostics-only build (`state=failed`) that stopped at the
host `systemd-analyze` sandbox error; it was not used by commit `76ecaa4` and
is documented in the failed build log. Only that obsolete generated run was
removed after verifying the recovery image.
