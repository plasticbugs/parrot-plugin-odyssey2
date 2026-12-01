# Odyssey 2: Plays Magnavox Odyssey 2 and Philips Videopac games on the ColecoVision.
#
#   cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
#   ninja -C build                     -> build/ODYSSEY2.CVP
#
# and copy the .CVP into the card's /PLUGINS folder (docs/getting-started.md).
# Made by tools/new-plugin.py.
cmake_minimum_required(VERSION 3.13)
include(cmake/parrotcart.cmake)
project(odyssey_2 C CXX ASM)
parrotcart_init()

# The same source makes the same file, whenever and wherever it's built (your
# Mac today, GitHub's release build tomorrow): __DATE__ and __TIME__ come from
# SOURCE_DATE_EPOCH, fixed here (2026-11-29).
set(BUILD_EPOCH 1795910400)
set(CMAKE_C_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})
set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})

add_executable(odyssey_2 src/main.c src/o2glue.c src/o2osk.c src/o2pic.c src/o2snd.c)
# lists that run back to back, so the sound's samples come at an even rate;
# the console's controller 2 is read too (cvf_input2), for player 2
parrotcart_frames(odyssey_2 CONTROLLER2 BACK_TO_BACK)

# the kit's arcade library: the bitmap screen, the DAC, the BIOS's loader,
# and lib/scalen for the picture's lines
target_sources(odyssey_2 PRIVATE
    ${PARROTCART_DIR}/lib/arcade/arclist.c ${PARROTCART_DIR}/lib/arcade/arcdac.c
    ${PARROTCART_DIR}/lib/arcade/arcscreen.c ${PARROTCART_DIR}/lib/arcade/arcroms.c
    ${PARROTCART_SDK}/sdk/swzip.c ${PARROTCART_DIR}/lib/scalen/scalen.c)

# O2EM's core (vendor/o2em/VENDORED.md), as pico-pacPlus builds it: its
# own files at -O3 with their warnings off, its platform header o2em_cart.h
file(GLOB O2EM_SOURCES ${CMAKE_CURRENT_LIST_DIR}/vendor/o2em/*.c)
target_sources(odyssey_2 PRIVATE ${O2EM_SOURCES})
set_source_files_properties(${O2EM_SOURCES} PROPERTIES COMPILE_OPTIONS "-w;-O3;-fno-data-sections")
target_include_directories(odyssey_2 PRIVATE vendor/o2em src)
target_compile_definitions(odyssey_2 PRIVATE __O2EM_PICO__ PICO_RP2350=1)

# The features (docs/features.md). Each one links its code, sets up the
# USB port with only what it needs, and puts its flag in the .CVP's USES:
#   PADS KEYBOARD MOUSE MIDI_IN   the USB port as a host, through a powered hub
#   MIDI_OUT                      the USB port as a MIDI device, on a computer
#   PSRAM                         the 8 MB PSRAM
#   CARD                          the card: files and saves (a plugin with
#                                 OPENS needs it to read its file)
# To add one later, add its word here and its code to src/main.c.
cvcart_features(odyssey_2 PADS KEYBOARD CARD)

# The USB host (core 0 only) built for size: at the plugin's -O3 it no longer
# fits the RAM the Odyssey 2's buffers leave. The pads' 1 ms polling doesn't need
# the speed.
file(GLOB_RECURSE O2_USB_SOURCES ${PARROTCART_SDK}/sdk/tinyusb/src/*.c)
set_source_files_properties(${O2_USB_SOURCES} ${PARROTCART_SDK}/sdk/cvpad.c ${PARROTCART_SDK}/sdk/hidpad.c
                            ${PARROTCART_SDK}/sdk/swpro.c ${PARROTCART_SDK}/sdk/xinput.c
                            PROPERTIES COMPILE_OPTIONS "-Os")

# The plugin (docs/plugin-rules.md): the ID is yours for good; the version
# is the release's tag without its v.
cvcart_plugin(odyssey_2 ID parrotcart.odyssey2 NAME "Odyssey 2" VERSION 0.1.2 BY "Parrot Cart"
              ICON src/icon.txt README README.md FILE ODYSSEY2.CVP
              HOME /ODYSSEY2 OPENS .bin FILE_ICON src/file_icon.txt)
