#!/usr/bin/env python3
"""List and extract files from an uncompressed Morrowind BSA archive."""

from __future__ import annotations

import argparse
import os
import struct
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from typing import Iterator

BSA_HEADER = struct.Struct("<III")
BSA_ENTRY = struct.Struct("<II")
BSA_VERSION_UNCOMPRESSED = 0x100
COPY_CHUNK_SIZE = 1024 * 1024


class BSAFormatError(ValueError):
    """Raised when an archive is not a valid supported Morrowind BSA."""


@dataclass(frozen=True)
class BSAEntry:
    name: str
    size: int
    offset: int


def normalized_name(name: str) -> str:
    return name.replace("\\", "/").casefold()


class BSAArchive:
    """Read an original version 0x100 BSA without loading file payloads."""

    def __init__(self, path: Path, encoding: str = "cp1252") -> None:
        self.path = path
        self.entries = self._read_directory(encoding)
        self._entry_by_name: dict[str, BSAEntry] = {}
        for entry in self.entries:
            self._entry_by_name.setdefault(normalized_name(entry.name), entry)

    def _read_directory(self, encoding: str) -> list[BSAEntry]:
        archive_size = self.path.stat().st_size
        with self.path.open("rb") as archive:
            raw_header = archive.read(BSA_HEADER.size)
            if len(raw_header) != BSA_HEADER.size:
                raise BSAFormatError("Archive is smaller than its 12-byte header")
            version, directory_size, file_count = BSA_HEADER.unpack(raw_header)
            if version != BSA_VERSION_UNCOMPRESSED:
                raise BSAFormatError(
                    f"Unsupported BSA version 0x{version:08X}; expected 0x00000100"
                )

            table_size = file_count * 12
            if table_size > directory_size:
                raise BSAFormatError("File tables exceed the declared directory size")
            data_start = BSA_HEADER.size + directory_size + file_count * 8
            if data_start > archive_size:
                raise BSAFormatError("Directory and hash table extend beyond archive")

            file_info: list[tuple[int, int]] = []
            for index in range(file_count):
                raw_entry = archive.read(BSA_ENTRY.size)
                if len(raw_entry) != BSA_ENTRY.size:
                    raise BSAFormatError(f"Truncated file entry {index}")
                file_info.append(BSA_ENTRY.unpack(raw_entry))
            name_offsets_raw = archive.read(file_count * 4)
            if len(name_offsets_raw) != file_count * 4:
                raise BSAFormatError("Truncated filename offset table")
            name_offsets = struct.unpack(f"<{file_count}I", name_offsets_raw) if file_count else ()

            name_buffer_size = directory_size - table_size
            name_buffer = archive.read(name_buffer_size)
            if len(name_buffer) != name_buffer_size:
                raise BSAFormatError("Truncated filename buffer")
            if archive.tell() != BSA_HEADER.size + directory_size:
                raise BSAFormatError("Filename table does not match directory size")

            hash_table_size = file_count * 8
            if len(archive.read(hash_table_size)) != hash_table_size:
                raise BSAFormatError("Truncated BSA hash table")

        entries: list[BSAEntry] = []
        for index, ((size, relative_offset), name_offset) in enumerate(
            zip(file_info, name_offsets, strict=True)
        ):
            if name_offset >= len(name_buffer):
                raise BSAFormatError(f"Filename offset {index} is outside filename buffer")
            name_end = name_buffer.find(b"\0", name_offset)
            if name_end < 0:
                raise BSAFormatError(f"Filename {index} is not null-terminated")
            try:
                name = name_buffer[name_offset:name_end].decode(encoding)
            except UnicodeDecodeError as error:
                raise BSAFormatError(
                    f"Filename {index} cannot be decoded as {encoding}"
                ) from error

            absolute_offset = data_start + relative_offset
            if absolute_offset > archive_size or size > archive_size - absolute_offset:
                raise BSAFormatError(
                    f"Asset {name!r} points outside the {archive_size}-byte archive"
                )
            entries.append(BSAEntry(name, size, absolute_offset))
        return entries

    def find(self, name: str) -> BSAEntry | None:
        return self._entry_by_name.get(normalized_name(name))

    def iter_entries(self, contains: str | None = None) -> Iterator[BSAEntry]:
        folded_filter = contains.casefold() if contains else None
        for entry in self.entries:
            if folded_filter is None or folded_filter in entry.name.casefold():
                yield entry

    def extract(self, entry: BSAEntry, output_path: Path) -> None:
        output_path.parent.mkdir(parents=True, exist_ok=True)
        temporary_path: Path | None = None
        remaining = entry.size
        try:
            with tempfile.NamedTemporaryFile(
                mode="wb", dir=output_path.parent,
                prefix=f".{output_path.name}.", delete=False
            ) as output:
                temporary_path = Path(output.name)
                with self.path.open("rb") as archive:
                    archive.seek(entry.offset)
                    while remaining:
                        chunk = archive.read(min(remaining, COPY_CHUNK_SIZE))
                        if not chunk:
                            raise BSAFormatError(f"Truncated payload for {entry.name!r}")
                        output.write(chunk)
                        remaining -= len(chunk)
                output.flush()
                os.fsync(output.fileno())
            temporary_path.replace(output_path)
        except OSError:
            if temporary_path is not None:
                temporary_path.unlink(missing_ok=True)
            raise
        except BSAFormatError:
            if temporary_path is not None:
                temporary_path.unlink(missing_ok=True)
            raise


def safe_asset_path(name: str) -> Path:
    normalized = name.replace("\\", "/")
    asset_path = PurePosixPath(normalized)
    if asset_path.is_absolute() or any(part in ("", ".", "..") for part in asset_path.parts):
        raise BSAFormatError(f"Unsafe archive asset path: {name!r}")
    return Path(*asset_path.parts)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    subparsers = parser.add_subparsers(dest="command", required=True)

    list_parser = subparsers.add_parser("list", help="list archive entries")
    list_parser.add_argument("archive", type=Path)
    list_parser.add_argument("--contains", help="show names containing this text")
    list_parser.add_argument("--encoding", default="cp1252")

    extract_parser = subparsers.add_parser("extract", help="extract one archive asset")
    extract_parser.add_argument("archive", type=Path)
    extract_parser.add_argument("asset", help=r"archive path, e.g. meshes\x\door.nif")
    extract_parser.add_argument("--output", type=Path,
                                help="destination file (default: build/assets/<archive path>)")
    extract_parser.add_argument("--encoding", default="cp1252")

    args = parser.parse_args()
    try:
        bsa = BSAArchive(args.archive, args.encoding)
        if args.command == "list":
            entries = list(bsa.iter_entries(args.contains))
            print(f"Archive: {args.archive}")
            print(f"Entries: {len(bsa.entries):,}")
            for entry in entries:
                print(f"{entry.size:>9,}  {entry.name}")
            return 0

        entry = bsa.find(args.asset)
        if entry is None:
            raise BSAFormatError(f"Asset not found in archive: {args.asset}")
        output_path = args.output or Path("build/assets") / safe_asset_path(entry.name)
        bsa.extract(entry, output_path)
        print(f"Extracted {entry.name} ({entry.size:,} bytes) to {output_path}")
    except (OSError, BSAFormatError) as error:
        print(f"BSA operation failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
