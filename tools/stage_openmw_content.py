#!/usr/bin/env python3
"""Stage OpenMW-ordered TES3 masters/plugins and per-file indexes for PSP."""

from __future__ import annotations

import argparse
import json
import shutil
import sys
import struct
from pathlib import Path

from build_esm_index import build_index
from inspect_esm import ESMFormatError
from openmw_config import OpenMWConfigError, inspect_openmw_config


SUPPORTED_CONTENT_EXTENSIONS = {".esm", ".esp"}
MAX_CONTENT_SOURCES = 32
CONTENT_LIST_HEADER = struct.Struct("<4sHHII")
CONTENT_LIST_MAGIC = b"MCL2"
CONTENT_LIST_VERSION = 3
CONTENT_LIST_ENCODINGS = {"win1250": 0, "win1251": 1, "win1252": 2}
HUD_COLOR_FILE = struct.Struct("<4s9B")
HUD_COLOR_KEYS = (
    ("FontColor_color_health", (200, 60, 30)),
    ("FontColor_color_magic", (53, 69, 159)),
    ("FontColor_color_fatigue", (0, 150, 60)),
)
ESM_RECORD_HEADER = struct.Struct("<4sIII")
ESM_SUBRECORD_HEADER = struct.Struct("<4sI")


def read_master_names(path: Path, encoding: str = "win1252") -> list[str]:
    """Read MAST names from the bounded TES3 header record."""
    with path.open("rb") as stream:
        header = stream.read(ESM_RECORD_HEADER.size)
        if len(header) != ESM_RECORD_HEADER.size:
            raise ESMFormatError(f"Truncated TES3 header in {path}")
        tag, data_size, _unknown, _flags = ESM_RECORD_HEADER.unpack(header)
        if tag != b"TES3" or data_size > path.stat().st_size - ESM_RECORD_HEADER.size:
            raise ESMFormatError(f"Invalid TES3 header record in {path}")
        remaining = data_size
        masters: list[str] = []
        while remaining:
            raw = stream.read(ESM_SUBRECORD_HEADER.size)
            if len(raw) != ESM_SUBRECORD_HEADER.size:
                raise ESMFormatError(f"Truncated TES3 subrecord in {path}")
            sub_tag, sub_size = ESM_SUBRECORD_HEADER.unpack(raw)
            remaining -= ESM_SUBRECORD_HEADER.size
            if sub_size > remaining:
                raise ESMFormatError(f"TES3 subrecord exceeds header in {path}")
            payload = stream.read(sub_size)
            if len(payload) != sub_size:
                raise ESMFormatError(f"Truncated TES3 subrecord payload in {path}")
            remaining -= sub_size
            if sub_tag == b"MAST":
                if not payload or payload[-1] != 0:
                    raise ESMFormatError(f"Invalid MAST filename in {path}")
                codec = {"win1250": "cp1250", "win1251": "cp1251",
                         "win1252": "cp1252"}[encoding]
                masters.append(payload[:-1].decode(codec))
    return masters


def read_hud_colors(fallbacks: dict[str, str]) -> dict[str, tuple[int, int, int]]:
    colors = {}
    for key, default in HUD_COLOR_KEYS:
        value = fallbacks.get(key)
        if value is None:
            colors[key] = default
            continue
        try:
            channels = tuple(int(channel.strip()) for channel in value.split(","))
        except ValueError as error:
            raise ValueError(f"Invalid OpenMW fallback color {key}={value!r}") from error
        if len(channels) != 3 or any(channel < 0 or channel > 255 for channel in channels):
            raise ValueError(f"Invalid OpenMW fallback color {key}={value!r}")
        colors[key] = channels
    return colors


def stage_content(config_path: Path, output: Path,
                  tokens: dict[str, Path] | None = None,
                  encoding: str = "win1252") -> dict[str, object]:
    encoding = encoding.casefold()
    if encoding not in CONTENT_LIST_ENCODINGS:
        raise ValueError(f"Unsupported OpenMW ESM encoding: {encoding}")
    codec = {"win1250": "cp1250", "win1251": "cp1251",
             "win1252": "cp1252"}[encoding]
    config = inspect_openmw_config(config_path, tokens)
    hud_colors = read_hud_colors(config["fallbacks"])
    entries = config["content"]
    if not entries:
        raise ValueError("OpenMW config has no content entries")
    if len(entries) > MAX_CONTENT_SOURCES:
        raise ValueError(f"PSP content list exceeds {MAX_CONTENT_SOURCES} files")

    sources: list[tuple[str, Path]] = []
    for entry in entries:
        name = str(entry["name"])
        resolved = entry["path"]
        if resolved is None:
            raise ValueError(f"Configured content file is missing: {name}")
        source = Path(str(resolved)).resolve()
        if source.suffix.casefold() not in SUPPORTED_CONTENT_EXTENSIONS:
            raise ValueError(
                f"PSP staging currently accepts TES3 .esm/.esp only; unsupported content: {name}"
            )
        sources.append((name, source))

    available: dict[str, int] = {}
    master_names: list[list[str]] = []
    for order, (_name, source) in enumerate(sources):
        masters = read_master_names(source, encoding)
        master_names.append(masters)
        for master in masters:
            master_key = Path(master.replace("\\", "/")).name.casefold()
            if master_key not in available:
                raise ValueError(f"Missing master {master!r} required by {source.name}")
            if available[master_key] >= order:
                raise ValueError(
                    f"Master {master!r} must load before dependent {source.name}"
                )
        available[source.name.casefold()] = order

    output = output.resolve()
    for _name, source in sources:
        if output == source or output in source.parents or source.parent in output.parents:
            raise ValueError("Output directory must not contain or replace a source content file")

    content_dir = output / "content"
    content_dir.mkdir(parents=True, exist_ok=True)
    staged = []
    for order, (name, source) in enumerate(sources):
        staged_name = f"{order:04d}{source.suffix.casefold()}"
        destination = content_dir / staged_name
        index_destination = Path(f"{destination}.mwidx")
        shutil.copyfile(source, destination)
        record_count = build_index(destination, index_destination)
        staged.append({
            "order": order,
            "name": name,
            "master_name": source.name,
            "file": f"content/{staged_name}",
            "index": f"content/{staged_name}.mwidx",
            "record_count": record_count,
            "size": destination.stat().st_size,
            "masters": master_names[order],
        })

    content_list_path = output / "openmw-content.mcl"
    temporary_list = content_list_path.with_suffix(".mcl.tmp")
    with temporary_list.open("wb") as stream:
        stream.write(CONTENT_LIST_HEADER.pack(CONTENT_LIST_MAGIC,
                                              CONTENT_LIST_VERSION,
                                              CONTENT_LIST_HEADER.size,
                                              len(staged),
                                              CONTENT_LIST_ENCODINGS[encoding]))
        for entry in staged:
            path_bytes = entry["file"].encode("ascii")
            try:
                name_bytes = str(entry["master_name"]).encode(codec)
            except UnicodeEncodeError as error:
                raise ValueError(
                    f"Plugin filename is not representable in {encoding}: {entry['master_name']}"
                ) from error
            if not path_bytes or len(path_bytes) > 511:
                raise ValueError(f"Staged content path is too long: {entry['file']}")
            if not name_bytes or len(name_bytes) > 511:
                raise ValueError(f"Original plugin name is too long: {entry['master_name']}")
            stream.write(struct.pack("<HH", len(path_bytes), len(name_bytes)))
            stream.write(path_bytes)
            stream.write(name_bytes)
    temporary_list.replace(content_list_path)

    hud_color_path = output / "hud-colors.bin"
    color_channels = [channel for key, _default in HUD_COLOR_KEYS
                      for channel in hud_colors[key]]
    hud_color_path.write_bytes(HUD_COLOR_FILE.pack(b"HCF1", *color_channels))

    manifest = {
        "format": "openmw-content-order-v3",
        "encoding": encoding,
        "source_config": [Path(path).name for path in config["config_chain"]],
        "content": staged,
        "fallback_archives": [entry["name"] for entry in config["fallback_archives"]],
        "hud_colors": {key: list(value) for key, value in hud_colors.items()},
        "hud_color_file": "hud-colors.bin",
        "runtime_list": "openmw-content.mcl",
        "note": "Plugins are staged in OpenMW order after TES3 master presence/order validation. Runtime parses references through OpenMW using the selected ESM encoding, then performs bounded same-cell overrides, deletion tracking, and exterior MVRF interaction-reference loading. Typed record stores, complete world/package merging, and BSA staging remain incomplete.",
    }
    manifest_path = output / "openmw-content.json"
    manifest_path.write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    return manifest


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("config", type=Path, help="root openmw.cfg or its containing directory")
    parser.add_argument("output", type=Path, help="PSP data directory to receive content/ and manifest")
    parser.add_argument("--encoding", choices=sorted(CONTENT_LIST_ENCODINGS),
                        default="win1252",
                        help="OpenMW --encoding value used for TES3 data (default: win1252)")
    parser.add_argument("--token", action="append", default=[], metavar="TOKEN=PATH",
                        help="map an OpenMW path token, for example ?userdata?=/path")
    args = parser.parse_args()
    tokens: dict[str, Path] = {}
    for value in args.token:
        if "=" not in value:
            parser.error(f"invalid --token {value!r}; expected TOKEN=PATH")
        name, path = value.split("=", 1)
        if not name.startswith("?") or not name.endswith("?"):
            parser.error(f"invalid token name {name!r}; expected a name such as ?userdata?")
        tokens[name] = Path(path).resolve()
    try:
        manifest = stage_content(args.config, args.output, tokens, args.encoding)
    except (OSError, ValueError, OpenMWConfigError, ESMFormatError) as error:
        print(f"OpenMW content staging failed: {error}", file=sys.stderr)
        return 1
    print(f"Staged {len(manifest['content'])} content files in configured load order")
    print(f"Manifest: {args.output / 'openmw-content.json'}")
    print(f"Runtime list: {args.output / 'openmw-content.mcl'}")
    for entry in manifest["content"]:
        print(f"  {entry['order']:04d} {entry['name']}: {entry['record_count']:,} records")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
