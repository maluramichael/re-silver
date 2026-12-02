add_executable(silver WIN32 main.cpp room_overlay.cpp room_overlay.h)
target_link_libraries(silver PRIVATE silver_engine)
set_target_properties(silver PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
