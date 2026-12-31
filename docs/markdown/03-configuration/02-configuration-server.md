# Server configuration settings

Below is an explanation of the server settings commonly found in the `server.cfg` file.

## Variables

### `dmflags`

This variable is bit-based, meaning multiple flags can be combined.

Use `bitset dmflags n` to set individual flags, where `n` matches a value from the table below.

The following are valid values across all games:

|Bit  |Description
|-----|-----------
|0    |Disable health item
|2    |Make weapons stay when picked up
|3    |Prevent fall damage
|5    |Kill the player when it reaches a `trigger_changelevel` trigger
|14   |Infinite ammo
|22   |Disable rifle
|23   |Disable sniper
|24   |Disable submachine gun
|25   |Disable machine gun
|26   |Disable rocket
|27   |Disable shotgun
|28   |Disable landmine

The following are valid values across **Spearhead** and **Breakthrough**:
|Bit  |Description
|-----|-----------
|18   |Allow lean while moving
|19   |Allow old Sniper
|20   |Use shotgun for axis instead of the kar98 mortar

The following are valid values on **Breakthrough**:
|Bit  |Description
|-----|-----------
|21   |Always allow landmines

Example:
```
bitset dmflags 3
bitset dmflags 18
```
This sets the `dmflags` to prevent fall damage and allow leaning while moving.

### `fraglimit`

This sets the elapsed time at which the game ends, the winner being the player with the highest score at that time. Defaults to `0`.

### `g_allowjointime`

In round and objective matches, this is the maximum time at which a player can join a team without being put in spectator. Defaults to `30`.

### Player voting

`g_allowvote` enables voting by default. Set it to `0` to disable voting, including the Spearhead and Breakthrough menus.

`g_votetimeout` sets the duration in minutes when a vote starts. It defaults to `0.5` (30 seconds) and accepts values from `0.1` to `5`. A passed vote runs three seconds later. Players must wait for that command to run before calling another vote.

Set `g_voteprogress 1` to show the proposal, yes and no counts, percentages of eligible players, and seconds remaining. The server also shows this information automatically when either whitelist exists or the duration differs from 30 seconds. Updates appear when the tally changes and every five seconds.

The server reads two optional files from the game search path when a map loads. Use one entry per line. Matching ignores case and `//` starts a comment. An empty file allows no entries.

- `allowedvotes.cfg` limits text votes to the listed commands. Without the file, the commands are `restart`, `nextmap`, `map`, `g_gametype`, `fraglimit`, `timelimit`, `kick`, and `clientkick`. You can also enable `gamemap` by listing it explicitly. Unknown commands are ignored.
- `allowedmaps.cfg` limits map names for `map`, `gamemap`, and `nextmap`. Without it, any valid map name is accepted. Use names such as `dm/mohdm1` without `maps/` or `.bsp`. Players can use `allowedmaps` and `allowedmaps 2` to browse the list.

For example, to allow only map changes and time limits through text votes, put the following in `allowedvotes.cfg`.

```text
map
timelimit
```

To limit those map changes to two maps, put the following in `allowedmaps.cfg`.

```text
dm/mohdm1
dm/mohdm2
```

Players can then use `callvote map dm/mohdm2`, `vote yes`, and `vote no`. Numbered Spearhead and Breakthrough menu options remain independent. Configure those separately in `callvote.cfg`.

Vote arguments cannot contain comment markers (`//`, `/*`, or `*/`). For a player name containing one of these sequences, use `callvote clientkick <slot>` if the server allows it. This filtering only applies to votes.

### `g_door_reopen_blocked`

Automatically reopens the door from the opposite side when blocked. Defaults to `1`.

### `g_forceteamspectate`

Forces players to only be able to spectate behind their own team. Defaults to `1`.

### `g_gametype`

The game mode to use. The following values are accepted:

|Value |Name
|------|--------------------------
|1     |Free for All
|2     |Team deathmatch
|3     |Round-based match
|4     |Objective
|5     |Tug-of-War (Spearhead)
|6     |Liberation (Breakthrough)

### `g_healthdrop`

- `0`: Players don't drop an health pack when killed
- `1` (the default): Players drop an health pack when killed

### `g_inactivekick`

The time in second after which an inactive player gets kicked. Defaults to `900`

### `g_inactivespectate`

The time in second after which an inactive player gets moved into spectator. Defaults to `60`

### `g_password`

Make the server joinable only with a password. By default, no password is set.

### `g_playeranim_legs_continous`

If enabled, the legs animation continues from its current time between animations instead of restarting. Defaults to `1`.

This prevents some tricks such as `ghost walking` where a player rapidly switch weapons to avoid emitting footsteps sounds.

### `g_playerStacking`

If enabled, a player can stand on another player's head without being pushed off. Defaults to `0`.

### `g_teamdamage`

- `0` (the default): Friendly fire disabled.
- `1`: Friendly fire enabled.
- `2`: Reflective friendly fire (damage is applied only to the attacker, not teammates).
- `3`: Friendly fire with reflection (damage is applied to both the attacker and the teammate).

This variable is **bit-based**, so you can also combine values using `bitset`:
- `bitset g_teamdamage 0`: Enables friendly fire
- `bitset g_teamdamage 1`: Enables reflective friendly fire

### `g_teamkillkick`

Amount of team kills before the player is kicked off the server. Defaults to `5`.

### `g_teamkillwarn`

Amount of team kills before the player is warned. Defaults to `3`.

### `g_teamswitchdelay`

The minimum delay to wait before a player can switch teams again. Defaults to `15`.

### `rconpassword`

The password so players using the same password can execute commands remotely. By default, no password is set.

### `roundlimit`

Sets how long each round takes, in minutes. Defaults to `0`.

### `sv_adminFile`

Scoped accounts let operators delegate specific commands without sharing `rconpassword`. The default file is `admins.cfg`. When reading, the server checks `fs_homeconfigpath/<current game directory>/` first and falls back to `fs_basepath/<current game directory>/`. `sv_admin_add`, `sv_admin_del`, and `sv_admin_import` write to `fs_homeconfigpath/<current game directory>/`. Use a filename without directory components. The server reads this file as data on startup. A missing, empty or malformed file disables login. Legacy Reborn plaintext `admins.ini` files are not loaded automatically; run `sv_admin_import` to convert them into PBKDF2-SHA256 hashed entries.

Run these commands in the **server console**. Replace the placeholders and use a unique password. Never put the add command in a startup script, launch arguments or userinfo.

```text
sv_admin_add moderator <password> 38
sv_admin_import admins.ini
sv_admin_list
sv_admin_reload
sv_admin_del moderator
```

The example grants map change, restart and kick. `sv_admin_import [filename]` converts legacy Reborn `login=<name> password=<pw> rights=<mask>` files (and already-hashed entries) into PBKDF2-SHA256 hashed accounts in `sv_adminFile`, including in-place conversion when the filename matches `sv_adminFile` (for example `sv_admin_import admins.cfg`). When run without a filename, `sv_admin_import` checks `admins.ini`, `admin.ini`, and `sv_adminFile` (default `admins.cfg`) in order. It accepts INI comments (`;`, `#`, `//`), `[Section]` headers, case-insensitive keys, quoted values, and logins containing internal spaces. Add, delete, and import rewrite the account file and revoke active sessions. Reload after editing the file or changing `sv_adminFile`. To rotate a password or change rights from the console, delete and recreate the account. The file accepts up to 64 distinct case-insensitive logins of 1–31 printable ASCII characters (such as clan tags like `[NL]Soldier` or `->|ClanTag|<- MyName`; no leading/trailing spaces, `"`, `\`, `;`, `//`, `/*`, or embedded field keys; quote logins containing spaces in console commands such as `ad_login` and `sv_admin_add`). Each line uses this format (`rights=` is also accepted as an alias for `access=` when reading).

```text
login=<name> hash=pbkdf2_sha256:<iterations>:<salt_hex>:<digest_hex> access=<mask>
```

Use a 16-byte salt, a 32-byte digest and 100,000–1,000,000 iterations. The add command generates a random salt and uses 600,000 iterations. Use passwords up to 128 bytes and quote arguments containing spaces. Keep the file private.

In the **game console**, use `ad_login <login> <password>`, wait for the login confirmation, then issue commands. Use `ad_logout` to end the session. Disconnecting also clears it. The server accepts five login attempts per IP per minute across reconnects. Stock network traffic has no transport encryption. Use a trusted network or VPN and avoid reusing passwords. Older clients may keep their own console history.

Every signed-in admin can run `ad_status` to see connected players' slot numbers, names and ping. Each page shows up to eight players. Use `ad_status 2` for the next page. Only admins with RCON access (4096) also see addresses.

Admins with RCON access can manage accounts from the game console. For example, to add a moderator with a space in the login, run `ad_rcon sv_admin_add "Match Mod" <password> 38`. Wait for the private result before disconnecting. To remove the account, run `ad_rcon sv_admin_del "Match Mod"`. A successful edit ends all admin sessions, so sign in again with `ad_login`. A duplicate login or a full account file leaves sessions active if the file is unchanged.

Combine the [Reborn permission bits](https://www.mohreborn.com/features/server-admin/accounts-and-permissions/) by adding the desired values once each. The maximum mask is `16383`. Bits 64 and 1024 are reserved. Only grant 4096 to trusted operators because it permits arbitrary server console commands.

| Value | Commands |
|---|---|
| 1 | `ad_protname <name> [owner login]`, `ad_unprotname <name>`, `ad_listprotnames` |
| 2 | `ad_map <map>` |
| 4 | `ad_restart` |
| 8 | `ad_gametype <1–6>` on the next map |
| 16 | `ad_fraglimit <number>`, `ad_timelimit <number>` |
| 32 | `ad_kick <name>`, `ad_clientkick <slot>`, or `ad_kickr` and `ad_clientkickr` with a reason |
| 128 | `ad_banip <address>`, `ad_banid <slot>`, `ad_banipr` and `ad_banidr` with a reason, `ad_banname <name>` |
| 256 | `ad_unbanip <address>`, `ad_unbanname <name>` |
| 128 or 256 | `ad_listips`, `ad_listnames` |
| 512 | `ad_chatfilteradd <text>`, `ad_chatfilterremove <text>`, `ad_listchatfilter`, `ad_dischat <slot>` to toggle chat |
| 2048 | `ad_listadmins` lists signed-in accounts |
| 4096 | `ad_rcon <command>` runs one server console command. Account additions and deletions report the result privately in game. |

Lists accept an optional page number starting at 1. IP bans use the server's existing ban file. Name rules and chat filters last until the server stops. Muting lasts until toggled or disconnected. Protected names belong to an account, defaulting to the caller. Join with another name, log in, then switch to the reserved name. This keeps passwords out of userinfo.

Game scripts can read `local.player.adminrights` for the mask and call `local.player isadmin` for login status. Both return zero for ordinary players.

### `sv_dmspeedmult`

The speed multiplier in multiplayer. Defaults to `1.1`

### `sv_floodprotect`

Limits the amount of text a player can type.
- `0` (the default): There is no delay between commands
- `1`: Player will have to wait 1 second before typing a new command

### `sv_fps`

The server simulates 20 frames per second by default. Each frame has a 50 ms budget.
At 40 Hz that budget falls to 25 ms. A client with `snaps 20` still requests only 20 updates
per second. The server uses whole milliseconds for frames, so rates such as 30 Hz can give
uneven update intervals.

Use a matching engine and game module for 40 Hz trials. The game module scales vehicle
damping and damage feedback and preserves the 20 Hz weapon cooldown steps. The engine
keeps the visibility prediction window at 150 ms. Check custom scripts, triggers and movement
on each map before changing a public server.

### `sv_invulnerabletime`

Time in seconds at which a player is invulnerable after spawning. `0` means no invulnerability.
- Defaults to `0` (Allied Assault)
- Defaults to `3` (Spearhead and Breakthrough)

### `sv_gamespy`

- `0`: Disables gamespy, the server won't appear on the server browser
- `1` (the default): Enable GameSpy, the server will appear on the server browser

### `sv_hostname`

The name that appears on the server browser. Defaults to `Nameless OpenMoHAA Battle`.

### `sv_keywords`

Keywords, only relevant for server browsing software that handle this value. Not useful for the game client. By default, no keyword is set.

### `sv_kickping`

In-game ping limit in milliseconds. The default `0` disables automatic kicks, as does any
negative value. For example, `set sv_kickping 200` kicks a remote player whose average
ping stays above 200 ms for the required number of samples. A ping at or below the limit
or a lack of acknowledged snapshots clears the count. Bots, loopback and LAN clients are exempt.

### `sv_kickping_grace`

Seconds to wait after a player becomes active on each map before taking the first sample.
Defaults to `15`. Set to `0` for immediate sampling. Negative values count as zero.

### `sv_kickping_samples`

Consecutive high-ping samples required for a kick. Defaults to `10`, with a minimum of `1`.
The server takes at most one sample per second, independently of `sv_fps`.

### `sv_maplist`

The map rotation, delimited by spaces. After the game ends, the server will start the next map in the rotation list. By default, the list is empty, which means the server restarts after the game ends.

### `sv_maxPing`

Maximum ping to allow clients to join with. `0` no maximum (the default).

### `sv_maxRate`

Maximum data rate in bytes per second per client. The default `0` removes the server cap.
A higher cap helps only when a client requests a higher `rate`. It can increase total traffic.
A large snapshot may span several packets. While a fragment is queued or the previous packet
still consumes the client's rate budget, the server can defer the next snapshot.

### `sv_minPing`

Minimum ping to allow clients to join with. `0` no minimum (the default).

### `sv_minRate`

Minimum rate at which clients receive data. `0` means no minimum (the default).

### `sv_privateClients`

The number of slots to reserve for players joining with the `password` set for when the server is full. The default is `0` (no reserved slot).

### `sv_privatePassword`

The password for players to use reserved slots. By default, no password is set.

### `sv_sprintmult`

The speed multiplier when the player is sprinting. The default is `1.2`.

### `sv_sprinton`

Whether or not to allow sprinting, which makes the player run faster after some time (defined by `sv_sprinttime_dm`)

- `0` (the default on Allied Assault): No sprint
- `1` (the default on Spearhead and Breakthrough): Enable sprinting

### `sv_sprinttime`

The time in seconds at which the player starts running faster. The default is `5`.

### `sv_team_spawn_interval`

Set the interval between spawns on team games.
- Defaults to `0` on Allied Assault
- Defaults to `15` on Spearhead and Breakthrough

### `timelimit`

This sets the elapsed time at which the game ends, in minutes. The winner being the player with the highest score at that time. Defaults to `0`.

## Testing server performance

The source directory `examples/server` contains three optional profiles. Copy one into the
active game directory, such as `main` or `mainta`, then run `exec standard.cfg` or the
corresponding filename after other rate settings and before loading the map.

| Profile | Simulation | Cap per client | Suggested client settings for a test |
|---|---:|---:|---|
| `standard.cfg` | 20 Hz | 25000 B/s | `snaps 20`, `rate 25000` |
| `large-snapshots.cfg` | 20 Hz | 50000 B/s | `snaps 20`, `rate 50000` |
| `experimental-40hz.cfg` | 40 Hz | 50000 B/s | `snaps 40`, `rate 50000` |

All three keep `sv_minRate 0` so clients can request less bandwidth. They leave visibility
filtering off. To measure it separately, try `sv_netoptimize 1` with `g_netoptimize 1` on a
private server. Check bandwidth, CPU use, corner visibility, sound and spectators with moving
players. Restore `sv_netoptimize 0` after the test.

### Measuring a match

1. Load a map, let navigation finish and connect the test clients. Keep the map, roster and
   client settings the same when comparing server caps.
2. Run `sv_perf reset` at the server console. This starts a new sample. Timing is off by default.
3. After a representative period of play, run `sv_perf` to print the cumulative results.
4. Run `sv_perf stop` when finished. Map restarts and changes to `sv_fps` end the sample.

The `game` row times individual simulation steps. The `send` row times each pass over the
client list. Each row gives the count, mean, maximum and a histogram in milliseconds. Each
sample appears in one bucket. A slow frame can require several game steps before one send pass.

The network counters cover all active IP clients. `snapshots` counts snapshots prepared for
transmission. `rate_delays` and `queue_delays` count opportunities skipped because of rate
limits or pending transmissions. With one network client, divide snapshots by elapsed seconds
to estimate its update rate. A bot occupies a slot without receiving a network stream. Measure
packet loss and round-trip time separately on the client.

For a short weapon check, set `g_showweaponfire 1` and record the time between successive shots
in a continuous burst. The stock Allied Assault BAR should fire every 150 ms and the Thompson
every 100 ms at both 20 and 40 Hz. Set `g_showweaponfire 0` afterwards to stop the log output.

### Running the local checks

Run this Linux example from the repository root. Set `BUILD` to the release binary directory
and `DATA` to your stock game directory.

```sh
python3 tests/server_performance.py --server "$BUILD/omohaaded" --game "$BUILD/game.so" --data "$DATA"
```

Use `game.dylib` on macOS. Add `--spearhead` for a data directory containing both `main` and
`mainta`. The test uses a temporary home and disables networking. It checks all three profiles,
the profiler controls, map restart behavior, the empty-client counters and recovery from an
invalid tick rate.
