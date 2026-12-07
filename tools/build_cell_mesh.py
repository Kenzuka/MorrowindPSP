#!/usr/bin/env python3
"""Bake converted static NIF meshes into world-space batches for one ESM cell."""

from __future__ import annotations

import argparse
import json
import math
import struct
import sys
from pathlib import Path
from typing import Any

from convert_nif import (BATCH_HEADER, PMS_MAGIC, PMS_VERSION, VERTEX,
                         normalize_pms_flags,
                         ConversionError, write_mesh)
from build_cell_assets import model_asset_path

FLOOR_GRID_SIZE = 128.0
FLOOR_MAX_BUCKETS = 16384
MESH_BATCH_GRID_SIZE = 1024.0
FLOOR_HEADER_V3 = struct.Struct("<4sHHffHHIIfI")
FLOOR_TRIANGLE_V4 = struct.Struct("<9fI")
FLOOR_BUCKET = struct.Struct("<II")
FLOOR_TRIANGLE = struct.Struct("<9f")
MODEL_COLLISION_HEADER = struct.Struct("<4sHHI")
ACTOR_HEADER = struct.Struct("<4sIIII")
ACTOR_INSTANCE = struct.Struct("<IIII7f")
NIF_REFERENCE_HEADER = struct.Struct("<4sIIII")
NIF_REFERENCE = struct.Struct("<IIII7f")
NIF_REFERENCE_LIMIT = 8192
VFS_ASCII_LOWER = str.maketrans(
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz")
PATHGRID_HEADER = struct.Struct("<4sIII")
PATHGRID_NODE = struct.Struct("<3fII")


def write_collision_grid(path: Path, source_triangles: list[tuple[float, ...]],
                         water_level: float | None = None) -> tuple[int, int]:
    """Write PSP-axis collision triangles in 128-unit uniform-grid buckets.

    The bounded PSP grid stores floor and wall candidates. Actor collision
    remains a separate runtime system.
    """
    triangles: list[tuple[float, ...]] = []
    owners: list[int] = []
    for source in source_triangles:
        # Match the PSP renderer's Z-up to Y-up transform.
        triangle = tuple(value for i in range(0, 9, 3)
                         for value in (source[i], source[i + 2], -source[i + 1]))
        if len(source) >= 11:
            content_file_index, reference_number = int(source[9]), int(source[10])
            if not 0 <= content_file_index < 255 or not 0 <= reference_number <= 0x00FFFFFF:
                raise ConversionError("collision reference identity exceeds PFC1 limits")
            owner = (content_file_index << 24) | reference_number
        else:
            owner = 0xFFFFFFFF
        a, b, c = (triangle[i:i + 3] for i in (0, 3, 6))
        ab = tuple(b[i] - a[i] for i in range(3))
        ac = tuple(c[i] - a[i] for i in range(3))
        normal = (ab[1] * ac[2] - ab[2] * ac[1],
                  ab[2] * ac[0] - ab[0] * ac[2],
                  ab[0] * ac[1] - ab[1] * ac[0])
        length = math.sqrt(sum(component * component for component in normal))
        if length >= 1e-4:
            triangles.append(triangle)
            owners.append(owner)
    if not triangles:
        raise ConversionError("cell has no collision triangles")

    xs = [triangle[i] for triangle in triangles for i in (0, 3, 6)]
    zs = [triangle[i] for triangle in triangles for i in (2, 5, 8)]
    origin_x = min(xs) - 1.0
    origin_z = min(zs) - 1.0
    columns = math.ceil((max(xs) + 1.0 - origin_x) / FLOOR_GRID_SIZE) + 1
    rows = math.ceil((max(zs) + 1.0 - origin_z) / FLOOR_GRID_SIZE) + 1
    if columns * rows > FLOOR_MAX_BUCKETS:
        raise ConversionError(
            f"floor collision grid has {columns * rows} buckets, "
            f"above the PSP limit of {FLOOR_MAX_BUCKETS}"
        )
    buckets: list[list[int]] = [[] for _ in range(columns * rows)]
    for triangle_index, triangle in enumerate(triangles):
        tri_x = (triangle[0], triangle[3], triangle[6])
        tri_z = (triangle[2], triangle[5], triangle[8])
        x0 = max(0, int((min(tri_x) - origin_x) // FLOOR_GRID_SIZE))
        x1 = min(columns - 1, int((max(tri_x) - origin_x) // FLOOR_GRID_SIZE))
        z0 = max(0, int((min(tri_z) - origin_z) // FLOOR_GRID_SIZE))
        z1 = min(rows - 1, int((max(tri_z) - origin_z) // FLOOR_GRID_SIZE))
        for gz in range(z0, z1 + 1):
            for gx in range(x0, x1 + 1):
                buckets[gz * columns + gx].append(triangle_index)

    flat_indices: list[int] = []
    table: list[tuple[int, int]] = []
    for bucket in buckets:
        table.append((len(flat_indices), len(bucket)))
        flat_indices.extend(bucket)
    package_size = (FLOOR_HEADER_V3.size + len(table) * FLOOR_BUCKET.size
                    + len(triangles) * FLOOR_TRIANGLE_V4.size
                    + len(flat_indices) * 4)
    if package_size > 16 * 1024 * 1024:
        raise ConversionError(
            f"collision grid package is {package_size} bytes, above the 16 MiB PSP limit"
        )
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as output:
        output.write(FLOOR_HEADER_V3.pack(
            b"PFC1", 4, int(FLOOR_GRID_SIZE), origin_x, origin_z,
            columns, rows, len(triangles), len(flat_indices),
            float(water_level or 0.0), int(water_level is not None)))
        for first, count in table:
            output.write(FLOOR_BUCKET.pack(first, count))
        for triangle, owner in zip(triangles, owners):
            output.write(FLOOR_TRIANGLE_V4.pack(*triangle, owner))
        for triangle_index in flat_indices:
            output.write(struct.pack("<I", triangle_index))
    return len(triangles), len(flat_indices)


def identity() -> list[list[float]]:
    return [[1.0, 0.0, 0.0, 0.0],
            [0.0, 1.0, 0.0, 0.0],
            [0.0, 0.0, 1.0, 0.0],
            [0.0, 0.0, 0.0, 1.0]]


def multiply(a: list[list[float]], b: list[list[float]]) -> list[list[float]]:
    return [[sum(a[row][k] * b[k][column] for k in range(4))
             for column in range(4)] for row in range(4)]


def rotation_x(angle: float) -> list[list[float]]:
    c, s = math.cos(angle), math.sin(angle)
    return [[1, 0, 0, 0], [0, c, -s, 0], [0, s, c, 0], [0, 0, 0, 1]]


def rotation_y(angle: float) -> list[list[float]]:
    c, s = math.cos(angle), math.sin(angle)
    return [[c, 0, s, 0], [0, 1, 0, 0], [-s, 0, c, 0], [0, 0, 0, 1]]


def rotation_z(angle: float) -> list[list[float]]:
    c, s = math.cos(angle), math.sin(angle)
    return [[c, -s, 0, 0], [s, c, 0, 0], [0, 0, 1, 0], [0, 0, 0, 1]]


def reference_matrix(reference: dict[str, Any]) -> list[list[float]]:
    rx, ry, rz = reference.get("rotation") or (0.0, 0.0, 0.0)
    transform = multiply(multiply(rotation_x(-rx), rotation_y(-ry)), rotation_z(-rz))
    scale = float(reference.get("scale") or 1.0)
    for row in range(3):
        for column in range(3):
            transform[row][column] *= scale
        transform[row][3] = (reference.get("position") or (0.0, 0.0, 0.0))[row]
    return transform


def transform_point(matrix: list[list[float]], point: tuple[float, float, float]):
    return tuple(sum(matrix[row][column] * point[column] for column in range(3))
                 + matrix[row][3] for row in range(3))


def read_mesh(path: Path) -> list[dict[str, Any]]:
    data = path.read_bytes()
    if len(data) < 16:
        raise ConversionError(f"{path}: truncated PMS header")
    magic, version, batch_count, total_vertices, total_indices = struct.unpack_from("<4sHHII", data)
    if magic != PMS_MAGIC or version not in (1, PMS_VERSION):
        raise ConversionError(f"{path}: unsupported PMS package")

    cursor = 16
    batches = []
    vertex_sum = index_sum = 0
    for batch_number in range(batch_count):
        if cursor + BATCH_HEADER.size > len(data):
            raise ConversionError(f"{path}: truncated PMS batch {batch_number}")
        values = BATCH_HEADER.unpack_from(data, cursor)
        cursor += BATCH_HEADER.size
        texture_len, flags, vertex_count, index_count, alpha_ref, _reserved = values[:6]
        flags = normalize_pms_flags(flags, version)
        position_offset = values[6:9]
        position_scale = values[9:12]
        uv_offset = values[12:14]
        uv_scale = values[14:16]
        if vertex_count > 0xFFFF or index_count % 3:
            raise ConversionError(f"{path}: invalid PMS batch dimensions")
        if cursor + texture_len > len(data):
            raise ConversionError(f"{path}: truncated PMS texture path")
        texture = data[cursor:cursor + texture_len].decode("utf-8")
        cursor += texture_len
        cursor = (cursor + 3) & ~3
        vertex_bytes = vertex_count * VERTEX.size
        index_bytes = index_count * 2
        if cursor + vertex_bytes + index_bytes > len(data):
            raise ConversionError(f"{path}: truncated PMS geometry")

        positions = []
        uvs = []
        colors = []
        for vertex in VERTEX.iter_unpack(data[cursor:cursor + vertex_bytes]):
            quantized = vertex[:5]
            positions.append(tuple(position_offset[i] + quantized[i] * position_scale[i]
                                   for i in range(3)))
            uvs.append(tuple(uv_offset[i] + quantized[i + 3] * uv_scale[i]
                             for i in range(2)))
            colors.append(tuple(channel / 255.0 for channel in vertex[5:9]))
        cursor += vertex_bytes
        indices = list(struct.unpack_from(f"<{index_count}H", data, cursor)) if index_count else []
        if any(index >= vertex_count for index in indices):
            raise ConversionError(f"{path}: index outside batch {batch_number}")
        cursor += index_bytes
        cursor = (cursor + 3) & ~3
        batches.append({"texture": texture, "flags": flags, "alpha_ref": alpha_ref,
                        "positions": positions, "uv": uvs, "colors": colors,
                        "indices": indices})
        vertex_sum += vertex_count
        index_sum += index_count

    if cursor != len(data) or vertex_sum != total_vertices or index_sum != total_indices:
        raise ConversionError(f"{path}: inconsistent PMS counts or trailing bytes")
    return batches


def read_model_collision(path: Path) -> list[tuple[float, ...]]:
    data = path.read_bytes()
    if len(data) < MODEL_COLLISION_HEADER.size:
        raise ConversionError(f"{path}: truncated PCL1 header")
    magic, version, _source, triangle_count = MODEL_COLLISION_HEADER.unpack_from(data)
    if magic != b"PCL1" or version != 1:
        raise ConversionError(f"{path}: unsupported PCL1 collision package")
    if len(data) != MODEL_COLLISION_HEADER.size + triangle_count * FLOOR_TRIANGLE.size:
        raise ConversionError(f"{path}: inconsistent PCL1 triangle count")
    return [FLOOR_TRIANGLE.unpack_from(data, MODEL_COLLISION_HEADER.size + i * FLOOR_TRIANGLE.size)
            for i in range(triangle_count)]


def write_actor_instances(path: Path, instances: list[dict[str, Any]]) -> None:
    strings = bytearray()
    rows = []
    row_offset = ACTOR_HEADER.size
    string_offset = row_offset + len(instances) * ACTOR_INSTANCE.size

    def add_string(value: str) -> int:
        offset = string_offset + len(strings)
        strings.extend(value.encode("cp1252", "replace") + b"\0")
        return offset

    for instance in instances:
        position = instance.get("position") or (0.0, 0.0, 0.0)
        rotation = instance.get("rotation") or (0.0, 0.0, 0.0)
        rows.append(ACTOR_INSTANCE.pack(
            int(instance["reference_number"]),
            int(instance.get("content_file_index", 0)),
            add_string(str(instance["object_id"])),
            add_string(str(instance["actor_mesh"])),
            *position, *rotation, float(instance.get("scale") or 1.0)))
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as output:
        output.write(ACTOR_HEADER.pack(b"ACT1", 2, len(rows), row_offset,
                                       string_offset))
        for row in rows:
            output.write(row)
        output.write(strings)


def write_nif_references(path: Path, references: list[dict[str, Any]]) -> None:
    """Keep static model identity and placement beside the temporary cell bake."""
    instances = []
    for reference in references:
        model = reference.get("model")
        if not model or reference.get("actor_mesh") or reference.get("pickup"):
            continue
        instances.append(reference)
    if len(instances) > NIF_REFERENCE_LIMIT:
        raise ConversionError(
            f"cell has {len(instances)} static NIF references; "
            f"limit is {NIF_REFERENCE_LIMIT}")

    strings = bytearray()
    rows = []
    row_offset = NIF_REFERENCE_HEADER.size
    string_offset = row_offset + len(instances) * NIF_REFERENCE.size

    def add_string(value: str) -> int:
        offset = string_offset + len(strings)
        strings.extend(value.encode("cp1252", "replace") + b"\0")
        return offset

    for reference in instances:
        position = reference.get("position") or (0.0, 0.0, 0.0)
        rotation = reference.get("rotation") or (0.0, 0.0, 0.0)
        scale = float(reference.get("scale") or 1.0)
        model_path = model_asset_path(str(reference["model"])) \
            .replace("\\", "/").translate(VFS_ASCII_LOWER)
        if not math.isfinite(scale) or scale <= 0.0 or scale > 100.0:
            raise ConversionError("static NIF reference has invalid scale")
        transform = (*position, *rotation, scale)
        if len(transform) != 7 or not all(math.isfinite(float(value))
                                          for value in transform):
            raise ConversionError("static NIF reference has invalid transform")
        rows.append(NIF_REFERENCE.pack(
            int(reference.get("reference_number", 0)),
            int(reference.get("content_file_index", 0)),
            add_string(str(reference.get("object_id", ""))),
            add_string(model_path), *transform))

    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as output:
        output.write(NIF_REFERENCE_HEADER.pack(
            b"NRI1", 1, len(rows), row_offset, string_offset))
        for row in rows:
            output.write(row)
        output.write(strings)


def write_pathgrid(path: Path, pathgrid: dict[str, Any]) -> tuple[int, int]:
    points = pathgrid.get("points")
    edges = pathgrid.get("edges")
    if not isinstance(points, list) or not isinstance(edges, list):
        raise ConversionError("pathgrid must contain point and edge lists")
    if len(points) > 65535:
        raise ConversionError("pathgrid exceeds 65,535 points")
    adjacency: list[set[int]] = [set() for _ in points]
    for edge in edges:
        if (not isinstance(edge, (list, tuple)) or len(edge) != 2
                or not all(isinstance(index, int) for index in edge)):
            raise ConversionError("pathgrid edge is malformed")
        left, right = edge
        if left < 0 or right < 0 or left >= len(points) or right >= len(points) \
                or left == right:
            raise ConversionError("pathgrid edge points outside the point table")
        adjacency[left].add(right)
        adjacency[right].add(left)
    flattened: list[int] = []
    rows = []
    for point, links in zip(points, adjacency):
        if (not isinstance(point, (list, tuple)) or len(point) != 3
                or not all(math.isfinite(float(value)) for value in point)):
            raise ConversionError("pathgrid point is malformed")
        rows.append(PATHGRID_NODE.pack(*(float(value) for value in point),
                                       len(flattened), len(links)))
        flattened.extend(sorted(links))
    if len(flattened) > 524280:
        raise ConversionError("pathgrid exceeds 524,280 directed links")
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as output:
        output.write(PATHGRID_HEADER.pack(b"PGR1", 1, len(points), len(flattened)))
        for row in rows:
            output.write(row)
        if flattened:
            output.write(struct.pack(f"<{len(flattened)}I", *flattened))
    return len(points), len(flattened) // 2


def bake_cell(manifest_path: Path, output_path: Path,
              collision_path: Path | None = None,
              extra_batches: list[dict[str, Any]] | None = None,
              extra_collision: list[tuple[float, ...]] | None = None,
              batch_grid_size: float = MESH_BATCH_GRID_SIZE) -> tuple[int, int, int, int, int]:
    if not math.isfinite(batch_grid_size) or batch_grid_size <= 0.0:
        raise ConversionError("mesh batch grid size must be a positive finite number")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if not manifest.get("cell_flags", 1) & 1 and (not extra_batches or not extra_collision):
        raise ConversionError("exterior cells need LAND terrain; use build_exterior_cell.py")
    psp_mesh_root = manifest_path.parent / "psp"
    models = {model_asset_path(item["model"]).casefold(): item
              for item in manifest["models"] if item.get("model")}
    mesh_cache: dict[str, list[dict[str, Any]]] = {}
    collision_cache: dict[str, list[tuple[float, ...]] | None] = {}
    batch_groups: dict[tuple[str, int, int, int, int], list[dict[str, Any]]] = {}
    cell_collision: list[tuple[float, ...]] = []
    actor_instances: list[dict[str, Any]] = []
    placed = without_mesh = vertices_total = triangles_total = 0

    for reference in manifest["references"]:
        actor_mesh = reference.get("actor_mesh")
        if not reference.get("model") and not actor_mesh:
            without_mesh += 1
            continue
        if actor_mesh:
            relative = Path(actor_mesh)
            mesh_key = f"actor:{relative.as_posix().casefold()}"
        else:
            model = models.get(model_asset_path(reference["model"]).casefold())
            if not model or model.get("psp_mesh_status") != "converted":
                without_mesh += 1
                continue
            relative = Path(model["asset_path"]).with_suffix(".pms")
            mesh_key = relative.as_posix().casefold()
        if mesh_key not in mesh_cache:
            mesh_cache[mesh_key] = read_mesh(psp_mesh_root / relative)
        if actor_mesh:
            actor_instances.append(reference)
            placed += 1
            continue
        transform = reference_matrix(reference)
        if mesh_key not in collision_cache:
            model_collision_path = (psp_mesh_root / relative).with_suffix(".pcl")
            try:
                collision_cache[mesh_key] = read_model_collision(model_collision_path)
            except FileNotFoundError:
                collision_cache[mesh_key] = None
        source_collision = collision_cache[mesh_key]
        if source_collision is not None:
            for triangle in source_collision:
                points = [transform_point(transform, tuple(triangle[i:i + 3]))
                          for i in (0, 3, 6)]
                cell_collision.append(tuple(value for point in points for value in point)
                                      + (int(reference.get("content_file_index", 0)),
                                         int(reference["reference_number"])))
        else:
            # Old converted assets lack PCL1, and some meshes have no NIF collision.
            for source_batch in mesh_cache[mesh_key]:
                positions = source_batch["positions"]
                indices = source_batch["indices"]
                for offset in range(0, len(indices), 3):
                    points = [transform_point(transform, positions[indices[offset + i]])
                              for i in range(3)]
                    cell_collision.append(tuple(value for point in points for value in point)
                                          + (int(reference.get("content_file_index", 0)),
                                             int(reference["reference_number"])))
        reference_position = reference.get("position") or (0.0, 0.0, 0.0)
        spatial_x = math.floor(reference_position[0] / batch_grid_size)
        spatial_y = math.floor(reference_position[1] / batch_grid_size)
        for source_batch in mesh_cache[mesh_key]:
            key = (source_batch["texture"], source_batch["flags"],
                   source_batch["alpha_ref"], spatial_x, spatial_y)
            groups = batch_groups.setdefault(key, [])
            room = groups[-1] if groups else None
            count = len(source_batch["positions"])
            if room is None or len(room["positions"]) + count > 0xFFFF:
                room = {"texture": key[0], "flags": key[1], "alpha_ref": key[2],
                        "positions": [], "uv": [], "colors": [], "indices": []}
                groups.append(room)
            base = len(room["positions"])
            room["positions"].extend(transform_point(transform, point)
                                     for point in source_batch["positions"])
            room["uv"].extend(source_batch["uv"])
            room["colors"].extend(source_batch["colors"])
            room["indices"].extend(base + index for index in source_batch["indices"])
        placed += 1

    flattened = [batch for groups in batch_groups.values() for batch in groups]
    if extra_batches:
        flattened.extend(extra_batches)
    if extra_collision:
        cell_collision.extend(extra_collision)
    if not flattened:
        raise ConversionError("cell has no converted geometry")
    vertices_total = sum(len(batch["positions"]) for batch in flattened)
    triangles_total = sum(len(batch["indices"]) // 3 for batch in flattened)
    write_mesh(output_path, flattened)
    write_actor_instances(output_path.with_suffix(".act"), actor_instances)
    write_nif_references(output_path.with_suffix(".nri"),
                         manifest.get("references", []))
    pathgrid_path = output_path.with_suffix(".pgr")
    if manifest.get("pathgrid") is not None:
        write_pathgrid(pathgrid_path, manifest["pathgrid"])
    else:
        pathgrid_path.unlink(missing_ok=True)
    floor_grid_path = collision_path or output_path.with_suffix(".pfc")
    water_level = (float(manifest["water_level"])
                   if manifest.get("has_water") else None)
    collision_triangles, _bucket_references = write_collision_grid(
        floor_grid_path, cell_collision, water_level)
    return placed, without_mesh, vertices_total, triangles_total, collision_triangles


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path, help="manifest from build_cell_assets.py")
    parser.add_argument("--output", type=Path, help="default: <manifest directory>/psp/cell.pms")
    parser.add_argument("--collision-output", type=Path,
                        help="default: same path as --output with .pfc extension")
    parser.add_argument("--batch-grid-size", type=float, default=MESH_BATCH_GRID_SIZE,
                        help="static mesh batching chunk size in world units (default: %(default)s)")
    args = parser.parse_args()
    output = args.output or args.manifest.parent / "psp" / "cell.pms"
    try:
        placed, skipped, vertices, triangles, floors = bake_cell(
            args.manifest, output, args.collision_output,
            batch_grid_size=args.batch_grid_size)
    except (OSError, ValueError, ConversionError, struct.error) as error:
        print(f"Cell mesh build failed: {error}", file=sys.stderr)
        return 1
    actor_count = struct.unpack_from("<I", output.with_suffix(".act").read_bytes(), 8)[0]
    print(f"Placed meshes: {placed}; dynamic actor instances: {actor_count}; "
          f"references without converted geometry: {skipped}")
    print(f"World-space geometry: {vertices} vertices / {triangles} triangles")
    print(f"Collision: {floors} triangles in 128-unit grid")
    print(f"Batches: {struct.unpack_from('<H', output.read_bytes(), 6)[0]}")
    print(f"Output: {output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
