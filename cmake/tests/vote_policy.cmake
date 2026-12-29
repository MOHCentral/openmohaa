add_executable(test_vote_policy
    ${CMAKE_SOURCE_DIR}/tests/test_vote_policy.cpp
    ${SOURCE_DIR}/fgame/vote_policy.cpp
)
target_include_directories(test_vote_policy PRIVATE ${SOURCE_DIR}/fgame)
add_test(NAME test_vote_policy COMMAND test_vote_policy)
set_tests_properties(test_vote_policy PROPERTIES TIMEOUT 15)
