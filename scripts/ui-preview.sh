#!/usr/bin/env bash
# Captures des ecrans de l'interface sur PC (vrai code de l'interface, rendu logiciel).
# Usage : ./scripts/ui-preview.sh [dossier]   (par defaut build-tests/captures, images PNG si PIL est installe)
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${1:-build-tests/captures}
mkdir -p build-tests "$OUT"
cc -std=c99 -O2 -Wall -Wextra -Isrc -o build-tests/ui_preview tools/ui_preview.c src/ui.c src/ui_home.c \
    src/ui_career.c src/ui_career_team.c src/ui_career_player.c src/ui_tv.c src/ui_modes.c src/modes.c src/coop.c src/net.c src/net_loop.c src/ui_editor.c src/lang_fr.c src/match.c src/match_setpiece.c src/match_keeper.c src/career.c src/career_market.c src/career_story.c src/career_manager.c src/data.c src/savefmt.c src/synth.c \
    src/anim.c src/mesh.c src/font.c src/font_data.c src/kit.c -lm
./build-tests/ui_preview "$OUT" >/dev/null
python3 - "$OUT" <<'PY' || true
import glob, sys
from PIL import Image
for f in glob.glob(sys.argv[1] + "/*.ppm"):
    Image.open(f).resize((960, 544), Image.LANCZOS).save(f[:-4] + ".png")
PY
ls "$OUT"
