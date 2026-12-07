#!/usr/bin/env python3
"""Reduce PMS1 geometry to a deterministic PSP byte budget.

Rendering-only lossy conversion: keeps every Nth triangle per texture batch,
drops unreferenced vertices, and preserves batch texture/material metadata.
Collision packages are untouched.
"""

from __future__ import annotations

import argparse
import struct
from pathlib import Path

HEADER = struct.Struct("<4sHHII")
BATCH = struct.Struct("<HHIIHH10f")
VERTEX_SIZE = 16


def _batches(data: bytes):
    if len(data) < HEADER.size:
        raise ValueError("truncated PMS header")
    magic, version, count, total_vertices, total_indices = HEADER.unpack_from(data)
    if magic != b"PMS1" or version not in (1, 2) or count == 0:
        raise ValueError("unsupported PMS package")
    cursor = HEADER.size
    for _ in range(count):
        if cursor + BATCH.size > len(data):
            raise ValueError("truncated PMS batch header")
        values = BATCH.unpack_from(data, cursor)
        cursor += BATCH.size
        texture_length, _, vertex_count, index_count = values[:4]
        if cursor + texture_length > len(data):
            raise ValueError("truncated PMS texture path")
        texture = data[cursor:cursor + texture_length]
        cursor += texture_length
        cursor = (cursor + 3) & ~3
        vertex_bytes = data[cursor:cursor + vertex_count * VERTEX_SIZE]
        if len(vertex_bytes) != vertex_count * VERTEX_SIZE:
            raise ValueError("truncated PMS vertices")
        cursor += vertex_count * VERTEX_SIZE
        index_bytes = data[cursor:cursor + index_count * 2]
        if len(index_bytes) != index_count * 2:
            raise ValueError("truncated PMS indices")
        cursor += index_count * 2
        cursor = (cursor + 3) & ~3
        indices = struct.unpack(f"<{index_count}H", index_bytes)
        if index_count % 3 or any(i >= vertex_count for i in indices):
            raise ValueError("invalid PMS triangle indices")
        yield values, texture, vertex_bytes, indices
    if cursor != len(data):
        raise ValueError("PMS trailing bytes do not match packed batches")


def reduce_pms(data: bytes, keep_every: int):
    if keep_every < 1:
        raise ValueError("keep_every must be positive")
    version = HEADER.unpack_from(data)[1]
    output_batches = []
    new_vertices = 0
    new_indices = 0
    for values, texture, vertex_bytes, indices in _batches(data):
        remap: dict[int, int] = {}
        vertices = bytearray()
        reduced = []
        for triangle in range(0, len(indices) // 3, keep_every):
            for old_index in indices[triangle * 3:triangle * 3 + 3]:
                if old_index not in remap:
                    remap[old_index] = len(remap)
                    vertices.extend(
                        vertex_bytes[old_index * VERTEX_SIZE:(old_index + 1) * VERTEX_SIZE])
                reduced.append(remap[old_index])
        if not reduced:
            continue
        header = list(values)
        header[2] = len(remap)
        header[3] = len(reduced)
        new_vertices += len(remap)
        new_indices += len(reduced)
        output_batches.append((BATCH.pack(*header), texture, bytes(vertices),
                               struct.pack(f"<{len(reduced)}H", *reduced)))
    if not output_batches:
        raise ValueError("reduction removed every batch")
    output = bytearray(HEADER.pack(b"PMS1", version, len(output_batches),
                                   new_vertices, new_indices))
    for header, texture, vertices, indices in output_batches:
        output.extend(header)
        output.extend(texture)
        output.extend(b"\0" * ((-len(texture)) & 3))
        output.extend(vertices)
        output.extend(indices)
        output.extend(b"\0" * ((-len(indices)) & 3))
    return bytes(output)


def reduce_to_budget(data: bytes, max_bytes: int) -> tuple[bytes, int]:
    keep_every = 1
    while True:
        result = reduce_pms(data, keep_every)
        if len(result) <= max_bytes or keep_every >= 64:
            return result, keep_every
        keep_every *= 2


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--keep-every", type=int)
    parser.add_argument("--max-bytes", type=int)
    args = parser.parse_args()
    if (args.keep_every is None) == (args.max_bytes is None):
        parser.error("pass exactly one of --keep-every or --max-bytes")
    data = args.source.read_bytes()
    if args.max_bytes is not None:
        result, keep_every = reduce_to_budget(data, args.max_bytes)
    else:
        result = reduce_pms(data, args.keep_every)
        keep_every = args.keep_every
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(result)
    print(f"Keep every: {keep_every} triangles")
    print(f"Output: {args.output} ({len(result):,} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
