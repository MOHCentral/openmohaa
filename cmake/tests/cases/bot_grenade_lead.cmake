if(NOT OPENMOHAA_TEST_GAME_DATA OR NOT TARGET "${SERVER_BINARY}" OR NOT TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    return()
endif()

function(add_bot_grenade_lead_test name folder game_id)
    if(NOT IS_DIRECTORY "${OPENMOHAA_TEST_GAME_DATA}/${folder}")
        return()
    endif()
    add_test(NAME "${name}" COMMAND "${CMAKE_COMMAND}"
        "-DBOT_SERVER=$<TARGET_FILE:${SERVER_BINARY}>"
        "-DBOT_GAME=$<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>"
        "-DBOT_DATA=${OPENMOHAA_TEST_GAME_DATA}"
        "-DBOT_FOLDER=${folder}" "-DBOT_GAME_ID=${game_id}" -DBOT_GRENADE_LEAD=ON
        -P "${PROJECT_SOURCE_DIR}/tests/run_bot_grenade.cmake")
    set_tests_properties("${name}" PROPERTIES TIMEOUT 60)
endfunction()

add_bot_grenade_lead_test(bot_grenade_lead main 0)
add_bot_grenade_lead_test(bot_grenade_lead_spearhead mainta 1)
add_bot_grenade_lead_test(bot_grenade_lead_breakthrough maintt 2)
