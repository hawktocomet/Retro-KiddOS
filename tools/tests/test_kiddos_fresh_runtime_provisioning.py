"""Fresh cards use immutable SYSTEM runtime files without factory duplicates."""

import importlib.util
import pathlib
import tempfile
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[2]
BUILDER_PATH = ROOT / "tools/release-image/build-owned-boot.py"
SPEC = importlib.util.spec_from_file_location("kiddos_build_owned_boot", BUILDER_PATH)
BUILDER = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(BUILDER)


class FreshRuntimeProvisioningTests(unittest.TestCase):
    def test_factory_runtime_is_only_provisioned_in_system(self):
        with tempfile.TemporaryDirectory() as temporary:
            workspace = pathlib.Path(temporary)
            system = workspace / "system"
            storage = workspace / "storage"
            games = workspace / "games"
            branding = workspace / "branding"

            font = system / "usr/config/emulationstation/themes/rp-pocket/art/fonts/Cabin-Bold.ttf"
            font.parent.mkdir(parents=True)
            font.write_bytes(b"f" * 240312)
            core = system / "usr/lib/libretro/gambatte_libretro.so"
            core.parent.mkdir(parents=True)
            core.write_bytes(b"factory core")
            overlay = workspace / "libkiddos-system-overlay.so"
            overlay.write_bytes(b"factory game-control overlay")
            joypads = system / "etc/retroarch-joypad-autoconfig"
            joypads.mkdir(parents=True)
            for name in ("GO-Super Gamepad.cfg", "GO-Super Gamepad_SDL.cfg"):
                (joypads / name).write_text("fixture\n", encoding="ascii")
            shadow = system / "usr/cache/shadow"
            shadow.parent.mkdir(parents=True)
            shadow.write_bytes(b"protected default")

            ui = workspace / "kiddos-ui"
            ui.write_bytes(b"factory ui")
            hardware = workspace / "retropixel-server"
            hardware.write_bytes(b"factory hardware")
            BUILDER.UI = ui
            BUILDER.HARDWARE = hardware
            BUILDER.GAME_OVERLAY = overlay
            BUILDER.EXPECTED["game_overlay"] = BUILDER.sha256(overlay)

            branding.mkdir()
            for name in ("kiddos-boot-logo-720.png", "kiddos-boot-logo-640x480.png"):
                (branding / name).write_bytes(b"branding fixture")

            BUILDER.create_games_tree(system, storage, games, branding)

            self.assertTrue((system / "usr/bin/kiddos-ui").is_file())
            self.assertTrue((system / "usr/libexec/kiddos/retropixel-server").is_file())
            self.assertEqual(
                (system / "usr/lib/kiddos/libkiddos-system-overlay.so").read_bytes(),
                b"factory game-control overlay")
            self.assertTrue(core.is_file())
            self.assertTrue((system / "usr/share/kiddos/ui-assets/games.png").is_file())
            self.assertTrue((games / ".kiddos").is_dir())
            self.assertEqual(list((games / ".kiddos").iterdir()), [])
            self.assertFalse((games / ".kiddos/experimental-game-system-overlay").exists())
            self.assertFalse((games / ".kiddos-ui-assets").exists())
            self.assertEqual(list((storage / "cores").iterdir()), [])


if __name__ == "__main__":
    unittest.main()
