"""Exercise team spawn selection on stock maps in isolated, offline servers."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import zipfile


PLAYER = re.compile(
    r"TEAM_SPAWN player (allies|axis) "
    r"\(\s*([-\d.]+)\s+([-\d.]+)\s+([-\d.]+)\s*\) "
    r"view \(\s*([-\d.]+)\s+([-\d.]+)\s+([-\d.]+)\s*\)"
)

CASES = (
    {
        "name": "tdm_scripted",
        "map": "dm/mohdm6",
        "script": "maps/DM/mohdm6.scr",
        "gametype": 2,
        "points": {
            "allies": (((-420, -845, 288), 135), ((-888, -716, 292), 45)),
            "axis": (((728, 1080, 524), 315), ((920, 1080, 524), 225)),
        },
    },
    {
        "name": "objective_scripted",
        "map": "obj/obj_team1",
        "script": "maps/obj/obj_team1.scr",
        "gametype": 4,
        "points": {
            "allies": (((-1080, 4976, -136), 135), ((-984, 5192, -144), 45)),
            "axis": (((2304, 512, -310), 315), ((3680, 1888, -274), 225)),
        },
    },
    {
        "name": "tdm_neutral_fallback",
        "map": "dm/mohdm6",
        "script": "maps/DM/mohdm6.scr",
        "gametype": 2,
        "neutral": True,
    },
)


# Stock servers require Objective maps under obj/. Load the unmodified
# deathmatch geometry there for this run with the same scripted team points.
OBJECTIVE_ON_DM = dict(CASES[0], name="objective_on_dm", map="obj/mohdm6", script="maps/obj/mohdm6.scr", gametype=4)
CASES += (
    OBJECTIVE_ON_DM,
    dict(CASES[0], name="balanced_preferences"),
    dict(CASES[0], name="all_disabled", disabled=True),
    dict(CASES[0], name="reenabled", disabled=True, reenable=True),
)

# Simulate a mod that places team starts 32 units above a ground trace.
# The second pair touches at the edge of the linked player bounds.
CASES += tuple(dict(OBJECTIVE_ON_DM, name=f"crowded_{gap}", separation=gap) for gap in (0, 32))


def vector(value):
    return "( " + " ".join(str(part) for part in value) + " )"


def script_for(case):
    lines = ["main:"]
    if not case.get("neutral"):
        lines += [
            "    for (local.i = 1; local.i <= $playerstart.size; local.i++)",
            "    {",
            "        $playerstart[local.i] disablespawn",
            "    }",
        ]
    lines += [
        "    level waittill prespawn",
        "    thread monitor",
        "    level waittill spawn",
    ]
    if case.get("neutral"):
        lines += [
            "    removearchivedclass PlayerAlliedDeathmatchStart",
            "    removearchivedclass PlayerAxisDeathmatchStart",
            '    println ("TEAM_SPAWN starts " + $playerstart.size)',
        ]
    elif "separation" in case:
        lines += [
            "    local.a = spawn info_player_allied",
            "    local.a.origin = ( -724 -616 64.125 )",
            "    local.a angle 45",
            "    local.b = spawn info_player_axis",
            f"    local.b.origin = ( {-724 + case['separation']} -616 64.125 )",
            "    local.b angle 135",
        ]
    elif not case.get("disabled"):
        for team, (blocked, free) in case["points"].items():
            for label, (origin, angle) in (("blocked", blocked), ("free", free)):
                lines += [
                    f"    local.{team}_{label} = spawn info_player_{'allied' if team == 'allies' else 'axis'}",
                    f"    local.{team}_{label}.origin = {vector(origin)}",
                    f"    local.{team}_{label} angle {angle}",
                ]
            lines += [
                f'    local.{team}_blocker = spawn "models/fx/dummy.tik"',
                f"    local.{team}_blocker.origin = {vector(blocked[0])}",
                f"    local.{team}_blocker setsize ( -16 -16 0 ) ( 16 16 96 )",
                f"    local.{team}_blocker solid",
            ]
    if case.get("reenable"):
        lines += [
            "    while ($player.size < 2)",
            "        waitframe",
            "    wait 2",
            '    println ("TEAM_SPAWN enabling " + $playerstart.size)',
            "    for (local.i = 1; local.i <= $playerstart.size; local.i++)",
            "    {",
            "        $playerstart[local.i] enablespawn",
            "    }",
            "    wait 3",
        ]
    lines += [
        '    println "TEAM_SPAWN ready"',
        "end",
        "",
        "monitor:",
        "    while (1)",
        "    {",
        "        level waittill playerspawn",
        "        local.p = parm.other",
        '        println ("TEAM_SPAWN player " + local.p.dmteam + " " + local.p.origin + " view " + local.p.viewangles + " spectator " + local.p.isSpectator)',
        "    }",
        "end",
        "",
    ]
    return "\n".join(lines)


def team_spawns(log):
    result = {}
    for match in PLAYER.finditer(log):
        result.setdefault(
            match.group(1),
            (tuple(float(match.group(i)) for i in (2, 3, 4)),
             tuple(float(match.group(i)) for i in (5, 6, 7))),
        )
    return result


def run_case(args, case):
    with tempfile.TemporaryDirectory(prefix="openmohaa-team-spawn-") as temp:
        root = Path(temp)
        home = root / "home"
        home.mkdir()
        main = root / "main"
        main.mkdir()
        for pack in (args.data / "main").iterdir():
            if re.fullmatch(r"pak[0-9]+\.pk3", pack.name, re.IGNORECASE):
                (main / pack.name.lower()).symlink_to(pack.resolve())
        if not (main / "pak5.pk3").exists():
            raise RuntimeError("Stock AA pak5.pk3 is required for the spawn tests")

        script = main / case["script"]
        script.parent.mkdir(parents=True)
        script.write_text(script_for(case))
        if case["map"] == "obj/mohdm6":
            with zipfile.ZipFile(main / "pak5.pk3") as pack:
                script.with_suffix(".bsp").write_bytes(pack.read("maps/DM/mohdm6.bsp"))
        server = shutil.copy2(args.server, root / args.server.name)
        shutil.copy2(args.game, root / args.game.name)
        cmd = [str(server)]
        settings = {
            "fs_basepath": root,
            "fs_homepath": home,
            "com_target_game": 0,
            "dedicated": 1,
            "developer": 1,
            "net_enabled": 0,
            "sv_gamespy": 0,
            "com_updatecheck_enabled": 0,
            "g_navigation_legacy": 1,
            "g_gametype": case["gametype"],
            "sv_maxclients": 2,
            "sv_maxbots": 2,
            "sv_numbots": 2,
            "g_bot_initial_spawn_delay": 2,
        }
        if case["name"] == "balanced_preferences":
            # Both preferences are queued before either bot joins. Balance
            # must be checked at join time to put the second bot on Axis.
            settings.update(sv_sharedbots=0, g_teambalance=1, g_bot0_team="allies", g_bot1_team="allies")
        for key, value in settings.items():
            cmd.extend(("+set", key, str(value)))
        cmd.extend(("+map", case["map"]))

        log_file = root / "server.log"
        with log_file.open("wb") as output:
            proc = subprocess.Popen(
                cmd, cwd=root, env={**os.environ, "HOME": str(home)},
                stdin=subprocess.PIPE, stdout=output, stderr=subprocess.STDOUT,
            )
            try:
                deadline = time.monotonic() + 35
                while time.monotonic() < deadline and proc.poll() is None:
                    log = log_file.read_text(errors="replace")
                    if "TEAM_SPAWN ready" in log and len(team_spawns(log)) == 2:
                        time.sleep(1)
                        break
                    time.sleep(0.1)
                if proc.poll() is None:
                    proc.stdin.write(b"quit\n")
                    proc.stdin.flush()
                    proc.wait(timeout=10)
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()

        log = log_file.read_text(errors="replace")
        spawns = team_spawns(log)
        evidence = "\n".join(line for line in log.splitlines() if "TEAM_SPAWN" in line or "telefrag" in line)
        if proc.returncode != 0 or "TEAM_SPAWN ready" not in log or set(spawns) != {"allies", "axis"}:
            raise AssertionError(f"{case['name']}: server did not spawn both teams (exit {proc.returncode})\n{evidence}\n{log[-1200:]}")
        if "telefragged" in log:
            raise AssertionError(f"{case['name']}: unexpected telefrag\n{evidence}")

        states = re.compile(r"TEAM_SPAWN player (allies|axis) .* spectator ([01])")
        if case.get("disabled"):
            before, marker, after = log.partition("TEAM_SPAWN enabling 76")
            if sorted(states.findall(before)) != [("allies", "1"), ("axis", "1")]:
                raise AssertionError(f"Expected both players to wait as spectators\n{evidence}")
            if case.get("reenable"):
                if not marker or set(states.findall(after)) != {("allies", "0"), ("axis", "0")}:
                    raise AssertionError(f"Expected both teams to return to play after enabling starts\n{evidence}")
                spawns = team_spawns(after)
        elif "separation" in case:
            # Either team can spawn first. The other needs a nearby floor
            # location while keeping its own orientation.
            offsets = 0
            for team, (origin, angles) in spawns.items():
                x = -724 if team == "allies" else -724 + case["separation"]
                yaw = 45 if team == "allies" else 135
                if angles != (0, yaw, 0) or (team, "0") not in states.findall(log):
                    raise AssertionError(f"Expected a live {team} spawn facing {yaw}\n{evidence}")
                if origin == (x, -616, 65.125):
                    continue
                if abs(origin[0] - x) != 48 or abs(origin[1] + 616) != 48 or abs(origin[2] - 33.125) > 1:
                    raise AssertionError(f"Unexpected {team} fallback at {origin}\n{evidence}")
                offsets += 1
            if offsets != 1:
                raise AssertionError(f"Expected one nearby spawn\n{evidence}")
        elif case.get("neutral"):
            if "TEAM_SPAWN starts 26" not in log:
                raise AssertionError(f"{case['name']}: team starts were not removed\n{evidence}")
            for team, (origin, _) in spawns.items():
                if all(abs(a - b) < 1 for a, b in zip(origin, (448, -160, 49))):
                    raise AssertionError(f"{case['name']}: {team} used the generic player start\n{evidence}")
        else:
            for team, (origin, angles) in spawns.items():
                expected_origin, expected_yaw = case["points"][team][1]
                expected_origin = (*expected_origin[:2], expected_origin[2] + 1)
                if any(abs(a - b) > 1 for a, b in zip(origin, expected_origin)):
                    raise AssertionError(f"{case['name']}: {team} used {origin}, expected {expected_origin}\n{evidence}")
                if abs(angles[0]) > 1 or abs(angles[2]) > 1 or abs((angles[1] - expected_yaw + 180) % 360 - 180) > 1:
                    raise AssertionError(f"{case['name']}: {team} view {angles}, expected level pitch and yaw {expected_yaw}\n{evidence}")
        print(f"PASS {case['name']}: {spawns}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    options = parser.parse_args()
    for scenario in CASES:
        run_case(options, scenario)
