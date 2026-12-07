#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_cell_name.c src/components/ui/cell_name.c -lm \
    -o "$scratch/test_cell_name"
"$scratch/test_cell_name"
