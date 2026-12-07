# PGR1 Cell Pathgrid Package

`tools/build_cell_assets.py` reads the selected cell's `PGRD` record through
the current host-side merged-content converter. Exterior point coordinates are offset by the cell's
8,192-unit grid origin; interior points are already in world coordinates.
`tools/build_cell_mesh.py` writes `psp/cell.pgr`, and
`tools/stage_psp_cells.py` copies it beside the cell's PMS1, PFC1, and ACT1
packages when a pathgrid exists.

The little-endian header is `<4sIII`: magic `PGR1`, version `1`, node count,
and directed-link count. Each 20-byte node row is `<3fII`: Morrowind-space
position XYZ, first link index, and link count. The remaining table contains
little-endian 32-bit node indices. PGRD connections are emitted as symmetric
links as a prototype behavior; OpenMW parity has not been verified. Nodes and links are bounded to
65,535 and 524,280 respectively. The PSP validates every table span, float,
and link index before use.

The runtime uses the cell graph for scripted `AITravel`, hostile pursuit, and
wandering. A* follows linked points and rejects links blocked at three actor
body heights. When no usable route exists, the collision-grid A* fallback is
used. Route state is transient; it is rebuilt after cell loads and target
changes. PGR1 stores only one cell, so AI cannot yet follow doors or route
between streamed cells.
