# The Windows installer packs the engine, launcher and licences, with game data supplied by the player.
set(SILVER_VERSION "dev" CACHE STRING "Version shown in Setup and the Apps entry (tools/build.py --version)")

# Game edition check, shared by the engine, launcher, installer and tests on every platform.
add_library(silver_setup_check STATIC game_check.cpp game_check.h log_head.cpp log_head.h)
target_compile_definitions(silver_setup_check PRIVATE SILVER_VERSION="${SILVER_VERSION}")
target_include_directories(silver_setup_check PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(silver_setup_check PRIVATE ${PROJECT_SOURCE_DIR}/engine)
target_link_libraries(silver_setup_check PRIVATE anvil::core)
if(NOT WIN32)
  target_link_libraries(silver_setup_check PRIVATE anvil::launcher_ui)  # log_head.cpp: next_utf8
  return()
endif()
target_link_libraries(silver_setup_check PRIVATE advapi32)

anvil_add_setup(re_silver_setup NAME re-silver VERSION ${SILVER_VERSION}
  ENGINE silver ENGINE_NAME re-silver.exe
  LAUNCHER re_silver_launcher LAUNCHER_NAME re-silver-launcher.exe
  FILES "${PROJECT_SOURCE_DIR}/LICENSE=LICENSE.txt" "${PROJECT_SOURCE_DIR}/NOTICE=NOTICE.txt"
  ICON ../app/silver.ico SOURCES setup.cpp)
target_link_libraries(re_silver_setup PRIVATE silver_setup_check)
