#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Isrc \
    tests/test_input_bindings.c src/components/input/bindings.c -lm \
    -o "$scratch/check-input-bindings"
"$scratch/check-input-bindings"
