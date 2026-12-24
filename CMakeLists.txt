cmake_minimum_required(VERSION 3.24) # LINK_LIBRARY:WHOLE_ARCHIVE
# Kessen I PC (PS2 static recompilation), stage B0: the runtime layer. Adapted from Kessen II's CMakeLists.txt (copied,
# never edited there). The exe links NO game code: like K2's DLL / player builds it loads the recompiled game from
# <exe folder>/game/code/k1_game.dll (built by tools/k1_build_clang.py --dll with clang; export k1RegisterResident).
# So no generated tree, no overlay sets, no audit set and no clang static libs are needed here.
# Build: tools\vsenv.bat cmake -S . -B out\k1 -G "Ninja Multi-Config" ...; cmake --build out\k1 --config Release
# (docs/stage-b0-results.md has the exact commands).
#
# CMAKE_BUILD_TYPE stays empty (as in K2: with it set the runtime is built with /fp:fast and computes differently).
if(CMAKE_BUILD_TYPE)
    message(FATAL_ERROR "Leave CMAKE_BUILD_TYPE empty (configure with -U CMAKE_BUILD_TYPE); build with --config Release")
endif()
project(Kessen1PC VERSION 1.1.1 LANGUAGES C CXX)
if(MSVC)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /Brepro /OPT:NOICF")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The toolkit: only the runtime (and IOP) is needed.
set(PS2X_BUILD_RECOMP OFF CACHE BOOL "" FORCE)
set(PS2X_BUILD_ANALYZER OFF CACHE BOOL "" FORCE)
set(PS2X_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(PS2X_BUILD_STUDIO OFF CACHE BOOL "" FORCE)
set(PS2X_ENABLE_FUNCTION_LOG_TRACKER OFF CACHE BOOL "Log every guest function enter/exit (very slow)")
set(PS2X_ENABLE_AGRESSIVE_LOGS OFF CACHE BOOL "Very verbose runtime logs (slow)" FORCE)
add_subdirectory(external/PS2Recomp)

set(K1_VERSION_STRING "${PROJECT_VERSION}")

# The exe's VERSIONINFO (SOP section 6: it changed Microsoft's machine-learning verdict on our unsigned exes in the other projects).
set(K1_RC "")
if(WIN32)
    string(REPLACE "." "," K1_VERSION_COMMAS "${PROJECT_VERSION}.0")
    configure_file("${CMAKE_SOURCE_DIR}/app/kessen1.rc.in" "${CMAKE_BINARY_DIR}/kessen1.rc" @ONLY)
    set(K1_RC "") # 1.1.1: with the VERSIONINFO resource Microsoft's ML flagged the exe (Wacatac.C!ml)
endif()

add_executable(kessen1
    app/main.cpp app/k1_overrides.cpp app/k1_instrument.cpp app/k1_stubs.cpp app/k1_tripwire.cpp app/k1_wtrap.cpp
    app/screenshots.cpp app/probes.cpp app/input_script.cpp app/input_record.cpp app/mouse_pad.cpp
    app/vu1_microvu.cpp app/gs_pcsx2.cpp app/spu2_pcsx2.cpp
    app/perf_split.cpp app/fig_interp.cpp app/fig_helper.cpp app/fig_present.cpp app/fig_replay.cpp app/fig_engine2.cpp
    app/flip_counter.cpp app/timeline_log.cpp app/ee_sampler.cpp app/settings.cpp app/player.cpp app/win_platform.cpp
    app/frame_stats.cpp app/early_env.cpp app/game_code.cpp app/sysinfo.cpp app/cpu_check.cpp app/wide2d.cpp app/first_start_build.cpp
    # Item 4, the player-facing wrapper: launcher, disc finder (+ boot ELF reader), save import, updater (+ its WinHTTP client).
    app/launcher.cpp app/disc_finder.cpp app/boot_elf.cpp app/card_import.cpp app/bug_report.cpp app/updater.cpp app/portable_fetch.cpp
    # Item 8a, HD Pictures: the disc texture scanner and the pack maker (xxhash for the scanner from PCSX2's tree, only for that file).
    app/hd_disc.cpp app/hd_pictures.cpp
    # Item 7, HD Movies: the pack maker (FFmpeg as a process) and the in-game movie swap (K2's ai_movies_play, adapted to 640x480).
    app/hd_movies.cpp app/hd_movies_play.cpp app/hd_tag.cpp ${K1_RC})
set_source_files_properties(app/hd_disc.cpp PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_SOURCE_DIR}/external/pcsx2/3rdparty/include")
target_compile_definitions(kessen1 PRIVATE K2_GAME_DLL=1 K1_BUILD=1 K2_VERSION="${K1_VERSION_STRING}")
target_include_directories(kessen1 PRIVATE "${CMAKE_SOURCE_DIR}/app")

# Game DLL: the clang-built k1_game.dll, staged to <exe folder>/game/code on every build (copy only when different).
set(K1_GAME_DLL "${CMAKE_SOURCE_DIR}/work/clang-dll/k1_game.dll" CACHE FILEPATH "clang-built game DLL (tools/k1_build_clang.py --dll)")
if(EXISTS "${K1_GAME_DLL}")
    add_custom_command(TARGET kessen1 POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:kessen1>/game/code"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${K1_GAME_DLL}" "$<TARGET_FILE_DIR:kessen1>/game/code/k1_game.dll"
        COMMENT "Staging k1_game.dll" VERBATIM)
else()
    message(WARNING "K1_GAME_DLL ${K1_GAME_DLL} not found: the exe links, but cannot start the game")
endif()

# RecompLauncher manifest: next to kessen1.exe (the top of the release folder).
add_custom_command(TARGET kessen1 POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${CMAKE_SOURCE_DIR}/recomplauncher.json" "$<TARGET_FILE_DIR:kessen1>/recomplauncher.json"
    COMMENT "Staging recomplauncher.json" VERBATIM)

target_link_libraries(kessen1 PRIVATE ps2_runtime)

# VU1 through PCSX2's microVU: kzvu (GPL-3.0+) compiles the VU sources of the PCSX2 tree copied from K2's (external/pcsx2).
set(KZVU_PCSX2_DIR "${CMAKE_SOURCE_DIR}/external/pcsx2" CACHE PATH "PCSX2 source tree for kzvu")
if(NOT EXISTS "${KZVU_PCSX2_DIR}/pcsx2/x86/microVU.cpp")
    message(FATAL_ERROR "PCSX2 source not found in ${KZVU_PCSX2_DIR}")
endif()
set(KZVU_BUILD_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory(external/kzvu)
target_link_libraries(kessen1 PRIVATE kzvu)

# PCSX2's hardware GS renderer: kzgs, with PCSX2's Windows dependency bundle (copied with the tree).
set(KZGS_PCSX2_DIR "${KZVU_PCSX2_DIR}" CACHE PATH "PCSX2 source tree for kzgs")
set(KZGS_DEPS_DIR "${CMAKE_SOURCE_DIR}/external/kzgs/deps/deps" CACHE PATH "PCSX2 Windows dependency bundle")
if(NOT EXISTS "${KZGS_DEPS_DIR}/include/zstd.h")
    message(FATAL_ERROR "PCSX2 dependency bundle not found in ${KZGS_DEPS_DIR}")
endif()
set(KZGS_BUILD_TEST OFF CACHE BOOL "" FORCE)
set(KZGS_BUILD_TOOLS OFF CACHE BOOL "Build kzgs debug tools (kzgs_replay)")
add_subdirectory(external/kzgs)
# raylib before kzgs (as K2): kzgs pulls in winmm.lib, whose PlaySound import would otherwise win over raylib's.
target_link_libraries(kessen1 PRIVATE raylib kzgs)
kzgs_stage_resources(kessen1)

# PCSX2's SPU2: kzspu2, from the same PCSX2 tree. Same /arch as kzgs.
set(KZSPU2_PCSX2_DIR "${KZVU_PCSX2_DIR}" CACHE PATH "PCSX2 source tree for kzspu2")
set(KZ_ARCH_FLAG "/arch:AVX2")
set(KZSPU2_BUILD_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory(external/kzspu2)
target_link_libraries(kessen1 PRIVATE kzspu2 ps2_iop)

# FFmpeg runtime DLLs (movie playback) next to the exe, the same way the toolkit stages its runner.
ps2x_stage_ffmpeg_runtime_dlls(kessen1)
target_link_libraries(kessen1 PRIVATE ffmpeg)
