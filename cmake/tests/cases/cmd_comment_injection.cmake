add_executable(test_cmd_comment_injection
    ${CMAKE_SOURCE_DIR}/tests/test_cmd_comment_injection.cpp
    ${SOURCE_DIR}/qcommon/cmd.c
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)

target_compile_features(test_cmd_comment_injection PRIVATE cxx_std_17)
target_include_directories(test_cmd_comment_injection PRIVATE ${SOURCE_DIR}/qcommon)

add_test(NAME test_cmd_comment_injection COMMAND test_cmd_comment_injection)
set_tests_properties(test_cmd_comment_injection PROPERTIES TIMEOUT 15)
