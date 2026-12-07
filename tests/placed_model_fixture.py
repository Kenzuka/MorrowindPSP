"""Generate synthetic content for the host placed-model check."""

from pathlib import Path
import struct
import sys

from test_mod_content import TOOLS, record, subrecord

sys.path.insert(0, str(TOOLS))
from build_esm_index import build_index


def write_fixture(root: Path) -> None:
    root.mkdir(parents=True, exist_ok=True)
    crate = subrecord(b"NAME", b"test_crate\0")
    door = subrecord(b"NAME", b"test_door\0")
    header = subrecord(b"HEDR", struct.pack("<f", 1.3) + bytes(296))
    base = record(b"TES3", header)
    base += record(b"CELL", subrecord(b"NAME", b"OpenMW Merge Fixture\0"),
                   subrecord(b"DATA", struct.pack("<iii", 1, 0, 0)),
                   subrecord(b"FRMR", struct.pack("<I", 1)),
                   subrecord(b"NAME", b"test_crate\0"),
                   subrecord(b"DATA", struct.pack("<6f", 1, 2, 3, 0, 0, 0)),
                   subrecord(b"FRMR", struct.pack("<I", 2)),
                   subrecord(b"NAME", b"test_door\0"),
                   subrecord(b"DATA", struct.pack("<6f", 4, 5, 6, 0, 0, 0)),
                   subrecord(b"FRMR", struct.pack("<I", 3)),
                   subrecord(b"NAME", b"test_crate\0"),
                   subrecord(b"DATA", struct.pack("<6f", 7, 8, 9, 0, 0, 0)),
                   subrecord(b"FRMR", struct.pack("<I", 4)),
                   subrecord(b"NAME", b"test_crate\0"),
                   subrecord(b"DATA", struct.pack("<6f", 11, 12, 13, 0, 0, 0)),
                   subrecord(b"FRMR", struct.pack("<I", 5)),
                   subrecord(b"NAME", b"test_crate\0"),
                   subrecord(b"DATA", struct.pack("<6f", 17, 18, 19, 0, 0, 0)),
                   subrecord(b"FRMR", struct.pack("<I", 6)),
                   subrecord(b"NAME", b"test_crate\0"),
                   subrecord(b"DATA", struct.pack("<6f", 23, 24, 25, 0, 0, 0)))
    base += record(b"CELL", subrecord(b"NAME", b"\0"),
                   subrecord(b"DATA", struct.pack("<iii", 2, 3, 4)))
    base += record(b"STAT", crate,
                   subrecord(b"MODL", b"longer_directory/longer_base_model.nif\0"))
    base += record(b"ACTI", subrecord(b"NAME", b"fixture_activator\0"),
                   subrecord(b"FNAM", b"Base Activator\0"),
                   subrecord(b"MODL", b"activator.nif\0"))
    base += record(b"STAT", subrecord(b"NAME", b"unrelated\0"),
                   subrecord(b"MODL", b"Other.nif\0"))
    base += record(b"DOOR", door, subrecord(b"MODL", b"Door.nif\0"))
    base += record(b"CREA", subrecord(b"NAME", b"native_creature\0"),
                   subrecord(b"MODL", b"Creatures\\Rat.NIF\0"),
                   subrecord(b"NPDT", struct.pack("<24i", *([0] * 24))),
                   subrecord(b"FLAG", struct.pack("<I", 0)))
    for name in (b"lamp", b"invisible_light"):
        model = (subrecord(b"MODL", b"Lamp.nif\0"),) if name == b"lamp" else ()
        base += record(b"LIGH", subrecord(b"NAME", name + b"\0"),
                       subrecord(b"LHDT", bytes(24)), *model)
    model_records = (
        (b"ALCH", b"ALDT", bytes(12)),
        (b"APPA", b"AADT", bytes(16)), (b"ARMO", b"AODT", bytes(24)),
        (b"BOOK", b"BKDT", bytes(20)),
        (b"CLOT", b"CTDT", bytes(12)), (b"LOCK", b"LKDT", bytes(16)),
        (b"INGR", b"IRDT", bytes(56)),
        (b"MISC", b"MCDT", bytes(12)), (b"PROB", b"PBDT", bytes(16)),
        (b"REPA", b"RIDT", bytes(16)), (b"WEAP", b"WPDT", bytes(32)),
    )
    for tag, data_tag, data in model_records:
        name = b"model_" + tag.lower()
        base += record(tag, subrecord(b"NAME", name + b"\0"),
                       subrecord(b"MODL", tag + b".nif\0"),
                       subrecord(data_tag, data))
    mod = record(b"TES3", header, subrecord(b"MAST", b"base.esm\0"),
                 subrecord(b"DATA", struct.pack("<Q", len(base))))
    mod += record(b"CELL", subrecord(b"NAME", b"OpenMW Merge Fixture\0"),
                  subrecord(b"DATA", struct.pack("<iii", 1, 0, 0)),
                  subrecord(b"FRMR", struct.pack("<I", 0x01000001)),
                  subrecord(b"NAME", b"test_crate\0"),
                  subrecord(b"DATA", struct.pack("<6f", 10, 20, 30, 0, 0, 0)),
                  subrecord(b"FRMR", struct.pack("<I", 0x01000002)),
                  subrecord(b"NAME", b"test_door\0"),
                  subrecord(b"DELE", bytes(4)),
                  subrecord(b"MVRF", struct.pack("<I", 0x01000003)),
                  subrecord(b"CNDT", struct.pack("<ii", 3, 4)),
                  subrecord(b"FRMR", struct.pack("<I", 0x01000003)),
                  subrecord(b"NAME", b"test_crate\0"),
                  subrecord(b"DATA", struct.pack("<6f", 40, 50, 60, 0, 0, 0)),
                  subrecord(b"MVRF", struct.pack("<I", 0x01000004)),
                  subrecord(b"CNDT", struct.pack("<ii", 5, 6)),
                  subrecord(b"FRMR", struct.pack("<I", 0x01000004)),
                  subrecord(b"NAME", b"test_crate\0"),
                  subrecord(b"DATA", struct.pack("<6f", 14, 15, 16, 0, 0, 0)),
                  subrecord(b"MVRF", struct.pack("<I", 0x01000005)),
                  subrecord(b"CNDT", struct.pack("<ii", 7, 8)),
                  subrecord(b"FRMR", struct.pack("<I", 0x01000005)),
                  subrecord(b"NAME", b"test_crate\0"),
                  subrecord(b"DATA", struct.pack("<6f", 20, 21, 22, 0, 0, 0)),
                  subrecord(b"MVRF", struct.pack("<I", 0x01000006)),
                  subrecord(b"CNDT", struct.pack("<ii", 15, 16)),
                  subrecord(b"FRMR", struct.pack("<I", 0x01000006)),
                  subrecord(b"NAME", b"test_crate\0"),
                  subrecord(b"DATA", struct.pack("<6f", 30, 31, 32, 0, 0, 0)))
    mod += record(b"STAT", crate, subrecord(b"MODL", b"Meshes\\Override.NIF\0"))
    mod += record(b"ACTI", subrecord(b"NAME", b"fixture_activator\0"),
                  subrecord(b"FNAM", b"Overridden Activator\0"),
                  subrecord(b"MODL", b"activator_override.nif\0"))
    mod += record(b"DOOR", door, subrecord(b"DELE", bytes(4)))
    final = record(b"TES3", header, subrecord(b"MAST", b"base.esm\0"),
                   subrecord(b"DATA", struct.pack("<Q", len(base))))
    final += record(b"CELL", subrecord(b"NAME", b"OpenMW Merge Fixture\0"),
                    subrecord(b"DATA", struct.pack("<iii", 1, 0, 0)),
                    subrecord(b"FRMR", struct.pack("<I", 0x01000003)),
                    subrecord(b"NAME", b"test_crate\0"),
                    subrecord(b"DATA", struct.pack("<6f", 70, 80, 90, 0, 0, 0)),
                    subrecord(b"FRMR", struct.pack("<I", 0x01000005)),
                    subrecord(b"NAME", b"test_crate\0"),
                    subrecord(b"DELE", bytes(4)),
                    subrecord(b"MVRF", struct.pack("<I", 0x01000006)),
                    subrecord(b"CNDT", struct.pack("<ii", 17, 18)),
                    subrecord(b"FRMR", struct.pack("<I", 0x01000006)),
                    subrecord(b"NAME", b"test_crate\0"),
                    subrecord(b"DATA", struct.pack("<6f", 90, 91, 92, 0, 0, 0)))
    manifest = bytearray(struct.pack("<4sHHI", b"MCL2", 2, 12, 3))
    for name, data in ((b"base.esm", base), (b"mod.esp", mod),
                       (b"restore.esp", final)):
        path = root / name.decode()
        path.write_bytes(data)
        build_index(path, path.with_suffix(path.suffix + ".mwidx"))
        manifest.extend(struct.pack("<HH", len(name), len(name)) + name + name)
    (root / "content.mcl").write_bytes(manifest)


if __name__ == "__main__":
    write_fixture(Path(sys.argv[1]))
