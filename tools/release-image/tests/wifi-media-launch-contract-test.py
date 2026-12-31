#!/usr/bin/env python3
"""Guard media launch handoff placement and default-off behavior."""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
APPLICATION = (ROOT / "device/working-ui/app/Application.cpp").read_text()
UI = (ROOT / "device/working-ui/ui/UI.cpp").read_text()
HANDOFF = (ROOT / "device/working-ui/services/WifiMediaLaunchHandoff.hpp").read_text()

assert "captureWifiMediaLaunchHandoff(" in APPLICATION
assert "const bool returningFromMedia = launch || launchMovie || launchTVShow;" in APPLICATION
assert APPLICATION.index("if (returningFromMedia)") < APPLICATION.index("cancelWifiServices(ui);")
assert "wifiResumeAfterMedia = true;" in APPLICATION
assert "if (wifiResumeAfterMedia)" in APPLICATION
assert "resumeWifiAfterMediaLaunch(ui, wifiMediaHandoff);" in APPLICATION
assert "handoff.requestedEnabled = pendingPowerRequest" in HANDOFF
assert "? pendingPowerEnabled : session.requestedEnabled" in HANDOFF
assert "WifiMediaResumeAction::LeaveUninitialized" in HANDOFF
assert "WifiMediaResumeAction::ObserveExisting" in HANDOFF
assert "wifiMediaResumeAction(handoff)" in UI
resume = UI[UI.index("void resumeWifiAfterMediaLaunch"):UI.index("void toggleWifiPower")]
assert "setWifiPowerAsync" not in resume
assert "beginWifiStartup(ui);" not in resume
assert "no radio command or scan issued" in UI
assert "action=observe-only" in UI
assert "ui.wifi.session.services = KiddosServices::WifiPagePhase::Uninitialized;" in UI
assert "ui.wifi.deferNetworkDiscoveryUntilSettings = true;" in UI
assert "wifiObservationHasActiveConnection(" in UI
assert "ui.wifi.deferNetworkDiscoveryUntilSettings = false;" in UI[
    UI.index("void openWifiSettings"):UI.index("void toggleWifiPower")]
assert "if (!ui.wifi.deferNetworkDiscoveryUntilSettings &&\n        ui.wifi.session.retryDue(" in UI
assert "if (ui.wifi.deferNetworkDiscoveryUntilSettings &&" not in UI

# Music keeps the SDL UI alive and does not cross the teardown boundary.
MUSIC = (ROOT / "device/working-ui/services/MusicLauncher.cpp").read_text()
assert "launchMusic(" in MUSIC and "cancelWifiServices" not in MUSIC

print("PASS: media return observes live Wi-Fi only; untouched Wi-Fi stays uninitialized")
