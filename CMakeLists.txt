# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: CC0-1.0
cmake_minimum_required(VERSION 3.10)
set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/port-kit/components)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(application)

# The engine (components/openrct2/CMakeLists.txt): linked after the app,
# against its symbols, to build/<device>/rct.plg. The app keeps what the
# engine uses (plugin_externs.rsp), so it is linked after the engine's
# library is compiled.
idf_build_get_property(exe EXECUTABLE)
idf_build_get_property(python PYTHON)
get_property(externs GLOBAL PROPERTY RCT_PLUGIN_EXTERNS)
get_property(plugin_dir GLOBAL PROPERTY RCT_PLUGIN_DIR)
add_dependencies(${exe} rct_plugin_externs)
set_property(TARGET ${exe} APPEND PROPERTY LINK_DEPENDS ${externs})
target_link_options(${exe} PRIVATE "-Wl,@${externs}")
get_filename_component(tool_dir ${CMAKE_C_COMPILER} DIRECTORY)
set(out ${CMAKE_BINARY_DIR}/rct.plg)
add_custom_command(OUTPUT ${out}
    COMMAND ${python} ${plugin_dir}/link_plugin.py --name rct --app $<TARGET_FILE:${exe}>
        --lib $<TARGET_FILE:rct_engine> --head $<TARGET_OBJECTS:rct_plugin_head>
        --lds ${plugin_dir}/plugin.ld --out ${out} --cc ${CMAKE_C_COMPILER}
        --nm ${tool_dir}/riscv32-esp-elf-nm --objcopy ${tool_dir}/riscv32-esp-elf-objcopy
    DEPENDS ${exe} rct_engine rct_plugin_head ${plugin_dir}/link_plugin.py ${plugin_dir}/plugin.ld
    COMMENT "Linking the engine plugin"
    VERBATIM)
add_custom_target(rct_plugin ALL DEPENDS ${out})
