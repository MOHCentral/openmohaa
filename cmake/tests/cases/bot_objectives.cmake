if(UNIX AND OPENMOHAA_TEST_GAME_DATA AND TARGET "${SERVER_BINARY}" AND TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME bot_objectives_stock
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/bot_objectives.py
            --server "$<TARGET_FILE:${SERVER_BINARY}>"
            --game "$<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>"
            --data "${OPENMOHAA_TEST_GAME_DATA}")
    set_tests_properties(bot_objectives_stock PROPERTIES TIMEOUT 360)
endif()
