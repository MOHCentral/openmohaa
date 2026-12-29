if(NOT UNIX OR NOT OPENMOHAA_TEST_GAME_DATA OR NOT IS_DIRECTORY "${OPENMOHAA_TEST_GAME_DATA}/main"
    OR NOT TARGET "${SERVER_BINARY}" OR NOT TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    return()
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_test(NAME bot_custom_maps
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/bot_custom_maps.py"
        --server "$<TARGET_FILE:${SERVER_BINARY}>"
        --game "$<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>"
        --data "${OPENMOHAA_TEST_GAME_DATA}")
set_tests_properties(bot_custom_maps PROPERTIES TIMEOUT 180)
