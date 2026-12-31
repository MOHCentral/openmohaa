# Bot door use

`g_bot_use_doors` defaults to `0`, which keeps the existing bot interaction
behavior. Set `g_bot_use_doors 1` on the server to enable route-aware door use.

Bots press Use when a closed, unlocked door blocks their route and is within
ordinary player Use reach. This also applies to hatches blocking the next rung
or the top exit during a ladder ascent. A hatch beyond Use reach can still
block the climb and cause the bot to retreat. The feature supports map doors
that accept a normal Use press.

Bots make up to three presses per approach, at least half a second apart. Bot
bomb planting and defusing take priority over door use.

With `OPENMOHAA_TEST_GAME_DATA` configured to a local stock Spearhead
installation, run `ctest -R '^test_bot_doors$' --output-on-failure` in the build
directory to exercise the feature on an offline dedicated server.
