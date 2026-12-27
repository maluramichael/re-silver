# Stops the Mac build at code that otherwise only the Windows CI rejects (PLY-5984, PLY-6077). MSVC builds stay as they are.
# Template: re-playbook/templates/cmake/ReWarnings.cmake, copied unchanged, lambda_constexpr.py beside it. Include it
# after FetchContent_MakeAvailable and before add_subdirectory, so that it covers our own code only:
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
    -Werror=shorten-64-to-32           # C4244, C4267: 64 to 32 bits, also size_t to int, silent in a 32 bit build
    -Werror=sign-compare               # C4018, C4389: signed with unsigned
    -Werror=unused-lambda-capture      # explicit capture of a local constexpr: make it static constexpr
    --system-header-prefix=re/)        # headers of anvil: it sets its own warnings
  if(RE_ALLOW_INT_TO_FLOAT)
    add_compile_options(-Wno-implicit-int-float-conversion)
  endif()

  # C3493: a lambda reads a local constexpr without a capture. Clang has no warning for it, so a script reads the text
  # of all sources, before each program below and in each full build.
  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_Interpreter_FOUND)
    add_custom_target(re_lambda_constexpr ALL
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/lambda_constexpr.py ${CMAKE_SOURCE_DIR}
      COMMENT "Lambdas that read a local constexpr without a capture" VERBATIM)
  else()
    message(WARNING "No Python 3: lambdas that read a local constexpr without a capture stay unnoticed (C3493)")
  endif()
endif()

# windows.h defines near and far as nothing: a variable of that name then fails here too. Not for the engine library:
# nearly none of its files includes windows.h.
function(re_reserve_windows_names target)
  if(NOT MSVC)
    target_compile_definitions(${target} PRIVATE near= far=)
  endif()
  if(TARGET re_lambda_constexpr)
    add_dependencies(${target} re_lambda_constexpr)
  endif()
endfunction()
