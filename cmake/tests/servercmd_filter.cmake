add_executable(test_servercmd_filter
    ${CMAKE_SOURCE_DIR}/tests/test_servercmd_filter.cpp
    ${SOURCE_DIR}/cgame/cg_servercmds_filter.cpp
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)

target_include_directories(test_servercmd_filter PRIVATE
    ${SOURCE_DIR}/qcommon
    ${SOURCE_DIR}/script
)

add_test(NAME test_servercmd_filter COMMAND test_servercmd_filter)
set_tests_properties(test_servercmd_filter PROPERTIES TIMEOUT 15)
