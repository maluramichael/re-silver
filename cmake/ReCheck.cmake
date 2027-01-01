# Prüf-Builds für tools/check.py (HANDBUCH.md Abschnitt 26). Vorlage: re-playbook/templates/cmake/ReCheck.cmake.
# Einbinden nach project() und NACH den eigenen Compiler-Einstellungen, vor add_subdirectory:
#   include(cmake/ReCheck.cmake)
# Der Wächter auf das Toolset (v141_xp, 32 Bit; Abschnitt 1) muss die Prüf-Builds durchlassen:
#   if(NOT RE_CHECK AND NOT ...) message(FATAL_ERROR ...)
# RE_CHECK steht beim ersten Lauf schon im Cache, weil check.py es mit -D übergibt.
# Setzt ein Ziel selbst RUNTIME_OUTPUT_DIRECTORY, gewinnt die Zieleigenschaft und TEST_EXE in check.py zeigt ins
# Leere: dort in Prüf-Builds (if(RE_CHECK)) weglassen.
# Ninja bettet eine als Quelle gelistete .manifest, die auch in der .rc steht, doppelt ein (CVT1100):
#   set_source_files_properties(x.manifest PROPERTIES HEADER_FILE_ONLY ON)
set(RE_CHECK "" CACHE STRING "leer (normaler Build), asan oder leak; nur über tools/check.py")
if(RE_CHECK)
  set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
  # Alle Exes nebeneinander: Tests suchen Launcher neben sich und Repo-Dateien relativ zur Exe.
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/.local/bin-${RE_CHECK}")
  add_compile_definitions(_WINSOCK_DEPRECATED_NO_WARNINGS)  # v143 unter /WX: C4996 für gethostbyname
  if(RE_CHECK STREQUAL "asan")
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
    # Nur für C und C++: ml (MASM) bricht an den Schaltern mit A4018 ab.
    add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:/fsanitize=address;/Zi>")
    # LARGEADDRESSAWARE: x86 mit eingeblendeten Spieldaten geht sonst unter ASan der Adressraum aus.
    add_link_options(/INCREMENTAL:NO /DEBUG /LARGEADDRESSAWARE)
  elseif(RE_CHECK STREQUAL "leak")
    # Debug-Heap der CRT (anvil include/re/leak_check.h). Verträgt sich nicht mit ASan, deshalb ein eigener Build.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDebug")
  else()
    message(FATAL_ERROR "RE_CHECK muss asan oder leak sein, nicht '${RE_CHECK}'")
  endif()
endif()
