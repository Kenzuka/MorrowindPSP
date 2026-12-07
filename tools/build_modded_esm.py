#!/usr/bin/env python3
"""Merge an OpenMW-ordered Morrowind content list into a PSP-readable ESM."""

from __future__ import annotations

import argparse
import json
import os
import struct
import sys
import tempfile
from pathlib import Path
from typing import Any

from build_esm_index import build_index
from inspect_esm import ESMFormatError, find_esm, iter_records

TOP_RECORD = struct.Struct("<4sIII")
SUBRECORD = struct.Struct("<4sI")
HEDR_MIN_SIZE = 300


def configure_mw3ds(install_dir: Path, encoding: str,
                    plugins: tuple[str, ...], tribunal: bool,
                    bloodmoon: bool):
    codecs = {"cp1252": "win1252", "cp1250": "win1250", "cp1251": "win1251"}
    if encoding.casefold() not in codecs:
        raise ValueError(f"Unsupported encoding {encoding!r}; use cp1252, cp1250, or cp1251")
    os.environ["MW3DS_MORROWIND_DIR"] = str(install_dir)
    os.environ["MW3DS_ENCODING"] = codecs[encoding.casefold()]
    os.environ["MW3DS_PLUGINS"] = ";".join(plugins)
    os.environ["MW3DS_TRIBUNAL"] = "1" if tribunal else "0"
    os.environ["MW3DS_BLOODMOON"] = "1" if bloodmoon else "0"

    tools_dir = str(Path(__file__).parent)
    actor_dir = str(Path(__file__).parent / "vendor" / "mw3ds_actor")
    for path in (tools_dir, actor_dir):
        if path not in sys.path:
            sys.path.insert(0, path)
    import mwfiles

    mwfiles.MORROWIND_DIR = install_dir
    mwfiles.DATA_FILES = mwfiles.game_path(install_dir, "Data Files")
    mwfiles.PLUGINS = list(plugins)
    mwfiles.TRIBUNAL = "Tribunal.esm"
    mwfiles.BLOODMOON = "Bloodmoon.esm"
    mwfiles.ENCODING = codecs[encoding.casefold()]
    mwfiles.CODEC = encoding.casefold()
    mwfiles._merged = None
    return mwfiles


def serialize_record(record: Any) -> bytes:
    tag = record.tag.encode("ascii")
    if len(tag) != 4:
        raise ESMFormatError(f"Invalid top-level record tag {record.tag!r}")
    body = bytearray()
    for sub_tag, value in record.subs:
        raw_tag = sub_tag.encode("ascii")
        if len(raw_tag) != 4 or len(value) > 0xFFFFFFFF:
            raise ESMFormatError(f"Invalid {record.tag} subrecord {sub_tag!r}")
        body.extend(SUBRECORD.pack(raw_tag, len(value)))
        body.extend(value)
    if len(body) > 0xFFFFFFFF:
        raise ESMFormatError(f"{record.tag} record is too large")
    return TOP_RECORD.pack(tag, len(body), 0, record.flags) + body


def update_header_record(header: Any, merged_record_count: int) -> None:
    for index, (tag, value) in enumerate(header.subs):
        if tag != "HEDR":
            continue
        if len(value) < HEDR_MIN_SIZE:
            raise ESMFormatError("TES3 HEDR is too short to update the merged record count")
        updated = bytearray(value)
        struct.pack_into("<I", updated, 296, merged_record_count)
        header.subs[index] = (tag, bytes(updated))
        return
    raise ESMFormatError("TES3 header has no HEDR subrecord")


def write_modded_esm(install_dir: Path, output_dir: Path,
                     plugins: tuple[str, ...] = (),
                     tribunal: bool = False, bloodmoon: bool = False,
                     encoding: str = "cp1252") -> tuple[Path, Path, dict[str, object]]:
    base_esm = find_esm(install_dir)
    output_dir = output_dir.resolve()
    output_esm = output_dir / "Morrowind.esm"
    output_index = Path(f"{output_esm}.mwidx")
    if output_esm == base_esm.resolve():
        raise ValueError("Output must be outside the original Data Files directory")

    mwfiles = configure_mw3ds(base_esm.parent.parent, encoding,
                              plugins, tribunal, bloodmoon)
    load_order = mwfiles.load_order()
    merged_records = list(mwfiles.read_game())
    headers = list(mwfiles.read_records(base_esm, {"TES3"}))
    if len(headers) != 1:
        raise ESMFormatError("Expected exactly one TES3 header record")
    header = headers[0]
    update_header_record(header, len(merged_records))

    output_dir.mkdir(parents=True, exist_ok=True)
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="wb", dir=output_dir, prefix=".Morrowind.esm.", delete=False
        ) as output:
            temporary_path = Path(output.name)
            output.write(serialize_record(header))
            for record in merged_records:
                output.write(serialize_record(record))
            output.flush()
            os.fsync(output.fileno())
        actual_count = sum(1 for _ in iter_records(temporary_path))
        if actual_count != len(merged_records) + 1:
            raise ESMFormatError("Merged ESM record count did not validate")
        temporary_path.replace(output_esm)
    except OSError:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise
    except Exception:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise

    build_index(output_esm, output_index)
    manifest = {
        "source": str(base_esm),
        "load_order": [path.name for path in load_order],
        "record_count": len(merged_records),
        "encoding": encoding.casefold(),
        "merged_esm": str(output_esm),
        "index": str(output_index),
    }
    (output_dir / "content.json").write_text(json.dumps(manifest, indent=2),
                                             encoding="utf-8")
    return output_esm, output_index, manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path,
                        help="Morrowind install directory, Data Files directory, or Morrowind.esm")
    parser.add_argument("--output-dir", type=Path,
                        default=Path("build/modded-content"),
                        help="output directory for merged Morrowind.esm and index")
    parser.add_argument("--plugin", action="append", default=[], metavar="FILE.ESP",
                        help="enabled plugin in load order; repeat in OpenMW content-list order")
    parser.add_argument("--tribunal", action="store_true",
                        help="load Tribunal.esm after Morrowind.esm")
    parser.add_argument("--bloodmoon", action="store_true",
                        help="load Bloodmoon.esm after Tribunal.esm when enabled")
    parser.add_argument("--encoding", default="cp1252",
                        help="Morrowind text encoding (cp1252, cp1250, or cp1251)")
    args = parser.parse_args()
    try:
        esm, index, manifest = write_modded_esm(
            args.path, args.output_dir, tuple(args.plugin), args.tribunal,
            args.bloodmoon, args.encoding)
    except (OSError, ValueError, ESMFormatError, struct.error) as error:
        print(f"Merged ESM build failed: {error}", file=sys.stderr)
        return 1
    print(f"Load order: {', '.join(manifest['load_order'])}")
    print(f"Merged records: {manifest['record_count']:,}")
    print(f"ESM: {esm} ({esm.stat().st_size:,} bytes)")
    print(f"Index: {index} ({index.stat().st_size:,} bytes)")
    print(f"Manifest: {args.output_dir / 'content.json'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
