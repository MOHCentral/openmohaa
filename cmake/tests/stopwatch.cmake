add_executable(test_stopwatch
    ${CMAKE_SOURCE_DIR}/tests/test_stopwatch.cpp
    ${SOURCE_DIR}/server/sv_save_time.c
)

target_compile_features(test_stopwatch PRIVATE cxx_std_17)

add_test(NAME test_stopwatch COMMAND test_stopwatch)
set_tests_properties(test_stopwatch PROPERTIES TIMEOUT 15)
