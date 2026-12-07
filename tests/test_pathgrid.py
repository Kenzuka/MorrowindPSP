#!/usr/bin/env python3
"""Host checks for merged ESM PGRD conversion and PGR1 output."""

from __future__ import annotations

import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from build_cell_assets import ESMFormatError, pathgrid_from_subrecords
from build_cell_mesh import PATHGRID_HEADER, PATHGRID_NODE, write_pathgrid


class PathgridTests(unittest.TestCase):
    def test_decodes_connections_and_exterior_world_coordinates(self) -> None:
        points = b"".join(struct.pack("<3iBBH", *position, 0, count, 0)
                           for position, count in [
                               ((10, 20, 30), 1), ((40, 50, 60), 2),
                               ((70, 80, 90), 1)])
        links = struct.pack("<4I", 1, 0, 2, 1)
        pathgrid = pathgrid_from_subrecords(points, links, -2, 3, True,
                                             "Exterior -2,3")
        self.assertEqual(pathgrid["points"], [
            (-16374.0, 24596.0, 30.0),
            (-16344.0, 24626.0, 60.0), (-16314.0, 24656.0, 90.0)])
        self.assertEqual(pathgrid["edges"], [(0, 1), (1, 2)])

    def test_rejects_bad_connection_counts_and_indices(self) -> None:
        point = struct.pack("<3iBBH", 0, 0, 0, 0, 1, 0)
        with self.assertRaisesRegex(ESMFormatError, "counts"):
            pathgrid_from_subrecords(point, b"")
        with self.assertRaisesRegex(ESMFormatError, "target"):
            pathgrid_from_subrecords(point, struct.pack("<I", 4))

    def test_writes_bounded_runtime_package(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "cell.pgr"
            nodes, edges = write_pathgrid(output, {
                "points": [(1.0, 2.0, 3.0), (4.0, 5.0, 6.0)],
                "edges": [(0, 1)],
            })
            data = output.read_bytes()
            self.assertEqual(PATHGRID_HEADER.unpack_from(data),
                             (b"PGR1", 1, 2, 2))
            self.assertEqual(nodes, 2)
            self.assertEqual(edges, 1)
            self.assertEqual(PATHGRID_NODE.unpack_from(data, PATHGRID_HEADER.size),
                             (1.0, 2.0, 3.0, 0, 1))
            self.assertEqual(struct.unpack_from("<2I", data,
                                                PATHGRID_HEADER.size + 2 * PATHGRID_NODE.size),
                             (1, 0))


if __name__ == "__main__":
    unittest.main()
