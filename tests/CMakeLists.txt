# Ein Testprogramm aus allen tests/*.cpp. Jede Datei registriert ihre Fälle mit SILVER_TEST (check.h).
file(GLOB SILVER_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
if(NOT WIN32)
  # Nur unter Windows prüfbar: Fenster per GDI und Fensternachrichten, Launcher, Setup, Job-Object. (Die SDL-Tastenbelegung prüft anvil.)
  list(FILTER SILVER_TEST_SOURCES EXCLUDE REGEX "/test_(display|launcher|launcher_layout|setup|mem_limit|menu_window|unicode_path)\\.cpp$")
endif()
add_executable(silver_test ${SILVER_TEST_SOURCES})
target_link_libraries(silver_test PRIVATE silver_engine)
# test_launcher liest die Parser in app/, engine/game/settings.cpp und launcher/ aus den Quellen.
target_compile_definitions(silver_test PRIVATE SILVER_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
if(WIN32)
  target_link_libraries(silver_test PRIVATE silver_setup_check silver_launcher_logic shell32)
  add_dependencies(silver_test re_silver_launcher)  # test_launcher_layout starts it
  # Same code page as the game, so the path tests see what the game sees.
  target_sources(silver_test PRIVATE ${CMAKE_SOURCE_DIR}/app/utf8.manifest)
  # Konsolenprogramm, Subsystem-Version 5.01 für XP.
  set_target_properties(silver_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
endif()
# main() des Testrahmens aus anvil (Windows- oder POSIX-Rahmen je Plattform): Pflichtdatei fixed.pal, Vorgabe für den
# Spielordner ist der aktuelle Ordner.
re_test_main(silver_test SILVER fixed.pal .)
re_reserve_windows_names(silver_test)
