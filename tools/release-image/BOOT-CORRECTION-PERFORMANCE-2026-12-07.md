# Boot correction and measured timing

## Baseline from the successful physical boot

The retained boot log uses kernel monotonic timestamps. `check_disks` began at
about 3.80 s and reported the EXT4 check at 27.65 s: 23.86 s elapsed. STORAGE
mounted at about 29.05 s, GAMES at 29.19 s, and systemd queued `kiddos.target`
at 30.92–31.09 s. The checker's `FEATURE_C12` rejection and its 20-attempt,
0.5-second retry loop explain most of the measured check interval, but the
original log did not preserve the retry count.

The wireless-consume unit completed in about 0.63 s in one trace and reached
its 20 s timeout in another (35.39–55.39 s). KiddOS Home's actual start time
was not captured, so power-on-to-Home time cannot be reconstructed from these
logs.

## Corrected path and offline timing

- STORAGE is now formatted with exactly the feature set present on the
  checker-compatible stock STORAGE filesystem. The set excludes `orphan_file`,
  `64bit`, and `metadata_csum_seed`; the builder checks the complete set on
  assembled STORAGE and still runs `e2fsck` validation. `nofsck` is not used.
- The selector consumer no longer performs diagnostic fsyncs or global `sync`.
  Its systemd unit now runs after `kiddos.target` and udev/module loading, has
  no ordering edge into KiddOS hardware or Home, and has a 5 s bound. Driver
  selection still precedes `kernel-overlays.service`; attempt, health,
  unclean-failure, and clean-shutdown durability operations are unchanged.
- A local temporary-filesystem run of the corrected consumer completed in
  0.006844 s and moved the selector successfully. A minimal `systemd-analyze
  verify` graph including the deferred service returned 0. These are host
  checks, not handheld boot measurements.
- A 64 MiB EXT4 image made with the new feature flags passed the full feature
  inventory check and host `e2fsck -fn` in 0.012769 s. This checks the
  formatter output only; it is not a timing measurement from the retained
  handheld checker or a full-size STORAGE filesystem.

The correction removes the consumer's wait from the KiddOS Home dependency
path. The STORAGE feature correction is expected to eliminate the observed
unsupported-feature retry interval; the retained handheld fsck binary has not
been run against a newly assembled full-size STORAGE image in this session.
Therefore no post-change physical timing or 15 s power-on-to-Home claim is
made. Measure that after writing a corrected candidate to a disposable test
card; preserve the accepted working installation.
