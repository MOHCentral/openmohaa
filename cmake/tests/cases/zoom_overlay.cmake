add_executable(test_zoom_overlay ${CMAKE_SOURCE_DIR}/tests/test_zoom_overlay.cpp)
target_compile_features(test_zoom_overlay PRIVATE cxx_std_17)
add_test(NAME test_zoom_overlay COMMAND test_zoom_overlay)
set_tests_properties(test_zoom_overlay PROPERTIES TIMEOUT 15)
