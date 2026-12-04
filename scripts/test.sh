#!/usr/bin/env bash
# Compile et lance les tests de logique de match sur PC (gcc ou clang, sans PSPSDK).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build-tests
${CC:-cc} -std=c99 -O2 -Wall -Wextra -o build-tests/sim_test tests/sim_test.c src/match.c -lm
./build-tests/sim_test
