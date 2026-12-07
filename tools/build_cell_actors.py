#!/usr/bin/env python3
"""Bake placed Morrowind NPCs into static idle-pose meshes for constrained targets."""

from __future__ import annotations

import os
import sys
from pathlib import Path
from typing import Any

import numpy as np
from convert_texture import texture_ptx_path

VENDOR_DIR = Path(__file__).parent / "vendor"
ACTOR_VENDOR_DIR = VENDOR_DIR / "mw3ds_actor"
sys.path.insert(0, str(VENDOR_DIR))
sys.path.insert(0, str(ACTOR_VENDOR_DIR))


def build_actor_batches(install_dir: Path, actor_ids: list[str],
                       encoding: str = "cp1252", plugins: tuple[str, ...] = (),
                       tribunal: bool = False, bloodmoon: bool = False,
                       overlays: tuple[Path, ...] = (),
                       archives: tuple[str, ...] = ()) -> dict[str, tuple[str, list[dict[str, Any]]]]:
    """Use MW3DS's actor builders to resolve body parts and the first idle pose."""
    os.environ["MW3DS_MORROWIND_DIR"] = str(install_dir)
    os.environ["MW3DS_ENCODING"] = {
        "cp1252": "win1252", "cp1250": "win1250", "cp1251": "win1251",
    }.get(encoding.casefold(), "win1252")
    os.environ["MW3DS_PLUGINS"] = ";".join(plugins)
    os.environ["MW3DS_TRIBUNAL"] = "1" if tribunal else "0"
    os.environ["MW3DS_BLOODMOON"] = "1" if bloodmoon else "0"
    os.environ["MW3DS_OVERLAY_DIRS"] = ";".join(str(path) for path in overlays)
    from mwfiles import Archives, load_db
    from creature import CreatureBuilder, resolve_leveled
    from npc import NpcBuilder

    database = load_db()
    objects = database["objects"]
    builder = NpcBuilder(
        Archives(bsa_names=archives or ("Morrowind.bsa", "Tribunal.bsa", "Bloodmoon.bsa")),
        objects,
        database["RACE"],
        [record for record in objects.values() if record.tag == "BODY"],
        database,
    )
    creature_builder = CreatureBuilder(builder.arch, builder, database)
    results: dict[str, tuple[str, list[dict[str, Any]]]] = {}
    origin = {"id": "", "pos": (0.0, 0.0, 0.0),
              "rot": (0.0, 0.0, 0.0), "scale": 1.0}

    for actor_id in actor_ids:
        key = actor_id.casefold()
        record = objects.get(key)
        if record is None and key in database["LEVC"]:
            record = resolve_leveled(database, key)
        if record is None or record.tag not in ("NPC_", "CREA"):
            continue
        origin["id"] = actor_id
        if record.tag == "NPC_":
            actor_kind = "npc"
            shapes, actor_info = builder.build(record, origin)
        else:
            actor_kind = "creature"
            shapes, actor_info = creature_builder.build(record, origin)
        if not actor_info:
            continue

        batches = []
        for shape in shapes:
            positions = np.asarray(shape["pos"], dtype=np.float64)
            uv = np.asarray(shape["uv"], dtype=np.float64)
            vertex_colors = shape.get("vcol")
            if vertex_colors is None:
                material = shape.get("mat")
                diffuse = material.get("diffuse", (1.0, 1.0, 1.0)) if material else (1.0, 1.0, 1.0)
                alpha = material.get("alpha", 1.0) if material else 1.0
                colors = np.tile((*diffuse, alpha), (len(positions), 1))
            else:
                colors = np.asarray(vertex_colors, dtype=np.float64)
            indices = np.asarray(shape["tris"], dtype=np.uint32).reshape(-1).tolist()
            if not len(positions) or not indices:
                continue
            source_texture = shape["tex"] or ""
            runtime_texture = str(texture_ptx_path(source_texture)) \
                .replace("/", "\\").casefold() if source_texture else ""
            batches.append({
                "texture": runtime_texture,
                "texture_source": source_texture,
                "flags": int(shape["flags"]),
                "alpha_ref": int(shape["alpha_ref"]),
                "positions": positions.tolist(),
                "uv": uv.tolist(),
                "colors": colors.tolist(),
                "indices": indices,
            })
        if batches:
            results[key] = (actor_kind, batches)
    return results
