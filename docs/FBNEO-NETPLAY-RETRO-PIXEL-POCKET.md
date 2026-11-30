# Retro Pixel Pocket — FBNeo Netplay Setup

**Test date:** November 30, 2026  
**Game:** Pretty Soldier Sailor Moon (`sailormn.zip`)  
**Core:** FinalBurn Neo (`fbneo_libretro.so`)  
**RetroArch:** 1.20.0  
**Network:** Local Wi-Fi

## 1. Device roles and network details

| Device | Role | IP address |
|---|---|---|
| Blue Retro Pixel Pocket | Netplay host / Player 1 | `192.168.0.89` |
| Purple Retro Pixel Pocket | Netplay client / Player 2 | `192.168.0.111` |

Netplay port: `55435`

Both devices use:

```text
/usr/lib/libretro/fbneo_libretro.so
/storage/roms/arcade/sailormn.zip
```

## 2. Blue — prepare the Netplay eligibility bypass

Blue initially rejected FBNeo with:

```text
[ERROR] [Netplay] Core does not support netplay.
```

The core binary and `.info` file were identical on both devices. The problem was RetroArch's core-info savestate eligibility check.

A temporary configuration override bypasses that check.

**On Blue:**

```bash
printf 'core_info_savestate_bypass = "true"\n' > /tmp/kiddos-netplay-bypass.cfg
```

This is a temporary file in `/tmp`; it does not permanently change the main RetroArch configuration.

## 3. Blue — launch RetroArch as host

**On Blue:**

```bash
retroarch --verbose --libretro /usr/lib/libretro/fbneo_libretro.so --config /storage/.config/retroarch/retroarch.cfg --appendconfig /tmp/kiddos-netplay-bypass.cfg --host --port 55435 --nick Player /storage/roms/arcade/sailormn.zip
```

**Confirmed result:**

```text
You have joined as player 1
waiting for client
```

Leave RetroArch running while Purple connects.

## 4. Purple — stop EmulationStation

Connect to Purple over SSH from the development computer:

```bash
ssh root@192.168.0.111
```

Stop EmulationStation:

```bash
systemctl stop emustation.service
```

This frees the device to run RetroArch directly.

## 5. Purple — launch RetroArch as client

The exact command tested successfully was:

```bash
retroarch --verbose --libretro /usr/lib/libretro/fbneo_libretro.so --config /storage/.config/retroarch/retroarch.cfg --appendconfig /tmp/kiddos-netplay-bypass.cfg --connect 192.168.0.89 --port 55435 --nick Player /storage/roms/arcade/sailormn.zip
```

Purple reported that it could not append the temporary bypass file:

```text
[ERROR] [Config]: Failed to append config: "/tmp/kiddos-netplay-bypass.cfg"
```

However, this did not prevent the connection. Purple successfully loaded the game and connected to Blue.

**Cleaner Purple command for future tests:**

Since Purple connected without the bypass, the unnecessary `--appendconfig` argument can be omitted:

```bash
retroarch --verbose --libretro /usr/lib/libretro/fbneo_libretro.so --config /storage/.config/retroarch/retroarch.cfg --connect 192.168.0.89 --port 55435 --nick Player /storage/roms/arcade/sailormn.zip
```

This cleaner variation should be used for the next test; the original command is the one confirmed in the successful session.

## 6. Verified successful connection

Purple reported:

```text
[INFO] [Netplay] Your nickname changed to "Player (2)"
[INFO] [Netplay] Connected to: "Player"
[INFO] [Netplay] You have joined as player 2 (ping: 30 ms)
```

This establishes that:

- Blue can host FBNeo Netplay.
- Purple can connect as a second player.
- Both devices can load the same Sailor Moon arcade ROM.
- The connection was established with a reported 30 ms ping.

Gameplay was functional, although performance was not yet satisfactory.

## 7. Important findings

1. The FBNeo core binary was not the difference between Blue and Purple.
2. Blue's RetroArch core-info eligibility check was the source of the misleading unsupported-core rejection.
3. `core_info_savestate_bypass = "true"` resolved that rejection on Blue.
4. Purple did not require the bypass to join.
5. The correct host syntax is `--host --port 55435`, not `--host 55435`.
6. EmulationStation must be stopped before launching RetroArch directly on Purple.

## 8. Next steps

- Preserve these working commands as the baseline.
- Investigate gameplay performance, frame pacing, audio synchronization, and Wi-Fi stability.
- Test other multiplayer-capable FBNeo arcade titles.
- Eventually integrate device discovery and host/client launching into Retro KiddOS so multiplayer requires no manual SSH or command-line configuration.

**Known-good baseline:** Blue hosts; Purple connects; both use FBNeo and Sailor Moon; Purple joins as Player 2.
