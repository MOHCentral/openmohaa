add_executable(test_client_console_command_policy
    ${CMAKE_SOURCE_DIR}/tests/test_client_console_command_policy.cpp)
target_compile_features(test_client_console_command_policy PRIVATE cxx_std_17)
add_test(NAME test_client_console_command_policy COMMAND test_client_console_command_policy)
set_tests_properties(test_client_console_command_policy PROPERTIES TIMEOUT 15)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME test_client_console_command_wiring
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/test_client_console_command_wiring.py
        ${CMAKE_SOURCE_DIR}/code/fgame/gamecmds.cpp)
set_tests_properties(test_client_console_command_wiring PROPERTIES TIMEOUT 15)
