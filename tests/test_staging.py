#!/usr/bin/env python3
"""Host checks for PSP data staging."""

from __future__ import annotations

import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from build_esm_index import build_index
from stage_psp_cells import PFC_HEADER, PFC_HEADER_V3, stage


class StagingTests(unittest.TestCase):
    def test_stages_container_catalog(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            package = root / "containers.cnt"
            package.write_bytes(b"CNT1-test")
            output = root / "psp-data"
            stage([], output, containers_package=package)
            self.assertEqual((output / "containers.cnt").read_bytes(),
                             package.read_bytes())

    def make_exterior(self, root: Path, version: int = 3,
                      package_water_level: float = 123.5) -> Path:
        cell_root = root / "exterior"
        psp = cell_root / "psp"
        psp.mkdir(parents=True)
        (psp / "cell.pms").write_bytes(b"cell")
        (psp / "cell.act").write_bytes(b"actors")
        (psp / "cell.nri").write_bytes(b"NRI1-reference-data")
        if version == 2:
            header = PFC_HEADER.pack(b"PFC1", 2, 128, 0.0, 0.0,
                                     1, 1, 8, 8)
        else:
            header = PFC_HEADER_V3.pack(b"PFC1", version, 128, 0.0, 0.0,
                                        1, 1, 8, 8, package_water_level, 1)
        (psp / "cell.pfc").write_bytes(header)
        manifest = cell_root / "manifest.json"
        manifest.write_text(
            '{"cell":"Test Exterior","cell_flags":0,'
            '"terrain_collision_triangles":16,"collision_triangles":8,'
            '"has_water":true,"water_level":123.5}',
            encoding="utf-8")
        return manifest

    def test_stages_exterior_pfc3_water_metadata(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = self.make_exterior(root)
            output = root / "psp-data"
            stage([manifest], output)
            staged = output / "cells" / "test-exterior" / "cell.pfc"
            self.assertEqual(staged.read_bytes(), (manifest.parent / "psp" / "cell.pfc").read_bytes())
            self.assertEqual(
                (output / "cells" / "test-exterior" / "cell.nri").read_bytes(),
                b"NRI1-reference-data")

    def test_stages_exterior_pfc4_reference_metadata(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = self.make_exterior(root, version=4)
            output = root / "psp-data"
            stage([manifest], output)
            staged = output / "cells" / "test-exterior" / "cell.pfc"
            self.assertEqual(struct.unpack_from("<H", staged.read_bytes(), 4)[0], 4)

    def test_stages_nri_cell_without_baked_mesh(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = self.make_exterior(root)
            (manifest.parent / "psp" / "cell.pms").unlink()
            stage([manifest], root / "output")
            staged = root / "output" / "cells" / "test-exterior"
            self.assertTrue((staged / "cell.nri").is_file())
            self.assertFalse((staged / "cell.pms").exists())

    def test_stages_companions_for_direct_cell_geometry(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = self.make_exterior(root)
            cell = json.loads(manifest.read_text())
            cell["content_load_order"] = ["base.esm"]
            manifest.write_text(json.dumps(cell))
            for sidecar in ("cell.nri", "cell.pms"):
                (manifest.parent / "psp" / sidecar).unlink()
            output = root / "output"
            output.mkdir()
            (output / "openmw-content.json").write_text(
                '{"content":[{"master_name":"base.esm"}]}')
            (output / "openmw-content.mcl").write_bytes(b"MCL2")
            stage([manifest], output)
            staged = output / "cells" / "test-exterior"
            self.assertTrue((staged / "cell.pfc").is_file())
            self.assertTrue((staged / "cell.act").is_file())
            self.assertFalse((staged / "cell.nri").exists())
            self.assertFalse((staged / "cell.pms").exists())

    def test_stages_optional_pathgrid_package(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            cell_root = root / "cell"
            psp = cell_root / "psp"
            psp.mkdir(parents=True)
            (psp / "cell.pms").write_bytes(b"cell")
            (psp / "cell.pfc").write_bytes(b"collision")
            (psp / "cell.act").write_bytes(b"actors")
            (psp / "cell.pgr").write_bytes(b"pathgrid")
            manifest = cell_root / "manifest.json"
            manifest.write_text('{"cell":"Test Interior","cell_flags":1,'
                                '"pathgrid":{"points":[],"edges":[]}}',
                                encoding="utf-8")
            output = root / "psp-data"
            stage([manifest], output)
            self.assertEqual((output / "cells" / "test-interior" / "cell.pgr").read_bytes(),
                             b"pathgrid")

    def test_requires_pathgrid_package_when_manifest_has_pathgrid(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            cell_root = root / "cell"
            psp = cell_root / "psp"
            psp.mkdir(parents=True)
            (psp / "cell.pms").write_bytes(b"cell")
            (psp / "cell.pfc").write_bytes(b"collision")
            (psp / "cell.act").write_bytes(b"actors")
            manifest = cell_root / "manifest.json"
            manifest.write_text('{"cell":"Test Interior","cell_flags":1,'
                                '"pathgrid":{"points":[],"edges":[]}}',
                                encoding="utf-8")
            with self.assertRaisesRegex(FileNotFoundError, "cell.pgr is missing"):
                stage([manifest], root / "psp-data")

    def test_rejects_exterior_pfc3_with_wrong_water_level(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = self.make_exterior(root, package_water_level=124.0)
            with self.assertRaisesRegex(ValueError, "water level"):
                stage([manifest], root / "psp-data")

    def test_requires_pfc3_when_terrain_manifest_has_water(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            manifest = self.make_exterior(root, version=2)
            with self.assertRaisesRegex(ValueError, "water flag"):
                stage([manifest], root / "psp-data")

    def test_stages_nested_dynamic_pickup_mesh(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            cell_root = root / "cell"
            psp = cell_root / "psp"
            (psp / "actors" / "items" / "meshes").mkdir(parents=True)
            (psp / "cell.pms").write_bytes(b"cell")
            (psp / "cell.pfc").write_bytes(b"collision")
            (psp / "cell.act").write_bytes(b"actors")
            pickup = psp / "actors" / "items" / "meshes" / "item.pms"
            pickup.write_bytes(b"pickup mesh")
            manifest = cell_root / "manifest.json"
            manifest.write_text('{"cell":"Test Interior","cell_flags":1}',
                                encoding="utf-8")

            output = root / "psp-data"
            stage([manifest], output)

            staged = output / "cells" / "test-interior" / "actors" \
                / "items" / "meshes" / "item.pms"
            self.assertEqual(staged.read_bytes(), b"pickup mesh")

    def test_stages_matching_esm_and_index(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "merged" / "Morrowind.esm"
            source.parent.mkdir()
            source.write_bytes(struct.pack("<4sIII", b"TES3", 0, 0, 0))
            build_index(source, Path(f"{source}.mwidx"))

            output = root / "psp-data"
            stage([], output, esm_package=source)

            self.assertEqual((output / "Morrowind.esm").read_bytes(), source.read_bytes())
            self.assertEqual((output / "Morrowind.esm.mwidx").read_bytes(),
                             Path(f"{source}.mwidx").read_bytes())

    def test_rejects_mismatched_index(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            source = root / "Morrowind.esm"
            source.write_bytes(struct.pack("<4sIII", b"TES3", 0, 0, 0))
            build_index(source, Path(f"{source}.mwidx"))
            source.write_bytes(source.read_bytes() + b"changed")

            with self.assertRaisesRegex(ValueError, "does not match"):
                stage([], root / "psp-data", esm_package=source)


if __name__ == "__main__":
    unittest.main()
