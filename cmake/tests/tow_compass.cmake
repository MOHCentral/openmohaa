add_executable(test_tow_compass ${CMAKE_SOURCE_DIR}/tests/test_tow_compass.cpp)
target_compile_features(test_tow_compass PRIVATE cxx_std_17)
target_include_directories(test_tow_compass PRIVATE ${SOURCE_DIR}/fgame)

add_test(NAME test_tow_compass COMMAND test_tow_compass)
set_tests_properties(test_tow_compass PROPERTIES TIMEOUT 15)

# This check runs only when a local retail installation is explicitly supplied.
set(OPENMOHAA_TEST_GAME_DATA "" CACHE PATH "Stock game directory for optional integration tests")
if(UNIX AND OPENMOHAA_TEST_GAME_DATA AND EXISTS "${OPENMOHAA_TEST_GAME_DATA}/maintt"
    AND TARGET "${SERVER_BINARY}" AND TARGET "${GAME_MODULE_BINARY_BASEGAME}")
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME test_tow_compass_dedicated
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/check_tow_compass_dedicated.py
                --server $<TARGET_FILE:${SERVER_BINARY}>
                --game $<TARGET_FILE:${GAME_MODULE_BINARY_BASEGAME}>
                --data "${OPENMOHAA_TEST_GAME_DATA}")
        set_tests_properties(test_tow_compass_dedicated PROPERTIES TIMEOUT 35)
    endif()
endif()
