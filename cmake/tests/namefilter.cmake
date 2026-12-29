add_executable(test_namefilter
    ${CMAKE_SOURCE_DIR}/tests/test_namefilter.cpp
    ${SOURCE_DIR}/server/sv_namefilter.c
    ${SOURCE_DIR}/qcommon/q_shared.c
)
target_compile_features(test_namefilter PRIVATE cxx_std_17)
target_include_directories(test_namefilter PRIVATE ${SOURCE_DIR}/qcommon ${SOURCE_DIR}/script)

add_test(NAME test_namefilter COMMAND test_namefilter)
set_tests_properties(test_namefilter PROPERTIES TIMEOUT 15)
