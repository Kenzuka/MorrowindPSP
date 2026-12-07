#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -Isrc \
    tests/test_asset_path.c src/components/render/asset_path.c \
    -o "$scratch/check-asset-path"
"$scratch/check-asset-path"
