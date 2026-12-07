#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Isrc \
    tests/test_ray_pick.c src/components/physics/ray_pick.c -lm \
    -o "$scratch/check-ray-pick"
"$scratch/check-ray-pick"
