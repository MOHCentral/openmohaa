add_executable(test_huffman
    ${CMAKE_SOURCE_DIR}/tests/test_huffman.cpp
    ${SOURCE_DIR}/qcommon/huffman.cpp
)

target_compile_features(test_huffman PRIVATE cxx_std_17)
target_include_directories(test_huffman PRIVATE ${SOURCE_DIR}/qcommon)

add_test(NAME test_huffman COMMAND test_huffman)
set_tests_properties(test_huffman PROPERTIES TIMEOUT 15)
