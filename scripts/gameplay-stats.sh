#!/usr/bin/env bash
# Mesures de gameplay (audit 4.1) : statistiques de matchs IA contre IA et d'un joueur simule contre l'IA.
# Usage : scripts/gameplay-stats.sh [matchs par configuration, 40 par defaut]
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build-tests
${CC:-cc} -std=c99 -O2 -Wall -Wextra -Isrc -o build-tests/gameplay_stats tools/gameplay_stats.c \
    src/match.c src/match_setpiece.c src/match_keeper.c src/data.c -lm
./build-tests/gameplay_stats "${1:-40}"
