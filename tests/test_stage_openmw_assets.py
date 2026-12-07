#!/usr/bin/env python3
"""Synthetic checks for OpenMW-order loose/BSA asset staging."""

from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from stage_openmw_assets import stage_assets  # noqa: E402


def write_bsa(path: Path, assets: list[tuple[str, bytes]]) -> None:
    names = [name.encode("cp1252") + b"\0" for name, _payload in assets]
    directory_size = len(assets) * 12 + sum(map(len, names))
    name_buffer = b"".join(names)
    offsets = []
    cursor = 0
    for name in names:
        offsets.append(cursor)
        cursor += len(name)
    payload_offset = 0
    file_table = bytearray()
    for _name, payload in assets:
        file_table.extend(struct.pack("<II", len(payload), payload_offset))
        payload_offset += len(payload)
    directory = (bytes(file_table)
                 + b"".join(struct.pack("<I", value) for value in offsets)
                 + name_buffer)
    hashes = bytes(len(assets) * 8)
    path.write_bytes(struct.pack("<III", 0x100, directory_size, len(assets))
                     + directory + hashes
                     + b"".join(payload for _name, payload in assets))


def png_bytes(color: tuple[int, int, int, int]) -> bytes:
    from io import BytesIO

    image = Image.new("RGBA", (4, 4), color)
    output = BytesIO()
    image.save(output, format="PNG")
    return output.getvalue()


class OpenMWAssetStagingTests(unittest.TestCase):
    def test_loose_directories_override_archives_and_textures_are_optimized(self) -> None:
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            base = root / "base"
            mod = root / "mod"
            output = root / "psp-data"
            (base / "meshes").mkdir(parents=True)
            (base / "textures").mkdir()
            mod.mkdir()
            write_bsa(base / "Morrowind.bsa", [
                ("meshes/ship.nif", b"archive mesh"),
                ("textures/stone.dds", png_bytes((255, 0, 0, 255))),
            ])
            (base / "meshes" / "Ship.NIF").write_bytes(b"base loose mesh")
            Image.new("RGBA", (4, 4), (0, 255, 0, 255)).save(
                base / "textures" / "Stone.DDS", format="PNG")
            (mod / "MESHES").mkdir()
            (mod / "MESHES" / "SHIP.nif").write_bytes(b"mod loose mesh")
            (mod / "Textures").mkdir()
            Image.new("RGBA", (4, 4), (0, 0, 255, 255)).save(
                mod / "Textures" / "STONE.dds", format="PNG")

            config = root / "openmw.cfg"
            config.write_text(
                f'data="{base.as_posix()}"\n'
                f'data="{mod.as_posix()}"\n'
                'fallback-archive="Morrowind.bsa"\n',
                encoding="utf-8")

            manifest = stage_assets(config, output)

            self.assertEqual((output / "vfs" / "meshes" / "ship.nif").read_bytes(),
                             b"mod loose mesh")
            texture = output / "vfs" / "textures" / "stone.dds.ptx"
            data = texture.read_bytes()
            self.assertEqual(struct.unpack_from("<4sHHHH", data),
                             (b"PTX1", 2, 4, 4, 3))
            self.assertEqual(struct.unpack_from("<H", data, 12)[0], 0xF800)
            self.assertEqual(manifest["archive_priority_low_to_high"],
                             ["Morrowind.bsa"])
            self.assertEqual(manifest["data_directory_priority_low_to_high"],
                             [str(base.resolve()), str(mod.resolve())])
            self.assertEqual(manifest["optimized_texture_count"], 3)
            self.assertTrue(all("transformations" in row
                                for row in manifest["textures"]))
            self.assertIn("terrain and PMS mesh texture loaders",
                          manifest["note"])


if __name__ == "__main__":
    unittest.main()
