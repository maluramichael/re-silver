# macOS-Gegenstück zu common/ (re-playbook common/ ist Windows-only, die Kopie bleibt unverändert, Hashes in
# common/MANIFEST): dieselben Namen und Schnittstellen (re/log.h, re/test.h), Umsetzung mit POSIX. Gleiche Header,
# deshalb ändert sich im Spielcode nichts. Vorschlag zur Übernahme in common/ steht im Playbook-Eingang.
add_library(re_common STATIC re_log.cpp)
# Zuerst das macOS-Verzeichnis (re/mem_limit.h als Stub), dann die gemeinsamen Header.
target_include_directories(re_common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/common/include)

# Testrahmen wie common/src/test_main.cpp (re_test_main), ohne Job-Object, Fehlerdialoge und Leckprüfung der Windows-CRT.
function(re_test_main target name data_file)
  target_sources(${target} PRIVATE ${CMAKE_SOURCE_DIR}/platform/macos/test_main.cpp)
  target_include_directories(${target} PRIVATE ${CMAKE_SOURCE_DIR}/platform/macos/include ${CMAKE_SOURCE_DIR}/common/include)
  target_compile_definitions(${target} PRIVATE RE_TEST_NAME="${name}" RE_TEST_DATA_FILE="${data_file}")
  if(ARGC GREATER 3)
    target_compile_definitions(${target} PRIVATE RE_TEST_DATA_DIR="${ARGV3}")
  endif()
endfunction()
