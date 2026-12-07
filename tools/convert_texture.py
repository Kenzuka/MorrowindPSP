#!/usr/bin/env python3
"""Convert extracted DDS/TGA/BMP images to PSP 16-bit PTX1 textures."""

from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path

from PIL import Image

PTX_HEADER = struct.Struct("<4sHHHH")
PTX_MAGIC = b"PTX1"
PTX_VERSION_MIPMAPPED = 2
PTX_FORMAT_4444_MIPMAPPED = 2
PTX_FORMAT_565_MIPMAPPED = 3
MAX_SIDE = 256
MIN_SIDE = 1


class TextureError(Exception):
    pass


def texture_ptx_path(source: str | Path) -> Path:
    """Append .ptx while retaining the source format in the VFS filename."""
    path = Path(source)
    return path.with_name(path.name + ".ptx")


def nearest_power_of_two(value: int, max_side: int = MAX_SIDE) -> int:
    value = max(MIN_SIDE, min(max_side, value))
    lower = 1 << (value.bit_length() - 1)
    upper = min(lower << 1, max_side)
    return lower if value - lower < upper - value else upper


def texture_dimension(source_size: int, scaled_size: int,
                      max_side: int = MAX_SIDE) -> int:
    dimension = nearest_power_of_two(scaled_size, max_side)
    if source_size >= MIN_SIDE and dimension > source_size:
        dimension = 1 << (source_size.bit_length() - 1)
    return max(MIN_SIDE, dimension)


def max_mip_level(width: int, height: int) -> int:
    level = 0
    while max(width >> level, height >> level, 1) > 2 and level < 7:
        level += 1
    return level


def resize_rgba(image: Image.Image, width: int, height: int) -> Image.Image:
    """Filter RGBA in premultiplied-alpha space to avoid transparent-edge halos."""
    return image.convert("RGBa").resize(
        (width, height), Image.Resampling.LANCZOS).convert("RGBA")


def pack_rgba4444(image: Image.Image) -> bytes:
    pixels = bytearray(image.width * image.height * 2)
    source = image.tobytes()
    for pixel, offset in enumerate(range(0, len(source), 4)):
        red, green, blue, alpha = source[offset:offset + 4]
        r = (red * 15 + 127) // 255
        g = (green * 15 + 127) // 255
        b = (blue * 15 + 127) // 255
        a = (alpha * 15 + 127) // 255
        struct.pack_into("<H", pixels, pixel * 2,
                         (a << 12) | (b << 8) | (g << 4) | r)
    return bytes(pixels)


def pack_bgr565(image: Image.Image) -> bytes:
    pixels = bytearray(image.width * image.height * 2)
    source = image.tobytes()
    for pixel, offset in enumerate(range(0, len(source), 4)):
        red, green, blue = source[offset:offset + 3]
        r = (red * 31 + 127) // 255
        g = (green * 63 + 127) // 255
        b = (blue * 31 + 127) // 255
        # GU_PSM_5650 stores blue in the high five bits and red in the low five.
        struct.pack_into("<H", pixels, pixel * 2, (b << 11) | (g << 5) | r)
    return bytes(pixels)


def convert_texture(source: Path, destination: Path) -> tuple[int, int, int]:
    try:
        image = Image.open(source)
    except (OSError, ValueError) as error:
        raise TextureError(f"{source}: {error}") from error
    return convert_image(image, destination, source_name=str(source))


def convert_image(image: Image.Image, destination: Path, max_side: int = MAX_SIDE,
                  source_name: str = "image") -> tuple[int, int, int]:
    try:
        image = image.convert("RGBA")
        source_width, source_height = image.size
        opaque = image.getchannel("A").getextrema() == (255, 255)
        if source_width < 1 or source_height < 1:
            raise TextureError(f"{source_name}: invalid image dimensions")
        shrink = min(1.0, max_side / max(source_width, source_height))
        width = texture_dimension(
            source_width, max(1, round(source_width * shrink)), max_side)
        height = texture_dimension(
            source_height, max(1, round(source_height * shrink)), max_side)
        if image.size != (width, height):
            image = resize_rgba(image, width, height)
    except (OSError, ValueError) as error:
        raise TextureError(f"{source_name}: {error}") from error

    mip_level = max_mip_level(width, height)
    pixel_format = PTX_FORMAT_565_MIPMAPPED if opaque else PTX_FORMAT_4444_MIPMAPPED
    pack_pixels = pack_bgr565 if opaque else pack_rgba4444
    levels = bytearray()
    mip_image = image
    for level in range(mip_level + 1):
        levels.extend(b"\0" * (-len(levels) & 15))
        levels.extend(pack_pixels(mip_image))
        if level < mip_level:
            next_width = max(1, width >> (level + 1))
            next_height = max(1, height >> (level + 1))
            mip_image = resize_rgba(mip_image, next_width, next_height)

    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = destination.with_suffix(destination.suffix + ".tmp")
    with temporary.open("wb") as output:
        output.write(PTX_HEADER.pack(PTX_MAGIC, PTX_VERSION_MIPMAPPED,
                                     width, height, pixel_format))
        output.write(levels)
    temporary.replace(destination)
    return width, height, len(levels) + PTX_HEADER.size


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("path", type=Path, help="an image file or directory of extracted textures")
    parser.add_argument("--output-dir", type=Path, default=Path("build/psp-textures"))
    args = parser.parse_args()
    root = args.path if args.path.is_dir() else args.path.parent
    extensions = {".dds", ".tga", ".bmp", ".png"}
    files = sorted(path for path in root.rglob("*") if path.suffix.casefold() in extensions) \
        if args.path.is_dir() else [args.path]
    converted = failed = total_bytes = 0
    manifest: list[dict[str, object]] = []
    for source in files:
        try:
            with Image.open(source) as image:
                source_width, source_height = image.size
                source_is_opaque = (
                    image.convert("RGBA").getchannel("A").getextrema() == (255, 255))
                width, height, size = convert_image(
                    image, args.output_dir / source.relative_to(root).with_suffix(".ptx"),
                    source_name=str(source))
            converted += 1
            total_bytes += size
            transformations = ["convert source color to RGBA",
                               ("quantize opaque RGB888 to PSP BGR565" if
                                source_is_opaque
                                else "quantize RGBA8888 to RGBA4444"),
                               "generate mip chain with Lanczos filtering"]
            if not source_is_opaque:
                transformations.append(
                    "filter transparent edges in premultiplied-alpha space")
            if (source_width, source_height) != (width, height):
                transformations.append(
                    "resize to PSP power-of-two dimensions with Lanczos filtering")
            manifest.append({
                "source": str(source.relative_to(root).as_posix()),
                "output": str(source.relative_to(root).with_suffix(".ptx").as_posix()),
                "source_dimensions": [source_width, source_height],
                "output_dimensions": [width, height],
                "output_bytes": size,
                "pixel_format": "BGR565" if source_is_opaque
                    else "RGBA4444",
                "transformations": transformations,
            })
        except TextureError as error:
            failed += 1
            print(error, file=sys.stderr)
        except (OSError, ValueError) as error:
            failed += 1
            print(f"{source}: {error}", file=sys.stderr)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    manifest_path = args.output_dir / "texture-conversion-manifest.json"
    manifest_path.write_text(json.dumps({
        "format": "psp-texture-conversion-v1",
        "texture_count": len(manifest),
        "textures": manifest,
    }, indent=2), encoding="utf-8")
    print(f"Textures: {len(files)}; converted: {converted}; failed: {failed}")
    print(f"PTX1 payload: {total_bytes} bytes; output: {args.output_dir}")
    print(f"Conversion report: {manifest_path}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
