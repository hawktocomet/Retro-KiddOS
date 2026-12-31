# Pass 13 SYSTEM SquashFS and Cold Storage Investigation

## Current image and space

Pass 10.2 SYSTEM is 1,118,568,448 bytes. Its reproducible assembly uses LZO
`lzo1x_999`, level 9, 512 KiB blocks, fragments, no tailends and a fixed
reproducible timestamp. Green's existing boot/FAT partition is 2.0 GiB and
had about 950.3 MiB free at read-only inspection. Partition geometry remains
unchanged.

## Actual pinned-kernel compressor support

The vendor kernel is Linux 4.4.189. Its embedded config was not available
through `/proc/config.gz`, so support was checked with small, temporary
SquashFS files on Green: each was built with the host `mksquashfs`, copied to
`/tmp`, mounted read-only through the running 4.4.189 kernel, read back and
removed.

| Compressor | Green 4.4.189 mount/read result |
|---|---|
| gzip | Supported |
| LZO | Supported |
| LZ4 | Rejected as unsupported |
| XZ | Rejected as unsupported |
| Zstandard | Rejected as unsupported |
| LZMA | Rejected as unsupported |

The temporary tests prove support, not comparative performance. The broad
compressor menu in the host's `mksquashfs` is not a valid proxy for the
device's kernel.

## Performance and safety decision

No full alternate SYSTEM candidate was assembled, no cold caches were dropped,
and no large read stress was imposed on Green. Therefore there is no
measurement for LZO versus gzip on full image size, decompression, dynamic
library loading, SDL startup, or first Home. No SD read-throughput number is
claimed. The available cold/warm SDL difference remains about 1.449 s versus
141 ms, but the existing warm DRM trace found no long ioctl wait and tracing
perturbed timings. Storage misses, decompression and graphics-driver
initialization have not been individually separated.

The reproducible LZO settings remain in place. Changing to gzip or a different
block size without repeated Green cold-cache measurements would trade boot
partition headroom and build/image behavior on an unverified assumption. No
partition, update staging or rollback capacity change is made.
