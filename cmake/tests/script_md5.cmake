add_executable(test_script_md5
    ${CMAKE_SOURCE_DIR}/tests/test_script_md5.cpp
    ${SOURCE_DIR}/fgame/md5.cpp
)
target_compile_features(test_script_md5 PRIVATE cxx_std_17)
target_include_directories(test_script_md5 PRIVATE ${SOURCE_DIR}/fgame)

add_test(NAME test_script_md5 COMMAND test_script_md5)
set_tests_properties(test_script_md5 PROPERTIES TIMEOUT 15)
