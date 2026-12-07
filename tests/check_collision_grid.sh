#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Isrc \
    tests/test_collision_grid.c src/components/physics/collision_grid.c -lm \
    -o "$scratch/check-collision-grid"
"$scratch/check-collision-grid"
