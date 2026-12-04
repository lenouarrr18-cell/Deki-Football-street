#!/usr/bin/env bash
# Compile et lance les tests sur PC (gcc ou clang, sans PSPSDK).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build-tests
CFLAGS="-std=c99 -O2 -Wall -Wextra"
${CC:-cc} $CFLAGS -o build-tests/sim_test tests/sim_test.c src/match.c -lm
${CC:-cc} $CFLAGS -o build-tests/unit_test tests/unit_test.c src/savefmt.c src/match.c src/synth.c -lm
echo "== Logique de match"; ./build-tests/sim_test
echo "== Sauvegarde et son"; ./build-tests/unit_test
