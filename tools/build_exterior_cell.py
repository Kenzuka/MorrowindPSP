#!/usr/bin/env python3
"""Convert one Morrowind LAND/CELL exterior grid into PSP PMS1/PFC1 packages."""

from __future__ import annotations

import argparse
import json
import struct
import sys
from collections import OrderedDict
from pathlib import Path

from bsa_archive import BSAArchive, BSAFormatError
from build_cell_assets import extract_asset, make_manifest, slug
from build_cell_mesh import bake_cell
from convert_nif import ConversionError, write_mesh
from convert_texture import TextureError, convert_texture
from inspect_esm import ESMFormatError, find_esm, iter_records

SUBRECORD = struct.Struct("<4sI")
CELL_SIZE = 8192.0
GRID_SIDE = 65
TILE_SIDE = 4
TILE_COUNT = 16
QUAD_SIZE = CELL_SIZE / (GRID_SIDE - 1)
DEFAULT_LAND_TEXTURE = "textures\\_land_default.dds"
PMS_FLAG_LAND = 2048


def read_subrecords(stream, size: int):
    remaining = size
    while remaining:
        header = stream.read(SUBRECORD.size)
        if len(header) != SUBRECORD.size:
            raise ESMFormatError("Truncated subrecord header")
        tag, length = SUBRECORD.unpack(header)
        remaining -= SUBRECORD.size
        if length > remaining:
            raise ESMFormatError(f"Subrecord {tag!r} exceeds its record")
        value = stream.read(length)
        if len(value) != length:
            raise ESMFormatError(f"Truncated subrecord {tag!r}")
        remaining -= length
        yield tag, value


def load_exterior_records(esm_path: Path, grid_x: int, grid_y: int,
                         use_load_order: bool = False):
    if use_load_order:
        from mwfiles import load_db

        database = load_db()
        if (grid_x, grid_y) not in database["CELL"]:
            raise ConversionError(f"CELL grid {grid_x},{grid_y} is absent from the content load order")
        record = database["LAND"].get((grid_x, grid_y))
        if record is None or record.get("VHGT") is None:
            raise ConversionError(f"LAND height data for grid {grid_x},{grid_y} is absent")
        return ({tag.encode("ascii"): value for tag, value in record.subs},
                database["LTEX"])

    land = None
    land_textures: dict[int, str] = {}
    exterior_cell = False
    with esm_path.open("rb") as stream:
        for record_type, offset, record_size, _flags in iter_records(esm_path):
            if record_type == b"CELL":
                stream.seek(offset + 16)
                data = None
                for tag, value in read_subrecords(stream, record_size):
                    if tag == b"DATA" and len(value) == 12:
                        data = value
                        break
                if data is not None:
                    flags, x, y = struct.unpack("<Iii", data)
                    exterior_cell |= bool(flags & 2 and (x, y) == (grid_x, grid_y))
            elif record_type == b"LTEX":
                stream.seek(offset + 16)
                texture_id = None
                texture_name = None
                for tag, value in read_subrecords(stream, record_size):
                    if tag == b"INTV" and len(value) == 4:
                        texture_id = struct.unpack("<i", value)[0]
                    elif tag == b"DATA":
                        texture_name = value.split(b"\0", 1)[0].decode("cp1252")
                if texture_id is not None and texture_name:
                    land_textures[texture_id] = texture_name
            elif record_type == b"LAND":
                stream.seek(offset + 16)
                fields = {}
                for tag, value in read_subrecords(stream, record_size):
                    fields[tag] = value
                intv = fields.get(b"INTV", b"")
                if len(intv) == 8 and struct.unpack("<ii", intv) == (grid_x, grid_y):
                    land = fields
    if not exterior_cell:
        raise ConversionError(f"CELL grid {grid_x},{grid_y} is absent from the ESM")
    if land is None or b"VHGT" not in land:
        raise ConversionError(f"LAND height data for grid {grid_x},{grid_y} is absent")
    return land, land_textures


def decode_land(land: dict[bytes, bytes]):
    height_data = land[b"VHGT"]
    expected_height_bytes = 4 + GRID_SIDE * GRID_SIDE
    if len(height_data) < expected_height_bytes:
        raise ConversionError(f"VHGT has {len(height_data)} bytes; needs at least {expected_height_bytes}")
    base = struct.unpack_from("<f", height_data)[0]
    deltas = struct.unpack_from(f"<{GRID_SIDE * GRID_SIDE}b", height_data, 4)
    heights = [[0.0] * GRID_SIDE for _ in range(GRID_SIDE)]
    cursor = 0
    previous_row_start = base
    for y in range(GRID_SIDE):
        previous = previous_row_start
        for x in range(GRID_SIDE):
            previous += deltas[cursor] * 8.0
            heights[y][x] = previous
            cursor += 1
        previous_row_start = heights[y][0]

    colors_raw = land.get(b"VCLR")
    if colors_raw is not None and len(colors_raw) != GRID_SIDE * GRID_SIDE * 3:
        raise ConversionError("VCLR does not contain 65x65 RGB vertex colors")
    colors = []
    if colors_raw is None:
        colors = [(0.8, 0.8, 0.8)] * (GRID_SIDE * GRID_SIDE)
    else:
        colors = [tuple(component / 255.0 * 0.8 for component in colors_raw[i:i + 3])
                  for i in range(0, len(colors_raw), 3)]

    raw_textures = land.get(b"VTEX")
    if raw_textures is not None and len(raw_textures) != TILE_COUNT * TILE_COUNT * 2:
        raise ConversionError("VTEX does not contain 16x16 texture indices")
    tile_values = [0] * (TILE_COUNT * TILE_COUNT)
    if raw_textures is not None:
        values = struct.unpack(f"<{TILE_COUNT * TILE_COUNT}H", raw_textures)
        cursor = 0
        for block_y in range(4):
            for block_x in range(4):
                for inner_y in range(4):
                    for inner_x in range(4):
                        y = block_y * 4 + inner_y
                        x = block_x * 4 + inner_x
                        tile_values[y * TILE_COUNT + x] = values[cursor]
                        cursor += 1
    return heights, colors, tile_values


def land_texture_name(value: int, ltex: dict[int, str]) -> str:
    name = ltex.get(value - 1, "") if value else ""
    if not name:
        return DEFAULT_LAND_TEXTURE
    name = name.replace("/", "\\").strip("\\")
    if not name.casefold().startswith("textures\\"):
        name = "textures\\" + name
    path = Path(name)
    return str(path.with_suffix(".dds")).replace("/", "\\")


def make_batches(grid_x: int, grid_y: int, heights, colors,
                 tile_values: list[int], ltex: dict[int, str]):
    groups: OrderedDict[str, dict] = OrderedDict()
    collision = []
    for tile_y in range(TILE_COUNT):
        for tile_x in range(TILE_COUNT):
            value = tile_values[tile_y * TILE_COUNT + tile_x]
            texture = str(Path(land_texture_name(value, ltex)).with_suffix(".ptx")).casefold()
            texture = texture.replace("/", "\\").casefold()
            batch = groups.setdefault(texture, {"texture": texture, "flags": 0,
                "alpha_ref": 0, "positions": [], "uv": [], "colors": [], "indices": []})
            base_index = len(batch["positions"])
            for local_y in range(TILE_SIDE + 1):
                y = tile_y * TILE_SIDE + local_y
                for local_x in range(TILE_SIDE + 1):
                    x = tile_x * TILE_SIDE + local_x
                    batch["positions"].append((grid_x * CELL_SIZE + x * QUAD_SIZE,
                                               grid_y * CELL_SIZE + y * QUAD_SIZE,
                                               heights[y][x]))
                    batch["uv"].append((local_x / TILE_SIDE, local_y / TILE_SIDE))
                    batch["colors"].append((*colors[y * GRID_SIDE + x], 1.0))
            for local_y in range(TILE_SIDE):
                for local_x in range(TILE_SIDE):
                    a = base_index + local_y * (TILE_SIDE + 1) + local_x
                    # Preserve the Morrowind grid's upward-facing winding after the PSP axis swap.
                    batch["indices"].extend((a, a + 1, a + TILE_SIDE + 2,
                                             a, a + TILE_SIDE + 2, a + TILE_SIDE + 1))
                    points = [batch["positions"][i] for i in
                              (a, a + 1, a + TILE_SIDE + 2, a + TILE_SIDE + 1)]
                    collision.append((*points[0], *points[1], *points[2]))
                    collision.append((*points[0], *points[2], *points[3]))
    return list(groups.values()), collision


def convert(grid_x: int, grid_y: int, esm_path: Path, archives: list[Path],
            output_dir: Path, encoding: str, plugins: tuple[str, ...] = (),
            tribunal: bool = False, bloodmoon: bool = False,
            overlays: tuple[Path, ...] = ()):
    manifest = make_manifest(esm_path, archives,
                             f"Exterior {grid_x},{grid_y}", output_dir,
                             encoding, (grid_x, grid_y), plugins, tribunal,
                             bloodmoon, overlays)
    land, ltex = load_exterior_records(
        esm_path, grid_x, grid_y,
        use_load_order=bool(plugins or tribunal or bloodmoon))
    heights, colors, tile_values = decode_land(land)
    psp_dir = output_dir / "psp"
    psp_dir.mkdir(parents=True, exist_ok=True)
    terrain_batches, terrain_collision = make_batches(
        grid_x, grid_y, heights, colors, tile_values, ltex)
    for batch in terrain_batches:
        batch["flags"] |= PMS_FLAG_LAND

    bsa_archives = [(BSAArchive(path, encoding), path) for path in archives]
    texture_root = psp_dir / "textures"
    textures = {}
    texture_sources = {}
    missing = []
    for package_texture in sorted({batch["texture"] for batch in terrain_batches}):
        texture = str(Path(package_texture).with_suffix(".dds")).replace("/", "\\")
        relative_texture = Path(package_texture.replace("\\", "/")).relative_to("textures")
        target = texture_root / relative_texture
        if target.is_file():
            textures[package_texture] = str(target.relative_to(texture_root).as_posix())
            continue
        asset = extract_asset(bsa_archives, texture, output_dir / "assets",
                              esm_path.parent, overlays)
        if asset["status"] != "extracted":
            missing.append(texture)
            continue
        source = Path(str(asset["output"]))
        target.parent.mkdir(parents=True, exist_ok=True)
        convert_texture(source, target)
        textures[package_texture] = str(target.relative_to(texture_root).as_posix())
        texture_sources[package_texture] = asset["source"]

    mesh_path = psp_dir / "cell.pms"
    placed, without_mesh, vertices, triangles, collision_count = bake_cell(
        output_dir / "manifest.json", mesh_path, psp_dir / "cell.pfc",
        extra_batches=terrain_batches, extra_collision=terrain_collision)
    manifest.update({
        "land_vertices": GRID_SIDE * GRID_SIDE,
        "land_tiles": TILE_COUNT * TILE_COUNT,
        "terrain_batches": len(terrain_batches),
        "terrain_triangles": sum(len(batch["indices"]) // 3 for batch in terrain_batches),
        "terrain_collision_triangles": len(terrain_collision),
        "collision_triangles": collision_count,
        "converted_land_textures": len(textures),
        "land_texture_sources": texture_sources,
        "missing_land_textures": missing,
        "land_textures": textures,
        "baked_placed_meshes": placed,
        "references_without_mesh": without_mesh,
        "world_vertices": vertices,
        "world_triangles": triangles,
    })
    (output_dir / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="Morrowind install or Data Files directory")
    parser.add_argument("grid_x", type=int)
    parser.add_argument("grid_y", type=int)
    parser.add_argument("--output-dir", type=Path,
                        help="default: build/cell-assets/<exterior-cell-slug>")
    parser.add_argument("--encoding", default="cp1252")
    parser.add_argument("--plugin", action="append", default=[], metavar="FILE.ESP",
                        help="enabled plugin in load order; repeat in OpenMW content-list order")
    parser.add_argument("--tribunal", action="store_true")
    parser.add_argument("--bloodmoon", action="store_true")
    parser.add_argument("--overlay", action="append", type=Path, default=[], metavar="DATA_DIR",
                        help="loose-file data directory; repeat from lower to higher priority")
    parser.add_argument("--archive", action="append", type=Path, default=[], metavar="BSA",
                        help="additional fallback archive; repeat from lower to higher priority")
    args = parser.parse_args()
    try:
        esm_path = find_esm(args.path)
        data_dir = esm_path.parent
        archive_names = ("Morrowind.bsa", "Tribunal.bsa", "Bloodmoon.bsa")
        archives = [data_dir / name for name in archive_names
                    if (data_dir / name).is_file()] + args.archive
        if not archives:
            raise FileNotFoundError(f"No supported BSA archives found under {data_dir}")
        cell_name = f"Exterior {args.grid_x},{args.grid_y}"
        output = args.output_dir or Path("build/cell-assets") / slug(cell_name)
        result = convert(args.grid_x, args.grid_y, esm_path, archives, output,
                         args.encoding, tuple(args.plugin), args.tribunal,
                         args.bloodmoon, tuple(args.overlay))
    except (OSError, ValueError, ESMFormatError, BSAFormatError, TextureError,
            ConversionError, struct.error) as error:
        print(f"Exterior terrain build failed: {error}", file=sys.stderr)
        return 1
    print(f"Cell: {result['cell']}; references: {result['placed_references']}")
    print(f"Terrain: {result['terrain_triangles']} triangles; total: {result['world_triangles']}")
    print(f"Baked placements: {result['baked_placed_meshes']}; without mesh: {result['references_without_mesh']}")
    print(f"Collision: {result['collision_triangles']} triangles")
    print(f"Land textures converted: {result['converted_land_textures']}; missing: {len(result['missing_land_textures'])}")
    print(f"Output: {args.output_dir or Path('build/cell-assets') / slug(f'Exterior {args.grid_x},{args.grid_y}')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
