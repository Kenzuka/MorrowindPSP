#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_magic_effects.c src/components/magic/effects.c \
    -o "$scratch/test_magic_effects"
"$scratch/test_magic_effects"
