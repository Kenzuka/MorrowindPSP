#!/usr/bin/env python3
"""Convert Morrowind CONT records and their NPCO stock to a bounded CNT1 table."""

from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

from inspect_esm import ESMFormatError, find_esm, iter_records

HEADER = struct.Struct("<4sIIII")
CONTAINER = struct.Struct("<IIII")
STACK = struct.Struct("<iI")
RECORD_HEADER_SIZE = 16


def read_subrecords(stream, size):
    end = stream.tell() + size
    while stream.tell() < end:
        header = stream.read(8)
        if len(header) != 8:
            raise ESMFormatError("Truncated container subrecord header")
        tag, length = struct.unpack("<4sI", header)
        if length > end - stream.tell():
            raise ESMFormatError(f"Container subrecord {tag!r} exceeds its record")
        value = stream.read(length)
        if len(value) != length:
            raise ESMFormatError(f"Truncated container subrecord {tag!r}")
        yield tag, value


def decode_text(value: bytes) -> str:
    return value.split(b"\0", 1)[0].decode("cp1252")


def build(path: Path, destination: Path) -> int:
    esm = find_esm(path)
    containers: dict[str, tuple[str, list[tuple[int, str]]]] = {}
    with esm.open("rb") as stream:
        for tag, offset, size, flags in iter_records(esm):
            if tag != b"CONT" or flags & 0x20:
                continue
            stream.seek(offset + RECORD_HEADER_SIZE)
            fields = list(read_subrecords(stream, size))
            record_id = next((decode_text(value) for name, value in fields
                              if name == b"NAME"), "").casefold()
            if not record_id:
                raise ESMFormatError("CONT record has no NAME")
            if any(name == b"DELE" for name, _ in fields):
                containers.pop(record_id, None)
                continue
            display_name = next((decode_text(value) for name, value in fields
                                 if name == b"FNAM"), "") or record_id
            contents: list[tuple[int, str]] = []
            for name, value in fields:
                if name != b"NPCO":
                    continue
                if len(value) < 5:
                    raise ESMFormatError(f"CONT {record_id!r} has a truncated NPCO")
                count = struct.unpack_from("<i", value)[0]
                item_id = decode_text(value[4:]).casefold()
                # NPCO negative counts mark stock that respawns/restocks.
                if count == 0 or not item_id:
                    raise ESMFormatError(f"CONT {record_id!r} has invalid NPCO stock")
                contents.append((count, item_id))
            containers[record_id] = (display_name, contents)

    ordered = sorted(containers.items())
    table_offset = HEADER.size
    stack_offset = table_offset + len(ordered) * CONTAINER.size
    string_offset = stack_offset + sum(len(contents) for _, (_, contents) in ordered) * STACK.size
    strings = bytearray()
    rows = []
    stacks = []
    first_stack = 0
    for record_id, (display_name, contents) in ordered:
        id_offset = string_offset + len(strings)
        strings.extend(record_id.encode("cp1252", "replace") + b"\0")
        name_offset = string_offset + len(strings)
        strings.extend(display_name.encode("cp1252", "replace") + b"\0")
        first = first_stack
        for count, item_id in contents:
            item_offset = string_offset + len(strings)
            strings.extend(item_id.encode("cp1252", "replace") + b"\0")
            stacks.append(STACK.pack(count, item_offset))
            first_stack += 1
        rows.append(CONTAINER.pack(id_offset, name_offset, first, len(contents)))

    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open("wb") as output:
        output.write(HEADER.pack(b"CNT1", 1, len(rows), len(stacks), table_offset))
        for row in rows:
            output.write(row)
        for stack in stacks:
            output.write(stack)
        output.write(strings)
    return len(rows)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="Morrowind install, Data Files, or ESM path")
    parser.add_argument("output", type=Path, help="output CNT1 container catalog")
    args = parser.parse_args()
    try:
        count = build(args.path, args.output)
    except (OSError, ESMFormatError, ValueError, struct.error) as error:
        print(f"Container conversion failed: {error}", file=sys.stderr)
        return 1
    print(f"Wrote {count} container records to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
