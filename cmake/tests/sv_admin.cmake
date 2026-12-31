add_executable(test_sv_admin
    ${CMAKE_SOURCE_DIR}/tests/test_sv_admin.cpp
    ${SOURCE_DIR}/server/sv_admin.c
    ${SOURCE_DIR}/server/sv_admin_hash.c
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)
target_compile_features(test_sv_admin PRIVATE cxx_std_17)
target_compile_definitions(test_sv_admin PRIVATE DEDICATED)
target_include_directories(test_sv_admin PRIVATE ${SOURCE_DIR}/qcommon ${SOURCE_DIR}/script)
if(WIN32)
    target_link_libraries(test_sv_admin PRIVATE ws2_32)
endif()

add_test(NAME test_sv_admin COMMAND test_sv_admin)
set_tests_properties(test_sv_admin PROPERTIES TIMEOUT 60)
