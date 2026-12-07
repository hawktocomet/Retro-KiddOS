#!/usr/bin/env python3
"""Exercise packaged first-boot diagnostics and startup ordering."""

from __future__ import annotations

import os
from pathlib import Path
import subprocess
import sys
import time


HELPER = Path("usr/libexec/kiddos-boot-diagnostics")
SYSTEMD = Path("usr/lib/systemd/system")


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def verify_packaged(root: Path) -> None:
    helper = root / HELPER
    require(helper.is_file() and os.access(helper, os.X_OK),
            "persistent boot diagnostics helper is missing or not executable")
    service = (root / SYSTEMD / "kiddos-boot-diagnostics.service").read_text()
    snapshot = (root / SYSTEMD / "kiddos-boot-diagnostics-snapshot.service").read_text()
    timer = (root / SYSTEMD / "kiddos-boot-diagnostics.timer").read_text()
    seed = (root / SYSTEMD / "kiddos-storage-seed.service").read_text()
    resize_gate = (root / SYSTEMD / "fs-resize.service.d/10-kiddos-firstboot-completion.conf").read_text()
    userconfig_dropin = (root / SYSTEMD / "userconfig.service.d/10-kiddos-firstboot-diagnostics.conf").read_text()
    hardware = (root / SYSTEMD / "kiddos-hardware.service").read_text()
    early = (root / SYSTEMD / "kiddos-early.service").read_text()
    wifi = (root / SYSTEMD / "kiddos-wifi-policy.service").read_text()
    launcher = (root / "usr/share/kiddos-release/payload/storage/.config/kiddos-early-start.sh").read_text()

    require("RequiresMountsFor=/storage" in service and
            "After=local-fs.target storage.mount" in service and
            "Before=sysinit.target" in service,
            "diagnostics are not mounted and started before sysinit completes")
    require("WantedBy=sysinit.target" in service,
            "first-boot diagnostics are not enabled automatically")
    require("OnBootSec=12s" in timer and "OnUnitActiveSec=20s" in timer,
            "systemd failure and pending-job sampling is not enabled")
    require("DefaultDependencies=no" in snapshot and
            "Requires=kiddos-boot-diagnostics.service" in snapshot and
            "After=local-fs.target kiddos-boot-diagnostics.service" in snapshot,
            "systemd snapshots can run before persistent logging is ready")
    require("Type=oneshot" in resize_gate and
            "ExecStartPre=-/usr/libexec/kiddos-boot-diagnostics event stock-resize phase=starting" in resize_gate,
            "stock resize transition is not explicitly retained in persistent diagnostics")
    require("After=fs-resize.service" in userconfig_dropin and
            "ExecStart=" in userconfig_dropin and
            "run stock-userconfig -- /usr/bin/userconfig-setup" in userconfig_dropin,
            "stock firstboot configuration output and status are not captured")
    require("After=local-fs.target storage.mount userconfig.service fs-resize.service" in seed,
            "runtime provisioning can race stock resize and reboot")
    require("kiddos-boot-diagnostics run hardware-service" in hardware and
            "ExecStartPre=-/usr/libexec/kiddos-boot-diagnostics" in hardware,
            "hardware process startup and output are not captured")
    require("kiddos-boot-diagnostics run early-launcher" in early and
            "ExecStartPost=-/usr/libexec/kiddos-boot-diagnostics" in early,
            "early-launcher execution and request status are not captured")
    require("prepare-early-log" in launcher and
            "kiddos-boot-diagnostics run kiddos-ui" in launcher,
            "factory early-launcher log is unbounded or UI output is not captured")
    require("ExecStartPre=-/usr/libexec/kiddos-boot-diagnostics" in wifi and
            "ExecStartPost=-/usr/libexec/kiddos-boot-diagnostics" in wifi and
            "run wifi-policy -- /usr/libexec/kiddos-wifi-policy" in wifi,
            "Wi-Fi policy execution status is not captured")
    for name in ("kiddos-storage-seed.service", "kiddos-hardware.service",
                 "kiddos-early.service", "kiddos-firstboot-identity.service",
                 "kiddos-wifi-policy.service", "rpp-wireless-health.service"):
        require("ConditionPathExists=!/run/kiddos-resize-in-progress" in
                (root / SYSTEMD / name).read_text(),
                f"{name} lacks the stock resize transition gate")

    service_link = root / SYSTEMD / "sysinit.target.wants/kiddos-boot-diagnostics.service"
    timer_link = root / SYSTEMD / "sysinit.target.wants/kiddos-boot-diagnostics.timer"
    require(service_link.is_symlink() and service_link.resolve() == root / SYSTEMD / "kiddos-boot-diagnostics.service",
            "first-boot diagnostic service is not enabled")
    require(timer_link.is_symlink() and timer_link.resolve() == root / SYSTEMD / "kiddos-boot-diagnostics.timer",
            "bounded systemd snapshot timer is not enabled")

    wireless = root / "usr/share/kiddos-release/wireless"
    for name in ("boot-guard.sh", "consume-overlay.sh", "health-check.sh", "clean-shutdown.sh"):
        require("kiddos-boot-diagnostics" in (wireless / name).read_text(),
                f"wireless transition events are not captured by {name}")
    seed_script = (root / "usr/libexec/kiddos-storage-seed.py").read_text()
    require("runtime inventory verified and completion marker published" in seed_script,
            "provisioning completion lacks an explicit diagnostic event")
    require("systemctl reboot" not in seed_script,
            "provisioning introduced a reboot path that can loop on ordinary boots")


def wireless_bootstrap_test(root: Path, work: Path) -> None:
    storage = work / "wireless-bootstrap-storage"
    (storage / ".cache/kernel-overlays").mkdir(parents=True)
    (storage / ".please_resize_me").touch()
    payload_state = root / "usr/share/kiddos-release/payload/rpp-wireless-persist"
    kernel_release = next((payload_state / "overlays/aircrack/lib/modules").iterdir()).name
    source_module = (payload_state / "overlays/aircrack/lib/modules" / kernel_release /
                     "kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko")
    source_hash = (payload_state / "aircrack.sha256").read_text().strip()
    script = root / "usr/share/kiddos-release/wireless/boot-guard.sh"
    bootstrap_log = work / "wireless-bootstrap-run.log"
    resize_gate = work / "run/kiddos-resize-in-progress"
    env = os.environ.copy()
    env.update({
        "KIDDOS_WIRELESS_STORAGE_ROOT": str(storage),
        "KIDDOS_WIRELESS_PAYLOAD_STATE": str(payload_state),
        "KIDDOS_WIRELESS_KERNEL_RELEASE": kernel_release,
        "KIDDOS_WIRELESS_BOOT_ID": "resize-boot",
        "KIDDOS_WIRELESS_BOOTSTRAP_LOG": str(bootstrap_log),
        "KIDDOS_WIRELESS_RESIZE_GATE": str(resize_gate),
        "KIDDOS_BOOT_DIAGNOSTICS": "/bin/true",
    })
    first = subprocess.run(["/bin/sh", str(script)], env=env, check=False)
    require(first.returncode == 0 and
            (storage / ".kiddos-wireless-bootstrap").read_text().strip() == "aircrack",
            "resize boot did not retain the next-boot wireless selection")
    require(not (storage / ".config").exists() and
            not (storage / ".config/rpp-wireless-persist").exists(),
            "wireless bootstrap created .config before stock resize")

    (storage / ".please_resize_me").unlink()
    env["KIDDOS_WIRELESS_BOOT_ID"] = "post-resize-boot"
    second = subprocess.run(["/bin/sh", str(script)], env=env, check=False)
    state = storage / ".config/rpp-wireless-persist"
    module = state / "overlays/aircrack/lib/modules" / kernel_release / \
        "kernel/drivers/net/wireless/rockchip_wlan/rtl8188eu/8188eu.ko"
    selector = storage / ".cache/kernel-overlays/rpp-wireless-persist.conf"
    require(second.returncode == 0 and
            (state / "desired").read_text().strip() == "aircrack" and
            (state / "attempt").read_text().strip() == "post-resize-boot" and
            module.is_file() and module.read_bytes() == source_module.read_bytes() and
            selector.read_text().strip() == str(state / "overlays/aircrack") and
            not (storage / ".kiddos-wireless-bootstrap").exists(),
            "post-resize boot did not arm and verify the intended wireless overlay")


def runtime_test(root: Path, work: Path) -> None:
    storage = work / "storage"
    log_dir = storage / ".kiddos-diagnostics"
    runtime = work / "run"
    storage.mkdir()
    runtime.mkdir()
    boot_id = work / "boot-id"
    boot_id.write_text("boot-test-1234\n")
    (storage / ".please_resize_me").touch()
    state = storage / ".config/rpp-wireless-persist"
    state.mkdir(parents=True)
    (state / "desired").write_text("aircrack\n")

    systemctl = work / "systemctl-fixture.py"
    stopped = work / "timer-stopped"
    systemctl.write_text("""#!/usr/bin/env python3
import os, pathlib, sys
args = sys.argv[1:]
if args[:1] == ["--failed"]:
    print("synthetic-failed.service loaded failed failed simulated")
elif args[:1] == ["list-jobs"]:
    print("41 start kiddos-storage-seed.service start running")
elif args[:1] == ["show"]:
    units = args
    is_hardware = "kiddos-hardware.service" in units
    is_early = "kiddos-early.service" in units
    print("ConditionResult=no" if is_early else "ConditionResult=yes")
    print("ActiveState=failed" if is_hardware else "ActiveState=active")
    print("SubState=failed" if is_hardware else "SubState=running")
    print("Result=exit-code" if is_hardware else "Result=success")
    print("NRestarts=1" if is_hardware else "NRestarts=0")
elif args[:2] == ["--no-block", "stop"]:
    pathlib.Path(os.environ["KIDDOS_DIAGNOSTICS_TEST_STOPPED"]).write_text("stopped\\n")
""", encoding="utf-8")
    systemctl.chmod(0o755)

    env = os.environ.copy()
    env.update({
        "KIDDOS_DIAGNOSTICS_STORAGE": str(storage),
        "KIDDOS_DIAGNOSTICS_DIR": str(log_dir),
        "KIDDOS_DIAGNOSTICS_RUNTIME_DIR": str(runtime),
        "KIDDOS_DIAGNOSTICS_BOOT_ID": str(boot_id),
        "KIDDOS_DIAGNOSTICS_REQUIRE_MOUNT": "0",
        "KIDDOS_DIAGNOSTICS_MAX_BYTES": "4096",
        "KIDDOS_SYSTEMCTL": str(systemctl),
        "KIDDOS_DIAGNOSTICS_TEST_STOPPED": str(stopped),
        "KIDDOS_DIAGNOSTICS_TEST_EARLY_LOG": str(storage / ".config/kiddos-boot.log"),
    })
    helper = root / HELPER

    started = subprocess.run([str(helper), "begin"], env=env, check=False)
    require(started.returncode == 0, "diagnostic service could not record the initial boot phase")
    (storage / ".please_resize_me").unlink()
    (storage / ".configured").write_text("stock-userconfig-v1\n")
    marker = storage / ".config/kiddos/release-seed-complete"
    marker.parent.mkdir(parents=True)
    marker.write_text("seed-version=2\npayload-inventory-sha256=synthetic\n")
    snapshot = subprocess.run([str(helper), "snapshot"], env=env, check=False)
    require(snapshot.returncode == 0, "systemd startup snapshot failed")
    early_log = "\n".join(path.read_text(encoding="utf-8") for path in log_dir.glob("factory-boot.log*"))
    require("boot=boot-test-1234" in early_log and "phase=awaiting-resize" in early_log,
            "boot identity or resize phase was not persisted")
    require("wireless-selection-armed:aircrack" in early_log,
            "wireless selection state was not persisted")
    require("synthetic-failed.service" in early_log and "kiddos-storage-seed.service" in early_log,
            "failed unit or pending systemd job was not persisted")
    require("ConditionResult=no" in early_log,
            "systemd condition-gate state was not persisted")
    require("runtime-inventory-complete" in early_log,
            "runtime provisioning completion phase was not captured")

    output = subprocess.run(
        [str(helper), "run", "kiddos-ui", "--", sys.executable, "-c",
         "import sys; print('password=do-not-retain'); print('synthetic UI startup failure', file=sys.stderr); sys.exit(17)"],
        env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False,
    )
    require(output.returncode == 17, "captured UI child process status was not preserved")
    process_log = "\n".join(path.read_text(encoding="utf-8") for path in log_dir.glob("factory-boot.log*"))
    require("synthetic UI startup failure" in process_log and "status=17" in process_log,
            "KiddOS startup output or process failure was not captured")
    require("do-not-retain" not in process_log and "password=[REDACTED]" in process_log,
            "diagnostics retained a credential-shaped value")

    early_child = work / "early-launcher-fixture.py"
    early_child.write_text("""#!/usr/bin/env python3
import os
with open(os.environ["KIDDOS_DIAGNOSTICS_TEST_EARLY_LOG"], "a", encoding="utf-8") as output:
    output.write("synthetic early launcher output\\n")
""", encoding="utf-8")
    early_result = subprocess.run(
        [str(helper), "run", "early-launcher", "--", sys.executable, str(early_child)],
        env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False,
    )
    early_diagnostics = "\n".join(path.read_text(encoding="utf-8") for path in log_dir.glob("factory-boot.log*"))
    require(early_result.returncode == 0 and
            "component=early-launcher process-output=synthetic early launcher output" in early_diagnostics,
            "early-launcher output was not retained in persistent diagnostics")

    for index in range(45):
        result = subprocess.run([str(helper), "event", f"rotation-test={index} " + ("x" * 280)],
                                env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
        require(result.returncode == 0, "diagnostic event append failed during rotation")

    files = sorted(log_dir.glob("factory-boot.log*"))
    require(1 <= len(files) <= 3, "diagnostic log rotation retained an unbounded file set")
    require(all(path.stat().st_size <= 4096 for path in files),
            "diagnostic log exceeded its configured per-file bound")
    require(sum(path.stat().st_size for path in files) <= 3 * 4096,
            "diagnostic log rotation exceeded its persistent storage bound")
    require(all((path.stat().st_mode & 0o777) == 0o600 for path in files),
            "persistent diagnostic log permissions are broader than owner-only")

    early_log = storage / ".config/kiddos-boot.log"
    early_log.parent.mkdir(parents=True, exist_ok=True)
    early_log.write_bytes(b"old-launcher-output\n" * 20000)
    prepared = subprocess.run([str(helper), "prepare-early-log", str(early_log)],
                              env=env, check=False)
    require(prepared.returncode == 0 and early_log.stat().st_size <= 128 * 1024 and
            (early_log.stat().st_mode & 0o777) == 0o600,
            "early-launcher text log did not retain its strict size bound")

    started_file = runtime / "kiddos-boot-diagnostics.started"
    started_file.write_text(f"{time.monotonic() - 36 * 60}\n")
    stopped_state = subprocess.run([str(helper), "snapshot"], env=env, check=False)
    require(stopped_state.returncode == 0 and stopped.exists(),
            "systemd diagnostic monitor did not stop after its bounded window")

    unmounted = work / "unmounted-storage"
    unmounted.mkdir()
    blocked_env = env | {
        "KIDDOS_DIAGNOSTICS_STORAGE": str(unmounted),
        "KIDDOS_DIAGNOSTICS_DIR": str(work / "must-not-write"),
        "KIDDOS_DIAGNOSTICS_REQUIRE_MOUNT": "1",
    }
    blocked = subprocess.run([str(helper), "event", "unmounted-write-test"],
                             env=blocked_env, check=False)
    require(blocked.returncode != 0 and not (work / "must-not-write").exists(),
            "diagnostics wrote through an unmounted STORAGE mount point")


def main() -> int:
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="extracted SYSTEM filesystem root")
    parser.add_argument("work", nargs="?", type=Path)
    parser.add_argument("--verify-packaged", action="store_true")
    args = parser.parse_args()
    root = args.root.resolve()
    try:
        verify_packaged(root)
        if args.verify_packaged:
            print("PASS: packaged persistent diagnostics and first-boot ordering")
        else:
            if args.work is None:
                parser.error("work directory required unless --verify-packaged is set")
            work = args.work.resolve()
            work.mkdir(parents=True, exist_ok=False)
            wireless_bootstrap_test(root, work)
            runtime_test(root, work)
            print("PASS: persistent bounded diagnostics, credential filtering and systemd failure capture")
    except (AssertionError, OSError, subprocess.SubprocessError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
