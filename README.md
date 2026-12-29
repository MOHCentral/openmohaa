# OpenMoHAA (MOHCentral Fork)

[![Build](https://github.com/MOHCentral/openmohaa/actions/workflows/branches-build.yml/badge.svg?branch=main)](https://github.com/MOHCentral/openmohaa/actions/workflows/branches-build.yml) [![Unit Tests](https://github.com/MOHCentral/openmohaa/actions/workflows/unit-testing.yml/badge.svg?branch=main)](https://github.com/MOHCentral/openmohaa/actions/workflows/unit-testing.yml) [![CodeQL](https://github.com/MOHCentral/openmohaa/actions/workflows/main-codeql.yml/badge.svg?branch=main)](https://github.com/MOHCentral/openmohaa/actions/workflows/main-codeql.yml) [![Publish Release](https://github.com/MOHCentral/openmohaa/actions/workflows/publish-release.yml/badge.svg)](https://github.com/MOHCentral/openmohaa/actions/workflows/publish-release.yml) [![Generate Documentation](https://github.com/MOHCentral/openmohaa/actions/workflows/doxygen-publish.yml/badge.svg)](https://github.com/MOHCentral/openmohaa/actions/workflows/doxygen-publish.yml)

[![Release](https://img.shields.io/github/v/release/MOHCentral/openmohaa?include_prereleases)](https://github.com/MOHCentral/openmohaa/releases) [![Release Date](https://img.shields.io/github/release-date/MOHCentral/openmohaa)](https://github.com/MOHCentral/openmohaa/releases) [![Downloads](https://img.shields.io/github/downloads/MOHCentral/openmohaa/total)](https://github.com/MOHCentral/openmohaa/releases) [![Platforms](https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20macOS-blue)](docs/markdown/01-intro/01-installation.md) [![License](https://img.shields.io/github/license/MOHCentral/openmohaa)](COPYING.txt)

[![Stars](https://img.shields.io/github/stars/MOHCentral/openmohaa?style=flat)](https://github.com/MOHCentral/openmohaa/stargazers) [![Forks](https://img.shields.io/github/forks/MOHCentral/openmohaa?style=flat)](https://github.com/MOHCentral/openmohaa/forks) [![Contributors](https://img.shields.io/github/contributors/MOHCentral/openmohaa)](https://github.com/MOHCentral/openmohaa/graphs/contributors) [![Open Issues](https://img.shields.io/github/issues/MOHCentral/openmohaa)](https://github.com/MOHCentral/openmohaa/issues) [![Open PRs](https://img.shields.io/github/issues-pr/MOHCentral/openmohaa)](https://github.com/MOHCentral/openmohaa/pulls) [![Discord](https://img.shields.io/badge/dynamic/json?url=https%3A%2F%2Fdiscord.com%2Fapi%2Fv10%2Finvites%2FPFUhAdv5qU%3Fwith_counts%3Dtrue&query=%24.approximate_presence_count&suffix=%20online&label=discord&logo=discord&logoColor=white&color=5865F2)](https://discord.gg/PFUhAdv5qU)

[![Last Commit](https://img.shields.io/github/last-commit/MOHCentral/openmohaa/main)](https://github.com/MOHCentral/openmohaa/commits/main) [![Commit Activity](https://img.shields.io/github/commit-activity/m/MOHCentral/openmohaa)](https://github.com/MOHCentral/openmohaa/graphs/commit-activity) [![Commits](https://img.shields.io/github/commit-activity/t/MOHCentral/openmohaa)](https://github.com/MOHCentral/openmohaa/commits/main) [![Ahead of Upstream](https://img.shields.io/github/commits-difference/MOHCentral/openmohaa?base=openmoh%3Amain&head=main&label=ahead%20of%20upstream)](https://github.com/MOHCentral/openmohaa/compare/openmoh:openmohaa:main...main) [![Top Language](https://img.shields.io/github/languages/top/MOHCentral/openmohaa)](https://github.com/MOHCentral/openmohaa) [![Repo Size](https://img.shields.io/github/repo-size/MOHCentral/openmohaa)](https://github.com/MOHCentral/openmohaa)

![logo](misc/openmohaa-text-sm.png)

> [!NOTE]
> This is the **MOHCentral fork** of [openmoh/openmohaa](https://github.com/openmoh/openmohaa). It stays compatible with stock Medal of Honor: Allied Assault, Spearhead, and Breakthrough assets, scripts, and servers while adding Fast-DL map downloads, client chat muting, server performance profiles, and extra engine fixes.

## What is OpenMoHAA?

OpenMoHAA is an open-source re-implementation of **Medal of Honor: Allied Assault** (including the Spearhead and Breakthrough expansions), built on [ioquake3](https://github.com/ioquake/ioq3) and the [F.A.K.K SDK](https://code.idtech.space/ritual/fakk2-sdk).

Base engine capabilities inherited from upstream OpenMoHAA:
- Compatibility with original game assets, scripts, and multiplayer protocols
- Cross-platform builds for Linux, Windows, and macOS
- Single-player campaign and multiplayer support across Allied Assault, Spearhead 2.15, and Breakthrough 2.40b
- Built-in bots, vote system, and ban management

*OpenMoHAA is an independent project and is not affiliated with or endorsed by Electronic Arts.*

## What this fork adds

### Automatic HTTP map and pak downloads (`pr_downloads` and MOH-DB Fast-DL)

Servers can advertise a `pr_downloads` filelist (`sets pr_downloads "https://example.com/path/filelist.txt"`). When a player connects, the client fetches the list, verifies MD5 checksums against local `.pk3` files, downloads only missing or mismatched archives into `main/`, re-verifies each MD5 before installing, and reloads paks on reconnect.

When a server does not set `pr_downloads` or a map is still missing, the client falls back to [MOH-DB](https://www.moh-db.com/) Fast-DL while staying connected (`cl_fastdl 1`, `cl_fastdl_url "https://api.moh-db.com/api/v1/fastdl"`), showing live download progress on the connect screen.

### Client-side multiplayer chat and voice mute

Players can mute multiplayer text chat and voice instant messages without hiding kill feeds or objective notices. Disabling chat mutes voice audio on both Allied Assault (protocol 6) and Spearhead/Breakthrough (protocol 15+), closes any open chat window or instant-message menu, and blocks outgoing `say`, `messagemode`, and `dmmessage` commands.

| Cvar or command | Default / arguments | Behavior |
|---|---|---|
| `cg_chat` | `1` (archived) | Set to `0` to disable multiplayer text and voice chat |
| `chat` | `[0\|1\|on\|off\|enable\|disable\|toggle]` | Set or toggle `cg_chat` (toggles with no arguments) |
| `togglechat` | none | Toggle multiplayer chat on or off |
| `enablechat` / `disablechat` | none | Turn multiplayer chat on or off explicitly |

### Loading screen progress bar

The loading screen progress bar stays active across Allied Assault, Spearhead, and Breakthrough. When timing history for a map is not yet recorded, the client estimates progress from loaded resource counts and probes expansion loading menus consistently.

### Discord Rich Presence

Discord Rich Presence shows your current game state, map name, map thumbnail, and multiplayer player count (`cl_discordRichPresence 1` by default). Raw server IP addresses are not placed in public presence details, and single-player and demo playback omit player counts and join invites.

Joining through Discord is opt-in (`cl_discordAllowJoin 0` by default) and always requires confirmation in the game console. Incoming requests are rejected when `cl_discordAllowJoin` is `0`, and validated join destinations connect directly without passing through the command buffer.

| Cvar or command | Default / arguments | Behavior |
|---|---|---|
| `cl_discordRichPresence` | `1` (archived) | Enable (`1`) or disable (`0`) Discord Rich Presence at startup or runtime |
| `cl_discordAllowJoin` | `0` (archived) | Opt-in to Discord "Ask to Join" requests and join invites (`DISCORD_PARTY_PRIVATE`) |
| `cl_discordCdnUrl` | `https://storage.moh-db.com/discord` (archived) | Base `http://` or `https://` URL for map thumbnails and badge icon |
| `discord_accept` / `discord_deny` / `discord_ignore` | none | Respond to a pending incoming Discord join request (expires after 60 seconds) |
| `discord_join` / `discord_decline` | none | Connect to or dismiss a pending validated Discord join invite (expires after 60 seconds) |
| `discord_status` | none | Print Discord RPC state, `cl_discordAllowJoin`, and any pending request or invite |

Disable the integration at compile time with CMake `-DUSE_DISCORD_RPC=OFF`.

### Dedicated server performance, 40 Hz tick trials, and diagnostics

- Empty dedicated servers wait on their sockets until the frame deadline to cut idle CPU usage, and unused server client slots stay uncommitted until first use.
- Experimental `sv_fps 40` support scales vehicle damping and damage feedback, keeps the 150 ms visibility prediction window, and preserves 20 Hz weapon fire cooldowns (adapted from OpenGamePlus/OpenMOHAA-Plus).
- Opt-in server timing and snapshot diagnostics run via `sv_perf reset`, `sv_perf`, and `sv_perf stop`, measuring `game` steps, `send` passes, active network snapshots, and rate/queue delays.
- Bot target selection filters invalid targets before sorting by distance.
- Three ready-to-test server profiles live in `examples/server/` ([`standard.cfg`](examples/server/standard.cfg), [`large-snapshots.cfg`](examples/server/large-snapshots.cfg), and [`experimental-40hz.cfg`](examples/server/experimental-40hz.cfg)), backed by [`tests/server_performance.py`](tests/server_performance.py) and documented in [Server Configuration](docs/markdown/03-configuration/02-configuration-server.md#testing-server-performance).

### Optional Windows GitHub update wrapper

On Windows, passing `-DBUILD_GITHUB_UPDATE_WRAPPER=ON` to CMake builds `openmohaa.exe` as a thin launcher around `openmohaa_game.exe`. It asks once for x86 or x64, checks GitHub releases for that architecture, enforces fail-closed SHA-256 verification before staging updates, and never overwrites itself or a running game binary. Default builds are unchanged. See [Windows GitHub update wrapper](misc/windows/README.md).

### Stability, security, and engine fixes

- Server client loops now use `svs.iNumClients`, `SV_ChangeMaxClients` refuses unsafe reallocation while clients are connected, and `SV_RateMsec` guards against division by zero.
- Bounded string handling fixes stack buffer overflows in server console chat commands (`SV_ConSay_f`, `SV_ConTell_f`, `SV_ConSayto_f`).
- Renderer and animation fixes include the blue-channel bit-shift fix in `Particle::Update` (with CTest coverage via `ctest`), removal of temporary per-frame channel allocations in `skelAnimGameFrame_t`, `lightmapST` zero-initialization in GL1 and GL2 `RB_SkelMesh`, and GL2 shader hash portability.
- Gameplay and diagnostics fixes include rotating `Actor` entities on rotating movers in `G_Push`, `Sys_LibraryError()` reporting on failed DLL/dylib loads, OMMap `group_info` leak cleanup, core container fixes, and targeted string/HUD/HUD-parse optimizations.
- Releases are built and published from immutable SemVer tags via [`.github/workflows/publish-release.yml`](.github/workflows/publish-release.yml).

## Quick configuration reference

| Setting | Scope | Default | Description |
|---|---|---|---|
| `pr_downloads` | Server (`sets`) | unset | URL to a server-hosted `filelist.txt` for MD5-verified `.pk3` autodownloads |
| `cl_fastdl` | Client (archived) | `1` | Enable MOH-DB Fast-DL fallback when a map is missing |
| `cl_fastdl_url` | Client (archived) | `https://api.moh-db.com/api/v1/fastdl` | Fast-DL API endpoint used for map fallback |
| `cg_chat` | Client (archived) | `1` | Enable (`1`) or disable (`0`) multiplayer text and voice chat |
| `cl_discordRichPresence` | Client (archived) | `1` | Enable (`1`) or disable (`0`) Discord Rich Presence |
| `cl_discordAllowJoin` | Client (archived) | `0` | Allow opt-in Discord join requests and invites with console confirmation |
| `cl_discordCdnUrl` | Client (archived) | `https://storage.moh-db.com/discord` | Base URL for Discord Rich Presence thumbnails and icon |
| `sv_perf` | Server command | off | `sv_perf reset`, `sv_perf`, `sv_perf stop` for frame and snapshot profiling |
| `USE_DISCORD_RPC` | CMake (Client) | `ON` | Compile Discord Rich Presence support into the client |
| `BUILD_GITHUB_UPDATE_WRAPPER` | CMake (Windows) | `OFF` | Build `openmohaa.exe` as the optional GitHub release update launcher |

## Getting started

- [Installing OpenMoHAA](docs/markdown/01-intro/01-installation.md)
- [How to play: launching the game, expansions, and file locations](docs/markdown/02-running/01-running.md)
- [FAQ and troubleshooting](docs/markdown/02-running/03-faq.md)
- [Setting up a game server](docs/markdown/02-running/02-running-server.md)
- [Downloads (MOHCentral releases)](https://github.com/MOHCentral/openmohaa/releases)

## Reporting issues

> [!NOTE]
> OpenMoHAA has not reached version 1.0.0 yet. Features and bug fixes land frequently, and behavior can change between builds.

- For issues specific to this fork or its releases, open an [issue on MOHCentral/openmohaa](https://github.com/MOHCentral/openmohaa/issues) or ask in the [MOH-Central Discord](https://discord.gg/PFUhAdv5qU).
- For upstream engine issues, see [openmoh/openmohaa](https://github.com/openmoh/openmohaa/issues) or ask in the [OpenMoHAA Discord](https://discord.gg/NYtH58R).

## Additional documentation

- [Upstream OpenMoHAA documentation](https://openmoh.github.io/openmohaa)
- [Game settings and configuration](docs/markdown/03-configuration/01-configuration.md)
- [Server configuration and performance testing](docs/markdown/03-configuration/02-configuration-server.md)
- [Code and scripting reference](docs/markdown/04-coding/02-coding.md)
- [List of differences from the original game](docs/markdown/01-intro/04-differences.md)
- [Contributing guidelines](CONTRIBUTING.md)

## Current state

### Single-player

The single-player campaigns for Allied Assault, Spearhead, and Breakthrough are playable end to end. Report campaign bugs through [GitHub issues](https://github.com/MOHCentral/openmohaa/issues).

### Multiplayer

- Supports all official game modes across Allied Assault, Spearhead, and Breakthrough: Free-For-All, Team Deathmatch, Round-Based Match, Objective, Tug-of-War, and Liberation
- Supports popular mods such as Freeze-Tag
- Includes built-in bots for offline practice and testing ([setting up bots](docs/markdown/02-running/01-running.md#Playing-with-bots))

Host your own [OpenMoHAA server](docs/markdown/02-running/02-running-server.md) or join existing servers directly.

## Screenshots

| | |
|---|---|
| ![](docs/assets/images/v0.60.0-x86_64/mohdm1_1.png) | ![](docs/assets/images/v0.60.0-x86_64/training_1.png) |
| ![](docs/assets/images/v0.60.0-x86_64/flughafen_1.png) | ![](docs/assets/images/v0.60.0-x86_64/flughafen_2.png) |
| ![](docs/assets/images/v0.60.0-x86_64/mohdm2_1.png "Playing Freeze-Tag mode with bots") | ![](docs/assets/images/v0.60.0-x86_64/training_3.png "Single-Player training") |

*More screenshots in [`docs/assets/images`](docs/assets/images).*

## Development and compiling

- [Building from source](docs/markdown/04-coding/01-compiling.md)
- Run unit tests after building with `ctest --test-dir <build-dir> --output-on-failure`
- Run dedicated-server profile checks with `python3 tests/server_performance.py` (see [Running the local checks](docs/markdown/03-configuration/02-configuration-server.md#running-the-local-checks))

## Third-party libraries

- [Flex](https://github.com/westes/flex)
- [Bison](https://savannah.gnu.org/projects/bison/)
- [SDL](http://www.libsdl.org/)
- [OpenAL](https://www.openal.org/)
- [LibMAD](http://www.underbit.com/products/mad/)
- [cURL](https://curl.se/)
- [Libogg](https://github.com/gcp/libogg)
- [Libvorbis](https://xiph.org/vorbis/)
- [Libopus](https://opus-codec.org/)

## Contributors

<a href="https://github.com/MOHCentral/openmohaa/graphs/contributors">
  <img src="https://contrib.rocks/image?repo=MOHCentral/openmohaa" alt="Contributors" />
</a>

*GitHub hides the sidebar Contributors widget on forks, so this grid pulls directly from the repository's [contributors graph](https://github.com/MOHCentral/openmohaa/graphs/contributors).*

## Resources

- [MOHCentral/openmohaa (this fork)](https://github.com/MOHCentral/openmohaa)
- [MOH-Central Discord](https://discord.gg/PFUhAdv5qU)
- [openmoh/openmohaa (upstream)](https://github.com/openmoh/openmohaa)
- [MOH-DB](https://www.moh-db.com/)
- [333networks](https://333networks.com/)
- [ModDB](https://www.moddb.com/games/medal-of-honor-allied-assault)
- [GameBanana](https://gamebanana.com/games/720)
- [OpenMoHAA Discord (upstream)](https://discord.gg/NYtH58R)
