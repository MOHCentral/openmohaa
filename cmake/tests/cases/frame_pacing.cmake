add_executable(test_frame_pacing ${CMAKE_SOURCE_DIR}/tests/test_frame_pacing.c)
target_include_directories(test_frame_pacing PRIVATE ${SOURCE_DIR}/qcommon)
add_test(NAME test_frame_pacing COMMAND test_frame_pacing)
