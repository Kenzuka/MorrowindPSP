# CNT1 Container Catalog

`CNT1` is the host-converted catalog of Morrowind `CONT` records. The converter
preserves each container ID, display name, and its `NPCO` item stacks. Negative
stack counts are retained because Morrowind uses them for restocking stock.
The PSP runtime targets nearby placed containers, opens them with Circle, takes
one item with Cross, and takes the selected stack with Triangle. It keeps
changed stock in a 16-container cache, and SAV1 v17 stores those cached
inventories across cell transitions and save/load. Cache eviction reloads the
ESM stock, and negative restocking
counts are currently treated as a finite stack of their absolute size. Locking,
ownership, crime, and container respawn timers remain unsupported.

All values are little-endian and offsets are absolute. Strings use CP1252 and
are NUL-terminated. CNT1 v1 layout:

| Structure | Layout | Size |
| --- | --- | ---: |
| Header | `<4sIIII`: magic `CNT1`, version, container count, stack count, container table offset | 20 |
| Container | `<IIII`: ID offset, display-name offset, first stack index, stack count | 16 |
| Stack | `<iI`: signed count, item ID offset | 8 |

The stack table follows the container table, then the shared string area. The
container table is sorted by case-folded ID for binary search. Item IDs remain
separate strings so the runtime can resolve names and weights from ITM1.

`tools/build_containers.py` uses the selected ESM record stream. Deleted
containers are omitted. `tools/stage_psp_cells.py --containers` stages the
result as `data/containers.cnt`. The PSP reader validates table bounds and
exposes bounded lookup and iteration APIs in `src/components/items/cnt1.c`;
the PSP platform layer uses these to build the active cell's container targets
and populate the loot menu.
