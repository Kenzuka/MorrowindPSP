#!/usr/bin/env python3
"""Checks OpenMW config-chain precedence used by PSP staging."""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from openmw_config import inspect_openmw_config  # noqa: E402


class OpenMWConfigTests(unittest.TestCase):
    def test_composing_fallbacks_follow_source_priority(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            global_config = root / "global"
            global_config.mkdir()
            (global_config / "openmw.cfg").write_text(
                "fallback=FontColor_color_health,10,20,30\n"
                "fallback=FontColor_color_magic,1,2,3\n",
                encoding="utf-8",
            )
            (root / "openmw.cfg").write_text(
                'config="global"\n'
                "fallback=FontColor_color_health,40,50,60\n"
                "fallback=FontColor_color_health,70,80,90\n",
                encoding="utf-8",
            )

            result = inspect_openmw_config(root / "openmw.cfg")

            self.assertEqual(result["fallbacks"], {
                "FontColor_color_health": "70,80,90",
                "FontColor_color_magic": "1,2,3",
            })

    def test_replace_fallback_discards_lower_priority_values(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            global_config = root / "global"
            global_config.mkdir()
            (global_config / "openmw.cfg").write_text(
                "fallback=FontColor_color_magic,1,2,3\n",
                encoding="utf-8",
            )
            (root / "openmw.cfg").write_text(
                'config="global"\n'
                "replace=fallback\n"
                "fallback=FontColor_color_health,70,80,90\n",
                encoding="utf-8",
            )

            result = inspect_openmw_config(root / "openmw.cfg")

            self.assertEqual(result["fallbacks"], {
                "FontColor_color_health": "70,80,90",
            })


if __name__ == "__main__":
    unittest.main()
