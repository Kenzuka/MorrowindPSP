#!/usr/bin/env python3
"""Build a compact, tag-sorted index for a Morrowind ESM file."""

from __future__ import annotations

import argparse
import os
import struct
import sys
import tempfile
import zlib
from pathlib import Path

from inspect_esm import ESMFormatError, find_esm, iter_records

MAGIC = b"MWESMIDX"
VERSION = 1
HEADER = struct.Struct("<8sIIIIII")
ENTRY = struct.Struct("<4sIII")
MAX_U32 = 0xFFFFFFFF


def crc32_file(path: Path) -> int:
    checksum = 0
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            checksum = zlib.crc32(block, checksum)
    return checksum & MAX_U32


def build_index(source_path: Path, output_path: Path) -> int:
    source_size = source_path.stat().st_size
    if source_size > MAX_U32:
        raise ESMFormatError("ESM files larger than 4 GiB are not supported")

    entries = list(iter_records(source_path))
    entries.sort(key=lambda item: (item[0], item[1]))
    if len(entries) > MAX_U32:
        raise ESMFormatError("Too many records for index format")

    header = HEADER.pack(
        MAGIC,
        VERSION,
        ENTRY.size,
        len(entries),
        source_size,
        crc32_file(source_path),
        0,
    )

    output_path.parent.mkdir(parents=True, exist_ok=True)
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="wb", dir=output_path.parent, prefix=f".{output_path.name}.", delete=False
        ) as index_file:
            temporary_path = Path(index_file.name)
            index_file.write(header)
            for entry in entries:
                index_file.write(ENTRY.pack(*entry))
            index_file.flush()
            os.fsync(index_file.fileno())
        temporary_path.replace(output_path)
    except OSError:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise

    return len(entries)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "path",
        type=Path,
        help="Morrowind install directory, Data Files directory, or ESM file",
    )
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        help="output path (default: <ESM path>.mwidx)",
    )
    args = parser.parse_args()

    try:
        source_path = find_esm(args.path)
        output_path = args.output or Path(f"{source_path}.mwidx")
        count = build_index(source_path, output_path)
    except (OSError, ESMFormatError) as error:
        print(f"ESM index build failed: {error}", file=sys.stderr)
        return 1

    print(f"Source: {source_path}")
    print(f"Index: {output_path}")
    print(f"Records: {count:,}")
    print(f"Index size: {output_path.stat().st_size:,} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
