# KiddOS Wi-Fi State and Interaction Architecture

## Operating policy

Wi-Fi remains off by default during normal startup. Home does not start
ConnMan, scan, or query D-Bus to render its indicator. When Parent Center opens
Wi-Fi settings, KiddOS asynchronously starts the existing firewall-first
network-service transaction. Radio power is changed only after the service
monitor confirms the ConnMan Wi-Fi technology is available.

Saved credentials remain managed by ConnMan. The UI does not write credential
material to logs or the persistent Wi-Fi diagnostic file.

## One state model

`WifiSessionModel` is the shared presentation and operation state used by Home
and Parent Center. It distinguishes:

- requested radio power from observed radio power and whether the observation
  is known;
- network-service startup from radio readiness;
- discovery (idle, scanning, results, empty or failed);
- connection stage (connecting, authenticating, waiting for an IP, connected,
  lost, retry countdown, failed or cancelled);
- attempt source (manual, saved-network automatic, automatic reconnect or
  manual retry);
- network name/path, saved and AutoConnect flags, address, failure category
  and bounded retry state.

Both status surfaces render from this object. `--` is not used as a Wi-Fi
status. Home uses a compact form such as `Off`, `Starting`, `Scanning`,
`Connecting`, `Authenticating`, `Getting IP`, `Connected`, `Retrying` or
`Error`. Parent Center shows a fuller sentence and the selected network name
when the backend identifies it.

## Event and operation flow

After on-demand service startup, one long-lived helper subscribes to ConnMan
Manager `ServicesChanged`, Technology `PropertyChanged`, Service
`PropertyChanged`, and ConnMan owner changes. It emits private, sanitized
state records over a pipe to the UI. No subprocess polling loop or credential
logging is involved. The connection helper reports stages over its child pipe;
ConnMan state remains the source for observed radio and connection status.

Network scans, list refreshes, disconnects and forgetting a saved service run
as bounded children. SDL polls their pipes and child status without waiting on
the main controller/render thread. A refresh preserves selection by service
object path. Repeated requests do not start a second task.

When a user explicitly enables the radio, KiddOS waits for observed power,
then scans. If an available saved service has ConnMan `AutoConnect` enabled,
the UI can report its saved-network connection attempt. User-selected
connections take priority over an automatic attempt. A connection operation
has a 60-second backend deadline and a 65-second UI watchdog. A retryable
automatic failure or loss has three retries after 2, 5 and 10 seconds. An
explicitly identified incorrect password and a missing saved credential do
not trigger automatic retry. Manual selection remains available.

Back cancels an active connection request first, then cancels a pending
automatic retry, then leaves Wi-Fi settings. A new manual selection replaces
an automatic helper attempt. Explicit radio disable cancels connection,
discovery and retry work and does not change the stored preference except for
the explicit off request. Forget remains behind the existing confirmation.
Selecting the connected service disconnects it. The screen continues to show
connection or retry state after navigating to Home; reopening Parent Center
uses the current model and event monitor rather than restarting services if
they are already ready.

## Failures and privacy

The UI reports a specific password failure only when the helper has explicit
authentication evidence. Other failures use a general message or a timeout.
No progress percentage is fabricated. The event monitor has a bounded
readiness wait; failure is shown as a retryable state. The connection helper
and scan task are terminated on their deadlines or explicit cancellation.

Persistent diagnostic events describe operation stage and exit status without
SSID or password values. Network names are transported only to the UI for
display. Passwords are passed to the helper over a private stdin pipe and
cleared from the UI buffer after use.

## Regression coverage

The C++ tests cover stopped-ConnMan first activation without a recovery marker,
asynchronous startup, monitor/task readiness, saved and AutoConnect parsing,
scan-empty state, manual-vs-automatic priority, authentication/IP/connected
states, incorrect and missing credentials, timeout, retry countdown/cancel,
radio disable and no-blocking launch latency. Python helper tests cover
ConnMan connection policy and precise failure classification. Static
production-contract tests ensure both Home and Parent Center use the shared
state and no longer call the blocking status probe.

Green was used to read back the expected hostname, active Home service,
`ondemand` governor and the live event monitor. The event probe made no radio
change. The new UI bundle has not yet been installed on Green, so end-to-end
controller, scan, connect, reconnect, Wi-Fi off/on, SSH, cold-boot and media
validation are still required after an authorized local update.
