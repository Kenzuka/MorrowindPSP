#!/usr/bin/env python3
"""Host checks for separating collectible references from baked cell geometry."""

from __future__ import annotations

import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from build_cell_mesh import bake_cell, read_mesh
from convert_nif import write_mesh


def triangle_batch(texture: str) -> dict:
    return {
        "texture": texture,
        "flags": 0,
        "alpha_ref": 0,
        "positions": [(0.0, 0.0, 0.0), (64.0, 0.0, 0.0),
                      (0.0, 64.0, 0.0)],
        "uv": [(0.0, 0.0), (1.0, 0.0), (0.0, 1.0)],
        "colors": [(1.0, 1.0, 1.0, 1.0)] * 3,
        "indices": [0, 1, 2],
    }


class CellPickupTests(unittest.TestCase):
    def test_pickup_is_dynamic_and_excluded_from_baked_cell(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            psp = root / "psp"
            write_mesh(psp / "meshes" / "item.pms", [triangle_batch("item.ptx")])
            write_mesh(psp / "actors" / "items" / "meshes" / "item.pms",
                       [triangle_batch("item.ptx")])
            write_mesh(psp / "meshes" / "wall.pms", [triangle_batch("wall.ptx")])
            manifest_path = root / "manifest.json"
            manifest_path.write_text(json.dumps({
                "cell_flags": 3,
                "has_water": True,
                "water_level": 123.5,
                "models": [
                    {"model": "meshes\\item.nif", "asset_path": "meshes/item.nif",
                     "psp_mesh_status": "converted"},
                    {"model": "meshes\\wall.nif", "asset_path": "meshes/wall.nif",
                     "psp_mesh_status": "converted"},
                ],
                "references": [
                    {"object_id": "ingred_food_01", "reference_number": 101,
                     "content_file_index": 7,
                     "model": "meshes\\item.nif",
                     "actor_mesh": "actors/items/meshes/item.pms",
                     "pickup": True, "position": (100.0, 0.0, 0.0)},
                    {"object_id": "wall", "reference_number": 102,
                     "model": "Meshes\\WALL.NIF",
                     "position": (0.0, 0.0, 0.0)},
                ],
            }), encoding="utf-8")
            output_path = psp / "cell.pms"
            bake_cell(manifest_path, output_path)

            mesh = read_mesh(output_path)
            self.assertEqual([batch["texture"] for batch in mesh], ["wall.ptx"])
            actor_data = output_path.with_suffix(".act").read_bytes()
            self.assertEqual(struct.unpack_from("<4sIIII", actor_data),
                             (b"ACT1", 2, 1, 20, 20 + 44))
            self.assertEqual(struct.unpack_from("<I", actor_data, 20)[0], 101)
            self.assertEqual(struct.unpack_from("<I", actor_data, 24)[0], 7)
            object_id_offset, mesh_path_offset = struct.unpack_from(
                "<II", actor_data, 28)
            self.assertEqual(actor_data[object_id_offset:object_id_offset + 15],
                             b"ingred_food_01\0")
            expected_mesh = b"actors/items/meshes/item.pms\0"
            self.assertEqual(actor_data[mesh_path_offset:
                                       mesh_path_offset + len(expected_mesh)],
                             expected_mesh)
            nif_data = output_path.with_suffix(".nri").read_bytes()
            self.assertEqual(struct.unpack_from("<4sIIII", nif_data),
                             (b"NRI1", 1, 1, 20, 64))
            nif_reference = struct.unpack_from("<IIII7f", nif_data, 20)
            self.assertEqual(nif_reference[:2], (102, 0))
            object_id_offset, model_path_offset = nif_reference[2:4]
            self.assertEqual(nif_data[object_id_offset:object_id_offset + 5],
                             b"wall\0")
            self.assertEqual(nif_data[model_path_offset:model_path_offset + 16],
                             b"meshes/wall.nif\0")
            collision_data = output_path.with_suffix(".pfc").read_bytes()
            collision_header = struct.unpack_from("<4sHHffHHIIfI", collision_data)
            self.assertEqual(collision_header[0:2], (b"PFC1", 4))
            self.assertEqual(collision_header[-2:], (123.5, 1))
            triangle_offset = 36 + collision_header[5] * collision_header[6] * 8
            triangle_size = struct.calcsize("<9fI")
            owners = [struct.unpack_from("<I", collision_data, offset + 36)[0]
                      for offset in range(triangle_offset,
                                          triangle_offset + collision_header[7]
                                          * triangle_size, triangle_size)]
            self.assertIn(102, owners)


if __name__ == "__main__":
    unittest.main()
