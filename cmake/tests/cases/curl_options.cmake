if(NOT BUILD_TESTING OR NOT BUILD_CLIENT OR NOT USE_HTTP)
    return()
endif()

add_executable(test_curl_options ${CMAKE_SOURCE_DIR}/tests/test_curl_options.c)
target_include_directories(test_curl_options PRIVATE ${CURL_INCLUDE_DIRS})
add_test(NAME test_curl_options COMMAND test_curl_options)
