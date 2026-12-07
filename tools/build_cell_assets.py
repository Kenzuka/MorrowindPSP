#!/usr/bin/env python3
"""Resolve one ESM cell's placed references to NIFs in the user's BSAs."""

from __future__ import annotations

import argparse
import json
import os
import re
import struct
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Iterator

from bsa_archive import BSAArchive, BSAEntry, BSAFormatError, safe_asset_path
from build_cell_actors import build_actor_batches
from convert_nif import ConversionError, convert_file, write_mesh
from convert_texture import TextureError, convert_texture, texture_ptx_path
from inspect_esm import ESMFormatError, find_esm, iter_records

TOP_RECORD_HEADER_SIZE = 16
SUBRECORD_HEADER = struct.Struct("<4sI")
CELL_DATA = struct.Struct("<iii")
CELL_REF_DATA = struct.Struct("<6f")
NIF_TEXTURE = re.compile(
    rb"[A-Za-z0-9_ .\\/()-]{1,160}\.(?:tga|dds|bmp|png)", re.IGNORECASE
)
PICKUP_RECORD_TAGS = {
    b"ALCH", b"APPA", b"ARMO", b"BOOK", b"CLOT", b"INGR", b"LIGH",
    b"LOCK", b"MISC", b"PROB", b"REPA", b"WEAP",
}


@dataclass
class CellReference:
    object_id: str
    reference_number: int
    content_file_index: int
    position: tuple[float, float, float] | None
    rotation: tuple[float, float, float] | None
    deleted: bool
    moved: bool
    scale: float
    teleport_cell: str | None = None
    teleport_position: tuple[float, float, float] | None = None
    teleport_rotation: tuple[float, float, float] | None = None


def decode_string(raw: bytes) -> str:
    return raw.rstrip(b"\0").decode("cp1252")


def iter_subrecords(stream, record_size: int) -> Iterator[tuple[bytes, bytes]]:
    remaining = record_size
    while remaining >= SUBRECORD_HEADER.size:
        header = stream.read(SUBRECORD_HEADER.size)
        if len(header) != SUBRECORD_HEADER.size:
            raise ESMFormatError("Truncated ESM subrecord header")
        tag, size = SUBRECORD_HEADER.unpack(header)
        remaining -= SUBRECORD_HEADER.size
        if size > remaining:
            raise ESMFormatError(f"Subrecord {tag!r} exceeds its top-level record")
        value = stream.read(size)
        if len(value) != size:
            raise ESMFormatError(f"Truncated ESM subrecord {tag!r}")
        remaining -= size
        yield tag, value
    if remaining:
        raise ESMFormatError("Record ends with an incomplete subrecord header")


def read_record_fields(stream, offset: int, record_size: int) -> tuple[str, str]:
    stream.seek(offset + TOP_RECORD_HEADER_SIZE)
    name = ""
    model = ""
    for tag, value in iter_subrecords(stream, record_size):
        if tag == b"NAME":
            name = decode_string(value)
        elif tag == b"MODL":
            model = decode_string(value)
    return name, model


def resolve_cell(esm_path: Path, target_name: str | None = None,
                 target_grid: tuple[int, int] | None = None,
                 use_load_order: bool = False,
                 cell_metadata: dict[str, object] | None = None):
    if use_load_order:
        return resolve_cell_from_mw3ds(esm_path.parent.parent, target_name,
                                       target_grid, cell_metadata)
    cell_entry = None
    cell_name = ""
    cell_flags = 0
    cell_grid = (0, 0)
    definitions: dict[str, tuple[str, str, bytes]] = {}

    with esm_path.open("rb") as esm:
        for tag, offset, record_size, _flags in iter_records(esm_path):
            if tag == b"CELL":
                esm.seek(offset + TOP_RECORD_HEADER_SIZE)
                name = ""
                flags = None
                grid_x = grid_y = 0
                water_z = 0.0
                references: list[CellReference] = []
                current: CellReference | None = None
                moved_next = False

                def save_current() -> None:
                    if current is not None and current.object_id and not current.deleted:
                        references.append(current)

                for sub_tag, value in iter_subrecords(esm, record_size):
                    if sub_tag == b"NAME" and current is None:
                        name = decode_string(value)
                    elif sub_tag == b"DATA" and current is None and len(value) == CELL_DATA.size:
                        flags, grid_x, grid_y = CELL_DATA.unpack(value)
                    elif current is None and sub_tag == b"INTV" and len(value) == 4:
                        water_z = float(struct.unpack("<i", value)[0])
                    elif current is None and sub_tag == b"WHGT" and len(value) == 4:
                        water_z = struct.unpack("<f", value)[0]
                    elif sub_tag == b"MVRF":
                        save_current()
                        current = None
                        moved_next = True
                    elif sub_tag == b"FRMR":
                        save_current()
                        number = struct.unpack("<I", value)[0] if len(value) == 4 else 0
                        current = CellReference("", number, 0, None, None,
                                                False, moved_next, 1.0)
                        moved_next = False
                    elif current is not None and sub_tag == b"NAME":
                        current.object_id = decode_string(value)
                    elif current is not None and sub_tag == b"DATA":
                        if len(value) != CELL_REF_DATA.size:
                            raise ESMFormatError("CELL reference DATA must contain six floats")
                        values = CELL_REF_DATA.unpack(value)
                        current.position = values[:3]
                        current.rotation = values[3:]
                    elif current is not None and sub_tag == b"DELE":
                        current.deleted = True
                    elif current is not None and sub_tag == b"XSCL":
                        if len(value) != 4:
                            raise ESMFormatError("CELL reference XSCL must contain one float")
                        current.scale = struct.unpack("<f", value)[0]
                    elif current is not None and sub_tag == b"DNAM":
                        current.teleport_cell = decode_string(value)
                    elif current is not None and sub_tag == b"DODT":
                        if len(value) != CELL_REF_DATA.size:
                            raise ESMFormatError("CELL reference DODT must contain six floats")
                        values = CELL_REF_DATA.unpack(value)
                        current.teleport_position = values[:3]
                        current.teleport_rotation = values[3:]
                save_current()

                matches = (flags is not None and
                           ((target_grid is not None and flags & 2
                             and (grid_x, grid_y) == target_grid)
                            or (target_grid is None and flags & 1 and target_name is not None
                                and name.casefold() == target_name.casefold())))
                if matches:
                    cell_entry = (offset, record_size)
                    cell_name = (f"Exterior {grid_x},{grid_y}"
                                 if target_grid is not None else name)
                    cell_flags = flags
                    cell_grid = (grid_x, grid_y)
                    selected_references = [ref for ref in references if not ref.moved]
                    if cell_metadata is not None:
                        cell_metadata["has_water"] = bool(flags & 2)
                        cell_metadata["water_level"] = water_z if flags & 2 else 0.0

            elif tag != b"TES3":
                name, model = read_record_fields(esm, offset, record_size)
                if name and model:
                    definitions[name.casefold()] = (name, model, tag)

    if cell_entry is None:
        if target_grid is not None:
            raise ESMFormatError(f"Exterior cell not found: {target_grid!r}")
        raise ESMFormatError(f"Interior cell not found: {target_name!r}")
    return cell_name, cell_flags, cell_grid, selected_references, definitions


def resolve_cell_from_mw3ds(install_dir: Path, target_name: str | None,
                            target_grid: tuple[int, int] | None,
                            cell_metadata: dict[str, object] | None = None):
    """Use MW3DS's OpenMW-compatible plugin merge for records and CELL references."""
    os.environ["MW3DS_MORROWIND_DIR"] = str(install_dir)
    from mwfiles import cell_refs as mw_cell_refs, read_game

    cell_name = ""
    cell_flags = 0
    cell_grid = (0, 0)
    water_z = 0.0
    selected_references: list[CellReference] | None = None
    definitions: dict[str, tuple[str, str, bytes]] = {}
    for record in read_game():
        if record.tag == "CELL":
            data = record.get("DATA")
            if data is None or len(data) != CELL_DATA.size:
                continue
            flags, grid_x, grid_y = struct.unpack("<Iii", data)
            name = record.zstr("NAME") or ""
            matches = ((target_grid is not None and flags & 2
                        and (grid_x, grid_y) == target_grid)
                       or (target_grid is None and flags & 1
                           and target_name is not None
                           and name.casefold() == target_name.casefold()))
            if matches:
                cell_name = (f"Exterior {grid_x},{grid_y}"
                             if target_grid is not None else name)
                cell_flags = flags
                cell_grid = (grid_x, grid_y)
                water_z = 0.0
                for sub_tag, value in record.subs:
                    if sub_tag == "FRMR":
                        break
                    if sub_tag == "INTV" and len(value) == 4:
                        water_z = float(struct.unpack("<i", value)[0])
                    elif sub_tag == "WHGT" and len(value) == 4:
                        water_z = struct.unpack("<f", value)[0]
                if cell_metadata is not None:
                    cell_metadata["has_water"] = bool(flags & 2)
                    cell_metadata["water_level"] = water_z if flags & 2 else 0.0
                selected_references = []
                for reference in mw_cell_refs(record):
                    # _merge() encodes OpenMW's stable CELL reference owner in
                    # the high byte and the owning file's local reference in
                    # the low 24 bits. Keep that pair intact in ACT1 instead
                    # of treating the merged value as a base-file reference.
                    merged_reference = reference["reference_number"]
                    selected_references.append(CellReference(
                        reference["id"], merged_reference & 0x00FFFFFF,
                        merged_reference >> 24,
                        reference["pos"], reference["rot"], False, False,
                        reference["scale"], reference.get("dest_cell"),
                        reference.get("dest", (None, None, None, None, None, None))[:3]
                            if reference.get("dest") else None,
                        reference.get("dest", (None, None, None, None, None, None))[3:]
                            if reference.get("dest") else None))
        elif record.tag != "TES3":
            name = record.id or ""
            model = record.zstr("MODL") or ""
            if name and model:
                definitions[name.casefold()] = (name, model,
                                                 record.tag.encode("ascii"))

    if selected_references is None:
        if target_grid is not None:
            raise ESMFormatError(f"Exterior cell not found: {target_grid!r}")
        raise ESMFormatError(f"Interior cell not found: {target_name!r}")
    return cell_name, cell_flags, cell_grid, selected_references, definitions


def resolve_pathgrid_from_mw3ds(cell_name: str, grid: tuple[int, int],
                                cell_flags: int) -> dict[str, object] | None:
    """Read the selected cell's PGRD using MW3DS's merged ESM record reader."""
    from mwfiles import read_game

    is_exterior = not bool(cell_flags & 1)
    for record in read_game({"PGRD"}):
        data = record.get("DATA") or b""
        if len(data) != 8:
            continue
        grid_x, grid_y = struct.unpack("<ii", data)
        name = record.zstr("NAME") or ""
        matches = ((is_exterior and (grid_x, grid_y) == grid)
                   or (not is_exterior and name.casefold() == cell_name.casefold()))
        if not matches:
            continue
        point_data = record.get("PGRP") or b""
        connection_data = record.get("PGRC") or b""
        return pathgrid_from_subrecords(point_data, connection_data,
                                        grid_x, grid_y, is_exterior, cell_name)
    return None


def pathgrid_from_subrecords(point_data: bytes, connection_data: bytes,
                             grid_x: int = 0, grid_y: int = 0,
                             is_exterior: bool = False,
                             cell_name: str = "cell") -> dict[str, object]:
    if len(point_data) % 16 or len(connection_data) % 4:
        raise ESMFormatError(f"{cell_name}: malformed PGRP/PGRC subrecords")
    raw_points = [struct.unpack_from("<3iBBH", point_data, offset)
                  for offset in range(0, len(point_data), 16)]
    raw_connections = (struct.unpack(
        f"<{len(connection_data) // 4}I", connection_data)
        if connection_data else ())
    expected_connections = sum(point[4] for point in raw_points)
    if expected_connections != len(raw_connections):
        raise ESMFormatError(f"{cell_name}: pathgrid connection counts do not match PGRC")
    points = []
    adjacency: list[set[int]] = [set() for _ in raw_points]
    cursor = 0
    for index, point in enumerate(raw_points):
        x, y, z, _flags, connection_count, _unknown = point
        if is_exterior:
            x += grid_x * 8192
            y += grid_y * 8192
        points.append((float(x), float(y), float(z)))
        for target in raw_connections[cursor:cursor + connection_count]:
            if target >= len(raw_points) or target == index:
                raise ESMFormatError(f"{cell_name}: invalid pathgrid link target")
            adjacency[index].add(target)
            adjacency[target].add(index)
        cursor += connection_count
    edges = [(source, target) for source, links in enumerate(adjacency)
             for target in sorted(links) if source < target]
    return {"points": points, "edges": edges}


def model_asset_path(model: str) -> str:
    normalized = model.replace("/", "\\").lstrip("\\")
    if not normalized.casefold().startswith("meshes\\"):
        normalized = "meshes\\" + normalized
    return normalized


def find_loose_asset(root: Path, asset_path: str) -> Path | None:
    """Resolve one game path without relying on the host filesystem's case rules."""
    try:
        relative = safe_asset_path(asset_path)
    except BSAFormatError:
        return None
    current = root
    for part in relative.parts:
        candidate = current / part
        if not candidate.exists() and current.is_dir():
            candidate = next((child for child in current.iterdir()
                              if child.name.casefold() == part.casefold()), candidate)
        current = candidate
    return current if current.is_file() else None


def texture_asset_paths(nif_path: Path) -> list[str]:
    data = nif_path.read_bytes()
    found: dict[str, str] = {}
    for match in NIF_TEXTURE.finditer(data):
        candidate = match.group(0).decode("ascii", "ignore").strip().replace("/", "\\")
        if not candidate:
            continue
        if not candidate.casefold().startswith("textures\\"):
            candidate = "textures\\" + candidate.lstrip("\\")
        found.setdefault(candidate.casefold(), candidate)
    return list(found.values())


def find_asset(archives: list[tuple[BSAArchive, Path]], asset_path: str,
               data_dir: Path | None = None,
               overlays: tuple[Path, ...] = ()):
    requested = asset_path.replace("/", "\\")
    candidates = [requested]
    if Path(requested).suffix.casefold() in {".tga", ".bmp"}:
        candidates.append(str(Path(requested).with_suffix(".dds")).replace("/", "\\"))

    for root in reversed(overlays):
        for candidate in candidates:
            loose = find_loose_asset(root, candidate)
            if loose is not None:
                return None, loose, None, candidate
    if data_dir is not None:
        for candidate in candidates:
            loose = find_loose_asset(data_dir, candidate)
            if loose is not None:
                return None, loose, None, candidate

    # Later fallback archives have priority, matching the game's archive load order.
    for archive, archive_path in reversed(archives):
        for candidate in candidates:
            entry = archive.find(candidate)
            if entry is not None:
                return archive, archive_path, entry, candidate
    return None


def extract_asset(archives: list[tuple[BSAArchive, Path]], asset_path: str,
                  output_assets: Path, data_dir: Path | None = None,
                  overlays: tuple[Path, ...] = ()) -> dict[str, object]:
    found = find_asset(archives, asset_path, data_dir, overlays)
    if found is None:
        return {"asset_path": asset_path.replace("\\", "/"),
                "status": "not-found-in-archives"}
    bsa, archive_path, entry, resolved_path = found
    asset_name = entry.name if entry is not None else resolved_path
    output_path = output_assets / safe_asset_path(asset_name)
    if bsa is None:
        output_path.parent.mkdir(parents=True, exist_ok=True)
        output_path.write_bytes(archive_path.read_bytes())
    else:
        bsa.extract(entry, output_path)
    return {
        "requested_asset_path": asset_path.replace("\\", "/"),
        "resolved_asset_path": resolved_path.replace("\\", "/"),
        "asset_path": asset_name.replace("\\", "/"),
        "source": f"loose:{archive_path}" if bsa is None else str(archive_path),
        "size": output_path.stat().st_size if entry is None else entry.size,
        "status": "extracted",
        "output": str(output_path),
    }


def make_manifest(esm_path: Path, archives: list[Path], cell_name: str | None,
                  output_dir: Path, encoding: str,
                  target_grid: tuple[int, int] | None = None,
                  plugins: tuple[str, ...] = (), tribunal: bool = False,
                  bloodmoon: bool = False,
                  overlays: tuple[Path, ...] = ()) -> dict[str, object]:
    os.environ["MW3DS_MORROWIND_DIR"] = str(esm_path.parent.parent)
    os.environ["MW3DS_ENCODING"] = {
        "cp1252": "win1252", "cp1250": "win1250", "cp1251": "win1251",
    }.get(encoding.casefold(), "win1252")
    os.environ["MW3DS_PLUGINS"] = ";".join(plugins)
    os.environ["MW3DS_TRIBUNAL"] = "1" if tribunal else "0"
    os.environ["MW3DS_BLOODMOON"] = "1" if bloodmoon else "0"
    os.environ["MW3DS_OVERLAY_DIRS"] = ";".join(str(path) for path in overlays)
    cell_metadata: dict[str, object] = {}
    resolved_cell, flags, grid, references, definitions = resolve_cell(
        esm_path, cell_name, target_grid,
        use_load_order=bool(plugins or tribunal or bloodmoon),
        cell_metadata=cell_metadata)
    cell_metadata["pathgrid"] = resolve_pathgrid_from_mw3ds(
        resolved_cell, grid, flags)
    loaded_archives = [(BSAArchive(path, encoding), path) for path in archives]
    data_dir = esm_path.parent
    output_assets = output_dir / "assets"
    unique_assets: dict[str, dict[str, object]] = {}
    unique_textures: dict[str, dict[str, object]] = {}
    output_refs = []

    for reference in references:
        definition = definitions.get(reference.object_id.casefold())
        model = definition[1] if definition else ""
        asset_info: dict[str, object] | None = None
        if model:
            asset_path = model_asset_path(model)
            lookup_key = asset_path.casefold().replace("/", "\\")
            if lookup_key not in unique_assets:
                asset_info = extract_asset(
                    loaded_archives, asset_path, output_assets, data_dir, overlays)
                asset_info["model"] = model
                asset_info["textures"] = []
                if asset_info["status"] == "extracted":
                    output_path = Path(str(asset_info["output"]))
                    textures = []
                    for texture_path in texture_asset_paths(output_path):
                        texture_key = texture_path.casefold().replace("/", "\\")
                        if texture_key not in unique_textures:
                            unique_textures[texture_key] = extract_asset(
                                loaded_archives, texture_path, output_assets,
                                data_dir, overlays)
                        textures.append(unique_textures[texture_key])
                    asset_info["textures"] = textures
                unique_assets[lookup_key] = asset_info
            asset_info = unique_assets[lookup_key]

        output_refs.append({
            "object_id": reference.object_id,
            "reference_number": reference.reference_number,
            "content_file_index": reference.content_file_index,
            "position": reference.position,
            "rotation": reference.rotation,
            "scale": reference.scale,
            "model": model or None,
            "pickup": bool(definition and definition[2] in PICKUP_RECORD_TAGS),
            "asset_status": asset_info["status"] if asset_info else "no-direct-model",
            "teleport_cell": reference.teleport_cell,
            "teleport_position": reference.teleport_position,
            "teleport_rotation": reference.teleport_rotation,
        })

    psp_mesh_dir = output_dir / "psp"
    actor_ids = list(dict.fromkeys(
        reference.object_id for reference in references
    ))
    actor_batches = build_actor_batches(
        esm_path.parent.parent, actor_ids, encoding, plugins, tribunal,
        bloodmoon, overlays, tuple(str(path) for path in archives))
    actor_mesh_paths: dict[str, str] = {}
    npc_actor_count = creature_count = actor_vertices = actor_triangles = 0
    for actor_id, (actor_kind, batches) in actor_batches.items():
        relative = Path("actors") / f"{slug(actor_id)}.pms"
        destination = psp_mesh_dir / relative
        write_mesh(destination, batches)
        actor_mesh_paths[actor_id] = relative.as_posix()
        if actor_kind == "npc":
            npc_actor_count += 1
        else:
            creature_count += 1
        actor_vertices += sum(len(batch["positions"]) for batch in batches)
        actor_triangles += sum(len(batch["indices"]) // 3 for batch in batches)
        for batch in batches:
            texture_path = str(batch["texture_source"])
            if not texture_path:
                continue
            texture_key = texture_path.casefold().replace("/", "\\")
            if texture_key not in unique_textures:
                unique_textures[texture_key] = extract_asset(
                    loaded_archives, texture_path, output_assets, data_dir, overlays)

    for reference in output_refs:
        actor_mesh = actor_mesh_paths.get(str(reference["object_id"]).casefold())
        if actor_mesh:
            reference["actor_mesh"] = actor_mesh

    converted_meshes = 0
    failed_meshes = 0
    mesh_vertices = 0
    mesh_triangles = 0
    skipped_skinned_shapes = 0
    for model in unique_assets.values():
        if model["status"] != "extracted":
            continue
        source = output_assets / str(model["asset_path"])
        destination = psp_mesh_dir / Path(str(model["asset_path"])).with_suffix(".pms")
        try:
            vertices, triangles, skinned = convert_file(source, output_assets, psp_mesh_dir)
        except ConversionError as error:
            model["psp_mesh_status"] = "conversion-failed"
            model["psp_mesh_error"] = str(error)
            failed_meshes += 1
        else:
            model["psp_mesh_status"] = "converted"
            model["psp_mesh"] = str(destination)
            model["psp_collision"] = str(destination.with_suffix(".pcl"))
            converted_meshes += 1
            mesh_vertices += vertices
            mesh_triangles += triangles
            skipped_skinned_shapes += skinned

    for reference in output_refs:
        if not reference["pickup"] or not reference["model"]:
            continue
        model = unique_assets.get(
            model_asset_path(str(reference["model"])).casefold())
        if not model or model.get("psp_mesh_status") != "converted":
            continue
        relative_mesh = Path("actors") / "items" / Path(
            str(model["asset_path"])).with_suffix(".pms")
        source_mesh = psp_mesh_dir / Path(
            str(model["asset_path"])).with_suffix(".pms")
        destination_mesh = psp_mesh_dir / relative_mesh
        destination_mesh.parent.mkdir(parents=True, exist_ok=True)
        if not destination_mesh.exists():
            destination_mesh.write_bytes(source_mesh.read_bytes())
        reference["actor_mesh"] = relative_mesh.as_posix()

    converted_textures = 0
    failed_textures = 0
    texture_bytes = 0
    for texture in unique_textures.values():
        if texture["status"] != "extracted":
            continue
        source = Path(str(texture["output"]))
        relative = texture_ptx_path(str(texture["asset_path"]))
        destination = psp_mesh_dir / relative
        try:
            _width, _height, size = convert_texture(source, destination)
        except TextureError as error:
            texture["psp_texture_status"] = "conversion-failed"
            texture["psp_texture_error"] = str(error)
            failed_textures += 1
        else:
            texture["psp_texture_status"] = "converted"
            texture["psp_texture"] = str(destination)
            texture_bytes += size
            converted_textures += 1

    output_dir.mkdir(parents=True, exist_ok=True)
    manifest: dict[str, object] = {
        "cell": resolved_cell,
        "content_load_order": ["Morrowind.esm"]
            + (["Tribunal.esm"] if tribunal else [])
            + (["Bloodmoon.esm"] if bloodmoon else []) + list(plugins),
        "asset_overlays": [str(path) for path in overlays],
        "cell_flags": flags,
        "has_water": bool(cell_metadata.get("has_water", False)),
        "water_level": float(cell_metadata.get("water_level", 0.0)),
        "pathgrid": cell_metadata.get("pathgrid"),
        "grid": list(grid),
        "source_esm": str(esm_path),
        "archives": [str(path) for path in archives],
        "placed_references": len(output_refs),
        "unique_models": len(unique_assets),
        "extracted_models": sum(item["status"] == "extracted" for item in unique_assets.values()),
        "missing_models": sum(
            item["status"] == "not-found-in-archives" for item in unique_assets.values()
        ),
        "unique_textures": len(unique_textures),
        "extracted_textures": sum(
            item["status"] == "extracted" for item in unique_textures.values()
        ),
        "missing_textures": sum(
            item["status"] == "not-found-in-archives" for item in unique_textures.values()
        ),
        "converted_psp_meshes": converted_meshes,
        "failed_psp_meshes": failed_meshes,
        "psp_mesh_vertices": mesh_vertices,
        "psp_mesh_triangles": mesh_triangles,
        "converted_npc_meshes": npc_actor_count,
        "converted_creature_meshes": creature_count,
        "converted_actor_meshes": len(actor_mesh_paths),
        "psp_actor_mesh_vertices": actor_vertices,
        "psp_actor_mesh_triangles": actor_triangles,
        "skinned_shapes_skipped": skipped_skinned_shapes,
        "converted_psp_textures": converted_textures,
        "failed_psp_textures": failed_textures,
        "psp_texture_bytes": texture_bytes,
        "references_without_direct_mesh": sum(
            reference["asset_status"] == "no-direct-model" for reference in output_refs
        ),
        "models": list(unique_assets.values()),
        "references": output_refs,
        "teleport_doors": sum(
            reference["teleport_cell"] is not None for reference in output_refs
        ),
    }
    manifest_path = output_dir / "manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    return manifest


def slug(value: str) -> str:
    result = re.sub(r"[^a-z0-9]+", "-", value.casefold()).strip("-")
    return result or "cell"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path,
                        help="Morrowind install directory or Data Files directory")
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--cell", help="interior cell name")
    target.add_argument("--grid", nargs=2, type=int, metavar=("X", "Y"),
                        help="exterior cell grid coordinates")
    parser.add_argument("--output-dir", type=Path,
                        help="output directory (default: build/cell-assets/<cell>)")
    parser.add_argument("--encoding", default="cp1252",
                        help="BSA filename encoding (default: cp1252)")
    parser.add_argument("--plugin", action="append", default=[], metavar="FILE.ESP",
                        help="enabled plugin in load order; repeat in OpenMW content-list order")
    parser.add_argument("--tribunal", action="store_true",
                        help="load Tribunal.esm after Morrowind.esm")
    parser.add_argument("--bloodmoon", action="store_true",
                        help="load Bloodmoon.esm after Tribunal.esm when enabled")
    parser.add_argument("--overlay", action="append", type=Path, default=[], metavar="DATA_DIR",
                        help="loose-file data directory; repeat from lower to higher priority")
    parser.add_argument("--archive", action="append", type=Path, default=[], metavar="BSA",
                        help="additional fallback archive; repeat from lower to higher priority")
    args = parser.parse_args()

    try:
        esm_path = find_esm(args.path)
        data_dir = esm_path.parent
        archive_names = ("Morrowind.bsa", "Tribunal.bsa", "Bloodmoon.bsa")
        archive_paths = [data_dir / name for name in archive_names
                         if (data_dir / name).is_file()] + args.archive
        if not archive_paths:
            raise FileNotFoundError(f"No supported BSA archives found under {data_dir}")
        grid = tuple(args.grid) if args.grid else None
        cell_name = args.cell if args.cell else f"Exterior {grid[0]},{grid[1]}"
        output_dir = args.output_dir or Path("build/cell-assets") / slug(cell_name)
        result = make_manifest(esm_path, archive_paths, args.cell, output_dir,
                               args.encoding, grid, tuple(args.plugin),
                               args.tribunal, args.bloodmoon,
                               tuple(args.overlay))
    except (OSError, ESMFormatError, BSAFormatError, struct.error) as error:
        print(f"Cell asset build failed: {error}", file=sys.stderr)
        return 1

    print(f"Cell: {result['cell']}")
    print(f"Placed references: {result['placed_references']}")
    print(f"Teleport doors: {result['teleport_doors']}")
    print(f"Unique direct models: {result['unique_models']}")
    print(f"Extracted models: {result['extracted_models']}")
    print(f"Models missing from archives: {result['missing_models']}")
    print(f"Textures: {result['extracted_textures']} extracted / {result['missing_textures']} missing")
    print(f"PSP meshes: {result['converted_psp_meshes']} converted / {result['failed_psp_meshes']} failed")
    print(f"Static geometry: {result['psp_mesh_vertices']} vertices / {result['psp_mesh_triangles']} triangles")
    print(f"Actor meshes: {result['converted_actor_meshes']} converted ({result['converted_npc_meshes']} NPCs / {result['converted_creature_meshes']} creatures) / {result['psp_actor_mesh_vertices']} vertices / {result['psp_actor_mesh_triangles']} triangles")
    print(f"PSP textures: {result['converted_psp_textures']} converted / {result['failed_psp_textures']} failed ({result['psp_texture_bytes']} bytes)")
    print(f"Manifest: {output_dir / 'manifest.json'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
