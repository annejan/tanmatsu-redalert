# Vanilla Conquer (Red Alert) as an ESP-IDF component.
#
# The engine sources come unmodified from the vc/ submodule. The source lists
# are read from upstream's own CMakeLists.txt files so that an upstream update
# picks up added or removed files. Everything that touches the platform (video,
# keyboard/mouse, paths, the SDL symbols the engine names outside its backends)
# comes from port/ and shim/ instead.

set(VC ${CMAKE_CURRENT_LIST_DIR}/vc)

# Read a "set(NAME ... )" source list out of an upstream CMakeLists.txt.
function(vc_read_list out cmake_file list_name)
    file(READ ${cmake_file} contents)
    string(REGEX MATCH "set\\(${list_name}[ \t\r\n]+([^)]*)\\)" _ "${contents}")
    string(REGEX REPLACE "[ \t\r\n]+" ";" items "${CMAKE_MATCH_1}")
    list(FILTER items INCLUDE REGEX "\\.cpp$")
    set(${out} ${items} PARENT_SCOPE)
endfunction()

vc_read_list(common_src ${VC}/common/CMakeLists.txt COMMON_SRC)
vc_read_list(redalert_src ${VC}/redalert/CMakeLists.txt REDALERT_SRC)
if(NOT common_src OR NOT redalert_src)
    message(FATAL_ERROR "Could not read the Vanilla Conquer source lists. Run: git submodule update --init")
endif()

# Platform-independent pieces of upstream's "commonv" library. The SDL2 and
# OpenAL backends are left out; port/ provides the Tanmatsu ones.
set(commonv_src
    framelimit.cpp
    gbuffer.cpp
    interpal.cpp
    unvqbuff.cpp
    vqaconfig.cpp
    vqadrawer.cpp
    vqaloader.cpp
    vqapalette.cpp
    vqatask.cpp
    vqaver.cpp
    wwkeyboard.cpp
    wwmouse.cpp
    soundio_null.cpp
    vqaaudio_null.cpp
    file_posix.cpp
)

set(srcs "")
foreach(f ${common_src} ${commonv_src})
    list(APPEND srcs ${VC}/common/${f})
endforeach()
foreach(f ${redalert_src})
    list(APPEND srcs ${VC}/redalert/${f})
endforeach()

list(APPEND srcs
    port/gitinfo.cpp
    port/paths_tanmatsu.cpp
    port/video_tanmatsu.cpp
    port/wwkeyboard_tanmatsu.cpp
    port/vc_tanmatsu.cpp
    port/display.c
)

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS shim ${VC} ${VC}/common ${VC}/redalert
    PRIV_REQUIRES badge-bsp esp_lcd esp_driver_ppa esp_mm esp_timer
    LDFRAGMENTS linker.lf
)

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    TRUE_FALSE_DEFINED
    ENGLISH
    FIXIT_FAST_LOAD
    # Take the SDL2 code paths (scancode key numbers, no Win32 message loop,
    # new video interface); shim/ supplies the few SDL names they use.
    SDL_BUILD
    SDL2_BUILD
    NEW_VIDEO_BUILD
    TANMATSU_BUILD
)

target_compile_options(${COMPONENT_LIB} PRIVATE
    -include ${CMAKE_CURRENT_LIST_DIR}/port/vc_prefix.h
    -fsigned-char       # Westwood code assumes x86's signed char
    -fcheck-new
    -fno-lifetime-dse   # custom operator new sets IsActive before the constructor runs
    -fno-strict-aliasing
    -O2
    -w
)
set_source_files_properties(${srcs} PROPERTIES COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17>")

# exit() goes back to the launcher (port/vc_tanmatsu.cpp)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=exit")

# common/pk.cpp converts a BigInt to unsigned int*, but its digits are
# uint32_t, which is unsigned long on this toolchain. Same size, so let it pass.
set_property(SOURCE ${VC}/common/pk.cpp APPEND PROPERTY COMPILE_OPTIONS -fpermissive)
