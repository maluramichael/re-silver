# Alle Quellen unter engine/ per Glob: parallele Arbeit an Modulen braucht keine gemeinsame Dateiliste.
file(GLOB_RECURSE SILVER_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
# Pro Plattform genau eine Umsetzung von Fenster, Ton und Dateisystem (Aufbau: engine/platform/os.h).
if(WIN32)
  list(FILTER SILVER_ENGINE_SOURCES EXCLUDE REGEX "(_sdl|_posix)\\.(cpp|h)$")
else()
  list(FILTER SILVER_ENGINE_SOURCES EXCLUDE REGEX "(/window|_win32)\\.cpp$")
endif()
add_library(silver_engine STATIC ${SILVER_ENGINE_SOURCES})
target_include_directories(silver_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# anvil::core: gemeinsamer Code der Nachbauten (Log, Testrahmen, Skalierung, Tastencodes; FetchContent im Wurzel-CMakeLists).
target_link_libraries(silver_engine PUBLIC anvil::core)
# anvil::lua: Lua 5.4 und Mod-Manifest für die Mods (engine/mods, docs/modding.md). Nur hier gebaut, wo es gebraucht wird;
# die Lua-Lizenz (MIT) steht in NOTICE und THIRD_PARTY.md.
target_link_libraries(silver_engine PRIVATE anvil::lua)
# anvil::audio: WAV (re/wave.h), software mixer (re/mixer.h), film sound (re/pcm_feed.h). PUBLIC: audio/sound_category.h includes it.
target_link_libraries(silver_engine PUBLIC anvil::audio)
# anvil::video: the picture and sound of Smacker films (re/smacker.h). PUBLIC: video/smacker_frame.h includes it.
target_link_libraries(silver_engine PUBLIC anvil::video)
# Theora decoder for the movies (root CMakeLists.txt). PUBLIC: video/theora_film.h includes its headers.
target_link_libraries(silver_engine PUBLIC silver_theora)
if(WIN32)
  # gdi32/user32: Fenster und Bildausgabe per StretchDIBits (engine/platform/present_gdi_win32.cpp), auf jedem XP vorhanden.
  target_link_libraries(silver_engine PUBLIC gdi32 user32)
  # anvil::win32: sound output (re/audio_output.h) on DirectSound 8, on every XP SP3.
  target_link_libraries(silver_engine PUBLIC anvil::win32)
  # ws2_32: Winsock 2 for co-op (engine/net), on every XP.
  target_link_libraries(silver_engine PUBLIC ws2_32)
else()
  # macOS: Fenster, Eingabe und Ton über anvil::sdl (window_sdl.cpp als dünner Adapter, re/audio_output.h), das
  # SDL2 aus Homebrew (Paket sdl2) einbindet.
  target_link_libraries(silver_engine PUBLIC anvil::sdl)
endif()
