if(NOT UNIX OR APPLE OR EMSCRIPTEN OR NOT BUILD_TESTING)
    return()
endif()

add_executable(test_xdg_migration
    ${CMAKE_SOURCE_DIR}/tests/test_xdg_migration.c
    ${SOURCE_DIR}/sys/sys_unix.c
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)
target_compile_definitions(test_xdg_migration PRIVATE DEDICATED)
target_include_directories(test_xdg_migration PRIVATE
    ${SOURCE_DIR}/qcommon
    ${SOURCE_DIR}/sys
    ${CMAKE_BINARY_DIR}/generated
)
target_link_libraries(test_xdg_migration PRIVATE m)
add_test(NAME test_xdg_migration COMMAND test_xdg_migration)
set_tests_properties(test_xdg_migration PROPERTIES TIMEOUT 15)
