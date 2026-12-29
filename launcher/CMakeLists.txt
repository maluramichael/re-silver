# re-silver-launcher (.exe on Windows), on every system: the launcher of anvil (design "title picture") with the settings and switches of this game
# (docs/launcher.md). What it declares is a library, so that silver_test checks it without a window.
add_library(silver_launcher STATIC silver_launcher.cpp silver_launcher.h)
target_include_directories(silver_launcher PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(silver_launcher PUBLIC anvil::launcher_ui silver_engine silver_setup_check)
if(WIN32)
  target_link_libraries(silver_launcher PUBLIC user32)
elseif(APPLE)
  target_link_libraries(silver_launcher PRIVATE "-framework CoreGraphics" "-framework CoreFoundation")  # screen sizes
else()
  target_link_libraries(silver_launcher PRIVATE anvil::sdl)  # screen sizes
endif()
target_compile_definitions(silver_launcher PRIVATE SILVER_VERSION="${SILVER_VERSION}")
anvil_embed(silver_launcher silver_title art/title.png)
anvil_embed(silver_launcher silver_lettering art/lettering.png)
anvil_embed(silver_launcher silver_spine art/spine.png)
anvil_embed(silver_launcher silver_icon ${PROJECT_SOURCE_DIR}/docs/images/icon.png)

# Das Manifest steht schon in der .rc; als Quelle bettete Ninja (tools/check.py) es ein zweites Mal ein (CVT1100).
set_source_files_properties(launcher.manifest PROPERTIES HEADER_FILE_ONLY ON)
add_executable(re_silver_launcher WIN32 main.cpp launcher.rc launcher.manifest)
set_target_properties(re_silver_launcher PROPERTIES OUTPUT_NAME re-silver-launcher)
if(WIN32)
  set_target_properties(re_silver_launcher PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /MANIFEST:NO")
endif()
target_link_libraries(re_silver_launcher PRIVATE silver_launcher)
