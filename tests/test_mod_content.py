#!/usr/bin/env python3
"""Host checks for MW3DS/OpenMW plugin merges and asset-source priority."""

from __future__ import annotations

import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
VENDOR = TOOLS / "vendor" / "mw3ds_actor"
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(VENDOR))


def subrecord(tag: bytes, value: bytes) -> bytes:
    return struct.pack("<4sI", tag, len(value)) + value


def record(tag: bytes, *subrecords: bytes) -> bytes:
    body = b"".join(subrecords)
    return struct.pack("<4sIII", tag, len(body), 0, 0) + body


class ModContentTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.temp = tempfile.TemporaryDirectory()
        cls.root = Path(cls.temp.name)
        cls.data_dir = cls.root / "Data Files"
        cls.data_dir.mkdir()
        cell_header = (
            subrecord(b"NAME", b"TestCell\0")
            + subrecord(b"DATA", struct.pack("<Iii", 3, 0, 0))
            + subrecord(b"INTV", struct.pack("<i", 100))
            + subrecord(b"WHGT", struct.pack("<f", 125.5))
        )
        base_ref = (
            subrecord(b"FRMR", struct.pack("<I", 1))
            + subrecord(b"NAME", b"test_crate\0")
            + subrecord(b"DATA", struct.pack("<6f", 1, 2, 3, 0, 0, 0))
        )
        base_ref_deleted = (
            subrecord(b"FRMR", struct.pack("<I", 2))
            + subrecord(b"NAME", b"test_crate\0")
            + subrecord(b"DATA", struct.pack("<6f", 4, 5, 6, 0, 0, 0))
        )
        base_ref_moved = (
            subrecord(b"FRMR", struct.pack("<I", 3))
            + subrecord(b"NAME", b"test_crate\0")
            + subrecord(b"DATA", struct.pack("<6f", 7, 8, 9, 0, 0, 0))
        )
        base = record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
        base += record(b"STAT", subrecord(b"NAME", b"test_crate\0"),
                       subrecord(b"MODL", b"meshes\\base.nif\0"))
        base += record(b"CELL", cell_header, base_ref, base_ref_deleted,
                       base_ref_moved)
        base += record(b"CELL", subrecord(b"NAME", b"\0"),
                       subrecord(b"DATA", struct.pack("<Iii", 2, 3, 4)))
        base += record(b"LTEX", subrecord(b"NAME", b"base_land\0"),
                       subrecord(b"INTV", struct.pack("<i", 0)),
                       subrecord(b"DATA", b"textures\\base_land.dds\0"))
        base += record(b"LAND", subrecord(b"INTV", struct.pack("<ii", 3, 4)),
                       subrecord(b"VHGT", struct.pack("<f", 10.0) + b"\0" * 4225),
                       subrecord(b"VTEX", struct.pack("<256H", *([1] * 256))))
        (cls.data_dir / "Morrowind.esm").write_bytes(base)

        plugin_header = record(
            b"TES3", subrecord(b"MAST", b"Morrowind.esm\0"),
            subrecord(b"DATA", b"\0" * 8))
        plugin_override = record(
            b"STAT", subrecord(b"NAME", b"test_crate\0"),
            subrecord(b"MODL", b"meshes\\override.nif\0"))
        plugin_ref = (
            subrecord(b"FRMR", struct.pack("<I", 0x01000001))
            + subrecord(b"NAME", b"test_crate\0")
            + subrecord(b"DATA", struct.pack("<6f", 10, 20, 30, 0, 0, 0))
        )
        plugin_deleted_ref = (
            subrecord(b"FRMR", struct.pack("<I", 0x01000002))
            + subrecord(b"NAME", b"test_crate\0")
            + subrecord(b"DELE", b"\0" * 4)
        )
        plugin_moved_ref = (
            subrecord(b"MVRF", struct.pack("<I", 0x01000003))
            + subrecord(b"CNDT", struct.pack("<ii", 3, 4))
            + subrecord(b"FRMR", struct.pack("<I", 0x01000003))
            + subrecord(b"NAME", b"test_crate\0")
            + subrecord(b"DATA", struct.pack("<6f", 40, 50, 60, 0, 0, 0))
        )
        plugin_added_ref = (
            subrecord(b"FRMR", struct.pack("<I", 4))
            + subrecord(b"NAME", b"test_crate\0")
            + subrecord(b"DATA", struct.pack("<6f", 70, 80, 90, 0, 0, 0))
        )
        plugin_cell = record(b"CELL", cell_header, plugin_ref,
                             plugin_deleted_ref, plugin_moved_ref,
                             plugin_added_ref)
        plugin = plugin_header + plugin_override + plugin_cell
        plugin += record(b"LTEX", subrecord(b"NAME", b"mod_land\0"),
                         subrecord(b"INTV", struct.pack("<i", 0)),
                         subrecord(b"DATA", b"textures\\mod_land.dds\0"))
        plugin += record(b"LAND", subrecord(b"INTV", struct.pack("<ii", 3, 4)),
                         subrecord(b"VHGT", struct.pack("<f", 20.0) + b"\0" * 4225),
                         subrecord(b"VTEX", struct.pack("<256H", *([1] * 256))))
        (cls.data_dir / "Override.esp").write_bytes(plugin)

        cls.overlay_a = cls.root / "mod-a"
        cls.overlay_b = cls.root / "mod-b"
        for folder, payload in ((cls.data_dir, b"base"),
                                (cls.overlay_a, b"mod-a"),
                                (cls.overlay_b, b"mod-b")):
            path = folder / "meshes" / "probe.nif"
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(payload)

        os.environ["MW3DS_MORROWIND_DIR"] = str(cls.root)
        os.environ["MW3DS_ENCODING"] = "win1252"
        os.environ["MW3DS_PLUGINS"] = "Override.esp"
        os.environ["MW3DS_TRIBUNAL"] = "0"
        os.environ["MW3DS_BLOODMOON"] = "0"
        os.environ["MW3DS_OVERLAY_DIRS"] = f"{cls.overlay_a};{cls.overlay_b}"

        from mwfiles import read_game
        from build_cell_assets import resolve_cell_from_mw3ds
        from build_exterior_cell import load_exterior_records

        cls.read_game = staticmethod(read_game)
        cls.resolve_cell = staticmethod(resolve_cell_from_mw3ds)
        cls.load_exterior_records = staticmethod(load_exterior_records)

    @classmethod
    def tearDownClass(cls) -> None:
        cls.temp.cleanup()

    def test_plugin_override_and_cell_reference_merge(self) -> None:
        records = list(self.read_game())
        model = next(r for r in records
                     if r.tag == "STAT" and r.id.casefold() == "test_crate")
        self.assertEqual(model.zstr("MODL"), "meshes\\override.nif")

        metadata = {}
        _, _, _, references, _ = self.resolve_cell(
            self.root, "TestCell", None, metadata)
        self.assertTrue(metadata["has_water"])
        self.assertEqual(metadata["water_level"], 125.5)
        self.assertEqual(len(references), 2)
        self.assertEqual(references[0].position, (10.0, 20.0, 30.0))
        self.assertEqual(references[0].reference_number, 1)
        self.assertEqual(references[0].content_file_index, 0)
        self.assertEqual(references[1].position, (70.0, 80.0, 90.0))
        self.assertEqual(references[1].reference_number, 4)
        self.assertEqual(references[1].content_file_index, 1)

        _, _, _, moved_references, _ = self.resolve_cell(self.root, None, (3, 4))
        self.assertEqual(len(moved_references), 1)
        self.assertEqual(moved_references[0].position, (40.0, 50.0, 60.0))
        self.assertEqual(moved_references[0].reference_number, 3)
        self.assertEqual(moved_references[0].content_file_index, 0)

    def test_plugin_exterior_land_and_texture_indices_merge(self) -> None:
        land, textures = self.load_exterior_records(
            self.root / "Data Files" / "Morrowind.esm", 3, 4,
            use_load_order=True)
        self.assertEqual(struct.unpack_from("<f", land[b"VHGT"])[0], 20.0)
        self.assertEqual(struct.unpack_from("<H", land[b"VTEX"])[0], 2)
        self.assertEqual(textures[1], "textures\\mod_land.dds")

    def test_build_runtime_esm_and_index_from_load_order(self) -> None:
        from build_modded_esm import write_modded_esm
        from inspect_esm import iter_records
        from build_cell_assets import resolve_cell

        esm_path, index_path, manifest = write_modded_esm(
            self.root, self.root / "runtime", ("Override.esp",))
        records = list(iter_records(esm_path))
        self.assertEqual(len(records), manifest["record_count"] + 1)
        self.assertTrue(index_path.is_file())
        index_header = index_path.read_bytes()[:32]
        self.assertEqual(index_header[:8], b"MWESMIDX")
        self.assertEqual(struct.unpack_from("<I", index_header, 16)[0],
                         manifest["record_count"] + 1)
        with esm_path.open("rb") as source:
            source.seek(16)
            tag, size = struct.unpack("<4sI", source.read(8))
            header_body = source.read(size)
        self.assertEqual(tag, b"HEDR")
        self.assertEqual(struct.unpack_from("<I", header_body, 296)[0],
                         manifest["record_count"])

        metadata = {}
        _, _, _, references, _ = resolve_cell(
            esm_path, "TestCell", cell_metadata=metadata)
        self.assertTrue(metadata["has_water"])
        self.assertEqual(metadata["water_level"], 125.5)
        self.assertEqual([ref.reference_number for ref in references],
                         [1, 0x01000004])
        _, _, _, moved, _ = resolve_cell(esm_path, target_grid=(3, 4))
        self.assertEqual([ref.reference_number for ref in moved], [3])

    def test_later_loose_asset_overlay_wins(self) -> None:
        from build_cell_assets import extract_asset

        result = extract_asset([], "meshes\\probe.nif", self.root / "converted",
                               self.data_dir, (self.overlay_a, self.overlay_b))
        self.assertEqual(result["status"], "extracted")
        self.assertTrue(str(result["source"]).endswith("mod-b/meshes/probe.nif"))
        self.assertEqual(Path(str(result["output"])).read_bytes(), b"mod-b")


if __name__ == "__main__":
    unittest.main()
