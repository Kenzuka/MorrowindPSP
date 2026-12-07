#!/usr/bin/env python3
"""Convert playable race, class, and skill definitions to a compact PLY1 package."""

from __future__ import annotations

import argparse
import math
import struct
import sys
from pathlib import Path

from inspect_esm import ESMFormatError, find_esm, iter_records

HEADER = struct.Struct("<4sIIIIIII")
SKILL = struct.Struct("<Iii4f")
RACE = struct.Struct("<IIi16i14i")
CLASS = struct.Struct("<IIi13i")
RECORD_HEADER_SIZE = 16
SETTINGS_V19_SIZE = 252
# Morrowind SKIL records are indexed, not named. These are OpenMW's canonical
# ESM::Skill names in index order.
SKILL_NAMES = (
    "block", "armorer", "medium armor", "heavy armor", "blunt weapon",
    "long blade", "axe", "spear", "athletics", "enchant", "destruction",
    "alteration", "illusion", "conjuration", "mysticism", "restoration",
    "alchemy", "marksman", "security", "sneak", "acrobatics", "light armor",
    "short blade", "unarmored", "speechcraft", "mercantile", "hand to hand",
)


def read_subrecords(stream, size):
    end = stream.tell() + size
    while stream.tell() < end:
        header = stream.read(8)
        if len(header) != 8:
            raise ESMFormatError("Truncated player-data subrecord header")
        tag, length = struct.unpack("<4sI", header)
        if length > end - stream.tell():
            raise ESMFormatError(f"Player-data subrecord {tag!r} exceeds its record")
        value = stream.read(length)
        if len(value) != length:
            raise ESMFormatError(f"Truncated player-data subrecord {tag!r}")
        yield tag, value


def decode(value: bytes | None) -> str:
    return (value or b"").split(b"\0", 1)[0].decode("cp1252")


def build(path: Path, destination: Path) -> tuple[int, int, int]:
    esm = find_esm(path)
    skills: dict[int, tuple[str, int, int, tuple[float, float, float, float]]] = {}
    races: dict[str, tuple[str, int, list[int], list[int]]] = {}
    classes: dict[str, tuple[str, int, list[int]]] = {}
    game_settings = {
        "ffatiguereturnbase": 2.5,
        "ffatiguereturnmult": 0.02,
        "fminwalkspeed": 100.0,
        "fmaxwalkspeed": 200.0,
        "fbaserunmultiplier": 1.75,
        "fathleticsrunbonus": 1.0,
        "ffatiguerunbase": 5.0,
        "ffatiguerunmult": 2.0,
        "ffatigueswimrunbase": 7.0,
        "ffatigueswimrunmult": 0.0,
        "ffatigueswimwalkbase": 2.5,
        "ffatigueswimwalkmult": 0.0,
        "fswimrunbase": 0.5,
        "fswimrunathleticsmult": 0.1,
        "fjumpacrobaticsbase": 128.0,
        "fjumpacromultiplier": 4.0,
        "fjumpencumbrancebase": 0.5,
        "fjumpencumbrancemultiplier": 1.0,
        "fjumprunmultiplier": 1.0,
        "ffatiguebase": 1.25,
        "ffatiguemult": 0.5,
        "fjumpmovebase": 0.5,
        "fjumpmovemult": 0.5,
        "ffatiguejumpbase": 5.0,
        "ffatiguejumpmult": 0.0,
        "ffightdistancemultiplier": 0.005,
        "ffightdispmult": 0.2,
        "ifightdistancebase": 20,
        "icrimeattack": 40,
        "icrimekilling": 1000,
        "falarmradius": 2000.0,
        "icrimethreshold": 1000,
        "icrimethresholdmultiplier": 10,
        "imaxactivatedist": 192,
        "imaxinfodist": 192,
        "feffectcostmult": 0.5,
        "ffatiguespellbase": 0.0,
        "ffatiguespellmult": 0.0,
        "fencumbrancestrmult": 5.0,
        "fencumberedmoveeffect": 0.3,
        "fmajorskillbonus": 0.75,
        "fminorskillbonus": 1.0,
        "fmiscskillbonus": 1.25,
        "fspecialskillbonus": 0.8,
        "ilevelupmajormult": 1,
        "ilevelupminormult": 1,
        "ileveluptotal": 10,
        "ilevelupmajormultattribute": 1,
        "ilevelupminormultattribute": 1,
        "ilevelupmiscmultattriubte": 1,
        **{f"ilevelup{i:02d}mult": value for i, value in enumerate(
            (2, 2, 2, 2, 3, 3, 3, 4, 4, 5), 1)},
        "fleveluphealthendmult": 0.1,
        "frestmagicmult": 0.1,
        "fendfatiguemult": 1.0,
    }
    with esm.open("rb") as stream:
        for tag, offset, size, flags in iter_records(esm):
            if flags & 0x20 or tag not in (b"SKIL", b"RACE", b"CLAS", b"GMST"):
                continue
            stream.seek(offset + RECORD_HEADER_SIZE)
            fields = dict(read_subrecords(stream, size))
            if tag == b"GMST":
                setting_name = fields.get(b"NAME", b"").split(b"\0", 1)[0].decode(
                    "ascii", "ignore").casefold()
                raw_value = fields.get(b"FLTV", b"")
                if setting_name in game_settings and len(raw_value) >= 4:
                    game_settings[setting_name] = struct.unpack_from("<f", raw_value)[0]
                elif setting_name in game_settings and len(fields.get(b"INTV", b"")) >= 4:
                    game_settings[setting_name] = struct.unpack_from("<i", fields[b"INTV"])[0]
                continue
            if tag == b"SKIL":
                index_raw, data = fields.get(b"INDX", b""), fields.get(b"SKDT", b"")
                if len(index_raw) < 4 or len(data) < 8:
                    continue
                index = struct.unpack_from("<i", index_raw)[0]
                attribute, specialization = struct.unpack_from("<ii", data)
                use_values = struct.unpack_from("<4f", data, 8) if len(data) >= 24 else (0.0,) * 4
                if any(not math.isfinite(value) or value < 0.0 for value in use_values):
                    raise ESMFormatError(f"Skill {index} has invalid use values")
                skills[index] = (SKILL_NAMES[index]
                                 if 0 <= index < len(SKILL_NAMES)
                                 else f"skill_{index}",
                                 attribute, specialization, use_values)
                continue
            record_id = decode(fields.get(b"NAME")).casefold()
            if not record_id or b"DELE" in fields:
                continue
            if tag == b"RACE":
                data = fields.get(b"RADT", b"")
                if len(data) < 140:
                    continue
                flags_value = struct.unpack_from("<i", data, 136)[0]
                if not flags_value & 1:
                    continue
                bonuses = [value for i in range(7)
                           for value in struct.unpack_from("<ii", data, i * 8)]
                attributes = [value for i in range(8)
                              for value in struct.unpack_from("<ii", data, 56 + i * 8)]
                races[record_id] = (decode(fields.get(b"FNAM")) or record_id,
                                    flags_value, attributes, bonuses)
            else:
                data = fields.get(b"CLDT", b"")
                if len(data) < 60:
                    continue
                values = list(struct.unpack_from("<15i", data))
                if not values[13] & 1:
                    continue
                classes[record_id] = (decode(fields.get(b"FNAM")) or record_id,
                                      values[13], values[:13])

    if not skills or not races or not classes:
        raise ESMFormatError("Missing playable SKIL, RACE, or CLAS records")
    ordered_skills = [skills.get(i, (f"skill_{i}", -1, -1, (0.0,) * 4))
                      for i in range(27)]
    ordered_races = sorted(races.items())
    ordered_classes = sorted(classes.items())
    skill_offset = HEADER.size
    race_offset = skill_offset + len(ordered_skills) * SKILL.size
    class_offset = race_offset + len(ordered_races) * RACE.size
    settings_offset = class_offset + len(ordered_classes) * CLASS.size
    string_offset = settings_offset + SETTINGS_V19_SIZE
    strings = bytearray()

    def add_string(value: str) -> int:
        result = string_offset + len(strings)
        strings.extend(value.encode("cp1252", "replace") + b"\0")
        return result

    skill_rows = [SKILL.pack(add_string(name), attribute, specialization, *use_values)
                  for name, attribute, specialization, use_values in ordered_skills]
    race_rows = [RACE.pack(add_string(record_id), add_string(value[0]), value[1],
                            *value[2], *value[3]) for record_id, value in ordered_races]
    class_rows = [CLASS.pack(add_string(record_id), add_string(value[0]), value[1],
                             *value[2]) for record_id, value in ordered_classes]
    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open("wb") as output:
        output.write(HEADER.pack(b"PLY1", 19, len(ordered_skills), len(race_rows),
                                 len(class_rows), skill_offset, race_offset, class_offset))
        for row in skill_rows:
            output.write(row)
        for row in race_rows:
            output.write(row)
        for row in class_rows:
            output.write(row)
        output.write(struct.pack("<16f", *(game_settings[name] for name in (
            "ffatiguereturnbase", "ffatiguereturnmult", "fminwalkspeed",
            "fmaxwalkspeed", "fbaserunmultiplier", "fathleticsrunbonus",
            "ffatiguerunbase", "ffatiguerunmult", "ffatiguejumpbase",
            "ffatiguejumpmult", "fencumbrancestrmult", "fencumberedmoveeffect",
            "fmajorskillbonus", "fminorskillbonus", "fmiscskillbonus",
            "fspecialskillbonus"))))
        output.write(struct.pack("<16i", *(int(game_settings[name]) for name in (
            "ilevelupmajormult", "ilevelupminormult", "ileveluptotal",
            "ilevelupmajormultattribute", "ilevelupminormultattribute",
            "ilevelupmiscmultattriubte",
            *(f"ilevelup{i:02d}mult" for i in range(1, 11))))))
        output.write(struct.pack("<f", game_settings["fleveluphealthendmult"]))
        output.write(struct.pack("<2f", game_settings["frestmagicmult"],
                                 game_settings["fendfatiguemult"]))
        output.write(struct.pack("<4f", *(game_settings[name] for name in (
            "ffatigueswimrunbase", "ffatigueswimrunmult",
            "ffatigueswimwalkbase", "ffatigueswimwalkmult"))))
        output.write(struct.pack("<2f", game_settings["fswimrunbase"],
                                 game_settings["fswimrunathleticsmult"]))
        output.write(struct.pack("<7f", *(game_settings[name] for name in (
            "fjumpacrobaticsbase", "fjumpacromultiplier",
            "fjumpencumbrancebase", "fjumpencumbrancemultiplier",
            "fjumprunmultiplier", "ffatiguebase", "ffatiguemult"))))
        output.write(struct.pack("<2f", game_settings["fjumpmovebase"],
                                 game_settings["fjumpmovemult"]))
        output.write(struct.pack("<ffi", game_settings["ffightdistancemultiplier"],
                                 game_settings["ffightdispmult"],
                                 int(game_settings["ifightdistancebase"])))
        output.write(struct.pack("<iif", int(game_settings["icrimeattack"]),
                                 int(game_settings["icrimekilling"]),
                                 game_settings["falarmradius"]))
        output.write(struct.pack("<ii", int(game_settings["icrimethreshold"]),
                                 int(game_settings["icrimethresholdmultiplier"])))
        output.write(struct.pack("<i", int(game_settings["imaxactivatedist"])))
        output.write(struct.pack("<i", int(game_settings["imaxinfodist"])))
        output.write(struct.pack("<3f", game_settings["feffectcostmult"],
                                 game_settings["ffatiguespellbase"],
                                 game_settings["ffatiguespellmult"]))
        output.write(strings)
    return len(ordered_skills), len(race_rows), len(class_rows)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="Morrowind install, Data Files, or ESM path")
    parser.add_argument("output", type=Path, help="output PLY1 package path")
    args = parser.parse_args()
    try:
        skills, races, classes = build(args.path, args.output)
    except (OSError, ESMFormatError, ValueError, struct.error) as error:
        print(f"Player-data conversion failed: {error}", file=sys.stderr)
        return 1
    print(f"Wrote {races} playable races, {classes} playable classes, and {skills} skills to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
