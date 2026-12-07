#!/usr/bin/env python3
"""Synthetic ESM tests for the bounded CNT1 container catalog."""

from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from build_containers import build


def subrecord(tag: bytes, value: bytes) -> bytes:
    return struct.pack("<4sI", tag, len(value)) + value


def record(tag: bytes, *fields: bytes) -> bytes:
    body = b"".join(fields)
    return struct.pack("<4sIII", tag, len(body), 0, 0) + body


class ContainerCatalogTests(unittest.TestCase):
    def test_converter_packages_named_container_stacks(self) -> None:
        source = (record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
                  + record(b"CONT", subrecord(b"NAME", b"crate_test\0"),
                           subrecord(b"FNAM", b"Test Crate\0"),
                           subrecord(b"CNDT", struct.pack("<f", 100.0)),
                           subrecord(b"FLAG", struct.pack("<I", 8)),
                           subrecord(b"NPCO", struct.pack("<i", 3)
                                     + b"gold_001\0"),
                           subrecord(b"NPCO", struct.pack("<i", 1)
                                     + b"iron_sword\0"),
                           subrecord(b"NPCO", struct.pack("<i", -2)
                                     + b"restock_potion\0")))
        with tempfile.TemporaryDirectory() as temp_dir:
            source_path = Path(temp_dir) / "Morrowind.esm"
            output_path = Path(temp_dir) / "containers.cnt"
            source_path.write_bytes(source)
            self.assertEqual(build(source_path, output_path), 1)
            package = output_path.read_bytes()

        magic, version, container_count, stack_count, table_offset = struct.unpack_from(
            "<4sIIII", package)
        self.assertEqual((magic, version, container_count, stack_count, table_offset),
                         (b"CNT1", 1, 1, 3, 20))
        id_offset, name_offset, first_stack, entry_count = struct.unpack_from(
            "<IIII", package, table_offset)
        self.assertEqual((first_stack, entry_count), (0, 3))
        self.assertEqual(package[id_offset:package.index(b"\0", id_offset)], b"crate_test")
        self.assertEqual(package[name_offset:package.index(b"\0", name_offset)], b"Test Crate")
        stack_offset = table_offset + 16
        strings_offset = stack_offset + 3 * 8
        first_count, first_id_offset = struct.unpack_from("<iI", package, stack_offset)
        second_count, second_id_offset = struct.unpack_from("<iI", package, stack_offset + 8)
        self.assertEqual((first_count, second_count), (3, 1))
        self.assertGreaterEqual(first_id_offset, strings_offset)
        self.assertEqual(package[first_id_offset:package.index(b"\0", first_id_offset)],
                         b"gold_001")
        self.assertEqual(package[second_id_offset:package.index(b"\0", second_id_offset)],
                         b"iron_sword")
        restock_count, restock_id_offset = struct.unpack_from("<iI", package,
                                                               stack_offset + 16)
        self.assertEqual(restock_count, -2)
        self.assertEqual(package[restock_id_offset:package.index(b"\0", restock_id_offset)],
                         b"restock_potion")


if __name__ == "__main__":
    unittest.main()
