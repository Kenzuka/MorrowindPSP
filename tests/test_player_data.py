#!/usr/bin/env python3
"""Synthetic ESM checks for player package game-setting overrides."""

from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from build_player_data import build


def subrecord(tag: bytes, value: bytes) -> bytes:
    return struct.pack("<4sI", tag, len(value)) + value


def record(tag: bytes, *fields: bytes) -> bytes:
    body = b"".join(fields)
    return struct.pack("<4sIII", tag, len(body), 0, 0) + body


def gmst(name: str, value: float) -> bytes:
    return record(b"GMST", subrecord(b"NAME", name.encode("ascii") + b"\0"),
                  subrecord(b"FLTV", struct.pack("<f", value)))


def gmsti(name: str, value: int) -> bytes:
    return record(b"GMST", subrecord(b"NAME", name.encode("ascii") + b"\0"),
                  subrecord(b"INTV", struct.pack("<i", value)))


class PlayerDataTests(unittest.TestCase):
    def test_converter_packages_winning_movement_game_settings(self) -> None:
        race_data = bytearray(140)
        struct.pack_into("<i", race_data, 136, 1)
        class_data = [0] * 15
        class_data[13] = 1
        source = (
            record(b"TES3", subrecord(b"HEDR", b"\0" * 300))
            + record(b"SKIL", subrecord(b"INDX", struct.pack("<i", 20)),
                     subrecord(b"SKDT", struct.pack("<ii4f", 4, 1, 3.25, 0, 0, 0)),
                     subrecord(b"FNAM", b"Block\0"))
            + record(b"RACE", subrecord(b"NAME", b"testrace\0"),
                     subrecord(b"FNAM", b"Test Race\0"),
                     subrecord(b"RADT", bytes(race_data)))
            + record(b"CLAS", subrecord(b"NAME", b"testclass\0"),
                     subrecord(b"FNAM", b"Test Class\0"),
                     subrecord(b"CLDT", struct.pack("<15i", *class_data)))
            + gmst("fMinWalkSpeed", 80.0)
            + gmst("fMinWalkSpeed", 125.0)
            + gmst("fMaxWalkSpeed", 225.0)
            + gmst("fBaseRunMultiplier", 1.5)
            + gmst("fAthleticsRunBonus", 1.25)
            + gmst("fFatigueRunBase", 7.0)
            + gmst("fFatigueRunMult", 3.0)
            + gmst("fFatigueSwimRunBase", 9.5)
            + gmst("fFatigueSwimRunMult", 1.25)
            + gmst("fFatigueSwimWalkBase", 3.5)
            + gmst("fFatigueSwimWalkMult", 0.75)
            + gmst("fSwimRunBase", 0.65)
            + gmst("fSwimRunAthleticsMult", 0.15)
            + gmst("fJumpAcrobaticsBase", 140.0)
            + gmst("fJumpAcroMultiplier", 3.5)
            + gmst("fJumpEncumbranceBase", 0.6)
            + gmst("fJumpEncumbranceMultiplier", 0.9)
            + gmst("fJumpRunMultiplier", 1.2)
            + gmst("fFatigueBase", 1.3)
            + gmst("fFatigueMult", 0.45)
            + gmst("fJumpMoveBase", 0.35)
            + gmst("fJumpMoveMult", 0.6)
            + gmst("fFatigueJumpBase", 12.0)
            + gmst("fFatigueJumpMult", 4.0)
            + gmst("fEncumbranceStrMult", 6.0)
            + gmst("fEncumberedMoveEffect", 0.4)
            + gmst("fMajorSkillBonus", 0.8)
            + gmst("fMinorSkillBonus", 1.1)
            + gmst("fMiscSkillBonus", 1.3)
            + gmst("fSpecialSkillBonus", 0.7)
            + gmsti("iLevelUpMajorMult", 2)
            + gmsti("iLevelUpMinorMult", 1)
            + gmsti("iLevelUpTotal", 12)
            + gmsti("iLevelUp01Mult", 3)
            + gmst("fLevelUpHealthEndMult", 0.15)
            + gmst("fRestMagicMult", 0.2)
            + gmst("fEndFatigueMult", 1.5)
            + gmst("fFightDistanceMultiplier", 0.0075)
            + gmst("fFightDispMult", 0.25)
            + gmsti("iFightDistanceBase", 24)
            + gmsti("iCrimeAttack", 47)
            + gmsti("iCrimeKilling", 1200)
            + gmst("fAlarmRadius", 1800.0)
            + gmsti("iCrimeThreshold", 700)
            + gmsti("iCrimeThresholdMultiplier", 12)
            + gmsti("iMaxActivateDist", 256)
            + gmsti("iMaxInfoDist", 320)
            + gmst("fEffectCostMult", 0.65)
            + gmst("fFatigueSpellBase", 0.02)
            + gmst("fFatigueSpellMult", 0.1)
        )
        with tempfile.TemporaryDirectory() as temp_dir:
            source_path = Path(temp_dir) / "Morrowind.esm"
            output_path = Path(temp_dir) / "player.ply"
            source_path.write_bytes(source)
            build(source_path, output_path)
            package = output_path.read_bytes()

        header = struct.unpack_from("<4sIIIIIII", package)
        self.assertEqual(header[1], 19)
        class_end = header[7] + header[4] * struct.calcsize("<IIi13i")
        self.assertEqual(struct.unpack_from("<ii", package, class_end + 232),
                         (256, 320))
        values = struct.unpack_from("<16f", package, class_end)
        for actual, expected in zip(values, (2.5, 0.02, 125.0, 225.0,
                                             1.5, 1.25, 7.0, 3.0, 12.0, 4.0,
                                             6.0, 0.4, 0.8, 1.1, 1.3, 0.7)):
            self.assertAlmostEqual(actual, expected)
        skill_offset = header[5]
        skill_size = struct.calcsize("<Iii4f")
        skill_row = struct.unpack_from("<Iii4f", package, skill_offset + 20 * skill_size)
        self.assertEqual(skill_row[2], 1)
        self.assertAlmostEqual(skill_row[3], 3.25)
        level_settings = struct.unpack_from("<16i", package, class_end + 64)
        self.assertEqual(level_settings[:3], (2, 1, 12))
        self.assertEqual(level_settings[6], 3)
        self.assertAlmostEqual(struct.unpack_from("<f", package, class_end + 128)[0], 0.15)
        rest_settings = struct.unpack_from("<2f", package, class_end + 132)
        self.assertAlmostEqual(rest_settings[0], 0.2)
        self.assertAlmostEqual(rest_settings[1], 1.5)
        swim_settings = struct.unpack_from("<4f", package, class_end + 140)
        for actual, expected in zip(swim_settings, (9.5, 1.25, 3.5, 0.75)):
            self.assertAlmostEqual(actual, expected)
        swim_speed = struct.unpack_from("<2f", package, class_end + 156)
        for actual, expected in zip(swim_speed, (0.65, 0.15)):
            self.assertAlmostEqual(actual, expected)
        jump_settings = struct.unpack_from("<7f", package, class_end + 164)
        for actual, expected in zip(jump_settings,
                                    (140.0, 3.5, 0.6, 0.9, 1.2, 1.3, 0.45)):
            self.assertAlmostEqual(actual, expected)
        air_control = struct.unpack_from("<2f", package, class_end + 192)
        for actual, expected in zip(air_control, (0.35, 0.6)):
            self.assertAlmostEqual(actual, expected)
        fight_settings = struct.unpack_from("<ffi", package, class_end + 200)
        for actual, expected in zip(fight_settings, (0.0075, 0.25, 24)):
            self.assertAlmostEqual(actual, expected)
        crime_settings = struct.unpack_from("<iifii", package, class_end + 212)
        self.assertEqual(crime_settings, (47, 1200, 1800.0, 700, 12))
        self.assertEqual(struct.unpack_from("<i", package, class_end + 232)[0], 256)
        spell_settings = struct.unpack_from("<3f", package, class_end + 240)
        for actual, expected in zip(spell_settings, (0.65, 0.02, 0.1)):
            self.assertAlmostEqual(actual, expected)


if __name__ == "__main__":
    unittest.main()
