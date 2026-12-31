if(OPENMOHAA_TEST_GAME_DATA AND TARGET omohaaded AND TARGET game AND UNIX)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(
        NAME test_player_state_wait
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/player_state_wait.py
            --server $<TARGET_FILE:omohaaded> --game $<TARGET_FILE:game>
    )
    set_tests_properties(test_player_state_wait PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77
        ENVIRONMENT "OPENMOHAA_TEST_GAME_DATA=${OPENMOHAA_TEST_GAME_DATA}")
endif()
