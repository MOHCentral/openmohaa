#!/usr/bin/env python3
"""Exercise scripted and stock TOW objectives on a private, offline server."""

import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time
import zipfile


MAP_SCRIPT = "maps/obj/MP_Kasserine_TOW.scr"
MARKERS = (
    "TOW_TEST stock",
    "TOW_TEST selected",
    "TOW_TEST reset",
    "TOW_TEST moved",
    "TOW_TEST removed",
)
TEST_THREAD = """
tow_compass_test:
    thread init_objectives
    println "TOW_TEST stock"
    local.ball = spawn func_objective "targetname" "tow_test_ball" "origin" "100 200 300"
    local.obj = spawn func_towobjective "ObjectiveNbr" "19" "origin" "10 20 30" "target" "tow_test_ball"
    local.obj SetCurrent 0
    local.obj SetCurrent 1
    println "TOW_TEST selected"
    setcurrentobjective 0
    println "TOW_TEST reset"
    local.obj SetCurrent 0
    local.obj SetCurrent 1
    wait 0.2
    local.ball.origin = ( 300 200 100 )
    println "TOW_TEST moved"
    wait 0.2
    local.obj remove
    println "TOW_TEST removed"
end
"""


def stock_packs(folder):
    return sorted(
        (path for path in folder.glob("*.pk3") if re.fullmatch(r"pak\d+(?:enuk)?\.pk3", path.name, re.I)),
        key=lambda path: int(re.search(r"\d+", path.stem).group()),
    )


def make_profile(data_root, temp_root):
    base = temp_root / "data"
    for game in ("main", "mainta", "maintt"):
        packs = stock_packs(data_root / game)
        if not packs:
            raise RuntimeError(f"No stock packs found in {data_root / game}")
        game_dir = base / game
        game_dir.mkdir(parents=True)
        for pack in packs:
            (game_dir / pack.name).symlink_to(pack)

    script = None
    for pack in reversed(stock_packs(data_root / "maintt")):
        with zipfile.ZipFile(pack) as archive:
            if MAP_SCRIPT in archive.namelist():
                script = archive.read(MAP_SCRIPT).decode("latin-1")
                break
    if script is None:
        raise RuntimeError(f"{MAP_SCRIPT} missing from stock Breakthrough packs")

    lines = script.splitlines()
    spawn_lines = [index for index, line in enumerate(lines) if line.strip().lower() == "level waittill spawn"]
    if len(spawn_lines) != 1:
        raise RuntimeError("Unexpected stock TOW script layout")
    lines.insert(spawn_lines[0] + 1, "    thread tow_compass_test")
    script_path = temp_root / "profile" / "maintt" / MAP_SCRIPT
    script_path.parent.mkdir(parents=True)
    script_path.write_text("\n".join(lines) + "\n" + TEST_THREAD, encoding="latin-1")
    return base, temp_root / "profile"


def run(server, game, data_root):
    if server.parent != game.parent:
        raise RuntimeError("The dedicated executable and game module must share a directory")

    with tempfile.TemporaryDirectory(prefix="openmohaa-tow-compass-") as temp_name:
        temp_root = Path(temp_name)
        base, profile = make_profile(data_root, temp_root)
        log_path = temp_root / "dedicated.log"
        command = [
            str(server),
            "+set", "com_target_game", "2",
            "+set", "fs_basepath", str(base),
            "+set", "fs_homepath", str(profile),
            "+set", "net_enabled", "0",
            "+set", "sv_gamespy", "0",
            "+set", "com_updatecheck_enabled", "0",
            "+set", "developer", "1",
            "+set", "g_gametype", "5",
            "+set", "sv_pure", "0",
            "+map", "obj/MP_Kasserine_TOW",
        ]
        environment = os.environ.copy()
        environment["HOME"] = str(temp_root)
        with log_path.open("wb") as log:
            process = subprocess.Popen(command, cwd=server.parent, env=environment, stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT)
            try:
                deadline = time.monotonic() + 25
                while process.poll() is None and time.monotonic() < deadline:
                    if MARKERS[-1] in log_path.read_text(encoding="latin-1", errors="replace"):
                        break
                    time.sleep(0.1)
            finally:
                if process.poll() is None:
                    process.stdin.write(b"quit\n")
                    process.stdin.flush()
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait()

        output = log_path.read_text(encoding="latin-1", errors="replace")
        missing = [marker for marker in MARKERS if marker not in output]
        loaded_game = f"Sys_GetGameAPI({game.name}): succeeded" in output
        if missing or process.returncode != 0 or not loaded_game:
            tail = "\n".join(output.splitlines()[-35:])
            raise RuntimeError(f"TOW script check failed (exit {process.returncode}, missing {missing}):\n{tail}")
        print("Offline dedicated TOW script check passed: " + ", ".join(MARKERS))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    args = parser.parse_args()
    run(args.server.resolve(), args.game.resolve(), args.data.resolve())
