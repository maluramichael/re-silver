# Lua 5.4.9 als Quelltext (Lizenz: LICENSE hier; jedes Projekt, das re_lua_host linkt, nennt sie in NOTICE oder THIRD_PARTY.md). Reines C, unverändert aus dem Tarball von lua.org;
# nur der Rumpf der Bibliothek: ohne lua.c, luac.c, linit.c (eigener Aufbau in lua_host.cpp), liolib.c, loslib.c,
# loadlib.c, ldblib.c. Die gesperrten Bibliotheken (io, os, package, debug) sind damit nicht einmal gelinkt.
enable_language(C)
file(GLOB RE_LUA_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.c)
add_library(re_lua STATIC ${RE_LUA_SOURCES})
target_include_directories(re_lua PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Konfiguration ohne Änderung am Quelltext: re_lua_user.h pinnt Zufallsquellen (Hash-Saat, Pivot von table.sort).
target_compile_definitions(re_lua PRIVATE "LUA_USER_H=\"re_lua_user.h\"")
# /W4 /WX gilt für den eigenen Code. Hier, nur für diesen Fremdcode, aus: Lua meldet unter /W4 Warnungen, die wir
# nicht beheben (kein Eingriff in den Fremdcode). Die globalen Schalter kommen aus dem Wurzel-CMakeLists; die für C++
# gedachten (/EHsc, /Zc:...) gelten für C nicht.
get_directory_property(RE_LUA_OPTIONS COMPILE_OPTIONS)
list(REMOVE_ITEM RE_LUA_OPTIONS /W4 /WX /EHsc /Zc:threadSafeInit- /Zc:__cplusplus)
set_directory_properties(PROPERTIES COMPILE_OPTIONS "${RE_LUA_OPTIONS}")
target_compile_options(re_lua PRIVATE /w)
