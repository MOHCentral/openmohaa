add_executable(test_hud_scale ${CMAKE_SOURCE_DIR}/tests/test_hud_scale.cpp)
target_compile_features(test_hud_scale PRIVATE cxx_std_17)
add_test(NAME test_hud_scale COMMAND test_hud_scale)
set_tests_properties(test_hud_scale PROPERTIES TIMEOUT 15)
