#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_actor_refs.c src/components/actors/actor_refs.c -lm \
    -o "$scratch/test_actor_refs"
"$scratch/test_actor_refs"
