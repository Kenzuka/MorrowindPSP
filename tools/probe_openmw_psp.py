#!/usr/bin/env python3
"""Compile and link a minimal OpenMW ESM3 reader slice with PSPSDK.

This does not build the game executable or verify runtime behavior. The tiny
OSG type shim and path diagnostic adapter are temporary compile/link aids.
"""

from __future__ import annotations

import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

OPENMW_REVISION = "2f7c6c034e7de7e652cb287db5704a5c0b7e874a"


OSG_VEC3F = r"""#pragma once
namespace osg {
class Vec3f {
public:
    Vec3f() = default;
    Vec3f(float x, float y, float z) : values{x, y, z} {}
    friend bool operator<(const Vec3f& left, const Vec3f& right) {
        if (left.values[0] != right.values[0]) return left.values[0] < right.values[0];
        if (left.values[1] != right.values[1]) return left.values[1] < right.values[1];
        return left.values[2] < right.values[2];
    }
private:
    float values[3]{};
};
}
"""

COMPAT_HEADER = r"""#include <cmath>
#include <stddef.h>
extern "C" size_t strnlen(const char *text, size_t limit);
"""

READER_PROBE = r"""#include <components/esm3/esmreader.hpp>
#include <components/files/conversion.hpp>

#include <memory>
#include <sstream>
#include <string>

namespace Files {
std::string pathToUnicodeString(const std::filesystem::path&) { return {}; }
}

int main() {
    ESM::ESMReader reader;
    auto stream = std::make_unique<std::istringstream>("TES3", std::ios::in | std::ios::binary);
    reader.openRaw(std::move(stream), {});
    return reader.getRecName() == "TES3" ? 0 : 1;
}
"""


def find_compiler(requested: str | None) -> str:
    if requested:
        return requested
    found = shutil.which("psp-g++")
    if found:
        return found
    fallback = Path("/opt/pspdev/bin/psp-g++")
    if fallback.is_file():
        return str(fallback)
    raise RuntimeError("psp-g++ not found; install PSPSDK or pass --compiler")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("openmw_source", type=Path,
                        help="OpenMW source checkout for the selected revision")
    parser.add_argument("--compiler", help="PSP C++ compiler (default: psp-g++)")
    args = parser.parse_args()

    source = args.openmw_source.resolve()
    compiler = find_compiler(args.compiler)
    revision = subprocess.run(
        ["git", "-C", str(source), "rev-parse", "HEAD"],
        check=False, capture_output=True, text=True)
    if revision.returncode or revision.stdout.strip() != OPENMW_REVISION:
        parser.error(f"expected OpenMW revision {OPENMW_REVISION}")
    print(f"OpenMW revision {revision.stdout.strip()}")
    source_files = (
        source / "components/esm3/esmreader.cpp",
        source / "components/esm3/loadcell.cpp",
        source / "components/esm3/loadtes3.cpp",
    )
    for source_file in source_files:
        if not source_file.is_file():
            parser.error(f"not an OpenMW source checkout: missing {source_file}")

    with tempfile.TemporaryDirectory(prefix="openmw-psp-probe-") as temporary:
        temporary_path = Path(temporary)
        shim = temporary_path / "osg"
        shim.mkdir()
        (shim / "Vec3f").write_text(OSG_VEC3F, encoding="ascii")
        compat = temporary_path / "psp_compat.hpp"
        compat.write_text(COMPAT_HEADER, encoding="ascii")
        probe_main = temporary_path / "reader_probe.cpp"
        probe_main.write_text(READER_PROBE, encoding="ascii")

        include_dirs = (temporary_path, source, source / "build", source / "components")
        common = [compiler, "-std=c++20", "-O2", "-G0", "-Wall", "-Wextra",
                  "-ffunction-sections", "-fdata-sections",
                  "-include", str(compat)]
        common.extend(f"-I{directory}" for directory in include_dirs)
        for source_file in source_files:
            output = temporary_path / f"{source_file.stem}.o"
            command = [*common, "-c", str(source_file), "-o", str(output)]
            result = subprocess.run(command, cwd=source, check=False)
            if result.returncode:
                print(f"Failed: {source_file.relative_to(source)}", file=sys.stderr)
                return result.returncode
            print(f"Compiled {source_file.relative_to(source)} ({output.stat().st_size} bytes)")

        probe_object = temporary_path / "reader_probe.o"
        result = subprocess.run(
            [*common, "-c", str(probe_main), "-o", str(probe_object)],
            cwd=source, check=False)
        if result.returncode:
            print("Failed: temporary ESMReader link probe", file=sys.stderr)
            return result.returncode

        executable = temporary_path / "openmw-esmreader-probe.elf"
        result = subprocess.run(
            [compiler, "-Wl,--gc-sections", str(probe_object),
             str(temporary_path / "esmreader.o"),
             str(temporary_path / "loadtes3.o"), "-o", str(executable)],
            cwd=source, check=False)
        if result.returncode:
            print("Failed: linking minimal ESMReader dependency closure", file=sys.stderr)
            return result.returncode
        print(f"Linked isolated PSP ELF ({executable.stat().st_size} bytes)")

    print("The probe ELF is not EBOOT.PBP and was not run on PPSSPP or PSP hardware.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError) as error:
        print(error, file=sys.stderr)
        raise SystemExit(2)
