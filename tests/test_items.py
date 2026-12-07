#!/usr/bin/env python3
"""Synthetic ESM check for the weighted ITM1 package."""

from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from build_items import build


def subrecord(tag: bytes, value: bytes) -> bytes:
    return struct.pack("<4sI", tag, len(value)) + value


def record(tag: bytes, *fields: bytes) -> bytes:
    body = b"".join(fields)
    return struct.pack("<4sIII", tag, len(body), 0, 0) + body


class ItemCatalogTests(unittest.TestCase):
    def test_converter_packages_item_weight(self) -> None:
        misc_data = struct.pack("<fii", 2.75, 12, 0)
        source = (record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
                  + record(b"MISC", subrecord(b"NAME", b"test_item\0"),
                           subrecord(b"FNAM", b"Test Item\0"),
                           subrecord(b"MCDT", misc_data)))
        with tempfile.TemporaryDirectory() as temp_dir:
            source_path = Path(temp_dir) / "Morrowind.esm"
            output_path = Path(temp_dir) / "items.itm"
            source_path.write_bytes(source)
            self.assertEqual(build(source_path, output_path), 1)
            package = output_path.read_bytes()

        magic, version, count, table_offset = struct.unpack_from("<4sIII", package)
        self.assertEqual((magic, version, count, table_offset), (b"ITM1", 6, 1, 16))
        item_id_offset, name_offset, weight = struct.unpack_from("<IIf", package, table_offset)
        self.assertEqual(package[item_id_offset:package.index(b"\0", item_id_offset)], b"test_item")
        self.assertEqual(package[name_offset:package.index(b"\0", name_offset)], b"Test Item")
        self.assertAlmostEqual(weight, 2.75)

    def test_converter_packages_potion_restoration_effects(self) -> None:
        aldt = struct.pack("<fii", 0.5, 25, 0)
        restore_health = struct.pack("<hbbiiiii", 75, -1, -1, 0, 0, 5, 2, 4)
        restore_fatigue = struct.pack("<hbbiiiii", 77, -1, -1, 0, 0, 0, 7, 7)
        extra_effects = [struct.pack("<hbbiiiii", effect_id, -1, -1, 0, 0, 0, 1, 1)
                         for effect_id in (78, 79, 80, 81)]
        source = (record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
                  + record(b"ALCH", subrecord(b"NAME", b"potion_test\0"),
                           subrecord(b"FNAM", b"Potion Test\0"),
                           subrecord(b"ALDT", aldt),
                           subrecord(b"ENAM", restore_health),
                           subrecord(b"ENAM", restore_fatigue),
                           *(subrecord(b"ENAM", effect) for effect in extra_effects)))
        with tempfile.TemporaryDirectory() as temp_dir:
            source_path = Path(temp_dir) / "Morrowind.esm"
            output_path = Path(temp_dir) / "items.itm"
            source_path.write_bytes(source)
            self.assertEqual(build(source_path, output_path), 1)
            package = output_path.read_bytes()
        row = struct.unpack_from("<IIf9ii64i4if", package, 16)
        self.assertEqual(row[12], 6)
        self.assertEqual(row[13:17], (75, 5, 2, 4))
        self.assertEqual(row[17:21], (77, 0, 7, 7))

    def test_converter_preserves_weapon_type_skill_and_damage(self) -> None:
        wpdt = bytearray(32)
        struct.pack_into("<f", wpdt, 0, 7.5)
        struct.pack_into("<h", wpdt, 8, 1)  # Long blade, one handed.
        struct.pack_into("<f", wpdt, 12, 1.75)
        wpdt[22:28] = bytes((2, 8, 3, 10, 1, 6))
        source = (record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
                  + record(b"WEAP", subrecord(b"NAME", b"iron_sword\0"),
                           subrecord(b"FNAM", b"Iron Sword\0"),
                           subrecord(b"WPDT", bytes(wpdt))))
        with tempfile.TemporaryDirectory() as temp_dir:
            source_path = Path(temp_dir) / "Morrowind.esm"
            output_path = Path(temp_dir) / "items.itm"
            source_path.write_bytes(source)
            self.assertEqual(build(source_path, output_path), 1)
            package = output_path.read_bytes()
        self.assertEqual(struct.unpack_from("<I", package, 4)[0], 6)
        row = struct.unpack_from("<IIf9i", package, 16)
        self.assertEqual(row[3:], (1, 1, 5, 2, 8, 3, 10, 1, 6))
        self.assertAlmostEqual(struct.unpack_from("<f", package, 16 + 324)[0], 1.75)

    def test_converter_preserves_armor_rating_and_type(self) -> None:
        aodt = struct.pack("<ifiiii", 1, 25.0, 40, 100, 0, 12)
        source = (record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
                  + record(b"ARMO", subrecord(b"NAME", b"iron_cuirass\0"),
                           subrecord(b"FNAM", b"Iron Cuirass\0"),
                           subrecord(b"AODT", aodt)))
        with tempfile.TemporaryDirectory() as temp_dir:
            source_path = Path(temp_dir) / "Morrowind.esm"
            output_path = Path(temp_dir) / "items.itm"
            source_path.write_bytes(source)
            self.assertEqual(build(source_path, output_path), 1)
            package = output_path.read_bytes()
        row = struct.unpack_from("<IIf9ii64i4if", package, 16)
        self.assertEqual(row[-5:-1], (1, 1, 2, 12))


if __name__ == "__main__":
    unittest.main()
