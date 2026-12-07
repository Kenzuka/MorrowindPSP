#!/usr/bin/env python3
"""Compile Morrowind SCPT records into a bounded MWS1 syntax-tree package.

MWScript parsing follows MW3DS's GPL-3.0-or-later compiler; see LICENSE.
"""

from __future__ import annotations

import argparse
import math
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

from inspect_esm import ESMFormatError, find_esm, iter_records
from build_dialogue import read_speakers, read_topics, speaker_filter_matches
from vendor import mw3ds_script

HEADER = struct.Struct("<4sIIIIIIIIIII")
SCRIPT = struct.Struct("<IIII")
LOCAL = struct.Struct("<IB3x")
GLOBAL = struct.Struct("<IfB3x")
NODE = struct.Struct("<BBHfII")
EDGE = struct.Struct("<I")
RECORD_HEADER_SIZE = 16

NODE_NONE = 0
NODE_NUMBER = 1
NODE_STRING = 2
NODE_LIST = 3

LOCAL_TYPES = {"unknown": 0, "short": 1, "long": 2, "float": 3}


def subrecords(stream, size):
    end = stream.tell() + size
    while stream.tell() < end:
        header = stream.read(8)
        if len(header) != 8:
            raise ESMFormatError("Truncated script subrecord header")
        tag, length = struct.unpack("<4sI", header)
        if length > end - stream.tell():
            raise ESMFormatError(f"Script subrecord {tag!r} exceeds its record")
        value = stream.read(length)
        if len(value) != length:
            raise ESMFormatError(f"Truncated script subrecord {tag!r}")
        yield tag.decode("ascii"), value


def decode_text(value: bytes) -> str:
    return value.split(b"\0", 1)[0].decode("cp1252")


def read_script_records(path: Path) -> tuple[dict[str, str], dict[str, tuple[str, float]]]:
    scripts: dict[str, str] = {}
    globals_: dict[str, tuple[str, float]] = {}
    with path.open("rb") as stream:
        for tag, offset, size, flags in iter_records(path):
            if flags & 0x20:
                continue
            if tag not in (b"SCPT", b"GLOB"):
                continue
            stream.seek(offset + RECORD_HEADER_SIZE)
            fields = dict(subrecords(stream, size))
            if tag == b"SCPT":
                header = fields.get("SCHD", b"")
                if len(header) < 32 or "SCTX" not in fields:
                    continue
                name = decode_text(header[:32]).casefold()
                source = decode_text(fields["SCTX"])
                if name and source:
                    scripts[name] = source
            else:
                name = decode_text(fields.get("NAME", b"")).casefold()
                global_type = decode_text(fields.get("FNAM", b"f")).casefold()[:1]
                raw_value = fields.get("FLTV", b"")
                value = struct.unpack_from("<f", raw_value)[0] if len(raw_value) >= 4 else 0.0
                if global_type not in ("s", "l", "f"):
                    global_type = "f"
                if global_type in ("s", "l"):
                    if (not math.isfinite(value) or value < -2147483648.0
                            or value > 2147483520.0):
                        integer = -2147483648
                    else:
                        integer = int(value)
                    if global_type == "s":
                        integer = ((integer + 32768) & 0xFFFF) - 32768
                    value = float(integer)
                elif not math.isfinite(value):
                    value = 0.0
                if name:
                    globals_[name] = (global_type, value)
    return scripts, globals_


@dataclass
class PackageBuilder:
    strings: bytearray
    string_offsets: dict[str, int]
    nodes: list[tuple[int, int, int, float, int, list[int]]]
    edges: list[int]

    @classmethod
    def create(cls) -> PackageBuilder:
        return cls(bytearray(), {}, [], [])

    def add_string(self, value: str) -> int:
        if value in self.string_offsets:
            return self.string_offsets[value]
        offset = len(self.strings)
        self.strings.extend(value.encode("cp1252", "replace") + b"\0")
        self.string_offsets[value] = offset
        return offset

    def add_node(self, value) -> int:
        node_index = len(self.nodes)
        self.nodes.append((NODE_NONE, 0, 0, 0.0, 0, []))
        if value is None:
            record = (NODE_NONE, 0, 0, 0.0, 0, [])
        elif isinstance(value, bool):
            record = (NODE_NUMBER, 0, 0, float(value), 0, [])
        elif isinstance(value, (int, float)):
            numeric = float(value)
            if not math.isfinite(numeric):
                raise ValueError("MWScript compiler returned a non-finite numeric node")
            record = (NODE_NUMBER, 0, 0, numeric, 0, [])
        elif isinstance(value, str):
            record = (NODE_STRING, 0, 0, 0.0, self.add_string(value), [])
        elif isinstance(value, list):
            children = [self.add_node(child) for child in value]
            record = (NODE_LIST, 0, len(children), 0.0, 0, children)
        else:
            raise ValueError(f"Unsupported MWScript syntax node: {type(value).__name__}")
        self.nodes[node_index] = record
        return node_index

    def write(self, scripts, globals_, destination: Path) -> None:
        script_rows = []
        local_rows = []
        global_rows = []
        for name, compiled in scripts:
            local_first = len(local_rows)
            for kind, local_name in compiled["locals"]:
                local_type = LOCAL_TYPES.get(kind)
                if local_type is None:
                    raise ValueError(f"Unknown MWScript local type: {kind}")
                local_rows.append((self.add_string(local_name), local_type))
            root = self.add_node(compiled["body"])
            script_rows.append((self.add_string(name), local_first,
                                len(local_rows) - local_first, root))
        for name, (global_type, value) in sorted(globals_.items()):
            if not math.isfinite(value):
                raise ValueError(f"Global {name} has a non-finite initial value")
            global_type_code = {"s": 1, "l": 2, "f": 3}.get(global_type)
            if global_type_code is None:
                raise ValueError(f"Unknown global type for {name}: {global_type}")
            global_rows.append((self.add_string(name), value, global_type_code))

        node_rows = []
        for kind, opcode, child_count, number, text_offset, children in self.nodes:
            edge_first = len(self.edges)
            self.edges.extend(children)
            node_rows.append((kind, opcode, child_count, number, text_offset, edge_first))

        script_offset = HEADER.size
        local_offset = script_offset + len(script_rows) * SCRIPT.size
        global_offset = local_offset + len(local_rows) * LOCAL.size
        node_offset = global_offset + len(global_rows) * GLOBAL.size
        edge_offset = node_offset + len(node_rows) * NODE.size
        string_offset = edge_offset + len(self.edges) * EDGE.size
        destination.parent.mkdir(parents=True, exist_ok=True)
        with destination.open("wb") as output:
            output.write(HEADER.pack(b"MWS1", 2, len(script_rows), len(local_rows),
                                     len(node_rows), len(self.edges), len(global_rows),
                                     script_offset, local_offset, global_offset,
                                     node_offset, edge_offset))
            for row in script_rows:
                output.write(SCRIPT.pack(row[0] + string_offset, row[1], row[2], row[3]))
            for name_offset, local_type in local_rows:
                output.write(LOCAL.pack(name_offset + string_offset, local_type))
            for name_offset, value, global_type in global_rows:
                output.write(GLOBAL.pack(name_offset + string_offset, value, global_type))
            for kind, opcode, child_count, number, text_offset, edge_first in node_rows:
                output.write(NODE.pack(kind, opcode, child_count, number,
                                       text_offset + string_offset if kind == NODE_STRING else 0,
                                       edge_first))
            for child in self.edges:
                output.write(EDGE.pack(child))
            output.write(self.strings)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="Morrowind install, Data Files, or ESM path")
    parser.add_argument("output", type=Path, help="output MWS1 package path")
    parser.add_argument("--cell-manifest", type=Path, action="append", required=True,
                        help="staged cell manifest used to select dialogue speakers")
    args = parser.parse_args()
    try:
        esm = find_esm(args.path)
        source_scripts, globals_ = read_script_records(esm)
        global_types = {global_name: value[0] for global_name, value in globals_.items()}
        compiled = []
        compiled_by_name = {}
        for name, source in sorted(source_scripts.items()):
            script = mw3ds_script.compile_script(source, global_types)
            compiled.append((name, script))
            compiled_by_name[name] = script

        import json
        actor_ids = set()
        for manifest_path in args.cell_manifest:
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
            actor_ids.update(str(reference["object_id"]).casefold()
                             for reference in manifest.get("references", [])
                             if reference.get("actor_mesh"))
        speakers = read_speakers(esm, actor_ids)
        actor_script_count = 0
        for speaker in speakers:
            speaker_script = compiled_by_name.get(speaker.script_id.casefold())
            if speaker_script is None:
                continue
            compiled.append((f"@actor/{speaker.id}".casefold(), speaker_script))
            actor_script_count += 1
        dialogue_script_count = 0
        compile_errors = 0
        for topic in read_topics(esm):
            for response in topic.responses:
                if not response.info_id or not response.result_script.strip():
                    continue
                for speaker in speakers:
                    if not speaker_filter_matches(response, speaker):
                        continue
                    speaker_script = compiled_by_name.get(speaker.script_id)
                    local_defs = speaker_script["locals"] if speaker_script else []
                    local_names = [name for _kind, name in local_defs]
                    try:
                        body = mw3ds_script.compile_snippet(
                            response.result_script, global_types, local_names)
                    except (mw3ds_script.ScriptError, IndexError):
                        compile_errors += 1
                        continue
                    script_name = f"@dialogue/{response.info_id}/{speaker.id}".casefold()
                    compiled.append((script_name, {"locals": local_defs, "body": body}))
                    dialogue_script_count += 1
        compiled.sort(key=lambda item: item[0])
        package = PackageBuilder.create()
        package.write(compiled, globals_, args.output)
    except (OSError, ESMFormatError, ValueError, struct.error,
            mw3ds_script.ScriptError) as error:
        print(f"Script conversion failed: {error}", file=sys.stderr)
        return 1
    print(f"Wrote {len(source_scripts)} base scripts, {actor_script_count} actor script "
          f"instances, and {dialogue_script_count} "
          f"speaker-specific dialogue scripts ({compile_errors} unsupported result scripts), "
          f"{len(package.nodes)} syntax nodes, "
          f"{len(globals_)} globals, and {len(package.edges)} child links "
          f"to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
