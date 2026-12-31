add_executable(test_reborn_scripting
    ${CMAKE_SOURCE_DIR}/tests/test_reborn_scripting.cpp
    ${SOURCE_DIR}/fgame/md5.cpp
    ${SOURCE_DIR}/fgame/reborn_scripting.cpp
)

target_compile_features(test_reborn_scripting PRIVATE cxx_std_17)
target_include_directories(test_reborn_scripting PRIVATE ${SOURCE_DIR}/fgame)

add_test(NAME test_reborn_scripting COMMAND test_reborn_scripting)
set_tests_properties(test_reborn_scripting PROPERTIES TIMEOUT 15)
