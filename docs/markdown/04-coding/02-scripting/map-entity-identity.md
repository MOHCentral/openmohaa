# Map entity numbers and bot slots

`removeent` and `getentbyentnum` use **runtime entity numbers**. These start
after the reserved player and bot slots, so the same BSP entity can have a
different runtime number when `sv_maxbots` changes. Existing scripts that use
runtime numbers keep their current behavior.

Use `getmapentity` or `removemapentity` for an entity identified by its
position in the BSP entity list. This number is zero based. Worldspawn is 0,
and the first entity after worldspawn is 1. Filtered or unspawned entries still
count. A missing, filtered, or already removed entity makes `getmapentity`
return `NULL`. The command `removemapentity` then does nothing. BSP records represented
by non-`Entity` objects, such as player spawnpoints, cannot be selected by
these commands. Worldspawn cannot be removed with `removemapentity`.

```c
// BSP entity 44, independent of sv_maxclients and sv_maxbots:
local.light = getmapentity 44
if (local.light != NULL)
    removemapentity 44

// For comparison, this remains a runtime entity number:
// removeent 44
```

An entity's read-only `mapentitynum` property reports its BSP index. Runtime
entities, including players and bots, report `-1`. The existing `radnum`
property is a separate spawn ordinal.

Use these commands on freshly spawned maps, including multiplayer rounds.
Campaign save files do not store BSP indices. After loading a save,
entities without a known index report `-1` and cannot be selected by index.
