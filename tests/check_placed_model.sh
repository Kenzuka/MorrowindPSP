#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk_source=${OPENMW_SOURCE:-Resources/openmw}
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
common=(-Isrc -ffunction-sections -fdata-sections)
"${CC:-cc}" "${common[@]}" -c src/components/esm3/reader.c -o "$scratch/reader.o"
"${CC:-cc}" "${common[@]}" -c tests/test_placed_model.c -o "$scratch/test.o"
"${CXX:-c++}" "${common[@]}" -std=c++20 -Wl,--gc-sections \
    -Isrc/platform/psp/openmw/esm_compat -I"$sdk_source" -I"$sdk_source/build" \
    "$scratch/reader.o" "$scratch/test.o" src/components/esm3/openmw_reader.cpp \
    tests/placed_model_host_log.cpp \
    "$sdk_source"/components/esm3/{esmreader,loadtes3,loadcell,cellref,loadstat,loadacti,loaddoor,loadcont,loadligh,loadalch,loadappa,loadarmo,loadbook,loadclot,loadingr,loadlock,loadmisc,loadprob,loadrepa,loadweap,loadmgef,loadskil,loadcrea,aipackage,spelllist,transport,effectlist}.cpp \
    "$sdk_source"/components/esm/attr.cpp \
    "$sdk_source"/components/esm/{refid,stringrefid}.cpp \
    "$sdk_source/components/toutf8/toutf8.cpp" -o "$scratch/check"
python3 tests/placed_model_fixture.py "$scratch/data"
"$scratch/check" "$scratch/data" "$scratch/data/content.mcl"
