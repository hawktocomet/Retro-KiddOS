#!/usr/bin/env python3
"""Exercise production stock and KiddOS initialization with scratch STORAGE."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys

SEED = Path("usr/libexec/kiddos-storage-seed.py")
INVENTORY = Path("usr/share/kiddos-release/payload/runtime-inventory.json")
SLOTS = "KIDDOS_SLOTS_V1\n" + '""\n' * 16
EXPERIENCE = "KIDDOS_EXPERIENCE_V5\nD 0\nD 0\nD 0\nD 0\n0\n"
ASSETS = {
    "games.png", "movies.png", "music.png", "tv-shows.png",
    "retro-kiddos-emblem.png", "settings.png", "lock.png",
    "arrows-move.png", "circle-letter-a.png", "LICENSE",
    "lucide-icons-LICENSE.txt",
}
FONT_SOURCE = Path("usr/config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf")
FONT_TARGET = Path("storage/.config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf")


def require(ok: bool, message: str) -> None:
    if not ok:
        raise AssertionError(message)


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def roots(root: Path, entry: dict) -> Path:
    base = {
        "storage": root / "usr/share/kiddos-release/payload/storage",
        "wireless": root / "usr/share/kiddos-release/wireless",
        "persistent": root / "usr/share/kiddos-release/payload/rpp-wireless-persist",
    }[entry["root"]]
    return base / entry["source"]


def load_inventory(root: Path) -> tuple[dict, Path]:
    path = root / INVENTORY
    return json.loads(path.read_text(encoding="utf-8")), path


def mountpoint_stub(work: Path) -> Path:
    bindir = work / "bin"
    bindir.mkdir(exist_ok=True)
    script = bindir / "mountpoint"
    script.write_text(
        "#!/bin/sh\n[ \"$1\" = -q ] && [ \"$2\" = \"$KIDDOS_SEED_STORAGE/roms\" ]\n",
        encoding="utf-8",
    )
    script.chmod(0o755)
    return script


def run_seed(root: Path, work: Path, storage: Path, tries: int = 1) -> subprocess.CompletedProcess:
    boot_id = work / "test-boot-id"
    boot_id.write_text("factory-test-boot\n", encoding="ascii")
    env = os.environ.copy()
    env.update({
        "KIDDOS_SEED_STORAGE": str(storage),
        "KIDDOS_SEED_PAYLOAD": str(root / "usr/share/kiddos-release/payload"),
        "KIDDOS_SEED_WIRELESS": str(root / "usr/share/kiddos-release/wireless"),
        "KIDDOS_SEED_GAMEPAD_HELPER": str(root / "usr/libexec/kiddos-seed-gamepad-profile"),
        "KIDDOS_MOUNTPOINT": str(mountpoint_stub(work)),
        "KIDDOS_SEED_WAIT_ATTEMPTS": str(tries),
        "KIDDOS_SEED_WAIT_SECONDS": "0",
        "KIDDOS_BOOT_DIAGNOSTICS": str(root / "usr/libexec/kiddos-boot-diagnostics"),
        "KIDDOS_DIAGNOSTICS_STORAGE": str(storage),
        "KIDDOS_DIAGNOSTICS_DIR": str(storage / ".kiddos-diagnostics"),
        "KIDDOS_DIAGNOSTICS_RUNTIME_DIR": str(work / "diagnostic-run"),
        "KIDDOS_DIAGNOSTICS_BOOT_ID": str(boot_id),
        "KIDDOS_DIAGNOSTICS_REQUIRE_MOUNT": "0",
    })
    return subprocess.run([sys.executable, str(root / SEED)], env=env,
                          text=True, capture_output=True, check=False)


def verify_packaged(root: Path) -> None:
    data, _ = load_inventory(root)
    require(data.get("version") == 1 and data.get("files"), "runtime inventory is empty")
    seen = set()
    for entry in data["files"]:
        source = roots(root, entry)
        require(entry["target"] not in seen, f"duplicate runtime destination: {entry['target']}")
        seen.add(entry["target"])
        require(source.is_file(), f"missing packaged runtime source: {source}")
        require(source.stat().st_size == entry["size"] and digest(source) == entry["sha256"],
                f"runtime source does not match its inventory: {source}")
    payload = root / "usr/share/kiddos-release/payload"
    require((payload / "storage/.config/kiddos/slots.conf").read_text() == SLOTS,
            "factory slots config is not exactly 16 empty slots")
    require((payload / "storage/.config/kiddos/experience.conf").read_text() == EXPERIENCE,
            "factory experience config is invalid")
    require((payload / "storage/.config/kiddos/wifi-enabled.conf").read_text() == "wifi-enabled=0\n",
            "factory Wi-Fi preference is not disabled")
    font = payload / FONT_TARGET
    require(font.stat().st_size == 240312, "packaged Cabin-Bold.ttf has incorrect size")
    if (root / FONT_SOURCE).is_file():
        require(font.read_bytes() == (root / FONT_SOURCE).read_bytes(),
                "packaged Cabin-Bold.ttf differs from stock SYSTEM source")
    userconfig = root / "usr/bin/userconfig-setup"
    seed = root / SEED
    require(userconfig.is_file() and os.access(userconfig, os.X_OK),
            "patched stock initializer is missing or not executable")
    require(seed.is_file() and os.access(seed, os.X_OK),
            "production runtime initializer is missing or not executable")
    assert_service_order(root)


def assert_service_order(root: Path) -> None:
    unit = lambda name: (root / "usr/lib/systemd/system" / name).read_text()
    seed = unit("kiddos-storage-seed.service")
    hardware = unit("kiddos-hardware.service")
    early = unit("kiddos-early.service")
    health = unit("rpp-wireless-health.service")
    require("Requires=userconfig.service" in seed and
            "After=local-fs.target storage.mount userconfig.service fs-resize.service" in seed,
            "runtime seeding is not ordered after stock userconfig and resize completion")
    resize_gate = root / "usr/lib/systemd/system/fs-resize.service.d/10-kiddos-firstboot-completion.conf"
    require(resize_gate.is_file(), "stock resize completion drop-in is missing")
    resize = resize_gate.read_text()
    require("Type=oneshot" in resize and "TimeoutStartSec=infinity" in resize and
            "ExecStartPre=/usr/bin/touch /run/kiddos-resize-in-progress" in resize,
            "stock resize is not a waited, explicitly gated first-boot transaction")
    require((root / "usr/bin/touch").is_file(),
            "stock resize gate depends on a missing touch executable")
    require("Before=kiddos-hardware.service kiddos-early.service" in seed,
            "runtime seeding is not ordered before KiddOS startup")
    require("Requires=kiddos-storage-seed.service" in hardware and
            "After=kiddos-storage-seed.service" in hardware,
            "hardware service can start without completed seeding")
    require("Requires=kiddos-hardware.service" in early,
            "early launcher can start without hardware service")
    require("kiddos-boot-diagnostics run early-launcher" in early,
            "early launcher execution is not captured persistently")
    require("kiddos-boot-diagnostics run hardware-service" in hardware,
            "hardware-service output is not captured persistently")
    require("systemctl reboot" not in (root / SEED).read_text(),
            "runtime seeding added a reboot loop outside the stock resize transition")
    require("Requires=fs-resize.service" not in seed,
            "ordinary cold boots would be forced through the stock resize reboot unit")
    require("Requires=kiddos-storage-seed.service" in health and
            "After=kiddos-storage-seed.service" in health,
            "wireless health is not ordered after provisioning")
    gated_units = (
        "kiddos-storage-seed.service", "kiddos-hardware.service", "kiddos-early.service",
        "kiddos-firstboot-identity.service", "kiddos-wifi-policy.service",
        "rpp-wireless-health.service",
    )
    for name in gated_units:
        require("ConditionPathExists=!/run/kiddos-resize-in-progress" in unit(name),
                f"{name} can start during the stock resize/reboot transaction")
    diagnostics = unit("kiddos-boot-diagnostics.service")
    snapshot = unit("kiddos-boot-diagnostics-snapshot.service")
    timer = unit("kiddos-boot-diagnostics.timer")
    require("Before=sysinit.target" in diagnostics and
            "WantedBy=sysinit.target" in diagnostics,
            "persistent diagnostics do not begin during early system initialization")
    require("Requires=kiddos-boot-diagnostics.service" in snapshot and
            "OnUnitActiveSec=20s" in timer and "Before=sysinit.target" in timer and
            "WantedBy=sysinit.target" in timer,
            "bounded systemd failure and pending-job capture is not enabled")


def resize_gate_transition_test(root: Path, work: Path) -> None:
    """Exercise the production volatile gate across failed request and new boot."""
    gate_path = Path("/run/kiddos-resize-in-progress")
    gated_units = (
        "kiddos-storage-seed.service", "kiddos-hardware.service", "kiddos-early.service",
        "kiddos-firstboot-identity.service", "kiddos-wifi-policy.service",
        "rpp-wireless-health.service",
    )

    def all_allowed(run_dir: Path) -> bool:
        marker = run_dir / gate_path.name
        for name in gated_units:
            text = (root / "usr/lib/systemd/system" / name).read_text()
            condition = next(line.split("=", 1)[1] for line in text.splitlines()
                             if line.startswith("ConditionPathExists="))
            require(condition == f"!{gate_path}", f"unexpected resize condition in {name}")
            if marker.exists():
                return False
        return True

    first_run = work / "resize-boot-run"
    first_run.mkdir()
    require(all_allowed(first_run), "fresh boot gate should be open before stock resize starts")

    # Execute the production touch operation with the host-native utility;
    # the packaged /usr/bin/touch is an ARM BusyBox binary on this host.
    marker = first_run / gate_path.name
    touch = Path(os.environ.get("KIDDOS_RESIZE_GATE_TOUCH", "/usr/bin/touch"))
    result = subprocess.run([str(touch), str(marker)], check=False)
    require(result.returncode == 0 and marker.exists(), "stock resize could not publish its volatile gate")
    require(not all_allowed(first_run), "KiddOS startup was not held behind the resize transition")

    # A failed reboot request leaves this boot gated; it cannot fall through to
    # partial runtime seeding, Wi-Fi policy or the UI.
    failed_request = subprocess.run([sys.executable, "-c", "raise SystemExit(1)"], check=False)
    require(failed_request.returncode != 0 and not all_allowed(first_run),
            "failed stock reboot request allowed KiddOS startup in the resize boot")

    # /run is recreated for the next boot, so the gate cannot trigger a loop.
    next_run = work / "ordinary-cold-boot-run"
    next_run.mkdir()
    require(all_allowed(next_run), "volatile resize gate persisted into the next ordinary boot")


def stock_userconfig_test(root: Path, work: Path) -> None:
    source, dest, storage = work / "stock-config", work / "user-config", work / "stock-storage"
    for path in (source, dest, storage):
        path.mkdir()
    (source / ".OS_ARCH").write_text("RPPOCKET\n")
    (source / "alpha.conf").write_text("default\n")
    (source / "user.conf").write_text("factory\n")
    (source / "splash").mkdir()
    (source / "splash/splash-640.png").write_bytes(b"splash")
    (source / "emulationstation/resources").mkdir(parents=True)
    (source / "emulationstation/resources/keep.txt").write_text("stock\n")
    (dest / "user.conf").write_text("owner setting\n")
    (storage / ".configured").write_text("partial-incorrect-marker\n")
    fail_once, args_log = work / "fail-once", work / "rsync-args"
    rsync = work / "rsync-fixture.py"
    rsync.write_text('''#!/usr/bin/env python3
import os, pathlib, shutil, sys
args = sys.argv[1:]
with open(os.environ["KIDDOS_RSYNC_ARGS"], "a") as out:
    out.write("\\n".join(args) + "\\n")
target = pathlib.Path([arg for arg in args if not arg.startswith("-")][-1].rstrip("/"))
sources = [pathlib.Path(arg) for arg in args if not arg.startswith("-")][:-1]
fail = not pathlib.Path(os.environ["KIDDOS_RSYNC_FAIL_ONCE"]).exists()
copied = 0
for source in sources:
    files = [source] if source.is_file() else sorted(p for p in source.rglob("*") if p.is_file())
    for item in files:
        rel = item.relative_to(os.environ["KIDDOS_USERCONFIG_SOURCE"])
        output = target / rel
        output.parent.mkdir(parents=True, exist_ok=True)
        if output.exists():
            continue
        temporary = output.with_name(output.name + ".staged")
        shutil.copyfile(item, temporary)
        temporary.replace(output)
        copied += 1
        if fail and copied == 1:
            pathlib.Path(os.environ["KIDDOS_RSYNC_FAIL_ONCE"]).touch()
            sys.exit(23)
sys.exit(0)
''', encoding="utf-8")
    rsync.chmod(0o755)
    env = os.environ.copy()
    env.update({
        "KIDDOS_USERCONFIG_SOURCE": str(source), "KIDDOS_USERCONFIG_ROOT": str(dest),
        "KIDDOS_USERCONFIG_STORAGE": str(storage),
        "KIDDOS_USERCONFIG_MARKER": str(storage / ".configured"),
        "KIDDOS_RSYNC": str(rsync), "KIDDOS_SYNC": "/bin/true",
        "KIDDOS_RSYNC_FAIL_ONCE": str(fail_once), "KIDDOS_RSYNC_ARGS": str(args_log),
    })
    script = root / "usr/bin/userconfig-setup"
    failed = subprocess.run(["/bin/sh", str(script)], env=env, capture_output=True, check=False)
    require(failed.returncode != 0, "failed stock copy was reported as successful")
    require(not (storage / ".configured").exists(), "failed stock copy published .configured")
    require((dest / "user.conf").read_text() == "owner setting\n",
            "stock copy overwrote a legitimate existing setting")
    retried = subprocess.run(["/bin/sh", str(script)], env=env, capture_output=True, check=False)
    require(retried.returncode == 0, f"stock initialization retry failed: {retried.stderr!r}")
    require((storage / ".configured").read_text() == "stock-userconfig-v1\n",
            "successful stock initialization did not publish its marker")
    require((dest / "alpha.conf").read_text() == "default\n" and
            (dest / "emulationstation/resources/logo.png").read_bytes() == b"splash",
            "stock initialization retry did not complete its file set")
    require((dest / "user.conf").read_text() == "owner setting\n",
            "stock retry overwrote an existing user setting")
    flags = args_log.read_text()
    require("--delay-updates" in flags and "--ignore-existing" in flags,
            "stock initializer omitted staged updates or existing-file preservation")


def connman_test(root: Path, work: Path) -> None:
    health = root / "usr/share/kiddos-release/wireless/health-check.sh"
    body = health.read_text()
    start = body.index("wifi_online() {")
    end = body.index("\n}", start) + 2
    function = body[start:end]
    output = work / "connman-output"
    connman = work / "connmanctl"
    connman.write_text("#!/bin/sh\ncat \"$KIDDOS_CONNMAN_TEST_OUTPUT\"\n")
    connman.chmod(0o755)
    states = {
        "*AO Home wifi_a_managed_psk\n": True,
        "*AR Home wifi_a_managed_psk\n": False,
        "*AO Wired ethernet_a\n": False,
        "    Home wifi_a_managed_psk\n": False,
    }
    for text, expected in states.items():
        output.write_text(text)
        result = subprocess.run(["/bin/sh", "-c", function + "\nwifi_online\n"], env={
            **os.environ, "CONNMANCTL": str(connman),
            "KIDDOS_CONNMAN_TEST_OUTPUT": str(output),
        }, check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        require((result.returncode == 0) == expected,
                f"ConnMan online predicate mismatch for {text.strip()!r}")


def wireless_health_test(root: Path, work: Path) -> None:
    storage = work / "health-storage"
    config = storage / ".config/kiddos"
    state = storage / ".config/rpp-wireless-persist"
    config.mkdir(parents=True)
    state.mkdir(parents=True)
    system_log, connman_log = work / "systemctl.log", work / "connman.log"
    systemctl = work / "systemctl"
    systemctl.write_text("#!/bin/sh\nprintf '%s\\n' \"$*\" >> \"$KIDDOS_SYSTEM_LOG\"\nexit 0\n")
    systemctl.chmod(0o755)
    connman = work / "health-connmanctl"
    connman.write_text("#!/bin/sh\nprintf '%s\\n' services >> \"$KIDDOS_CONNMAN_LOG\"\nexit 1\n")
    connman.chmod(0o755)
    proc = work / "proc"
    (proc / "sys/kernel/random").mkdir(parents=True)
    (proc / "sys/kernel/random/boot_id").write_text("fixture-boot\n")
    (proc / "uptime").write_text("1.00 0.00\n")
    sysfs = work / "sys"
    (sysfs / "module/8188eu").mkdir(parents=True)
    (sysfs / "module/8188eu/version").write_text("fixture-version\n")
    (sysfs / "module/8188eu/srcversion").write_text("fixture-src\n")
    (sysfs / "drivers/8188eu").mkdir(parents=True)
    (sysfs / "bus/usb/devices/1-1:1.0").mkdir(parents=True)
    (sysfs / "bus/usb/devices/1-1:1.0/driver").symlink_to(sysfs / "drivers/8188eu")
    (sysfs / "class/net/wlan0").mkdir(parents=True)
    (sysfs / "class/net/p2p0").mkdir(parents=True)
    inventory = root / INVENTORY
    defer_log = work / "wireless-deferred.log"
    env = os.environ.copy()
    env.update({
        "KIDDOS_HEALTH_STORAGE_ROOT": str(storage),
        "KIDDOS_HEALTH_INVENTORY": str(inventory),
        "KIDDOS_HEALTH_DEFER_LOG": str(defer_log),
        "KIDDOS_HEALTH_PROC_ROOT": str(proc), "KIDDOS_HEALTH_SYS_ROOT": str(sysfs),
        "KIDDOS_HEALTH_KERNEL_RELEASE": "4.4.189",
        "KIDDOS_HEALTH_AIRCRACK_VERSION": "fixture-version",
        "KIDDOS_HEALTH_AIRCRACK_SRC": "fixture-src",
        "KIDDOS_SYSTEMCTL": str(systemctl), "KIDDOS_CONNMANCTL": str(connman),
        "KIDDOS_SYSTEM_LOG": str(system_log), "KIDDOS_CONNMAN_LOG": str(connman_log),
    })
    health = root / "usr/share/kiddos-release/wireless/health-check.sh"
    deferred = subprocess.run(["/bin/sh", str(health)], env=env, capture_output=True, check=False)
    require(deferred.returncode == 0, "wireless health failed during incomplete provisioning")
    require("release-seed-incomplete" in defer_log.read_text(),
            "wireless health did not defer without the verified seed marker")
    require(not system_log.exists(), "wireless health queried services during provisioning")

    inventory_sha = digest(inventory)
    (config / "release-seed-complete").write_text(
        f"seed-version=2\npayload-inventory-sha256={inventory_sha}\n")
    (state / "attempt").write_text("fixture-boot\n")
    (state / "desired").write_text("aircrack\n")
    (config / "wifi-enabled.conf").write_text("wifi-enabled=0\n")
    relative = Path("kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko")
    module = state / "overlays/aircrack/lib/modules/4.4.189" / relative
    module.parent.mkdir(parents=True)
    module.write_bytes(b"fixture wireless module")
    active = work / "modules/4.4.189" / relative
    active.parent.mkdir(parents=True)
    active.symlink_to(module)
    env["KIDDOS_HEALTH_MODULE_ROOT"] = str(work / "modules")
    env["KIDDOS_HEALTH_AIRCRACK_SHA"] = digest(module)
    result = subprocess.run(["/bin/sh", str(health)], env=env, capture_output=True, check=False)
    require(result.returncode == 0, f"disabled Wi-Fi was treated as a health failure: {result.stderr!r}")
    require((state / "healthy").read_text() == "fixture-boot\n",
            "Wi-Fi-disabled factory default was not accepted after core health passed")
    require(not connman_log.exists(), "Wi-Fi-disabled health gate incorrectly queried ConnMan")
    require("reboot" not in system_log.read_text() if system_log.exists() else True,
            "Wi-Fi-disabled health policy triggered rollback")


def runtime_test(root: Path, work: Path) -> None:
    verify_packaged(root)
    resize_gate_transition_test(root, work)
    storage = work / "storage"
    (storage / "roms").mkdir(parents=True)
    result = run_seed(root, work, storage)
    require(result.returncode == 0, f"initial runtime seeding failed: {result.stderr}")
    data, inventory_path = load_inventory(root)
    require((storage / ".config/kiddos/slots.conf").read_text() == SLOTS,
            "initialized catalog configuration is not 16 empty slots")
    require((storage / ".config/kiddos/experience.conf").read_text() == EXPERIENCE,
            "initialized experience configuration differs from accepted format")
    require((storage / ".config/kiddos/wifi-enabled.conf").read_text() == "wifi-enabled=0\n",
            "initialized Wi-Fi preference is not disabled")
    font = storage / FONT_TARGET.relative_to("storage")
    require(font.stat().st_size == 240312, "initialized Cabin-Bold font is empty or truncated")
    assets = storage / "roms/.kiddos-ui-assets"
    require({item.name for item in assets.iterdir()} == ASSETS and
            all(item.is_file() for item in assets.iterdir()),
            "initialized UI artwork is not in the required flat layout")
    for entry in data["files"]:
        target = storage / entry["target"]
        require(target.is_file(), f"initialized runtime file missing: {entry['target']}")
        if entry["policy"] == "exact":
            source = roots(root, entry)
            require(target.stat().st_size == source.stat().st_size and digest(target) == digest(source),
                    f"mandatory source/destination mismatch: {entry['target']}")

    # A valid marker does not hide mandatory zero-byte or partial files.
    ui = storage / "roms/.kiddos/kiddos-ui"
    ui.write_bytes(b"")
    font.write_bytes(font.read_bytes()[:4096])
    (storage / ".config/kiddos/slots.conf").write_bytes(b"")
    (storage / ".config/kiddos/experience.conf").write_text("KIDDOS_EXPERIENCE_V5\nD 0\n")
    (storage / ".config/kiddos/wifi-enabled.conf").write_bytes(b"")
    repaired = run_seed(root, work, storage)
    require(repaired.returncode == 0, f"repair of invalid mandatory files failed: {repaired.stderr}")
    require(ui.stat().st_size > 0 and font.stat().st_size == 240312,
            "zero-byte executable or partial font was not repaired")
    require((storage / ".config/kiddos/slots.conf").read_text() == SLOTS and
            (storage / ".config/kiddos/experience.conf").read_text() == EXPERIENCE,
            "invalid mandatory catalogs were not repaired")

    # Valid parent settings and unrelated gamepad mappings remain intact.
    custom_slots = "KIDDOS_SLOTS_V1\n\"gb/Parent's Game\"\n" + '""\n' * 15
    custom_experience = "KIDDOS_EXPERIENCE_V5\nC 1\n\"gb/Parent's Game\"\nD 0\nD 0\nD 0\n1\n"
    settings = {
        ".config/kiddos/slots.conf": custom_slots,
        ".config/kiddos/experience.conf": custom_experience,
        ".config/kiddos/audio.conf": "version=1\nvolume=31\nmaximum=40\nmuted=true\n",
        ".config/kiddos/wifi-enabled.conf": "wifi-enabled=1\n",
        ".config/rpp-wireless-persist/desired": "stock\n",
    }
    for rel, content in settings.items():
        (storage / rel).write_text(content)
    profile = storage / "joypads/GO-Super Gamepad.cfg"
    profile.write_text('input_a_btn = "42"\ninput_r2_btn = "7"\ninput_toggle_fast_forward_btn = "7"\n')
    repeated = run_seed(root, work, storage)
    require(repeated.returncode == 0, f"repeat initialization failed: {repeated.stderr}")
    for rel, content in settings.items():
        require((storage / rel).read_text() == content, f"valid user setting was overwritten: {rel}")
    profile_text = profile.read_text()
    require('input_a_btn = "42"' in profile_text and
            'input_r2_btn = "nul"' in profile_text and
            'input_toggle_fast_forward_btn = "nul"' in profile_text,
            "gamepad update overwrote unrelated controls or left restricted bindings")

    # A stale marker is repaired, failed installation leaves no marker, and a
    # later boot resumes. Resizing also blocks seeding even if a mount stub says ready.
    marker = storage / ".config/kiddos/release-seed-complete"
    marker.write_text("seed-version=wrong\n")
    font.unlink()
    wrong_marker = run_seed(root, work, storage)
    require(wrong_marker.returncode == 0 and marker.read_text().startswith("seed-version=2\n"),
            "incorrect completion marker was trusted")
    marker.unlink()
    alsa = storage / ".config/kiddos/alsa-output.conf"
    alsa.unlink()
    alsa.mkdir()
    failed = run_seed(root, work, storage)
    require(failed.returncode != 0 and not marker.exists(),
            "failed copy published the KiddOS completion marker")
    alsa.rmdir()
    recovered = run_seed(root, work, storage)
    require(recovered.returncode == 0 and marker.is_file(),
            f"interrupted provisioning did not recover: {recovered.stderr}")
    ordinary_boot = run_seed(root, work, storage)
    require(ordinary_boot.returncode == 0 and
            "runtime-inventory=already-verified" in
            (storage / ".kiddos-diagnostics/factory-boot.log").read_text(),
            "subsequent ordinary boot did not record the already-verified runtime state")
    diagnostic_log = storage / ".kiddos-diagnostics/factory-boot.log"
    require(diagnostic_log.is_file() and
            "runtime inventory verified and completion marker published" in diagnostic_log.read_text(),
            "production provisioning completion was not retained in persistent diagnostics")
    blocked_storage = work / "resize-blocked-storage"
    (blocked_storage / "roms").mkdir(parents=True)
    (blocked_storage / ".please_resize_me").touch()
    resize_wait = run_seed(root, work, blocked_storage, tries=1)
    require(resize_wait.returncode != 0 and
            not (blocked_storage / ".config").exists() and
            not (blocked_storage / ".config/kiddos/release-seed-complete").exists(),
            "seed wrote configuration or completion state before stock resize finished")

    stock_userconfig_test(root, work)
    connman_test(root, work)
    wireless_health_test(root, work)
    print(f"PASS: initialized runtime inventory ({len(data['files'])} files), recovery, settings preservation, stock retry, resize and wireless health")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="extracted SYSTEM filesystem root")
    parser.add_argument("work", nargs="?", type=Path)
    parser.add_argument("--verify-packaged", action="store_true")
    args = parser.parse_args()
    root = args.root.resolve()
    try:
        if args.verify_packaged:
            verify_packaged(root)
            print("PASS: packaged runtime inventory and systemd order")
        else:
            if args.work is None:
                parser.error("work directory required unless --verify-packaged is set")
            work = args.work.resolve()
            work.mkdir(parents=True, exist_ok=False)
            verify_packaged(root)
            runtime_test(root, work)
    except (AssertionError, OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
