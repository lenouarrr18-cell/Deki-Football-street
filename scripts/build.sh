#!/usr/bin/env bash
# Compile l'EBOOT.PBP. Necessite PSPDEV (voir scripts/install-pspdev.sh).
set -euo pipefail
cd "$(dirname "$0")/.."
export PSPDEV="${PSPDEV:-/opt/pspdev}"
export PATH="$PSPDEV/bin:$PATH"
# WERROR=1 : les avertissements deviennent des erreurs (integration continue)
psp-cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DDEKI_WERROR="${WERROR:-0}"
cmake --build build -j"$(nproc 2>/dev/null || echo 2)"
echo
echo "EBOOT genere : $(pwd)/build/EBOOT.PBP"
