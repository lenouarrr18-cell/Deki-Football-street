#!/usr/bin/env bash
# Prepare le paquet de distribution (§15) : dist/DekiFootballStreet-3.1.zip
# Le zip contient un seul dossier DekiFootballStreet/ (EBOOT.PBP + docs) a decompresser
# directement dans PSP/GAME : on evite ainsi les dossiers imbriques que PPSSPP ne lance pas.
set -euo pipefail
cd "$(dirname "$0")/.."
VERSION=12.0
[ -f build/EBOOT.PBP ] || ./scripts/build.sh
rm -rf dist
G=dist/pkg/DekiFootballStreet
mkdir -p $G/docs
cp build/EBOOT.PBP $G/
cp README.md $G/LISEZMOI.md
cp docs/manuel.md docs/commandes.md docs/regles.md docs/installation.md docs/credits-licences.md $G/docs/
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
