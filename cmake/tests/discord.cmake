add_executable(test_discord
    ${SOURCE_DIR}/client/tests/test_discord.cpp
)

add_test(NAME test_discord COMMAND test_discord)
set_tests_properties(test_discord PROPERTIES TIMEOUT 15)
