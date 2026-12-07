# Repository Guidelines

## Project Structure

This is an early native PSP engine reimplementation. `Resources/openmw/` is the local checkout of the pinned OpenMW 0.53.0 source tree (`2f7c6c034e7de7e652cb287db5704a5c0b7e874a`); it is read-only build input and the primary reuse/reference tree. See the README for checkout and game-data setup. `src/platform/psp/` contains PSP SDK entry-point and hardware-specific code. `src/components/esm3/` contains the first bounded game-data reader, and `tools/inspect_esm.py` is its host-side companion utility. Add shared runtime systems and further conversion steps in focused `src/` and `tools/` modules. Keep proprietary Morrowind files and generated converted data out of the repository.

## OpenMW Source Reuse

Reuse OpenMW before writing new engine code. Check `Resources/openmw/` for the
upstream implementation and follow this order:

1. If the source is portable with the existing compatibility shims, compile it
   directly and add it to `OPENMW_OBJECTS` in the `Makefile`.
2. If it depends on OGRE, MyGUI, SDL, Boost, Bullet, or Lua, extract the
   formula/state machine verbatim into a portable `src/components/` module,
   cite the upstream file and pinned revision, and add a host test.
3. Only platform layers (GE renderer, controller input, PSP file/heap, HUD
   drawing, services) are PSP-specific. They must call the portable
   OpenMW-derived modules rather than duplicate game rules.

Do not rewrite an upstream algorithm from memory when the source is available,
do not modify `Resources/openmw/`, and do not use another port (such as MW3DS)
as the behavior authority. The detailed policy and inventory are in
`docs/OPENMW_REUSE.md`.

## Build and Development

Install PSPSDK, then run `make` at the repository root to produce `EBOOT.PBP`. The Makefile detects `psp-config` on `PATH` or at `/opt/pspdev/bin/psp-config`; for a custom location, set `PSPDEV`/`PSPSDK` and add `$PSPDEV/bin` to `PATH`. Run `make clean` to remove generated files. The build requires the PSPSDK and cannot use a generic host compiler.

Run `python3 tools/inspect_esm.py /path/to/Morrowind` to check the source `Morrowind.esm` record stream. Add `--json` for machine-readable output. The inspector is read-only and uses only the Python standard library.

## Code Style

Use C for PSP platform glue and C++ for portable engine systems where appropriate. Indent C/C++ with four spaces, use `snake_case` for functions and variables, and `UPPER_SNAKE_CASE` for macros and constants. Keep PSP SDK calls inside the platform layer so future host-side tools and engine logic can be developed independently.

## Testing

Run the host checks in `tests/check_*.sh` before committing; add a new
`check_*.sh` when introducing a portable parser or rule module. For PSP-specific
changes, build with PSPSDK and check behavior on PPSSPP and, when available, PSP
2000/3000 hardware. For AI-assisted emulator checks, use the configured
`PPSSPP_EXECUTABLE` path or the path provided by the user. Follow the README's
PPSSPP setup for the Memory Stick layout and optional X11 input helper. Prefer
a read-only check against a legal retail install for
OpenMW parity, but never commit copyrighted game data or include it in test
fixtures.

## Contributions and Data Safety

Use short imperative commit subjects, such as `Add PSP controller input`. Pull requests should describe the change, list build or device checks performed, and include screenshots for visible changes. MW3DS is GPL-3.0-or-later; review and preserve required licensing notices before adapting its source. OpenMW is the sole behavioral and technical authority, and `Resources/openmw/` is the source to reuse before writing a replacement. Do not commit credentials, original game files, converted game data, or built game packages.
