#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
python3 - "$scratch/cell.pms" <<'PY'
import struct, sys
HEADER = struct.Struct("<4sHHII")
BATCH = struct.Struct("<HHIIHH10f")
texture = b"textures/test.ptx"
vertices = b"".join(struct.pack("<5h4BH", 0, 0, 0, 0, 0, 1, 2, 3, 255, 0)
                    for _ in range(3))
indices = struct.pack("<3H", 0, 1, 2)
batch = (BATCH.pack(len(texture), 0, 3, 3, 0, 0,
                    0.0, 0.0, 0.0, 1.0, 1.0, 1.0,
                    0.0, 0.0, 1.0, 1.0)
         + texture + b"\0" * ((-len(texture)) & 3)
         + vertices + indices + b"\0" * ((-len(indices)) & 3))
with open(sys.argv[1], "wb") as output:
    output.write(HEADER.pack(b"PMS1", 2, 1, 3, 3))
    output.write(batch)
PY
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror \
    tests/test_pms_parse.c -o "$scratch/pms_parse"
"$scratch/pms_parse" "$scratch/cell.pms"
