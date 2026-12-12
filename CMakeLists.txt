cmake_minimum_required(VERSION 3.10)

project(DekiFootballStreet C)

if(NOT PSP)
    message(FATAL_ERROR "Ce projet se compile avec psp-cmake (PSPDEV). Voir docs/phase0-compilation.md")
endif()

add_executable(${PROJECT_NAME}
    src/main.c
    src/input.c
    src/match.c src/match_setpiece.c src/match_keeper.c
    src/render.c
    src/ui.c
    src/synth.c
    src/audio.c
    src/savefmt.c
    src/save.c
    src/data.c
    src/career.c src/career_market.c src/career_story.c src/career_manager.c
    src/anim.c
    src/mesh.c
    src/skin.c
    src/player_assets.c
    src/lang_fr.c
    src/ui_career.c
    src/ui_career_team.c
    src/ui_career_player.c
    src/ui_tv.c
    src/ui_modes.c
    src/modes.c
    src/coop.c
    src/net.c
    src/net_psp.c
    src/ui_editor.c
    src/ui_home.c
    src/font.c
    src/font_data.c
    src/kit.c
    src/scenery.c
)

target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -O2 -G0)
option(DEKI_WERROR "Avertissements traites comme des erreurs" OFF)
if(DEKI_WERROR)
    target_compile_options(${PROJECT_NAME} PRIVATE -Werror)
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE
    pspgum
    pspgu
    pspdebug
    pspdisplay
    pspge
    pspctrl
    pspaudiolib
    pspaudio
    psprtc
    pspnet_adhocctl
    pspnet_adhoc
    pspnet
    psputility
    m
)

create_pbp_file(
    TARGET ${PROJECT_NAME}
    TITLE "DEKI FOOTBALL STREET"
    ICON_PATH ${CMAKE_SOURCE_DIR}/assets/ICON0.PNG
    BACKGROUND_PATH ${CMAKE_SOURCE_DIR}/assets/PIC1.PNG
    VERSION 12.00
)
