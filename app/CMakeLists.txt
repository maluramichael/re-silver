add_executable(silver WIN32 main.cpp model_view.cpp model_view.h room_overlay.cpp room_overlay.h nav_view.cpp nav_view.h)
target_link_libraries(silver PRIVATE silver_engine)
set_target_properties(silver PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
