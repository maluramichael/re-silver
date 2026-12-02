add_executable(silver WIN32 main.cpp model_view.cpp model_view.h room_overlay.cpp room_overlay.h script_trace.cpp
                             script_trace.h audio_preview.cpp audio_preview.h video_view.cpp video_view.h
                             room_scene_view.cpp room_scene_view.h ui_views.cpp ui_views.h nav_view.cpp nav_view.h
                             game_app.cpp game_app.h
                             game_dialog.cpp game_dialog.h)
target_link_libraries(silver PRIVATE silver_engine)
set_target_properties(silver PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
