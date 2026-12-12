#!/bin/sh
# Mesure de la qualite des passes et des receptions selon le niveau des joueurs (9.0).
set -e
cd "$(dirname "$0")/.."
mkdir -p build-tests
cc -O2 -Wall -Wextra -Isrc -o build-tests/pass_quality tools/pass_quality.c src/match.c src/match_setpiece.c \
   src/match_keeper.c src/data.c -lm
./build-tests/pass_quality "${1:-12}"
