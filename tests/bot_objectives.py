"""Exercise both bot roles on the stock V2 Rocket map in an offline dedicated server."""

import argparse
from contextlib import contextmanager
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
from typing import NamedTuple


STOCK_PACKS = tuple(f"pak{i}.pk3" for i in range(6))
CLIENT_SLOTS = 2
FIXTURE = """\
main local.action local.site local.defender_number:
    if (local.action == "end_round")
    {
        println "objective test: ending round"
        teamwin axis
        end
    }

    local.bomb = $(local.site)
    if (local.action == "challenge")
    {
        local.defender = getentity local.defender_number
        // Use an Axis start from the stock BSP for each approach. Random
        // starts can put the defender several floors away from the trigger.
        if (local.site == "v2_explode")
            local.spawn = ( 1808 2504 -504 )
        else
            local.spawn = ( 1744 2832 8 )
        local.health = local.defender.health

        // Check both sides of the planter's view for an elevated defender.
        // This puts the defender above the direct walking route from the bomb.
        local.visible = 0
        local.mins = local.defender.getmins
        local.maxs = local.defender.getmaxs
        // A lower ceiling can block the highest position in the control room.
        for (local.height = 96; local.height >= 24 && !local.visible; local.height *= 0.5)
        {
            for (local.distance = 88; local.distance >= 40 && !local.visible; local.distance -= 16)
            {
                for (local.offset = -25; local.offset <= 25; local.offset += 50)
                {
                    local.yaw = self.angles[1] + local.offset
                    local.position = self.origin + (angles_toforward (0 local.yaw 0)) * local.distance + (0 0 local.height)
                    if (!(sighttrace (local.position + (0 0 1)) (local.position + (0 0 2)) 1 local.mins local.maxs))
                        continue
                    local.defender.origin = local.position
                    // Player sight uses the eye position from the latest user command.
                    waitframe
                    local.visible = (self cansee local.defender 80)
                    if (local.visible)
                        break
                }
            }
        }
        local.aimed = (self cansee local.defender 20)
        println "objective test: contact " local.defender.netname " held=" self.useheld " visible=" local.visible " aimed=" local.aimed

        // Keep a hit from ending the round before the planter can resume.
        local.defender.health = 1000
        local.defender notarget 0
        local.deadline = level.time + 4
        local.released = 0
        local.fired = 0
        while (level.time < local.deadline)
        {
            waitframe
            if (!self.useheld)
            {
                local.released = 1
                if (self.primaryfireheld)
                    local.fired = 1
            }
            if (local.fired && local.defender.health < 1000)
                break
        }

        local.hit = (local.defender.health < 1000)
        local.live = (local.bomb.live == 1)
        local.defender notarget 1
        local.defender.origin = local.spawn
        local.defender.velocity = ( 0 0 0 )
        local.defender.health = local.health
        println "objective test: combat released=" local.released " fired=" local.fired " hit=" local.hit " live=" local.live
        end
    }

    if (local.action == "leave_site")
    {
        // Leave the trigger clear for the defender, but don't plant a second bomb.
        while ((vector_length (self.origin - local.bomb.origin)) < 192)
            waitframe
        self freezecontrols 1
        println "objective test: planter clear of site"
        end
    }

    local.live = (local.bomb.live == 1)
    local.exploded = (local.bomb.exploded == 1)
    println "objective test: " self.netname " " local.site " live=" local.live " exploded=" local.exploded " planted=" level.bomb_set " held=" self.useheld
end
"""


class Bot(NamedTuple):
    name: str
    slot: int


class BombState(NamedTuple):
    live: int
    exploded: int
    planted: int
    held: int


class ServerConsole:
    def __init__(self, process, log):
        self.process = process
        self.log = log
        self.offset = 0

    def output(self):
        return self.log.read_text(errors="replace")

    def expect(self, pattern, timeout=10):
        deadline = time.monotonic() + timeout
        expression = re.compile(pattern, re.MULTILINE)
        while time.monotonic() < deadline:
            match = expression.search(self.output(), self.offset)
            if match:
                self.offset = match.end()
                return match
            if self.process.poll() is not None:
                break
            time.sleep(0.05)
        raise AssertionError(f"Missing {pattern!r}\n{self.output()[-5500:]}")

    def send(self, command):
        self.process.stdin.write((command + "\n").encode())
        self.process.stdin.flush()

    def bot_command(self, bot, command):
        self.send(f"script *{bot.slot} {command}")

    def state(self, bot, site):
        self.bot_command(bot, f"exec bot_objectives_test.scr observe {site}")
        match = self.expect(
            fr"objective test: {bot.name} {site} live=(\d+) exploded=(\d+) planted=(\d+) held=(\d+)"
        )
        return BombState(*(int(value) for value in match.groups()))


@contextmanager
def stock_server(server, game, data):
    with tempfile.TemporaryDirectory(prefix="openmohaa-bot-objectives-") as directory:
        root = Path(directory)
        home = root / "home"
        home.mkdir()
        main = root / "main"
        main.mkdir()
        packs = {pack.name.lower(): pack for pack in (data / "main").iterdir() if pack.is_file()}
        for name in STOCK_PACKS:
            if name not in packs:
                raise RuntimeError(f"Missing stock pack {name} in the supplied game's main directory")
            (main / name).symlink_to(packs[name].resolve())
        if "pak6enuk.pk3" in packs:
            (main / "pak6enuk.pk3").symlink_to(packs["pak6enuk.pk3"].resolve())
        (main / "bot_objectives_test.scr").write_text(FIXTURE, encoding="utf-8")

        executable = shutil.copy2(server, root / server.name)
        shutil.copy2(game, root / game.name)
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
            "sv_maxbots": 2,
            "sv_numbots": 2,
            "sv_sharedbots": 0,
            "g_bot0_team": "allies",
            "g_bot1_team": "axis",
            "g_bot_weapons": "smg",
            "g_bot_objectives_debug": 1,
            "developer": 1,
            "thereisnomonkey": 1,
            "cheats": 1,
        }
        command = [executable]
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
                yield console
                console.send("quit")
                if process.wait(timeout=10) != 0:
                    raise AssertionError(console.output()[-5500:])
            finally:
                if process.poll() is None:
                    process.kill()


def stock_teams(server):
    server.expect("Server Initialization Complete", 120)
    teams = {}
    for _ in range(2):
        joined = server.expect(r"(bot\d+) has joined the (Allies|Axis)", 30)
        teams[joined[2]] = joined[1]
    if set(teams) != {"Allies", "Axis"}:
        raise AssertionError(teams)
    server.expect("waittill trigger ctrlroom_bomb", 30)

    # Reserved bots follow the regular client slots and use one-based names.
    return tuple(Bot(teams[team], CLIENT_SLOTS + int(teams[team][3:]) - 1) for team in ("Allies", "Axis"))


def expect_cvar(server, name, value):
    server.send(name)
    server.expect(fr'"{name}" is:"{value}(?:\^7)?"')


def wait_for_bomb(server, bot, site, live):
    deadline = time.monotonic() + 14
    while time.monotonic() < deadline:
        state = server.state(bot, site)
        if state.live == live and state.planted == live and state.exploded == 0:
            return
        time.sleep(0.15)
    raise AssertionError(f"{site} did not reach live={live}\n{server.output()[-5500:]}")


def test_stock_round(server):
    allies, axis = stock_teams(server)
    for name in ("net_enabled", "sv_gamespy", "com_updatecheck_enabled", "g_bot_objectives"):
        expect_cvar(server, name, 0)
    if "bot objective:" in server.output():
        raise AssertionError(server.output()[-5500:])
    print("PASS stock Objective round with bot objectives off by default", flush=True)

    # Keep combat out of the navigation check. The defender waits at its stock spawn.
    for bot in (allies, axis):
        server.bot_command(bot, "notarget")
    server.bot_command(axis, "freezecontrols 1")
    server.send("g_bot_objectives 1")

    goal = server.expect(fr"bot objective: {allies.name} plant (\w+) \((\d+) units away\)", 10)
    if int(goal[2]) <= 128:
        raise AssertionError(goal[0])
    # A path retry can change sites before the first press. Interrupt that
    # press before the planter has time to arm either bomb.
    site = server.expect(fr"bot objective: {allies.name} use (\w+)\b", 125)[1]
    if site != goal[1] and not re.search(fr"bot objective: {allies.name} plant {site}\b", server.output()):
        raise AssertionError(f"Used {site} without selecting a new planting goal")
    state = server.state(allies, site)
    if state != BombState(0, 0, 0, 1):
        raise AssertionError(state)
    server.send("g_bot_objectives 0")
    server.expect(fr"bot objective: {allies.name} released use")
    server.expect(r"failed useheld check\s*0")
    state = server.state(allies, site)
    if state != BombState(0, 0, 0, 0):
        raise AssertionError(state)
    print("PASS disabling objectives released Use and interrupted the stock plant", flush=True)

    server.send("g_bot_objectives 1")
    server.expect(fr"bot objective: {allies.name} use {site}\b", 25)
    server.bot_command(allies, f"exec bot_objectives_test.scr challenge {site} {axis.slot}")
    contact = server.expect(fr"objective test: contact {axis.name} held=(\d) visible=(\d) aimed=(\d)")
    if contact.groups() != ("1", "1", "0"):
        raise AssertionError(contact[0])
    combat = server.expect(r"objective test: combat released=(\d) fired=(\d) hit=(\d) live=(\d)")
    if combat.groups() != ("1", "1", "1", "0"):
        raise AssertionError(combat[0])
    print("PASS planter released Use and shot a visible Axis defender", flush=True)

    server.expect(fr"bot objective: {allies.name} use {site}\b", 25)
    wait_for_bomb(server, allies, site, live=1)
    print(f"PASS Allies navigated from spawn, resumed planting and armed {site} via the stock trigger", flush=True)

    server.bot_command(allies, f"exec bot_objectives_test.scr leave_site {site}")
    server.bot_command(axis, "freezecontrols 0")
    server.expect("objective test: planter clear of site", 10)
    server.expect(fr"bot objective: {axis.name} use {site}\b", 38)
    goal = re.search(fr"bot objective: {axis.name} defuse {site} \((\d+) units away\)", server.output())
    if goal is None or int(goal[1]) <= 128:
        raise AssertionError(server.output()[-5500:])
    wait_for_bomb(server, axis, site, live=0)
    print(f"PASS Axis navigated from spawn and defused {site} via the stock trigger", flush=True)

    # Use the normal round transition after declaring a winner in the test fixture.
    server.bot_command(axis, "exec bot_objectives_test.scr end_round")
    server.expect("objective test: ending round")
    server.expect("Server Initialization Complete", 120)
    server.expect(r"bot\d+ has entered the battle", 30)
    goal = server.expect(r"bot objective: (bot\d+) plant (\w+)", 30)
    planter = next(bot for bot in (allies, axis) if bot.name == goal[1])
    state = server.state(planter, goal[2])
    if (state.live, state.exploded, state.planted) != (0, 0, 0):
        raise AssertionError(state)
    print("PASS next stock round acquired a fresh planting goal", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", type=Path, default=os.environ.get("OPENMOHAA_TEST_GAME_DATA"))
    args = parser.parse_args()
    if not args.data or not (args.data / "main").is_dir():
        parser.error("--data must name the local stock game directory containing main")
    with stock_server(args.server.resolve(), args.game.resolve(), args.data.resolve()) as console:
        test_stock_round(console)
