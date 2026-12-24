# Prüf-Builds für tools/check.ps1 (HANDBUCH.md Abschnitt 26). Vorlage: re-playbook/templates/cmake/ReCheck.cmake.
# Einbinden nach project() und NACH den eigenen Compiler-Einstellungen, vor add_subdirectory:
#   include(cmake/ReCheck.cmake)
# Der Wächter auf das Toolset (v141_xp, 32 Bit; Abschnitt 1) muss die Prüf-Builds durchlassen:
#   if(NOT RE_CHECK AND NOT ...) message(FATAL_ERROR ...)
# RE_CHECK steht beim ersten Lauf schon im Cache, weil check.ps1 es mit -D übergibt.
# Ninja bettet eine als Quelle gelistete .manifest, die auch in der .rc steht, doppelt ein (CVT1100):
#   set_source_files_properties(x.manifest PROPERTIES HEADER_FILE_ONLY ON)
set(RE_CHECK "" CACHE STRING "leer (normaler Build), asan oder leak; nur über tools/check.ps1")
if(RE_CHECK)
  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
  # Debug info inside the .obj (/Z7) instead of a shared .pdb (/Zi): only then sccache can cache the compile.
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT Embedded)  # CMake policy CMP0141 NEW
  foreach(re_lang C CXX)                             # CMP0141 OLD: /Zi is part of the default flags
    foreach(re_config DEBUG RELWITHDEBINFO)
      string(REGEX REPLACE "[/-]Z[iI]" "/Z7" CMAKE_${re_lang}_FLAGS_${re_config} "${CMAKE_${re_lang}_FLAGS_${re_config}}")
    endforeach()
  endforeach()
  # Alle Exes nebeneinander: Tests suchen Launcher neben sich und Repo-Dateien relativ zur Exe.
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/.local/bin-${RE_CHECK}")
  add_compile_definitions(_WINSOCK_DEPRECATED_NO_WARNINGS)  # v143 unter /WX: C4996 für gethostbyname
  if(RE_CHECK STREQUAL "asan")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
    # Nur für C und C++: ml (MASM) bricht an den Schaltern mit A4018 ab.
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:/fsanitize=address;/Z7>")
    # LARGEADDRESSAWARE: x86 mit eingeblendeten Spieldaten geht sonst unter ASan der Adressraum aus.
    add_link_options(/INCREMENTAL:NO /DEBUG /LARGEADDRESSAWARE)
  elseif(RE_CHECK STREQUAL "leak")
    # Debug-Heap der CRT (anvil include/re/leak_check.h). Verträgt sich nicht mit ASan, deshalb ein eigener Build.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDebug")
  else()
    message(FATAL_ERROR "RE_CHECK muss asan oder leak sein, nicht '${RE_CHECK}'")
  endif()
endif()
