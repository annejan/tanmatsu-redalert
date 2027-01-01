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

# Platform-independent pieces of upstream's "commonv" library. The SDL2
# backends are left out; port/ provides the Tanmatsu ones. The OpenAL sound
# and movie audio backends are used as they are, on port/minial.cpp.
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
    soundio_common.cpp
    soundio_openal.cpp
    vqaaudio_openal.cpp
    file_posix.cpp
    # Network play: IPX emulated over UDP broadcast (upstream's NETWORKING)
    connect.cpp
    ipxaddr.cpp
    wsproto.cpp
    wspudp.cpp
)
set(redalert_net_src
    ipxconn.cpp
    ipxgconn.cpp
    ipxmgr.cpp
    netdlg.cpp
    sendfile.cpp
)

set(srcs "")
foreach(f ${common_src} ${commonv_src})
    list(APPEND srcs ${VC}/common/${f})
endforeach()
foreach(f ${redalert_src} ${redalert_net_src})
    list(APPEND srcs ${VC}/redalert/${f})
endforeach()
set(engine_srcs ${srcs})

list(APPEND srcs
    port/gitinfo.cpp
    port/paths_tanmatsu.cpp
    port/video_tanmatsu.cpp
    port/wwkeyboard_tanmatsu.cpp
    port/vc_tanmatsu.cpp
    port/display.c
    port/audio.c
    port/launcher_volume.c
    port/badge_script.c
    port/minial.cpp
    port/net_tanmatsu.c
    port/crashlog.c
    port/dircache.c
    port/filepool.c
    port/sha_fast.cpp
    port/profiler.c
    port/sdlog.c
    port/trace.cpp
)

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS shim ${VC} ${VC}/common ${VC}/redalert
    PRIV_REQUIRES mbedtls bootloader_support badge-bsp esp_driver_i2s esp_netif lwip esp_lcd esp_driver_ppa esp_mm esp_timer nvs_flash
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
    OPENAL_BUILD  # changes struct VQAAudio, so it is set for every file
    NETWORKING
    WINSOCK_IPX
)

# Sample the start-up and write /sd/redalert/profile.bin at the main menu
# (port/profiler.c): idf.py -DVC_PROFILE_STARTUP=1, or make build with
# VC_PROFILE_STARTUP=1 in the environment.
if(VC_PROFILE_STARTUP OR DEFINED ENV{VC_PROFILE_STARTUP})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE VC_PROFILE_STARTUP)
endif()

target_compile_options(${COMPONENT_LIB} PRIVATE
    -include ${CMAKE_CURRENT_LIST_DIR}/port/vc_prefix.h
    -fsigned-char       # Westwood code assumes x86's signed char
    -fcheck-new
    -fno-lifetime-dse   # custom operator new sets IsActive before the constructor runs
    -fno-strict-aliasing
    -O2
    -w
)
# port/vc_prefix.h treats engine sources differently from the port sources.
set_source_files_properties(${engine_srcs} PROPERTIES COMPILE_DEFINITIONS VC_ENGINE_SOURCE)
set_source_files_properties(${srcs} PROPERTIES COMPILE_OPTIONS "$<$<COMPILE_LANGUAGE:CXX>:-std=gnu++17>")

# exit() goes back to the launcher, and no 14 MB uncompressed sprite cache
# (port/vc_tanmatsu.cpp)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=exit")
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=_Z27Check_Use_Compressed_Shapesv")
# An expansion counts as installed only with its CD folder (port/vc_tanmatsu.cpp)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=_Z26Is_Counterstrike_Installedv" "-Wl,--wrap=_Z22Is_Aftermath_Installedv")
# After a crash, restart into the launcher, and in debug builds keep a crash
# report for the next run (port/crashlog.c)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
# Faster file access and its statistics (port/trace.cpp, port/filepool.c,
# port/dircache.c), and the MIX file check on the SHA accelerator
# (port/sha_fast.cpp)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=fopen" "-Wl,--wrap=fread" "-Wl,--wrap=fseek" "-Wl,--wrap=fclose" "-Wl,--wrap=remove" "-Wl,--wrap=rename" "-Wl,--wrap=unlink" "-Wl,--wrap=_Z12Resolve_FilePc" "-Wl,--wrap=_ZN9SHAEngine4HashEPKvl")
# Join Wi-Fi when network play starts (port/vc_tanmatsu.cpp)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=_Z12Init_Networkv")

# Log the engine's big steps (port/trace.cpp)
if(NOT VC_RELEASE)
foreach(sym
        _Z9Init_GameiPPc
        _Z11Select_Gameb
        _Z9Main_Menuj
        _Z10Play_MoviePKc9ThemeTypebb
        _Z10Play_Movie6VQType9ThemeTypebb
        _Z14Emergency_Exiti
        _Z16Print_Error_ExitPc
        _Z20Print_Error_End_ExitPc
        _ZN12WWMessageBox7ProcessEPKcS1_S1_S1_b)
    target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=${sym}")
endforeach()
endif()

# common/pk.cpp converts a BigInt to unsigned int*, but its digits are
# uint32_t, which is unsigned long on this toolchain. Same size, so let it pass.
set_property(SOURCE ${VC}/common/pk.cpp APPEND PROPERTY COMPILE_OPTIONS -fpermissive)
