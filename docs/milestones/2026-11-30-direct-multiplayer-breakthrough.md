# Direct Handheld Multiplayer Breakthrough

**Date:** November 30, 2026  
**Status:** Two-device gameplay verified; three-device gameplay remains untested.

## Summary

Successfully played Sailor Moon (FBNeo) between the Blue and Purple Retro Pixel Pocket handhelds over a direct handheld-to-handheld network connection.

Both devices retained their normal home Wi-Fi connections and SSH access while using a separate direct link for multiplayer.

This is the first confirmed end-to-end multiplayer gameplay milestone for Retro KiddOS. This was real gameplay, not merely a successful network connection or ping test.

## Hardware and network

| Device | Hostname | Home Wi-Fi SSH address | Direct-link address |
|---|---|---|---|
| Blue | RPPBLUE | `192.168.0.89` | `10.0.0.1/24` |
| Purple | — | `192.168.0.111` | `10.0.0.2/24` |

The direct network interface is `p2p0` on both devices.

- Blue `p2p0` MAC: `56:e4:bd:cc:b3:8b`
- Purple `p2p0` MAC: `56:e4:bd:cc:b3:a1`
- Both direct interfaces were UP.
- Both devices remained connected to the home router through `wlan0`.
- SSH remained available over `wlan0`.
- The direct link used a separate AP/client setup over `p2p0`.
- Standard Wi-Fi Direct P2P was not supported by the tested setup.

### Known-good direct-link configuration

Blue acted as the access point:

```ini
ssid="RetroPixelDirect"
mode=2
frequency=2412
key_mgmt=WPA-PSK
psk="12345678"
ap_scan=2
```

Purple used the same SSID and PSK, without the AP-specific `mode=2` and `ap_scan=2` settings.

Tested startup command:

```sh
wpa_supplicant -B -Dnl80211 -i p2p0 -c /tmp/p2p/p2p.conf
```

Static addresses:

- Blue: `10.0.0.1/24`
- Purple: `10.0.0.2/24`

**Important:** This is a working experimental configuration, not yet the final automated connection workflow. Do not disrupt `wlan0`, normal Wi-Fi, or SSH while developing the direct link.

## Verified RetroArch gameplay

Both devices used:

- Core: `/usr/lib/libretro/fbneo_libretro.so`
- ROM: `/storage/roms/arcade/sailormn.zip`
- Direct-link network: `p2p0`
- Port: `55435`

Temporary config used on both devices:

```ini
libretro_info_path = "/tmp/cores"
core_info_savestate_bypass = "true"
rewind_enable = "false"
```

Saved as `/tmp/kiddos-netplay-bypass.cfg`.

### Blue — host

```sh
retroarch --verbose --libretro /usr/lib/libretro/fbneo_libretro.so --config /storage/.config/retroarch/retroarch.cfg --appendconfig /tmp/kiddos-netplay-bypass.cfg --host --port 55435 --nick Blue /storage/roms/arcade/sailormn.zip
```

### Purple — client

```sh
retroarch --verbose --libretro /usr/lib/libretro/fbneo_libretro.so --config /storage/.config/retroarch/retroarch.cfg --appendconfig /tmp/kiddos-netplay-bypass.cfg --connect 10.0.0.1 --port 55435 --nick Purple /storage/roms/arcade/sailormn.zip
```

### Observed result

- Sailor Moon loaded successfully on both devices.
- Blue hosted the session and joined as player 1.
- Purple connected to Blue and joined as player 2.
- RetroArch reported Purple's ping as 95 ms.
- Both players were able to play together.
- Gameplay felt responsive and worked very well.

This confirms two-device RetroArch netplay for this specific ROM/core combination.

## Direct-link latency measurements

With `p2p0` power saving enabled:

| Direction | Packets | Loss | Min | Average | Max |
|---|---:|---:|---:|---:|---:|
| Blue → Purple | 10 | 0% | 2.913 ms | 8.181 ms | 24.049 ms |
| Purple → Blue | 10 | 0% | 3.589 ms | 9.114 ms | 22.663 ms |

These are ICMP round-trip measurements, not controller-to-screen latency measurements.

Power saving was tested both enabled and disabled. Disabling it did not produce a meaningful improvement, so `p2p0` power saving was restored to enabled on both devices. `wlan0` power saving was left untouched.

The successful gameplay test is the meaningful validation. Additional ping testing is not currently necessary.

## Frontend and service state during testing

The multiplayer test was launched manually from the shell.

During testing:
- Blue's `kiddos-ui.service` was stopped.
- Purple's `emustation.service` was stopped.
- These services were stopped, not disabled.

Do not assume their current state. Restore them only after confirming the test session is finished and the user wants to return to the normal frontend.

Temporary files under `/tmp` are not persistent across reboot.

## Product direction: Play Together

The long-term goal is a child-friendly multiplayer experience that hides networking details.

Multiplayer must require deliberate activation. It must not start accidentally from a controller hotkey.

Intended experience:

1. A dedicated **Play Together** destination is available from Home.
2. The child deliberately selects **Let's Play Together**.
3. A polished connection/discovery animation plays while devices find one another.
4. The interface shows multiplayer games compatible with all participating devices.
5. Selecting a game launches the session without exposing IP addresses, host/client choices, or network configuration.

The direct connection should be established for the Play Together session and reused when switching games where practical.

### Separate multiplayer catalog

Multiplayer games must be a separate, curated catalog, not mixed into the ordinary game library.

Each device may have its own approved multiplayer titles. After devices connect, the UI should show only the intersection of games that are:

- Installed on every participating device.
- Approved for multiplayer on every participating device.
- Compatible in ROM/content identity.
- Compatible in core and relevant version requirements.

This allows a parent device to have a broad multiplayer catalog while each child's device has a smaller, age-appropriate selection.

A child playing with another child should see only the titles they share. A child playing with Dada should see only the titles available and approved on both devices.

## Candidate multiplayer games

Initial candidates:

- Sailor Moon — verified working with two devices.
- TMNT — candidate; three-player goal remains unverified.
- Bubble Bobble — candidate; not yet verified.
- TwinBee — candidate; not yet verified.

Do not represent the untested candidates as confirmed working.

## Future milestone: three-device TMNT

A major family goal is to play TMNT together with:

- Dada on Green.
- Daughter on Blue.
- Son on Purple.

The original arcade TMNT supports four players, so three-player gameplay is plausible. However, this exact three-device RetroArch/FBNeo configuration has not yet been tested.

Verification must cover:

- All three devices connected to the same direct multiplayer network.
- One host and two clients.
- Matching ROM and FBNeo core versions.
- Correct player 1, player 2, and player 3 input assignment.
- Stable gameplay with all three players.
- Home Wi-Fi and SSH remaining available on all three devices.

Until this test succeeds, three-device multiplayer remains a goal, not a confirmed capability.

## Next development milestones

1. Preserve this verified two-device baseline.
2. Implement the dedicated Play Together screen and deliberate activation flow.
3. Implement direct-link discovery and connection states without exposing technical networking details to children.
4. Build the per-device curated multiplayer catalog and compatible-game intersection.
5. Automate RetroArch host/client launch and player assignment.
6. Bring Purple's software and configuration into parity with Blue where appropriate.
7. Test additional candidate games individually.
8. Test three-device TMNT when Green is ready.

## Regression and safety requirements

- Do not break normal home Wi-Fi or SSH to establish multiplayer.
- Keep the direct multiplayer link separate from `wlan0`.
- Do not silently change persistent network configuration during experiments.
- Do not introduce accidental multiplayer activation through controller shortcuts.
- Do not expose IP addresses, host/client roles, or network configuration in the child-facing UI.
- Preserve the verified Sailor Moon two-device setup as a regression test.
- Keep the known-good device/SD fallback available during firmware development.

---

**Milestone achieved:** Two Retro Pixel Pocket handhelds successfully played Sailor Moon together over a direct link while both remained connected to home Wi-Fi. This is the working foundation for Retro KiddOS Play Together.
