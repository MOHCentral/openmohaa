set(OPENMOHAA_TEST_GAME_DATA "" CACHE PATH "Stock game directory for optional integration tests")

if(NOT UNIX OR NOT OPENMOHAA_TEST_GAME_DATA OR NOT EXISTS "${OPENMOHAA_TEST_GAME_DATA}/main"
    OR NOT TARGET "${SERVER_BINARY}" OR NOT TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    return()
endif()

find_package(Python3 COMPONENTS Interpreter QUIET)
if(NOT Python3_Interpreter_FOUND)
    return()
endif()

add_test(NAME team_spawn
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/team_spawn.py
        --server $<TARGET_FILE:${SERVER_BINARY}>
        --game $<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>
        --data "${OPENMOHAA_TEST_GAME_DATA}"
)
set_tests_properties(team_spawn PROPERTIES TIMEOUT 250)
