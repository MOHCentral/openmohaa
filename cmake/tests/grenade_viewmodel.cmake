set(OPENMOHAA_TEST_GAME_DATA "" CACHE PATH "Stock game directory for optional integration tests")
if(UNIX AND EXISTS "${OPENMOHAA_TEST_GAME_DATA}/mainta" AND OPENMOHAA_TEST_GAME_DATA
    AND TARGET "${SERVER_BINARY}" AND TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME test_grenade_viewmodel COMMAND ${Python3_EXECUTABLE}
        ${CMAKE_SOURCE_DIR}/tests/test_grenade_viewmodel.py
        --server $<TARGET_FILE:${SERVER_BINARY}>
        --game $<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>
        --data "${OPENMOHAA_TEST_GAME_DATA}")
    set_tests_properties(test_grenade_viewmodel PROPERTIES TIMEOUT 100)
endif()
