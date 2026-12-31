"""Exercise same-team bomb assignments on the stock V2 Rocket map."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
from typing import NamedTuple

from bot_objectives import (
    FIXTURE as OBJECTIVE_FIXTURE, STOCK_PACKS, BombState, Bot, ServerConsole, expect_cvar, wait_for_bomb,
)


CLIENT_SLOTS = 2
PRIMARY_SITE = "ctrlroom_explode"
OTHER_SITE = "v2_explode"
FIXTURE = """\
main local.action local.site local.value:
    local.bomb = $(local.site)
    if (local.action == "site")
    {
        if (local.value == 1)
            local.bomb show
        else
            local.bomb hide
        println "teamwork test: site " local.site " visible=" local.value
        end
    }
    if (local.action == "duration")
    {
        level.bomb_set_time = int local.value
        end
    }
    if (local.action == "fuse")
    {
        level.bomb_tick_time = int local.value
        println "teamwork test: fuse " level.bomb_tick_time
        end
    }

    local.live = (local.bomb.live == 1)
    local.alive = (isalive self)
    local.trigger = $(local.bomb.trigger_name)
    local.distance = int (vector_length (self.origin - local.trigger.origin))
    println "teamwork test: " self.netname " " self.dmteam " alive=" local.alive " live=" local.live " held=" self.useheld " distance=" local.distance
end
"""


class SiteObservation(NamedTuple):
    live: int
    held: int
    distance: int


def fixture(server, bot, action, site=PRIMARY_SITE, value=0):
    server.bot_command(bot, f"exec bot_teamwork_test.scr {action} {site} {value}")


def set_site(server, bot, site, visible):
    fixture(server, bot, "site", site, visible)
    server.expect(fr"teamwork test: site {site} visible={visible}")


def observe(server, bot, team="allies", alive=1, site=PRIMARY_SITE):
    fixture(server, bot, "observe", site)
    state = server.expect(fr"teamwork test: {bot.name} {team} alive={alive} live=(\d+) held=(\d+) distance=(\d+)")
    return SiteObservation(*(int(value) for value in state.groups()))


def wait_for_observation(server, bot, matches, description, timeout):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        state = observe(server, bot)
        if matches(state):
            return state
        time.sleep(0.1)
    raise AssertionError(f"{bot.name} did not {description}\n{server.output()[-5500:]}")


def expect_goal(server, bot, role, site, timeout=10):
    return server.expect(fr"bot objective: {bot.name} {role} {site} \((\d+) units away\)", timeout)


def exercise_defense(server, planter, defenders):
    for bot in defenders:
        server.bot_command(bot, "freezecontrols 1")
    # The first defender can reach the bomb while the guard is still crossing
    # the map. Give both the same route budget plus time for the stock defuse.
    approach_timeout = 55
    fuse = 2 * approach_timeout + 20
    fixture(server, planter, "fuse", value=fuse)
    server.expect(f"teamwork test: fuse {fuse}")
    server.send("g_bot_objective_teamwork 1")
    server.send("g_bot_objectives 1")
    server.expect(fr"bot objective: {planter.name} plant (\w+) ", 10)
    # A failed path can redirect the planter to the other site before Use.
    site = server.expect(fr"bot objective: {planter.name} use (\w+)\b", 125)[1]
    wait_for_bomb(server, planter, site, live=1)

    # Keep the second site idle so the stock bomb count tracks this defuse.
    server.bot_command(planter, f"exec bot_objectives_test.scr leave_site {site}")
    for bot in defenders:
        server.bot_command(bot, "freezecontrols 0")
    server.expect("objective test: planter clear of site", 12)
    start = server.expect(fr"bot objective: (bot\d+) use {site}\b", approach_timeout)
    handler = next(bot for bot in defenders if bot.name == start[1])
    guard = next(bot for bot in defenders if bot != handler)
    if server.state(handler, site) != BombState(1, 0, 1, 1):
        raise AssertionError("The handler did not hold Use on the live bomb")
    # A route retry can swap roles before either defender reaches the site.
    # A distant bot can also press Use for a door or ladder along the way.
    other = observe(server, guard, team="axis", site=site)
    log = server.output()
    if not any(f"bot objective: {bot.name} guard {site} " in log for bot in defenders):
        raise AssertionError(f"Neither defender guarded {site}")
    if (other.held and other.distance <= 128) or re.search(fr"bot objective: {guard.name} use {site}\b", log):
        raise AssertionError(f"Both defenders tried to use {site} at once")

    server.bot_command(handler, "hurt 1000")
    expect_goal(server, guard, "defuse", site)
    server.expect(fr"bot objective: {guard.name} use {site}\b", approach_timeout)
    if server.state(guard, site) != BombState(1, 0, 1, 1):
        raise AssertionError("The guard did not take over Use on the live bomb")
    wait_for_bomb(server, guard, site, live=0)
    print("PASS the guard takes over from the fallen defender and defuses the live bomb", flush=True)


def exercise_teamwork(server, defense):
    server.expect("Server Initialization Complete", 120)
    allies = []
    axis = []
    for _ in range(3):
        joined = server.expect(r"(bot\d+) has joined the (Allies|Axis)", 30)
        bot = Bot(joined[1], CLIENT_SLOTS + int(joined[1][3:]) - 1)
        if joined[2] == "Allies":
            allies.append(bot)
        else:
            axis.append(bot)
    if len(allies) != (1 if defense else 2):
        raise AssertionError(f"Unexpected team assignment: {allies}, {axis}")
    # The round can start as soon as both teams are present, before the third join.
    if "waittill trigger ctrlroom_bomb" not in server.output():
        server.expect("waittill trigger ctrlroom_bomb", 30)

    for name in ("net_enabled", "sv_gamespy", "com_updatecheck_enabled", "g_bot_objective_teamwork"):
        expect_cvar(server, name, 0)
    for bot in allies + axis:
        server.bot_command(bot, "notarget")
    if defense:
        return exercise_defense(server, allies[0], axis)

    first, second = sorted(allies, key=lambda bot: bot.slot)
    defender = axis[0]
    for bot in (first, second, defender):
        server.bot_command(bot, "freezecontrols 1")

    set_site(server, first, OTHER_SITE, 0)
    server.send("g_bot_objectives 1")
    expect_goal(server, first, "plant", PRIMARY_SITE)
    expect_goal(server, second, "plant", PRIMARY_SITE)
    print("PASS independent bots select the same site by default", flush=True)

    server.send("g_bot_objective_teamwork 1")
    expect_goal(server, second, "guard", PRIMARY_SITE)
    set_site(server, first, OTHER_SITE, 1)
    expect_goal(server, second, "plant", OTHER_SITE)
    set_site(server, first, OTHER_SITE, 0)
    expect_goal(server, second, "guard", PRIMARY_SITE)
    print("PASS teammates split available sites and guard a claimed site", flush=True)

    server.send("g_bot_objective_teamwork 0")
    expect_goal(server, second, "plant", PRIMARY_SITE)
    server.send("g_bot_objective_teamwork 1")
    expect_goal(server, second, "guard", PRIMARY_SITE)

    server.bot_command(first, "setteam axis")
    expect_goal(server, second, "plant", PRIMARY_SITE)
    if observe(server, first, team="axis").held:
        raise AssertionError("Former owner was still using the site after changing teams")
    server.bot_command(first, "setteam allies")
    expect_goal(server, first, "guard", PRIMARY_SITE)
    print("PASS a guard takes over when the handler changes teams", flush=True)

    # Give the fixture time to interrupt the actual stock interaction.
    fixture(server, defender, "duration", value=300)
    server.bot_command(first, "freezecontrols 0")
    server.bot_command(second, "freezecontrols 0")
    # A failed route can hand the bomb to the guard before either bot arrives.
    # Require the retry if the original assignment changed.
    start = server.offset
    use = server.expect(fr"bot objective: ({first.name}|{second.name}) use {PRIMARY_SITE}\b", 100)
    handler, guard = second, first
    if use[1] == first.name:
        route = server.output()[start:use.start()]
        if f"bot objective: {second.name} could not reach {PRIMARY_SITE}" not in route:
            raise AssertionError("The guard took the trigger from a reachable handler")
        handler, guard = first, second

    guard_state = wait_for_observation(server, guard, lambda state: 128 <= state.distance <= 384, "reach the guard area", 18)
    handler_state = observe(server, handler)
    if handler_state.live or not handler_state.held or guard_state.held:
        raise AssertionError("Expected the assigned handler alone to hold Use")

    # Holding Use takes priority over the entity-number tie breaker.
    server.send("g_bot_objective_teamwork 0")
    expect_goal(server, guard, "plant", PRIMARY_SITE)
    server.send("g_bot_objective_teamwork 1")
    expect_goal(server, guard, "guard", PRIMARY_SITE)
    if not observe(server, handler).held:
        raise AssertionError("Enabling teamwork interrupted the handler's Use")
    if re.search(fr"bot objective: {guard.name} use {PRIMARY_SITE}\b", server.output()):
        raise AssertionError("The guard tried to use the handler's trigger")
    print("PASS only the handler uses the trigger and keeps it when teamwork is re-enabled", flush=True)

    server.bot_command(handler, "hurt 1000")
    expect_goal(server, guard, "plant", PRIMARY_SITE)
    if observe(server, handler, alive=0).live:
        raise AssertionError("The handler completed planting before the handoff")
    fixture(server, defender, "duration", value=50)
    server.expect(fr"bot objective: {guard.name} use {PRIMARY_SITE}\b", 50)

    wait_for_observation(server, guard, lambda state: state.live == 1, "plant the bomb", 15)
    print("PASS the surviving bot takes over and plants through the stock trigger", flush=True)


def run_server(args, root):
    home = root / "home"
    home.mkdir()
    main = root / "main"
    main.mkdir()
    packs = {pack.name.lower(): pack for pack in (args.data / "main").iterdir() if pack.is_file()}
    for name in STOCK_PACKS:
        if name not in packs:
            raise RuntimeError(f"Missing stock pack {name} in the supplied game's main directory")
        (main / name).symlink_to(packs[name].resolve())
    if "pak6enuk.pk3" in packs:
        (main / "pak6enuk.pk3").symlink_to(packs["pak6enuk.pk3"].resolve())
    (main / "bot_teamwork_test.scr").write_text(FIXTURE, encoding="utf-8")
    (main / "bot_objectives_test.scr").write_text(OBJECTIVE_FIXTURE, encoding="utf-8")

    server = shutil.copy2(args.server, root / args.server.name)
    shutil.copy2(args.game, root / args.game.name)
    settings = {
        "fs_basepath": root,
        "fs_homepath": home,
        "dedicated": 1,
        "net_enabled": 0,
        "sv_gamespy": 0,
        "com_updatecheck_enabled": 0,
        "com_target_game": 0,
        "g_gametype": 4,
        "sv_maxclients": CLIENT_SLOTS,
        "sv_maxbots": 3,
        "sv_numbots": 3,
        "sv_sharedbots": 0,
        "g_bot0_team": "allies",
        "g_bot1_team": "axis" if args.defense else "allies",
        "g_bot2_team": "axis",
        "g_bot_weapons": "rifle",
        "g_bot_objectives": 0,
        "g_bot_objectives_debug": 1,
        "developer": 1,
        "thereisnomonkey": 1,
        "cheats": 1,
    }
    command = [server]
    for key, value in settings.items():
        command.extend(("+set", key, str(value)))
    command.extend(("+map", "obj/obj_team2"))

    log = root / "server.log"
    with log.open("wb") as stream, subprocess.Popen(
        command, cwd=root, env={**os.environ, "HOME": str(home)},
        stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT,
    ) as process:
        console = ServerConsole(process, log)
        try:
            exercise_teamwork(console, args.defense)
            console.send("quit")
            if process.wait(timeout=10) != 0:
                raise AssertionError(console.output()[-5500:])
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    parser.add_argument("--defense", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="openmohaa-bot-teamwork-") as directory:
        run_server(args, Path(directory))
