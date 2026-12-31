get_filename_component(_console_composition_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
add_executable(test_sdl_console_composition
    "${_console_composition_root}/tests/test_sdl_console_composition.c")
add_test(NAME test_sdl_console_composition COMMAND test_sdl_console_composition)
set_tests_properties(test_sdl_console_composition PROPERTIES TIMEOUT 15)
