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

option(OPENMOHAA_TEST_GRENADE_CLIENT "Check Spearhead grenade rendering on a private X display" OFF)
if(OPENMOHAA_TEST_GRENADE_CLIENT)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR USE_RENDERER_DLOPEN OR NOT TARGET "${CLIENT_BINARY}"
        OR NOT TARGET "${GAME_MODULE_BINARY_BASEGAME}" OR NOT TARGET "${CGAME_MODULE_BINARY_BASEGAME}")
        message(FATAL_ERROR "Grenade client checks require Linux, BUILD_CLIENT=ON, BUILD_GAME_LIBRARIES=ON and USE_RENDERER_DLOPEN=OFF")
    endif()
    if(NOT OPENMOHAA_TEST_GAME_DATA OR NOT IS_DIRECTORY "${OPENMOHAA_TEST_GAME_DATA}/main"
        OR NOT IS_DIRECTORY "${OPENMOHAA_TEST_GAME_DATA}/mainta")
        message(FATAL_ERROR "Set OPENMOHAA_TEST_GAME_DATA to a stock Allied Assault and Spearhead installation")
    endif()
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    find_program(XVFB_RUN xvfb-run REQUIRED)
    add_test(NAME test_grenade_client COMMAND "${XVFB_RUN}" -a -s "-screen 0 800x600x24 -nolisten tcp"
        ${Python3_EXECUTABLE} -B ${CMAKE_SOURCE_DIR}/tests/test_grenade_client.py
        --client $<TARGET_FILE:${CLIENT_BINARY}>
        --game $<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>
        --cgame $<TARGET_FILE:${CGAME_MODULE_BINARY_BASEGAME}>
        --data "${OPENMOHAA_TEST_GAME_DATA}")
    set_tests_properties(test_grenade_client PROPERTIES TIMEOUT 200)
endif()
