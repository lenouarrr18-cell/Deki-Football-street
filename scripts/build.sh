#!/usr/bin/env bash
# Compile l'EBOOT.PBP. Necessite PSPDEV (voir scripts/install-pspdev.sh).
set -euo pipefail
cd "$(dirname "$0")/.."
export PSPDEV="${PSPDEV:-/opt/pspdev}"
export PATH="$PSPDEV/bin:$PATH"
psp-cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc 2>/dev/null || echo 2)"
echo
echo "EBOOT genere : $(pwd)/build/EBOOT.PBP"
