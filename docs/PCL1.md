# PCL1 NIF Collision Mesh

`PCL1` is the per-model collision soup emitted by `tools/convert_nif.py`. The host cell baker reads it and transforms its triangles with each placed reference before writing the cell's PFC1 floor grid.

Its little-endian 12-byte header is `<4sHHI`: magic `PCL1`, version `1`, source flags (`1` when the model has a `RootCollisionNode`, otherwise `0`), and triangle count. Each triangle is nine 32-bit floats for three NIF-local-space vertices. Triangle data is kept unquantized at model scope so the cell placement transform can be applied before final grid generation.

The converter currently uses `RootCollisionNode` geometry, including hidden shapes and node transforms, when present; otherwise it uses visible, unskinned static shapes. NIFs marked with root `NiStringExtraData` beginning with `NC` are treated as non-colliding. The runtime uses near-horizontal triangles for ground support and steeper triangles for basic static wall collision. These rules still need comparison with OpenMW. Moving shapes, actors, and full movement-state behavior remain future work.
