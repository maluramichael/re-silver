# Silver-Engine für Windows XP. Bauen: pwsh -File tools/build.ps1
# Visual Studio 2022 mit Toolset v141_xp (C++17, Windows SDK 7.1A, XP SP3 als Mindestversion), Aufbau wie re-gruntz.
cmake_minimum_required(VERSION 3.20)
project(silver LANGUAGES CXX)

# Windows: nur mit dem XP-Toolset (tools/build.ps1). Die Prüf-Builds von tools/check.ps1 (RE_CHECK, Ninja mit v143,
# 32 Bit) sind ausgenommen. macOS (Apple Silicon) baut nativ mit clang und SDL2 (tools/build-mac.sh, docs/macos.md).
if(WIN32 AND NOT RE_CHECK AND (NOT CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4))
  message(FATAL_ERROR "Nur mit -A Win32 -T v141_xp konfigurieren (tools/build.ps1)")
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
  # clang auf macOS: keine FMA-Zusammenfassung, damit Gleitkommarechnung wie unter MSVC x86 bleibt (Koop-Gleichlauf).
  add_compile_options(-ffp-contract=off)
endif()
# XP verlangt Subsystem-Version 5.01 im PE-Kopf, gesetzt je Ziel (app/, tests/).
include(cmake/ReCheck.cmake)  # nach den eigenen Einstellungen: ASan- und Leck-Build überschreiben die Runtime

# Gemeinsamer Code der Nachbauten: anvil (https://github.com/maluramichael/anvil), immer auf einem festen Tag, nie auf
# master. Tag anheben: uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "<Bau und Tests>" (macOS:
# sh tools/build-mac.sh -t, Windows: pwsh -File tools/build.ps1; das Spiel hat kein ctest). Lokal live gegen einen
# Checkout: -DFETCHCONTENT_SOURCE_DIR_ANVIL=<pfad>. Ziele: anvil::core (Log, Testrahmen, Skalierung), anvil::lobby, anvil::lua,
# anvil::sdl (Fenster, Ton, Tasten; nur außerhalb von Windows).
include(FetchContent)
FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.1.0)
set(ANVIL_BUILD_TESTS OFF)
if(NOT WIN32)
  set(ANVIL_SDL ON)
endif()
FetchContent_MakeAvailable(anvil)

# Warnungen nur für den eigenen Code (add_compile_options gilt für alles, was danach angelegt wird).
if(MSVC)
  add_compile_options(/W4 /WX)
else()
  add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

add_subdirectory(engine)
add_subdirectory(app)
if(WIN32)
  add_subdirectory(setup)
  add_subdirectory(launcher)
endif()
add_subdirectory(tests)
