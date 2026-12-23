# Stops the Mac build at code that otherwise only the Windows CI rejects (PLY-5984). MSVC builds stay as they are.
# Template: re-playbook/templates/cmake/ReWarnings.cmake, copied unchanged. Include it after FetchContent_MakeAvailable
# and before add_subdirectory, so that it covers our own code only:
#   include(cmake/ReWarnings.cmake)
# and in tests/ and app/, for each program:
#   re_reserve_windows_names(<target>)
#
# Clang reports int to float in arithmetic too (x * 0.5f with an int x), which MSVC accepts. A game with many such
# places sets RE_ALLOW_INT_TO_FLOAT before the include and leaves that one conversion to the CI.
# Not covered: a conversion inside a header of the standard library, such as {{0, 100}} for a vector of
# pair<float, float>. MSVC reports it (C4244), clang is silent about system headers.
if(NOT MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(
    -Werror=shadow                     # C4456 to C4459
    -Werror=float-conversion           # C4244: float to int
    -Werror=implicit-float-conversion  # C4244, C4305: double to float, int to float
    -Werror=implicit-int-conversion    # C4244: int to short or char
    -Wno-shorten-64-to-32              # part of it, but size_t has 32 bits on Windows
    --system-header-prefix=re/)        # headers of anvil: it sets its own warnings
  if(RE_ALLOW_INT_TO_FLOAT)
    add_compile_options(-Wno-implicit-int-float-conversion)
  endif()
endif()

# windows.h defines near and far as nothing: a variable of that name then fails here too. Not for the engine library:
# nearly none of its files includes windows.h.
function(re_reserve_windows_names target)
  if(NOT MSVC)
    target_compile_definitions(${target} PRIVATE near= far=)
  endif()
endfunction()
