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
#
# With SCUMMVM_PLUGINS (the default), every engine is a plugin: a file
# <engine>.plg next to the app on the SD card, loaded into PSRAM when a game
# starts. The app itself then holds only ScummVM's core, the detection of
# every engine and the backend, and stays below the 50-page AppFS limit
# however many engines there are. The plugins are linked in the main
# project's CMakeLists.txt, after the app, because a plugin is linked
# against the app's own addresses (see plugin/plugin.ld).

set(S ${CMAKE_CURRENT_LIST_DIR}/scummvm)

set(port_srcs
    port/audio.c
    port/autorun.cpp
    port/crashlog.c
    port/dircache.c
    port/display.c
    port/fastread.c
    port/panel_refresh.c
    port/profiler.c
    port/sdlog.c
    port/usb_mouse.c
    port/tanmatsu_addgames.cpp
    port/tanmatsu_events.cpp
    port/tanmatsu_fs.cpp
    port/tanmatsu_graphics.cpp
    port/tanmatsu_mixer.cpp
    port/tanmatsu_mutex.cpp
    port/tanmatsu_plugins.cpp
    port/tanmatsu_system.cpp
    port/two_cores.cpp
)

set(requires badge-bsp badge_hid bootloader_support esp_driver_gptimer esp_driver_ppa esp_hw_support esp_lcd esp_mm esp_pm esp_timer
    esp_app_format espressif__freetype freertos hal pax-gfx)

if(CMAKE_BUILD_EARLY_EXPANSION)
    # The first pass only collects the requirements.
    idf_component_register(PRIV_REQUIRES ${requires})
    return()
endif()

# An app may be at most 50 AppFS pages (3200K): the launcher's AppFS
# bootloader maps no more (see partition_tables/16M.csv). With SCUMM the
# release build fits (49 pages), the debug build does not, so a debug build
# has Beneath a Steel Sky only unless asked for more.
option(SCUMMVM_PLUGINS "Build the engines as plugins for the SD card" ON)
if(SCUMMVM_PLUGINS)
    set(engines_default "sky;scumm;scumm-7-8;he;agi;sci;sci32;agos;cge;cge2;draci;drascula;dreamweb;got;griffon;hugo;lure;made;parallaction;queen;teenagent;tinsel;zvision;kyra;lol;eob;ultima;ultima4;ultima6;ultima8;awe;saga;ihnm;twine;toon;neverhood")
elseif(SCUMMVM_RELEASE)
    set(engines_default "sky;scumm")
else()
    set(engines_default "sky")
endif()
set(SCUMMVM_ENGINES "${engines_default}" CACHE STRING "ScummVM engines to build in")
set(SCUMMVM_DISABLED_SUBENGINES "scumm-7-8;he" CACHE STRING "Sub-engines to leave out")
# A sub-engine that is asked for in SCUMMVM_ENGINES is not left out.
set(disabled_subengines ${SCUMMVM_DISABLED_SUBENGINES})
if(disabled_subengines)
    list(REMOVE_ITEM disabled_subengines ${SCUMMVM_ENGINES})
endif()

# Everything that the badge has no use for, or no room for. The fonts,
# scalers and video codecs are the big ones.
set(configure_flags
    --host=riscv32-esp-elf
    --backend=null
    --enable-release
    --disable-debug
    --disable-all-engines
    --disable-detection-full
    --disable-mt32emu --disable-seq-midi --disable-timidity
    --disable-scalers --disable-hq-scalers --disable-edge-scalers --disable-aspect
    --disable-translation --disable-taskbar --disable-cloud --disable-system-dialogs
    --disable-eventrecorder --disable-tts --disable-tinygl
    --disable-alsa --disable-ogg --disable-vorbis --disable-tremor --disable-mad --disable-fribidi
    --disable-flac --disable-zlib
    --disable-opengl-game --disable-opengl-game-classic --disable-opengl-game-shaders
    --disable-jpeg --disable-png --disable-gif --disable-theoradec --disable-vpx --disable-faad
    --disable-fluidsynth --disable-fluidlite --disable-sonivox --disable-readline
    --disable-libunity --disable-gtk --disable-sndio --disable-sdlnet --disable-libcurl --disable-enet
    --disable-discord
    # One OPL emulator is enough: DOSBox's, upstream's default.
    --disable-nuked-opl
)
# High resolution and Bink video: the Humongous games (the "he" sub-engine)
# and SCI32 need them. They cost the app about 60 KB.
option(SCUMMVM_HIGHRES "Build ScummVM with its high resolution support and Bink" ON)
if(NOT SCUMMVM_HIGHRES)
    list(APPEND configure_flags --disable-highres --disable-bink)
endif()
# FreeType, from the espressif/freetype component: Z-Vision (Zork Nemesis,
# Zork Grand Inquisitor) needs it for its text, and Ultima VIII's engine for
# its message boxes (without it their font is NULL). configure only has to
# find a freetype-config; the component gives the headers and the library.
# FreeType and ScummVM's TrueType code go in the plugins that use them, not
# in the app: the app has no room for them (see below, freetype_plugins).
set(freetype_plugins zvision glk ultima)
set(scummvm_freetype OFF)
foreach(name ${freetype_plugins})
    if(name IN_LIST SCUMMVM_ENGINES)
        set(scummvm_freetype ON)
    endif()
endforeach()
if(scummvm_freetype)
    set(ft_prefix ${CMAKE_BINARY_DIR}/scummvm-freetype)
    file(WRITE ${ft_prefix}/bin/freetype-config "#!/bin/sh\n# For ScummVM's configure: the flags come from the ESP-IDF component.\n")
    file(CHMOD ${ft_prefix}/bin/freetype-config PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ
        GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    list(APPEND configure_flags --enable-freetype2 --with-freetype2-prefix=${ft_prefix})
else()
    list(APPEND configure_flags --disable-freetype2)
endif()
# Lua, from ScummVM's own tree (common/lua): Ultima VI's engine (The Savage
# Empire, Martian Dreams) runs its scripts with it. It goes in the plugins
# that use it, not in the app (see below, lua_plugins).
set(lua_plugins ultima)
if(SCUMMVM_PLUGINS AND "ultima6" IN_LIST SCUMMVM_ENGINES)
    set(scummvm_lua ON)
    list(APPEND configure_flags --enable-lua)
else()
    set(scummvm_lua OFF)
    list(APPEND configure_flags --disable-lua)
endif()
# Indeo 3 (82 KB of tables and code) is there for the VMD films of SCI32
# only: it and the VMD decoder go in the SCI plugin, not in the app (see
# below, indeo3_plugins).
set(indeo3_plugins sci)
if(SCUMMVM_PLUGINS AND "sci32" IN_LIST SCUMMVM_ENGINES)
    set(scummvm_indeo3 ON)
else()
    set(scummvm_indeo3 OFF)
endif()
string(REPLACE ";" "," engines_csv "${SCUMMVM_ENGINES}")
list(APPEND configure_flags --enable-engine=${engines_csv})
if(disabled_subengines)
    string(REPLACE ";" "," subengines_csv "${disabled_subengines}")
    list(APPEND configure_flags --disable-engine=${subengines_csv})
endif()

# The configure result goes in the build folder; the submodule stays clean.
set(CFG ${CMAKE_BINARY_DIR}/scummvm-config)
file(MAKE_DIRECTORY ${CFG})
execute_process(COMMAND git -C ${S} rev-parse HEAD OUTPUT_VARIABLE scummvm_head OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
set(stamp_text "${scummvm_head} ${configure_flags} plugins=${SCUMMVM_PLUGINS} indeo3=${scummvm_indeo3}")
set(stamp_file ${CFG}/configure.stamp)
set(old_stamp "")
if(EXISTS ${stamp_file})
    file(READ ${stamp_file} old_stamp)
endif()
if(NOT old_stamp STREQUAL stamp_text OR NOT EXISTS ${CFG}/config.h)
    message(STATUS "ScummVM: configure for ${SCUMMVM_ENGINES}")
    get_filename_component(cxx_dir ${CMAKE_CXX_COMPILER} DIRECTORY)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env "PATH=${cxx_dir}:$ENV{PATH}" "PKG_CONFIG_LIBDIR=${CFG}/no-pkgconfig"
            "PKG_CONFIG_PATH="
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
    if(SCUMMVM_PLUGINS)
        # Upstream's configure builds plugins only for the hosts it knows.
        # Make every engine a plugin by hand, the way configure would: in
        # config.mk for the build rules, in config.h for the plugin code.
        # One engine at a time is in memory (UNCACHED_PLUGINS): the plugin
        # area of port/tanmatsu_plugins.cpp has room for one.
        file(READ ${CFG}/config.mk mk)
        string(REGEX REPLACE "(ENABLE_[A-Z0-9_]+) = STATIC_PLUGIN" "\\1 = DYNAMIC_PLUGIN" mk "${mk}")
        file(WRITE ${CFG}/config.mk "${mk}")
        file(READ ${CFG}/config.h h)
        string(REPLACE "#undef DYNAMIC_MODULES"
            "#define DYNAMIC_MODULES\n#define UNCACHED_PLUGINS\n#define PLUGIN_SUFFIX \".plg\"" h "${h}")
        file(WRITE ${CFG}/config.h "${h}")
    endif()
    if(scummvm_freetype)
        # Only the plugins that use FreeType see USE_FREETYPE2 (their own
        # compile definition): the app's copies of graphics/fonts/ttf.cpp and
        # freetype.cpp then compile to nothing.
        file(READ ${CFG}/config.h h)
        string(REPLACE "#define USE_FREETYPE2\n" "/* USE_FREETYPE2: only in the plugins that use it */\n" h "${h}")
        file(WRITE ${CFG}/config.h "${h}")
    endif()
    if(scummvm_lua)
        # The engine needs USE_LUA to be configured in, but the app does not
        # compile Lua: its objects go in the plugin.
        file(READ ${CFG}/config.mk mk)
        string(REGEX REPLACE "(^|\n)USE_LUA *= *1" "\\1# USE_LUA: only in the plugins that use it" mk "${mk}")
        file(WRITE ${CFG}/config.mk "${mk}")
    endif()
    if(scummvm_indeo3)
        file(READ ${CFG}/config.mk mk)
        string(REGEX REPLACE "(^|\n)USE_INDEO3 *= *1" "\\1# USE_INDEO3: only in the plugins that use it" mk "${mk}")
        file(WRITE ${CFG}/config.mk "${mk}")
        file(READ ${CFG}/config.h h)
        string(REGEX REPLACE "#define USE_INDEO3[^\n]*\n" "/* USE_INDEO3: only in the plugins that use it */\n" h "${h}")
        file(WRITE ${CFG}/config.h "${h}")
    endif()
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

# The search for games at start skips a game when a target with its usual
# name exists, even for another folder. The build compiles a copy of
# base/commandLine.cpp that asks port/tanmatsu_addgames.cpp instead: same
# game id and same folder. The submodule itself stays unchanged.
set(cmdline_src ${S}/base/commandLine.cpp)
set(cmdline_copy ${CMAKE_CURRENT_BINARY_DIR}/patched/base/commandLine.cpp)
file(READ ${cmdline_src} cmdline)
set(cmdline_old "} else if (ConfMan.hasGameDomain(v.preferredTarget)) {")
string(FIND "${cmdline}" "${cmdline_old}" at)
if(at EQUAL -1)
    message(FATAL_ERROR "ScummVM: base/commandLine.cpp has no '${cmdline_old}' any more: see port/tanmatsu_addgames.cpp")
endif()
string(REPLACE "${cmdline_old}"
    "} else if (ConfMan.hasGameDomain(v.preferredTarget) && tanmatsu_game_is_added(v)) {" cmdline "${cmdline}")
string(REPLACE "#include \"base/commandLine.h\"\n"
    "#include \"base/commandLine.h\"\n\nbool tanmatsu_game_is_added(const DetectedGame &game);\n" cmdline "${cmdline}")
file(WRITE ${cmdline_copy}.new "${cmdline}")
configure_file(${cmdline_copy}.new ${cmdline_copy} COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${cmdline_src})
list(TRANSFORM upstream_srcs REPLACE "^${cmdline_src}$" "${cmdline_copy}")
if(NOT cmdline_copy IN_LIST upstream_srcs)
    message(FATAL_ERROR "ScummVM: base/commandLine.cpp is not in the build any more")
endif()

# The engine of a game is a file here, and a player can have none, or one of
# another version of the app: say so in ScummVM's message.
set(error_src ${S}/common/error.cpp)
set(error_copy ${CMAKE_CURRENT_BINARY_DIR}/patched/common/error.cpp)
set(error_old "Could not find suitable engine plugin")
file(READ ${error_src} error_text)
string(FIND "${error_text}" "${error_old}" at)
if(at EQUAL -1)
    message(FATAL_ERROR "ScummVM: common/error.cpp has no '${error_old}' any more")
endif()
string(REPLACE "${error_old}" "The engine file (.plg) of this game is missing, or it belongs to another version of the app"
    error_text "${error_text}")
file(WRITE ${error_copy}.new "${error_text}")
configure_file(${error_copy}.new ${error_copy} COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${error_src})
list(TRANSFORM upstream_srcs REPLACE "^${error_src}$" "${error_copy}")
if(NOT error_copy IN_LIST upstream_srcs)
    message(FATAL_ERROR "ScummVM: common/error.cpp is not in the build any more")
endif()

# Small changes to engine sources, in copies: the submodule stays unchanged.
# A change whose text is gone upstream stops the build.
set(plugin_patched "")
macro(patch_plugin_source rel old new)
    set(copy ${CMAKE_CURRENT_BINARY_DIR}/patched/${rel})
    # A second change to a file goes on from the first.
    if("${rel}" IN_LIST plugin_patched)
        file(READ ${copy}.new text)
    else()
        file(READ ${S}/${rel} text)
    endif()
    string(FIND "${text}" "${old}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "ScummVM: ${rel} has no '${old}' any more: see components/scummvm/CMakeLists.txt")
    endif()
    string(REPLACE "${old}" "${new}" text "${text}")
    file(WRITE ${copy}.new "${text}")
    configure_file(${copy}.new ${copy} COPYONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${S}/${rel})
    list(APPEND plugin_patched ${rel})
endmacro()
# Upstream never finds the keys of The Savage Empire: its game id is
# "thesavageempire", and the engine asks for "savageempire". Without them no
# key does anything in that game (2026.4.0, and master of 2026-12-22).
patch_plugin_source(engines/ultima/metaengine.cpp "gameId == \"savageempire" "gameId == \"thesavageempire")
patch_plugin_source(engines/ultima/nuvie/metaengine.cpp "gameId == \"savageempire" "gameId == \"thesavageempire")
# The Savage Empire and Martian Dreams only come as "Enhanced": 640x400, with
# the 320x200 intro and conversations small in the middle. On the badge's
# panel they start in their original 320x200, as Ultima VI's plain version
# does. "video/screen_width" and the like in scummvm.ini still change it.
patch_plugin_source(engines/ultima/nuvie/conf/configuration.cpp "if (isEnhanced)" "if (isEnhanced && gameId == GAME_ULTIMA6)")
# Kyrandia 3 reads the names in its list of files one by one, each with two
# seeks, and each seek reads the card again: 25 s of black screen at the start.
# The list is 90 KB: read it once.
patch_plugin_source(engines/kyra/resource/resource.cpp "	Common::SeekableReadStream *f = createReadStream(filedata);\n\n	if (!f)\n		return false;" "	Common::SeekableReadStream *f = createReadStream(filedata);\n\n	if (!f)\n		return false;\n\n	Common::SeekableReadStream *whole = f->readStream(f->size());\n	delete f;\n	f = whole;")
# Ultima VIII and Crusader keep every shape that they have drawn: over a few
# levels that is more than the badge's memory. port/ultima8_shapes.inc reads
# their frames one by one and lets old ones go. The headers' copies are found
# before the originals: see the include path of the ultima plugin below.
set(u8 engines/ultima/ultima8)
patch_plugin_source(${u8}/filesys/flex_file.h "	static bool isFlexFile(" "	uint8 *getPart(uint32 index, uint32 offset, uint32 size);\n\n	static bool isFlexFile(")
patch_plugin_source(${u8}/filesys/archive.h "	uint32 getCount() const {" "	uint8 *getRawPart(uint32 index, uint32 offset, uint32 size);\n	uint32 getRawSize(uint32 index) const;\n\n	uint32 getCount() const {")
patch_plugin_source(${u8}/filesys/archive.h "sizep = 0);\n	uint32 getRawSize(uint32 index) const;" "sizep = 0);")
patch_plugin_source(${u8}/gfx/shape.h "class RawShapeFrame;" "class RawShapeFrame;\nclass ShapeArchive;")
patch_plugin_source(${u8}/gfx/shape.h "	virtual ~Shape();" "	Shape(ShapeArchive *archive, const ConvertShapeFormat *format, const uint16 flexId, const uint32 shapenum);\n	virtual ~Shape();\n	static void trimFrames();")
patch_plugin_source(${u8}/gfx/shape.h "	Common::Array<ShapeFrame *> _frames;" "	mutable Common::Array<ShapeFrame *> _frames;\n	struct LazyFrames;\n	LazyFrames *_lazy = nullptr;\n	const ShapeFrame *lazyFrame(uint32 frame) const;\n	const ShapeFrame *keepFrame(uint32 frame, const uint8 *data) const;\n	void forgetLazy();")
patch_plugin_source(${u8}/gfx/shape.cpp "#include \"common/memstream.h\"" "#include \"ultima/ultima8/filesys/flex_file.h\"\n#include \"ultima/ultima8/gfx/shape_archive.h\"\n#include \"common/memstream.h\"")
patch_plugin_source(${u8}/gfx/shape.cpp "Shape::~Shape() {" "Shape::~Shape() {\n	forgetLazy();")
patch_plugin_source(${u8}/gfx/shape.cpp "		ShapeFrame *frame = _frames[i];" "		const ShapeFrame *frame = getFrame(i);\n		if (!frame)\n			continue;")
patch_plugin_source(${u8}/gfx/shape.cpp "		return _frames[frame];" "		return _lazy ? lazyFrame(frame) : _frames[frame];")
patch_plugin_source(${u8}/gfx/shape.cpp "} // End of namespace Ultima8" "#include \"${CMAKE_CURRENT_LIST_DIR}/port/ultima8_shapes.inc\"\n\n} // End of namespace Ultima8")
# 1 is GameData::MAINSHAPES. An archive whose format is not known yet reads
# one shape in upstream's way, and finds it there.
patch_plugin_source(${u8}/gfx/shape_archive.cpp "	uint32 shpsize;" "	if (_id == 1 && _format) {\n		Shape *lazy = new Shape(this, _format, _id, shapenum);\n		if (lazy->frameCount() > 0) {\n			if (_palette) lazy->setPalette(_palette);\n			_shapes[shapenum] = lazy;\n			return;\n		}\n		delete lazy;\n	}\n\n	uint32 shpsize;")
patch_plugin_source(${u8}/ultima8.cpp "#include \"ultima/ultima8/games/game_data.h\"" "#include \"ultima/ultima8/games/game_data.h\"\n#include \"ultima/ultima8/gfx/shape.h\"")
patch_plugin_source(${u8}/ultima8.cpp "void Ultima8Engine::paint() {" "void Ultima8Engine::paint() {\n	Shape::trimFrames();")
# Keys: the engine chose between its own key map and the one of its menus and
# films only after an event had come in, so the first key after a menu or a film
# was read with the wrong map and did nothing. A moving mouse hides that on a PC.
patch_plugin_source(${u8}/ultima8.cpp "		while (_isRunning && pollEvent(event)) {" "		Gump *modal = dynamic_cast<ModalGump *>(_desktopGump->GetFocusChild());\n		if (!modal)\n			modal = _desktopGump->FindGump<ModalGump>();\n		_eventMan->getKeymapper()->setEnabledKeymapType(modal ? Common::Keymap::kKeymapTypeGui : Common::Keymap::kKeymapTypeGame);\n		while (_isRunning && pollEvent(event)) {")
# The same pictures in less time: port/ultima8_paint.inc.
patch_plugin_source(${u8}/gfx/render_surface.h "	bool EndPainting();" "	bool EndPainting();\n\n	void startList();\n	void drawList();\n	void endList();")
patch_plugin_source(${u8}/gfx/render_surface.cpp "#include \"graphics/blit.h\"" "#include \"graphics/blit.h\"\n#include \"${CMAKE_CURRENT_LIST_DIR}/port/two_cores.h\"")
patch_plugin_source(${u8}/gfx/render_surface.cpp "void RenderSurface::fillBlended(" "#include \"${CMAKE_CURRENT_LIST_DIR}/port/ultima8_paint.inc\"\n\nvoid RenderSurface::fillBlended(")
patch_plugin_source(${u8}/gfx/render_surface.cpp "		fillBlendedLogic<uint16>(_pixels" "		fillBlended16(_pixels")
patch_plugin_source(${u8}/gfx/render_surface.cpp "void RenderSurface::drawLine32(uint32 rgb, int32 sx, int32 sy, int32 ex, int32 ey) {" "void RenderSurface::drawLine32(uint32 rgb, int32 sx, int32 sy, int32 ex, int32 ey) {\n	drawList();")
patch_plugin_source(${u8}/gfx/render_surface.cpp "		_surface->blitFrom(src, srcRect, dpoint);" "		// BeginPainting() has marked the whole surface as changed.\n		if (_lockCount == 0 || !blitPalette16(_surface, src, srcRect, dpoint))\n			_surface->blitFrom(src, srcRect, dpoint);")
patch_plugin_source(${u8}/gfx/render_surface.cpp "		paintLogic<uint16>(_pixels, _pitch, _clipWindow" "		plain16(this, _pixels, _pitch, _clipWindow")
patch_plugin_source(${u8}/gfx/render_surface.cpp "		paintBlendedLogic<uint16>(_pixels, _pitch, _clipWindow" "		blended16(this, _pixels, _pitch, _clipWindow")
patch_plugin_source(${u8}/gumps/game_map_gump.cpp "	_displayList->PaintDisplayList(surf, _highlightItems, _showFootpads, gridlines);" "	surf->startList();\n	_displayList->PaintDisplayList(surf, _highlightItems, _showFootpads, gridlines);\n	surf->endList();")

# Toonstruck: whole rows instead of one byte at a time for the background, and
# the people and animals without two divisions a pixel (port/toon_scaled.inc).
patch_plugin_source(engines/toon/picture.cpp "			for (int16 xx = 0; xx < rx; ++xx) {\n				*cur = *curSrc;\n				++curSrc;\n				++cur;\n			}" "			if (rx > 0)\n				memcpy(cur, curSrc, rx);")
patch_plugin_source(engines/toon/picture.cpp "				for (int16 xx = 0; xx < fillRx; ++xx) {\n					*cur = *curSrc;  // Here is where the drawing happens (starting from rect Top Left)\n					++curSrc;    // This goes to the next entry of _data (to be read)\n					++cur;       // This goes to the next address BasePtr of surface (to write there, on surface)\n				}" "				if (fillRx > 0)\n					memcpy(cur, curSrc, fillRx);")
patch_plugin_source(engines/toon/anim.cpp "	for (int16 y = yy1; y < yy2; ++y) {\n		for (int16 x = xx1; x < xx2; ++x) {" "#include \"${CMAKE_CURRENT_LIST_DIR}/port/toon_scaled.inc\"\n\n	for (int16 y = yy1; y < yy2; ++y) {\n		for (int16 x = xx1; x < xx2; ++x) {")
# Its films: the search through each picture for a colour that is free for the
# subtitles, only when there are subtitles. The game's own files have none.
patch_plugin_source(engines/toon/movie.cpp "namespace Toon {\n" "namespace Toon {\n\nstatic bool s_hasSubtitles = false;\n")
patch_plugin_source(engines/toon/movie.cpp "	_subtitle->load(video);" "	s_hasSubtitles = _subtitle->load(video);")
patch_plugin_source(engines/toon/movie.cpp "for (uint i = 0; i < len; i++) {" "for (uint i = 0; s_hasSubtitles && i < len; i++) {")
patch_plugin_source(engines/toon/movie.cpp "for (int j = 1; j < 256; j++) {" "for (int j = 1; s_hasSubtitles && j < 256; j++) {")
# Its speech: upstream holds the voice files of the game and of the scene in
# memory, 7 MB and up to 12 MB. Here they stay on the card, and each line is
# read when it starts, as upstream does with the sound effects.
patch_plugin_source(engines/toon/audio.cpp "	_file = _vm->resources()->openFile(streamFile);" "	Common::File *loose = new Common::File();\n	if (loose->open(streamFile)) {\n		_file = loose;\n	} else {\n		delete loose;\n		_file = _vm->resources()->openFile(streamFile);\n	}")
patch_plugin_source(engines/toon/audio.cpp "_audioPacks[0]->getStream(id);" "_audioPacks[0]->getStream(id, true);")
patch_plugin_source(engines/toon/audio.cpp "_audioPacks[1]->getStream(id);" "_audioPacks[1]->getStream(id, true);")

# GOG's copy of the game has the toon.dat of an older ScummVM beside it, and the
# engine then ends with "Unknown error". Take the file of the right version.
patch_plugin_source(engines/toon/toon.cpp "	in.open(filename.c_str());\n" "	Common::ArchiveMemberList found;\n	SearchMan.listMatchingMembers(found, Common::Path(filename));\n	for (const auto &member : found) {\n		byte head[6];\n		in.close();\n		if (in.open(member->createReadStream(), filename) && in.read(head, 6) == 6 && head[4] == TOON_DAT_VER_MAJ && head[5] == TOON_DAT_VER_MIN)\n			break;\n	}\n	if (in.isOpen())\n		in.seek(0);\n")

# The Sierra games: ScummVM's menu can save, at the places where the game
# itself could (port/sci_saving.inc). Not by itself every five minutes: Quest
# for Glory 3 and 4 use the place of that save for their own.
patch_plugin_source(engines/sci/metaengine.cpp "bool SciEngine::canSaveGameStateCurrently(Common::U32String *msg) {\n	return\n		_features->canSaveFromGMM() &&\n		!_gamestate->executionStackBase &&\n		_guestAdditions->userHasControl();\n}" "#include \"${CMAKE_CURRENT_LIST_DIR}/port/sci_saving.inc\"")
patch_plugin_source(engines/sci/metaengine.cpp "#include \"sci/engine/seg_manager.h\"" "#include \"sci/engine/seg_manager.h\"\n#include \"sci/engine/selector.h\"\n#include \"sci/engine/vm.h\"\n#include \"sci/graphics/animate.h\"")
patch_plugin_source(engines/sci/sci.h "	bool canSaveGameStateCurrently(Common::U32String *msg = nullptr) override;" "	bool canSaveGameStateCurrently(Common::U32String *msg = nullptr) override;\n	bool canSaveAutosaveCurrently() override { return false; }")
patch_plugin_source(engines/sci/detection_options.h "\"gmm_save_enabled\",\n			false," "\"gmm_save_enabled\",\n			true,")
patch_plugin_source(engines/sci/detection_options.h "Allows saving via the GMM. WARNING: saves created via the GMM may be corrupted and unusable. Use at your own risk!" "ScummVM's menu can save when nothing else goes on in the game.")
patch_plugin_source(engines/sci/detection_options.h "Enable saving via the GMM" "Save from ScummVM's menu")

# Films that are shown larger than they are, all those of Gabriel Knight 2:
# upstream turns the screen to high colour for them and smooths every picture,
# about 80 million instructions for each on a PC. Off unless the player turns
# it on in the game's options: the pixels are then doubled, as the game did.
patch_plugin_source(engines/sci/detection_options.h "\"enable_hq_video\",\n			true," "\"enable_hq_video\",\n			false,")

# The Neverhood reads its music from the same open archive as everything
# else, under one lock, and loading a room keeps that lock for as long as it
# reads and unpacks: up to 0.3 s without sound on the badge. Streams (music
# and films) get an open file and a lock of their own.
foreach(archive blb nhc)
    set(nha engines/neverhood/${archive}archive)
    patch_plugin_source(${nha}.h "	Common::File _fd;
	Common::Mutex _mutex;" "	Common::File _fd;
	Common::Mutex _mutex;
	Common::File _streamFd;
	Common::Mutex _streamMutex;")
    patch_plugin_source(${nha}.cpp "SafeMutexedSeekableSubReadStream(&_fd," "SafeMutexedSeekableSubReadStream(&_streamFd,")
    patch_plugin_source(${nha}.cpp "DisposeAfterUse::NO, _mutex);" "DisposeAfterUse::NO, _streamMutex);")
endforeach()
patch_plugin_source(engines/neverhood/nhcarchive.cpp "	uint32 id = _fd.readUint32BE();" "	if (!_streamFd.open(filename))
		error(\"NhcArchive::open() Could not open %s a second time\", filename.toString(Common::Path::kNativeSeparator).c_str());

	uint32 id = _fd.readUint32BE();")
patch_plugin_source(engines/neverhood/blbarchive.cpp "	header.id1 = _fd.readUint32LE();" "	if (!_streamFd.open(filename))
		error(\"BlbArchive::open() Could not open %s a second time\", filename.toString(Common::Path::kNativeSeparator).c_str());

	header.id1 = _fd.readUint32LE();")

# Its pictures and animations are packed. The animation for the first step of a
# walk is 940 KB packed, it is loaded again in each room, and the game stands
# still until it is there: unpack with tables, not bit by bit
# (port/neverhood_unpack.inc).
patch_plugin_source(engines/neverhood/blbarchive.cpp "namespace Neverhood {
" "#include \"common/system.h\"

namespace Neverhood {

#include \"${CMAKE_CURRENT_LIST_DIR}/port/neverhood_unpack.inc\"
")
patch_plugin_source(engines/neverhood/blbarchive.cpp "		if (!Common::decompressDCL(&_fd, buffer, entry->diskSize, entry->size))" "		byte *packed = (byte *)malloc(entry->diskSize);
		const uint32 start = g_system->getMillis();
		bool done = packed && _fd.read(packed, entry->diskSize) == entry->diskSize;
		const uint32 read = g_system->getMillis();
		done = done && explodeBinary(packed, entry->diskSize, buffer, entry->size);
#ifdef SCUMMVM_TEST
		if (g_system->getMillis() - start > 60)
			warning(\"%08X: %u bytes read in %u ms, unpacked to %u in %u ms\", entry->fileHash, entry->diskSize, read - start, entry->size, g_system->getMillis() - read);
#endif
		free(packed);
		if (!done)
			_fd.seek(entry->offset);
		if (!done && !Common::decompressDCL(&_fd, buffer, entry->diskSize, entry->size))")

# A sound that starts again before it ends plays twice, and the engine then
# only knows the second one. When the room closes, the first one plays on from
# memory that is free already (AddressSanitizer: room 1300:5). Keep them all,
# to stop them all. After loading a game the sounds of the old room stayed in
# memory for good: give those back too.
patch_plugin_source(engines/neverhood/sound.h "	Audio::SoundHandle *_soundHandle;
};

class AudioResourceManMusicItem {" "	Audio::SoundHandle *_soundHandle;
	Common::Array<Audio::SoundHandle> _olderHandles;
};

class AudioResourceManMusicItem {")
patch_plugin_source(engines/neverhood/sound.cpp "		const byte *shiftValue = _resourceHandle.extData();
		Common::MemoryReadStream *stream" "		for (int i = (int)_olderHandles.size() - 1; i >= 0; --i)
			if (!_vm->_mixer->isSoundHandleActive(_olderHandles[i]))
				_olderHandles.remove_at(i);
		if (_vm->_mixer->isSoundHandleActive(*_soundHandle))
			_olderHandles.push_back(*_soundHandle);
		const byte *shiftValue = _resourceHandle.extData();
		Common::MemoryReadStream *stream")
patch_plugin_source(engines/neverhood/sound.cpp "		_vm->_mixer->stopHandle(*_soundHandle);
	_vm->_res->unloadResource(_resourceHandle);" "		_vm->_mixer->stopHandle(*_soundHandle);
	for (uint i = 0; i < _olderHandles.size(); ++i)
		_vm->_mixer->stopHandle(_olderHandles[i]);
	_olderHandles.clear();
	_vm->_res->unloadResource(_resourceHandle);")
patch_plugin_source(engines/neverhood/sound.cpp "			_soundItems[i]->stopSound();
			delete _soundItems[i];
			_soundItems[i] = NULL;
		}
	}
}

AudioResourceMan::~AudioResourceMan() {" "			_soundItems[i]->unloadSound();
			delete _soundItems[i];
			_soundItems[i] = NULL;
		}
	}
}

AudioResourceMan::~AudioResourceMan() {")

# Files of ScummVM's core that only one engine uses: they are compiled into
# its plugin, not into the app, which has no room for them (about 105 KB).
# Which files these are: close the symbols of the app's library from the app
# itself and from each plugin (NOTES.md). A second engine that needs one of
# them later does not link: name it here for that plugin too.
set(core_only_agos audio/ym2149.cpp audio/softsynth/ym2149.cpp)
set(core_only_kyra audio/mac/halestorm.cpp common/compression/stuffit.cpp)
set(core_only_sci graphics/larryScale.cpp video/qt_decoder.cpp video/qtvr_decoder.cpp)
set(core_only_scumm video/bink_decoder.cpp)
if(SCUMMVM_PLUGINS)
    foreach(name agos kyra sci scumm)
        if(NOT name IN_LIST SCUMMVM_ENGINES)
            continue()
        endif()
        set(core_only_srcs_${name} "")
        foreach(rel ${core_only_${name}})
            # Not every configuration has every file (Bink needs SCUMMVM_HIGHRES).
            if(${S}/${rel} IN_LIST upstream_srcs)
                list(REMOVE_ITEM upstream_srcs ${S}/${rel})
                list(APPEND core_only_srcs_${name} ${S}/${rel})
            elseif(NOT EXISTS ${S}/${rel})
                message(FATAL_ERROR "ScummVM: ${rel} is gone: see core_only_${name}")
            endif()
        endforeach()
    endforeach()
endif()

# The plugins and their sources. An object that the main program has
# already (the SCUMM engine's file layer, which its detection uses too) is
# left out of the plugin: the plugin uses the main program's.
set(scummvm_plugins "")
if(SCUMMVM_PLUGINS)
    execute_process(COMMAND make -s -f Makefile -f ${CMAKE_CURRENT_LIST_DIR}/print.mk print-plugins
        WORKING_DIRECTORY ${CFG} OUTPUT_VARIABLE plugins_text ERROR_VARIABLE plugins_err
        RESULT_VARIABLE res OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT res EQUAL 0)
        message(FATAL_ERROR "Could not get ScummVM's plugin list: ${plugins_err}")
    endif()
    string(REPLACE "\n" ";" plugin_lines "${plugins_text}")
    foreach(line ${plugin_lines})
        separate_arguments(words UNIX_COMMAND "${line}")
        list(POP_FRONT words name)
        set(srcs "")
        foreach(obj ${words})
            # Only objects: make may add a line of its own.
            if(NOT obj MATCHES "\\.o$" OR obj IN_LIST objs)
                continue()
            endif()
            string(REGEX REPLACE "\\.o$" "" base ${obj})
            if("${base}.cpp" IN_LIST plugin_patched)
                list(APPEND srcs ${CMAKE_CURRENT_BINARY_DIR}/patched/${base}.cpp)
            elseif(EXISTS ${S}/${base}.cpp)
                list(APPEND srcs ${S}/${base}.cpp)
            elseif(EXISTS ${S}/${base}.c)
                list(APPEND srcs ${S}/${base}.c)
            else()
                message(FATAL_ERROR "ScummVM: no source for ${obj}")
            endif()
        endforeach()
        if(NOT srcs)
            continue()
        endif()
        set(plugin_srcs_${name} ${srcs})
        list(APPEND scummvm_plugins ${name})
        list(LENGTH srcs n)
        message(STATUS "ScummVM: plugin ${name}, ${n} sources")
    endforeach()
endif()

idf_component_register(
    SRCS ${upstream_srcs} ${port_srcs}
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS plugin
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
# Except the pixel loops every 16-bit game runs each frame: at -Os the
# PixelFormat helpers (isCLUT8, rBits, expand) are not inlined, and blits
# that convert formats call them for every pixel (Zork Nemesis profile of
# 2026-12-09).
set(hot_srcs ${upstream_srcs})
list(FILTER hot_srcs INCLUDE REGEX "/graphics/(managed_surface|surface|blit/[a-z0-9_-]+)\\.cpp$")
set_source_files_properties(${hot_srcs} PROPERTIES COMPILE_OPTIONS "${scummvm_opts};-w;-O2")
# The backend sees upstream's headers the same way.
set(port_cpp_srcs ${port_srcs})
list(FILTER port_cpp_srcs INCLUDE REGEX "\\.cpp$")
set_source_files_properties(${port_cpp_srcs} PROPERTIES COMPILE_OPTIONS "${scummvm_opts};-O2;-Wno-reorder")

if(SCUMMVM_RELEASE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SCUMMVM_RELEASE)
endif()

# ---- Engine plugins ----
#
# Each plugin is a static library here, compiled like the rest of ScummVM
# but with -O2 (it runs from PSRAM, and its size no longer counts against
# AppFS). The main project's CMakeLists.txt links it after the app
# (plugin/link_plugin.py). The app must keep every function a plugin calls:
# plugin_externs.rsp lists them for the app's link.
set(SCUMMVM_PLUGIN_AREA_KB 4096 CACHE STRING "Size of the PSRAM area that holds the engine plugin")
if(scummvm_plugins)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SCUMMVM_PLUGIN_AREA_KB=${SCUMMVM_PLUGIN_AREA_KB})
    set(plugin_libs "")
    set(plugin_targets "")
    file(GLOB lua_srcs ${S}/common/lua/*.cpp)
    set_source_files_properties(${lua_srcs} PROPERTIES COMPILE_OPTIONS "${scummvm_opts};-w;-O2")
    foreach(name ${scummvm_plugins})
        add_library(svm_plugin_${name} STATIC EXCLUDE_FROM_ALL ${plugin_srcs_${name}})
        # A plugin with a changed header finds it before upstream's, in every
        # one of its sources: also in those that are not changed themselves.
        set(first_include "")
        foreach(rel ${plugin_patched})
            if(rel MATCHES "^engines/${name}/.*\\.h$")
                set(first_include "-I${CMAKE_CURRENT_BINARY_DIR}/patched/engines;")
            endif()
        endforeach()
        set_source_files_properties(${plugin_srcs_${name}} PROPERTIES COMPILE_OPTIONS "${first_include}${scummvm_opts};-w;-O2")
        if(SCUMMVM_RELEASE)
            target_compile_definitions(svm_plugin_${name} PRIVATE SCUMMVM_RELEASE)
        endif()
        list(APPEND plugin_libs $<TARGET_FILE:svm_plugin_${name}>)
        if(name IN_LIST freetype_plugins)
            # ScummVM's TrueType code with FreeType on, and the FreeType
            # library itself (the main project's CMakeLists.txt links it in).
            target_sources(svm_plugin_${name} PRIVATE ${S}/graphics/fonts/ttf.cpp ${S}/graphics/fonts/freetype.cpp)
            target_compile_definitions(svm_plugin_${name} PRIVATE USE_FREETYPE2)
            target_include_directories(svm_plugin_${name} PRIVATE
                $<TARGET_PROPERTY:freetype,INTERFACE_INCLUDE_DIRECTORIES>)
            add_dependencies(svm_plugin_${name} freetype)
            list(APPEND plugin_libs $<TARGET_FILE:freetype>)
            set_property(GLOBAL APPEND PROPERTY SCUMMVM_FREETYPE_PLUGINS ${name})
        endif()
        if(scummvm_lua AND name IN_LIST lua_plugins)
            target_sources(svm_plugin_${name} PRIVATE ${lua_srcs})
        endif()
        if(scummvm_indeo3 AND name IN_LIST indeo3_plugins)
            # Not in the app's list any more, so it needs the options here.
            set_source_files_properties(${S}/image/codecs/indeo3.cpp PROPERTIES
                COMPILE_OPTIONS "${scummvm_opts};-w;-O2")
            target_sources(svm_plugin_${name} PRIVATE ${S}/image/codecs/indeo3.cpp ${S}/video/coktel_decoder.cpp)
            target_compile_definitions(svm_plugin_${name} PRIVATE USE_INDEO3)
        endif()
        if(core_only_srcs_${name})
            # Not in the app's list any more, so they need the options here.
            set_source_files_properties(${core_only_srcs_${name}} PROPERTIES
                COMPILE_OPTIONS "${scummvm_opts};-w;-O2")
            target_sources(svm_plugin_${name} PRIVATE ${core_only_srcs_${name}})
        endif()
        list(APPEND plugin_targets svm_plugin_${name})
    endforeach()
    add_library(svm_plugin_head OBJECT EXCLUDE_FROM_ALL plugin/plugin_head.c)
    target_include_directories(svm_plugin_head PRIVATE plugin)

    idf_build_get_property(python PYTHON)
    get_filename_component(tool_dir ${CMAKE_C_COMPILER} DIRECTORY)
    set(nm ${tool_dir}/riscv32-esp-elf-nm)
    set(externs ${CMAKE_CURRENT_BINARY_DIR}/plugin_externs.rsp)
    add_custom_command(OUTPUT ${externs}
        COMMAND ${python} ${CMAKE_CURRENT_LIST_DIR}/plugin/plugin_externs.py --nm ${nm} --out ${externs} ${plugin_libs}
        DEPENDS ${CMAKE_CURRENT_LIST_DIR}/plugin/plugin_externs.py ${plugin_targets}
        COMMENT "Listing what the ScummVM plugins use from the app"
        VERBATIM)
    add_custom_target(svm_plugin_externs DEPENDS ${externs})

    # For the main project's CMakeLists.txt
    set_property(GLOBAL PROPERTY SCUMMVM_PLUGINS ${scummvm_plugins})
    set_property(GLOBAL PROPERTY SCUMMVM_PLUGIN_EXTERNS ${externs})
    set_property(GLOBAL PROPERTY SCUMMVM_PLUGIN_DIR ${CMAKE_CURRENT_LIST_DIR}/plugin)
endif()

# exit() goes back to the launcher (port/tanmatsu_system.cpp).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=exit")
# The panel driver's callbacks go through port/panel_refresh.c, for the
# refresh signal that ends the wait after a flip (port/display.c).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_lcd_dpi_panel_register_event_callbacks")
# Big reads from the SD card skip stdio, into an aligned buffer (port/fastread.c).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=fread")
# "Is this file there?" from folder listings in RAM, kept read handles of
# big files, and what empties both (port/dircache.c).
foreach(sym access fopen fclose open unlink rename mkdir rmdir)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${sym}")
endforeach()
# Keep a crash report for the next run (port/crashlog.c)
if(NOT SCUMMVM_RELEASE)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
endif()
