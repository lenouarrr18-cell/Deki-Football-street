cmake_minimum_required(VERSION 3.10)

project(DekiFootballStreet C)

if(NOT PSP)
    message(FATAL_ERROR "Ce projet se compile avec psp-cmake (PSPDEV). Voir docs/phase0-compilation.md")
endif()

add_executable(${PROJECT_NAME}
    src/main.c
    src/input.c
    src/match.c
    src/render.c
    src/ui.c
    src/synth.c
    src/audio.c
    src/savefmt.c
    src/save.c
)

target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -O2 -G0)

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
    m
)

create_pbp_file(
    TARGET ${PROJECT_NAME}
    TITLE "DEKI FOOTBALL STREET"
    VERSION 00.03
)
