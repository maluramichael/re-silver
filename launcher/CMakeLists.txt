# re-silver-launcher.exe: Haken und Felder für alle Einstellungen und Startschalter (docs/launcher.md).
# Die Logik (Kommandozeile aus den Schaltern) ist eine eigene Bibliothek, damit silver_test sie prüft.
add_library(silver_launcher_logic STATIC launcher_logic.cpp launcher_logic.h)
target_include_directories(silver_launcher_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(silver_launcher_logic PUBLIC shell32 silver_setup_check)  # CommandLineToArgvW, make_unicode_ini

# Das Manifest steht schon in der .rc; als Quelle bettete Ninja (tools/check.ps1) es ein zweites Mal ein (CVT1100).
set_source_files_properties(launcher.manifest PROPERTIES HEADER_FILE_ONLY ON)
add_executable(re_silver_launcher WIN32 launcher.cpp mods_tab.cpp mods_tab.h launcher.rc launcher.manifest)
set_target_properties(re_silver_launcher PROPERTIES OUTPUT_NAME re-silver-launcher
                      LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /MANIFEST:NO /ENTRY:wWinMainCRTStartup")
target_compile_definitions(re_silver_launcher PRIVATE UNICODE _UNICODE)
target_link_libraries(re_silver_launcher PRIVATE silver_engine silver_setup_check silver_launcher_logic comctl32 shell32 ole32
                      user32 gdi32)
