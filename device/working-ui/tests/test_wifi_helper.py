#!/usr/bin/env python3
"""Host-side regression tests for ConnMan connection-state policy."""
import importlib.util
import pathlib
import sys
import types
import unittest
import contextlib
import io
from unittest import mock


SOURCE = pathlib.Path(__file__).resolve().parents[1] / "wifi_helper.py"
sys.modules.setdefault("dbus", types.ModuleType("dbus"))
SPEC = importlib.util.spec_from_file_location("kiddos_wifi_helper", SOURCE)
wifi_helper = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(wifi_helper)


class NamedError(Exception):
    def __init__(self, name, message):
        super().__init__(message)
        self.name = name

    def get_dbus_name(self):
        return self.name


class FakeService:
    def __init__(self, states):
        self.states = iter(states)
        self.last = "unknown"

    def GetProperties(self, **_kwargs):
        self.last = next(self.states, self.last)
        return {"State": self.last}


class FakeCFunction:
    def __init__(self, callback):
        self.callback = callback
        self.argtypes = None
        self.restype = None

    def __call__(self, *args):
        return self.callback(*args)


class FakeGLib:
    def __init__(self):
        self.next_source = 1
        self.callbacks = {}
        self.loop_runs = 0
        self.removed = []
        self.on_run = None
        self.g_timeout_add = FakeCFunction(self.add_timeout)
        self.g_source_remove = FakeCFunction(self.remove_source)
        self.g_main_loop_run = FakeCFunction(self.run_loop)
        self.g_main_loop_quit = FakeCFunction(lambda _loop: None)

    def add_timeout(self, _milliseconds, callback, _data):
        source = self.next_source
        self.next_source += 1
        self.callbacks[source] = callback
        return source

    def remove_source(self, source):
        self.removed.append(source)
        self.callbacks.pop(source, None)
        return 1

    def run_loop(self, _loop):
        self.loop_runs += 1
        if self.on_run is not None:
            self.on_run()
            return
        callback = next(iter(self.callbacks.values()))
        callback(None)


class WifiConnectionPolicyTests(unittest.TestCase):
    def fake_clock(self):
        now = [0.0]

        def monotonic():
            return now[0]

        def sleep(seconds):
            now[0] += seconds

        return now, monotonic, sleep

    def test_connman_invalid_key_error_is_ambiguous_not_password_evidence(self):
        self.assertFalse(wifi_helper.is_authentication_error(
            NamedError("net.connman.Error.InvalidKey", "invalid key")
        ))
        self.assertTrue(wifi_helper.is_authentication_error(
            NamedError("net.connman.Error.Failed", "incorrect password")
        ))
        self.assertTrue(wifi_helper.is_authentication_error(
            NamedError("net.connman.Error.Failed", "invalid passphrase")
        ))
        self.assertFalse(wifi_helper.is_authentication_error(
            NamedError("net.connman.Error.Failed", "authentication failed")
        ))
        self.assertFalse(wifi_helper.is_authentication_error(
            NamedError("net.connman.Error.Failed", "Operation failed")
        ))
        self.assertFalse(wifi_helper.is_authentication_error(
            NamedError("org.freedesktop.DBus.Error.NoReply", "Timed out")
        ))

    def test_service_identifier_resolves_current_connman_object(self):
        services = [
            ("/net/connman/service/ethernet_cable", {"Type": "ethernet"}),
            ("/net/connman/service/wifi_old", {"Type": "wifi"}),
            ("/net/connman/service/wifi_current", {"Type": "wifi"}),
        ]
        self.assertEqual(
            wifi_helper.connman_service_path_for_id(services, "wifi_current"),
            "/net/connman/service/wifi_current",
        )
        self.assertIsNone(wifi_helper.connman_service_path_for_id(
            services, "wifi_disappeared"
        ))

    def test_service_id_is_derived_from_the_selected_object_path(self):
        self.assertEqual(
            wifi_helper.connman_service_id(
                "/net/connman/service/wifi_selected"
            ),
            "wifi_selected",
        )

    def test_service_list_does_not_depend_on_a_selected_service_path(self):
        expected_path = "/net/connman/service/wifi_azkaban"
        manager = mock.Mock()
        manager.GetServices.return_value = [(
            expected_path,
            {
                "Type": "wifi",
                "Name": "AZKABAN",
                "Security": ["psk"],
                "Strength": 72,
                "State": "ready",
                "Favorite": True,
                "AutoConnect": True,
            },
        )]
        bus = mock.Mock()
        bus.get_object.return_value = manager
        with mock.patch.object(
            wifi_helper.dbus, "SystemBus", return_value=bus, create=True
        ), mock.patch.object(
            wifi_helper.dbus, "Interface", side_effect=lambda obj, _name: obj,
            create=True,
        ):
            listed = wifi_helper.list_services()
        self.assertEqual(len(listed), 1)
        self.assertEqual(listed[0]["path"], expected_path)
        self.assertEqual(listed[0]["name"], "AZKABAN")
        self.assertTrue(listed[0]["favorite"])

    def test_ui_list_marks_saved_networks_without_losing_connection_fields(self):
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            wifi_helper.print_ui_services([{
                "path": "/net/connman/service/wifi_saved",
                "name": "FAMILY WIFI",
                "strength": 83,
                "security": ["psk"],
                "state": "online",
                "favorite": True,
                "autoconnect": True,
            }])
        self.assertEqual(output.getvalue().strip().split("\t"), [
            "/net/connman/service/wifi_saved", "FAMILY WIFI", "83",
            "secured", "online", "1", "1",
        ])

    def test_watch_state_is_sanitized_and_contains_no_credential_field(self):
        record = wifi_helper.format_watch_state(
            True, True,
            {"state": "association", "name": "Family\tWiFi",
             "path": "/net/connman/service/wifi_family", "strength": 62,
             "favorite": True, "autoconnect": True, "ipv4": ""},
            {"state": "authenticating", "scanning": False},
        )
        fields = record.split("\t")
        self.assertEqual(len(fields), 13)
        self.assertEqual(fields[0], "STATE")
        self.assertEqual(fields[4], "association")
        self.assertEqual(fields[5], "Family WiFi")
        self.assertEqual(fields[11], "authenticating")
        self.assertFalse(any("password" in value.lower() for value in fields))

    def test_connman_service_sort_is_stable_for_same_rank(self):
        services = [
            {"path": "/net/connman/service/wifi_z", "name": "Zoo",
             "strength": 70, "security": ["psk"], "state": "idle",
             "favorite": True, "autoconnect": True},
            {"path": "/net/connman/service/wifi_a", "name": "Alpha",
             "strength": 70, "security": ["psk"], "state": "idle",
             "favorite": True, "autoconnect": True},
        ]
        services = wifi_helper.sort_services(services)
        self.assertEqual([item["name"] for item in services], ["Alpha", "Zoo"])

    def test_forget_removes_only_valid_selected_connman_service(self):
        service = mock.Mock()
        bus = mock.Mock()
        bus.get_object.return_value = object()
        with mock.patch.object(
            wifi_helper.dbus, "SystemBus", return_value=bus, create=True
        ), mock.patch.object(
            wifi_helper.dbus, "Interface", return_value=service, create=True
        ):
            wifi_helper.forget_service(
                "/net/connman/service/wifi_selected"
            )
        service.Remove.assert_called_once_with()
        bus.get_object.assert_called_once_with(
            "net.connman", "/net/connman/service/wifi_selected"
        )

    def test_forget_rejects_non_wifi_or_malformed_object_paths(self):
        for path in ("/net/connman/service/ethernet_home",
                     "not-an-object-path",
                     "/net/connman/service/wifi_bad\nInjected"):
            with self.subTest(path=path):
                with self.assertRaises(ValueError):
                    wifi_helper.forget_service(path)

    def test_ap_authentication_timeout_is_not_labeled_bad_password(self):
        self.assertFalse(wifi_helper.is_authentication_error(
            "authentication timeout; WPA 4-way handshake failed"
        ))

    def test_connect_callback_wait_is_bounded_and_pumps_glib(self):
        service = FakeService(["idle", "idle"])
        result = {"done": False}
        glib = FakeGLib()
        _, monotonic, _ = self.fake_clock()
        clock_values = iter([0.0, 0.0, 1.0])
        with mock.patch("time.monotonic", side_effect=lambda: next(clock_values)):
            completed = wifi_helper.run_glib_until_connect_result(
                glib, object(), service, result, timeout_seconds=1.0
            )
        self.assertFalse(completed)
        self.assertTrue(result["connect_reply_timeout"])
        self.assertEqual(glib.loop_runs, 1)
        self.assertEqual(glib.removed, [])

    def test_connect_wait_accepts_state_success_without_delayed_reply(self):
        service = FakeService(["idle", "online"])
        result = {"done": False}
        glib = FakeGLib()
        _, monotonic, _ = self.fake_clock()
        clock_values = iter([0.0, 0.0, 0.5])
        with mock.patch("time.monotonic", side_effect=lambda: next(clock_values)):
            completed = wifi_helper.run_glib_until_connect_result(
                glib, object(), service, result, timeout_seconds=1.0
            )
        self.assertTrue(completed)
        self.assertTrue(result["connection_observed"])
        self.assertFalse(result.get("connect_reply_timeout", False))

    def test_connect_reply_removes_still_armed_glib_poll_source(self):
        service = FakeService(["idle"])
        result = {"done": False}
        glib = FakeGLib()
        glib.on_run = lambda: result.update(done=True)
        clock_values = iter([0.0, 0.0])
        with mock.patch("time.monotonic", side_effect=lambda: next(clock_values)):
            completed = wifi_helper.run_glib_until_connect_result(
                glib, object(), service, result, timeout_seconds=1.0
            )
        self.assertTrue(completed)
        self.assertEqual(glib.removed, [1])

    def test_active_connman_states_are_not_retried(self):
        for state in ("association", "configuration", "disconnect"):
            with self.subTest(state=state):
                self.assertTrue(wifi_helper.is_connection_in_progress(state))
                self.assertFalse(wifi_helper.should_retry_connection(
                    state, "net.connman.Error.Failed", False, 1
                ))

    def test_retries_only_settled_recoverable_failures(self):
        self.assertTrue(wifi_helper.should_retry_connection(
            "idle", "net.connman.Error.Failed", False, 1
        ))
        self.assertTrue(wifi_helper.should_retry_connection(
            "failure", "org.freedesktop.DBus.Error.NoReply", False, 2
        ))
        self.assertTrue(wifi_helper.should_retry_connection(
            "idle", "net.connman.Error.InvalidKey", False, 1
        ))
        self.assertFalse(wifi_helper.should_retry_connection(
            "idle", "net.connman.Error.Failed", True, 1
        ))
        self.assertFalse(wifi_helper.should_retry_connection(
            "idle", "net.connman.Error.Failed", False, 3
        ))
        self.assertFalse(wifi_helper.should_retry_connection(
            "online", "net.connman.Error.Failed", False, 1
        ))

    def test_one_scan_follows_a_settled_ambiguous_association_failure(self):
        self.assertTrue(wifi_helper.should_scan_after_settled_failure(
            "idle", "net.connman.Error.InvalidKey", False, 1, False
        ))
        self.assertTrue(wifi_helper.should_scan_after_settled_failure(
            "failure", "", False, 2, False
        ))
        self.assertFalse(wifi_helper.should_scan_after_settled_failure(
            "association", "", False, 1, False
        ))
        self.assertFalse(wifi_helper.should_scan_after_settled_failure(
            "ready", "", False, 1, False
        ))
        self.assertFalse(wifi_helper.should_scan_after_settled_failure(
            "idle", "", True, 1, False
        ))
        self.assertFalse(wifi_helper.should_scan_after_settled_failure(
            "idle", "incorrect password", False, 1, False
        ))
        self.assertFalse(wifi_helper.should_scan_after_settled_failure(
            "idle", "", False, 1, True
        ))
        self.assertFalse(wifi_helper.should_scan_after_settled_failure(
            "idle", "", False, 3, False
        ))

    def test_state_waits_until_connman_leaves_association(self):
        service = FakeService([
            "association", "configuration", "idle", "idle", "ready"
        ])
        states = iter([
            {"state": "associating", "scanning": False, "ssid": "AZKABAN"},
            {"state": "associated", "scanning": False, "ssid": "AZKABAN"},
            {"state": "4way_handshake", "scanning": False, "ssid": "AZKABAN"},
            {"state": "completed", "scanning": False, "ssid": "AZKABAN"},
        ])
        _, monotonic, sleep = self.fake_clock()
        with mock.patch.object(
            wifi_helper, "read_supplicant_status", side_effect=lambda: next(states)
        ), mock.patch("time.monotonic", side_effect=monotonic), mock.patch(
            "time.sleep", side_effect=sleep
        ):
            state = wifi_helper.wait_for_connection_state(
                service, timeout_seconds=10.0, service_name="AZKABAN"
            )
        self.assertEqual(state, "ready")

    def test_connman_idle_does_not_end_active_supplicant_association(self):
        service = FakeService(["idle", "idle", "ready"])
        states = iter([
            {"state": "associating", "scanning": False, "ssid": "AZKABAN"},
            {"state": "4way_handshake", "scanning": False, "ssid": "AZKABAN"},
        ])
        _, monotonic, sleep = self.fake_clock()
        with mock.patch.object(
            wifi_helper, "read_supplicant_status", side_effect=lambda: next(states)
        ), mock.patch("time.monotonic", side_effect=monotonic), mock.patch(
            "time.sleep", side_effect=sleep
        ):
            state = wifi_helper.wait_for_connection_state(
                service, timeout_seconds=10.0, service_name="AZKABAN"
            )
        self.assertEqual(state, "ready")

    def test_settled_supplicant_failure_becomes_retryable(self):
        service = FakeService(["idle"] * 8)
        _, monotonic, sleep = self.fake_clock()
        with mock.patch.object(
            wifi_helper,
            "read_supplicant_status",
            return_value={"state": "disconnected", "scanning": False, "ssid": None},
        ), mock.patch("time.monotonic", side_effect=monotonic), mock.patch(
            "time.sleep", side_effect=sleep
        ):
            state = wifi_helper.wait_for_connection_state(
                service, timeout_seconds=20.0, service_name="AZKABAN"
            )
        self.assertEqual(state, "idle")

    def test_supplicant_attempt_for_another_ssid_does_not_block(self):
        self.assertFalse(wifi_helper.supplicant_attempt_matches(
            {"state": "associating", "scanning": False, "ssid": "OTHER"},
            "AZKABAN",
        ))
        self.assertTrue(wifi_helper.supplicant_attempt_matches(
            {"state": "associating", "scanning": False, "ssid": "AZKABAN"},
            "AZKABAN",
        ))

    def test_unrelated_scan_without_current_network_does_not_block_connect(self):
        self.assertFalse(wifi_helper.supplicant_attempt_matches(
            {"state": "disconnected", "scanning": True, "ssid": None},
            "AZKABAN",
        ))

    def test_scan_for_target_network_blocks_overlapping_connect(self):
        self.assertTrue(wifi_helper.supplicant_attempt_matches(
            {"state": "scanning", "scanning": True, "ssid": "AZKABAN"},
            "AZKABAN",
        ))

    def test_idle_failure_must_remain_quiet_for_two_scan_intervals(self):
        service = FakeService(["idle"] * 20)
        _, monotonic, sleep = self.fake_clock()
        with mock.patch.object(
            wifi_helper,
            "read_supplicant_status",
            return_value={"state": "disconnected", "scanning": False, "ssid": None},
        ), mock.patch("time.monotonic", side_effect=monotonic), mock.patch(
            "time.sleep", side_effect=sleep
        ):
            state = wifi_helper.wait_for_connection_state(
                service, timeout_seconds=20.0, service_name="AZKABAN"
            )
        self.assertEqual(state, "idle")
        self.assertGreaterEqual(
            monotonic(), wifi_helper.CONNECTION_FAILURE_QUIET_SECONDS
        )

    def test_scan_gap_shorter_than_observed_retry_interval_is_not_terminal(self):
        service = FakeService(["idle"] * 30)
        samples = [
            {"state": "disconnected", "scanning": False, "ssid": None}
            for _ in range(6)
        ]
        samples.append(
            {"state": "scanning", "scanning": True, "ssid": "AZKABAN"}
        )
        samples.extend(
            {"state": "disconnected", "scanning": False, "ssid": None}
            for _ in range(20)
        )
        states = iter(samples)
        now, monotonic, sleep = self.fake_clock()
        with mock.patch.object(
            wifi_helper, "read_supplicant_status", side_effect=lambda: next(states)
        ), mock.patch("time.monotonic", side_effect=monotonic), mock.patch(
            "time.sleep", side_effect=sleep
        ):
            state = wifi_helper.wait_for_connection_state(
                service, timeout_seconds=30.0, service_name="AZKABAN"
            )
        self.assertEqual(state, "idle")
        self.assertGreaterEqual(now[0], 18.0)

    def test_cancelled_wait_does_not_issue_another_connection(self):
        service = FakeService(["association"])
        with mock.patch.object(
            wifi_helper, "read_supplicant_status",
            return_value={"state": "associating", "scanning": False, "ssid": "AZKABAN"},
        ):
            with self.assertRaises(wifi_helper.ConnectionCancelled):
                wifi_helper.wait_for_connection_state(
                service,
                timeout_seconds=10.0,
                result={"cancelled": True},
                    service_name="AZKABAN",
                )


if __name__ == "__main__":
    unittest.main(verbosity=2)
