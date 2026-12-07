# MW3DS actor conversion sources

These modules are adapted from `tools/convert/` in [MW3DS](https://github.com/3ds-conspiracy/mw3ds), upstream revision `1592f62`. They provide Morrowind NPC and creature assembly, idle-pose skinning, ESM record access, and BSA asset lookup for the host-side PSP cell converter. The NIF parser is shared from `tools/vendor/mw3ds_nif.py`.

`build_cell_actors.py` uses the upstream builders to compose each placed NPC from its race body parts, head, hair, and equipped items, or to pose a creature's own NIF skeleton. It serializes the first idle pose into the existing PMS1 geometry format. PSP runtime animation and actor AI are not implemented yet.

The upstream code is GPL-3.0-or-later. Preserve its license and attribution notices; see the repository [LICENSE](../../../LICENSE).
