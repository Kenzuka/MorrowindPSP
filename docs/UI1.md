# UI1 UI Asset Conversion Prototype

`tools/convert_ui.py` stages Morrowind's own menu art and the Magic Cards
font for the PSP. It reads `Morrowind.bsa` and the install's `Fonts/` folder
and writes under `build/ui/ui/` (or the staged `data/ui/`). It does not copy
original game files into the repository.

Run it against a local install:

```sh
python3 tools/convert_ui.py "/path/to/Morrowind/Data Files" --output-dir build/ui
```

Outputs:

| File | Contents |
| --- | --- |
| `font.uif` | UIF1 glyph table and CP1252 byte-to-slot map (below) |
| `font.ptx` | Glyph atlas, PTX1 RGBA4444: white with glyph coverage in alpha |
| `menu_<frame>_<part>.ptx` | Window frame pieces for `menu_thin_border`, `menu_thick_border`, `menu_button_frame`, and `menu_head_block` (eight parts each) |
| `menu_head_block_middle.ptx`, `menu_icon_*.ptx`, `compass.ptx`, `door_icon.ptx` | Single images |
| `menu_morrowind.ptx` | Title splash, 512 by 256 |
| `menu_<id>.ptx`, `menu_<id>_over.ptx` | Title buttons: return, newgame, savegame, loadgame, options, credits, exitgame |
| `manifest.json` | Textures written, font glyph count, and any sources missing from the archive |

## UIF1 font table

Little-endian throughout.

- Header, 18 bytes, `<4sHHHHHf`: magic `UIF1`, version `1`, atlas width and
  height (`256`, `256`), glyph slot count (`256`), a reserved zero, and the
  line height in pixels.
- Glyph records, 256 slots of 20 bytes, `<HHHHfff`: atlas `x`, `y`, `w`, `h`,
  the advance in pixels, the left bearing, and the baseline offset from the top
  of the line. An absent slot is all zeros.
- Character map, 256 bytes: for each CP1252 byte value, the glyph slot that
  draws it, or `0xFF` when the font has no matching glyph.

Total size: `18 + 256 * 20 + 256 = 5394` bytes.

The font's slots follow code page 437 order for English releases. A CP1252
byte is therefore mapped to a slot only when the same character exists there.
Characters the font lacks, such as the curly quotes, are not drawn. The current
prototype does not yet provide substitute glyphs for them.

## Layout facts from the Magic Cards font

The `.fnt` header is 296 bytes (`float size`, two ones, name), followed by 256
records of 14 floats. The converter uses the top-left and bottom-right corners
for the glyph rectangle, the width plus right kerning for the advance, the left
kerning as the bearing, and `size - ascent` as the baseline. Some glyphs sit
higher inside their boxes, for example `W`. The records say so, and the converter
keeps them as written. Whether the in-game `W` looks the same is not verified.

## Texture limits

The PSP texture loader accepts power-of-two dimensions from 1 through 512, as
required by the PSP GU. UI frame pieces retain source dimensions up to 512 so
their two-pixel edges and corners are not enlarged to an artificial minimum.
The title splash is staged at up to 512 pixels per side. Cell and actor textures
keep the 256-pixel cap (`docs/PTX1.md`). The font atlas is 256 by 256.

## Current UI status

This document describes an early asset converter and prototype UI support. It
does not establish that the current PSP menus or HUD reproduce OpenMW's
Morrowind interface. The provisional UI must be compared with the original
OpenMW/Morrowind screens and completed or replaced as part of the native port.

## Title menu assets

The converter stages original Morrowind title menu images:
`textures/menu_<id>.dds` and `menu_<id>_over.dds`, written as
`menu_<id>.ptx` and `menu_<id>_over.ptx`. The PSP title screen uses the no-game
main menu order found in OpenMW's `apps/openmw/mwgui/mainmenu.cpp`: New Game,
Load Game (when a save probe succeeds), Options, Credits, and Exit Game.
Initial controller focus is Load Game when that entry exists, otherwise New Game,
matching `MainMenu::setVisible`.
Button layout follows OpenMW's `MainMenu::updateMenu` integer calculations:
image height is scaled to 64 logical pixels, the lower 16 logical pixels are
trimmed, buttons share the same centered box width computed from all menu
buttons, and the group has 24 pixels of bottom padding. The splash uses
OpenMW's default 4:3 background area and integer padding when menu stretching is
disabled. Pixel-coordinate fixtures cover a 480×272 screen. Options currently
shows a placeholder, and credits do not play OpenMW's video. The bottom-right
version label uses the pinned OpenMW 0.53.0 caption and the MyGUI layout's
right/bottom anchors with a black text shadow. This limited title screen is not
UI parity; in-game screens,
flows, configurable background stretching, visual comparison, and controller
behavior remain incomplete.

## In-game status bars

The PSP HUD draws health, magicka, and fatigue progress bars from the current
player stat values. Their 65×12 positions and 60×8 client areas follow
`openmw_hud.layout` and `openmw_hud_energybar.skin.xml`; the fill uses the
converted `menu_bar_gray.dds` source texture. The frame uses the original
`menu_thin_border` pieces at the `MW_Box` 2-pixel offsets, but stretches the
edge pieces instead of reproducing MyGUI's tiling. Fill tint uses OpenMW's
default `FontColor_color_health` (200, 60, 30), `FontColor_color_magic`
(53, 69, 159), and `FontColor_color_fatigue` (0, 150, 60) values. Content
staging writes effective values from the OpenMW config chain to
`hud-colors.bin`; the PSP reads that file at startup. The
configurable OpenMW `toggle_hud` action
shows or hides all three bars, following `HUD::setHmsVisible`; crosshair state
is independent, as in OpenMW. The centered 27×27 crosshair uses the original
`textures/target.dds` source and is hidden during the current dialog and menu
states.
A five-second cell-name notification appears at the top of the HUD after a
successful cell load, following `HUD::setCellName` timing. Weapon and spell
boxes use the `openmw_hud.layout` positions and show the equipped weapon and
selected spell labels; item icons and condition bars remain missing. The
minimap, status tooltips, and drowning feedback remain missing. A provisional **Spells** entry
in the game menu lists castable race powers and performs the bounded self-cast
slice described in `docs/MAGIC.md`; it does not reproduce Morrowind's magic
menu or its icon/list layout. Start and R both open the game menu overlay;
Start no longer leaves gameplay for the boot/status screen.

## Verification

- `tests/test_convert_ui.py` (synthetic fixtures only): glyph rectangle,
  advance, and baseline arithmetic; unused slots; rejection of short or
  foreign font files; the CP1252 map, including the cases where the font does
  not match; the UIF1 header and record layout; code page 437 slot meaning.
- Previous real-data check before the HUD bar assets were added: 40 textures
  written, font with 127
  glyphs and 125 mapped text bytes, nothing missing. A test string rendered
  from the table reads correctly in a host preview. The raised `W` shows in
  that preview too; it has not been compared with the game.

## Source attribution

The `.fnt` layout, the glyph arithmetic, and the code page 437 slot meaning
follow MW3DS's `tools/convert/uiassets.py` (GPL-3.0-or-later), which in turn
follows OpenMW's `FontLoader`. The code here is a PSP-specific rewrite.
