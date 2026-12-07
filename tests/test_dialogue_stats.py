#!/usr/bin/env python3
"""Synthetic DLG1 converter check for MW3DS/OpenMW NPC auto-calculated stats."""

from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from build_dialogue import read_speakers, write_package


def subrecord(tag: bytes, value: bytes) -> bytes:
    return struct.pack("<4sI", tag, len(value)) + value


def record(tag: bytes, *fields: bytes) -> bytes:
    body = b"".join(fields)
    return struct.pack("<4sIII", tag, len(body), 0, 0) + body


class DialogueNpcStatsTests(unittest.TestCase):
    def test_autocalculated_npc_stats_are_exported(self) -> None:
        race_data = bytearray(140)
        for index in range(8):
            male = 50 if index == 0 else 40
            female = 45 if index == 0 else 40
            struct.pack_into("<ii", race_data, 56 + index * 8, male, female)
        class_values = [0] * 15
        class_values[0:3] = [0, 5, 0]
        class_values[3] = 26  # Hand-to-Hand minor slot.
        class_values[4] = 26  # Hand-to-Hand major slot wins.
        class_data = struct.pack("<15i", *class_values)
        npdt = bytearray(12)
        struct.pack_into("<hbbb", npdt, 0, 2, 50, 0, -1)
        source = (record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
                  + record(b"RACE", subrecord(b"NAME", b"test_race\0"),
                           subrecord(b"RADT", bytes(race_data)))
                  + record(b"CLAS", subrecord(b"NAME", b"test_class\0"),
                           subrecord(b"CLDT", class_data))
                  + record(b"NPC_", subrecord(b"NAME", b"test_npc\0"),
                           subrecord(b"RNAM", b"test_race\0"),
                           subrecord(b"CNAM", b"test_class\0"),
                           subrecord(b"FNAM", b"Test NPC\0"),
                           subrecord(b"FLAG", struct.pack("<I", 0)),
                           subrecord(b"NPDT", bytes(npdt))))
        with tempfile.TemporaryDirectory() as temp_dir:
            esm_path = Path(temp_dir) / "Morrowind.esm"
            package_path = Path(temp_dir) / "dialogue.dlg"
            esm_path.write_bytes(source)
            speakers = read_speakers(esm_path)
            self.assertEqual(len(speakers), 1)
            speaker = speakers[0]
            self.assertGreater(speaker.attributes[0], 50)
            self.assertGreater(speaker.health, 0)
            self.assertGreater(speaker.fatigue, 0)
            self.assertGreater(speaker.hand_to_hand, 25)
            write_package([], speakers, [], [], package_path)
            package = package_path.read_bytes()
        self.assertEqual(struct.unpack_from("<I", package, 4)[0], 13)
        self.assertEqual(len(package), 36 + 152 + len(b"test_npc\0")
                         + len(b"test_race\0") + len(b"test_class\0")
                         + len(b"Test NPC\0") + 2)

    def test_creature_combat_stats_and_attacks_are_exported(self) -> None:
        creature_data = [0, 3, 60, 30, 40, 35, 45, 50, 25, 30,
                         84, 0, 220, 0, 65, 20, 15, 4, 9, 3, 7, 2, 6, 0]
        source = (record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
                  + record(b"CREA", subrecord(b"NAME", b"test_cliff_racer\0"),
                           subrecord(b"FNAM", b"Test Cliff Racer\0"),
                           subrecord(b"NPDT", struct.pack("<24i", *creature_data))))
        with tempfile.TemporaryDirectory() as temp_dir:
            esm_path = Path(temp_dir) / "Morrowind.esm"
            package_path = Path(temp_dir) / "dialogue.dlg"
            esm_path.write_bytes(source)
            speakers = read_speakers(esm_path)
            self.assertEqual(len(speakers), 1)
            speaker = speakers[0]
            self.assertEqual(speaker.level, 3)
            self.assertEqual(speaker.attributes, tuple(creature_data[2:10]))
            self.assertEqual(speaker.health, 84)
            self.assertEqual(speaker.fatigue, 220)
            self.assertEqual(speaker.creature_combat, 65)
            self.assertEqual(speaker.creature_attacks, (4, 9, 3, 7, 2, 6))
            write_package([], speakers, [], [], package_path)
            package = package_path.read_bytes()
        self.assertEqual(struct.unpack_from("<I", package, 4)[0], 13)
        self.assertEqual(len(package), 36 + 152 + len(b"test_cliff_racer\0")
                         + len(b"Test Cliff Racer\0") + 4)

    def test_npc_combat_weapon_uses_mw3ds_priority_and_itm_id(self) -> None:
        race_data = bytearray(140)
        npdt = bytearray(52)
        npdt[2:10] = bytes((50, 40, 40, 55, 40, 50, 35, 40))
        skills = bytearray(27)
        skills[5] = 65
        npdt[10:37] = skills
        struct.pack_into("<3H", npdt, 38, 110, 0, 180)
        wpdt = bytearray(32)
        struct.pack_into("<f", wpdt, 0, 8.0)
        struct.pack_into("<h", wpdt, 8, 1)  # Long blade.
        struct.pack_into("<f", wpdt, 12, 1.0)
        wpdt[22:28] = bytes((2, 8, 3, 10, 4, 12))
        source = (record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
                  + record(b"RACE", subrecord(b"NAME", b"test_race\0"),
                           subrecord(b"RADT", bytes(race_data)))
                  + record(b"WEAP", subrecord(b"NAME", b"iron_longsword\0"),
                           subrecord(b"FNAM", b"Iron Longsword\0"),
                           subrecord(b"WPDT", bytes(wpdt)))
                  + record(b"NPC_", subrecord(b"NAME", b"armed_guard\0"),
                           subrecord(b"RNAM", b"test_race\0"),
                           subrecord(b"CNAM", b"guard_class\0"),
                           subrecord(b"FNAM", b"Armed Guard\0"),
                           subrecord(b"FLAG", struct.pack("<I", 0)),
                           subrecord(b"NPDT", bytes(npdt)),
                           subrecord(b"NPCO", struct.pack("<i", 1)
                                     + b"iron_longsword\0")))
        with tempfile.TemporaryDirectory() as temp_dir:
            esm_path = Path(temp_dir) / "Morrowind.esm"
            package_path = Path(temp_dir) / "dialogue.dlg"
            esm_path.write_bytes(source)
            speakers = read_speakers(esm_path)
            self.assertEqual(len(speakers), 1)
            self.assertEqual(speakers[0].weapon_id, "iron_longsword")
            write_package([], speakers, [], [], package_path)
            package = package_path.read_bytes()
        self.assertEqual(struct.unpack_from("<I", package, 4)[0], 13)
        row = struct.unpack_from("<IIIIIIiiiiiiiiiII18iIIi", package, 36)
        weapon_offset = row[-3]
        self.assertEqual(row[-1], -1)
        self.assertEqual(package[weapon_offset:package.index(b"\0", weapon_offset)],
                         b"iron_longsword")

    def test_npc_bow_ammunition_count_is_exported(self) -> None:
        race_data = bytearray(140)
        npdt = bytearray(52)
        npdt[2:10] = bytes((50, 40, 40, 55, 40, 50, 35, 40))
        skills = bytearray(27)
        skills[23] = 65
        npdt[10:37] = skills
        struct.pack_into("<3H", npdt, 38, 110, 0, 180)
        bow_data = bytearray(32)
        struct.pack_into("<h", bow_data, 8, 9)
        bow_data[22:28] = bytes((2, 8, 3, 10, 4, 12))
        arrow_data = bytearray(32)
        struct.pack_into("<h", arrow_data, 8, 12)
        source = (record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
                  + record(b"RACE", subrecord(b"NAME", b"test_race\0"),
                           subrecord(b"RADT", bytes(race_data)))
                  + record(b"WEAP", subrecord(b"NAME", b"iron_bow\0"),
                           subrecord(b"WPDT", bytes(bow_data)))
                  + record(b"WEAP", subrecord(b"NAME", b"iron_arrow\0"),
                           subrecord(b"WPDT", bytes(arrow_data)))
                  + record(b"NPC_", subrecord(b"NAME", b"archer\0"),
                           subrecord(b"RNAM", b"test_race\0"),
                           subrecord(b"CNAM", b"guard_class\0"),
                           subrecord(b"FNAM", b"Test Archer\0"),
                           subrecord(b"FLAG", struct.pack("<I", 0)),
                           subrecord(b"NPDT", bytes(npdt)),
                           subrecord(b"NPCO", struct.pack("<i", 1) + b"iron_bow\0"),
                           subrecord(b"NPCO", struct.pack("<i", 17) + b"iron_arrow\0")))
        with tempfile.TemporaryDirectory() as temp_dir:
            esm_path = Path(temp_dir) / "Morrowind.esm"
            package_path = Path(temp_dir) / "dialogue.dlg"
            esm_path.write_bytes(source)
            speakers = read_speakers(esm_path)
            self.assertEqual(len(speakers), 1)
            self.assertEqual(speakers[0].weapon_id, "iron_bow")
            self.assertEqual(speakers[0].ammunition_id, "iron_arrow")
            self.assertEqual(speakers[0].ammunition_count, 17)
            write_package([], speakers, [], [], package_path)
            row = struct.unpack_from("<IIIIIIiiiiiiiiiII18iIIi",
                                     package_path.read_bytes(), 36)
            self.assertEqual(row[-1], 17)


if __name__ == "__main__":
    unittest.main()
