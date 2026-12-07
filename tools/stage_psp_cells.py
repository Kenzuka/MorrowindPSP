#!/usr/bin/env python3
"""Stage converted cell packages and shared PTX1 textures for PSP runtime loading."""

from __future__ import annotations

import argparse
import json
import math
import re
import shutil
import struct
import sys
from pathlib import Path

from build_esm_index import ENTRY, HEADER, MAGIC, VERSION, crc32_file

PFC_HEADER = struct.Struct("<4sHHffHHII")
PFC_HEADER_V3 = struct.Struct("<4sHHffHHIIfI")


def validate_exterior_collision(path: Path, manifest: dict[str, object], name: str) -> None:
    with path.open("rb") as stream:
        prefix = stream.read(8)
        if len(prefix) != 8:
            raise ValueError(f"{name}: truncated collision package")
        magic, version = struct.unpack("<4sH", prefix[:6])
        if version == 2:
            stream.seek(0)
            header = stream.read(PFC_HEADER.size)
            if len(header) != PFC_HEADER.size:
                raise ValueError(f"{name}: truncated collision package")
            values = PFC_HEADER.unpack(header)
            triangles = values[7]
            water_level = 0.0
            has_water = False
        elif version == 3 or version == 4:
            stream.seek(0)
            header = stream.read(PFC_HEADER_V3.size)
            if len(header) != PFC_HEADER_V3.size:
                raise ValueError(f"{name}: truncated collision package")
            values = PFC_HEADER_V3.unpack(header)
            triangles = values[7]
            water_level = values[9]
            has_water = values[10] == 1
            if values[10] not in (0, 1):
                raise ValueError(f"{name}: invalid PFC1 water flag")
        else:
            raise ValueError(f"{name}: unsupported PFC1 version {version}")
    if magic != b"PFC1" or not manifest.get("terrain_collision_triangles") \
            or triangles != manifest.get("collision_triangles"):
        raise ValueError(
            f"{name}: collision package does not match the terrain manifest; "
            "rebuild with build_exterior_cell.py")
    expected_water = bool(manifest.get("has_water"))
    if has_water != expected_water:
        raise ValueError(f"{name}: collision package water flag does not match the terrain manifest")
    if expected_water:
        expected_level = manifest.get("water_level")
        if not isinstance(expected_level, (int, float)) or not math.isfinite(expected_level) \
                or not math.isclose(water_level, expected_level, rel_tol=0.0, abs_tol=0.001):
            raise ValueError(f"{name}: collision package water level does not match the terrain manifest")


def cell_slug(name: str) -> str:
    value = re.sub(r"[^a-z0-9]+", "-", name.casefold()).strip("-")
    return value or "cell"


def copy_shared(source: Path, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists():
        if destination.read_bytes() != source.read_bytes():
            raise ValueError(f"conflicting shared texture: {destination.relative_to(destination.parents[2])}")
        return
    shutil.copyfile(source, destination)


def stage_ui(ui_dir: Path, output: Path) -> list[str]:
    """Copy the UIF1 table and PTX1 textures that convert_ui.py wrote."""
    if not ui_dir.is_dir():
        raise OSError(f"UI directory not found: {ui_dir}")
    if not (ui_dir / "font.uif").is_file() or not (ui_dir / "font.ptx").is_file():
        raise OSError(f"{ui_dir} lacks font.uif or font.ptx; run tools/convert_ui.py first")
    destination = output / "ui"
    destination.mkdir(parents=True, exist_ok=True)
    copied = []
    for source in sorted(ui_dir.iterdir()):
        if source.suffix.lower() in (".uif", ".ptx"):
            shutil.copyfile(source, destination / source.name)
            copied.append(source.name)
    return copied


def stage(manifests: list[Path], output: Path,
          dialogue_package: Path | None = None,
          scripts_package: Path | None = None,
          items_package: Path | None = None,
          player_package: Path | None = None,
          esm_package: Path | None = None,
          containers_package: Path | None = None) -> dict[str, str]:
    output.mkdir(parents=True, exist_ok=True)
    loaded_manifests = [
        (manifest_path, json.loads(manifest_path.read_text(encoding="utf-8")))
        for manifest_path in manifests
    ]
    content_manifest_path = output / "openmw-content.json"
    if content_manifest_path.is_file():
        if esm_package is not None:
            raise ValueError(
                "Do not combine an MCL2 content list with --esm; the PSP runtime "
                "loads the ordered source files from MCL2"
            )
        content_manifest = json.loads(
            content_manifest_path.read_text(encoding="utf-8"))
        content = content_manifest.get("content")
        if not isinstance(content, list) or not content:
            raise ValueError(f"Invalid OpenMW content manifest: {content_manifest_path}")
        runtime_order = [str(entry["master_name"]).casefold()
                         for entry in content if isinstance(entry, dict)
                         and isinstance(entry.get("master_name"), str)]
        if len(runtime_order) != len(content):
            raise ValueError(f"Invalid content entry in {content_manifest_path}")
        for manifest_path, manifest in loaded_manifests:
            baked_order = manifest.get("content_load_order")
            if not isinstance(baked_order, list) or not all(
                    isinstance(name, str) for name in baked_order):
                raise ValueError(
                    f"{manifest_path}: cell bake has no verifiable content_load_order"
                )
            if [name.casefold() for name in baked_order] != runtime_order:
                raise ValueError(
                    f"{manifest_path}: cell asset load order does not match "
                    "openmw-content.json; rebake the cell with the configured order"
                )
    has_runtime_content = (content_manifest_path.is_file()
                           and (output / "openmw-content.mcl").is_file())
    cells: dict[str, str] = {}
    for manifest_path, manifest in loaded_manifests:
        name = str(manifest["cell"])
        slug = cell_slug(name)
        if slug in cells.values():
            existing = next(key for key, value in cells.items() if value == slug)
            raise ValueError(f"cell slug collision: {existing!r} and {name!r}")
        source_root = manifest_path.parent / "psp"
        source_mesh = source_root / "cell.pms"
        source_collision = source_root / "cell.pfc"
        source_actors = source_root / "cell.act"
        source_nif_references = source_root / "cell.nri"
        if not (source_mesh.is_file() or source_nif_references.is_file()
                or has_runtime_content) \
                or not source_collision.is_file() \
                or not source_actors.is_file():
            raise FileNotFoundError(
                f"{name}: prepare collision and actor packages plus PMS, NRI, or staged OpenMW content")
        if not manifest.get("cell_flags", 1) & 1 or "terrain_collision_triangles" in manifest:
            validate_exterior_collision(source_collision, manifest, name)
        target_root = output / "cells" / slug
        target_root.mkdir(parents=True, exist_ok=True)
        if source_mesh.is_file():
            shutil.copyfile(source_mesh, target_root / "cell.pms")
        shutil.copyfile(source_collision, target_root / "cell.pfc")
        shutil.copyfile(source_actors, target_root / "cell.act")
        if source_nif_references.is_file():
            shutil.copyfile(source_nif_references, target_root / "cell.nri")
        source_pathgrid = source_root / "cell.pgr"
        if manifest.get("pathgrid") is not None and not source_pathgrid.is_file():
            raise FileNotFoundError(f"{name}: manifest has a pathgrid but cell.pgr is missing")
        if source_pathgrid.is_file():
            shutil.copyfile(source_pathgrid, target_root / "cell.pgr")
        source_actor_meshes = source_root / "actors"
        target_actor_meshes = target_root / "actors"
        if source_actor_meshes.is_dir():
            for actor_mesh in source_actor_meshes.rglob("*.pms"):
                relative_mesh = actor_mesh.relative_to(source_actor_meshes)
                target_actor_meshes.mkdir(parents=True, exist_ok=True)
                destination_mesh = target_actor_meshes / relative_mesh
                destination_mesh.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(actor_mesh, destination_mesh)

        texture_root = source_root / "textures"
        for texture in texture_root.rglob("*.ptx"):
            relative = texture.relative_to(texture_root)
            copy_shared(texture, output / "textures" / relative)
        cells[name] = slug

    if dialogue_package is not None:
        if not dialogue_package.is_file():
            raise FileNotFoundError(f"Dialogue package not found: {dialogue_package}")
        shutil.copyfile(dialogue_package, output / "dialogue.dlg")
    if scripts_package is not None:
        if not scripts_package.is_file():
            raise FileNotFoundError(f"Script package not found: {scripts_package}")
        shutil.copyfile(scripts_package, output / "scripts.mws")
    if items_package is not None:
        if not items_package.is_file():
            raise FileNotFoundError(f"Item catalog not found: {items_package}")
        shutil.copyfile(items_package, output / "items.itm")
    if player_package is not None:
        if not player_package.is_file():
            raise FileNotFoundError(f"Player-data package not found: {player_package}")
        shutil.copyfile(player_package, output / "player.ply")
    if containers_package is not None:
        if not containers_package.is_file():
            raise FileNotFoundError(f"Container catalog not found: {containers_package}")
        shutil.copyfile(containers_package, output / "containers.cnt")

    if esm_package is not None:
        if not esm_package.is_file():
            raise FileNotFoundError(f"ESM file not found: {esm_package}")
        index_package = Path(f"{esm_package}.mwidx")
        if not index_package.is_file():
            raise FileNotFoundError(f"ESM index not found: {index_package}")
        with index_package.open("rb") as index_file:
            header_bytes = index_file.read(HEADER.size)
            if len(header_bytes) != HEADER.size:
                raise ValueError(f"ESM index is truncated: {index_package}")
            magic, version, entry_size, count, source_size, checksum, _ = HEADER.unpack(header_bytes)
            expected_index_size = HEADER.size + count * ENTRY.size
        if (magic != MAGIC or version != VERSION or entry_size != ENTRY.size
                or source_size != esm_package.stat().st_size
                or checksum != crc32_file(esm_package)
                or index_package.stat().st_size != expected_index_size):
            raise ValueError(f"ESM index does not match its source: {index_package}")
        shutil.copyfile(esm_package, output / "Morrowind.esm")
        shutil.copyfile(index_package, output / "Morrowind.esm.mwidx")

    (output / "cells.json").write_text(json.dumps(cells, indent=2), encoding="utf-8")
    return cells


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="PSP data directory to populate")
    parser.add_argument("manifests", type=Path, nargs="+",
                        help="cell manifests with built cell.pms and cell.pfc packages")
    parser.add_argument("--dialogue", type=Path,
                        help="optional DLG1 package to stage as data/dialogue.dlg")
    parser.add_argument("--scripts", type=Path,
                        help="optional MWS1 package to stage as data/scripts.mws")
    parser.add_argument("--items", type=Path,
                        help="optional ITM1 catalog to stage as data/items.itm")
    parser.add_argument("--player", type=Path,
                        help="optional PLY1 race/class data to stage as data/player.ply")
    parser.add_argument("--containers", type=Path,
                        help="optional CNT1 catalog to stage as data/containers.cnt")
    parser.add_argument("--esm", type=Path,
                        help="optional ESM with matching .mwidx to stage as the PSP runtime database")
    parser.add_argument("--ui", type=Path,
                        help="optional convert_ui.py output 'ui' directory to stage as data/ui/")
    args = parser.parse_args()
    try:
        cells = stage(args.manifests, args.output, args.dialogue, args.scripts,
                      args.items, args.player, args.esm, args.containers)
        ui_files = stage_ui(args.ui, args.output) if args.ui else []
    except (OSError, KeyError, ValueError, json.JSONDecodeError) as error:
        print(f"Cell staging failed: {error}", file=sys.stderr)
        return 1
    print(f"Staged {len(cells)} cells and shared textures to {args.output}")
    if args.ui:
        print(f"Staged {len(ui_files)} UI files to {args.output / 'ui'}")
    for name, slug in cells.items():
        print(f"  {name}: cells/{slug}/cell.pms")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
