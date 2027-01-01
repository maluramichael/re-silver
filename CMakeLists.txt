# Silver-Engine für Windows XP. Bauen: uv run --no-project python -I tools/build.py
# Visual Studio 2022 mit Toolset v141_xp (C++17, Windows SDK 7.1A, XP SP3 als Mindestversion), Aufbau wie re-gruntz.
cmake_minimum_required(VERSION 3.20)
project(silver VERSION 0.18.0 LANGUAGES C CXX)

# Windows: nur mit dem XP-Toolset (tools/build.py). Die Prüf-Builds von tools/check.py (RE_CHECK, Ninja mit v143,
# 32 Bit) sind ausgenommen. macOS (Apple Silicon) baut nativ mit clang und SDL2 (tools/build-mac.sh, docs/macos.md),
# Linux ebenso (tools/build-linux.sh, docs/linux.md).
if(WIN32 AND NOT RE_CHECK AND (NOT CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4))
  message(FATAL_ERROR "Nur mit -A Win32 -T v141_xp konfigurieren (tools/build.py)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  # Statische Runtime: auf XP liegt keine passende VC-Runtime bereit.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

  # /Zc:threadSafeInit-: thread-sichere statische Initialisierung braucht TLS-Aufrufe, die XP nicht kennt.
  # /W4 /WX stehen weiter unten, nach anvil: sie gelten nur für den eigenen Code, anvil setzt seine Warnungen selbst.
  add_compile_options(/utf-8 /EHsc /Zc:threadSafeInit- /Zc:__cplusplus)
  add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0501 WINVER=0x0501 _CRT_SECURE_NO_WARNINGS)
else()
  # clang auf macOS und Linux: keine FMA-Zusammenfassung, damit Gleitkommarechnung wie unter MSVC x86 bleibt (Koop-Gleichlauf).
  add_compile_options(-ffp-contract=off)
endif()
# XP verlangt Subsystem-Version 5.01 im PE-Kopf, gesetzt je Ziel (app/, tests/).
include(cmake/ReCheck.cmake)  # nach den eigenen Einstellungen: ASan- und Leck-Build überschreiben die Runtime

# Gemeinsamer Code der Nachbauten: anvil (https://github.com/maluramichael/anvil), immer auf einem festen Tag, nie auf
# master. Tag anheben: uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "<Bau und Tests>" (macOS:
# sh tools/build-mac.sh -t, Windows: uv run --no-project python -I tools/build.py; das Spiel hat kein ctest). Lokal live gegen einen
# Checkout: -DFETCHCONTENT_SOURCE_DIR_ANVIL=<pfad>. Ziele: anvil::core (Log, Testrahmen, Skalierung), anvil::lobby, anvil::lua,
# anvil::sdl (Fenster, Ton, Tasten; nur außerhalb von Windows), anvil::win32 (Fenster, Bildausgabe, Ton; nur Windows).
include(FetchContent)
FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.55.1)
set(ANVIL_BUILD_TESTS OFF)
if(NOT WIN32)
  set(ANVIL_SDL ON)
endif()
FetchContent_MakeAvailable(anvil)

# Theora decoder for the .ogv movies the GOG releases ship (engine/video/theora_film.h). Only the decoder sources of
# libtheora 1.2.0 and the page/packet layer of libogg 1.3.6 (both BSD-3-Clause, NOTICE), pinned to the release
# commits; their own build files are not used (SOURCE_SUBDIR names a folder that does not exist).
FetchContent_Declare(ogg GIT_REPOSITORY https://github.com/xiph/ogg.git
  GIT_TAG be05b13e98b048f0b5a0f5fa8ce514d56db5f822 SOURCE_SUBDIR no-cmake)
FetchContent_Declare(theora GIT_REPOSITORY https://github.com/xiph/theora.git
  GIT_TAG 8e4808736e9c181b971306cc3f05df9e61354004 SOURCE_SUBDIR no-cmake)
FetchContent_MakeAvailable(ogg theora)
set(THEORA_DECODER_SOURCES bitpack decinfo decode dequant fragment huffdec idct info internal quant state)
list(TRANSFORM THEORA_DECODER_SOURCES PREPEND ${theora_SOURCE_DIR}/lib/)
list(TRANSFORM THEORA_DECODER_SOURCES APPEND .c)
# ogg/os_types.h takes the integer types from a header that the build of libogg writes, except on Windows and macOS.
if(NOT WIN32 AND NOT APPLE)
  file(WRITE ${CMAKE_BINARY_DIR}/ogg_config/ogg/config_types.h "#pragma once
#include <stdint.h>
typedef int16_t ogg_int16_t;
typedef uint16_t ogg_uint16_t;
typedef int32_t ogg_int32_t;
typedef uint32_t ogg_uint32_t;
typedef int64_t ogg_int64_t;
typedef uint64_t ogg_uint64_t;
")
endif()
add_library(silver_theora STATIC ${ogg_SOURCE_DIR}/src/framing.c ${THEORA_DECODER_SOURCES})
target_include_directories(silver_theora SYSTEM PUBLIC ${ogg_SOURCE_DIR}/include ${theora_SOURCE_DIR}/include
                           ${CMAKE_BINARY_DIR}/ogg_config)

# libogg adds 0 to a null pointer before the first byte arrives: harmless, and not our code (job "sanitizers").
if(NOT MSVC)
  target_compile_options(silver_theora PRIVATE -fno-sanitize=pointer-overflow)
endif()

# Warnungen nur für den eigenen Code (add_compile_options gilt für alles, was danach angelegt wird).
if(MSVC)
  add_compile_options(/W4 /WX)
else()
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# Errors of MSVC that clang reports only on request.
set(RE_ALLOW_INT_TO_FLOAT ON)  # many old places in arithmetic, MSVC accepts them
include(cmake/ReWarnings.cmake)

add_subdirectory(engine)
add_subdirectory(app)
add_subdirectory(setup)  # outside Windows only the check of the game folder
add_subdirectory(launcher)
add_subdirectory(tests)
