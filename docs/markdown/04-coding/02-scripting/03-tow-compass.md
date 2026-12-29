# Tracking a moving target in Tug of War

Use a `func_towobjective` to point a team's compass at an entity. Give the
entity a unique target name, such as `ball`, and set the objective's `target`
to that name. Choose an unused objective index for the map.

```cpp
local.marker = spawn func_towobjective "ObjectiveNbr" "19" "target" "ball"
local.marker SetCurrent 0
local.marker SetCurrent 1
```

`SetCurrent 0` selects the marker for Axis and `SetCurrent 1` selects it for
Allies. Omit either line to leave that team's selection alone. The server
updates the direction as the ball moves. When the target is missing, the
marker uses its own origin.

Remove the marker with `local.marker remove` to clear it for teams still using
it. Use `setcurrentobjective 0` to reset both teams. Selecting a different
objective for one team replaces only that team's marker.
