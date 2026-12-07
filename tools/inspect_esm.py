#!/usr/bin/env python3
"""Validate and summarize the top-level record stream in a Morrowind ESM."""

from __future__ import annotations

import argparse
import json
import struct
import sys
from collections import Counter
from pathlib import Path
from typing import Iterator

RECORD_HEADER_SIZE = 16
RECORD_HEADER = struct.Struct("<4sIII")


class ESMFormatError(ValueError):
    """Raised when the file is not a well-formed ESM record stream."""


def iter_records(esm_path: Path) -> Iterator[tuple[bytes, int, int, int]]:
    """Yield validated (tag, header offset, data size, flags) tuples."""
    file_size = esm_path.stat().st_size
    record_count = 0

    with esm_path.open("rb") as stream:
        while stream.tell() < file_size:
            record_offset = stream.tell()
            remaining = file_size - record_offset
            header = stream.read(RECORD_HEADER_SIZE)
            if len(header) != RECORD_HEADER_SIZE:
                raise ESMFormatError(
                    f"Truncated record header at offset 0x{record_offset:X}"
                )

            raw_tag, data_size, _unknown, flags = RECORD_HEADER.unpack(header)
            try:
                raw_tag.decode("ascii")
            except UnicodeDecodeError as error:
                raise ESMFormatError(
                    f"Non-ASCII record type at offset 0x{record_offset:X}"
                ) from error

            if data_size > remaining - RECORD_HEADER_SIZE:
                raise ESMFormatError(
                    f"Record {raw_tag!r} at offset 0x{record_offset:X} declares "
                    f"{data_size} bytes, beyond end of file"
                )

            if record_count == 0 and raw_tag != b"TES3":
                raise ESMFormatError(
                    f"Expected TES3 header record, found {raw_tag!r} at offset 0"
                )

            record_count += 1
            yield raw_tag, record_offset, data_size, flags
            stream.seek(data_size, 1)

    if record_count == 0:
        raise ESMFormatError("The ESM is empty")


def find_esm(input_path: Path) -> Path:
    if input_path.is_file():
        return input_path

    if not input_path.is_dir():
        raise FileNotFoundError(f"Input path does not exist: {input_path}")

    data_dir = input_path / "Data Files"
    if data_dir.is_dir():
        input_path = data_dir

    esm_path = input_path / "Morrowind.esm"
    if not esm_path.is_file():
        raise FileNotFoundError(f"Could not find Morrowind.esm under: {input_path}")
    return esm_path


def inspect_esm(esm_path: Path) -> dict[str, object]:
    file_size = esm_path.stat().st_size
    counts: Counter[str] = Counter()
    record_count = 0

    for raw_tag, _offset, _size, _flags in iter_records(esm_path):
        counts[raw_tag.decode("ascii")] += 1
        record_count += 1

    return {
        "file": str(esm_path),
        "size_bytes": file_size,
        "records": record_count,
        "record_types": dict(sorted(counts.items())),
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "path",
        type=Path,
        help="Morrowind install directory, Data Files directory, or ESM file",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="print the report as JSON",
    )
    args = parser.parse_args()

    try:
        report = inspect_esm(find_esm(args.path))
    except (OSError, ESMFormatError) as error:
        print(f"ESM inspection failed: {error}", file=sys.stderr)
        return 1

    if args.json:
        print(json.dumps(report, indent=2))
    else:
        print(f"File: {report['file']}")
        print(f"Size: {report['size_bytes']:,} bytes")
        print(f"Records: {report['records']:,}")
        print("Record types:")
        for tag, count in report["record_types"].items():
            print(f"  {tag}: {count:,}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
