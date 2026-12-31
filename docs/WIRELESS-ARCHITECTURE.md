# KiddOS wireless architecture

KiddOS uses Wi-Fi only for ordinary access point scanning and connections,
Parent Center management, authorized SSH maintenance, and an explicit offline
recovery request. Multiplayer services are not part of the product.

## Normal startup

The factory preference is `wifi-enabled=0`. KiddOS no longer follows
`multi-user.target` during normal startup. ConnMan, the firewall, the Wi-Fi
policy service, SSH and the wireless health timer do not start before Home.
Opening Wi-Fi in Parent Center starts the firewall first, then D-Bus,
`network-base`, ConnMan, the persisted radio policy, wireless health timer,
device identity and SSH. The SSH unit retains its vendor kernel-argument and
STORAGE configuration conditions, so starting the unit does not authorize an
SSH listener by itself. Parent Center starts this transaction in a child
process and keeps drawing and accepting controller input while it runs. The
operation has a 30-second deadline; ConnMan status reads are also bounded.
An enable press during startup is queued and dispatched after ConnMan reports
the Wi-Fi technology's power state.

The on-demand Wi-Fi policy applies the saved parent preference without
rewriting it. The factory default remains off. Before applying the setting,
the policy waits for ConnMan to expose its Wi-Fi technology, then confirms
that ConnMan reports the requested `Powered` state. The service times out
after 20 seconds if readiness never arrives. Parent Center's enable and
disable actions continue to use `connmanctl`, run asynchronously, confirm the
reported radio state, and then persist the selected preference. An
uninitialized ConnMan state is shown as off with an available enable action;
startup and genuine errors have separate messages and a retry action. The
firewall is explicitly brought up before ConnMan.

Home and Parent Center use the same power-state formatter. Both show `Off`
before service initialization, `Starting` while the activation transaction
runs, `On` or `Off` after a verified ConnMan reading, and `Error` if an
initialized service stops reporting the Wi-Fi technology or power state. The
Parent Center error view retains its retry action.

When Parent Center opens Wi-Fi, it lists saved network entries without
scanning. A scan runs only after Wi-Fi is confirmed on, either from the Scan
row or after a parent enables the radio.

## Media launch and return

The frontend owns its ConnMan monitor and child commands while the SDL UI is
open. Before game, movie or TV playback tears down that UI, it snapshots the
parent's requested radio state and whether networking had been initialized.
The UI-owned monitor and any in-flight commands are then cancelled. On return,
the new Home UI reattaches to ConnMan and compares its observed radio state
with that saved request; an interrupted service startup is restarted and an
interrupted enable/disable is completed from the parent's target. Diagnostics
record the handoff and return decision without recording a network name or
credential.

An untouched, never-initialized radio remains off and does not start ConnMan
when a player returns. A radio the parent selected off remains targeted off;
the media launch path never enables Wi-Fi on its own. Music playback keeps the
SDL UI alive, so it does not tear down the Wi-Fi monitor or service operation.
This is in-process state continuity and does not change the persisted setting
or normal cold-boot activation policy.

## Explicit offline recovery

The only boot-time network recovery request is
`/flash/KIDDOS-DIAGNOSTICS/RESTORE-NETWORK`. The service is condition-gated
on this marker and on mounted STORAGE. Without it, no recovery program runs
and no network services are pulled in.

For a valid new request, the recovery code validates the RETROPIXEL and
STORAGE mount identities, saves the enabled preference, brings up the firewall
before the network stack, and starts ConnMan, policy, health checks, device
identity and conditionally authorized SSH. The policy waits for the ConnMan
Wi-Fi technology and confirms that the radio powered on before recovery is
reported successful. It records the request ID on STORAGE. After success it
remounts RETROPIXEL read-write long enough to
remove the marker and syncs the volume before returning it to read-only. If
marker removal fails after a successful request, the persistent request ID
identifies the same explicit request on the next boot. Since systemd service
state does not survive a reboot, the recovery path starts the firewall and
requested services again, enables Wi-Fi, and then retries marker consumption.
After the marker is consumed, later boots skip all recovery work. Recovery
does not reboot automatically.

## Parent Center regression diagnosis

The earlier candidate treated an unknown ConnMan power reading as a hard
failure and returned before it could request service initialization. That
path was changed to start services asynchronously and queue the enable intent.
The next physical test reported Parent Center `Off`, Home `--`, and no working
enable action. Checksum comparison showed that the installed SYSTEM contained
UI `e1cda…`, while the ZIP runtime payload was UI `6b1d…`. Runtime integrity
restored its older embedded UI, so the physical result did not exercise the
newer source control path. The corrected bundle embeds the current compiled
binary and inventories that same file. Subsequent Green testing confirmed the
installed UI checksum matches the intended artifact and on-demand Wi-Fi works
reliably during multiple physical cold boots. The exact boot count and a
detailed scan/connect/DHCP/reconnect test breakdown were not supplied, so the
driver replacement gate remains in place.

The collected Green log records include a 00:49 boot whose recovery service
reported `already-applied`, followed by a snapshot with ConnMan, wpa_supplicant,
network-base, identity and SSH inactive. That record contains a still-present
recovery marker and is not evidence for the separately reported marker-free
failure. The 00:52 boot shows the successful
recovery order: Wi-Fi policy applied the saved off preference, then explicit
recovery started the network stack and enabled Wi-Fi. The old recovery replay
branch skipped this boot's service startup when a matching completion record
existed. It now restores runtime services while the marker remains present,
then removes the marker. The offline UI failure itself had no event-level log,
and the diagnostic directory contains no SDL startup phase markers. The
stopped-ConnMan regression test covers the expected control flow, but does not
prove that the latest physical failure takes that path. The 3.506 s
application-to-Home interval cannot be split further from the old logs.

### Offline Wi-Fi activation trace

The current UI records a bounded, credential-free trace at
`/storage/.kiddos-diagnostics/wifi-control.log` and in the system journal. It
rotates the file at 64 KiB, keeps one prior file, and fsyncs each event.
Records include controller actions and selected row, toggle callback and
decision, firewall and network `systemctl` child PIDs and exit status,
`connmanctl enable/disable wifi` child exit status, and ConnMan technology,
power and connection probe results. No SSIDs, saved service names or secrets
are written. The diagnostic directory and files are mode 0700/0600. The file
can be read from STORAGE after shutdown even when Wi-Fi and SSH never came up.

## Driver selection and validation state

The SYSTEM contains the stock RTL8188EU module at
`drivers/staging/rtl8188eu/r8188eu.ko` and an alternative Aircrack module at
`drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko`. Factory STORAGE
state selects the Aircrack overlay. The selector runs before the retained
kernel overlay merge; health and clean-shutdown records keep its fallback
transaction. Pass 8 starts the health timer only when Parent Center or
explicit recovery starts networking.

The image's selected module is not evidence of Green's currently loaded
module. The earlier driver-validation attempt did not establish a usable SSH
session, so it did not observe the running module, scans, association, DHCP,
reconnect, or disable/re-enable behavior. A later read-only session confirmed
Green's expected hostname and current ConnMan radio/connection state, but did
not exercise the driver. The Aircrack module, selector, health monitor
and fallback remain in the image until Green validates the stock module.
Removing them based on source inspection alone could remove the only working
driver or its offline repair path.

## Green validation still required

Green has passed multiple physical cold boots with working on-demand Wi-Fi,
and the corrected UI checksum was verified after installation. The reported
interactive Home time is 9.882 s. The exact number of boots and detailed
wireless scenarios were not provided. Still verify the loaded module path and
identity, scan/connect/DHCP/reconnect behavior, authorized SSH, five
consecutive recorded cold boots, and shutdown followed by power-on. Only after
the stock driver passes those checks should it replace the Aircrack selection
and its experimental selector/health/fallback files be retired. Blue and
Purple are outside the test and deployment scope.

## Pass 15: Wi-Fi across full-screen media

The SDL UI owns its ConnMan event-monitor and helper child processes, so it
cancels those local processes before a game, movie or TV player replaces the
UI. The ConnMan service itself remains running. On return, the new Home UI
attaches to the existing service and uses its live technology, service and
supplicant observations as the connection source of truth. It does not restart
firewall, D-Bus or ConnMan when those services are already ready. An online,
ready, associating or otherwise active backend state suppresses network list
discovery and any connection request. A genuine disconnected observation can
resume the existing bounded saved-network reconnect policy.

If the parent's radio target is off, media return only observes existing
state; it does not initialize network services. An interrupted startup is
normalized out of the UI's `Starting` phase while its actual radio state is
reconciled. A never-initialized default-off device remains uninitialized.
Explicitly opening Wi-Fi settings still enables the existing on-demand path.

The Green feedback correction is covered by host tests for active ConnMan
states, saved off intent, interrupted startup, and process-level media handoff.
Physical validation of this corrected candidate must confirm that ConnMan
remains connected beneath the UI indicator after returning from games, movies
and TV, and that an off radio neither starts nor briefly reports initialization.

### Pass 15 Green regression investigation

The first Pass 15 media-return path replayed a snapshot of the radio target.
If the live observation differed, it could run `connmanctl enable wifi` or
`connmanctl disable wifi`; it also cleared the discovery deferral when the
connection was absent, then launched a scan and the saved-network helper. The
corrected candidate
does not replay radio commands on media return and keeps scans/retries dormant
until Wi-Fi Settings is explicitly opened. It attaches a read-only ConnMan
monitor, logs the actual radio, ConnMan and supplicant states, and reports an
unexpected difference without applying a stale target.

Green's read-only journal for the observed game return showed
`wifi-enabled=1`, a handoff target of `on`, ConnMan `Powered=True`, and no
`connmanctl disable wifi` request. At the DRM transition the kernel logged a
USB disconnect for the Realtek 0bda:8179 Wi-Fi NIC, `rtw_ndev_uninit`, and
`SurpriseRemoved`; the device re-enumerated roughly one second later and
ConnMan re-associated and obtained DHCP. Thus the captured event was a real
USB device interruption and connection loss, not a ConnMan radio-disable
command. `usb1` reports runtime power control `auto`, while the adapter itself
reports `on`; this is evidence to investigate, not proof that runtime PM caused
the disconnect. The panel driver powered down at the same timestamp. The
cause of that USB/DRM correlation is not established, and this software update
does not claim to prevent the bus-level interruption. Kernel, DTB and hardware
power experiments were not performed.

## Pass 17 — USB VBUS ownership and explicit retry

This evidence supersedes the earlier Pass 16 notes that said the USB/DRM
cause was not established. Pass 17 inspected the exact pinned kernel binary
and established that panel unprepare drives the mapped GPIO low before the
observed USB detach. Physical testing must still establish that keeping this
line high prevents the adapter interruption on the board.

The Pass 16 handoff trace and the pinned 4.4.189 KERNEL were analyzed
separately from ConnMan recovery. The loaded kernel maps the panel's
`vcc5v_en_gpio` to GPIO3 line 19 (global GPIO 115). Its `panel_simple_unprepare`
path drives that field low. On Green, the DRM panel unprepare log was followed
by USB 0bda:8179 disconnect about 52 ms later; the vendor `8188eu` driver
uninitialized after the USB removal and came back when the adapter
re-enumerated. The active device reports USB `power/control=on` and
`runtime_status=active`; DWC2 reports `runtime_status=active`. Those snapshots
do not support device-level autosuspend as the cause. The device tree models
the DWC2 supplies as dummy regulators, while the 5 V GPIO is owned by the
panel. The declared `wifi_vcc_en_gpio` property is not present in the pinned
kernel's string table; the separately parsed `vcc5v_en_gpio` is.

Pass 17 transfers GPIO3 line 19 from the panel to a GPIO hog configured
output-high, matching the observed working Home state. The derived DTB removes
only `vcc5v_en_gpio` from the panel and declares the hog; the panel pinctrl,
Wi-Fi 3.3 V regulator, DWC2 controller, boot arguments and logo route remain
unchanged. This prevents DRM unprepare from owning or switching the USB 5 V
enable line. The adapter must remain enumerated across game-to-Home display
handoff on Green before this board-level fix is called physically validated.

The user-visible connection recovery is separate. After a failed or timed-out
Parent Center scan, the existing scan row becomes `RETRY NETWORK SCAN`, and
the A action starts another bounded asynchronous scan. A manually selected
network with a failed connection is marked `FAILED - PRESS A TO RETRY` and
the footer names the retry action. The attempt uses the existing ConnMan
helper; the UI does not restart networking or hide a USB disconnect. New
persistent trace entries identify scan/list task start and result without
logging SSIDs or credentials. A retry must restore scan/connect/DHCP in the
same session after a forced or observed adapter re-enumeration.

The test bundle includes the new UI action labels, the production A-key paths,
and deterministic DTB ownership checks. Physical validation must separately
confirm: (1) no USB disconnect across game-to-Home DRM handoff with Wi-Fi on,
(2) Wi-Fi Off remains Off, (3) after a real interruption, the visible retry
scan and selected-network retry restore connection without reboot, and
(4) display and power-off behavior remain normal. The Pass 17 update is a
candidate for that coordinated Green validation, not a claimed hardware pass.
Candidate bundle checksums and rollback commands are in
`tools/release-image/PASS17-WIRELESS-RELIABILITY.md`.
