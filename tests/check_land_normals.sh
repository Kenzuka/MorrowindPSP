#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Isrc \
    tests/test_land_normals.c src/components/render/land_normals.c -lm \
    -o "$scratch/check-land-normals"
"$scratch/check-land-normals"
