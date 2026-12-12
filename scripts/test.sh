#!/usr/bin/env bash
# Compile et lance les tests sur PC (gcc ou clang, sans PSPSDK).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build-tests
CC=${CC:-cc}
CFLAGS="-std=c99 -O2 -Wall -Wextra -Werror"
# detection des erreurs memoire et comportements indefinis quand le compilateur le permet
SAN="-g -fsanitize=address,undefined -fno-omit-frame-pointer"
if ! echo 'int main(void){return 0;}' | $CC $SAN -x c - -o build-tests/san_check 2>/dev/null; then SAN=""; fi

$CC $CFLAGS $SAN -o build-tests/sim_test -Isrc tests/sim_test.c src/match.c src/match_setpiece.c src/match_keeper.c src/data.c -lm
$CC $CFLAGS $SAN -o build-tests/career_test tests/career_test.c src/career.c src/career_market.c src/career_story.c src/career_manager.c src/data.c -lm
$CC $CFLAGS $SAN -o build-tests/unit_test -Isrc tests/unit_test.c src/savefmt.c src/career.c src/career_market.c src/career_story.c src/career_manager.c src/match.c src/match_setpiece.c src/match_keeper.c src/data.c src/synth.c -lm
$CC $CFLAGS $SAN -Isrc -o build-tests/ui_smoke_test tests/ui_smoke_test.c src/ui.c src/ui_home.c src/ui_career.c src/ui_career_team.c src/ui_career_player.c src/ui_tv.c src/ui_modes.c src/modes.c src/coop.c src/net.c src/net_loop.c src/ui_editor.c src/font.c src/font_data.c src/kit.c \
    src/lang_fr.c src/match.c src/match_setpiece.c src/match_keeper.c src/career.c src/career_market.c src/career_story.c src/career_manager.c src/data.c src/savefmt.c src/synth.c -lm
$CC $CFLAGS $SAN -Isrc -o build-tests/net_test tests/net_test.c src/coop.c src/modes.c src/net.c src/net_loop.c src/match.c src/match_setpiece.c src/match_keeper.c src/data.c -lm
$CC $CFLAGS $SAN -Isrc -o build-tests/anim_test tests/anim_test.c src/anim.c src/mesh.c src/player_assets.c -lm
$CC $CFLAGS -Isrc -o build-tests/preview tools/preview.c src/anim.c src/mesh.c src/kit.c src/font.c src/font_data.c -lm
$CC $CFLAGS -Isrc -o build-tests/gameplay_stats tools/gameplay_stats.c src/match.c src/match_setpiece.c src/match_keeper.c src/data.c -lm

echo "== Logique de match"; ./build-tests/sim_test
echo "== Carrieres"; ./build-tests/career_test
echo "== Sauvegarde et son"; ./build-tests/unit_test
echo "== Interface (parcours de tous les ecrans)"; ./build-tests/ui_smoke_test
echo "== Multijoueur et modes (manette partagee, lockstep ad hoc, tournoi, defis)"; ./build-tests/net_test
echo "== Squelette et maillages des joueurs"; ./build-tests/anim_test
