# Alle Quellen unter app/ per Glob (wie engine/): parallele Zweige ergänzen Ansichten, ohne sich in einer
# gemeinsamen Dateiliste zu stoßen.
file(GLOB SILVER_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
file(GLOB SILVER_ROUTES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/playthrough/*.route)
if(WIN32)
  # Routen des Durchspiel-Laufs als Ressourcen (route_<abschnitt>) für silver.exe -showcase (app/showcase.cpp): so laufen
  # sie auch aus dem Setup-Install. Der Test liest dieselben Dateien aus den Quellen.
  set(routes_rc "")
  foreach(route ${SILVER_ROUTES})
      get_filename_component(name ${route} NAME_WE)
      string(APPEND routes_rc "route_${name} RCDATA \"${route}\"\n")
  endforeach()
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/routes.rc.new "${routes_rc}")
  configure_file(${CMAKE_CURRENT_BINARY_DIR}/routes.rc.new ${CMAKE_CURRENT_BINARY_DIR}/routes.rc COPYONLY)
  set_source_files_properties(${CMAKE_CURRENT_BINARY_DIR}/routes.rc PROPERTIES OBJECT_DEPENDS "${SILVER_ROUTES}")
  add_executable(silver WIN32 ${SILVER_APP_SOURCES} silver.rc ${CMAKE_CURRENT_BINARY_DIR}/routes.rc utf8.manifest)
  target_link_libraries(silver PRIVATE silver_engine silver_setup_check)  # GOG-Ordner für Start ohne -data, Kopf von silver.log
  set_target_properties(silver PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
else()
  # macOS: Routen als Dateien neben dem Programm (routes/<abschnitt>.route), showcase.cpp liest sie von dort.
  add_executable(silver ${SILVER_APP_SOURCES})
  target_link_libraries(silver PRIVATE silver_engine silver_setup_check)  # head of silver.log
  add_custom_command(TARGET silver POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:silver>/routes
    COMMAND ${CMAKE_COMMAND} -E copy ${SILVER_ROUTES} $<TARGET_FILE_DIR:silver>/routes)
endif()
re_reserve_windows_names(silver)
