# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# ScummVM for the Tanmatsu and Konsool badges.
#
# Upstream ScummVM is the submodule scummvm/, pinned to a release and never
# edited. Its own configure script decides what to build: this file runs it
# at CMake configure time, out of tree, for the badge's compiler and
# upstream's "null" backend, with only the engines in SCUMMVM_ENGINES. Then
# it asks upstream's make for the list of objects (print.mk) and compiles
# those sources itself, so that ESP-IDF's flags, linker fragments and wraps
# apply. The backend for the badge (the OSystem, graphics, sound, input,
# files) is in port/.
#
# To change the engines: -DSCUMMVM_ENGINES="sky;scumm" on the cmake command
# line, or SCUMMVM_ENGINES in the Makefile. The configure step runs again by
# itself when the list or the pinned commit changes.

set(S ${CMAKE_CURRENT_LIST_DIR}/scummvm)

set(port_srcs
    port/audio.c
    port/crashlog.c
    port/display.c
    port/sdlog.c
    port/usb_mouse.c
    port/tanmatsu_events.cpp
    port/tanmatsu_fs.cpp
    port/tanmatsu_graphics.cpp
    port/tanmatsu_mixer.cpp
    port/tanmatsu_mutex.cpp
    port/tanmatsu_system.cpp
)

set(requires badge-bsp badge_hid bootloader_support esp_driver_ppa esp_lcd esp_mm esp_pm esp_timer esp_app_format
    freertos pax-gfx)

if(CMAKE_BUILD_EARLY_EXPANSION)
    # The first pass only collects the requirements.
    idf_component_register(PRIV_REQUIRES ${requires})
    return()
endif()

# An app may be at most 50 AppFS pages (3200K): the launcher's AppFS
# bootloader maps no more (see partition_tables/16M.csv). With SCUMM the
# release build fits (49 pages), the debug build does not, so a debug build
# has Beneath a Steel Sky only unless asked for more.
if(SCUMMVM_RELEASE)
    set(engines_default "sky;scumm")
else()
    set(engines_default "sky")
endif()
set(SCUMMVM_ENGINES "${engines_default}" CACHE STRING "ScummVM engines to build in")
set(SCUMMVM_DISABLED_SUBENGINES "scumm-7-8;he" CACHE STRING "Sub-engines to leave out")

# Everything that the badge has no use for, or no room for. The fonts,
# scalers and video codecs are the big ones.
set(configure_flags
    --host=riscv32-esp-elf
    --backend=null
    --enable-release
    --disable-debug
    --disable-all-engines
    --disable-detection-full
    --disable-mt32emu --disable-seq-midi --disable-timidity --disable-lua
    --disable-highres --disable-scalers --disable-hq-scalers --disable-edge-scalers --disable-aspect
    --disable-translation --disable-taskbar --disable-cloud --disable-system-dialogs
    --disable-eventrecorder --disable-tts --disable-bink --disable-tinygl
    --disable-alsa --disable-ogg --disable-vorbis --disable-tremor --disable-mad --disable-fribidi
    --disable-flac --disable-zlib
    --disable-opengl-game --disable-opengl-game-classic --disable-opengl-game-shaders
    --disable-jpeg --disable-png --disable-gif --disable-theoradec --disable-vpx --disable-faad
    --disable-fluidsynth --disable-fluidlite --disable-sonivox --disable-freetype2 --disable-readline
    --disable-libunity --disable-gtk --disable-sndio --disable-sdlnet --disable-libcurl --disable-enet
    --disable-discord
    # One OPL emulator is enough: DOSBox's, upstream's default.
    --disable-nuked-opl
)
string(REPLACE ";" "," engines_csv "${SCUMMVM_ENGINES}")
list(APPEND configure_flags --enable-engine=${engines_csv})
if(SCUMMVM_DISABLED_SUBENGINES)
    string(REPLACE ";" "," subengines_csv "${SCUMMVM_DISABLED_SUBENGINES}")
    list(APPEND configure_flags --disable-engine=${subengines_csv})
endif()

# The configure result goes in the build folder; the submodule stays clean.
set(CFG ${CMAKE_BINARY_DIR}/scummvm-config)
file(MAKE_DIRECTORY ${CFG})
execute_process(COMMAND git -C ${S} rev-parse HEAD OUTPUT_VARIABLE scummvm_head OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
set(stamp_text "${scummvm_head} ${configure_flags}")
set(stamp_file ${CFG}/configure.stamp)
set(old_stamp "")
if(EXISTS ${stamp_file})
    file(READ ${stamp_file} old_stamp)
endif()
if(NOT old_stamp STREQUAL stamp_text OR NOT EXISTS ${CFG}/config.h)
    message(STATUS "ScummVM: configure for ${SCUMMVM_ENGINES}")
    get_filename_component(cxx_dir ${CMAKE_CXX_COMPILER} DIRECTORY)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env "PATH=${cxx_dir}:$ENV{PATH}"
            "CXXFLAGS=-march=rv32imafc_zicsr_zifencei -mabi=ilp32f"
            sh ${S}/configure ${configure_flags}
        WORKING_DIRECTORY ${CFG}
        OUTPUT_FILE ${CFG}/configure.log
        ERROR_FILE ${CFG}/configure.log
        RESULT_VARIABLE res)
    if(NOT res EQUAL 0)
        message(FATAL_ERROR "ScummVM's configure failed, see ${CFG}/configure.log")
    endif()
    # The POSIX parts of upstream's file layer (backends/module.mk asks for
    # POSIX), and nothing else of a POSIX system.
    file(APPEND ${CFG}/config.mk "POSIX = 1\n")
    file(WRITE ${stamp_file} "${stamp_text}")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${S}/configure ${CMAKE_CURRENT_LIST_DIR}/print.mk)

execute_process(COMMAND make -s -f Makefile -f ${CMAKE_CURRENT_LIST_DIR}/print.mk print-objs
    WORKING_DIRECTORY ${CFG} OUTPUT_VARIABLE objs_text RESULT_VARIABLE res OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT res EQUAL 0)
    message(FATAL_ERROR "Could not get ScummVM's object list")
endif()
execute_process(COMMAND make -s -f Makefile -f ${CMAKE_CURRENT_LIST_DIR}/print.mk print-defines
    WORKING_DIRECTORY ${CFG} OUTPUT_VARIABLE defines_text OUTPUT_STRIP_TRAILING_WHITESPACE)

# Upstream objects that the badge does not use: the null backend's own
# OSystem (port/ has the badge's), plugins, other file layers, the desktop
# taskbar and dialogs, and the POSIX save manager (the default one is used).
set(skip_regex "^(test|devtools|backends/platform/null|backends/plugins/posix|backends/fs/posix-drives|backends/fs/chroot|backends/taskbar|backends/dialogs|backends/saves/posix)/")

separate_arguments(objs UNIX_COMMAND "${objs_text}")
list(REMOVE_DUPLICATES objs)
set(upstream_srcs "")
foreach(obj ${objs})
    if(obj MATCHES "${skip_regex}")
        continue()
    endif()
    string(REGEX REPLACE "\\.o$" "" base ${obj})
    if(EXISTS ${S}/${base}.cpp)
        list(APPEND upstream_srcs ${S}/${base}.cpp)
    elseif(EXISTS ${S}/${base}.c)
        list(APPEND upstream_srcs ${S}/${base}.c)
    else()
        message(FATAL_ERROR "ScummVM: no source for ${obj}")
    endif()
endforeach()
list(LENGTH upstream_srcs n)
message(STATUS "ScummVM: ${n} upstream sources for ${SCUMMVM_ENGINES}")

idf_component_register(
    SRCS ${upstream_srcs} ${port_srcs}
    INCLUDE_DIRS port
    PRIV_REQUIRES ${requires}
    LDFRAGMENTS linker.lf
)

# Upstream's defines, without the two install paths (they hold shell
# variables, and the badge has no install prefix).
separate_arguments(defines UNIX_COMMAND "${defines_text}")
list(FILTER defines EXCLUDE REGEX "^-D(DATA_PATH|PLUGIN_DIRECTORY)=")

# What upstream's own Makefile gives every file: its config.h and the
# generated engine tables in the configure folder, then the source tree.
set(scummvm_opts
    -DHAVE_CONFIG_H
    ${defines}
    -DPOSIX
    -D_GNU_SOURCE
    -I${CFG}
    -I${S}
    -I${S}/engines
    -std=gnu++17
    # Upstream's own switches for small ports (configure sets them for the
    # Nintendo DS, GP2X and others): the builtin GUI theme without
    # anti-aliasing, and no --help text.
    -DDISABLE_FANCY_THEMES
    -DDISABLE_HELP_STRINGS
    -DDISABLE_MAME_OPL
)
if(SCUMMVM_RELEASE)
    # No text for warning() and debug() in a release: their strings take
    # room in AppFS. error() keeps its text.
    list(APPEND scummvm_opts -DDISABLE_TEXT_CONSOLE)
endif()
# Upstream code is not ours to fix: no warnings. -Os: the whole of ScummVM
# must fit in AppFS next to the other apps, and most of it runs seldom.
set_source_files_properties(${upstream_srcs} PROPERTIES COMPILE_OPTIONS "${scummvm_opts};-w;-Os")
# The backend sees upstream's headers the same way.
set(port_cpp_srcs ${port_srcs})
list(FILTER port_cpp_srcs INCLUDE REGEX "\\.cpp$")
set_source_files_properties(${port_cpp_srcs} PROPERTIES COMPILE_OPTIONS "${scummvm_opts};-O2;-Wno-reorder")

if(SCUMMVM_RELEASE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SCUMMVM_RELEASE)
endif()

# exit() goes back to the launcher (port/tanmatsu_system.cpp).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=exit")
# Keep a crash report for the next run (port/crashlog.c)
if(NOT SCUMMVM_RELEASE)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
endif()
