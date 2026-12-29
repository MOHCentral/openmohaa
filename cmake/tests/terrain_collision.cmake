add_executable(test_terrain_collision
    ${CMAKE_SOURCE_DIR}/tests/test_terrain_collision.cpp
    ${SOURCE_DIR}/qcommon/cm_terrain.c
    ${SOURCE_DIR}/qcommon/q_math.c
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)

target_compile_features(test_terrain_collision PRIVATE cxx_std_17)
target_include_directories(test_terrain_collision PRIVATE ${SOURCE_DIR}/qcommon)

add_test(NAME test_terrain_collision COMMAND test_terrain_collision)
set_tests_properties(test_terrain_collision PROPERTIES TIMEOUT 15)
