if(UNIX AND NOT EMSCRIPTEN)
    add_executable(test_browser_cancel
        ${CMAKE_SOURCE_DIR}/tests/browser_cancel.c
        ${SOURCE_DIR}/gamespy/gserverlist_resolver.c
    )
    target_compile_definitions(test_browser_cancel PRIVATE SERVERLIST_RESOLVER_TEST)
    target_include_directories(test_browser_cancel PRIVATE ${SOURCE_DIR}/gamespy ${SOURCE_DIR}/gamespy/common)
    target_link_libraries(test_browser_cancel PRIVATE gcd_common Threads::Threads)
    add_test(NAME test_browser_cancel COMMAND test_browser_cancel)
    set_tests_properties(test_browser_cancel PROPERTIES TIMEOUT 15)
endif()
