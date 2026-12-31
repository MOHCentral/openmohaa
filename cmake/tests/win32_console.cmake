if(NOT WIN32 OR NOT BUILD_TESTING)
    return()
endif()

option(TEST_WIN32_CONSOLE "Enable the Windows dedicated console tests" OFF)
if(NOT TEST_WIN32_CONSOLE)
    return()
endif()

add_executable(test_win32_console
    ${CMAKE_SOURCE_DIR}/tests/test_win32_console.c
    ${SOURCE_DIR}/sys/con_win32.c
    ${SOURCE_DIR}/qcommon/q_math.c
    ${SOURCE_DIR}/qcommon/q_shared.c
)
target_compile_definitions(test_win32_console PRIVATE DEDICATED)
target_include_directories(test_win32_console PRIVATE
    ${SOURCE_DIR}/sys
    ${CMAKE_CURRENT_BINARY_DIR}/generated
)

foreach(case IN ITEMS console redirected missing break)
    add_test(NAME test_win32_console_${case} COMMAND test_win32_console ${case})
    set_tests_properties(test_win32_console_${case} PROPERTIES TIMEOUT 15)
endforeach()
