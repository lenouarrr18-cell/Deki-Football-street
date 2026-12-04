#!/usr/bin/env bash
# Prepare le paquet de distribution (§15) : dist/DekiFootballStreet-1.0.zip
# contenant PSP/GAME/DekiFootballStreet/EBOOT.PBP, le manuel, les commandes et les licences.
set -euo pipefail
cd "$(dirname "$0")/.."
VERSION=1.0
[ -f build/EBOOT.PBP ] || ./scripts/build.sh
rm -rf dist
mkdir -p dist/pkg/PSP/GAME/DekiFootballStreet dist/pkg/docs
cp build/EBOOT.PBP dist/pkg/PSP/GAME/DekiFootballStreet/
cp README.md dist/pkg/LISEZMOI.md
cp docs/manuel.md docs/commandes.md docs/regles.md docs/installation.md docs/credits-licences.md dist/pkg/docs/
python3 - "$VERSION" <<'PY'
import os, sys, zipfile
version = sys.argv[1]
out = f"dist/DekiFootballStreet-{version}.zip"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for root, _, files in os.walk("dist/pkg"):
        for f in files:
            path = os.path.join(root, f)
            z.write(path, os.path.relpath(path, "dist/pkg"))
print("Paquet :", out)
PY
