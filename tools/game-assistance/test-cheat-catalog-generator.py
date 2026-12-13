#!/usr/bin/env python3
"""Focused tests for exact No-Intro to Libretro cheat catalog joins."""

import importlib.util
from pathlib import Path
import unittest

GENERATOR_PATH = Path(__file__).with_name("generate-cheat-catalog.py")
SPEC = importlib.util.spec_from_file_location("kiddos_cheat_catalog_generator", GENERATOR_PATH)
assert SPEC is not None and SPEC.loader is not None
GENERATOR = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(GENERATOR)


def dat_record(title: str, filename: str, md5: str, size: int, sha1: str) -> str:
    return (
        f'game (\n\tname "{title}"\n\tregion "USA"\n'
        f'\trom ( name "{filename}" size {size} crc 00000000 '
        f'md5 {md5} sha1 {sha1} )\n)\n'
    )


class ExactCatalogJoinTests(unittest.TestCase):
    def test_exact_bubble_bobble_identity(self) -> None:
        text = dat_record(
            "Bubble Bobble (USA, Europe)",
            "Bubble Bobble (USA, Europe).gb",
            "11c49d405eef2174d9c14682204bb458",
            131072,
            "569881bea21cf5fd542ff3dfc40e1626c6748ceb",
        )
        entries = GENERATOR.parse_no_intro_dat(text, {".gb"})
        result = GENERATOR.exact_metadata_for_cht(
            "Bubble Bobble (USA, Europe)", GENERATOR.PLATFORMS[0], entries
        )
        self.assertIsNotNone(result)
        record = next(iter(result[0]))
        self.assertEqual(record[:3], (
            "11c49d405eef2174d9c14682204bb458", 131072,
            "569881bea21cf5fd542ff3dfc40e1626c6748ceb",
        ))

    def test_title_near_miss_does_not_match(self) -> None:
        entries = GENERATOR.parse_no_intro_dat(
            dat_record(
                "Bubble Bobble (USA, Europe)",
                "Bubble Bobble (USA, Europe).gb",
                "11c49d405eef2174d9c14682204bb458", 131072,
                "569881bea21cf5fd542ff3dfc40e1626c6748ceb",
            ),
            {".gb"},
        )
        self.assertIsNone(GENERATOR.exact_metadata_for_cht(
            "Bubble Bobble (USA)", GENERATOR.PLATFORMS[0], entries
        ))

    def test_ampersand_filename_escape_is_explicit_and_exact(self) -> None:
        title = "Game & Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible)"
        entries = GENERATOR.parse_no_intro_dat(
            dat_record(
                title, title + ".gbc",
                "f1bb0127347994b46258adbda0dc0b16", 1048576,
                "64ccb3b41715080a9aa13970678aa9047fc7a9fd",
            ),
            {".gbc"},
        )
        result = GENERATOR.exact_metadata_for_cht(
            "Game _ Watch Gallery 3 (USA, Europe) (SGB Enhanced) (GB Compatible)",
            GENERATOR.PLATFORMS[1], entries,
        )
        self.assertIsNotNone(result)
        self.assertIsNone(GENERATOR.exact_metadata_for_cht(
            "Game _ Watch Gallery 3 (USA) (SGB Enhanced) (GB Compatible)",
            GENERATOR.PLATFORMS[1], entries,
        ))

    def test_unsupported_extensions_and_revisions_are_rejected(self) -> None:
        text = dat_record(
            "Bubble Bobble (USA, Europe)",
            "Bubble Bobble (USA, Europe).zip",
            "11c49d405eef2174d9c14682204bb458", 131072,
            "569881bea21cf5fd542ff3dfc40e1626c6748ceb",
        )
        self.assertFalse(GENERATOR.parse_no_intro_dat(text, {".gb"}))

        first = dat_record(
            "Bubble Bobble (USA, Europe)", "Bubble Bobble (USA, Europe).gb",
            "11c49d405eef2174d9c14682204bb458", 131072,
            "569881bea21cf5fd542ff3dfc40e1626c6748ceb",
        )
        second = dat_record(
            "Bubble Bobble (USA, Europe)", "Bubble Bobble (USA, Europe) [Rev 1].gb",
            "11111111111111111111111111111111", 131072,
            "1111111111111111111111111111111111111111",
        )
        entries = GENERATOR.parse_no_intro_dat(first + second, {".gb"})
        self.assertIsNone(GENERATOR.exact_metadata_for_cht(
            "Bubble Bobble (USA, Europe)", GENERATOR.PLATFORMS[0], entries
        ))

    def test_only_verified_core_code_system_suffixes_are_accepted(self) -> None:
        gb = GENERATOR.PLATFORMS[0]
        self.assertEqual(
            GENERATOR.split_cheat_system_suffix(
                "Bubble Bobble (World) (Game Genie)", gb["code_suffixes"]
            ),
            ("Bubble Bobble (World)", "game genie"),
        )
        ngp = GENERATOR.PLATFORMS[6]
        self.assertIsNone(GENERATOR.split_cheat_system_suffix(
            "King of Fighters (World) (Game Genie)", ngp["code_suffixes"]
        ))
        self.assertEqual(
            GENERATOR.split_cheat_system_suffix(
                "Bubble Bobble (USA) (Rumbles)", gb["code_suffixes"]
            ),
            ("Bubble Bobble (USA) (Rumbles)", ""),
        )

    def test_catalog_families_exclude_fbneo_for_independent_review(self) -> None:
        ids = {item["id"] for item in GENERATOR.PLATFORMS}
        self.assertEqual(ids, {"gb", "gbc", "gba", "nes", "snes",
                              "genesis", "ngp", "ngpc"})

    def test_unknown_code_templates_are_not_usable_catalog_records(self) -> None:
        self.assertFalse(GENERATOR.parse_cht_has_usable_record(
            'cheats = 1\ncheat0_desc = "Energy modifier"\n'
            'cheat0_code = "0D81:??"\n'
        ))
        self.assertTrue(GENERATOR.parse_cht_has_usable_record(
            'cheats = 2\ncheat0_desc = "Energy modifier"\n'
            'cheat0_code = "0D81:??"\ncheat1_desc = "Infinite lives"\n'
            'cheat1_code = "0100FF"\n'
        ))


if __name__ == "__main__":
    unittest.main()
