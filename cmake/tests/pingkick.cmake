add_executable(test_pingkick
    ${CMAKE_SOURCE_DIR}/tests/test_pingkick.cpp
    ${SOURCE_DIR}/server/sv_pingkick.c
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)

target_compile_features(test_pingkick PRIVATE cxx_std_17)
target_compile_definitions(test_pingkick PRIVATE DEDICATED)
target_include_directories(test_pingkick PRIVATE ${SOURCE_DIR}/qcommon)

add_test(NAME test_pingkick COMMAND test_pingkick)
set_tests_properties(test_pingkick PROPERTIES TIMEOUT 15)
