add_executable(test_netlimit
    ${CMAKE_SOURCE_DIR}/tests/test_netlimit.cpp
    ${SOURCE_DIR}/server/sv_netlimit.c
)

target_compile_features(test_netlimit PRIVATE c_std_17 cxx_std_17)
target_compile_definitions(test_netlimit PRIVATE DEDICATED)
if(WIN32)
    target_link_libraries(test_netlimit PRIVATE ws2_32)
endif()

add_test(NAME test_netlimit COMMAND test_netlimit)
set_tests_properties(test_netlimit PROPERTIES TIMEOUT 15)
