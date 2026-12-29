if(UNIX AND OPENMOHAA_TEST_GAME_DATA AND TARGET "${SERVER_BINARY}" AND TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(bot_crouch_command "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tests/test_bot_crouch.py"
        --server "$<TARGET_FILE:${SERVER_BINARY}>"
        --game "$<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>"
        --data "${OPENMOHAA_TEST_GAME_DATA}")
    add_test(NAME test_bot_crouch COMMAND ${bot_crouch_command})
    add_test(NAME test_bot_crouch_recovery COMMAND ${bot_crouch_command} --recovery)
    set_tests_properties(test_bot_crouch test_bot_crouch_recovery PROPERTIES TIMEOUT 75)
    unset(bot_crouch_command)
endif()
