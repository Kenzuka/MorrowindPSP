# NRI1 Static NIF Reference Package

`NRI1` stores static placed model references separately from the temporary
flattened `cell.pms` geometry. It preserves reference identity, model path, and
the source position, rotation, and scale so a runtime scene loader can resolve
each model through the staged OpenMW VFS.

The 20-byte little-endian header is `<4sIIII`: magic `NRI1`, version `1`, row
count, row offset, and string-table offset. Each 44-byte row is `<IIII7f`:
reference number, content-file index, object-ID string offset, model-path string
offset, three position floats, three rotation floats, and scale. Strings are
NUL-terminated Windows-1252 for consistency with the current cell asset
packages. Offsets are absolute from the beginning of the file.

The host cell baker writes `cell.nri` for references with a static model and
omits actor and pickup references, which remain represented by `cell.act` and
the interaction runtime. The PSP staging tool copies this file alongside the
other per-cell packages. At runtime, the PSP renderer reads NRI1, resolves each
model under `data/vfs/`, and asks the bounded OpenMW NIF wrapper for static
geometry. If NRI1 is missing, the renderer can build a scene directly from
merged CELL placements and staged NIFs for the supported object types. If
a resolved model fails to load, the loader tries `cell.pms`. A terrain-only
exterior can load with no static models when LAND is available and no
placements failed resolution. A malformed NRI1 also triggers the PMS fallback. Actor and
collision packages remain separate. Use `stage_openmw_assets.py` to stage
the model assets and `stage_psp_cells.py` to stage the cell packages.
With an ordered OpenMW content list staged, the cell staging tool also
accepts collision and actor packages without either geometry sidecar.
Transitions and saved positions keep using the canonical `cell.pms` path
to locate companion files. Direct CELL loading still requires supported
references and matching staged NIFs.


Before a cell load, the PSP path supplies the OpenMW-parsed, load-order merged
CELL references. Matching `(content-file index, reference number)` rows take
the winning reference's position, rotation, and scale. If the winning CELL
reference changes the base object ID, the loader resolves the replacement
through the typed model lookup. If the replacement cannot be loaded, the
renderer omits that instance. NRI1 instances absent
from that active merge are hidden, which covers deleted and moved-out
references. Live CELL references absent from NRI1, including objects added by
plugins and objects moved into the cell, can be added through the typed lookup
for `STAT`, `ACTI`, `DOOR`, `CONT`, `LIGH`, and item records `ALCH`, `APPA`,
`ARMO`, `BOOK`, `CLOT`, `INGR`, `LOCK`, `MISC`, `PROB`, `REPA`, and `WEAP`.
Those 16 typed record readers come from the pinned OpenMW source and share
OpenMW effect, skill, and attribute tables where needed. `CREA`, `NPC_`, and
`BODY` remain on the actor/body-part path. Light records contribute geometry
when they name a model. Light emission and animation remain open. The loader
uses the normalized mesh
path and the merged placement transform. An unresolved model or invalid
transform skips that supplemental instance. A valid empty NRI1 can receive
these objects. Actors still use the separate actor path. Resolved IDs
are cached in a bounded 128-entry cache. Cold lookup cost on real PSP hardware
still needs measurement.

This is an early static-scene path, not parity with OpenMW. It has fixed limits
for models, references, vertices, indices, and package size. It selects
`NiLODNode` child ranges by camera distance, with at most eight nested levels;
children without a range stay inactive like OpenMW's OSG node. Deeper LOD
nesting is rejected. It
does not implement animation, skinning, OpenMW lighting, fully sorted
transparency, or native NIF collision. It carries NIF diffuse color/alpha and
vertex-color mode inputs without reproducing the OpenMW shader. No visual or performance result
has been verified on PSP hardware.

On PSP, the latest cell load is summarized in `data/render.log`.
`mesh_source` reports `cell`, `nri`, `pms`, or `none`. The `nri_us`
field measures the native attempt, including a direct CELL load when needed.
The `pms_us` field measures the fallback attempt. Both use microseconds. The `placed_lookup_us`
subtotal is included in `nri_us` and counts only the uncached queries
reported by `placed_lookups`. `native_models` reports the number of loaded
unique models. These timings exclude the CELL merge, terrain, collision,
and frame rendering.
