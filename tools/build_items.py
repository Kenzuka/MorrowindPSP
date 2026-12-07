#!/usr/bin/env python3
"""Build an ID-sorted PSP item catalog with weights and weapon data."""

from __future__ import annotations

import argparse
import math
import struct
import sys
from pathlib import Path

from inspect_esm import ESMFormatError, find_esm, iter_records

HEADER = struct.Struct("<4sIII")
ITEM = struct.Struct("<IIf9ii64i4if")
RECORD_HEADER_SIZE = 16
MAX_EFFECTS = 16
ITEM_TAGS = {
    b"ALCH", b"APPA", b"ARMO", b"BOOK", b"CLOT", b"INGR", b"LIGH",
    b"LOCK", b"MISC", b"PROB", b"REPA", b"WEAP",
}
WEIGHT_FIELD = {
    b"ALCH": (b"ALDT", 0), b"APPA": (b"AADT", 8),
    b"ARMO": (b"AODT", 4), b"BOOK": (b"BKDT", 4),
    b"CLOT": (b"CTDT", 4), b"INGR": (b"IRDT", 0),
    b"LIGH": (b"LHDT", 0), b"LOCK": (b"LKDT", 0),
    b"MISC": (b"MCDT", 0), b"PROB": (b"PBDT", 0),
    b"REPA": (b"RIDT", 0), b"WEAP": (b"WPDT", 0),
}
WEAPON_SKILL = {
    0: 22, 1: 5, 2: 5, 3: 4, 4: 4, 5: 4, 6: 7,
    7: 6, 8: 6, 9: 23, 10: 23, 11: 23, 12: 23, 13: 23,
}
ARMOR_SKILL = {0: 21, 1: 2, 2: 3}
ARMOR_BASE_WEIGHT = (5, 30, 10, 10, 15, 20, 5, 5, 15, 5, 5)


def read_subrecords(stream, size):
    end = stream.tell() + size
    while stream.tell() < end:
        header = stream.read(8)
        if len(header) != 8:
            raise ESMFormatError("Truncated item subrecord header")
        tag, length = struct.unpack("<4sI", header)
        if length > end - stream.tell():
            raise ESMFormatError(f"Item subrecord {tag!r} exceeds its record")
        value = stream.read(length)
        if len(value) != length:
            raise ESMFormatError(f"Truncated item subrecord {tag!r}")
        yield tag, value


def build(path: Path, destination: Path) -> int:
    esm = find_esm(path)
    items: dict[str, tuple[str, float, tuple[int, ...], tuple[tuple[int, ...], ...], tuple[int, ...], float]] = {}
    with esm.open("rb") as stream:
        for tag, offset, size, flags in iter_records(esm):
            if tag not in ITEM_TAGS or flags & 0x20:
                continue
            stream.seek(offset + RECORD_HEADER_SIZE)
            subrecords = list(read_subrecords(stream, size))
            fields = dict(subrecords)
            if b"DELE" in fields or b"NAME" not in fields:
                continue
            item_id = fields[b"NAME"].split(b"\0", 1)[0].decode("cp1252").casefold()
            if not item_id:
                continue
            display_name = fields.get(b"FNAM", b"").split(b"\0", 1)[0].decode("cp1252")
            data_tag, weight_offset = WEIGHT_FIELD[tag]
            data = fields.get(data_tag, b"")
            if len(data) < weight_offset + 4:
                raise ESMFormatError(
                    f"{tag.decode('ascii')} item {item_id!r} has no valid {data_tag.decode('ascii')} weight")
            weight = struct.unpack_from("<f", data, weight_offset)[0]
            if not (weight >= 0.0 and weight < float("inf")):
                raise ESMFormatError(f"Item {item_id!r} has an invalid weight")
            weapon_data = (0,) * 9
            armor_data = (0, 0, 0, 0)
            weapon_speed = 1.0
            effects: list[tuple[int, ...]] = []
            if tag == b"WEAP":
                if len(data) < 28:
                    raise ESMFormatError(f"Weapon {item_id!r} has a truncated WPDT subrecord")
                weapon_type = struct.unpack_from("<h", data, 8)[0]
                weapon_speed = struct.unpack_from("<f", data, 12)[0]
                if weapon_type not in WEAPON_SKILL:
                    raise ESMFormatError(
                        f"Weapon {item_id!r} has unsupported weapon type {weapon_type}")
                if not math.isfinite(weapon_speed) or weapon_speed < 0.0 or weapon_speed > 100.0:
                    raise ESMFormatError(f"Weapon {item_id!r} has invalid WPDT speed")
                damage = tuple(data[22:28])
                weapon_data = (1, weapon_type, WEAPON_SKILL[weapon_type], *damage)
            elif tag == b"ALCH":
                for effect_tag, effect_data in subrecords:
                    if effect_tag != b"ENAM":
                        continue
                    if len(effect_data) != 24:
                        raise ESMFormatError(
                            f"Potion {item_id!r} has a malformed ENAM effect")
                    effect_id, _skill, _attribute, _range, _area, duration, minimum, maximum = struct.unpack(
                        "<hbbiiiii", effect_data)
                    if effect_id < 0 or duration < 0 or maximum < minimum:
                        raise ESMFormatError(
                            f"Potion {item_id!r} has invalid effect data")
                    if len(effects) >= MAX_EFFECTS:
                        raise ESMFormatError(
                            f"Potion {item_id!r} exceeds the {MAX_EFFECTS}-effect ITM1 limit")
                    effects.append((effect_id, duration, minimum, maximum))
            elif tag == b"ARMO":
                if len(data) < 24:
                    raise ESMFormatError(f"Armor {item_id!r} has a truncated AODT subrecord")
                armor_type, armor_weight, _value, _health, _enchant, rating = struct.unpack_from("<ifiiii", data)
                if armor_type < 0 or armor_type > 10 or rating < 0:
                    raise ESMFormatError(f"Armor {item_id!r} has invalid AODT data")
                base = ARMOR_BASE_WEIGHT[armor_type]
                material = 0 if armor_weight <= base * 0.6 + 0.0005 else 1 if armor_weight <= base * 0.9 + 0.0005 else 2
                armor_data = (1, armor_type, ARMOR_SKILL[material], rating)
            items[item_id] = (display_name or item_id, weight, weapon_data,
                              tuple(effects), armor_data, weapon_speed)

    ordered = sorted(items.items())
    table_offset = HEADER.size
    string_offset = table_offset + len(ordered) * ITEM.size
    strings = bytearray()
    rows = []
    for item_id, (display_name, weight, weapon_data, effects, armor_data,
                  weapon_speed) in ordered:
        id_offset = string_offset + len(strings)
        strings.extend(item_id.encode("cp1252", "replace") + b"\0")
        name_offset = string_offset + len(strings)
        strings.extend(display_name.encode("cp1252", "replace") + b"\0")
        padded_effects = list(effects) + [(0, 0, 0, 0)] * (MAX_EFFECTS - len(effects))
        flattened_effects = tuple(value for effect in padded_effects for value in effect)
        rows.append(ITEM.pack(id_offset, name_offset, weight, *weapon_data,
                              len(effects), *flattened_effects, *armor_data,
                              weapon_speed))

    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open("wb") as output:
        output.write(HEADER.pack(b"ITM1", 6, len(rows), table_offset))
        for row in rows:
            output.write(row)
        output.write(strings)
    return len(items)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="Morrowind install, Data Files, or ESM path")
    parser.add_argument("output", type=Path, help="output ITM1 package path")
    args = parser.parse_args()
    try:
        count = build(args.path, args.output)
    except (OSError, ESMFormatError, ValueError, struct.error) as error:
        print(f"Item catalog conversion failed: {error}", file=sys.stderr)
        return 1
    print(f"Wrote {count} item records to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
