add_executable(test_chatfilter
    ${CMAKE_SOURCE_DIR}/tests/test_chatfilter.cpp
    ${SOURCE_DIR}/fgame/chatfilter.cpp
)

target_compile_features(test_chatfilter PRIVATE cxx_std_17)
target_include_directories(test_chatfilter PRIVATE ${SOURCE_DIR}/fgame)

add_test(NAME test_chatfilter COMMAND test_chatfilter)
set_tests_properties(test_chatfilter PROPERTIES TIMEOUT 15)
