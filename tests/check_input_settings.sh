#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_input_settings.c src/components/input/settings.c \
    -o "$scratch/test_input_settings"
(
    cd "$scratch"
    ./test_input_settings
)
