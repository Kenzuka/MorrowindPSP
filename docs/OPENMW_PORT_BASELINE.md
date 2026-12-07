# OpenMW PSP Port Baseline

## Source and target snapshot

- OpenMW reference checkout: version `0.53.0`, commit `2f7c6c034e7de7e652cb287db5704a5c0b7e874a` (`openmw-52-rc1-432-g2f7c6c034e`).
- PSP toolchain present in this workspace: PSPSDK under `/opt/pspdev`, GCC `15.2.0`.
- Target models: PSP 2000 and 3000, each with 64 MB RAM and a 333 MHz maximum CPU clock.
- Existing PSP executable: C runtime assembled from `src/components/` and `src/platform/psp/`; this is prototype code, not OpenMW's runtime.

Recheck the OpenMW revision and toolchain when the port work changes branches or the SDK. Compatibility claims must name the tested OpenMW revision.

## Build feasibility

OpenMW's top-level build currently requires C++20 and CMake 3.28. Its full application links a desktop-oriented dependency set, including OpenSceneGraph, MyGUI, SDL2, Bullet, OpenAL, FFmpeg, Boost, ICU, LZ4, and Zlib. The PSP toolchain provides a modern C++ compiler, but that does not make the desktop application or those libraries available on PSP. The OpenMW scene graph, windowing, GUI, audio, and platform backends need PSP-specific implementations or replacements.

The PSP executable must also fit in a 64 MB system memory budget shared by the operating system, executable, runtime data, graphics buffers, and loaded assets. Therefore the port should use OpenMW's game rules, formats, subsystem contracts, and portable algorithms where their dependencies fit, while adapting rendering, storage, audio, and scheduling to PSP constraints. Replacing these backends is an implementation constraint; it is not permission to change game behavior.

`psp-size -A MorrowindPSP.elf` is a link-time inventory only. On-device
`render.log` records `free_memory_bytes` and `largest_free_block_bytes` at the
start and end of cell loads so real PSP runs can expose heap pressure and
fragmentation. PPSSPP cell-load diagnosis: the 1.79 MB Imperial Prison Ship PMS failed
with the default newlib heap. Requesting a 12 MB PSP heap with
`PSP_HEAP_SIZE_KB(12 * 1024)` now loads the full 1.79 MB cell in PPSSPP with
about 614 KB free; an earlier 8 MB heap stopped being sufficient once later
subsystems were linked in. `tools/reduce_pms.py` can reduce a PMS to a byte budget and its output passes a host structural validator, and both the full 1.79 MB and reduced 288 KB prison-ship packages completed cell initialization in 3/3 PPSSPP runs within 45 seconds. The global moved-reference cache build is capped at 256 CELL versions per build; moved-in references beyond that cap are not indexed yet. This is a
working memory-budget change, not proof of frame-rate or hardware parity. `frame-profile.log` records 120-frame windows with interval-based
average FPS and frame time, minimum, p95, p99, and maximum frame time, 1% low
FPS, draw calls, triangles, renderer submission time, GE wait, vblank wait, and
selected gameplay-section timings. Frame-time percentiles use nearest-rank
ordering over elapsed frame intervals; each window reports the number of
intervals actually measured (the initial window can have one fewer interval
than later windows). These diagnostics are instruments, not
performance evidence: no hardware memory or performance result is available
yet, and profiling overhead must be checked on retail devices.

The ESM reader uses PSP-side OSG math compatibility headers under `src/platform/psp/openmw/esm_compat/osg/`. A separate NIF overlay under `src/platform/psp/openmw/nif_compat/` supplies NIF math types and a PSP triangle-mesh representation compatible with the parser's collision extraction API, without shadowing ESM types. All 12 OpenMW `components/nif` translation units compile and are linked into EBOOT along with `src/components/render/openmw_nif.cpp`. That bounded C API accepts NIFs up to 4 MiB and 32,768 records, traverses root/child nodes with a 256-level and 65,536-visit cap, exposes at most 8,192 mesh instances, composes shape/parent matrices in OpenMW order, follows the initial child for switch and sequence nodes, and skips hidden nodes and inactive collision switches. It evaluates `NiLODNode` child ranges against camera distance with up to eight nested levels; children without ranges remain inactive like OpenMW's OSG node. Deeper nesting is rejected. The PSP runtime now consumes NRI1 references, resolves staged NIF paths under `data/vfs/`, and emits bounded geometry into the scene renderer. Moved-in CELL references resolve models through OpenMW typed readers for `STAT`, `ACTI`, `DOOR`, `CONT`, `LIGH`, and all item record types with model paths; `CREA`, `NPC_`, and `BODY` remain on the separate actor/body-part path. Material diffuse RGB/alpha, transformed NIF normals, LAND heightfield normals, texture UV/wrap settings, alpha test/blend metadata, and OpenMW's NIF vertex-color mode selection are carried to PSP mesh vertices. Transparent NIF batches are ordered back-to-front by transformed centers in a bounded list; overflow falls back to approximate instance-level ordering. `NiAlphaProperty::NoSorter` batches remain in source traversal order. Exact OpenMW bin inheritance and overflow scenes still need runtime comparison. The current unlit GU renderer cannot reproduce OpenMW's ambient/diffuse/specular/emission shader behavior, and this path has not been checked against OpenMW scenes or real hardware. Active controller and skinned NIFs are rejected as unsupported instead of being rendered in a static bind pose. Animation and skinning remain unimplemented. Bounded NIF collision extraction follows OpenMW collision-root selection. Changed and moved-in NRI1 static references append transformed, owner-tagged triangles to the PSP collision grid; changed packaged placements require PFC v4 owner identities, and skinned/unsupported NIF collision remains unavailable. Exact sorting-bin behavior and the OSG scene backend remain unimplemented; compile/link and synthetic loader checks do not establish rendering parity.

The PFC1 runtime loader rejects non-finite world origins and triangle coordinates. When building the spatial index, triangles spanning beyond the cell grid are clipped to grid bounds before conversion to integer bucket coordinates, avoiding overflow while retaining their in-grid coverage. Runtime asset paths normalize separators and ASCII case like OpenMW's VFS path helper and reject parent-directory components before joining them to the staged filesystem root.

The full desktop `openmw-lib` target is not a suitable PSP link target: `apps/openmw/CMakeLists.txt` assembles rendering, GUI, mechanics, world, physics, script, sound, and platform code into one library with those desktop dependencies. The practical path is to identify small dependency closures, port them behind explicit interfaces, and grow the PSP runtime in vertical slices. Do not copy a second gameplay implementation into the platform entry point.

## Cross-compile probe

`python3 tools/probe_openmw_psp.py /path/to/openmw` compiles OpenMW's
`components/esm3/esmreader.cpp`, `loadcell.cpp`, and `loadtes3.cpp` with PSPSDK.
It also links a temporary ELF that constructs `ESMReader`, opens a four-byte
memory stream, and references its record-name reader. This establishes that a
minimal OpenMW record-reader closure links with the PSP C++ runtime. A temporary
three-float `osg::Vec3f` header and a path-diagnostic stub are probe-only.
Separately, the PSP game build links `esmreader.cpp`, `loadtes3.cpp`, and
`toutf8.cpp`, `loadcell.cpp`, `loadspel.cpp`, `loadench.cpp`, `loadmgef.cpp`, `loadrace.cpp`,
`refid.cpp`, and `stringrefid.cpp`.
`ESMReader::open` and `Header::load` read TES3/HEDR and MAST through a PSP
file-backed stream and provide the runtime header values. OpenMW's
`Cell::loadNameAndData` parses selected CELL NAME/DATA/deletion fields and
`Cell::loadCell` advances to the placed-reference stream. The runtime iterator
then calls OpenMW's `Cell::getNextRef` and `CellRef::load` one reference at a
time, supplying each plugin's load-order index and parent-file mapping. The
results are converted to the existing bounded PSP reference struct. MCL2
version 3 carries the selected OpenMW code page (`win1250`, `win1251`, or
`win1252`) from staging into upstream parsing; version 2 manifests retain the
Windows-1252 default. The C-side index, CELL override merge, and moved-reference
placement cache remain prototype implementations; typed stores, archives, and
asset paths are not integrated. A successful build does not establish
file-parsing parity, memory fit, or hardware behavior.

## Port boundaries

| OpenMW domain | PSP direction | Current repository state |
| --- | --- | --- |
| Input and controls | Keep physical sampling in `src/platform/psp/`; expose portable samples and port action/binding semantics from OpenMW's `mwinput`. | `input.h` defines button/analog samples, `actions.h` carries pinned OpenMW action IDs plus PSP UI action IDs, `bindings.c` resolves button and axis bindings, and `input_psp.c` supplies compiled defaults plus `data/input.cfg` overrides. Title, menus, dialogue, inventory, container, script-message, death, movement, look, and run checks use the action resolver. The implementation is not OpenMW's full binding manager or in-game editor. |
| Content list and record stores | Port OpenMW's ordered content loading and override rules, then provide bounded PSP storage and lookup. Keep plugin identity and reference identity stable. | `tools/openmw_config.py` reads config chains, ordered data directories, content entries, and fallback archives. `tools/stage_openmw_content.py` validates TES3 master presence/order, copies `.esm`/`.esp` files individually, builds a bounded index for each, and writes an MCL2 list with staged paths and original plugin names. PSP validates TES3 `MAST` chains, maps master-list slots to load-order file indices, normalizes FRMR/MVRF identifiers to content-file/reference-number pairs, merges same-cell overrides while retaining deletion tombstones, and indexes moved references for interaction queries. The move cache is capped at 4,096; each queried cell is capped at 1,024 references. ACT1 v2/SAV1 v24 and container state preserve identity; SAV1 stores sparse key-unlocked and trap-disarmed reference states. Matching NRI1 instances use merged transforms and absent instances are hidden; moved-in `STAT`, `ACTI`, `DOOR`, `CONT`, `LIGH`, and model-bearing item records resolve through the corresponding OpenMW readers, with a 128-ID cache. Actors retain a separate path. Typed SPEL/ENCH/MGEF/RACE/BSGN lookups, the portable magic cost/success rules, instant and timed restore/damage effects, and SAV1 v25 birthsign/learned-spell persistence feed the game menu's Spells screen, which casts the player's race and birthsign spells/powers. Script AddSpell/RemoveSpell update the learned list. The path builds and PPSSPP 1.20.4 boots the EBOOT with staged retail data through character setup, the Spells screen, and a Mara's Gift RestoreHealth cast; race/birthsign spells are preloaded in one upstream SPEL-range pass before the cell load. Birthsign ability side effects, dialogue/merchant learning, active handlers beyond timed restore/damage, and target/touch/area casting remain missing. Typed record stores, broad parity checks, and static cell package version semantics remain incomplete. |
| ESM3 and archives | Port OpenMW readers incrementally, preserving validation, encodings, compression, and error semantics. Use bounded reads and indexes where they do not alter results. | Pinned upstream `ESMReader`, `Header::load`, `Cell::loadNameAndData`, `Cell::loadCell`, `Cell::getNextRef`, `CellRef::load`, `Pathgrid::load`, `Land::load`, `LandTexture::load`, `loadLandRecordData`, `RefId`, and UTF-8 conversion code are linked into EBOOT. A PSP `FILE` stream and bounded adapters parse TES3 headers, selected CELL metadata, placed references with plugin parent mappings, active-cell PGRD records, and exterior LAND height/texture/color data. PGRD, LAND, and LTEX lookup metadata are cached in configured load order. Typed SPEL, ENCH, MGEF, and RACE records are parsed with the pinned `Spell::load`, `Enchantment::load`, `MagicEffect::load`, and `Race::load`; lookups honor later plugin overrides and deletions, and effect lists are bounded to 16 entries. The portable magic rules and instant restore/damage effects are linked into the runtime. `tools/stage_openmw_assets.py` expands configured Morrowind BSA 0x100 archives and loose directories in OpenMW source priority, converts images into extension-preserving PSP PTX1 files, and writes a source/conversion manifest; a synthetic BSA/override/texture fixture passes. The terrain-texture lookup consumes staged VFS PTX files after OpenMW-style directory correction; arbitrary runtime asset lookup, archive-backed runtime access, and typed asset resolution remain absent. Terrain blend/LOD behavior is incomplete. PGR1 remains a pathgrid fallback. MCL2 version 3 staging carries the selected OpenMW code page into upstream parsing; legacy version 2 lists default to Windows-1252. The C reader still owns record indexing and CELL override/moved-placement integration. Parsing parity and hardware execution are unverified. |
| Runtime assets and references | Load OpenMW-merged cell references and resolve NIF/texture/audio assets through the configured VFS at runtime, retaining mod overrides and reference identity. | Placed references are available through upstream CELL parsers and a bounded merge. Before a cell load, matching NRI1 references take winning transforms; NRI1 instances absent from the active merge are hidden. Moved-in references resolve model paths with OpenMW typed readers for `STAT`, `ACTI`, `DOOR`, `CONT`, `LIGH`, and all item types with model paths. The host baker writes `cell.nri`; PSP staging copies it, and the room renderer loads NIF geometry from the staged VFS. Missing NRI1 or failed base model loads clear the partial native scene and fall back to flattened `cell.pms`. Terrain/PMS/NIF textures use staged PTX assets with OpenMW-style DDS/original-extension/top-level lookup. Host staging expands archives and loose files in override order. `NiLODNode` ranges select child meshes by camera distance; missing ranges remain inactive and nesting above eight is rejected. Transparent NIF batches receive bounded back-to-front sorting by transformed center; `NoSorter` batches remain in source traversal order, with instance-level ordering on overflow. Exact bin inheritance and overflow-scene parity remain unverified. The NIF API extracts bounded root-local collision triangles using OpenMW collision-root rules, and the PSP grid receives transformed owner-tagged triangles for changed or moved-in NRI1 placements when a PFC grid is loaded. Older ownerless PFC files cannot replace moved packaged collision. Actor/body-part integration, material lighting parity, animation, skinning, generalized runtime VFS resolution, and scene parity checks remain absent. |
| World, mechanics, scripts | Port OpenMW-owned behavior and state transitions into portable components with explicit world, mechanics, and script interfaces. | Independent prototype slices exist; they are not OpenMW runtime components and do not provide full parity. |
| Rendering and GUI | Implement PSP GU backends for OpenMW scene and interface behavior; convert source assets only to meet measured PSP limits. | The custom PSP renderer builds exterior terrain from upstream LAND/LTEX data and now has a static NIF scene path driven by NRI1 with staged VFS textures. `cell.pms` remains the fallback; actors remain converted. Terrain effects/LOD, full OpenMW material behavior, exact transparency sorting-bin behavior, native collision, original OpenMW UI, and visual comparison remain incomplete. |
| Audio and platform services | Implement PSP audio/filesystem/timing services behind platform interfaces. | Audio and full platform service abstractions are absent. OpenMW warning/error logs now route through the PSP debug screen with severity labels; verbose logging, persistent logs, and diagnostics for the remaining platform services are not implemented. |

## First implementation sequence

1. Keep PSP hardware calls behind platform adapters. Physical button reads are isolated in the PSP adapter, and context-specific UI plus gameplay use configurable actions. Next port OpenMW's binding manager behavior and in-game editor.
2. Port content loading in small slices: plugin metadata and order, master dependencies, then typed record lookup and override/deletion behavior. Compare each slice with the OpenMW reference revision above.
3. Use OpenMW's ESM3/BSA readers as the format authority and port reader behavior into bounded PSP-friendly interfaces. Do not treat a premerged file as a substitute for load-order semantics.
4. Move prototype behavior into the corresponding portable subsystem interfaces only when it can be checked against OpenMW. Keep unsupported behavior visible as a gap rather than silently approximating it.
5. Continue replacing C ESM parsing with bounded interfaces over the linked OpenMW ESM reader. CELL reference records now use OpenMW's `Cell::getNextRef`/`CellRef::load`; remaining work includes record indexing, load-order override merging, and moved-reference integration. Compare malformed files, records, overrides, and reference identity against the pinned source.
6. Expand NRI1 and moved-reference model handling across OpenMW object types; typed readers and synthetic coverage now include statics, activators, doors, containers, lights, and all item records with model paths. Add PSP parity fixtures for transforms/materials/visibility and moved-only placements, integrate actor/body-part records, then reduce the prototype's baked static-cell fallback. Keep asset conversion only as a documented PSP hardware optimization after source semantics and parity checks are established.
7. Add PSP graphics, GUI, and audio backends behind those interfaces, with memory and frame-time budgets measured on hardware.

## Acceptance gates

- A dependency is considered PSP-ready only when it cross-compiles with the repository's PSPSDK toolchain and its memory/runtime needs fit the target budget.
- A ported rule is considered compatible only after a focused comparison against the same content and OpenMW revision.
- A converted asset is considered acceptable only after its visual/material differences and memory cost are recorded and reviewed.
- A frame-rate claim requires retail PSP 2000 and 3000 measurements; emulator output is not hardware evidence.

This baseline is a planning aid, not a compatibility result. Update it when a subsystem is ported or an assumption changes.
