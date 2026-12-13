# Physical boot acceptance evidence — 2026-12-07

## Controlled KERNEL A/B result

The factory candidate from `95e0abb` with repacked KERNEL failed physical boot. STORAGE mount count remained zero and no diagnostics were recorded. The owner then replaced only KERNEL on the disposable card with the original stock file:

- Stock KERNEL SHA-256: `3d93a7e8a2bd3e5b5a378ec8e0fcb841a85e9af1f95f62307bf41dc6629329be`
- Repacked KERNEL SHA-256: `64b69224b45ae46152f6179fb729a02c3d4007945c7a5564b24980f20c5971ff`

With only that file changed, the device showed the custom FAT/U-Boot logo, then the stock secondary splash, and entered KiddOS Home directly without an installation reboot. Navigation, brightness, volume, and Parent Center worked. Normal shutdown and a subsequent cold boot succeeded. STORAGE mount count was 2; runtime integrity recovered 0 files.

This controlled comparison establishes the stock KERNEL as the known-good baseline. It does not isolate the repack's single failure mechanism or constitute fresh-install acceptance of the corrected builder output.

## Preserved observations

- `kiddos-journal-storage.service` exited with status 1. Bounded diagnostics were nevertheless persisted to the boot FAT.
- Wireless shutdown reported `not-certified desired=aircrack`.
- The failed repacked-KERNEL boot had no persistent diagnostics because its startup did not reach the systemd diagnostic service.

Evidence locations supplied by the owner:

- `~/kiddos-boot-evidence-20261207`
- `~/kiddos-boot-evidence-success-20261207`
- `~/kiddos-kernel-ab-test`

These observations are retained without unrelated fixes. Repeat fresh-install acceptance of the corrected candidate, including the `nosplash` boot argument, remains pending.
