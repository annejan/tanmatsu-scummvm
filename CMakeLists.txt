cmake_minimum_required(VERSION 3.10)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# make build RELEASE=1: leave out the debugging aids (see the Makefile)
if(SCUMMVM_RELEASE)
    idf_build_set_property(COMPILE_DEFINITIONS "SCUMMVM_RELEASE" APPEND)
endif()
project(application)

# The engine plugins (components/scummvm/CMakeLists.txt): linked after the
# app, against its symbols, to build/<device>/plugins/<engine>.plg. The app
# keeps what the plugins use (plugin_externs.rsp), so it is linked after the
# plugins' libraries are compiled.
get_property(scummvm_plugins GLOBAL PROPERTY SCUMMVM_PLUGINS)
if(scummvm_plugins)
    idf_build_get_property(exe EXECUTABLE)
    idf_build_get_property(python PYTHON)
    get_property(externs GLOBAL PROPERTY SCUMMVM_PLUGIN_EXTERNS)
    get_property(plugin_dir GLOBAL PROPERTY SCUMMVM_PLUGIN_DIR)
    add_dependencies(${exe} svm_plugin_externs)
    set_property(TARGET ${exe} APPEND PROPERTY LINK_DEPENDS ${externs})
    target_link_options(${exe} PRIVATE "-Wl,@${externs}")
    get_filename_component(tool_dir ${CMAKE_C_COMPILER} DIRECTORY)
    set(plugin_files "")
    foreach(name ${scummvm_plugins})
        set(out ${CMAKE_BINARY_DIR}/plugins/${name}.plg)
        add_custom_command(OUTPUT ${out}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/plugins
            COMMAND ${python} ${plugin_dir}/link_plugin.py --name ${name} --app $<TARGET_FILE:${exe}>
                --lib $<TARGET_FILE:svm_plugin_${name}> --head $<TARGET_OBJECTS:svm_plugin_head>
                --lds ${plugin_dir}/plugin.ld --out ${out} --cc ${CMAKE_C_COMPILER}
                --nm ${tool_dir}/riscv32-esp-elf-nm --objcopy ${tool_dir}/riscv32-esp-elf-objcopy
            DEPENDS ${exe} svm_plugin_${name} svm_plugin_head ${plugin_dir}/link_plugin.py ${plugin_dir}/plugin.ld
            COMMENT "Linking the ScummVM plugin ${name}"
            VERBATIM)
        list(APPEND plugin_files ${out})
    endforeach()
    add_custom_target(scummvm_plugins ALL DEPENDS ${plugin_files})
endif()
