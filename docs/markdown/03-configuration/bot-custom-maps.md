# Bot navigation on custom maps

Servers that select legacy bot navigation with `g_navigation_legacy 1` can use
Recast on multiplayer maps that load no legacy path nodes. Enable the fallback
in the server config before loading the map.

```cfg
set g_navigation_legacy 1
set g_bot_custom_maps 1
```

`g_bot_custom_maps` defaults to `0`. Changes take effect when the next map loads.
Maps with any loaded legacy path nodes use legacy navigation. When there are
zero nodes and bot slots are reserved, the fallback builds a Recast mesh from
the map geometry. After building the mesh, the server logs
`No legacy path nodes found. Using Recast for bots.`

To run the offline regression test, configure the build with
`OPENMOHAA_TEST_GAME_DATA` pointing to a local stock game installation. Run
`ctest -R '^bot_custom_maps$' --output-on-failure` in the build directory after
building the dedicated server and game module.
