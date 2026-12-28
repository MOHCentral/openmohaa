add_executable(test_ghost
    ${SOURCE_DIR}/renderergl1/tests/test_ghost.cpp
    ${SOURCE_DIR}/renderergl1/tr_ghost.cpp
    ${SOURCE_DIR}/qcommon/q_math.c
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/corepp/str.cpp
)

target_include_directories(test_ghost PRIVATE ${SDL2_INCLUDE_DIRS})
add_test(NAME test_ghost COMMAND test_ghost)
set_tests_properties(test_ghost PROPERTIES TIMEOUT 15)
