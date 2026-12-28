add_executable(test_stuffsrv
    ${CMAKE_SOURCE_DIR}/tests/test_stuffsrv.cpp
    ${SOURCE_DIR}/qcommon/cmd.c
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)

target_compile_features(test_stuffsrv PRIVATE cxx_std_17)
target_include_directories(test_stuffsrv PRIVATE ${SOURCE_DIR}/qcommon)

add_test(NAME test_stuffsrv COMMAND test_stuffsrv)
set_tests_properties(test_stuffsrv PROPERTIES TIMEOUT 15)
