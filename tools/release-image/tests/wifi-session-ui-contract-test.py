#!/usr/bin/env python3
"""Guard the event-driven, shared Wi-Fi UI state contract."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
STATE = (ROOT / "device/working-ui/screens/ScreenState.hpp").read_text()
SESSION = (ROOT / "device/working-ui/services/WifiSessionModel.hpp").read_text()
SERVICE = (ROOT / "device/working-ui/services/WifiService.cpp").read_text()
UI = (ROOT / "device/working-ui/ui/UI.cpp").read_text()
HEADER = (ROOT / "device/working-ui/ui/SharedHeader.cpp").read_text()
SCREEN = (ROOT / "device/working-ui/screens/WifiScreen.cpp").read_text()
HELPER = (ROOT / "device/working-ui/wifi_helper.py").read_text()
APPLICATION = (ROOT / "device/working-ui/app/Application.cpp").read_text()

assert "WifiSessionModel session" in STATE
assert "WifiTask networkTask" in STATE and "WifiMonitor monitor" in STATE
assert "connectionNeedsPassword" in SESSION
assert "retryDelays" in SESSION
assert "reconnectSuppressed" in SESSION
assert "ServicesChanged" in HELPER and "net.connman.Service" in HELPER
assert "path_namespace" not in HELPER
assert '"watch"' in HELPER and '"ui-scan"' in HELPER
assert "std::chrono::seconds(65)" in SERVICE
assert "startWifiNetworkTask" in UI and "startWifiMonitor" in UI
assert "readWifiStatus()" not in UI
assert "KiddosServices::WifiSessionModel::Clock::now()" in UI
assert "ui.wifi.session.compact" in HEADER
assert "WifiConnectionPhase::RetryWaiting" in SCREEN
assert "WifiConnectionSource::SavedAutomatic" in UI
assert "WifiConnectionSource::AutoReconnect" in UI
assert "wifiSession = ui.wifi.session" in APPLICATION
assert "std::string(password)" not in HELPER
assert "finishWifiPowerFromObservation" in UI
assert 'radio-verification matched source=pre-exit-observation' in UI
assert "requested-fresh-connman-snapshot" in UI
assert "radioRequestFailedNow()" in UI
assert "networkScanRetryAvailable" in STATE
assert '"SCAN FAILED - PRESS A TO RETRY"' in UI
assert '"SCAN TIMED OUT - PRESS A TO RETRY"' in UI
assert '"network-task finished kind="' in UI
assert "if (actualPowerKnown) requestedEnabled = actualEnabled;" in SESSION
assert "fitUtf8Text" in SCREEN
assert "FAILED - PRESS A TO RETRY" in SCREEN
assert "wifiNetworkActionLabel(retrySelectedNetwork)" in SCREEN
assert "kWifiPasswordActionKeyWidth" in SCREEN
assert 'rows.push_back({"SHIFT", symbols ? "ABC" : "123", "SPACE", "CLEAR",' in (
    ROOT / "device/working-ui/ui/WifiPasswordKeyboard.hpp"
).read_text()
assert '"BKSP"' not in (ROOT / "device/working-ui/ui/WifiPasswordKeyboard.hpp").read_text()
assert "if (!ui.wifi.password.empty())" in (
    ROOT / "device/working-ui/app/NavigationController.cpp"
).read_text()
NAVIGATION = (ROOT / "device/working-ui/app/NavigationController.cpp").read_text()
assert "else if (ui.wifi.selectedRow == 1)" in NAVIGATION
assert "loadWifiNetworks(ui, true)" in NAVIGATION
assert "WifiConnectionSource::ManualRetry" in NAVIGATION

print("PASS: shared Wi-Fi state, event monitor, bounded async actions, and UI reporting contract")
