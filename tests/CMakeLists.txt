# Ein Testprogramm aus allen tests/*.cpp. Jede Datei registriert ihre Fälle mit SILVER_TEST (check.h).
file(GLOB SILVER_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(silver_test ${SILVER_TEST_SOURCES})
target_link_libraries(silver_test PRIVATE silver_engine silver_setup_check silver_launcher_logic)
# test_launcher liest die Parser in app/, engine/game/settings.cpp und launcher/ aus den Quellen.
target_compile_definitions(silver_test PRIVATE SILVER_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(silver_test PRIVATE shell32)
# Konsolenprogramm, Subsystem-Version 5.01 für XP.
set_target_properties(silver_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
# main() des Testrahmens aus common/: Pflichtdatei fixed.pal, Vorgabe für den Spielordner ist der aktuelle Ordner.
re_test_main(silver_test SILVER fixed.pal .)
