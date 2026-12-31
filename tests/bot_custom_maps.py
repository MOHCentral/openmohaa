"""Check bot navigation across maps with and without legacy nodes."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time


LEGACY_NODES = """\
    local.first = spawn info_pathnode
    local.first.origin = ( 848 792 384 )
    local.second = spawn info_pathnode
    local.second.origin = ( 784 792 384 )
"""

MAP_READY = """\
    level waittill spawn
    wait 1
    println "BOT_CUSTOM_MAPS ready"
end
"""

BOT_PROBE = """\
main local.check_route:
    println ("BOT_CUSTOM_MAPS bot " + self.netname + " " + self.isSpectator)
    if (local.check_route)
    {
        // Route between two stock starts on the same floor of Stalingrad.
        self.origin = ( -484 -610 49 )
        local.goal = spawn AttractiveNode
        local.goal.origin = ( -408 -808 49 )
        local.goal.priority = 100

        while ((vector_length (self.origin - local.goal.origin)) > 48)
            waitframe
        println "BOT_CUSTOM_MAPS reached goal"
    }
end
"""


def run_test(args, root):
    home = root / "home"
    home.mkdir()
    main = root / "main"
    main.mkdir()
    packs = {pack.name.lower(): pack for pack in (args.data / "main").iterdir() if pack.is_file()}
    for name in (f"pak{i}.pk3" for i in range(6)):
        (main / name).symlink_to(packs[name].resolve())
    if "pak6enuk.pk3" in packs:
        (main / "pak6enuk.pk3").symlink_to(packs["pak6enuk.pk3"].resolve())

    maps = main / "maps" / "dm"
    maps.mkdir(parents=True)
    (maps / "mohdm6.scr").write_text("main:\n" + MAP_READY, encoding="utf-8")
    (maps / "mohdm1.scr").write_text("main:\n" + LEGACY_NODES + MAP_READY, encoding="utf-8")
    (main / "bot_custom_maps_probe.scr").write_text(BOT_PROBE, encoding="utf-8")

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
        "g_gametype": 2,
        "sv_maxclients": 2,
        "sv_maxbots": 1,
        "sv_numbots": 1,
        "sv_sharedbots": 0,
        "g_bot0_team": "allies",
        "g_navigation_legacy": 1,
        "g_bot_custom_maps": 1,
        "developer": 1,
        "cheats": 1,
    }
    command = [server]
    for key, value in settings.items():
        command.extend(("+set", key, str(value)))
    command.extend(("+map", "dm/mohdm6"))

    log = root / "server.log"
    with log.open("wb") as output, subprocess.Popen(
        command, cwd=root, env={**os.environ, "HOME": str(home)},
        stdin=subprocess.PIPE, stdout=output, stderr=subprocess.STDOUT,
    ) as process:
        offset = 0

        def send(command):
            process.stdin.write((command + "\n").encode())
            process.stdin.flush()

        def expect_output(marker, timeout):
            nonlocal offset
            deadline = time.monotonic() + timeout
            while process.poll() is None and time.monotonic() < deadline:
                stdout = log.read_text(errors="replace")
                end = stdout.find(marker, offset)
                if end >= 0:
                    result = stdout[offset:end]
                    offset = end + len(marker)
                    return result
                time.sleep(0.05)
            raise AssertionError(f"Missing {marker!r}\n{log.read_text(errors='replace')[-3500:]}")

        def expect_map(scenario, recast, has_nodes=False):
            result = expect_output("BOT_CUSTOM_MAPS ready", 30)
            if ("Recast navigation mesh(es) generated" in result) != recast:
                raise AssertionError(f"{scenario}: expected Recast={recast}\n{result[-3500:]}")
            if has_nodes and "Number of nodes: 2" not in result.splitlines():
                raise AssertionError(f"{scenario}: fixture nodes were not built\n{result[-3500:]}")
            # Reserved bot slots start after the regular player slots.
            send(f"script *{settings['sv_maxclients']} exec bot_custom_maps_probe.scr {int(recast)}")
            expect_output("BOT_CUSTOM_MAPS bot bot1 0", 5)
            if recast:
                expect_output("BOT_CUSTOM_MAPS reached goal", 8)
            print(f"PASS {scenario}", flush=True)

        try:
            expect_map("Recast fallback on a map without legacy nodes", recast=True)
            send("g_bot_custom_maps")
            expect_output('"g_bot_custom_maps" is:"1" default:"0"', 5)
            send("map dm/mohdm1")
            expect_map("Legacy navigation on a map with nodes", recast=False, has_nodes=True)
            send("map dm/mohdm6")
            expect_map("Recast fallback after rotating back", recast=True)
            send("set g_bot_custom_maps 0\nmap dm/mohdm6")
            expect_map("Forced legacy navigation with the fallback disabled", recast=False)
            send("set g_navigation_legacy 0\nmap dm/mohdm6")
            expect_map("Normal Recast navigation with the fallback disabled", recast=True)
            send("quit")
            if process.wait(timeout=10) != 0:
                raise AssertionError(log.read_text(errors="replace")[-3500:])
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="openmohaa-bot-custom-maps-") as temp:
        run_test(options, Path(temp))
