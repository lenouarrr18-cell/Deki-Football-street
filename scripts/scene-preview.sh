#!/usr/bin/env bash
# Captures du vrai moteur de rendu 3D sur PC (libgu emulee en logiciel, voir tools/gushim).
# Usage : ./scripts/scene-preview.sh [dossier] [balles]   (par defaut build-tests/scenes, PNG si PIL est installe ;
#         balles = seulement les balles arretees et les tirs au but ; tele = presentation tele ; quatre = nouveautes 4.0 ; vite = apercu rapide)
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${1:-build-tests/scenes}
mkdir -p build-tests "$OUT"
cc -std=c99 -O2 -Wall -Wextra -Wno-unused-parameter -Isrc -Itools/gushim -o build-tests/scene_preview \
    tools/scene_preview.c tools/gushim/gushim.c src/render.c src/ui.c src/ui_home.c src/ui_career.c src/ui_career_team.c src/ui_career_player.c src/ui_tv.c src/ui_modes.c src/modes.c src/coop.c src/net.c src/net_loop.c src/ui_editor.c \
    src/lang_fr.c src/match.c src/match_setpiece.c src/match_keeper.c src/career.c src/career_market.c src/career_story.c src/career_manager.c src/data.c src/savefmt.c src/synth.c src/anim.c src/mesh.c src/skin.c src/player_assets.c \
    src/font.c src/font_data.c src/kit.c src/scenery.c -lm
./build-tests/scene_preview "$OUT" ${2:-} >/dev/null 2>build-tests/scene_preview.log || { cat build-tests/scene_preview.log; exit 1; }
cat build-tests/scene_preview.log
python3 - "$OUT" <<'PY' || true
import glob, sys
from PIL import Image
for f in glob.glob(sys.argv[1] + "/*.ppm"):
    Image.open(f).resize((960, 544), Image.LANCZOS).save(f[:-4] + ".png")
PY
ls "$OUT"/*.png 2>/dev/null || ls "$OUT"
