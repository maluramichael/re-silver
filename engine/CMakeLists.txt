# Alle Quellen unter engine/ per Glob: parallele Arbeit an Modulen braucht keine gemeinsame Dateiliste.
file(GLOB_RECURSE SILVER_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_library(silver_engine STATIC ${SILVER_ENGINE_SOURCES})
target_include_directories(silver_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# re/timeline.h: gemeinsamer Code der Nachbauten, unveränderte Kopie aus re-playbook common/ (MIT).
target_include_directories(silver_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/../common/include)
# gdi32/user32: Fenster und Bildausgabe per StretchDIBits (engine/platform/window.cpp), auf jedem XP vorhanden.
target_link_libraries(silver_engine PUBLIC gdi32 user32)
# dsound: Tonausgabe (engine/audio/audio_device.cpp, DirectSoundCreate8), auf XP SP3 vorhanden.
target_link_libraries(silver_engine PUBLIC dsound)
