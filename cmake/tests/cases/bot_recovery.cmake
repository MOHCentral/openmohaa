if(NOT UNIX OR NOT OPENMOHAA_TEST_GAME_DATA OR NOT IS_DIRECTORY "${OPENMOHAA_TEST_GAME_DATA}/main")
    return()
endif()

if(NOT TARGET "${SERVER_BINARY}" OR NOT TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    return()
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_test(
    NAME test_bot_recovery
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_bot_recovery.py"
        --server "$<TARGET_FILE:${SERVER_BINARY}>"
        --game "$<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>"
        --data "${OPENMOHAA_TEST_GAME_DATA}"
)
set_tests_properties(test_bot_recovery PROPERTIES TIMEOUT 90)
