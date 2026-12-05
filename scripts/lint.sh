#!/bin/sh
# Analyse statique (clang-tidy) des modules de jeu, avec les en-tetes du shim hote.
# Usage : ./scripts/lint.sh [fichiers...]   (par defaut : src/ hors police et modules qui appellent directement le SDK PSP)
set -e
cd "$(dirname "$0")/.."
if ! command -v clang-tidy >/dev/null 2>&1; then
    echo "clang-tidy introuvable : analyse ignoree." >&2
    exit 0
fi
CHECKS='-*,clang-analyzer-*,-clang-analyzer-security.insecureAPI.*,bugprone-*,-bugprone-easily-swappable-parameters,-bugprone-narrowing-conversions,-bugprone-implicit-widening-of-multiplication-result,-bugprone-branch-clone,-bugprone-switch-missing-default-case,-bugprone-incorrect-roundings,-bugprone-reserved-identifier,-bugprone-multi-level-implicit-pointer-conversion'
FILES="$*"
[ -n "$FILES" ] || FILES=$(ls src/*.c | grep -v -e font_data.c -e main.c -e audio.c -e input.c -e save.c -e net_psp.c)
OUT=$(clang-tidy -quiet --checks="$CHECKS" $FILES -- -std=c99 -Isrc -Itools/gushim -DHOST_BUILD 2>/dev/null | grep -E "warning:|error:" || true)
if [ -n "$OUT" ]; then
    echo "$OUT"
    echo "lint : $(echo "$OUT" | wc -l) avertissement(s)" >&2
    exit 1
fi
echo "lint : OK"
