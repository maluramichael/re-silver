# Gemeinsamer Code (re-playbook common/, HANDBUCH.md Abschnitt 27). Einbinden mit add_subdirectory(common).
add_library(re_common STATIC src/log.cpp)
target_include_directories(re_common PUBLIC include)
target_compile_definitions(re_common PRIVATE _CRT_SECURE_NO_WARNINGS)  # fopen, getenv

# Lua-Host für Mods (HANDBUCH.md Abschnitt 36): target_link_libraries(<ziel> PRIVATE re_lua_host). Ohne das wird
# weder Lua noch der Host gebaut (EXCLUDE_FROM_ALL). Wer linkt, nennt die Lua-Lizenz (third_party/lua/LICENSE) in NOTICE
# oder THIRD_PARTY.md.
add_subdirectory(third_party/lua EXCLUDE_FROM_ALL)
add_library(re_lua_host STATIC EXCLUDE_FROM_ALL src/lua_host.cpp src/mod_manifest.cpp)
target_include_directories(re_lua_host PUBLIC include)
target_link_libraries(re_lua_host PRIVATE re_lua)

# Lobby-Kern (HANDBUCH.md Abschnitt 40): re/lobby.h und re/lobby_server.h, das Spiel liefert nur sein Protokoll.
# Unter Linux ohne CMake: src/lobby_server.cpp mit -I<common>/include ins Makefile des Servers.
add_library(re_lobby STATIC EXCLUDE_FROM_ALL src/lobby_server.cpp)
target_include_directories(re_lobby PUBLIC include)
target_compile_definitions(re_lobby PRIVATE _CRT_SECURE_NO_WARNINGS)  # getenv
if(WIN32)
  target_link_libraries(re_lobby PUBLIC ws2_32)
endif()

# Testrahmen an ein Testprogramm hängen:  re_test_main(sacred_test SACRED PAK/texture.pak [datenordner])
function(re_test_main target name data_file)
  target_sources(${target} PRIVATE ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/test_main.cpp)
  target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/include)
  target_compile_definitions(${target} PRIVATE RE_TEST_NAME="${name}" RE_TEST_DATA_FILE="${data_file}"
    _CRT_SECURE_NO_WARNINGS)
  if(ARGC GREATER 3)
    target_compile_definitions(${target} PRIVATE RE_TEST_DATA_DIR="${ARGV3}")
  endif()
endfunction()
