# ITM1 Item Catalog

`ITM1` is generated from the ESM by `tools/build_items.py`. It stores
case-insensitively sorted IDs, display names, and weights for ALCH, APPA, ARMO,
BOOK, CLOT, INGR, LIGH, LOCK, MISC, PROB, REPA, and WEAP records. It stores compact
weapon data and a bounded potion-effect subset; meshes and textures stay in the
cell asset packages.

All offsets and integers are little-endian. Strings are CP1252 and
NUL-terminated; offsets are absolute from the package start.

| Structure | Layout | Size |
| --- | --- | ---: |
| Header | `<4sIII`: magic `ITM1`, version `6`, item count, table offset | 16 |
| Item v1 | `<II`: ID string offset, display-name offset | 8 |
| Item v2 | `<IIf`: ID string offset, display-name offset, weight | 12 |
| Item v3 | `<IIf9i`: v2 fields, weapon flag, weapon type, skill index, then chop/slash/thrust min/max damage | 48 |
| Item v4 | `<IIf9ii16i`: v3 fields, effect count, then four effect slots of effect ID, duration, magnitude min, magnitude max | 116 |
| Item v5 | `<IIf9ii16i4i`: v4 fields, armor flag, armor type, armor skill index, armor rating | 132 |
| Item v6 | `<IIf9ii64i4if`: v5 fields, weapon speed from WPDT | 328 |

The table immediately follows the header. String data follows the table.
`src/components/items/itm1.c` validates the package and uses binary search to
read a single item without loading the complete catalog. The reader accepts v1
catalogs (with weight treated as zero), v2 catalogs, and v3 through v6 catalogs.
The host converter emits v6, reads weapon type,
damage, and speed from the native `WPDT` subrecord, and retains up to sixteen
`ALCH` `ENAM` effects.
It also reads `ARMO` AODT type, armor weight and rating. The portable armor
component applies provisional weight classes, slot weights, bracer slot
mapping and unarmored fallback; inventory Square equips the selected piece.
These armor rules need OpenMW parity checks.
Weapon types map to Morrowind skills: short blade 22, long blade 5,
blunt 4, spear 7, axe 6, and marksman 23.

The PSP's `AddItem`, `RemoveItem`, and `GetItemCount` MWScript bindings use this
catalog and the bounded stack store in `src/components/items/inventory.c`.
The inventory persists in the single SAV1 save slot and contributes to carried
weight. Carry capacity is Strength times `fEncumbranceStrMult`; movement slows
with normalized weight and stops above capacity. ITM1 v3 weapon rows provide
the governing skill and three attack damage ranges for inventory equipment and
the melee and ranged combat runtime. Bow and crossbow shots use matching arrow
and bolt rows for damage, while thrown weapon stacks are consumed directly.
Open the inventory with L and use Square on a weapon
to equip or unequip it. Holding Cross charges a focused attack and releasing
Cross resolves it; charge rate follows weapon speed and the prototype's
0.8-second wind-up setting, which needs comparison with OpenMW. Older ITM1
catalogs default weapon speed to 1.0.
Triangle uses a potion from the inventory. Restore
Health, Restore Magicka, and Restore Fatigue use the midpoint magnitude
aggregated over duration and apply immediately;
unsupported potion effects remain visible in the catalog but are not consumed
by this first item-use slice. Leveled-list resolution, containers, item drop,
Feather, and Burden effects remain future work.

Generate and stage it with:

```sh
python3 tools/build_items.py /path/to/Morrowind build/items.itm
python3 tools/stage_psp_cells.py /path/to/psp/data \
  --items build/items.itm \
  build/cell-assets/imperial-prison-ship/manifest.json
```
