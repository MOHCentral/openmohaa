# Bot stall recovery

Use `set g_bot_recovery 1` in the server configuration or console to enable stall recovery for bots following a ground path. The default is `0`. The setting can be changed during a match.

The bot checks its progress once a second. After repeated stalls or backtracking, it tries a short sidestep or retreat and calculates a fresh path to the same destination. It checks the space and footing with its current collision bounds and moves using ordinary movement commands. After three attempts in the same area, another stall causes the bot to give up the current path and wait three seconds before accepting the same destination again.

With a dedicated server and game module built, configure CMake with `OPENMOHAA_TEST_GAME_DATA` pointing to the stock game installation. Run `ctest -R '^test_bot_recovery$' --output-on-failure` in the build directory. The test uses an offline dedicated server and a temporary profile.
