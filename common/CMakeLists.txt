# Gemeinsamer Code (re-playbook common/, HANDBUCH.md Abschnitt 27). Einbinden mit add_subdirectory(common).
add_library(re_common STATIC src/log.cpp)
target_include_directories(re_common PUBLIC include)
target_compile_definitions(re_common PRIVATE _CRT_SECURE_NO_WARNINGS)  # fopen, getenv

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
