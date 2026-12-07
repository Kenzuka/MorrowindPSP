#!/usr/bin/env python3
"""Convert Morrowind DIAL/INFO records to a compact PSP dialogue package.

The package keeps response conditions and speaker filters intact so runtime
selection can follow the existing Morrowind rules instead of flattening lines
into unconditional text. Its record model and PNAM ordering follow the GPL-3.0-or-later
MW3DS converter and OpenMW's ESM3 dialogue definitions; see LICENSE.
"""

from __future__ import annotations

import argparse
import math
import os
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path

from inspect_esm import ESMFormatError, find_esm, iter_records

HEADER = struct.Struct("<4sIIIIIIII")
TOPIC = struct.Struct("<IIII")
RESPONSE = struct.Struct("<IIIIiiiiiiiiII")
CONDITION = struct.Struct("<BBHfI")
SPEAKER = struct.Struct("<IIIIIIiiiiiiiiiII18iIIi")
GLOBAL = struct.Struct("<If")
TOPIC_REFERENCE = struct.Struct("<I")
RECORD_HEADER_SIZE = 16


def subrecords(stream, size):
    end = stream.tell() + size
    while stream.tell() < end:
        header = stream.read(8)
        if len(header) != 8:
            raise ESMFormatError("Truncated dialogue subrecord header")
        tag, length = struct.unpack("<4sI", header)
        if length > end - stream.tell():
            raise ESMFormatError(f"Dialogue subrecord {tag!r} exceeds its record")
        value = stream.read(length)
        if len(value) != length:
            raise ESMFormatError(f"Truncated dialogue subrecord {tag!r}")
        yield tag.decode("ascii"), value


def text(raw: bytes | None) -> str:
    if raw is None:
        return ""
    return raw.split(b"\0", 1)[0].decode("cp1252")


@dataclass
class Response:
    text: str
    sound: str
    filters: list[str]
    sex: int
    rank: int
    disposition: int
    conditions: list[tuple[int, int, int, float, str]] = field(default_factory=list)
    info_id: str = ""
    previous_id: str = ""
    result_script: str = ""
    flags: int = 0


@dataclass
class Topic:
    name: str
    kind: int
    responses: list[Response] = field(default_factory=list)


@dataclass
class Speaker:
    id: str
    race: str
    class_id: str
    faction: str
    name: str
    sex: int
    rank: int
    disposition: int
    creature: int
    level: int
    fight: int
    hello: int
    alarm: int
    flee: int
    script_id: str = ""
    first_topic: int = 0
    topic_count: int = 0
    attributes: tuple[int, ...] = (0,) * 8
    health: int = 0
    fatigue: int = 0
    hand_to_hand: int = 0
    creature_combat: int = 0
    creature_attacks: tuple[int, ...] = (0, 0, 0, 0, 0, 0)
    weapon_id: str = ""
    ammunition_id: str = ""
    ammunition_count: int = -1


@dataclass
class Global:
    id: str
    value: float


def parse_info(fields: list[tuple[str, bytes]]) -> Response:
    values = {tag: value for tag, value in fields}
    data = values.get("DATA", b"")
    disposition = struct.unpack_from("<i", data, 4)[0] if len(data) >= 8 else 0
    rank, sex = struct.unpack_from("<bb", data, 8) if len(data) >= 10 else (-1, -1)
    filters = [text(values.get(tag)).lower() for tag in ("ONAM", "RNAM", "CNAM", "FNAM", "ANAM")]
    conditions = []
    for pos, (tag, raw) in enumerate(fields):
        if tag != "SCVR":
            continue
        encoded = text(raw)
        if len(encoded) < 5:
            continue
        kind = ord(encoded[1])
        function = int(encoded[2:4]) if encoded[2:4].isdigit() else 0
        operator = ord(encoded[4])
        name = encoded[5:].lower()
        value = 0.0
        if pos + 1 < len(fields) and fields[pos + 1][0] in ("INTV", "FLTV"):
            value_raw = fields[pos + 1][1]
            if len(value_raw) >= 4:
                value = struct.unpack_from("<i" if fields[pos + 1][0] == "INTV" else "<f", value_raw)[0]
        conditions.append((kind, operator, function, float(value), name))
    return Response(text(values.get("NAME")), text(values.get("SNAM")), filters,
                    sex, rank, disposition, conditions,
                    text(values.get("INAM")).lower(), text(values.get("PNAM")).lower(),
                    text(values.get("BNAM")), 1 if "QSTN" in values else 0)


def read_topics(path: Path) -> list[Topic]:
    topics: list[Topic] = []
    current: Topic | None = None
    info_fields = None
    with path.open("rb") as stream:
        for tag, offset, size, flags in iter_records(path):
            if tag not in (b"DIAL", b"INFO"):
                continue
            stream.seek(offset + RECORD_HEADER_SIZE)
            fields = list(subrecords(stream, size))
            if tag == b"DIAL":
                if current is not None:
                    if info_fields:
                        current.responses.append(parse_info(info_fields))
                        info_fields = None
                names = {name: raw for name, raw in fields}
                if flags & 0x20 or "DELE" in names:
                    current = None
                    continue
                raw_type = names.get("DATA", b"\0")
                kind = raw_type[0] if raw_type else 0
                current = Topic(text(names.get("NAME")), kind)
                topics.append(current)
            elif current is not None:
                if info_fields:
                    current.responses.append(parse_info(info_fields))
                info_fields = None if flags & 0x20 or any(name == "DELE" for name, _ in fields) else fields
        if current is not None and info_fields:
            current.responses.append(parse_info(info_fields))
    for topic in topics:
        # INFO order follows PNAM links (the order OpenMW's InfoOrder constructs).
        ordered: list[Response] = []
        for response in topic.responses:
            if not response.previous_id:
                ordered.insert(0, response)
            else:
                parent = next((index for index, item in enumerate(ordered)
                               if item.info_id == response.previous_id), None)
                ordered.insert(parent + 1 if parent is not None else len(ordered), response)
        topic.responses = ordered
    return sorted((topic for topic in topics if topic.name),
                  key=lambda topic: topic.name.casefold())


def _npc_autocalc(path: Path):
    """Load ESM records and bind the vendored MW3DS/OpenMW NPC rule helpers."""
    vendor_path = Path(__file__).parent / "vendor" / "mw3ds_actor"
    if str(vendor_path) not in sys.path:
        sys.path.insert(0, str(vendor_path))
    previous_game_dir = os.environ.get("MW3DS_MORROWIND_DIR")
    if previous_game_dir is None:
        os.environ["MW3DS_MORROWIND_DIR"] = str(path.resolve().parent.parent)
    try:
        from mwfiles import load_db
        from npcstats import autocalc, bind, npc_items, npc_stats
    finally:
        if previous_game_dir is None:
            os.environ.pop("MW3DS_MORROWIND_DIR", None)

    database = load_db(path, wanted={"NPC_", "WEAP", "ARMO", "CLOT", "RACE",
                                     "CLAS", "SKIL", "LEVI", "LEVC", "GMST",
                                     "SPEL", "MGEF"})
    bind(database)
    return autocalc, database, npc_stats, npc_items


def read_speakers(path: Path, actor_ids: set[str] | None = None) -> list[Speaker]:
    speakers = []
    autocalc, database, npc_stats, npc_items = _npc_autocalc(path)
    with path.open("rb") as stream:
        for tag, offset, size, flags in iter_records(path):
            if tag not in (b"NPC_", b"CREA") or flags & 0x20:
                continue
            stream.seek(offset + RECORD_HEADER_SIZE)
            fields = list(subrecords(stream, size))
            if any(name == "DELE" for name, _ in fields):
                continue
            values = {name: raw for name, raw in fields}
            actor_id = text(values.get("NAME"))
            if not actor_id:
                continue
            if actor_ids is not None and actor_id.casefold() not in actor_ids:
                continue
            if tag == b"CREA":
                npdt = values.get("NPDT", b"")
                level = struct.unpack_from("<i", npdt, 4)[0] if len(npdt) >= 8 else 1
                aidt = values.get("AIDT", b"")
                hello = struct.unpack_from("<H", aidt)[0] if len(aidt) >= 2 else 30
                fight = aidt[2] if len(aidt) > 2 else 30
                flee = aidt[3] if len(aidt) > 3 else 30
                alarm = aidt[4] if len(aidt) > 4 else 0
                creature_attributes = (0,) * 8
                creature_health = max(level, 1) * 10
                creature_fatigue = max(level, 1) * 10
                creature_combat = 0
                creature_attacks = (1, 3, 0, 0, 0, 0)
                if len(npdt) >= 96:
                    creature_data = struct.unpack_from("<24i", npdt)
                    level = max(creature_data[1], 1)
                    creature_attributes = tuple(max(0, v) for v in creature_data[2:10])
                    creature_health = max(creature_data[10], 1)
                    creature_fatigue = max(creature_data[12], 1)
                    creature_combat = max(0, min(100, creature_data[14]))
                    attacks = tuple(max(0, value) for value in creature_data[17:23])
                    if any(attacks[index] or attacks[index + 1]
                           for index in (0, 2, 4)):
                        creature_attacks = attacks
                if creature_combat == 0:
                    creature_combat = max(1, min(100, fight))
                speakers.append(Speaker(actor_id, "", "", "",
                                        text(values.get("FNAM")) or actor_id,
                                        -1, -1, 0, 1, level, fight, hello, alarm, flee,
                                        text(values.get("SCRI")).casefold(),
                                        attributes=creature_attributes,
                                        health=creature_health,
                                        fatigue=creature_fatigue,
                                        creature_combat=creature_combat,
                                        creature_attacks=creature_attacks))
                continue
            actor_record = database["objects"].get(actor_id.casefold())
            converted_stats = npc_stats(actor_record, database) if actor_record else {}
            npdt = values.get("NPDT", b"")
            if len(npdt) == 12:
                level, disposition, _reputation, rank = struct.unpack_from("<hbbb", npdt)
                level = max(level, 1)
                attributes, skills, health = autocalc(
                    level, database["RACE"].get(text(values.get("RNAM")).casefold()),
                    database["CLAS"].get(text(values.get("CNAM")).casefold()),
                    bool(struct.unpack_from("<I", values.get("FLAG", b"\0" * 4))[0] & 1))
                fatigue = max(1, attributes[0] + attributes[2]
                              + attributes[3] + attributes[5])
                hand_to_hand = skills[26]
            elif len(npdt) >= 47:
                level = struct.unpack_from("<h", npdt)[0]
                attributes = tuple(npdt[2:10])
                disposition = npdt[44]
                rank = struct.unpack_from("<b", npdt, 46)[0]
                skills = tuple(npdt[10:37])
                health, _magicka, fatigue = struct.unpack_from("<3H", npdt, 38)
                hand_to_hand = skills[26]
            else:
                level, disposition, rank = 1, 0, -1
                attributes, skills, health, fatigue, hand_to_hand = (0,) * 8, (0,) * 27, 10, 10, 0
            flags_raw = values.get("FLAG", b"\0\0\0\0")
            actor_flags = struct.unpack_from("<I", flags_raw)[0] if len(flags_raw) >= 4 else 0
            aidt = values.get("AIDT", b"")
            hello = struct.unpack_from("<H", aidt)[0] if len(aidt) >= 2 else 30
            fight = aidt[2] if len(aidt) > 2 else 30
            flee = aidt[3] if len(aidt) > 3 else 30
            alarm = aidt[4] if len(aidt) > 4 else 0
            speakers.append(Speaker(
                actor_id, text(values.get("RNAM")), text(values.get("CNAM")),
                text(values.get("ANAM")), text(values.get("FNAM")) or actor_id,
                actor_flags & 1, rank, disposition, 0,
                level, fight, hello, alarm, flee,
                text(values.get("SCRI")).casefold(), attributes=tuple(attributes),
                health=max(int(health), 1), fatigue=max(int(fatigue), 1),
                hand_to_hand=int(hand_to_hand)))
            speakers[-1].weapon_id = converted_stats.get("weapon", "")
            speakers[-1].ammunition_id = converted_stats.get("ammo", "")
            if speakers[-1].ammunition_id:
                counts = [count for count, item in npc_items(actor_record)
                          if item.casefold() == speakers[-1].ammunition_id.casefold()]
                speakers[-1].ammunition_count = (
                    -1 if any(count < 0 for count in counts) else sum(counts))
    speakers.sort(key=lambda actor: actor.id.casefold())
    return speakers


def speaker_filter_matches(response: Response, speaker: Speaker) -> bool:
    who_id, race, class_id, faction, _cell = response.filters
    if speaker.creature and not who_id:
        return False
    if who_id and who_id != speaker.id.casefold():
        return False
    if not speaker.creature:
        if race and race != speaker.race.casefold():
            return False
        if class_id and class_id != speaker.class_id.casefold():
            return False
        if faction == "ffff":
            if speaker.faction:
                return False
        elif faction and faction != speaker.faction.casefold():
            return False
        if response.rank >= 0 and faction != "ffff" and speaker.rank < response.rank:
            return False
        if response.sex >= 0 and speaker.sex != response.sex:
            return False
    for kind, _op, _function, _value, name in response.conditions:
        if kind == ord('7') and speaker.id.casefold() == name:
            return False
        if kind == ord('8') and speaker.faction.casefold() == name:
            return False
        if kind == ord('9') and speaker.class_id.casefold() == name:
            return False
        if kind == ord('A') and speaker.race.casefold() == name:
            return False
    return True


def build_speaker_topics(topics: list[Topic], speakers: list[Speaker]) -> list[int]:
    """Build static candidate topic ranges; runtime still evaluates current INFO conditions."""
    topic_refs: list[int] = []
    for speaker in speakers:
        speaker.first_topic = len(topic_refs)
        for topic_index, topic in enumerate(topics):
            if topic.kind == 0 and any(speaker_filter_matches(response, speaker)
                                       for response in topic.responses):
                topic_refs.append(topic_index)
        speaker.topic_count = len(topic_refs) - speaker.first_topic
    return topic_refs


def read_globals(path: Path) -> list[Global]:
    globals_ = []
    with path.open("rb") as stream:
        for tag, offset, size, flags in iter_records(path):
            if tag != b"GLOB" or flags & 0x20:
                continue
            stream.seek(offset + RECORD_HEADER_SIZE)
            fields = list(subrecords(stream, size))
            if any(name == "DELE" for name, _ in fields):
                continue
            values = {name: raw for name, raw in fields}
            global_id = text(values.get("NAME"))
            raw_value = values.get("FLTV", b"")
            if not global_id or len(raw_value) < 4:
                continue
            value = struct.unpack_from("<f", raw_value)[0]
            global_type = text(values.get("FNAM")).lower()[:1]
            if global_type in ("s", "l"):
                if not math.isfinite(value) or value < -2147483648.0 or value > 2147483520.0:
                    integer = -2147483648
                else:
                    integer = int(value)
                if global_type == "s":
                    integer = ((integer + 32768) & 0xFFFF) - 32768
                value = float(integer)
            globals_.append(Global(global_id, value))
    globals_.sort(key=lambda value: value.id.casefold())
    return globals_


def write_package(topics: list[Topic], speakers: list[Speaker], globals_: list[Global],
                  topic_refs: list[int],
                  destination: Path) -> tuple[int, int]:
    response_count = sum(len(topic.responses) for topic in topics)
    topic_offset = HEADER.size
    response_offset = topic_offset + len(topics) * TOPIC.size
    response_table_size = response_count * RESPONSE.size
    condition_count = sum(len(response.conditions) for topic in topics for response in topic.responses)
    condition_offset = response_offset + response_table_size
    speaker_offset = condition_offset + condition_count * CONDITION.size
    topic_reference_offset = speaker_offset + len(speakers) * SPEAKER.size
    global_offset = topic_reference_offset + len(topic_refs) * TOPIC_REFERENCE.size
    string_offset = global_offset + len(globals_) * GLOBAL.size
    strings = bytearray()

    def add_string(value: str) -> int:
        offset = string_offset + len(strings)
        strings.extend(value.encode("cp1252", "replace") + b"\0")
        return offset

    response_headers = []
    conditions = []
    speaker_headers = []
    global_headers = []
    topic_headers = []
    response_index = 0
    condition_index = 0
    for topic in topics:
        first = response_index
        for response in topic.responses:
            condition_first = condition_index
            for kind, operator, function, value, name in response.conditions:
                conditions.append(CONDITION.pack(kind, operator, function, value, add_string(name)))
                condition_index += 1
            response_headers.append(RESPONSE.pack(
                add_string(response.text), add_string(response.sound),
                condition_first, len(response.conditions), response.disposition,
                *(add_string(item) for item in response.filters),
                response.sex, response.rank, add_string(response.info_id), response.flags,
            ))
            response_index += 1
        topic_headers.append(TOPIC.pack(add_string(topic.name), topic.kind, first, len(topic.responses)))
    for speaker in speakers:
        speaker_headers.append(SPEAKER.pack(
            add_string(speaker.id), add_string(speaker.race),
            add_string(speaker.class_id), add_string(speaker.faction),
            add_string(speaker.name), add_string(speaker.script_id),
            speaker.sex, speaker.rank,
            speaker.disposition, speaker.creature, speaker.level,
            speaker.fight, speaker.hello, speaker.alarm, speaker.flee,
            speaker.first_topic, speaker.topic_count, *speaker.attributes,
            speaker.health, speaker.fatigue, speaker.hand_to_hand,
            speaker.creature_combat, *speaker.creature_attacks,
            add_string(speaker.weapon_id) if speaker.weapon_id else 0,
            add_string(speaker.ammunition_id) if speaker.ammunition_id else 0,
            speaker.ammunition_count))
    for global_ in globals_:
        global_headers.append(GLOBAL.pack(add_string(global_.id), global_.value))

    with destination.open("wb") as out:
        out.write(HEADER.pack(b"DLG1", 13, len(topics), response_count,
                              condition_count, len(speakers), len(globals_),
                              len(topic_refs), topic_offset))
        for header in topic_headers:
            out.write(header)
        for header in response_headers:
            out.write(header)
        for condition in conditions:
            out.write(condition)
        for speaker in speaker_headers:
            out.write(speaker)
        for topic_index in topic_refs:
            out.write(TOPIC_REFERENCE.pack(topic_index))
        for global_header in global_headers:
            out.write(global_header)
        out.write(strings)
    return len(topics), response_count


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="Morrowind install, Data Files, or ESM path")
    parser.add_argument("output", type=Path, help="output DLG1 package path")
    parser.add_argument("--cell-manifest", type=Path, action="append", default=[],
                        help="limit speaker/topic indexes to actor references in this staged-cell manifest")
    args = parser.parse_args()
    try:
        esm = find_esm(args.path)
        topics = read_topics(esm)
        actor_ids = None
        if args.cell_manifest:
            import json
            actor_ids = set()
            for manifest_path in args.cell_manifest:
                manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
                actor_ids.update(str(reference["object_id"]).casefold()
                                 for reference in manifest.get("references", [])
                                 if reference.get("actor_mesh"))
        speakers = read_speakers(esm, actor_ids)
        globals_ = read_globals(esm)
        topic_refs = build_speaker_topics(topics, speakers)
        topic_count, response_count = write_package(topics, speakers, globals_, topic_refs,
                                                    args.output)
    except (OSError, ESMFormatError, struct.error, ValueError) as error:
        print(f"Dialogue conversion failed: {error}", file=sys.stderr)
        return 1
    print(f"Wrote {topic_count} topics, {response_count} responses, and "
          f"{len(speakers)} speakers, {len(topic_refs)} speaker/topic links, "
          f"and {len(globals_)} globals to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
