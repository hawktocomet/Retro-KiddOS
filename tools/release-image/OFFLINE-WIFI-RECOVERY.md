# Offline Wi-Fi and SSH diagnostics

## Evidence from the failing compact card

The inserted card identity matched the supplied serial and CID. Its RETROPIXEL,
STORAGE, and GAMES partitions were mounted read-only; STORAGE used ext4
`noload`/`norecovery`. No card files were modified.

The FAT diagnostics show this sequence:

1. The validated Aircrack module was selected on the first recorded boot.
2. The wireless health check deferred because
   `kiddos-runtime-integrity.service` was not active yet.
3. That boot shut down without a certified marker. The following boot recorded
   `unclean-fallback`, cleared the selected module, and returned to the stock
   driver.
4. Later boots recorded the Wi-Fi preference as enabled, ConnMan and `sshd`
   active, and `wlan0`/`p2p0` present. This proves service and interface startup;
   it does not prove association or SSH reachability.

The health timer and runtime verifier were both wanted by KiddOS without an
ordering dependency. A timer firing while runtime verification was still
running therefore took the documented deferral path. The next boot treated the
uncertified attempt as unclean and reverted to the stock driver. The host test
does not establish whether this was the only reason the owner could not
associate with the home network.

The stock kernel, accepted Linux DTB, KiddOS UI, and hardware service on the
card match their recorded accepted hashes. The system image contains the stock
8188eu module and RTL8188EU firmware. The boot log records the wireless
interfaces, while the persistent journal unit failed because the supplied
system does not include `/usr/bin/findmnt`. The new candidate reads mount
identity from `/proc/self/mountinfo` and records ConnMan, D-Bus, supplicant,
driver, firmware, USB IDs, radio preference, and SSH service state without
recording SSIDs or credentials.

## Candidate recovery behavior

The candidate waits for runtime integrity before starting wireless health
checks, so the first health decision cannot race that verifier. The local
recovery unit accepts an explicit marker on the RETROPIXEL partition and does
not require SSH. It enables the Wi-Fi preference, starts D-Bus, ConnMan, and
`sshd`, and re-arms the validated Aircrack module only when the installed
module checksum matches. It preserves saved ConnMan profiles and does not
reboot the handheld. A normal local reboot is needed to load a re-armed module.

The marker is a small text file at
`RETROPIXEL/KIDDOS-DIAGNOSTICS/RESTORE-NETWORK`:

```text
KIDDOS_RESTORE_NETWORK_V1
request-id=1
```

The request ID makes repeated boots idempotent. A new recovery request uses a
different ID. No marker has been placed on the failing card; it remains
read-only evidence. Validate this recovery service only on a separately
authorized disposable card after reviewing its candidate image.

## Retrieving evidence

The currently inserted failing card has credential-filtered logs on its FAT
partition. To copy those readable logs without root access:

```sh
mkdir -p ~/kiddos-owner-evidence-2026-12-09
cp /run/media/hawk/RETROPIXEL/KIDDOS-DIAGNOSTICS/factory-boot.log* \
  ~/kiddos-owner-evidence-2026-12-09/
```

The corrected candidate stores persistent diagnostics on STORAGE. To retrieve
only the credential-filtered diagnostic directory from the verified card,
without mounting ext4 or replaying its journal:

```sh
sudo bash tools/release-image/retrieve-safe-boot-diagnostics.sh \
  /dev/disk/by-id/mmc-SU08G_0x237f9ad1 \
  ~/kiddos-owner-evidence-2026-12-09-candidate
```

The retrieval helper verifies the card serial, CID, capacity, partition UUIDs,
and read-only mount state. It uses read-only `debugfs` and copies no journal,
network profile, media, or credential file. It refuses to reuse an existing
output directory.

## Physical acceptance still required

Owner acceptance must verify that Parent Center can enable Wi-Fi, scan for the
home network, save the network, complete association, obtain an address, and
reach SSH after the boot. Until then the candidate is not a recovered or
accepted handheld.
