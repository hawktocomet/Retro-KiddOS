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
module. SSH authentication to Green was rejected during this pass, so the
running module, scans, association, DHCP, reconnect, SSH, and disable/re-enable
behavior could not be observed. The Aircrack module, selector, health monitor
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
