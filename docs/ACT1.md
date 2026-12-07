# ACT1 Actor Placement Package

`ACT1` is generated beside a merged `PMS1` cell package by
`tools/build_cell_mesh.py`. It keeps NPC, creature, and collectible item meshes
out of the static cell batches so the PSP runtime can draw, move, or disable
instances separately. Item records with a direct converted model are emitted
as dynamic instances; pressing Cross while aiming at one adds its ID to the
inventory and disables that reference. The host staging tool copies referenced
local-space actor meshes to the cell's `actors/` directory.

The 20-byte little-endian header is `<4sIIII`: magic `ACT1`, version `2`, actor
instance count, row table offset, and string table offset. Each 44-byte v2 row
is `<IIII7f`: ESM reference number, content-file index, object ID string
offset, relative actor mesh path string offset, Morrowind position XYZ,
rotation XYZ in radians, and scale. The PSP runtime still reads v1 rows
(`<III7f>`); those legacy rows receive content-file index zero. Strings are
null-terminated CP1252. Mesh paths are relative to the cell package
directory; the runtime rejects absolute paths and parent-directory segments.

Dynamic meshes use the existing `PMS1` batch layout and remain in local model
coordinates. The PSP caches nearby meshes under fixed vertex, index, and mesh
budgets, then applies the ESM placement translation, Z rotation, and scale at draw time.
Actor placement is the feet origin; the player's camera-height offset is not applied
to actor meshes. Pickup selection checks the forward cone, 112-unit range, and
the active cell collision line of sight. Dynamic references are bounded by the
runtime actor-instance limit and currently share that save-state capacity. Each
placed actor is addressed by its `(content-file index, ESM reference number)`
pair, so repeated placements of the same object can be targeted, disabled,
saved, and moved independently. The merged-plugin converter decodes owner and
local reference identity from its merged ESM reference number. The direct
single-file converter uses owner index zero. The separate MCL2 staged runtime
path does not yet produce merged actor packages or implement runtime CELL
reference merging. The
player has coarse horizontal blocking against actors. Scripted `AITravel`, hostile pursuit, and wander movement first use the active cell's converted ESM PGRD graph, following linked points and rejecting blocked body-height segments. When a cell has no usable PGRD route, bounded A* over the PFC1 128-unit floor grid is used. Routes are transient and recomputed after loading or a substantial target change. Cross-cell routes, door traversal by AI, and dynamic actor avoidance in route planning are not implemented.
`AIWander` chooses among pathgrid nodes reachable from the actor's start point
and inside its configured radius. Cells without a usable pathgrid use a
prototype fallback: actors mostly idle and occasionally choose a nearby
open-space target. This behavior is not yet verified against OpenMW. Wander
state and timers are saved. The `AIWander` time-of-day
argument is ignored, matching OpenMW's documented behavior and Morrowind's
original behavior. Idle animations, detailed actor collision, creature attack
animations, and combat spell use remain unimplemented.

Cell navigation data uses the [PGR1 package](PGR1.md).
