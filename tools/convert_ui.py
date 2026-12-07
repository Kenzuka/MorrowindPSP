#!/usr/bin/env python3
"""Stage Morrowind's menu art and Magic Cards font for the PSP.

Reads the window-frame and splash textures from Morrowind.bsa and the
Magic Cards font (`.fnt` metrics plus `.tex` atlas) from the install's Fonts
folder. Writes under the output directory:

  ui/font.uif       glyph table and CP1252-byte-to-glyph-slot map (UIF1)
  ui/font.ptx       glyph atlas, white with glyph coverage in alpha
  ui/<name>.ptx     window frame pieces, the title splash, and icon art
  ui/manifest.json  every texture written and every one missing from the BSA

The `.fnt` layout (296-byte header, 256 records of 14 floats) and the slot
meaning follow OpenMW's FontLoader as read by MW3DS's
`tools/convert/uiassets.py` (GPL-3.0-or-later). This file is a PSP-specific
rewrite; see docs/UI1.md for the output layout.
"""

from __future__ import annotations

import argparse
import io
import json
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))

from bsa_archive import BSAArchive, BSAFormatError  # noqa: E402
from convert_texture import TextureError, convert_image  # noqa: E402

FONT_NAME = "Magic_Cards_Regular"
FONT_CODEC = "cp437"          # Morrowind's English font slots are code page 437 order
TEXT_CODEC = "cp1252"         # Morrowind script and dialogue text
FNT_HEADER_SIZE = 296
FNT_GLYPH_SIZE = 56
FNT_GLYPH_COUNT = 256
UIF_MAGIC = b"UIF1"
UIF_VERSION = 1
UIF_HEADER = struct.Struct("<4sHHHHHf")    # magic, version, atlas w/h, glyphs, reserved, line
UIF_GLYPH = struct.Struct("<HHHHfff")      # x, y, w, h, advance, left bearing, baseline
UNMAPPED_SLOT = 0xFF
FRAME_PARTS = ["top_left_corner", "top", "top_right_corner", "left", "right",
               "bottom_left_corner", "bottom", "bottom_right_corner"]
FRAMES = ["menu_thin_border", "menu_thick_border", "menu_button_frame", "menu_head_block"]
FRAME_TEXTURES = {f"{frame}_{part}" for frame in FRAMES for part in FRAME_PARTS}
SINGLES = ["menu_head_block_middle", "menu_icon_equip", "menu_icon_magic",
           "menu_icon_magic_equip", "menu_icon_barter", "compass", "door_icon",
           "menu_bar_gray", "target"]
SPLASH = "menu_morrowind"
SPLASH_MAX_SIDE = 512         # the PSP texture loader accepts 512 for the title splash
# Title menu buttons in OpenMW's order (mainmenu.cpp); each has an _over highlight.
TITLE_BUTTONS = ["return", "newgame", "savegame", "loadgame", "options",
                 "credits", "exitgame"]


def texture_sources() -> list[str]:
    names = [f"textures\\{frame}_{part}.dds" for frame in FRAMES
             for part in FRAME_PARTS]
    names += [f"textures\\{single}.dds" for single in SINGLES]
    names += [f"icons\\k\\{name}.dds"
              for name in ("health", "magicka", "fatigue")]
    names += [f"textures\\{SPLASH}.dds"]
    for button in TITLE_BUTTONS:
        names += [f"textures\\menu_{button}.dds",
                  f"textures\\menu_{button}_over.dds"]
    return names


def texture_max_side(stem: str) -> int:
    if stem == SPLASH or stem in FRAME_TEXTURES:
        return SPLASH_MAX_SIDE
    return 256


class UiAssetError(Exception):
    pass


def slot_char(slot: int) -> str:
    """The character a font slot draws in English Morrowind fonts ("" when none)."""
    return bytes([slot]).decode(FONT_CODEC, errors="ignore")


def parse_font(fnt: bytes, tex: bytes) -> tuple[Image.Image, list[dict], float]:
    """Morrowind `.fnt` and `.tex` -> (atlas, per-slot glyph records, line height).

    Each record holds a rectangle inside the atlas, the advance, the left bearing,
    and the baseline offset from the top of the line.
    """
    if len(fnt) < FNT_HEADER_SIZE + FNT_GLYPH_COUNT * FNT_GLYPH_SIZE or len(tex) < 8:
        raise UiAssetError("font metrics or atlas are too short")
    size, one_a, one_b = struct.unpack_from("<fii", fnt, 0)
    tex_w, tex_h = struct.unpack_from("<ii", tex, 0)
    if one_a != 1 or one_b != 1 or not (0 < tex_w <= 2048 and 0 < tex_h <= 2048) \
            or len(tex) < 8 + tex_w * tex_h * 4:
        raise UiAssetError("not a Morrowind font: bad header or atlas size")
    rgba = np.frombuffer(tex, np.uint8, tex_w * tex_h * 4, 8).reshape(tex_h, tex_w, 4)
    ink = rgba[..., 3] if rgba[..., 3].min() < 255 else rgba[..., :3].max(axis=2)

    rects = []
    for slot in range(FNT_GLYPH_COUNT):
        values = struct.unpack_from("<14f", fnt, FNT_HEADER_SIZE + slot * FNT_GLYPH_SIZE)
        _, tlx, tly, trx, _try, _blx, bly, _brx, _bry, width, height, kern_l, kern_r, ascent = values
        x1 = int(round(tlx * tex_w))
        y1 = int(round(tly * tex_h))
        w = int(round(trx * tex_w)) - x1
        h = int(round(bly * tex_h)) - y1
        rects.append((slot, x1, y1, w, h, width + kern_r, kern_l, size - ascent))

    def ink_in(image: np.ndarray) -> int:
        total = 0
        for _, x, y, w, h, *_ in rects:
            if w > 0 and h > 0:
                total += int(image[y:y + h, x:x + w].sum())
        return total

    # Rows are top-down by the observed layout; flip only when the glyph boxes
    # clearly hold more ink upside down.
    if ink_in(ink[::-1]) > ink_in(ink) * 1.2:
        ink = ink[::-1]

    records: list[dict] = []
    line = size
    for slot, x, y, w, h, advance, bearing, baseline in rects:
        # Spaces have no ink but keep an advance, so they must stay in the table.
        if not slot_char(slot) or advance <= 0 or w < 0 or h < 0:
            records.append({"slot": slot, "present": False})
            continue
        records.append({"slot": slot, "present": True, "x": x, "y": y, "w": w, "h": h,
                        "advance": float(advance), "bearing": float(bearing),
                        "baseline": float(baseline)})
        line = max(line, float(h))
    side = 256
    if tex_w > side or tex_h > side:
        raise UiAssetError(f"atlas {tex_w}x{tex_h} exceeds the 256-pixel PSP texture cap")
    atlas = Image.new("L", (side, side), 0)
    atlas.paste(Image.fromarray(np.ascontiguousarray(ink)), (0, 0))
    return atlas, records, line


def build_char_map(records: list[dict]) -> bytes:
    """Map each CP1252 byte value to the glyph slot that draws it, or UNMAPPED_SLOT."""
    slot_of_char = {slot_char(r["slot"]): r["slot"] for r in records if r["present"]}
    mapping = bytearray([UNMAPPED_SLOT] * 256)
    for value in range(256):
        try:
            character = bytes([value]).decode(TEXT_CODEC)
        except UnicodeDecodeError:
            continue
        if character in slot_of_char:
            mapping[value] = slot_of_char[character]
    return bytes(mapping)


def pack_uif(atlas_width: int, atlas_height: int, line: float, records: list[dict],
             char_map: bytes) -> bytes:
    output = bytearray(UIF_HEADER.pack(UIF_MAGIC, UIF_VERSION, atlas_width, atlas_height,
                                       FNT_GLYPH_COUNT, 0, line))
    for record in records:
        if record["present"]:
            output += UIF_GLYPH.pack(record["x"], record["y"], record["w"], record["h"],
                                     record["advance"], record["bearing"], record["baseline"])
        else:
            output += UIF_GLYPH.pack(0, 0, 0, 0, 0.0, 0.0, 0.0)
    output += char_map
    return bytes(output)


def read_entry(archive: BSAArchive, name: str, scratch: Path) -> Path | None:
    entry = archive.find(name)
    if entry is None:
        return None
    path = scratch / Path(name.replace("\\", "/")).name
    archive.extract(entry, path)
    return path


def convert_ui(data_dir: Path, output_dir: Path, scratch: Path) -> dict:
    manifest: dict = {"textures": [], "missing": [], "font": None}
    ui_dir = output_dir / "ui"
    ui_dir.mkdir(parents=True, exist_ok=True)

    font_fnt = data_dir / "Fonts" / f"{FONT_NAME}.fnt"
    font_tex = data_dir / "Fonts" / f"{FONT_NAME}_0_Lod_A.tex"
    if font_fnt.is_file() and font_tex.is_file():
        atlas, records, line = parse_font(font_fnt.read_bytes(), font_tex.read_bytes())
        char_map = build_char_map(records)
        (ui_dir / "font.uif").write_bytes(pack_uif(atlas.width, atlas.height, line,
                                                   records, char_map))
        rgba = Image.new("RGBA", atlas.size, (255, 255, 255, 0))
        rgba.putalpha(atlas)
        convert_image(rgba, ui_dir / "font.ptx", source_name=FONT_NAME)
        present = sum(1 for r in records if r["present"])
        mapped = sum(1 for b in char_map if b != UNMAPPED_SLOT)
        manifest["font"] = {"glyphs": present, "text_bytes_mapped": mapped, "line": line}
    else:
        manifest["missing"].append(f"font {FONT_NAME} ({font_fnt.name}, {font_tex.name})")

    bsa_path = data_dir / "Morrowind.bsa"
    archive = BSAArchive(bsa_path)
    for name in texture_sources():
        stem = Path(name.replace("\\", "/")).stem
        source = read_entry(archive, name, scratch)
        if source is None:
            manifest["missing"].append(stem)
            continue
        try:
            max_side = texture_max_side(stem)
            _, _, size = convert_texture_file(source, ui_dir / f"{stem}.ptx", max_side)
        except TextureError as error:
            manifest["missing"].append(f"{stem} ({error})")
            continue
        manifest["textures"].append({"name": stem, "bytes": size})
    (ui_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    return manifest


def convert_texture_file(source: Path, destination: Path, max_side: int) -> tuple[int, int, int]:
    try:
        image = Image.open(source)
    except (OSError, ValueError) as error:
        raise TextureError(f"{source}: {error}") from error
    return convert_image(image, destination, max_side=max_side, source_name=str(source))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data_dir", type=Path,
                        help="Morrowind install 'Data Files' directory (holds Morrowind.bsa and Fonts/)")
    parser.add_argument("--output-dir", type=Path, default=Path("build/ui"))
    args = parser.parse_args()
    scratch = args.output_dir / ".scratch"
    scratch.mkdir(parents=True, exist_ok=True)
    try:
        manifest = convert_ui(args.data_dir, args.output_dir, scratch)
    except (BSAFormatError, UiAssetError, OSError) as error:
        print(f"convert_ui: {error}", file=sys.stderr)
        return 1
    print(f"ui: {len(manifest['textures'])} textures, font={manifest['font']}, "
          f"missing={len(manifest['missing'])}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
