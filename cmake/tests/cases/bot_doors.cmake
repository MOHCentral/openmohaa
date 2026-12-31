if(UNIX AND OPENMOHAA_TEST_GAME_DATA AND IS_DIRECTORY "${OPENMOHAA_TEST_GAME_DATA}/mainta"
   AND TARGET "${SERVER_BINARY}" AND TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME test_bot_doors
        COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_SOURCE_DIR}/tests/test_bot_doors.py"
            --server "$<TARGET_FILE:${SERVER_BINARY}>"
            --game "$<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>"
            --data "${OPENMOHAA_TEST_GAME_DATA}")
    set_tests_properties(test_bot_doors PROPERTIES TIMEOUT 120)
endif()
