#!/usr/bin/env python3
"""Convert static Morrowind NIF 4.0.0.2 meshes to the PSP PMS1 format."""

from __future__ import annotations

import argparse
import struct
import sys
from collections import OrderedDict
from pathlib import Path
from typing import Any

from vendor.mw3ds_nif import Nif, NifError
from convert_texture import texture_ptx_path

FORMAT_HEADER = struct.Struct("<4sHHII")
BATCH_HEADER = struct.Struct("<HHIIHH10f")
VERTEX = struct.Struct("<5h4BH")
PMS_MAGIC = b"PMS1"
PMS_VERSION = 2

FLAG_BLEND = 1
FLAG_ALPHA_TEST = 2
FLAG_TWO_SIDED = 4
FLAG_CLAMP_S = 8
FLAG_FRONT_CLOCKWISE = 16
FLAG_CLAMP_T = 256
FLAG_ADDITIVE = 512
COLLISION_HEADER = struct.Struct("<4sHHI")
COLLISION_TRIANGLE = struct.Struct("<9f")


class ConversionError(Exception):
    pass


def normalize_pms_flags(flags: int, version: int) -> int:
    """Translate PMS v1's clamp-both bit to the v2 per-axis representation."""
    if version == 1 and flags & FLAG_CLAMP_S:
        return flags | FLAG_CLAMP_T
    return flags


def matrix_identity() -> list[list[float]]:
    return [[1.0, 0.0, 0.0, 0.0],
            [0.0, 1.0, 0.0, 0.0],
            [0.0, 0.0, 1.0, 0.0],
            [0.0, 0.0, 0.0, 1.0]]


def matrix_multiply(a: list[list[float]], b: list[list[float]]) -> list[list[float]]:
    return [[sum(a[row][k] * b[k][column] for k in range(4))
             for column in range(4)] for row in range(4)]


def visible_nif_children(block: dict[str, Any]) -> list[int]:
    """Match MW3DS NIF traversal for switch and LOD nodes."""
    children = block.get("children", [])
    if block.get("type") == "NiSwitchNode":
        index = block.get("switch_index", 0)
        return children[index:index + 1] if index < len(children) else []
    if block.get("type") == "NiLODNode":
        return children[:1]
    return children


def block_transform(block: dict[str, Any]) -> list[list[float]]:
    transform = matrix_identity()
    if "rotation" not in block:
        return transform
    rotation = block["rotation"]
    scale = block["scale"]
    for row in range(3):
        for column in range(3):
            transform[row][column] = rotation[row * 3 + column] * scale
        transform[row][3] = block["translation"][row]
    return transform


def transform_point(matrix: list[list[float]], point: tuple[float, float, float]) -> tuple[float, float, float]:
    return tuple(sum(matrix[row][column] * point[column] for column in range(3))
                 + matrix[row][3] for row in range(3))


def strip_triangles(strips: list[tuple[int, ...]]) -> list[int]:
    triangles: list[int] = []
    for strip in strips:
        for i in range(len(strip) - 2):
            a, b, c = strip[i:i + 3]
            if i & 1:
                a, b = b, a
            if a != b and b != c and a != c:
                triangles.extend((a, b, c))
    return triangles


def texture_and_flags(nif: Nif, properties: list[dict[str, Any]]) -> tuple[str, int, int]:
    texture = ""
    flags = 0
    alpha_reference = 0
    for prop in properties:
        if prop["type"] == "NiTexturingProperty" and prop.get("textures"):
            descriptor = prop["textures"][0]
            if descriptor:
                source = nif.get(descriptor["source"])
                if source and source.get("file"):
                    texture = source["file"].replace("/", "\\").strip()
                    if not texture.casefold().startswith("textures\\"):
                        texture = "textures\\" + texture.lstrip("\\")
                    texture = str(texture_ptx_path(texture)).replace("/", "\\").casefold()
                clamp_mode = descriptor["clamp"]
                # NiTexturingProperty stores wrap independently: bit 1 is T,
                # bit 2 is S. OpenMW applies each axis separately.
                if (clamp_mode & 2) == 0:
                    flags |= FLAG_CLAMP_S
                if (clamp_mode & 1) == 0:
                    flags |= FLAG_CLAMP_T
        elif prop["type"] == "NiAlphaProperty":
            alpha_flags = prop.get("flags", 0)
            if alpha_flags & 1:
                flags |= FLAG_BLEND
                # OpenMW's NiAlphaProperty destination factor occupies bits 5-8.
                # The PSP path supports Morrowind's common GL_ONE destination
                # with GU_FIX(white); ordinary shapes use GL_ONE_MINUS_SRC_ALPHA.
                if (alpha_flags >> 5) & 0xF == 0:
                    flags |= FLAG_ADDITIVE
            if alpha_flags & 0x200:
                flags |= FLAG_ALPHA_TEST
                alpha_reference = prop.get("threshold", 0)
        elif prop["type"] == "NiStencilProperty":
            # Match OpenMW's NiStencilProperty::DrawMode handling. A NIF can
            # request clockwise winding independently of two-sided drawing.
            flags &= ~(FLAG_TWO_SIDED | FLAG_FRONT_CLOCKWISE)
            if prop.get("draw_mode") == 3:
                flags |= FLAG_TWO_SIDED
            elif prop.get("draw_mode") == 2:
                flags |= FLAG_FRONT_CLOCKWISE
    return texture, flags, alpha_reference


def vertex_colors(data: dict[str, Any], material: dict[str, Any] | None) -> list[tuple[float, float, float, float]]:
    if data.get("colors"):
        values = data["colors"]
        return [tuple(values[i:i + 4]) for i in range(0, len(values), 4)]
    diffuse = material.get("diffuse", (1.0, 1.0, 1.0)) if material else (1.0, 1.0, 1.0)
    alpha = material.get("alpha", 1.0) if material else 1.0
    return [(diffuse[0], diffuse[1], diffuse[2], alpha)] * data["num_vertices"]


def collect_batches(nif: Nif) -> tuple[list[dict[str, Any]], int]:
    batches: OrderedDict[tuple[str, int, int], dict[str, Any]] = OrderedDict()
    skipped_skinned = 0

    def walk(index: int, parent: list[list[float]], inherited: list[dict[str, Any]]) -> None:
        nonlocal skipped_skinned
        block = nif.get(index)
        if block is None or block["type"] == "RootCollisionNode":
            return
        if block.get("flags", 0) & 1:
            return
        world = matrix_multiply(parent, block_transform(block))
        properties = inherited + [p for p in (nif.get(i) for i in block.get("properties", [])) if p]
        if block["type"] in ("NiTriShape", "NiTriStrips"):
            if block.get("skin", -1) != -1:
                skipped_skinned += 1
            else:
                data = nif.get(block.get("data", -1))
                if data and data.get("vertices"):
                    vertices = data["vertices"]
                    count = data["num_vertices"]
                    positions = [transform_point(world, tuple(vertices[i:i + 3]))
                                 for i in range(0, count * 3, 3)]
                    uv_sets = data.get("uv_sets", [])
                    if uv_sets:
                        uv = [tuple(uv_sets[0][i:i + 2]) for i in range(0, count * 2, 2)]
                    else:
                        uv = [(0.0, 0.0)] * count
                    material = next((p for p in reversed(properties)
                                     if p["type"] == "NiMaterialProperty"), None)
                    colors = vertex_colors(data, material)
                    texture, flags, alpha_ref = texture_and_flags(nif, properties)
                    key = (texture, flags, alpha_ref)
                    batch = batches.setdefault(key, {"texture": texture, "flags": flags,
                        "alpha_ref": alpha_ref, "positions": [], "uv": [], "colors": [], "indices": []})
                    base_index = len(batch["positions"])
                    batch["positions"].extend(positions)
                    batch["uv"].extend(uv)
                    batch["colors"].extend(colors)
                    if "triangles" in data:
                        indices = list(data["triangles"])
                    else:
                        indices = strip_triangles(data.get("strips", []))
                    if len(indices) % 3 or any(i >= count for i in indices):
                        raise ConversionError(f"invalid triangle indices in shape {block['name']!r}")
                    batch["indices"].extend(base_index + i for i in indices)

        for child in visible_nif_children(block):
            walk(child, world, properties)

    for root in nif.roots:
        walk(root, matrix_identity(), [])
    return list(batches.values()), skipped_skinned


def collect_collision_triangles(nif: Nif) -> tuple[list[tuple[float, ...]], bool]:
    """Collect NIF collision shapes, preferring the hidden RootCollisionNode tree.

    This follows MW3DS's collision source selection and node-space transforms.
    Static visible shapes are the fallback for models with no collision tree.
    """
    collision_roots = [index for index, block in enumerate(nif.blocks)
                       if block["type"] == "RootCollisionNode"]
    has_root_collision = bool(collision_roots)
    for root_index in nif.roots:
        root = nif.get(root_index)
        extra = nif.get(root.get("extra", -1)) if root else None
        while extra:
            if (extra["type"] == "NiStringExtraData"
                    and extra.get("string", "").upper().startswith("NC")):
                return [], has_root_collision
            extra = nif.get(extra.get("next_extra", -1))
    parents: dict[int, int] = {}
    for parent_index, block in enumerate(nif.blocks):
        for child in block.get("children", []):
            parents[child] = parent_index

    triangles: list[tuple[float, ...]] = []

    def add_shape(block: dict[str, Any], world: list[list[float]]) -> None:
        if block["type"] not in ("NiTriShape", "NiTriStrips") or block.get("skin", -1) != -1:
            return
        if not has_root_collision and block.get("name", "").casefold().startswith(
                ("tri editormarker", "tri shadow", "shadow")):
            return
        data = nif.get(block.get("data", -1))
        if not data or not data.get("vertices"):
            return
        indices = list(data["triangles"]) if "triangles" in data else strip_triangles(data.get("strips", []))
        count = data["num_vertices"]
        if len(indices) % 3 or any(index >= count for index in indices):
            raise ConversionError(f"invalid collision triangle indices in shape {block.get('name', '')!r}")
        vertices = [transform_point(world, tuple(data["vertices"][i:i + 3]))
                    for i in range(0, count * 3, 3)]
        for offset in range(0, len(indices), 3):
            triangles.append(tuple(component for index in indices[offset:offset + 3]
                                   for component in vertices[index]))

    def world_to(index: int) -> list[list[float]]:
        chain = []
        current: int | None = index
        while current is not None:
            chain.append(current)
            current = parents.get(current)
        result = matrix_identity()
        for node_index in reversed(chain):
            result = matrix_multiply(result, block_transform(nif.get(node_index)))
        return result

    def walk(index: int, parent: list[list[float]], include_hidden: bool) -> None:
        block = nif.get(index)
        if block is None:
            return
        if not include_hidden and block.get("flags", 0) & 1:
            return
        world = matrix_multiply(parent, block_transform(block))
        add_shape(block, world)
        for child in visible_nif_children(block):
            walk(child, world, include_hidden)

    if has_root_collision:
        # Collision flags and render visibility do not hide RootCollisionNode shapes.
        for root_index in collision_roots:
            parent_world = world_to(parents[root_index]) if root_index in parents else matrix_identity()
            walk(root_index, parent_world, True)
    else:
        for root_index in nif.roots:
            root = nif.get(root_index)
            if root is None or root["type"] == "RootCollisionNode":
                continue
            walk(root_index, matrix_identity(), False)

    return triangles, has_root_collision


def write_collision(path: Path, triangles: list[tuple[float, ...]],
                    has_root_collision: bool) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(path.suffix + ".tmp")
    with temporary.open("wb") as output:
        output.write(COLLISION_HEADER.pack(b"PCL1", 1, int(has_root_collision), len(triangles)))
        for triangle in triangles:
            output.write(COLLISION_TRIANGLE.pack(*triangle))
    temporary.replace(path)


def quantize(values: list[tuple[float, ...]]) -> tuple[tuple[float, ...], tuple[float, ...], list[tuple[int, ...]]]:
    dimensions = len(values[0])
    minima = tuple(min(v[i] for v in values) for i in range(dimensions))
    maxima = tuple(max(v[i] for v in values) for i in range(dimensions))
    scales = tuple((maxima[i] - minima[i]) / 32767.0 if maxima[i] != minima[i] else 1.0
                   for i in range(dimensions))
    packed = [tuple(max(-32768, min(32767, round((v[i] - minima[i]) / scales[i])))
                    for i in range(dimensions)) for v in values]
    return minima, scales, packed


def write_mesh(path: Path, batches: list[dict[str, Any]]) -> None:
    total_vertices = sum(len(batch["positions"]) for batch in batches)
    total_indices = sum(len(batch["indices"]) for batch in batches)
    if total_vertices > 0xFFFFFFFF or total_indices > 0xFFFFFFFF or len(batches) > 0xFFFF:
        raise ConversionError("mesh exceeds PMS1 format limits")

    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_suffix(path.suffix + ".tmp")
    with temporary.open("wb") as output:
        output.write(FORMAT_HEADER.pack(PMS_MAGIC, PMS_VERSION, len(batches),
                                        total_vertices, total_indices))
        for batch in batches:
            vertices = len(batch["positions"])
            indices = batch["indices"]
            if vertices > 0xFFFF or any(i > 0xFFFF for i in indices):
                raise ConversionError("a PMS1 texture batch exceeds 16-bit indexing")
            texture = batch["texture"].encode("utf-8")
            if len(texture) > 0xFFFF:
                raise ConversionError("texture path is too long")
            pos_min, pos_scale, pos_q = quantize(batch["positions"])
            uv_min, uv_scale, uv_q = quantize(batch["uv"])
            output.write(BATCH_HEADER.pack(len(texture), batch["flags"], vertices, len(indices),
                batch.get("alpha_ref", 0), 0,
                *(pos_min + pos_scale + uv_min + uv_scale)))
            output.write(texture)
            output.write(b"\0" * ((-len(texture)) & 3))
            for position, uv, color in zip(pos_q, uv_q, batch["colors"]):
                rgba = bytes(max(0, min(255, round(component * 255.0))) for component in color)
                output.write(VERTEX.pack(*(position + uv), *rgba, 0))
            if indices:
                output.write(struct.pack(f"<{len(indices)}H", *indices))
                padding = (-len(indices) * 2) & 3
                if padding:
                    output.write(b"\0" * padding)
    temporary.replace(path)


def convert_file(source: Path, root: Path, output_root: Path) -> tuple[int, int, int]:
    try:
        nif = Nif(source.read_bytes())
    except (OSError, NifError) as error:
        raise ConversionError(f"{source}: {error}") from error
    batches, skipped_skinned = collect_batches(nif)
    if not batches:
        raise ConversionError(f"{source}: no supported static triangle geometry")
    relative = source.relative_to(root).with_suffix(".pms")
    destination = output_root / relative
    write_mesh(destination, batches)
    collision_triangles, has_root_collision = collect_collision_triangles(nif)
    write_collision(destination.with_suffix(".pcl"), collision_triangles, has_root_collision)
    return sum(len(batch["positions"]) for batch in batches), \
        sum(len(batch["indices"]) // 3 for batch in batches), skipped_skinned


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="a NIF file or directory of extracted NIFs")
    parser.add_argument("--output-dir", type=Path, default=Path("build/psp-meshes"))
    args = parser.parse_args()
    root = args.path if args.path.is_dir() else args.path.parent
    files = sorted(root.rglob("*.nif")) if args.path.is_dir() else [args.path]
    if not files:
        print(f"No NIF files found under {args.path}", file=sys.stderr)
        return 2

    converted = vertices = triangles = skipped = failed = 0
    for source in files:
        try:
            nvertices, ntriangles, nskipped = convert_file(source, root, args.output_dir)
            converted += 1
            vertices += nvertices
            triangles += ntriangles
            skipped += nskipped
        except ConversionError as error:
            failed += 1
            print(error, file=sys.stderr)

    print(f"NIF files: {len(files)}")
    print(f"Converted: {converted}; failed: {failed}")
    print(f"Static vertices: {vertices}; triangles: {triangles}")
    print(f"Skinned shapes skipped: {skipped}")
    print(f"Output: {args.output_dir}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
