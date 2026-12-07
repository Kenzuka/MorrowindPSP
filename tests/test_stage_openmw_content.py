#!/usr/bin/env python3
"""Synthetic checks for OpenMW content and HUD color staging."""

from __future__ import annotations

import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from stage_openmw_content import HUD_COLOR_FILE, stage_content  # noqa: E402


def tes3_master() -> bytes:
    header = struct.pack("<4sI", b"HEDR", 300) + bytes(300)
    return struct.pack("<4sIII", b"TES3", len(header), 0, 0) + header


class OpenMWContentStagingTests(unittest.TestCase):
    def test_stages_effective_hud_colors_from_config_chain(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            data = root / "Data Files"
            data.mkdir()
            (data / "Morrowind.esm").write_bytes(tes3_master())
            config = root / "openmw.cfg"
            config.write_text(
                f'data="{data.as_posix()}"\n'
                "content=Morrowind.esm\n"
                "fallback=FontColor_color_health,12,34,56\n"
                "fallback=FontColor_color_magic,78,90,123\n"
                "fallback=FontColor_color_fatigue,4,5,6\n",
                encoding="utf-8",
            )
            output = root / "psp-data"

            manifest = stage_content(config, output)

            expected = (b"HCF1" + bytes((12, 34, 56, 78, 90, 123, 4, 5, 6)))
            self.assertEqual(HUD_COLOR_FILE.unpack(
                (output / "hud-colors.bin").read_bytes()),
                (b"HCF1", 12, 34, 56, 78, 90, 123, 4, 5, 6))
            self.assertEqual((output / "hud-colors.bin").read_bytes(), expected)
            self.assertEqual(manifest["hud_colors"], {
                "FontColor_color_health": [12, 34, 56],
                "FontColor_color_magic": [78, 90, 123],
                "FontColor_color_fatigue": [4, 5, 6],
            })
            staged_manifest = json.loads(
                (output / "openmw-content.json").read_text(encoding="utf-8"))
            self.assertEqual(staged_manifest["hud_color_file"], "hud-colors.bin")


if __name__ == "__main__":
    unittest.main()
