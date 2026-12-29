# Bot settings

## Global settings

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

There is no skill system yet, however some settings can be modified to alter bot difficulty:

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

- **Default**: 1.0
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
