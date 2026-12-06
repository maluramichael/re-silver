# Ein Testprogramm aus allen tests/*.cpp. Jede Datei registriert ihre Fälle mit SILVER_TEST (check.h).
file(GLOB SILVER_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(silver_test ${SILVER_TEST_SOURCES})
target_link_libraries(silver_test PRIVATE silver_engine silver_setup_check silver_launcher_logic)
# Konsolenprogramm, Subsystem-Version 5.01 für XP.
set_target_properties(silver_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
