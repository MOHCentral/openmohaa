if(NOT UNIX OR NOT OPENMOHAA_TEST_GAME_DATA OR NOT IS_DIRECTORY "${OPENMOHAA_TEST_GAME_DATA}/main"
   OR NOT TARGET "${SERVER_BINARY}" OR NOT TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    return()
endif()

foreach(scenario IN ITEMS reachable blocked default glued)
    add_test(NAME "bot_cover_${scenario}" COMMAND "${CMAKE_COMMAND}"
        "-DBOT_SERVER=$<TARGET_FILE:${SERVER_BINARY}>"
        "-DBOT_GAME=$<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>"
        "-DBOT_DATA=${OPENMOHAA_TEST_GAME_DATA}"
        "-DBOT_SCENARIO=${scenario}"
        -P "${PROJECT_SOURCE_DIR}/tests/run_bot_cover.cmake")
    set_tests_properties("bot_cover_${scenario}" PROPERTIES TIMEOUT 65)
endforeach()
