add_executable(test_console_history
    ${CMAKE_SOURCE_DIR}/tests/test_console_history.cpp
    ${SOURCE_DIR}/uilib/console_history_store.cpp
)
target_compile_features(test_console_history PRIVATE cxx_std_17)
add_test(NAME test_console_history COMMAND test_console_history)
set_tests_properties(test_console_history PROPERTIES TIMEOUT 15)
