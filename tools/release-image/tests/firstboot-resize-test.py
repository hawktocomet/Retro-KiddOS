#!/usr/bin/env python3
"""Host simulation for compact-card first-boot partition expansion."""

from __future__ import annotations

import importlib.util
from pathlib import Path
import tempfile
import types
import unittest


SCRIPT = Path(__file__).parents[1] / "system/kiddos-firstboot-resize.py"
SPEC = importlib.util.spec_from_file_location("kiddos_firstboot_resize", SCRIPT)
assert SPEC and SPEC.loader
RESIZE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RESIZE)


class ResizeSimulation:
    def __init__(self, root: Path, card_sectors: int, *, expanded: bool = False,
                 games: str = "absent"):
        self.root = root
        self.storage = root / "storage"
        self.storage.mkdir()
        (self.storage / RESIZE.MARKER).touch()
        (self.storage / RESIZE.STATE).write_text(RESIZE.STATE_CONTENT)
        self.devices = root / "dev"
        self.devices.mkdir()
        self.disk = self.devices / "mmcblk0"
        self.p1 = self.devices / "mmcblk0p1"
        self.p2 = self.devices / "mmcblk0p2"
        self.p3 = self.devices / "mmcblk0p3"
        for device in (self.disk, self.p1, self.p2):
            device.touch()
        self.sys = root / "sys/class/block"
        self.disk_sys = root / "sys/devices/block/mmcblk0"
        (self.disk_sys / "queue").mkdir(parents=True)
        self.sys.mkdir(parents=True)
        (self.sys / "mmcblk0").symlink_to(self.disk_sys)
        (self.disk_sys / "size").write_text(f"{card_sectors}\n")
        (self.disk_sys / "queue/logical_block_size").write_text("512\n")
        self.part1_sys = self._partition("mmcblk0p1", 1, RESIZE.P1_START,
                                         RESIZE.P1_SIZE)
        self.part2_sys = self._partition(
            "mmcblk0p2", 2, RESIZE.P2_START,
            RESIZE.EXPANDED_P2_SIZE if expanded else RESIZE.INITIAL_P2_SIZE,
        )
        self.part3_sys = None
        if games != "absent":
            self.part3_sys = self._partition(
                "mmcblk0p3", 3, RESIZE.P3_START,
                card_sectors - RESIZE.P3_START,
            )
        self.mounts = root / "mounts"
        self.mounts.write_text(f"{self.p2} {self.storage} ext4 rw 0 0\n")
        self.games_type = "exfat" if games == "valid" else "wrong" if games == "wrong" else ""
        self.commands: list[list[str]] = []
        self.mounted = True

    def _partition(self, name: str, number: int, start: int, size: int) -> Path:
        path = self.disk_sys / name
        path.mkdir(parents=True)
        (path / "partition").write_text(f"{number}\n")
        (path / "start").write_text(f"{start}\n")
        (path / "size").write_text(f"{size}\n")
        (self.sys / name).symlink_to(path)
        return path

    def run(self, args: list[str], *, check: bool = True):
        self.commands.append(args)
        name = args[0]
        if name == "blkid":
            device = Path(args[-1])
            if device == self.p2:
                output, code = (
                    "TYPE=ext4\nLABEL=STORAGE\n"
                    f"UUID={RESIZE.STORAGE_UUID}\n", 0,
                )
            elif device == self.p3 and self.part3_sys is not None:
                if self.games_type == "exfat":
                    output, code = "TYPE=exfat\nLABEL=GAMES\n", 0
                elif self.games_type == "wrong":
                    output, code = "TYPE=ext4\nLABEL=OTHER\n", 0
                else:
                    output, code = "", 2
            else:
                output, code = "", 2
            return types.SimpleNamespace(returncode=code, stdout=output)
        if name == "umount":
            self.mounted = False
        elif name == "mount":
            self.mounted = True
        elif name == "parted" and "resizepart" in args:
            (self.part2_sys / "size").write_text(
                f"{RESIZE.EXPANDED_P2_SIZE}\n"
            )
        elif name == "parted" and "mkpart" in args:
            self.part3_sys = self._partition(
                "mmcblk0p3", 3, RESIZE.P3_START,
                int((self.disk_sys / "size").read_text()) - RESIZE.P3_START,
            )
        elif name == "mkfs.exfat":
            if args[1:] != ["-n", "GAMES", "-s", "256", str(self.p3)]:
                raise AssertionError(f"first-boot formatter is not using stock firmware flags: {args}")
            self.games_type = "exfat"
        return types.SimpleNamespace(returncode=0, stdout="")

    def invoke(self, *, reboot: bool = False):
        return RESIZE.provision(
            storage=self.storage, sys_class=self.sys, mounts=self.mounts,
            devices=self.devices, run=self.run, request_reboot=reboot,
        )


class FirstBootResizeTests(unittest.TestCase):
    def test_expands_different_card_capacities_and_is_idempotent(self):
        for card_bytes in (8_000_000_000, 32_000_000_000, 64_000_000_000):
            with self.subTest(card_bytes=card_bytes), tempfile.TemporaryDirectory() as temporary:
                sim = ResizeSimulation(Path(temporary), card_bytes // RESIZE.SECTOR_BYTES)
                self.assertTrue(sim.invoke())
                self.assertEqual(
                    int((sim.part3_sys / "size").read_text()),
                    card_bytes // RESIZE.SECTOR_BYTES - RESIZE.P3_START,
                )
                self.assertEqual(
                    (int((sim.part2_sys / "start").read_text()),
                     int((sim.part2_sys / "size").read_text())),
                    (RESIZE.P2_START, RESIZE.EXPANDED_P2_SIZE),
                )
                self.assertFalse((sim.storage / RESIZE.MARKER).exists())
                self.assertFalse((sim.storage / RESIZE.STATE).exists())
                self.assertTrue(sim.mounted)
                commands = len(sim.commands)
                self.assertFalse(sim.invoke())
                self.assertEqual(len(sim.commands), commands)
                self.assertNotIn("mkfs.exfat", [command[0] for command in sim.commands[commands:]])

    def test_expands_storage_and_resumes_without_recreating_valid_games(self):
        with tempfile.TemporaryDirectory() as temporary:
            sectors = 32_000_000_000 // RESIZE.SECTOR_BYTES
            sim = ResizeSimulation(Path(temporary), sectors, expanded=True, games="valid")
            self.assertTrue(sim.invoke())
            commands = [command[0] for command in sim.commands]
            self.assertNotIn("mkfs.exfat", commands)
            self.assertNotIn("resizepart", sim.commands)

    def test_resumes_after_partition_creation_before_formatting(self):
        with tempfile.TemporaryDirectory() as temporary:
            sectors = 32_000_000_000 // RESIZE.SECTOR_BYTES
            sim = ResizeSimulation(Path(temporary), sectors, expanded=True, games="blank")
            self.assertTrue(sim.invoke())
            self.assertIn("mkfs.exfat", [command[0] for command in sim.commands])
            self.assertIn(["mkfs.exfat", "-n", "GAMES", "-s", "256", str(sim.p3)],
                          sim.commands)
            self.assertNotIn("mkpart", sim.commands)
            self.assertFalse((sim.storage / RESIZE.MARKER).exists())

    def test_rejects_small_card_before_unmount_or_mutation(self):
        with tempfile.TemporaryDirectory() as temporary:
            sim = ResizeSimulation(
                Path(temporary), RESIZE.P3_START + RESIZE.MIN_GAMES_SECTORS - 1
            )
            with self.assertRaisesRegex(RESIZE.ProvisioningError, "capacity"):
                sim.invoke()
            self.assertTrue(sim.mounted)
            self.assertTrue((sim.storage / RESIZE.MARKER).exists())
            self.assertFalse(any(command[0] == "parted" for command in sim.commands))
            self.assertFalse(any(command[0] == "umount" for command in sim.commands))

    def test_refuses_unknown_existing_games_without_formatting(self):
        with tempfile.TemporaryDirectory() as temporary:
            sectors = 32_000_000_000 // RESIZE.SECTOR_BYTES
            sim = ResizeSimulation(Path(temporary), sectors, games="wrong")
            with self.assertRaisesRegex(RESIZE.ProvisioningError, "not the KiddOS exFAT"):
                sim.invoke()
            self.assertFalse(any(command[0] == "mkfs.exfat" for command in sim.commands))
            self.assertTrue(sim.mounted)

    def test_requires_initialization_markers_and_storage_identity(self):
        with tempfile.TemporaryDirectory() as temporary:
            sectors = 32_000_000_000 // RESIZE.SECTOR_BYTES
            sim = ResizeSimulation(Path(temporary), sectors)
            (sim.storage / RESIZE.STATE).unlink()
            with self.assertRaisesRegex(RESIZE.ProvisioningError, "state is missing"):
                sim.invoke()
            self.assertFalse(any(command[0] == "umount" for command in sim.commands))

    def test_host_provisioned_boot_removes_resize_ordering_edges(self):
        service = (Path(__file__).parents[1] /
                   "system/kiddos-firstboot-resize.service").read_text()
        storage = (Path(__file__).parents[1] / "system/storage.mount").read_text()
        mount = (Path(__file__).parents[1] / "system/storage-roms.mount").read_text()
        target = (Path(__file__).parents[1] / "system/kiddos.target").read_text()
        self.assertIn("ConditionPathExists=/storage/.please_resize_me", service)
        self.assertIn("After=local-fs.target storage.mount systemd-udevd.service", service)
        self.assertIn("Before=storage-roms.mount kiddos.target", service)
        self.assertIn(f"What=/dev/disk/by-uuid/{RESIZE.STORAGE_UUID}", storage)
        self.assertIn("Where=/storage", storage)
        self.assertIn("After=storage.mount", mount)
        self.assertNotIn("After=local-fs.target", mount)
        self.assertIn("WantedBy=local-fs.target", mount)
        self.assertNotIn("kiddos-firstboot-resize", mount)
        self.assertNotIn("please_resize_me", mount)
        self.assertNotIn("kiddos-firstboot-resize", target)
        self.assertNotIn("please_resize_me", target)


if __name__ == "__main__":
    unittest.main(verbosity=2)
