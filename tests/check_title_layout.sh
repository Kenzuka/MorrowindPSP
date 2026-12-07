#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Isrc \
    tests/test_title_layout.c src/components/ui/title_layout.c -lm \
    -o "$scratch/check-title-layout"
"$scratch/check-title-layout"
