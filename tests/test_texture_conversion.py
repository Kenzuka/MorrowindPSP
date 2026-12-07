#!/usr/bin/env python3
"""Checks PTX1 mip-chain generation for PSP texture filtering."""

from __future__ import annotations

import struct
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))

from convert_texture import (convert_image, convert_texture, max_mip_level,
                             nearest_power_of_two, texture_dimension,
                             texture_ptx_path)


class TextureConversionTests(unittest.TestCase):
    def test_converter_writes_aligned_opaque_bgr565_mip_chain(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            source = root / "source.png"
            target = root / "texture.ptx"
            Image.new("RGBA", (19, 9), (255, 0, 0, 255)).save(source)

            width, height, size = convert_texture(source, target)
            data = target.read_bytes()

            self.assertEqual((width, height), (16, 8))
            self.assertEqual(struct.unpack_from("<4sHHHH", data),
                             (b"PTX1", 2, 16, 8, 3))
            self.assertEqual(max_mip_level(width, height), 3)
            offsets = (12, 12 + 16 * 8 * 2,
                       12 + 16 * 8 * 2 + 8 * 4 * 2,
                       12 + 16 * 8 * 2 + 8 * 4 * 2 + 4 * 2 * 2)
            for offset in offsets:
                self.assertEqual(struct.unpack_from("<H", data, offset)[0],
                                 0x001F)
            self.assertEqual(size, len(data))

    def test_mip_chain_stops_at_two_pixel_major_axis(self) -> None:
        self.assertEqual(max_mip_level(256, 256), 7)
        self.assertEqual(max_mip_level(8, 8), 2)
        self.assertEqual(max_mip_level(8, 1), 2)

    def test_texture_dimensions_choose_nearest_supported_size(self) -> None:
        self.assertEqual(nearest_power_of_two(192), 256)
        self.assertEqual(nearest_power_of_two(26), 32)
        self.assertEqual(nearest_power_of_two(192, max_side=128), 128)
        self.assertEqual(texture_dimension(13, 13), 8)
        self.assertEqual(texture_dimension(2, 2), 2)
        self.assertEqual(texture_dimension(2, 1), 1)
        self.assertEqual(texture_ptx_path("textures/stone.tga"),
                         Path("textures/stone.tga.ptx"))

    def test_converter_preserves_thin_power_of_two_frame_textures(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            source = root / "border.png"
            target = root / "border.ptx"
            Image.new("RGBA", (512, 2), (255, 255, 255, 255)).save(source)

            width, height, _size = convert_texture(source, target)

            self.assertEqual((width, height), (256, 1))
            self.assertEqual(struct.unpack_from("<4sHHHH", target.read_bytes()),
                             (b"PTX1", 2, 256, 1, 3))

    def test_resize_limits_size_and_reduces_aspect_distortion(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            root = Path(temp_dir)
            source = root / "source.png"
            target = root / "texture.ptx"
            Image.new("RGBA", (1000, 100), (255, 0, 0, 255)).save(source)

            width, height, _size = convert_texture(source, target)

            self.assertEqual((width, height), (256, 32))

    def test_transparent_edges_are_filtered_in_premultiplied_alpha(self) -> None:
        with tempfile.TemporaryDirectory() as temp_dir:
            target = Path(temp_dir) / "edge.ptx"
            image = Image.new("RGBA", (2, 1), (0, 0, 0, 0))
            image.putpixel((1, 0), (255, 255, 255, 255))

            convert_image(image, target, max_side=1)

            pixel = struct.unpack_from("<H", target.read_bytes(), 12)[0]
            self.assertEqual(pixel, 0x8FFF)


if __name__ == "__main__":
    unittest.main()
