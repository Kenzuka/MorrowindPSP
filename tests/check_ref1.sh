#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_ref1.c src/components/esm3/ref1.c -lm \
    -o "$scratch/test_ref1"
"$scratch/test_ref1" "$scratch/cell.refs"
