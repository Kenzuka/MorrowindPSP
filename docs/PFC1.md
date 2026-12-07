# PFC1 Floor Collision Grid

`PFC1` is generated beside a baked `PMS1` cell package by `tools/build_cell_mesh.py`. It contains triangles from per-model `PCL1` collision meshes and a two-dimensional uniform grid so the PSP can query nearby floor and wall candidates. `PCL1` currently prefers NIF `RootCollisionNode` geometry, with visible static geometry as a fallback. The 128-unit bucket layout is a PSP-specific conversion and is not an OpenMW runtime format. Collision selection, movement, and physics behavior have not been verified against OpenMW. See [PCL1.md](PCL1.md).

Version 2 has a little-endian 28-byte header `<4sHHffHHII`: magic `PFC1`, version, bucket size (`128`), grid origin X and Z, column and row counts, collision triangle count, and total bucket references. Version 3 extends that header to 36 bytes with a float water height in PSP Y-up coordinates and a 32-bit `has_water` flag. Version 4 keeps the v3 header and water fields. All versions are followed by one `<II` bucket entry per row-major grid cell (first reference, reference count), then triangle data and bucket triangle indices. Versions 2 and 3 store each triangle as nine 32-bit floats in PSP `(x, y-up, z)` coordinates. Version 4 stores each as `<9fI>`: those coordinates plus a packed owner identity (content file index in the high 8 bits, reference number in the low 24 bits); terrain triangles use `0xffffffff`. Each triangle is listed in every 128-unit bucket overlapped by its X/Z bounds. The converter reads CELL's water flag and final pre-reference `INTV`/`WHGT` value; parity with OpenMW's interpretation has not been verified. Runtime accepts versions 2–4. Staging validates v2 collision counts and only accepts v2 when the terrain has no water; v3 and v4 staging also check water metadata against the cell manifest.

The converter and runtime allow up to 16,384 buckets (128 KiB for the bucket table). One exterior cell spans 64 × 64 buckets before the converter adds padding and includes objects that extend beyond the cell boundary.

The runtime treats terrain triangles steeper than 46 degrees as walls and allows object ramps up to 60 degrees for stepped movement. The five-point player-footprint floor query checks the center and four points 15.4 units away in one bucket traversal and chooses the highest supported floor within the movement's step-up/down range. For static collision it uses sphere-against-triangle pushes with three body spheres centered 56, 84, and 106 units above the feet and a 22-unit radius. A five-point vertical clearance query checks headroom before step-ups and during jumps. Segment queries traverse the same buckets and use triangle intersections for static line-of-sight checks. Version 4 owner identities let runtime collision queries suppress baked triangles for deleted, moved-out, relocated, or model-replaced references. Runtime batches owner identities before filtering triangles. Relocated references still need new collision geometry at their winning placement; actors still lack collision geometry. Cross requests a jump using the prototype's 330-unit takeoff speed and 627-unit/s² gravity. None of these movement values are verified against OpenMW.

This is not yet a full physics system: sphere pushes are run for two passes at horizontal movement substeps no longer than half the player radius; water supports buoyancy and basic pitch-controlled vertical swimming, while shore/bottom transitions, actor collision, complete slope response, and OpenMW movement parity remain to be implemented.

Run the host regression check for exterior grids and the bucket limit:

```sh
cc -std=c99 -O2 -Wall -Wextra -Isrc tests/test_collision_grid.c \
  src/components/physics/collision_grid.c -lm -o /tmp/test_collision_grid
/tmp/test_collision_grid
```

The PSP writes the active mesh and collision load status to `data/render.log`.
