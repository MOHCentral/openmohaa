add_executable(test_ban_aliases
    ${CMAKE_SOURCE_DIR}/tests/test_ban_aliases.cpp
    ${SOURCE_DIR}/server/sv_ban_wildcard.c
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)

target_compile_features(test_ban_aliases PRIVATE cxx_std_17)
target_include_directories(test_ban_aliases PRIVATE ${SOURCE_DIR}/qcommon)
if(WIN32)
    target_link_libraries(test_ban_aliases PRIVATE ws2_32)
endif()

add_test(NAME test_ban_aliases COMMAND test_ban_aliases)
set_tests_properties(test_ban_aliases PROPERTIES TIMEOUT 15)
