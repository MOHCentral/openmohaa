set(OPENMOHAA_TEST_GAME_DATA "" CACHE PATH "Stock game directory for optional integration tests")
if(OPENMOHAA_TEST_GAME_DATA AND TARGET "${SERVER_BINARY}" AND TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME test_item_amount COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_SOURCE_DIR}/tests/test_item_amount.py
        --server $<TARGET_FILE:${SERVER_BINARY}>
        --game $<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>
        --data "${OPENMOHAA_TEST_GAME_DATA}")
    set_tests_properties(test_item_amount PROPERTIES TIMEOUT 250)
endif()
