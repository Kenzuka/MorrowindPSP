#!/usr/bin/env python3
"""Build a compact REF1 CELL interaction package from a staged cell manifest."""

from __future__ import annotations

import argparse
import json
import struct
from pathlib import Path

MAGIC = b"REF1"
VERSION = 1
HEADER = struct.Struct("<4sIII")
RECORD = struct.Struct("<128sII3f3ffI256s3f3fi")
OBJECT_CAPACITY = 128
CELL_CAPACITY = 256
FLAG_TELEPORT = 0x01


def _fixed(value: object, capacity: int) -> bytes:
    if value is None:
        return b""
    data = str(value).encode("utf-8", "replace")
    return data[: capacity - 1]


def build_ref1(manifest_path: Path, output_path: Path) -> int:
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    records: list[bytes] = []
    for reference in manifest.get("references", []):
        if reference.get("deleted"):
            continue
        object_id = _fixed(reference.get("object_id"), OBJECT_CAPACITY)
        teleport_cell = _fixed(reference.get("teleport_cell"), CELL_CAPACITY)
        position = reference.get("position") or [0.0, 0.0, 0.0]
        rotation = reference.get("rotation") or [0.0, 0.0, 0.0]
        teleport_position = reference.get("teleport_position") or [0.0, 0.0, 0.0]
        teleport_rotation = reference.get("teleport_rotation") or [0.0, 0.0, 0.0]
        flags = FLAG_TELEPORT if reference.get("teleport_cell") else 0
        records.append(
            RECORD.pack(
                object_id,
                int(reference.get("reference_number", 0)) & 0xFFFFFFFF,
                int(reference.get("content_file_index", 0)) & 0xFFFFFFFF,
                float(position[0]),
                float(position[1]),
                float(position[2]),
                float(rotation[0]),
                float(rotation[1]),
                float(rotation[2]),
                float(reference.get("scale", 1.0)),
                flags,
                teleport_cell,
                float(teleport_position[0]),
                float(teleport_position[1]),
                float(teleport_position[2]),
                float(teleport_rotation[0]),
                float(teleport_rotation[1]),
                float(teleport_rotation[2]),
                1,
            )
        )

    header = HEADER.pack(MAGIC, VERSION, len(records), RECORD.size)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    temporary = output_path.with_name(f".{output_path.name}.tmp")
    try:
        with temporary.open("wb") as stream:
            stream.write(header)
            for record in records:
                stream.write(record)
        temporary.replace(output_path)
    except OSError:
        temporary.unlink(missing_ok=True)
        raise
    return len(records)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("manifest", type=Path, help="staged cell manifest.json")
    parser.add_argument("output", type=Path, help="output cell.refs")
    args = parser.parse_args()
    count = build_ref1(args.manifest, args.output)
    print(f"Wrote {count} REF1 references and {RECORD.size} bytes/record to "
          f"{args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
