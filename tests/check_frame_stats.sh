#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c99 -O2 -Wall -Wextra -Werror -Isrc \
    tests/test_frame_stats.c src/components/perf/frame_stats.c \
    -o "$scratch/test_frame_stats"
"$scratch/test_frame_stats"
