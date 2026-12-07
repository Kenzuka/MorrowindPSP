#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk_source=${OPENMW_SOURCE:-Resources/openmw}
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
common=(-Isrc -ffunction-sections -fdata-sections)
"${CC:-cc}" "${common[@]}" -Wall -Wextra -Werror -c src/components/esm3/reader.c -o "$scratch/reader.o"
"${CC:-cc}" "${common[@]}" -Wall -Wextra -Werror -c src/components/magic/spell.c -o "$scratch/spell.o"
"${CC:-cc}" "${common[@]}" -Wall -Wextra -Werror -c src/components/magic/effects.c -o "$scratch/effects.o"
"${CC:-cc}" "${common[@]}" -Wall -Wextra -Werror -c tests/test_magic_records.c -o "$scratch/test.o"
"${CXX:-c++}" "${common[@]}" -std=c++20 -Wl,--gc-sections \
    -Isrc/platform/psp/openmw/esm_compat -I"$sdk_source" -I"$sdk_source/build" \
    "$scratch/reader.o" "$scratch/spell.o" "$scratch/effects.o" "$scratch/test.o" \
    src/components/esm3/openmw_reader.cpp \
    tests/placed_model_host_log.cpp \
    "$sdk_source"/components/esm3/{esmreader,loadtes3,loadcell,cellref,loadstat,loadacti,loaddoor,loadcont,loadligh,loadalch,loadappa,loadarmo,loadbook,loadclot,loadingr,loadlock,loadmisc,loadprob,loadrepa,loadweap,loadmgef,loadskil,loadspel,loadench,loadrace,loadbsgn,loadcrea,aipackage,spelllist,transport,effectlist}.cpp \
    "$sdk_source"/components/esm/attr.cpp \
    "$sdk_source"/components/esm/{refid,stringrefid,esm3exteriorcellrefid,formid,generatedrefid,indexrefid}.cpp \
    "$sdk_source/components/toutf8/toutf8.cpp" -o "$scratch/check"
python3 tests/magic_fixture.py "$scratch/data"
"$scratch/check" "$scratch/data" "$scratch/data/content.mcl"
