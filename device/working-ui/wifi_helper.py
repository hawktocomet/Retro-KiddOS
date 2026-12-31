#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 hawktocomet

import json
import signal
import subprocess
import sys
from datetime import datetime, timezone

import dbus


def list_services():
    bus = dbus.SystemBus()
    manager = dbus.Interface(
        bus.get_object("net.connman", "/"),
        "net.connman.Manager",
    )
    services = []

    for path, props in manager.GetServices():
        if str(props.get("Type", "")) != "wifi":
            continue

        name = props.get("Name")
        security = props.get("Security", [])

        services.append({
            "path": str(path),
            "name": str(name) if name is not None else None,
            "strength": int(props.get("Strength", 0)),
            "security": [str(item) for item in security],
            "state": str(props.get("State", "unknown")),
            "favorite": bool(props.get("Favorite", False)),
            "autoconnect": bool(props.get("AutoConnect", False)),
        })

    return sort_services(services)


def sort_services(services):
    state_priority = {
        "online": 0,
        "ready": 1,
        "configuration": 2,
        "association": 3,
    }
    return sorted(services, key=lambda item: (
        state_priority.get(item["state"], 4),
        not item["favorite"],
        -item["strength"],
        (item["name"] or "").casefold(),
        item["path"],
    ))


def scan_wifi():
    bus = dbus.SystemBus()
    technology = dbus.Interface(
        bus.get_object(
            "net.connman",
            "/net/connman/technology/wifi",
        ),
        "net.connman.Technology",
    )
    technology.Scan()
    return list_services()


def print_ui_services(services):
    for item in services:
        name = item["name"] or "Hidden network"
        security = "open" if "none" in item["security"] else "secured"
        name = str(name).replace("\t", " ").replace("\n", " ").replace("\r", " ")
        fields = (
            item["path"],
            name,
            str(item["strength"]),
            security,
            item["state"],
            "1" if item["favorite"] else "0",
            "1" if item["autoconnect"] else "0",
        )
        print(chr(9).join(fields))


def _watch_field(value):
    return str(value or "").replace("\t", " ").replace("\n", " ").replace("\r", " ")


def format_watch_state(technology_found, powered, service=None,
                       supplicant=None):
    """Build the private UI pipe record; it is never persisted or logged."""
    service = service or {}
    supplicant = supplicant or {}
    return "\t".join((
        "STATE",
        "1" if technology_found else "0",
        "1" if powered is not None else "0",
        "1" if powered else "0",
        _watch_field(service.get("state", "unknown")),
        _watch_field(service.get("name", "")),
        _watch_field(service.get("path", "")),
        str(int(service.get("strength", -1))),
        "1" if service.get("favorite", False) else "0",
        "1" if service.get("autoconnect", False) else "0",
        _watch_field(service.get("ipv4", "")),
        _watch_field(supplicant.get("state", "unknown")),
        "1" if supplicant.get("scanning", False) else "0",
    ))


def disconnect_service(service_path):
    """Disconnect one ConnMan Wi-Fi service after validating its object path."""
    prefix = "/net/connman/service/"
    value = str(service_path)
    identifier = value[len(prefix):] if value.startswith(prefix) else ""
    if not identifier.startswith("wifi_") or "/" in identifier or any(
        char in value for char in "\r\n\t"
    ):
        raise ValueError("invalid Wi-Fi service path")
    bus = dbus.SystemBus()
    service = dbus.Interface(
        bus.get_object("net.connman", value),
        "net.connman.Service",
    )
    service.Disconnect()


def watch_wifi():
    """Stream ConnMan and supplicant state changes without command polling."""
    import ctypes
    import dbus.mainloop.glib

    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SystemBus()
    manager = dbus.Interface(
        bus.get_object("net.connman", "/"), "net.connman.Manager"
    )
    technology_path = "/net/connman/technology/wifi"
    last_record = None
    announced_ready = False

    glib = ctypes.CDLL("libglib-2.0.so.0")
    glib.g_main_loop_new.restype = ctypes.c_void_p
    glib.g_main_loop_new.argtypes = [ctypes.c_void_p, ctypes.c_int]
    glib.g_main_loop_run.argtypes = [ctypes.c_void_p]
    loop = glib.g_main_loop_new(None, False)

    def emit_snapshot(*_args, **_kwargs):
        nonlocal last_record, announced_ready
        technology_found = False
        powered = None
        chosen = {}
        try:
            technology = dbus.Interface(
                bus.get_object("net.connman", technology_path),
                "net.connman.Technology",
            )
            properties = technology.GetProperties(timeout=2)
            technology_found = True
            if "Powered" in properties:
                powered = bool(properties["Powered"])
        except Exception:
            pass

        if technology_found and not announced_ready:
            print("READY\t1", flush=True)
            announced_ready = True
        try:
            services = list_services()
            priorities = {
                "online": 0, "ready": 1, "configuration": 2,
                "association": 3, "disconnect": 4,
            }
            wifi = [item for item in services if item.get("path")]
            wifi.sort(key=lambda item: (
                priorities.get(item.get("state", ""), 5),
                not item.get("autoconnect", False),
                not item.get("favorite", False),
                -int(item.get("strength", 0)),
                item.get("path", ""),
            ))
            if wifi:
                chosen = dict(wifi[0])
                try:
                    service = dbus.Interface(
                        bus.get_object("net.connman", chosen["path"]),
                        "net.connman.Service",
                    )
                    service_properties = service.GetProperties(timeout=2)
                    ipv4 = service_properties.get("IPv4", {})
                    if hasattr(ipv4, "get"):
                        chosen["ipv4"] = str(ipv4.get("Address", ""))
                except Exception:
                    chosen["ipv4"] = ""
        except Exception:
            chosen = {}

        supplicant = read_supplicant_status()
        record = format_watch_state(
            technology_found, powered, chosen, supplicant
        )
        if record != last_record:
            print(record, flush=True)
            last_record = record

    def connman_owner_changed(name, _old_owner, _new_owner):
        if str(name) == "net.connman":
            emit_snapshot()

    bus.add_signal_receiver(
        emit_snapshot, signal_name="ServicesChanged",
        dbus_interface="net.connman.Manager", path="/",
    )
    bus.add_signal_receiver(
        emit_snapshot, signal_name="PropertyChanged",
        dbus_interface="net.connman.Technology", path=technology_path,
    )
    bus.add_signal_receiver(
        emit_snapshot, signal_name="PropertyChanged",
        dbus_interface="net.connman.Service",
    )
    bus.add_signal_receiver(
        connman_owner_changed, signal_name="NameOwnerChanged",
        dbus_interface="org.freedesktop.DBus", arg0="net.connman",
    )
    emit_snapshot()
    glib.g_main_loop_run(loop)


def forget_service(service_path):
    """Remove only the selected ConnMan Wi-Fi service profile."""
    prefix = "/net/connman/service/"
    value = str(service_path)
    identifier = value[len(prefix):] if value.startswith(prefix) else ""
    if not identifier.startswith("wifi_") or "/" in identifier or any(
        char in value for char in "\r\n\t"
    ):
        raise ValueError("invalid Wi-Fi service path")
    bus = dbus.SystemBus()
    service = dbus.Interface(
        bus.get_object("net.connman", service_path),
        "net.connman.Service",
    )
    service.Remove()



AGENT_PATH = "/org/retro_kiddos/ConnManAgent"
SUPPLICANT_BUS = "fi.w1.wpa_supplicant1"
SUPPLICANT_ROOT = "/fi/w1/wpa_supplicant1"
SUPPLICANT_GLOBAL_INTERFACE = "fi.w1.wpa_supplicant1"
SUPPLICANT_INTERFACE = "fi.w1.wpa_supplicant1.Interface"
SUPPLICANT_NETWORK = "fi.w1.wpa_supplicant1.Network"
CONNECTION_IN_PROGRESS_STATES = frozenset(
    ("association", "configuration", "disconnect")
)
CONNECTED_STATES = frozenset(("ready", "online"))
SUPPLICANT_IN_PROGRESS_STATES = frozenset((
    "scanning", "authenticating", "associating", "associated",
    "4way_handshake", "group_handshake",
))
CONNECTION_DEADLINE_SECONDS = 60.0
CONNECTION_FAILURE_QUIET_SECONDS = 12.0


def log_connection_event(event, **fields):
    """Emit a timestamped, credential-free connection diagnostic."""
    timestamp = datetime.now(timezone.utc).isoformat(timespec="milliseconds")
    details = " ".join(
        str(key) + "=" + str(value).replace("\n", " ")
        for key, value in sorted(fields.items())
    )
    print(
        "WIFI_CONNECT_EVENT utc=" + timestamp + " event=" + str(event) +
        (" " + details if details else ""),
        file=sys.stderr,
        flush=True,
    )


def is_authentication_error(error):
    """Return True only for explicit credential prompts or wrong-key text.

    ConnMan's InvalidKey and wpa_supplicant's WRONG_KEY classifications are
    also emitted after a timed-out WPA four-way handshake. They therefore do
    not establish that the saved passphrase is wrong.
    """
    name = ""
    get_name = getattr(error, "get_dbus_name", None)
    if callable(get_name):
        try:
            name = str(get_name())
        except Exception:
            pass

    message = (name + " " + str(error)).lower()
    normalized = "".join(char for char in message if char.isalnum())

    markers = (
        "invalidpassword",
        "invalidpassphrase",
        "badpassword",
        "wrongpassword",
        "incorrectpassword",
        "incorrectpassphrase",
    )
    return any(marker in normalized for marker in markers)


def connman_service_path_for_id(services, service_id):
    """Find a current ConnMan Wi-Fi object for a stable service identifier."""
    expected = str(service_id)
    for path, properties in services:
        path = str(path)
        if path.rsplit("/", 1)[-1] != expected:
            continue
        if str(properties.get("Type", "wifi")) != "wifi":
            continue
        return path
    return None


def connman_service_id(service_path):
    """Return the stable ConnMan service identifier from an object path."""
    return str(service_path).rstrip("/").rsplit("/", 1)[-1]


def is_connection_in_progress(state):
    return str(state or "").lower() in CONNECTION_IN_PROGRESS_STATES


def _decode_supplicant_ssid(value):
    """Decode the quoted SSID string returned by wpa_supplicant D-Bus."""
    if value is None:
        return None
    value = str(value)
    if len(value) >= 2 and value[0] == '"' and value[-1] == '"':
        try:
            decoded = json.loads(value)
            return decoded if isinstance(decoded, str) else value[1:-1]
        except (TypeError, ValueError):
            return value[1:-1]
    return value


def read_supplicant_status():
    """Read wlan0's active wpa_supplicant state without changing it."""
    unknown = {
        "ifname": None,
        "state": "unknown",
        "scanning": False,
        "ssid": None,
    }
    try:
        bus = dbus.SystemBus()
        properties_interface = "org.freedesktop.DBus.Properties"
        root = dbus.Interface(
            bus.get_object(SUPPLICANT_BUS, SUPPLICANT_ROOT),
            properties_interface,
        )
        interfaces = root.Get(
            SUPPLICANT_GLOBAL_INTERFACE, "Interfaces", timeout=2
        )
        for path in interfaces:
            interface = dbus.Interface(
                bus.get_object(SUPPLICANT_BUS, str(path)),
                properties_interface,
            )
            values = interface.GetAll(SUPPLICANT_INTERFACE, timeout=2)
            if str(values.get("Ifname", "")) != "wlan0":
                continue

            status = {
                "ifname": "wlan0",
                "state": str(values.get("State", "unknown")).lower(),
                "scanning": bool(values.get("Scanning", False)),
                "ssid": None,
            }
            network_path = str(values.get("CurrentNetwork", "/"))
            if network_path and network_path != "/":
                try:
                    network = dbus.Interface(
                        bus.get_object(SUPPLICANT_BUS, network_path),
                        properties_interface,
                    )
                    network_values = network.Get(
                        SUPPLICANT_NETWORK, "Properties", timeout=2
                    )
                    status["ssid"] = _decode_supplicant_ssid(
                        network_values.get("ssid")
                    )
                except Exception:
                    pass
            return status
    except Exception:
        pass
    return unknown


def supplicant_attempt_matches(status, service_name):
    """Return True for targeted association work, not an unrelated scan."""
    if not status:
        return False
    state = str(status.get("state", "unknown")).lower()
    ssid = status.get("ssid")
    matches_service = ssid is None or str(ssid) == str(service_name)
    if not matches_service:
        return False
    # Scanning with no CurrentNetwork/SSID is common in background scan
    # windows, including while connected. It does not prove a ConnMan Connect
    # transaction exists. Do not let such scans block a user request forever.
    if state == "scanning" and ssid is None:
        return False
    if bool(status.get("scanning")) and ssid is None:
        return False
    return state in SUPPLICANT_IN_PROGRESS_STATES or (
        state == "completed" and ssid == service_name
    ) or (bool(status.get("scanning")) and ssid == service_name)


def should_retry_connection(state, error_name, needs_password,
                            attempt, max_attempts=3):
    """Retry only after ConnMan has left its active/connected states."""
    state = str(state or "").lower()
    if attempt >= max_attempts or needs_password:
        return False
    if state in CONNECTION_IN_PROGRESS_STATES or state in CONNECTED_STATES:
        return False
    if is_authentication_error(error_name):
        return False
    return True


def should_scan_after_settled_failure(state, error_name, needs_password,
                                      attempt, scan_already_done):
    """Allow one scan after a settled, recoverable failed association."""
    state = str(state or "").lower()
    if scan_already_done or needs_password or attempt >= 3:
        return False
    if state in CONNECTION_IN_PROGRESS_STATES or state in CONNECTED_STATES:
        return False
    return not is_authentication_error(error_name)



def interface_has_ipv4(interface="wlan0"):
    """Return True once the given interface has an assigned IPv4 address."""
    try:
        result = subprocess.run(
            ["ip", "-4", "-o", "addr", "show", "dev", interface],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
            timeout=2,
            check=False,
        )
        return result.returncode == 0 and " inet " in result.stdout
    except (OSError, subprocess.TimeoutExpired):
        return False


def wait_for_service_ip(service, timeout_seconds=20.0):
    """Wait briefly until ConnMan reports an IPv4 address or wlan0 gets one."""
    import time

    deadline = time.monotonic() + timeout_seconds
    while time.monotonic() < deadline:
        try:
            props = service.GetProperties()
            ipv4 = props.get("IPv4", {})
            if ipv4.get("Address"):
                return True
        except Exception:
            pass
        if interface_has_ipv4("wlan0"):
            return True
        time.sleep(0.2)
    return interface_has_ipv4("wlan0")


def disable_wifi_power_save():
    """Disable wlan0 power save after wlan0 connects and obtains an IP."""
    try:
        result = subprocess.run(
            ["iw", "dev", "wlan0", "set", "power_save", "off"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            text=True,
            timeout=3,
            check=False,
        )
        if result.returncode == 0:
            return True
        detail = result.stderr.strip() or f"exit {result.returncode}"
        print(f"Could not disable wlan0 power save: {detail}", file=sys.stderr)
        return False
    except (OSError, subprocess.TimeoutExpired) as exc:
        print(f"Could not disable wlan0 power save: {exc}", file=sys.stderr)
        return False


def wait_for_connection_state(service, timeout_seconds=CONNECTION_DEADLINE_SECONDS,
                              result=None, service_name=None, progress=None):
    """Wait until both ConnMan and wpa_supplicant settle the current attempt.

    ConnMan 1.41 can report ``idle`` while wpa_supplicant is still scanning,
    associating, or completing a four-way handshake. Returning at that point
    lets another UI request issue Connect during the existing attempt.
    """
    import time

    deadline = time.monotonic() + timeout_seconds
    next_report = time.monotonic() + 30.0
    state = "unknown"
    supplicant = {"state": "unknown", "scanning": False, "ssid": None}
    settled_since = None
    while time.monotonic() < deadline:
        if result and result.get("cancelled"):
            raise ConnectionCancelled("Connection cancelled")
        try:
            state = str(service.GetProperties().get("State", "unknown"))
        except Exception:
            state = "unknown"
        if state in CONNECTED_STATES:
            return state
        supplicant = read_supplicant_status()
        if service_name is None:
            try:
                service_name = str(service.GetProperties().get("Name", ""))
            except Exception:
                service_name = ""
        connman_pending = is_connection_in_progress(state)
        supplicant_pending = supplicant_attempt_matches(
            supplicant, service_name
        )
        if progress is not None:
            supplicant_state = str(supplicant.get("state", "unknown")).lower()
            if state == "configuration":
                progress("obtaining-ip")
            elif supplicant_state in (
                "authenticating", "4way_handshake", "group_handshake"
            ):
                progress("authenticating")
            elif connman_pending or supplicant_pending:
                progress("connecting")
        if connman_pending or supplicant_pending:
            settled_since = None
        elif settled_since is None:
            # Avoid treating ConnMan's idle state or the gap between
            # supplicant retry scans as terminal. Captures show scans can be
            # spaced 6-7 seconds apart, so require two full scan intervals of
            # quiet before classifying a recoverable failure.
            settled_since = time.monotonic()
        elif time.monotonic() - settled_since >= CONNECTION_FAILURE_QUIET_SECONDS:
            return state
        now = time.monotonic()
        if now >= next_report:
            log_connection_event(
                "pending",
                connman_state=state,
                supplicant_state=supplicant.get("state", "unknown"),
                supplicant_scanning=str(
                    bool(supplicant.get("scanning"))
                ).lower(),
                elapsed_s=int(timeout_seconds - max(0, deadline - now)),
            )
            next_report = now + 30.0
        time.sleep(1.0)
    raise TimeoutError(
        "Connection remained pending (ConnMan state " + state +
        ", wpa_supplicant state " + str(supplicant.get("state", "unknown")) +
        ") for " + str(int(timeout_seconds)) +
        " seconds"
    )


def run_glib_until_connect_result(glib, loop, service, result,
                                  timeout_seconds):
    """Pump D-Bus callbacks while bounding ConnMan's asynchronous Connect.

    ConnMan may leave its Connect method pending while the supplicant retries
    association.  A normal D-Bus callback ends the wait.  Otherwise, pump the
    GLib loop in one-second slices, checking ConnMan state between slices so a
    successful connection is recognized even if the method reply is delayed.
    The caller must not issue another Connect when this deadline expires.
    """
    import ctypes
    import time

    deadline = time.monotonic() + max(0.0, float(timeout_seconds))
    callback_type = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p)
    glib.g_timeout_add.restype = ctypes.c_uint
    glib.g_timeout_add.argtypes = [
        ctypes.c_uint, callback_type, ctypes.c_void_p
    ]
    glib.g_source_remove.restype = ctypes.c_int
    glib.g_source_remove.argtypes = [ctypes.c_uint]

    def observe_connected_state():
        try:
            state = str(service.GetProperties(timeout=2).get("State", ""))
        except Exception:
            state = "unknown"
        if state in CONNECTED_STATES:
            result["connection_observed"] = True
            return True
        return False

    while not result.get("done"):
        if observe_connected_state():
            return True
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            result["connect_reply_timeout"] = True
            return False

        timer_fired = [False]

        def wake_loop(_data):
            timer_fired[0] = True
            glib.g_main_loop_quit(loop)
            return 0

        wake_callback = callback_type(wake_loop)
        timeout_ms = max(1, min(1000, int(remaining * 1000)))
        source_id = glib.g_timeout_add(timeout_ms, wake_callback, None)
        try:
            glib.g_main_loop_run(loop)
        finally:
            # The timeout source removes itself when it fires. Calling
            # g_source_remove on that expired ID emits a GLib critical.
            if source_id and not timer_fired[0]:
                glib.g_source_remove(source_id)

    return True


def connect_service(service_path, password):
    import ctypes
    import time
    import dbus.service
    import dbus.mainloop.glib

    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SystemBus()
    manager = dbus.Interface(
        bus.get_object("net.connman", "/"),
        "net.connman.Manager",
    )
    service_id = connman_service_id(service_path)

    glib = ctypes.CDLL("libglib-2.0.so.0")
    glib.g_main_loop_new.restype = ctypes.c_void_p
    glib.g_main_loop_new.argtypes = [ctypes.c_void_p, ctypes.c_int]
    glib.g_main_loop_run.argtypes = [ctypes.c_void_p]
    glib.g_main_loop_quit.argtypes = [ctypes.c_void_p]
    loop = glib.g_main_loop_new(None, False)
    connection_started = time.monotonic()
    connection_deadline = connection_started + CONNECTION_DEADLINE_SECONDS

    def remaining_seconds():
        return max(0.0, connection_deadline - time.monotonic())

    def refresh_service(timeout_seconds=0.0):
        """Reacquire ConnMan's current object after service rediscovery."""
        deadline = time.monotonic() + max(0.0, timeout_seconds)
        last_refresh_error = "service-id-not-published"
        while True:
            try:
                services = manager.GetServices(timeout=2)
                path = connman_service_path_for_id(services, service_id)
                if path:
                    candidate = dbus.Interface(
                        bus.get_object("net.connman", path),
                        "net.connman.Service",
                    )
                    properties = candidate.GetProperties(timeout=2)
                    return candidate, properties
            except Exception as exc:
                # Preserve an actionable failure class instead of silently
                # hiding programming errors (which previously masked an
                # uninitialized service_id as an empty service list).
                last_refresh_error = type(exc).__name__
            if time.monotonic() >= deadline:
                log_connection_event(
                    "service-refresh-empty",
                    service_id=service_id,
                    reason=last_refresh_error,
                )
                return None
            time.sleep(min(1.0, max(0.0, deadline - time.monotonic())))

    def request_wifi_scan(reason):
        """Refresh ConnMan's service list only after the current attempt settles."""
        log_connection_event("service-refresh-scan-start", reason=reason)
        scan_started = time.monotonic()
        try:
            scan_result = subprocess.run(
                ["connmanctl", "scan", "wifi"],
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                timeout=45,
                check=False,
            )
            log_connection_event(
                "service-refresh-scan-finished",
                returncode=scan_result.returncode,
                elapsed_s=round(time.monotonic() - scan_started, 2),
            )
            return scan_result.returncode == 0
        except (OSError, subprocess.TimeoutExpired) as exc:
            log_connection_event(
                "service-refresh-scan-failed",
                error=type(exc).__name__,
            )
            return False

    result = {
        "done": False,
        "error": None,
        "error_name": "",
        "needs_password": False,
        "already_connected": False,
        "cancelled": False,
        "incorrect_password": False,
    }
    last_progress = None

    def emit_progress(stage):
        nonlocal last_progress
        if stage != last_progress:
            print("KIDDOS_WIFI_PROGRESS\t" + stage, flush=True)
            last_progress = stage
    previous_sigterm = signal.getsignal(signal.SIGTERM)

    def handle_cancel(_signum, _frame):
        result["cancelled"] = True
        result["error"] = "Connection cancelled"
        result["done"] = True
        try:
            glib.g_main_loop_quit(loop)
        except Exception:
            pass

    signal.signal(signal.SIGTERM, handle_cancel)

    class Agent(dbus.service.Object):
        @dbus.service.method(
            "net.connman.Agent",
            in_signature="oa{sv}",
            out_signature="a{sv}",
        )
        def RequestInput(self, requested_path, fields):
            requested_id = str(requested_path).rstrip("/").rsplit("/", 1)[-1]
            if requested_id != service_id:
                raise dbus.DBusException("Unexpected service request")

            response = {}
            if "Passphrase" in fields:
                if not password:
                    result["needs_password"] = True
                    raise dbus.DBusException("Password required")
                response["Passphrase"] = dbus.String(password)
            if "Identity" in fields or "Username" in fields:
                raise dbus.DBusException(
                    "This network requires unsupported credentials"
                )
            return dbus.Dictionary(response, signature="sv")

        @dbus.service.method(
            "net.connman.Agent", in_signature="os", out_signature=""
        )
        def ReportError(self, requested_path, error):
            result["error"] = "Connection failed: " + str(error)
            if is_authentication_error(error):
                result["incorrect_password"] = bool(password)
                result["needs_password"] = not bool(password)
            result["done"] = True
            glib.g_main_loop_quit(loop)

        @dbus.service.method(
            "net.connman.Agent", in_signature="os", out_signature=""
        )
        def RequestBrowser(self, requested_path, url):
            result["error"] = "Network requires browser authentication"
            result["done"] = True
            glib.g_main_loop_quit(loop)

        @dbus.service.method(
            "net.connman.Agent", in_signature="", out_signature=""
        )
        def Cancel(self):
            result["error"] = "Connection cancelled"
            result["done"] = True
            glib.g_main_loop_quit(loop)

        @dbus.service.method(
            "net.connman.Agent", in_signature="", out_signature=""
        )
        def Release(self):
            pass

    agent = Agent(bus, AGENT_PATH)
    registered = False

    def connected():
        result["done"] = True
        glib.g_main_loop_quit(loop)

    def failed(error):
        error_name = ""
        get_name = getattr(error, "get_dbus_name", None)
        if callable(get_name):
            try:
                error_name = str(get_name() or "")
            except Exception:
                pass

        result["error_name"] = error_name
        if error_name:
            result["error"] = "D-Bus error " + error_name + ": " + str(error)
        else:
            result["error"] = "Connection failed: " + str(error)

        if error_name == "net.connman.Error.AlreadyConnected":
            result["already_connected"] = True
        if is_authentication_error(error):
            result["incorrect_password"] = bool(password)
            result["needs_password"] = not bool(password)
        result["done"] = True
        glib.g_main_loop_quit(loop)

    try:
        emit_progress("connecting")
        manager.RegisterAgent(AGENT_PATH)
        registered = True

        resolved = refresh_service(min(5.0, remaining_seconds()))
        if not resolved:
            request_wifi_scan("initial-service-object-missing")
            resolved = refresh_service(min(20.0, remaining_seconds()))
        if not resolved:
            raise RuntimeError(
                "ConnMan did not publish the selected Wi-Fi service after scan"
            )
        service, service_properties = resolved
        service_name = str(service_properties.get("Name", ""))

        def finalize_connected():
            refreshed = refresh_service(5.0)
            if refreshed:
                final_service, final_properties = refreshed
            else:
                final_service = service
                try:
                    final_properties = final_service.GetProperties(timeout=2)
                except Exception:
                    final_properties = {}
            state = str(final_properties.get("State", ""))
            if state not in CONNECTED_STATES:
                state = wait_for_connection_state(
                    final_service, result=result, service_name=service_name,
                    progress=emit_progress,
                )
            if state not in CONNECTED_STATES:
                raise RuntimeError(
                    "ConnMan finished the connection attempt in state " +
                    state
                )
            emit_progress("obtaining-ip")
            if not wait_for_service_ip(final_service):
                raise RuntimeError(
                    "Wi-Fi associated but did not receive an IPv4 address"
                )
            disable_wifi_power_save()
            log_connection_event(
                "connected",
                connman_state=state,
                ipv4=interface_has_ipv4("wlan0"),
                elapsed_s=round(time.monotonic() - connection_started, 2),
            )
            emit_progress("connected")
            return True

        # Respect an attempt already in progress in either state machine.
        # ConnMan can briefly report idle while wpa_supplicant still owns
        # the active scan/association; another Connect then interrupts it.
        state = str(service_properties.get("State", ""))
        if state in ("ready", "online"):
            return finalize_connected()

        # Establish a quiet window before asking ConnMan to start a new
        # attempt. ConnMan can report idle between lower-level retries, and a
        # one-time snapshot can miss that transition. This also avoids
        # restarting a legitimate asynchronous association after a UI retry.
        state = wait_for_connection_state(
            service, timeout_seconds=remaining_seconds(), result=result,
            service_name=service_name, progress=emit_progress
        )
        if state in CONNECTED_STATES:
            return finalize_connected()

        connect_errors = []
        recovery_scan_done = False
        for attempt in range(1, 4):
            if result["cancelled"]:
                raise ConnectionCancelled("Connection cancelled")
            refreshed = refresh_service(2.0)
            if not refreshed:
                request_wifi_scan("service-object-missing-before-connect")
                refreshed = refresh_service(
                    min(20.0, remaining_seconds())
                )
            if not refreshed:
                connect_errors.append(
                    "ConnMan did not republish the selected Wi-Fi service"
                )
                log_connection_event(
                    "service-refresh-failed",
                    attempt=attempt,
                    service_id=service_id,
                )
                break
            service, service_properties = refreshed
            service_name = str(service_properties.get("Name", service_name))
            state = str(service_properties.get("State", "unknown"))
            if state in CONNECTED_STATES:
                return finalize_connected()
            state = wait_for_connection_state(
                service,
                timeout_seconds=remaining_seconds(),
                result=result,
                service_name=service_name,
                progress=emit_progress,
            )
            if state in CONNECTED_STATES:
                return finalize_connected()
            remaining = remaining_seconds()
            if remaining <= 0:
                raise TimeoutError(
                    "Wi-Fi connection deadline expired before a new request"
                )
            result.update({
                "done": False,
                "error": None,
                "error_name": "",
                "needs_password": False,
                "already_connected": False,
                "connect_reply_timeout": False,
                "connection_observed": False,
            })
            log_connection_event(
                "request-start",
                attempt=attempt,
                state=state,
                remaining_s=int(remaining),
            )
            service.Connect(reply_handler=connected, error_handler=failed)
            run_glib_until_connect_result(
                glib, loop, service, result, remaining
            )

            # A local deadline means the D-Bus request never completed.  The
            # request may still be active in ConnMan, so do not create a
            # second overlapping request or conceal the unanswered attempt.
            if result["connect_reply_timeout"]:
                log_connection_event(
                    "request-timeout",
                    attempt=attempt,
                    deadline_s=int(CONNECTION_DEADLINE_SECONDS),
                )
                raise TimeoutError(
                    "ConnMan Connect remained unanswered for the bounded "
                    "Wi-Fi connection deadline; no overlapping retry issued"
                )

            if result["needs_password"]:
                raise PasswordRequired("Password required")
            if result["incorrect_password"]:
                raise IncorrectPassword("Incorrect password")

            refreshed = refresh_service(2.0)
            if refreshed:
                service, service_properties = refreshed
                service_name = str(service_properties.get("Name", service_name))
                state = str(service_properties.get("State", "unknown"))
            else:
                state = "unknown"
            if state in CONNECTED_STATES or result["connection_observed"]:
                return finalize_connected()
            # Wait for both state machines to remain quiet before classifying
            # this as a completed failure. In particular, ConnMan's idle
            # state alone is not terminal while wpa_supplicant is scanning or
            # retrying association.
            state = wait_for_connection_state(
                service, timeout_seconds=remaining_seconds(), result=result,
                service_name=service_name, progress=emit_progress
            )
            if state in CONNECTED_STATES:
                return finalize_connected()

            error_name = result["error_name"]
            error_text = result["error"] or (
                "ConnMan connection request ended in state " + state
            )
            connect_errors.append(error_text)
            log_connection_event(
                "request-failed",
                attempt=attempt,
                state=state or "unknown",
                error_name=error_name or "none",
                authentication_evidence=is_authentication_error(
                    error_name + " " + error_text
                ),
            )

            # ConnMan can remove a service object after a failed association
            # or WPA four-way handshake. Once both state machines are quiet,
            # refresh the object list. If the selected object disappeared,
            # perform one explicit Wi-Fi scan, then reacquire it by its
            # stable service id before considering another Connect request.
            refreshed = refresh_service(0.0)
            if refreshed:
                service, service_properties = refreshed
                service_name = str(service_properties.get("Name", service_name))
                state = str(service_properties.get("State", state))
            else:
                request_wifi_scan(
                    "service-object-missing-after-settled-failure"
                )
                refreshed = refresh_service(
                    min(20.0, remaining_seconds())
                )
                if not refreshed:
                    connect_errors.append(
                        "ConnMan did not republish the selected Wi-Fi service after scan"
                    )
                    log_connection_event(
                        "service-refresh-failed",
                        attempt=attempt,
                        service_id=service_id,
                    )
                    break
                service, service_properties = refreshed
                service_name = str(service_properties.get("Name", service_name))
                state = str(service_properties.get("State", state))
                if state in CONNECTED_STATES:
                    return finalize_connected()
                state = wait_for_connection_state(
                    service,
                    timeout_seconds=remaining_seconds(),
                    result=result,
                    service_name=service_name,
                    progress=emit_progress,
                )
                if state in CONNECTED_STATES:
                    return finalize_connected()

            if not should_retry_connection(
                state, error_name, result["needs_password"], attempt
            ):
                break

            # A settled WPA association or handshake failure can leave the
            # ConnMan service visible but the supplicant idle. The captured
            # device recovered only after a later scan republished AZKABAN.
            # Trigger one bounded scan before retrying the service, even when
            # its object path still exists, then reacquire by stable ID.
            if should_scan_after_settled_failure(
                state, error_name, result["needs_password"], attempt,
                recovery_scan_done,
            ):
                recovery_scan_done = True
                request_wifi_scan("after-settled-connection-failure")
                refreshed = refresh_service(
                    min(20.0, remaining_seconds())
                )
                if not refreshed:
                    connect_errors.append(
                        "ConnMan did not republish the selected Wi-Fi service after recovery scan"
                    )
                    log_connection_event(
                        "service-refresh-failed-after-recovery-scan",
                        attempt=attempt,
                        service_id=service_id,
                    )
                    break
                service, service_properties = refreshed
                service_name = str(service_properties.get("Name", service_name))
                state = str(service_properties.get("State", state))
                if state in CONNECTED_STATES:
                    return finalize_connected()
                state = wait_for_connection_state(
                    service,
                    timeout_seconds=remaining_seconds(),
                    result=result,
                    service_name=service_name,
                    progress=emit_progress,
                )
                if state in CONNECTED_STATES:
                    return finalize_connected()
            time.sleep(min(2 * attempt, 5, remaining_seconds()))
            # Re-read both managers immediately before a retry. If ConnMan or
            # wpa_supplicant started another association, wait instead.
            state = wait_for_connection_state(
                service, timeout_seconds=remaining_seconds(), result=result,
                service_name=service_name, progress=emit_progress
            )
            if state in CONNECTED_STATES:
                return finalize_connected()

        raise RuntimeError(connect_errors[-1] if connect_errors else
                           "Wi-Fi connection failed")
    finally:
        if registered:
            try:
                manager.UnregisterAgent(AGENT_PATH)
            except Exception:
                pass
        agent.remove_from_connection()
        signal.signal(signal.SIGTERM, previous_sigterm)

class PasswordRequired(Exception):
    pass


class IncorrectPassword(Exception):
    pass


class ConnectionCancelled(Exception):
    pass


def main():
    if len(sys.argv) == 2 and sys.argv[1] == "watch":
        try:
            watch_wifi()
            return 0
        except Exception:
            print("ERROR\tstate-monitor-unavailable", flush=True)
            return 1
    if len(sys.argv) == 3 and sys.argv[1] == "forget":
        try:
            forget_service(sys.argv[2])
            return 0
        except Exception:
            print("COULD NOT FORGET WI-FI NETWORK", file=sys.stderr)
            return 1
    if len(sys.argv) == 3 and sys.argv[1] == "disconnect":
        try:
            disconnect_service(sys.argv[2])
            return 0
        except Exception:
            print("COULD NOT DISCONNECT WI-FI NETWORK", file=sys.stderr)
            return 1
    if len(sys.argv) == 3 and sys.argv[1] == "connect":
        try:
            service_path = sys.argv[2]
            if not service_path.startswith("/net/connman/service/"):
                raise ValueError("Invalid ConnMan service path")
            password = sys.stdin.readline().rstrip("\r\n")
            connect_service(service_path, password)
            print("WIFI_RESULT\tconnected", flush=True)
            return 0
        except PasswordRequired:
            print("WIFI_RESULT\tpassword-required", flush=True)
            return 3
        except IncorrectPassword:
            print("WIFI_RESULT\tincorrect-password", flush=True)
            return 5
        except ConnectionCancelled:
            print("WIFI_RESULT\tcancelled", flush=True)
            return 4
        except TimeoutError:
            print("WIFI_RESULT\ttimed-out", flush=True)
            return 6
        except Exception as exc:
            print("WIFI_RESULT\tfailed", flush=True)
            print("CONNECTION FAILED: " + str(exc), file=sys.stderr, flush=True)
            return 1
    if len(sys.argv) != 2 or sys.argv[1] not in (
        "list", "scan", "ui-list", "ui-scan"
    ):
        print(
            "Usage: wifi_helper.py list|scan|ui-list|ui-scan|watch|connect SERVICE_PATH|disconnect SERVICE_PATH|forget SERVICE_PATH",
            file=sys.stderr,
        )
        return 2

    try:
        do_scan = sys.argv[1] in ("scan", "ui-scan")
        services = scan_wifi() if do_scan else list_services()

        if sys.argv[1].startswith("ui-"):
            print_ui_services(services)
            return 0

        result = {
            "ok": True,
            "services": services,
        }
        print(json.dumps(result, separators=(",", ":")))
        return 0
    except Exception as exc:
        print(
            json.dumps({"ok": False, "error": str(exc)}),
            file=sys.stdout,
        )
        return 1


if __name__ == "__main__":
    sys.exit(main())
