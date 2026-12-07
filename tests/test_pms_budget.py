import struct
import unittest

from tools.reduce_pms import BATCH, HEADER, _batches, reduce_pms, reduce_to_budget


def make_batch(texture: bytes, triangles: int) -> bytes:
    vertices = b"".join(struct.pack("<5h4BH", i, 0, 0, 0, 0, 1, 2, 3, 4, 0)
                        for i in range(triangles * 3))
    indices = struct.pack(f"<{triangles * 3}H", *range(triangles * 3))
    header = BATCH.pack(len(texture), 0, triangles * 3, triangles * 3,
                        0, 0, 0.0, 0.0, 0.0, 1.0, 1.0, 1.0,
                        0.0, 0.0, 1.0, 1.0)
    return (header + texture + b"\0" * ((-len(texture)) & 3)
            + vertices + indices + b"\0" * ((-len(indices)) & 3))


class PmsBudgetTests(unittest.TestCase):
    def test_reduce_preserves_layout(self) -> None:
        batches = [make_batch(b"textures/a.ptx", 12),
                   make_batch(b"textures/b.ptx", 8)]
        source = HEADER.pack(b"PMS1", 2, len(batches), 60, 60) + b"".join(batches)
        reduced = reduce_pms(source, 2)
        magic, version, count, vertices, indices = HEADER.unpack_from(reduced)
        self.assertEqual((magic, version), (b"PMS1", 2))
        self.assertEqual(count, 2)
        parsed_vertices = parsed_indices = 0
        for _, texture, vertex_bytes, batch_indices in _batches(reduced):
            self.assertIn(texture, (b"textures/a.ptx", b"textures/b.ptx"))
            self.assertEqual(len(batch_indices) % 3, 0)
            self.assertEqual(len(vertex_bytes) % 16, 0)
            parsed_vertices += len(vertex_bytes) // 16
            parsed_indices += len(batch_indices)
        self.assertEqual((vertices, indices), (parsed_vertices, parsed_indices))
        self.assertLess(len(reduced), len(source))

    def test_budget_selects_factor(self) -> None:
        batch = make_batch(b"textures/a.ptx", 64)
        source = HEADER.pack(b"PMS1", 2, 1, 192, 192) + batch
        reduced, keep_every = reduce_to_budget(source, 1200)
        self.assertGreaterEqual(keep_every, 2)
        self.assertLessEqual(len(reduced), 1200)
        list(_batches(reduced))

    def test_rejects_bad_indices(self) -> None:
        batch = bytearray(make_batch(b"x.ptx", 1))
        # 56-byte batch header, 5-byte texture + 3 pad, then 3 vertices.
        offset = BATCH.size + 8 + 3 * 16
        struct.pack_into("<H", batch, offset, 99)
        source = HEADER.pack(b"PMS1", 2, 1, 3, 3) + bytes(batch)
        with self.assertRaises(ValueError):
            reduce_pms(source, 1)


if __name__ == "__main__":
    unittest.main()
