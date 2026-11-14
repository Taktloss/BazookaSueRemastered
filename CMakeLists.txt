cmake_minimum_required(VERSION 3.25)
project(BazookaSueRemastered LANGUAGES CXX ASM_NASM)

# Der Port besteht aus zwei Teilen:
#  1. dem Rekompilat von DEMO.EXE (SR, Backend x64). Es entsteht beim Build aus der EXE des Nutzers
#     (BS_DEMO_EXE) und kommt nie ins Repo.
#  2. der Laufzeitschicht in src/ (eigener Code, C++20 + SDL3).
#
# Das Rekompilat adressiert Code und Daten mit 32-Bit-Zeigern. Das Programm muss deshalb ohne PIE
# unterhalb von 4 GiB gelinkt werden.

set(BS_DEMO_EXE "" CACHE FILEPATH "Pfad zur DEMO.EXE aus dem eigenen Original")
if(NOT BS_DEMO_EXE OR NOT EXISTS "${BS_DEMO_EXE}")
    message(FATAL_ERROR "BS_DEMO_EXE muss auf die DEMO.EXE des Originals zeigen: "
                        "cmake -B build -DBS_DEMO_EXE=/pfad/zu/DEMO.EXE")
endif()

if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    message(FATAL_ERROR "Das x64-Rekompilat braucht eine x86-64-Plattform.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE OFF)
if(WIN32)
    set(CMAKE_ASM_NASM_OBJECT_FORMAT win64)
else()
    set(CMAKE_ASM_NASM_OBJECT_FORMAT elf64)
endif()

find_package(SDL3 REQUIRED CONFIG)

# --- 1. Rekompilat --------------------------------------------------------------------------------
set(BS_SR_SUPPORT "${CMAKE_SOURCE_DIR}/external/SR/SR/x64-support")
set(BS_RECOMP_OBJ "${CMAKE_BINARY_DIR}/recomp/DEMO.o")
file(GLOB BS_RECOMP_INPUTS CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/recomp/*.sh" "${CMAKE_SOURCE_DIR}/recomp/*.py"
    "${CMAKE_SOURCE_DIR}/recomp/SR.cfg" "${CMAKE_SOURCE_DIR}/recomp/x64/*")
add_custom_command(
    OUTPUT "${BS_RECOMP_OBJ}"
    COMMAND ${CMAKE_COMMAND} -E env "BS_BUILD_DIR=${CMAKE_BINARY_DIR}"
            "BS_NASM_FORMAT=${CMAKE_ASM_NASM_OBJECT_FORMAT}"
            sh "${CMAKE_SOURCE_DIR}/recomp/build-x64.sh" "${BS_DEMO_EXE}"
    DEPENDS ${BS_RECOMP_INPUTS} "${BS_DEMO_EXE}"
    COMMENT "Rekompiliere DEMO.EXE mit SR"
    VERBATIM)
add_custom_target(recomp DEPENDS "${BS_RECOMP_OBJ}")
set_source_files_properties("${BS_RECOMP_OBJ}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)

# --- 2. Laufzeitschicht ---------------------------------------------------------------------------
add_executable(bazookasue
    src/main.cpp
    src/runtime/bridge.asm
    src/runtime/int_stubs.asm
    src/runtime/memory.cpp
    src/runtime/interrupts.cpp
    src/runtime/game_state.cpp
    src/runtime/realmode.cpp
    src/runtime/timer.cpp
    src/audio/glue.asm
    src/audio/glue.cpp
    src/audio/mixer.cpp
    src/audio/music.cpp
    src/audio/opl.cpp
    src/audio/opl_driver.cpp
    src/audio/smf.cpp
    src/audio/wav.cpp
    src/cdaudio/mscdex.cpp
    src/cdaudio/player.cpp
    src/dos/install.cpp
    src/dos/int21.cpp
    src/dos/dpmi.cpp
    src/dos/vfs.cpp
    src/gfx/vga.cpp
    src/gfx/vesa.cpp
    src/gfx/display.cpp
    src/gfx/hotspots.cpp
    src/gfx/settings.cpp
    src/runtime/quicksave.cpp
    src/game/subtitles.cpp
    src/game/start_room.cpp
    src/gfx/flc.cpp
    src/ersatz/dispatch.cpp
    src/ersatz/functions.cpp
    src/ersatz/flc.cpp
    src/ersatz/text.cpp
    src/ersatz/palette.cpp
    src/ersatz/screen.cpp
    src/ersatz/script.cpp
    src/ersatz/sprites.cpp
    src/ersatz/selftest.cpp
    src/launcher/archive.cpp
    src/launcher/archive_view.cpp
    src/ui/overlay.cpp
    src/ui/style.cpp
    src/input/keyboard.cpp
    src/input/mouse.cpp
    src/input/script.cpp
    src/platform/ports.cpp
    src/platform/pit.cpp
    src/platform/log.cpp
    src/platform/vmem.cpp
    src/launcher/iso9660.cpp
    src/launcher/launcher.cpp
    src/launcher/setup.cpp
    # Allgemeine Brücken von SR (MIT, unverändert aus dem Submodul): int n und in/out.
    "${BS_SR_SUPPORT}/asm_int.asm"
    "${BS_SR_SUPPORT}/asm_inout.asm"
    "${BS_RECOMP_OBJ}")
add_dependencies(bazookasue recomp)

# OPL3-Emulation für die Musik (docs/decisions.md 10): ymfm, BSD-3, Submodul external/ymfm.
add_library(ymfm STATIC
    external/ymfm/src/ymfm_opl.cpp
    external/ymfm/src/ymfm_adpcm.cpp
    external/ymfm/src/ymfm_pcm.cpp
    external/ymfm/src/ymfm_misc.cpp)
target_include_directories(ymfm SYSTEM PUBLIC external/ymfm/src)
target_compile_options(ymfm PRIVATE -w)  # Fremdcode, unverändert
set_target_properties(ymfm PROPERTIES POSITION_INDEPENDENT_CODE OFF)
target_link_libraries(bazookasue PRIVATE ymfm)

# Startmenü (docs/decisions.md 14): Dear ImGui, MIT, Submodul external/imgui (v1.93.0).
# xBRZ 1.9 (GPL-3.0, external/xbrz/HERKUNFT.md): Bildfilter
add_library(xbrz STATIC external/xbrz/xbrz.cpp)
target_include_directories(xbrz SYSTEM PUBLIC external/xbrz)
target_compile_options(xbrz PRIVATE -w -O2)

add_library(imgui STATIC
    external/imgui/imgui.cpp
    external/imgui/imgui_draw.cpp
    external/imgui/imgui_tables.cpp
    external/imgui/imgui_widgets.cpp
    external/imgui/backends/imgui_impl_sdl3.cpp
    external/imgui/backends/imgui_impl_sdlrenderer3.cpp)
target_include_directories(imgui SYSTEM PUBLIC external/imgui external/imgui/backends)
target_compile_options(imgui PRIVATE -w)  # Fremdcode, unverändert
target_link_libraries(imgui PUBLIC SDL3::SDL3)
target_link_libraries(bazookasue PRIVATE imgui)
target_link_libraries(bazookasue PRIVATE xbrz)
# Größe der DEMO.EXE, aus der gebaut wurde: Das Startmenü prüft damit die gewählten Spieldaten.
file(SIZE "${BS_DEMO_EXE}" BS_DEMO_EXE_SIZE)
target_compile_definitions(bazookasue PRIVATE BS_DEMO_EXE_SIZE=${BS_DEMO_EXE_SIZE})

target_include_directories(bazookasue PRIVATE src)
set_property(TARGET bazookasue APPEND PROPERTY INCLUDE_DIRECTORIES "${BS_SR_SUPPORT}")
target_compile_options(bazookasue PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -fno-pie>)
if(WIN32)
    # printf-Familie nach C99 (%zu, %lld) statt der msvcrt-Variante
    target_compile_definitions(bazookasue PRIVATE __USE_MINGW_ANSI_STDIO=1)
    # Programmabbild fest bei 0x10000, ohne ASLR: das Rekompilat nutzt absolute 32-Bit-Adressen, und
    # der Abschnitt .dosmem belegt den Bereich unter 1 MiB (DOS-Speicher, VGA-Fenster), bevor das
    # System dort Stack und Heaps ablegt (platform/vmem.cpp). Der Code folgt dahinter.
    # Statisch gegen die GCC-Laufzeit, damit die EXE ohne MinGW-DLLs läuft (SDL3.dll liegt daneben).
    target_link_options(bazookasue PRIVATE
        -Wl,--image-base,0x10000 -Wl,--section-start=.dosmem=0x11000
        -Wl,--section-start=.text=0x111000
        -Wl,--disable-dynamicbase -Wl,--disable-high-entropy-va
        -static-libgcc -static-libstdc++ -Wl,-Bstatic,--whole-archive -lwinpthread
        -Wl,--no-whole-archive,-Bdynamic)
else()
    # cseg01 ist beschreibbar (recomp/build-x64.sh), das ergibt ein RWX-Segment.
    target_link_options(bazookasue PRIVATE -no-pie -Wl,--no-warn-rwx-segments)
endif()
target_link_libraries(bazookasue PRIVATE SDL3::SDL3)
