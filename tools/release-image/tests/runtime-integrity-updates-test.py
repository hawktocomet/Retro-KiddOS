#!/usr/bin/env python3
"""Regression tests for persistent, transactional KiddOS runtime updates."""

import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


ROOT = Path(__file__).resolve().parents[3]
INTEGRITY = ROOT / "tools/release-image/system/kiddos-runtime-integrity.py"


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def write(path: Path, data: bytes, mode: int) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    path.chmod(mode)


def record(path: str, data: bytes, mode: int) -> dict:
    return {"path": path, "sha256": digest(data), "size": len(data), "mode": mode}


def run(script_args: list[str], env: dict[str, str], expect: int = 0) -> str:
    result = subprocess.run(
        [sys.executable, str(INTEGRITY), *script_args],
        env=env, text=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        check=False,
    )
    if result.returncode != expect:
        raise AssertionError(
            f"command {script_args!r} returned {result.returncode}, expected {expect}\n"
            f"stdout:\n{result.stdout}\nstderr:\n{result.stderr}"
        )
    return result.stdout + result.stderr


def stage_generation(update_root: Path, generation: str,
                     files: dict[str, tuple[bytes, int]]) -> list[dict]:
    generation_root = update_root / generation
    entries = []
    for relative, (data, mode) in files.items():
        write(generation_root / relative, data, mode)
        entries.append(record(relative, data, mode))
    return entries


def candidate(active: Path, generation: str, entries: list[dict]) -> Path:
    path = active.with_name(f"{active.name}.new-{generation}")
    path.write_text(json.dumps({
        "version": 1, "generation": generation, "files": entries
    }, sort_keys=True) + "\n", encoding="utf-8")
    path.chmod(0o600)
    return path


def active_generation(active: Path) -> str:
    return json.loads(active.read_text(encoding="utf-8"))["generation"]


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="kiddos-runtime-updates-") as temporary:
        root = Path(temporary)
        live = root / "live"
        package = root / "factory-package"
        update_root = live / ".kiddos-runtime-updates"
        active = root / "storage/.config/kiddos/runtime-overrides.json"
        manifest = root / "factory-package/runtime-inventory.json"

        factory_files = {
            ".kiddos/kiddos-ui": (b"factory-ui-v3", 0o755),
            ".kiddos-ui-assets/kiddos-home-badge.png": (b"factory-badge", 0o644),
            ".kiddos-ui-assets/platform-icons.png": (b"factory-platform-icons", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-gb.png": (b"factory-gb-bezel", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-arcade-horizontal.png": (
                b"factory-arcade-horizontal-bezel", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-arcade-vertical.png": (
                b"factory-arcade-vertical-bezel", 0o644),
            ".kiddos/retropixel-server": (b"factory-hardware", 0o755),
        }
        factory_entries = []
        for relative, (data, mode) in factory_files.items():
            write(package / relative, data, mode)
            write(live / relative, data, mode)
            factory_entries.append(record(relative, data, mode))
        manifest.parent.mkdir(parents=True, exist_ok=True)
        manifest.write_text(json.dumps({
            "version": 1, "files": factory_entries
        }, sort_keys=True), encoding="utf-8")
        active.parent.mkdir(parents=True)
        active.parent.chmod(0o700)

        env = os.environ.copy()
        env.update({
            "KIDDOS_RUNTIME_ROOT": str(live),
            "KIDDOS_RUNTIME_PACKAGE": str(package),
            "KIDDOS_RUNTIME_MANIFEST": str(manifest),
            "KIDDOS_RUNTIME_UPDATE_ROOT": str(update_root),
            "KIDDOS_RUNTIME_UPDATE_MANIFEST": str(active),
            "KIDDOS_BOOT_DIAGNOSTICS": "/bin/true",
        })

        assert run(["--features"], env).strip() == "authorized-runtime-updates-v1"

        output = run([], env)
        assert "factory runtime files; authorized updates 0; recovered 0" in output
        assert "fast-verified" in run([], env)
        unchanged_length_tamper = live / ".kiddos/retropixel-server"
        pristine = unchanged_length_tamper.read_bytes()
        unchanged_length_tamper.write_bytes(b"X" + pristine[1:])
        output = run([], env)
        assert "recovered 1" in output
        assert unchanged_length_tamper.read_bytes() == pristine
        damaged_factory_file = live / ".kiddos/retropixel-server"
        damaged_factory_file.write_bytes(b"corrupted factory file")
        run([], env)
        assert damaged_factory_file.read_bytes() == b"factory-hardware"

        generation_one_files = {
            ".kiddos/kiddos-ui": (b"authorized-ui-v1", 0o755),
            ".kiddos-ui-assets/kiddos-home-badge.png": (b"authorized-badge-v1", 0o644),
            ".kiddos-ui-assets/platform-icons.png": (b"authorized-platform-icons-v1", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-gb.png": (b"authorized-gb-bezel-v1", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-arcade-horizontal.png": (
                b"authorized-arcade-horizontal-v1", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-arcade-vertical.png": (
                b"authorized-arcade-vertical-v1", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-gb-pink.png": (
                b"authorized-gb-pink-theme-v1", 0o644),
        }
        generation_one_entries = stage_generation(
            update_root, "dev-one", generation_one_files
        )
        candidate_one = candidate(active, "dev-one", generation_one_entries)

        # An incomplete staged generation is not active and cannot perturb boot.
        stage_generation(update_root, "dev-interrupted", {
            ".kiddos/kiddos-ui": (b"partial-ui", 0o755)
        })
        output = run([], env)
        assert "authorized updates 0" in output
        assert (live / ".kiddos/kiddos-ui").read_bytes() == b"factory-ui-v3"

        activation = run(["--activate-update", str(candidate_one)], env)
        assert "ACTIVE_UPDATE_BACKUP=ABSENT" in activation
        assert active_generation(active) == "dev-one"
        run([], env)
        for relative, (expected, _) in generation_one_files.items():
            assert (live / relative).read_bytes() == expected

        active.parent.chmod(0o755)
        output = run([], env)
        assert "authorized update directory permissions are too broad" in output
        assert (live / ".kiddos/kiddos-ui").read_bytes() == b"factory-ui-v3"
        active.parent.chmod(0o700)
        run([], env)
        assert (live / ".kiddos/kiddos-ui").read_bytes() == b"authorized-ui-v1"
        assert (live / ".kiddos-ui-assets/kiddos-bezel-gb-pink.png").read_bytes() == \
            b"authorized-gb-pink-theme-v1"

        # Corrupted live copies recover atomically from their verified generation.
        for relative in generation_one_files:
            (live / relative).write_bytes(b"corrupted live file")
        output = run([], env)
        assert "authorized updates 7; recovered 7" in output
        for relative, (expected, _) in generation_one_files.items():
            assert (live / relative).read_bytes() == expected

        # A partial generation cannot replace the active manifest.
        incomplete_entries = [record(
            ".kiddos/kiddos-ui", b"partial-ui", 0o755
        ), record(
            ".kiddos-ui-assets/kiddos-home-badge.png", b"missing-badge", 0o644
        )]
        incomplete = candidate(active, "dev-interrupted", incomplete_entries)
        run(["--activate-update", str(incomplete)], env, expect=1)
        assert active_generation(active) == "dev-one"

        # A deployment interrupted after creating a partial next generation,
        # but before manifest promotion, leaves the prior complete generation
        # selected and boot-repairable.
        stage_generation(update_root, "dev-interrupted-two", {
            ".kiddos/kiddos-ui": (b"partial-ui-v2", 0o755)
        })
        (live / ".kiddos/kiddos-ui").write_bytes(b"interrupted live write")
        output = run([], env)
        assert "authorized updates 7; recovered 1" in output
        assert (live / ".kiddos/kiddos-ui").read_bytes() == b"authorized-ui-v1"

        # Unapproved runtime targets are rejected before the active pointer changes.
        unauthorized = stage_generation(update_root, "bad-target", {
            ".kiddos/retropixel-server": (b"not-authorized", 0o755)
        })
        bad_candidate = candidate(active, "bad-target", unauthorized)
        run(["--activate-update", str(bad_candidate)], env, expect=1)
        assert active_generation(active) == "dev-one"

        # A complete replacement keeps the previous manifest for rollback.
        generation_two_files = {
            ".kiddos/kiddos-ui": (b"authorized-ui-v2", 0o755),
            ".kiddos-ui-assets/kiddos-home-badge.png": (b"authorized-badge-v2", 0o644),
            ".kiddos-ui-assets/platform-icons.png": (b"authorized-platform-icons-v2", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-gb.png": (b"authorized-gb-bezel-v2", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-arcade-horizontal.png": (
                b"authorized-arcade-horizontal-v2", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-arcade-vertical.png": (
                b"authorized-arcade-vertical-v2", 0o644),
            ".kiddos-ui-assets/kiddos-bezel-gb-pink.png": (
                b"authorized-gb-pink-theme-v2", 0o644),
        }
        generation_two_entries = stage_generation(
            update_root, "dev-two", generation_two_files
        )
        candidate_two = candidate(active, "dev-two", generation_two_entries)
        activation = run(["--activate-update", str(candidate_two)], env)
        backup_line = next(line for line in activation.splitlines()
                           if line.startswith("ACTIVE_UPDATE_BACKUP="))
        rollback_manifest = backup_line.split("=", 1)[1]
        assert rollback_manifest != "ABSENT"
        assert active_generation(active) == "dev-two"
        run([], env)
        assert (live / ".kiddos/kiddos-ui").read_bytes() == b"authorized-ui-v2"

        run(["--rollback-update", rollback_manifest], env)
        assert active_generation(active) == "dev-one"
        run([], env)
        for relative, (expected, _) in generation_one_files.items():
            assert (live / relative).read_bytes() == expected
        assert (live / ".kiddos-ui-assets/kiddos-bezel-gb-pink.png").read_bytes() == \
            b"authorized-gb-pink-theme-v1"

        # The immutable update policy intentionally accepts flat UI assets,
        # while rejecting theme-organized nested destinations.
        nested_entries = stage_generation(update_root, "dev-nested", {
            ".kiddos-ui-assets/themes/Pink/gb.png":
                (b"nested-theme-bezel", 0o644)
        })
        nested_candidate = candidate(active, "dev-nested", nested_entries)
        nested_error = run(["--validate-update", str(nested_candidate)],
                           env, expect=1)
        assert "runtime path is not updateable" in nested_error

        # Returning to the immutable baseline is also a supported rollback.
        run(["--rollback-update", "ABSENT"], env)
        assert not active.exists()
        run([], env)
        assert (live / ".kiddos/kiddos-ui").read_bytes() == b"factory-ui-v3"
        assert (live / ".kiddos-ui-assets/kiddos-home-badge.png").read_bytes() == b"factory-badge"
        assert (live / ".kiddos-ui-assets/platform-icons.png").read_bytes() == b"factory-platform-icons"
        assert (live / ".kiddos-ui-assets/kiddos-bezel-gb.png").read_bytes() == b"factory-gb-bezel"
        assert (live / ".kiddos-ui-assets/kiddos-bezel-arcade-horizontal.png").read_bytes() == b"factory-arcade-horizontal-bezel"
        assert (live / ".kiddos-ui-assets/kiddos-bezel-arcade-vertical.png").read_bytes() == b"factory-arcade-vertical-bezel"

        # Re-select the known good v1 update before testing corrupt payload
        # fallback; this models the transaction's fail-safe state.
        active.write_bytes(candidate_one.read_bytes())
        active.chmod(0o600)

        # Corrupt update payload disables the whole override generation and
        # restores the immutable factory executable and badge.
        update_bezel = update_root / "dev-one/.kiddos-ui-assets/kiddos-bezel-gb.png"
        update_bezel.write_bytes(b"corrupted update package")
        (live / ".kiddos/kiddos-ui").write_bytes(b"untrusted live ui")
        (live / ".kiddos-ui-assets/kiddos-home-badge.png").write_bytes(
            b"untrusted live badge"
        )
        output = run([], env)
        assert "ignoring invalid authorized runtime update" in output
        assert (live / ".kiddos/kiddos-ui").read_bytes() == b"factory-ui-v3"
        assert (live / ".kiddos-ui-assets/kiddos-home-badge.png").read_bytes() == b"factory-badge"

        # A corrupt active manifest also fails closed to the immutable baseline.
        active.write_text("{invalid", encoding="utf-8")
        active.chmod(0o600)
        (live / ".kiddos/kiddos-ui").write_bytes(b"corrupt live ui")
        run([], env)
        assert (live / ".kiddos/kiddos-ui").read_bytes() == b"factory-ui-v3"

    print("PASS: authorized UI and bezel generations, corrupt files, incomplete staging, invalid payloads and rollback")


if __name__ == "__main__":
    main()
