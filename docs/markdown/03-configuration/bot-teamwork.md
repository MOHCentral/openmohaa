# Bot teamwork on Objective maps

Set `g_bot_objectives 1` and `g_bot_objective_teamwork 1` to coordinate teammate bots on Objective maps. `g_bot_objective_teamwork` defaults to `0`.

One bot per team handles each bomb trigger. Teammates look for another available planting or defusing site. When every available site has a handler, they move near a claimed site and guard it from outside the Use area where the map allows. A guard can take over when a handler dies, changes teams, enters combat, or drops its goal.

The stock map still controls planting, defusing, and round outcomes. A bot playing alone uses the same objective behavior as before. Set `g_bot_objective_teamwork 0` during play to return to independent site selection or `g_bot_objectives 0` to disable bomb objectives for bots.

Set `g_bot_objectives_debug 1` to log planting, defusing, guarding, and Use transitions. To run the dedicated V2 Rocket tests for planting and defusing, configure CMake with `OPENMOHAA_TEST_GAME_DATA` pointed at a local stock installation, build the dedicated server and game module, then run `ctest -R '^bot_teamwork(_defense)?_stock$' --output-on-failure` in the build directory.
