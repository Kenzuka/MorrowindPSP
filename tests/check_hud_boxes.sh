#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_hud_boxes.c src/components/ui/hud_boxes.c -lm \
    -o "$scratch/test_hud_boxes"
"$scratch/test_hud_boxes"
