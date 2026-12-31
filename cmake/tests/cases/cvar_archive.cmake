add_executable(test_cvar_archive
    ${CMAKE_SOURCE_DIR}/tests/test_cvar_archive.cpp
    ${SOURCE_DIR}/qcommon/cvar_archive.c
    ${SOURCE_DIR}/qcommon/cmd.c
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)
target_compile_features(test_cvar_archive PRIVATE cxx_std_17)
target_include_directories(test_cvar_archive PRIVATE ${SOURCE_DIR}/qcommon)
add_test(NAME test_cvar_archive COMMAND test_cvar_archive)
set_tests_properties(test_cvar_archive PROPERTIES TIMEOUT 15)
