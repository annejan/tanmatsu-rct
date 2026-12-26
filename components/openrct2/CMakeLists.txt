# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# OpenRCT2 0.3.5.1 for the Tanmatsu, in two parts.
#
# The app part (port/app) is this ESP-IDF component: the picture, the input,
# the start screens and the loader of the engine.
#
# The engine (OpenRCT2/, an unchanged git submodule, and port/plugin) is 5 to
# 6 MB of code: more than an app can be. It is a static library here, which
# the main project's CMakeLists.txt links after the app, against the app's
# symbols, to build/<device>/rct.plg (plugin/link_plugin.py). The app loads
# that file from the SD card into PSRAM and runs it there (port/app/rct_plugin.c).
# The app must keep every function that the engine calls: plugin_externs.rsp
# lists them for the app's link.
set(requires esp_timer esp_app_format esp_mm esp_psram esp_rom pthread fatfs badge-bsp
    tpk_display tpk_audio tpk_sdlog tpk_crashlog tpk_badge_hid tpk_profiler)

# ESP-IDF reads this file twice; the first pass must make nothing.
if(CMAKE_BUILD_EARLY_EXPANSION)
    idf_component_register(INCLUDE_DIRS port PRIV_REQUIRES ${requires})
    return()
endif()

# The engine is 10.3 MB in memory, 5.1 MB of it .bss. link_plugin.py says
# the size and stops when it does not fit.
set(RCT_PLUGIN_AREA_KB 10368 CACHE STRING "Size of the PSRAM area that holds the engine: code, data and .bss")

file(GLOB app_srcs CONFIGURE_DEPENDS port/app/*.c)
idf_component_register(
    SRCS ${app_srcs}
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS plugin
    PRIV_REQUIRES ${requires}
)
target_compile_definitions(${COMPONENT_LIB} PRIVATE RCT_PLUGIN_AREA_KB=${RCT_PLUGIN_AREA_KB})
# stb_vorbis (stb/, public domain) is not written for this compiler's warnings.
set_source_files_properties(port/app/rct_vorbis.c PROPERTIES COMPILE_OPTIONS "-w")
if(RCT_RELEASE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE RCT_RELEASE=1)
endif()
# exit() goes back to the launcher (port/app/rct_app.c).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=exit")

# ---- The engine ----
set(HERE ${CMAKE_CURRENT_LIST_DIR})
set(ENG ${CMAKE_CURRENT_BINARY_DIR}/engine)
if(NOT EXISTS ${HERE}/OpenRCT2/src/openrct2/Context.cpp OR NOT EXISTS ${HERE}/zlib/zlib.h
   OR NOT EXISTS ${HERE}/json/single_include/nlohmann/json.hpp OR NOT EXISTS ${HERE}/SDL/include/SDL.h)
    message(FATAL_ERROR "OpenRCT2, zlib, json or SDL is missing. Run: git submodule update --init")
endif()
idf_build_get_property(python PYTHON)
# The tree that is compiled: upstream's sources with port/overlay over them
# and the edits of patch_engine.py. A second run writes only what changed.
execute_process(COMMAND ${python} ${HERE}/patch_engine.py ${ENG} RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "patch_engine.py failed")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${HERE}/patch_engine.py)

file(GLOB_RECURSE eng_srcs ${ENG}/src/openrct2/*.cpp ${ENG}/src/openrct2-ui/*.cpp)
# Not for this machine, or replaced by port/plugin.
list(FILTER eng_srcs EXCLUDE REGEX
    "Android|Win32|macOS|_pch\\.cpp|/opengl/|/openrct2-ui/audio/|/openrct2/audio/AudioMixer\\.cpp|/openrct2-ui/scripting/|/openrct2/scripting/|UiContext\\.Linux|DisplayDrawingEngine|SoftwareDrawingEngine|BitmapReader|/openrct2-ui/Ui\\.cpp|/platform/Linux\\.cpp|Platform\\.Linux|/platform/Crash\\.cpp|Crypt\\.CNG|Crypt\\.OpenSSL|Http\\.|RTL\\.|ZipAndroid|/core/Zip\\.cpp|/core/Imaging\\.cpp|/core/FileWatcher\\.cpp")
file(GLOB plugin_srcs CONFIGURE_DEPENDS port/plugin/*.cpp)
set(zlib_srcs adler32.c crc32.c deflate.c inffast.c inflate.c inftrees.c trees.c zutil.c compress.c uncompr.c)
list(TRANSFORM zlib_srcs PREPEND ${HERE}/zlib/)

# SDL's headers only (key codes, the event record): port/plugin/rct_sdl.cpp
# has the few SDL functions that the engine's window code calls.
set(SDL_INC ${CMAKE_CURRENT_BINARY_DIR}/sdl2)
file(MAKE_DIRECTORY ${SDL_INC})
file(GLOB sdl_headers ${HERE}/SDL/include/*.h)
foreach(h ${sdl_headers})
    get_filename_component(name ${h} NAME)
    if(NOT name STREQUAL "SDL_config.h")
        configure_file(${h} ${SDL_INC}/${name} COPYONLY)
    endif()
endforeach()
configure_file(${HERE}/port/plugin/SDL_config_tanmatsu.h ${SDL_INC}/SDL_config.h COPYONLY)

add_library(rct_engine STATIC EXCLUDE_FROM_ALL ${eng_srcs} ${plugin_srcs} ${zlib_srcs})
if(RCT_RELEASE)
    # The plugin's own test helpers stay out of a release build.
    set_source_files_properties(${HERE}/port/plugin/rct_engine.cpp PROPERTIES COMPILE_DEFINITIONS RCT_RELEASE=1)
endif()
target_include_directories(rct_engine PRIVATE ${ENG}/src ${ENG}/src/thirdparty ${HERE}/port ${HERE}/port/plugin
    ${HERE}/zlib ${HERE}/json/single_include ${SDL_INC})
target_compile_definitions(rct_engine PRIVATE
    DISABLE_NETWORK DISABLE_HTTP DISABLE_TTF NO_TTF DISABLE_OPENGL DISABLE_VERSION_CHECKER DISABLE_DISCORD_RPC
    __linux__=1 __unix__=1 _GNU_SOURCE NDEBUG
    JSON_HAS_FILESYSTEM=0 JSON_HAS_EXPERIMENTAL_FILESYSTEM=0 RCT_TANMATSU=1)
# int32_t is "long" on this compiler; the engine's overloads expect "int".
# Headers that newer compilers no longer include by themselves come first.
target_compile_options(rct_engine PRIVATE -w -Os -msave-restore
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-std=gnu++17 -U__UINT32_TYPE__ \"-D__UINT32_TYPE__=unsigned int\" -U__INT32_TYPE__ -D__INT32_TYPE__=int -include ${HERE}/port/plugin/rct_prefix.h>")

# The painter and the sprite drawing are where a scrolling view spends its
# time, and at -Os with -msave-restore an eighth of that time was the shared
# entry and exit code of small functions (a profile on the badge). These
# files are compiled for speed; the rest stays small, because the engine
# must fit its area.
file(GLOB rct_hot_srcs ${ENG}/src/openrct2/paint/*.cpp ${ENG}/src/openrct2/paint/tile_element/*.cpp
    ${ENG}/src/openrct2/paint/sprite/*.cpp ${ENG}/src/openrct2/drawing/*.cpp ${ENG}/src/openrct2/world/Map.cpp
    ${ENG}/src/openrct2/world/TileElement*.cpp ${ENG}/src/openrct2/world/Entity*.cpp ${ENG}/src/openrct2/world/Sprite.cpp
    ${ENG}/src/openrct2/world/Location.cpp ${ENG}/src/openrct2/interface/Viewport.cpp
    ${ENG}/src/openrct2/ride/TrackPaint.cpp ${ENG}/src/openrct2/ride/VehiclePaint.cpp
    ${ENG}/src/openrct2/ride/gentle/*.cpp ${ENG}/src/openrct2/ride/thrill/*.cpp ${ENG}/src/openrct2/ride/shops/*.cpp
    ${ENG}/src/openrct2/ride/transport/*.cpp ${ENG}/src/openrct2/ride/water/*.cpp)
set_source_files_properties(${rct_hot_srcs} PROPERTIES COMPILE_OPTIONS "-O2;-mno-save-restore")

add_library(rct_plugin_head OBJECT EXCLUDE_FROM_ALL plugin/plugin_head.c)
target_include_directories(rct_plugin_head PRIVATE plugin)

get_filename_component(tool_dir ${CMAKE_C_COMPILER} DIRECTORY)
set(externs ${CMAKE_CURRENT_BINARY_DIR}/plugin_externs.rsp)
add_custom_command(OUTPUT ${externs}
    COMMAND ${python} ${HERE}/plugin/plugin_externs.py --nm ${tool_dir}/riscv32-esp-elf-nm --out ${externs}
        $<TARGET_FILE:rct_engine>
    DEPENDS ${HERE}/plugin/plugin_externs.py rct_engine
    COMMENT "Listing what the engine uses from the app"
    VERBATIM)
add_custom_target(rct_plugin_externs DEPENDS ${externs})

# For the main project's CMakeLists.txt
set_property(GLOBAL PROPERTY RCT_PLUGIN_EXTERNS ${externs})
set_property(GLOBAL PROPERTY RCT_PLUGIN_DIR ${HERE}/plugin)
