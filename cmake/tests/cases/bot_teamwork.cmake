if(UNIX AND OPENMOHAA_TEST_GAME_DATA AND TARGET "${SERVER_BINARY}" AND TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(bot_teamwork_command ${Python3_EXECUTABLE} -B "${CMAKE_SOURCE_DIR}/tests/bot_teamwork.py"
        --server "$<TARGET_FILE:${SERVER_BINARY}>"
        --game "$<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>"
        --data "${OPENMOHAA_TEST_GAME_DATA}")
    add_test(NAME bot_teamwork_stock COMMAND ${bot_teamwork_command})
    add_test(NAME bot_teamwork_defense_stock COMMAND ${bot_teamwork_command} --defense)
    set_tests_properties(bot_teamwork_stock bot_teamwork_defense_stock PROPERTIES TIMEOUT 360)
    unset(bot_teamwork_command)
endif()
