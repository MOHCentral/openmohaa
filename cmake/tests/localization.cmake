add_executable(test_localization
    ${CMAKE_SOURCE_DIR}/tests/test_localization.cpp
    ${SOURCE_DIR}/sys/win_localization.cpp
    ${SOURCE_DIR}/corepp/tiki_script.cpp
    ${SOURCE_DIR}/corepp/str.cpp
    ${SOURCE_DIR}/qcommon/q_shared.c
    ${SOURCE_DIR}/qcommon/common_light.c
)

target_compile_features(test_localization PRIVATE cxx_std_17)
target_include_directories(test_localization PRIVATE ${SOURCE_DIR}/qcommon)

add_test(NAME test_localization COMMAND test_localization)
set_tests_properties(test_localization PROPERTIES TIMEOUT 15)
