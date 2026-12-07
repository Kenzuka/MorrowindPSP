"""Generate synthetic magic records for the host typed-reader check."""

from pathlib import Path
import struct
import sys

from test_mod_content import TOOLS, record, subrecord

sys.path.insert(0, str(TOOLS))
from build_esm_index import build_index


def medt(school: int, base_cost: float, flags: int) -> bytes:
    return subrecord(
        b"MEDT",
        struct.pack("<ifiiiifff", school, base_cost, flags, 0, 0, 0, 0.0, 0.0, 0.0),
    )


def enam(effect_index: int, skill: int, attribute: int, rng: int,
         area: int, duration: int, minimum: int, maximum: int) -> bytes:
    return subrecord(
        b"ENAM",
        struct.pack("<hbbiiiii", effect_index, skill, attribute,
                    rng, area, duration, minimum, maximum),
    )


def spell(name: bytes, spell_type: int, cost: int, flags: int,
          *effects: bytes) -> bytes:
    return record(
        b"SPEL",
        subrecord(b"NAME", name + b"\0"),
        subrecord(b"FNAM", b"Fixture Spell\0"),
        subrecord(b"SPDT", struct.pack("<iii", spell_type, cost, flags)),
        *effects,
    )


def enchantment(name: bytes, kind: int, cost: int, charge: int, flags: int,
                *effects: bytes) -> bytes:
    return record(
        b"ENCH",
        subrecord(b"NAME", name + b"\0"),
        subrecord(b"ENDT", struct.pack("<iiii", kind, cost, charge, flags)),
        *effects,
    )


def write_fixture(root: Path) -> None:
    root.mkdir(parents=True, exist_ok=True)
    header = subrecord(b"HEDR", struct.pack("<f", 1.3) + bytes(296))

    base = record(b"TES3", header)
    # INDX 14 is FireDamage. School 2 is Destruction, base cost 10. OpenMW
    # applies FireDamage's fixed flags for legacy MGEF records.
    base += record(b"MGEF", subrecord(b"INDX", struct.pack("<i", 14)),
                   medt(2, 10.0, 0))
    base += spell(b"test_spell", 0, 0, 1,
                  enam(14, -1, -1, 0, 0, 10, 5, 10))
    base += spell(b"gone_spell", 0, 5, 0,
                  enam(14, -1, -1, 0, 0, 1, 1, 1))
    base += enchantment(b"test_enchant", 0, 0, 0, 1,
                        enam(14, -1, -1, 0, 0, 10, 5, 10))
    radt = struct.pack("<14i16i4fi", *([0] * 30), 0.0, 0.0, 0.0, 0.0, 1)
    base += record(b"RACE", subrecord(b"NAME", b"test_race\0"),
                   subrecord(b"FNAM", b"Test Race\0"),
                   subrecord(b"RADT", radt),
                   subrecord(b"NPCS", b"test_spell\0"))
    base += record(b"BSGN", subrecord(b"NAME", b"test_sign\0"),
                   subrecord(b"FNAM", b"Test Sign\0"),
                   subrecord(b"NPCS", b"test_spell\0"))
    base += record(b"BSGN", subrecord(b"NAME", b"other_sign\0"),
                   subrecord(b"FNAM", b"Other Sign\0"))

    mod = record(b"TES3", header, subrecord(b"MAST", b"base.esm\0"),
                 subrecord(b"DATA", struct.pack("<Q", len(base))))
    # A later plugin overrides the spell cost and adds a second effect.
    mod += spell(b"test_spell", 0, 150, 1,
                 enam(14, -1, -1, 0, 0, 10, 5, 10),
                 enam(14, -1, -1, 2, 5, 4, 1, 3))
    mod += record(b"SPEL", subrecord(b"NAME", b"gone_spell\0"),
                  subrecord(b"DELE", bytes(4)))
    mod += record(b"BSGN", subrecord(b"NAME", b"test_sign\0"),
                  subrecord(b"FNAM", b"Overridden Sign\0"),
                  subrecord(b"NPCS", b"test_spell\0"))

    final = record(b"TES3", header, subrecord(b"MAST", b"base.esm\0"),
                   subrecord(b"DATA", struct.pack("<Q", len(base))))
    # The final plugin has no matching records, so the mod's values win.
    final += record(b"STAT", subrecord(b"NAME", b"unrelated\0"),
                    subrecord(b"MODL", b"other.nif\0"))

    manifest = bytearray(struct.pack("<4sHHI", b"MCL2", 2, 12, 3))
    for name, data in ((b"base.esm", base), (b"mod.esp", mod),
                       (b"final.esp", final)):
        path = root / name.decode()
        path.write_bytes(data)
        build_index(path, path.with_suffix(path.suffix + ".mwidx"))
        manifest.extend(struct.pack("<HH", len(name), len(name)) + name + name)
    (root / "content.mcl").write_bytes(manifest)


if __name__ == "__main__":
    write_fixture(Path(sys.argv[1]))
