#!/usr/bin/env python3
"""Host regression tests for the Morrowind font and UI staging converter.

The fixtures are synthetic: a font header, one slot record, and an atlas built in
memory. No original game bytes are stored in the repository.
"""

from __future__ import annotations

import struct
import sys
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

import convert_ui  # noqa: E402


def make_font(slots: dict[int, tuple[float, float, float, float, float, float]],
              atlas_side: int = 64) -> tuple[bytes, bytes]:
    """Font metrics with glyph boxes in fractions of the atlas, and an alpha atlas."""
    fnt = bytearray(struct.pack("<fii", 16.0, 1, 1) + b"synthetic".ljust(284, b"\0"))
    glyphs = [bytes(56)] * convert_ui.FNT_GLYPH_COUNT
    for slot, (tlx, tly, brx, bry, advance_extra, ascent) in slots.items():
        width = 8.0
        values = (0.0, tlx, tly, brx, tly, tlx, bry, brx, bry, width, bry - tly,
                  0.0, advance_extra, ascent)
        glyphs[slot] = struct.pack("<14f", *values)
    for slot in range(convert_ui.FNT_GLYPH_COUNT):
        fnt += glyphs[slot]
    tex = bytearray(struct.pack("<ii", atlas_side, atlas_side))
    alpha = bytearray(atlas_side * atlas_side * 4)
    for slot, (tlx, tly, brx, bry, _extra, _ascent) in slots.items():
        x0, y0 = int(tlx * atlas_side), int(tly * atlas_side)
        x1, y1 = int(brx * atlas_side), int(bry * atlas_side)
        for y in range(y0, y1):
            for x in range(x0, x1):
                alpha[(y * atlas_side + x) * 4 + 3] = 255
    tex += alpha
    return bytes(fnt), bytes(tex)


class FontParseTests(unittest.TestCase):
    def test_ui_frames_keep_full_source_resolution(self) -> None:
        self.assertEqual(convert_ui.texture_max_side("menu_thin_border_top"), 512)
        self.assertEqual(convert_ui.texture_max_side("menu_button_frame_left"), 512)
        self.assertEqual(convert_ui.texture_max_side("menu_morrowind"), 512)
        self.assertEqual(convert_ui.texture_max_side("target"), 256)

    def test_glyph_rectangle_advance_and_baseline(self) -> None:
        # Slot 65 ('A') occupies 16..32 by 32..48 in a 64-pixel atlas.
        fnt, tex = make_font({65: (0.25, 0.5, 0.5, 0.75, 1.0, 4.0)})
        atlas, records, line = convert_ui.parse_font(fnt, tex)
        self.assertEqual(atlas.size, (256, 256))
        glyph = records[65]
        self.assertTrue(glyph["present"])
        self.assertEqual((glyph["x"], glyph["y"], glyph["w"], glyph["h"]), (16, 32, 16, 16))
        self.assertEqual(glyph["advance"], 9.0)
        self.assertEqual(glyph["baseline"], 12.0)
        self.assertEqual(line, 16.0)
        self.assertEqual(atlas.getpixel((16, 32)), 255)
        self.assertEqual(atlas.getpixel((0, 0)), 0)

    def test_space_keeps_its_advance_without_ink(self) -> None:
        fnt, tex = make_font({0x20: (0.0, 0.0, 0.0, 0.0, 5.0, 0.0)})
        _, records, _ = convert_ui.parse_font(fnt, tex)
        space = records[0x20]
        self.assertTrue(space["present"])
        self.assertEqual((space["w"], space["h"]), (0, 0))
        self.assertEqual(space["advance"], 13.0)  # fixture width 8 plus right kerning 5
    def test_unused_slots_are_absent(self) -> None:
        fnt, tex = make_font({65: (0.25, 0.5, 0.5, 0.75, 1.0, 4.0)})
        _, records, _ = convert_ui.parse_font(fnt, tex)
        self.assertFalse(records[66]["present"])

    def test_rejects_short_or_foreign_files(self) -> None:
        fnt, tex = make_font({65: (0.25, 0.5, 0.5, 0.75, 1.0, 4.0)})
        with self.assertRaises(convert_ui.UiAssetError):
            convert_ui.parse_font(fnt[:100], tex)
        bad = bytearray(fnt)
        struct.pack_into("<i", bad, 4, 2)
        with self.assertRaises(convert_ui.UiAssetError):
            convert_ui.parse_font(bytes(bad), tex)


class CharMapTests(unittest.TestCase):
    def test_cp1252_bytes_map_to_their_slots_only_when_the_font_draws_them(self) -> None:
        fnt, tex = make_font({65: (0.25, 0.5, 0.5, 0.75, 1.0, 4.0),
                              0x20: (0.0, 0.0, 0.125, 0.125, 1.0, 4.0)})
        _, records, _ = convert_ui.parse_font(fnt, tex)
        char_map = convert_ui.build_char_map(records)
        self.assertEqual(len(char_map), 256)
        self.assertEqual(char_map[ord("A")], 65)
        self.assertEqual(char_map[ord(" ")], 0x20)
        self.assertEqual(char_map[ord("B")], convert_ui.UNMAPPED_SLOT)
        # 0x80 (euro sign in CP1252) is code page 437's C-cedilla slot, not a match.
        self.assertEqual(char_map[0x80], convert_ui.UNMAPPED_SLOT)


class UifPackingTests(unittest.TestCase):
    def test_header_records_and_map_have_the_documented_size(self) -> None:
        fnt, tex = make_font({65: (0.25, 0.5, 0.5, 0.75, 1.0, 4.0)})
        atlas, records, line = convert_ui.parse_font(fnt, tex)
        char_map = convert_ui.build_char_map(records)
        data = convert_ui.pack_uif(atlas.width, atlas.height, line, records, char_map)
        header_size = convert_ui.UIF_HEADER.size
        self.assertEqual(data[:4], b"UIF1")
        self.assertEqual(header_size + 256 * convert_ui.UIF_GLYPH.size + 256, len(data))
        magic, version, width, height, glyphs, reserved, line_height = \
            convert_ui.UIF_HEADER.unpack_from(data, 0)
        self.assertEqual((magic, version, width, height, glyphs, reserved, line_height),
                         (b"UIF1", 1, 256, 256, 256, 0, 16.0))
        x, y, w, h, advance, bearing, baseline = convert_ui.UIF_GLYPH.unpack_from(
            data, header_size + 65 * convert_ui.UIF_GLYPH.size)
        self.assertEqual((x, y, w, h, advance, bearing, baseline), (16, 32, 16, 16, 9.0, 0.0, 12.0))
        self.assertEqual(data[-256 + ord("A")], 65)


class StageUiTests(unittest.TestCase):
    def test_copies_uif_and_ptx_and_refuses_an_incomplete_directory(self) -> None:
        import stage_psp_cells
        import tempfile
        with tempfile.TemporaryDirectory() as root:
            root_path = Path(root)
            source = root_path / "ui"
            source.mkdir()
            (source / "font.uif").write_bytes(b"UIF1")
            (source / "font.ptx").write_bytes(b"PTX1")
            (source / "menu_bar_gray.ptx").write_bytes(b"PTX1")
            (source / "menu_thin_border_top.ptx").write_bytes(b"PTX1")
            (source / "target.ptx").write_bytes(b"PTX1")
            (source / "manifest.json").write_text("{}")
            output = root_path / "data"
            copied = stage_psp_cells.stage_ui(source, output)
            self.assertEqual(copied, ["font.ptx", "font.uif", "menu_bar_gray.ptx",
                                      "menu_thin_border_top.ptx", "target.ptx"])
            self.assertFalse((output / "ui" / "manifest.json").exists())
            (source / "font.uif").unlink()
            with self.assertRaises(OSError):
                stage_psp_cells.stage_ui(source, root_path / "other")


class UiTextureSourcesTests(unittest.TestCase):
    def test_includes_openmw_hud_and_title_assets(self) -> None:
        names = set(convert_ui.texture_sources())
        self.assertIn(r"textures\menu_bar_gray.dds", names)
        self.assertIn(r"textures\target.dds", names)
        for button in ("return", "newgame", "savegame", "loadgame", "options",
                       "credits", "exitgame"):
            self.assertIn(fr"textures\menu_{button}.dds", names)
            self.assertIn(fr"textures\menu_{button}_over.dds", names)
        for stat in ("health", "magicka", "fatigue"):
            self.assertIn(fr"icons\k\{stat}.dds", names)


class SlotCharTests(unittest.TestCase):
    def test_slot_meaning_follows_code_page_437(self) -> None:
        self.assertEqual(convert_ui.slot_char(0x41), "A")
        self.assertEqual(convert_ui.slot_char(0x80), "\u00c7")


if __name__ == "__main__":
    unittest.main()
