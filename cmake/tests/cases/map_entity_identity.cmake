if(OPENMOHAA_TEST_GAME_DATA AND TARGET omohaaded AND TARGET game AND UNIX)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(
        NAME test_map_entity_identity
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/map_entity_identity.py
            --server $<TARGET_FILE:omohaaded> --game $<TARGET_FILE:game>
    )
    set_tests_properties(test_map_entity_identity PROPERTIES
        TIMEOUT 270 SKIP_RETURN_CODE 77
        ENVIRONMENT "OPENMOHAA_TEST_GAME_DATA=${OPENMOHAA_TEST_GAME_DATA}")
endif()
