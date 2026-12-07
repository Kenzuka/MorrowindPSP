#!/usr/bin/env python3
"""Host regression tests for PMS1 geometry and render flags."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from convert_nif import (FLAG_ADDITIVE, FLAG_CLAMP_S, FLAG_CLAMP_T, FLAG_FRONT_CLOCKWISE,
                         FLAG_TWO_SIDED, normalize_pms_flags, strip_triangles,
                         texture_and_flags, visible_nif_children)


class NifConversionTests(unittest.TestCase):
    def test_pms_v1_clamp_flag_migrates_both_axes(self) -> None:
        self.assertEqual(normalize_pms_flags(FLAG_CLAMP_S, 1),
                         FLAG_CLAMP_S | FLAG_CLAMP_T)
        self.assertEqual(normalize_pms_flags(FLAG_CLAMP_S, 2), FLAG_CLAMP_S)

    def test_texture_wrap_flags_preserve_each_nif_axis(self) -> None:
        class NoTextures:
            @staticmethod
            def get(_index):
                return None

        for clamp_mode, expected in ((0, FLAG_CLAMP_S | FLAG_CLAMP_T),
                                     (1, FLAG_CLAMP_S),
                                     (2, FLAG_CLAMP_T),
                                     (3, 0)):
            with self.subTest(clamp_mode=clamp_mode):
                _, flags, _ = texture_and_flags(NoTextures(), [{
                    "type": "NiTexturingProperty",
                    "textures": [{"source": 0, "clamp": clamp_mode}],
                }])
                self.assertEqual(flags & (FLAG_CLAMP_S | FLAG_CLAMP_T), expected)

    def test_texture_package_path_keeps_source_extension(self) -> None:
        class Textures:
            @staticmethod
            def get(_index):
                return {"file": "stone.tga"}

        texture, _flags, _alpha_ref = texture_and_flags(Textures(), [{
            "type": "NiTexturingProperty",
            "textures": [{"source": 0, "clamp": 3}],
        }])
        self.assertEqual(texture, "textures\\stone.tga.ptx")

    def test_triangle_strip_preserves_front_face_winding(self) -> None:
        # A four-vertex strip over a square must emit two triangles with the
        # same orientation so PSP back-face culling keeps both visible faces.
        self.assertEqual(strip_triangles([(0, 1, 2, 3)]),
                         [0, 1, 2, 2, 1, 3])

    def test_nif_switch_and_lod_nodes_select_reference_children(self) -> None:
        self.assertEqual(visible_nif_children({
            "type": "NiSwitchNode", "switch_index": 1, "children": [4, 8, 12],
        }), [8])
        self.assertEqual(visible_nif_children({
            "type": "NiSwitchNode", "switch_index": 7, "children": [4, 8, 12],
        }), [])
        self.assertEqual(visible_nif_children({
            "type": "NiLODNode", "children": [4, 8, 12],
        }), [4])

    def test_alpha_property_gl_one_destination_reaches_pms_flag(self) -> None:
        class NoTextures:
            @staticmethod
            def get(_index):
                return None

        # 0x0d is GL_SRC_ALPHA, GL_ONE; 0xed is the common
        # GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA mode.
        _, additive_flags, _ = texture_and_flags(
            NoTextures(), [{"type": "NiAlphaProperty", "flags": 0x00d}])
        _, normal_flags, _ = texture_and_flags(
            NoTextures(), [{"type": "NiAlphaProperty", "flags": 0x0ed}])
        self.assertTrue(additive_flags & FLAG_ADDITIVE)
        self.assertFalse(normal_flags & FLAG_ADDITIVE)

    def test_stencil_two_sided_property_reaches_pms_flag(self) -> None:
        class NoTextures:
            @staticmethod
            def get(_index):
                return None

        _, flags, _ = texture_and_flags(
            NoTextures(), [{"type": "NiStencilProperty", "draw_mode": 3}])
        self.assertTrue(flags & FLAG_TWO_SIDED)

        _, flags, _ = texture_and_flags(
            NoTextures(), [{"type": "NiStencilProperty", "draw_mode": 0}])
        self.assertFalse(flags & FLAG_TWO_SIDED)

    def test_stencil_clockwise_property_reaches_pms_flag(self) -> None:
        class NoTextures:
            @staticmethod
            def get(_index):
                return None

        _, flags, _ = texture_and_flags(
            NoTextures(), [{"type": "NiStencilProperty", "draw_mode": 2}])
        self.assertTrue(flags & FLAG_FRONT_CLOCKWISE)
        self.assertFalse(flags & FLAG_TWO_SIDED)

        _, flags, _ = texture_and_flags(
            NoTextures(), [{"type": "NiStencilProperty", "draw_mode": 1}])
        self.assertFalse(flags & FLAG_FRONT_CLOCKWISE)


if __name__ == "__main__":
    unittest.main()
