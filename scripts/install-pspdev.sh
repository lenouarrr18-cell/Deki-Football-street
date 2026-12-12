#!/usr/bin/env bash
# Installe la chaine PSPDEV precompilee (Linux x86_64) depuis les releases officielles pspdev.
# Usage : sudo ./scripts/install-pspdev.sh [dossier]   (defaut : /opt)
set -euo pipefail
DEST="${1:-/opt}"
URL="https://github.com/pspdev/pspdev/releases/latest/download/pspdev-ubuntu-latest-x86_64.tar.gz"
mkdir -p "$DEST"
echo "Telechargement de PSPDEV vers $DEST/pspdev ..."
curl -fSL "$URL" | tar xz -C "$DEST"
"$DEST/pspdev/bin/psp-gcc" --version | head -1
echo "Ajoutez a votre shell : export PSPDEV=$DEST/pspdev; export PATH=\$PSPDEV/bin:\$PATH"
