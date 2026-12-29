add_executable(test_pure_client
    ${CMAKE_SOURCE_DIR}/tests/test_pure_client.c
    ${SOURCE_DIR}/server/sv_pure.c
)
target_compile_definitions(test_pure_client PRIVATE DEDICATED)

add_test(NAME test_pure_client COMMAND test_pure_client)
set_tests_properties(test_pure_client PROPERTIES TIMEOUT 15)
