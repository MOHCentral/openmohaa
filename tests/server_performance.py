"""Run dedicated server checks with local stock data on Linux or macOS."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time


PROFILES = Path(__file__).resolve().parents[1] / "examples" / "server"
CASES = (
    ("standard.cfg", 20, 25000),
    ("large-snapshots.cfg", 20, 50000),
    ("experimental-40hz.cfg", 40, 50000),
)


def check(args, profile, fps, cap):
    with tempfile.TemporaryDirectory(prefix="openmohaa-") as tmp:
        root = Path(tmp)
        home = root / "home"
        home.mkdir()
        folders = ("main", "mainta") if args.spearhead else ("main",)
        for folder in folders:
            target = root / folder
            target.mkdir()
            for pack in (args.data / folder).iterdir():
                if pack.is_file() and re.fullmatch(r"pak\d\w*\.pk3", pack.name, re.I):
                    (target / pack.name.lower()).symlink_to(pack.resolve())

        shutil.copy2(PROFILES / profile, root / folders[-1])
        shutil.copy2(args.game, root / ("game" + args.game.suffix))
        server = shutil.copy2(args.server, root / "omohaaded")
        settings = {
            "fs_basepath": root,
            "fs_homepath": home,
            "com_target_game": int(args.spearhead),
            "dedicated": 1,
            "net_enabled": 0,
            "sv_gamespy": 0,
            "com_updatecheck_enabled": 0,
            "g_gametype": 2,
            "sv_maxclients": 8,
            "sv_maxbots": 0,
        }
        cmd = [server]
        for key, value in settings.items():
            cmd.extend(["+set", key, str(value)])
        cmd.extend(["+exec", profile, "+map", "dm/mohdm1"])
        log = root / "server.log"
        with log.open("wb") as stream, subprocess.Popen(
            cmd, cwd=root, env={**os.environ, "HOME": str(home)},
            stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT,
        ) as proc:
            offset = 0

            def expect(pattern, timeout=8):
                nonlocal offset
                deadline = time.monotonic() + timeout
                while True:
                    output = log.read_text(errors="replace")
                    match = re.compile(pattern, re.I).search(output, offset)
                    if match:
                        offset = match.end()
                        return match
                    if proc.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError(f"Missing {pattern!r} in {profile}\n{output[-1200:]}")
                    time.sleep(0.05)

            def send(line):
                proc.stdin.write((line + "\n").encode())
                proc.stdin.flush()

            try:
                expect("Server Initialization Complete", 90)
                values = {
                    "sv_fps": fps,
                    "sv_minRate": 0,
                    "sv_maxRate": cap,
                    "sv_netoptimize": 0,
                    "g_showweaponfire": 0,
                }
                for key, value in values.items():
                    send(key)
                    expect(fr'"{key}" is:"{value}(?:\^7)?"')
                send("sv_perf")
                expect("sv_perf: inactive")
                send("sv_perf reset")
                expect("sv_perf: reset")
                time.sleep(2)
                send("sv_perf")
                expect(fr"sv_perf: sv_fps {fps}, .* budget {1000 // fps} ms")
                for name in ("game", "send"):
                    expect(fr"{name} +n=[1-9]\d* avg=")
                expect("snapshots=0 rate_delays=0 queue_delays=0")
                send("sv_perf stop")
                expect("sv_perf: stopped")
                send("sv_perf")
                expect("sv_perf: inactive")
                send("sv_perf reset")
                expect("sv_perf: reset")
                send("restart")
                expect("Server Initialization Complete", 45)
                send("sv_perf")
                expect("sv_perf: inactive")
                send("sv_perf reset")
                expect("sv_perf: reset")
                send("set sv_fps 30")
                expect("sv_fps 30 can give uneven snapshot intervals")
                expect("sv_perf: stopped after sv_fps change")
                send("set sv_fps 0")
                send("wait 200")
                send("sv_fps")
                expect(r'"sv_fps" is:"20(?:\^7)?"')
                send("quit")
                if proc.wait(timeout=10) != 0:
                    raise RuntimeError(f"Server failed to shut down for {profile}")
            finally:
                if proc.poll() is None:
                    proc.kill()
        print(f"PASS {profile}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path, help="game.so or game.dylib")
    parser.add_argument("--data", required=True, type=Path, help="stock game directory containing main")
    parser.add_argument("--spearhead", action="store_true", help="also load mainta")
    options = parser.parse_args()
    for case in CASES:
        check(options, *case)
