#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Isrc \
    tests/test_depth_sort.c src/components/render/depth_sort.c \
    -o "$scratch/check-depth-sort"
"$scratch/check-depth-sort"
