# re-silver-setup.exe: Setup für Tester ohne Build (docs/installer.md). Bringt silver.exe als re-silver.exe mit
# (RCDATA), keine Spieldateien. Gleiche XP-Bauweise wie die Engine (v141_xp, statische Runtime).
set(SILVER_VERSION "dev" CACHE STRING "Versionsnummer in Setup und Apps-Eintrag (tools/build.py --version)")

# Prüfung der Spielfassung, für Setup, Launcher und silver_test (tests/test_game_check.cpp).
add_library(silver_setup_check STATIC game_check.cpp game_check.h log_head.cpp log_head.h)
target_compile_definitions(silver_setup_check PRIVATE SILVER_VERSION="${SILVER_VERSION}")
target_include_directories(silver_setup_check PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
if(NOT WIN32)
  target_sources(silver_setup_check PRIVATE sha256.cpp sha256.h)
  target_link_libraries(silver_setup_check PRIVATE anvil::launcher_ui)  # UTF-8, ci_path
  return()  # macOS and Linux need only the check of the game folder, for the launcher
endif()
target_sources(silver_setup_check PRIVATE self_delete.cpp self_delete.h)
target_link_libraries(silver_setup_check PUBLIC advapi32 PRIVATE anvil::core)

file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc"
     CONTENT "2000 RCDATA \"$<TARGET_FILE:silver>\"\n2001 RCDATA \"$<TARGET_FILE:re_silver_launcher>\"\n2002 RCDATA \"${PROJECT_SOURCE_DIR}/LICENSE\"\n2003 RCDATA \"${PROJECT_SOURCE_DIR}/NOTICE\"\n")
# Das Manifest steht schon in der .rc; als Quelle bettete Ninja (tools/check.py) es ein zweites Mal ein (CVT1100).
set_source_files_properties(setup.manifest PROPERTIES HEADER_FILE_ONLY ON)
add_executable(re_silver_setup WIN32 setup.cpp setup.rc resource.h setup.manifest
               "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc")
add_dependencies(re_silver_setup silver re_silver_launcher)
set_target_properties(re_silver_setup PROPERTIES OUTPUT_NAME re-silver-setup
                      LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /MANIFEST:NO /ENTRY:wWinMainCRTStartup")
target_compile_definitions(re_silver_setup PRIVATE UNICODE _UNICODE RESILVER_VERSION="${SILVER_VERSION}")
target_include_directories(re_silver_setup PRIVATE ${CMAKE_SOURCE_DIR}/engine)  # platform/quiet.h
target_link_libraries(re_silver_setup PRIVATE silver_setup_check anvil::core shell32 ole32 user32)
