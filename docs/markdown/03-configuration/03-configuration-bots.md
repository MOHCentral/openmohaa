# Bot settings

## Global settings

### Optional bot behavior

These server settings default to `0`. Set an option to `1` to enable it.

| Setting | What changes |
| --- | --- |
| [`g_bot_crouch`](bot-crouch.md) | Bots duck under low obstacles and stand when there is room. |
| [`g_bot_use_doors`](bot-doors.md) | Bots try to open reachable doors and ladder hatches that block their route. |
| [`g_bot_cover`](bot-cover.md) | Bots can take cover after their current target hits them with gunfire. |
| [`g_bot_objective_teamwork`](bot-teamwork.md) | With `g_bot_objectives 1`, one teammate handles each bomb while others guard or choose another site. |
| [`g_bot_grenade_lead`](bot-grenade-lead.md) | Bots aim ahead of visible moving targets when throwing grenades. |
| [`g_bot_recovery`](bot-recovery.md) | Bots try a short sidestep or retreat and recalculate a stalled route. |
| [`g_bot_custom_maps`](bot-custom-maps.md) | With `g_navigation_legacy 1`, the server falls back to Recast on multiplayer maps with no legacy path nodes. Set this before loading the map. |

### `g_bot_initial_spawn_delay`

- **Default**: 0
- **Type**: float (seconds)

#### Description

This sets how long the game should wait before spawning bots after loading a new map.

#### Usage

- `0`: Bots spawn instantly at map start (default).
- `5`: Bots spawn 5 seconds after the map begins.

#### Notes

- Applies only once when a new map has finished loading. It is not triggered on restarts or between rounds.
- Doesn't affect individual bot respawns during gameplay.

### `g_bot_objectives`

`g_bot_objectives` defaults to `0`. Set it to `1` on an Objective server to enable bomb objectives for bots. Bots on the map's planting team seek unplanted sites, and bots on the other team seek live bombs. They follow the bot navigation mesh and hold Use at the linked trigger. The map script handles interaction timing, explosions, and victory. Bots release Use when switching to combat and clear their goals at round changes.

Discovery supports the stock Objective convention. The bomb is a `script_model` with a `pulse_explosive.tik` or `explosive.tik` model, a `trigger_name` script variable naming its `trigger_use`, and a `live` value of 1 after planting. Bots defer unreachable sites briefly so they can try another site.

Set `g_bot_objectives_debug 1` to log goal selection and Use transitions while testing.

With the dedicated server and game module built, configure CMake with `OPENMOHAA_TEST_GAME_DATA` pointing to the local stock installation and run `ctest -R '^bot_objectives_stock$' --output-on-failure` in the build directory. The test uses an offline dedicated server and a temporary profile. Both bots travel from their stock spawns on the V2 Rocket map. The fixture suppresses combat and controls when each bot is free to move.

## Altering behavior

### Skill levels

`g_bot_skill` sets the default bot skill from `1` (Novice) to `5` (Expert). Its default is `3` (Average), which keeps the existing aim, reaction, and turn behavior. An out-of-range value also uses Average. Set `g_bot<N>_skill` to override the level for one bot; an invalid override uses `g_bot_skill`. These settings take effect during play.

| Level | Name | Reaction delay | Aim spread | Turn speed |
| --- | --- | ---: | ---: | ---: |
| 1 | Novice | 2.0× | 2.0× | 0.6× |
| 2 | Easy | 1.5× | 1.5× | 0.8× |
| 3 | Average | 1.0× | 1.0× | 1.0× |
| 4 | Hard | 0.6× | 0.6× | 1.3× |
| 5 | Expert | 0.3× | 0.3× | 1.8× |

The multipliers apply to the reaction, aim spread, and turn speed settings below. The server browser reports the global level; individual overrides can differ.

### Weapon and team preferences

`g_bot_weapons` is a comma or space separated list of primary weapon classes. Its default is empty, which keeps the automatic choice. Valid classes are `rifle`, `sniper`, `smg`, `mg`, `heavy`, and `shotgun`. A bot randomly selects one allowed class from the list when choosing a primary weapon. Weapon bans in `dmflags` are respected. If the list has no allowed class, the bot falls back to the game's automatic choice.

Use `g_bot<N>_weapon` for an individual bot's preferred class or list of classes. An invalid or banned per bot preference falls back to `g_bot_weapons`, then to the automatic choice. Use `g_bot<N>_team` with `allies` or `axis` to prefer a side in team games. In free for all, or when the value is invalid or the preferred side is unavailable under team balance or capacity rules, the bot joins automatically. Weapon preferences apply at initial spawn and on the next respawn; team preferences apply when a bot joins. These settings use the same zero based bot slot number as `g_bot<N>_name`.

For example, set these before starting a map:

```
set g_bot_skill 3
set g_bot_weapons "rifle smg"
set g_bot0_skill 5
set g_bot0_weapon sniper
set g_bot0_team allies
```

The game still chooses the actual weapon model for the bot's team and nationality. The configured lists accept no grenade or mine class; the automatic fallback retains the game's stock behavior.

### Detailed behavior settings

### `g_bot_attack_burst_min_time`

- **Default**: 0.1
- **Type**: float (seconds)

#### Description

Minimum time to pause firing (burst).

### `g_bot_attack_burst_random_delay`

- **Default**: 0.5
- **Type**: float (seconds)

#### Description

Random time added to pause firing (burst).

### `g_bot_attack_continuousfire_min_firetime`

- **Default**: 0.5
- **Type**: float (seconds)

#### Description

Minimum duration of continuous firing.

### `g_bot_attack_continuousfire_random_firetime`

- **Default**: 1.5
- **Type**: float (seconds)

#### Description

Random time added to the continuous firing duration.

### `g_bot_attack_react_min_delay`

- **Default**: 0.2
- **Type**: float (seconds)

#### Description

The minimum delay before shooting the enemy.

### `g_bot_attack_react_random_delay`

- **Default**: 1.2
- **Type**: float (seconds)

#### Description

Random delay added before shooting the enemy.

### `g_bot_attack_spreadmult`

- **Default**: 1.0
- **Type**: float

#### Description

Controls how accurate bots are when shooting.

#### Usage

- Lower values (< 1.0): More accurate, more likely to land headshots.
- Higher values (> 1.0): Less accurate, more likely to miss their target.

### `g_bot_turn_speed`

- **Default**: 15
- **Type**: float (degrees)

#### Description

The rate of degrees per second when turning.

### `g_bot_instamsg_chance`

- **Default**: 5
- **Type**: integer

#### Description

The chance at which the bot sends an instant message when shooting.

#### Usage

- 0: Disable.
- higher values: Less frequent messages.

### `g_bot_instamsg_delay`

- **Default**: 5.0
- **Type**: float (seconds)

#### Description

The minimum delay between instant messages.
