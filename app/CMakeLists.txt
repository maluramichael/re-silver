# Alle Quellen unter app/ per Glob (wie engine/): parallele Zweige ergänzen Ansichten, ohne sich in einer
# gemeinsamen Dateiliste zu stoßen.
file(GLOB SILVER_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(silver WIN32 ${SILVER_APP_SOURCES} silver.rc)
target_link_libraries(silver PRIVATE silver_engine)
set_target_properties(silver PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
