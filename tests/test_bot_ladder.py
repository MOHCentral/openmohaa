"""Exercise bot ladder movement on an offline Spearhead dedicated server."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
from typing import NamedTuple
from zipfile import ZipFile


MAP = "obj/mp_berlin_tow"
MAP_SCRIPT = f"maps/{MAP}.scr"
FIXTURE = Path(__file__).with_name("bot_ladder.scr")


def install_fixture(data, root, fixture=FIXTURE):
    for folder in ("main", "mainta"):
        (root / folder).mkdir()
        for pack in (data / folder).iterdir():
            if pack.is_file() and re.fullmatch(r"pak\d\w*\.pk3", pack.name, re.I):
                (root / folder / pack.name.lower()).symlink_to(pack.resolve())

    for pack in sorted((root / "mainta").glob("pak*.pk3"), reverse=True):
        with ZipFile(pack) as stock:
            script = next((name for name in stock.namelist() if name.lower() == MAP_SCRIPT), None)
            if script:
                # Start the fixture alongside the stock map script in the temporary profile.
                script_path = f"tests/{fixture.name}"
                with ZipFile(root / "mainta" / f"zz_{fixture.stem}_test.pk3", "w") as overlay:
                    overlay.writestr(MAP_SCRIPT, f"exec {script_path}\r\n".encode() + stock.read(script))
                    overlay.write(fixture, script_path)
                return
    raise RuntimeError("The Spearhead packs do not contain the Berlin map script")


def run_server(args, root, done_marker="BOT_LADDER_DONE"):
    home = root / "home"
    home.mkdir()
    server = shutil.copy2(args.server, root / args.server.name)
    shutil.copy2(args.game, root / args.game.name)
    settings = {
        "fs_basepath": root,
        "fs_homepath": home,
        "com_target_game": 1,
        "dedicated": 1,
        "net_enabled": 0,
        "sv_gamespy": 0,
        "com_updatecheck_enabled": 0,
        "developer": 1,
        "g_gametype": 1,
        "g_navigation_legacy": 0,
        "g_bot_initial_spawn_delay": 0,
        "sv_maxclients": 4,
        "sv_maxbots": 1,
        "sv_numbots": 1,
    }
    command = [server]
    for key, value in settings.items():
        command.extend(("+set", key, str(value)))
    command.extend(("+map", MAP))

    log = root / "server.log"
    with log.open("wb") as stream, subprocess.Popen(
        command, cwd=root, env={**os.environ, "HOME": str(home)},
        stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT,
    ) as proc:
        deadline = time.monotonic() + 95
        try:
            while time.monotonic() < deadline and proc.poll() is None:
                output = log.read_text(errors="replace")
                if done_marker in output.splitlines():
                    proc.stdin.write(b"quit\n")
                    proc.stdin.flush()
                    if proc.wait(timeout=5) == 0:
                        return output
                    break
                time.sleep(0.1)
            raise RuntimeError(f"Berlin fixture did not finish cleanly\n{log.read_text(errors='replace')[-3500:]}")
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()


class Sample(NamedTuple):
    state: str
    x: float
    z: float

    def on_ladder(self):
        return "LADDER" in self.state


def samples(output, scenario):
    return [
        Sample(state, float(x), float(z))
        for state, x, z in re.findall(
            rf"^BOT_LADDER_SAMPLE {scenario} (\w+) (-?[\d.]+) (-?[\d.]+)$", output, re.M
        )
    ]


def first(trace, condition, message, start=0):
    for i in range(start, len(trace)):
        if condition(trace[i]):
            return i
    raise AssertionError(message)


def verify(output):
    if "BOT_LADDER_PLAYER 1" not in output.splitlines():
        raise AssertionError("The fixture requires an actual server bot")

    ascent = samples(output, "ascent")
    climbing = first(ascent, lambda s: s.state.startswith("LADDER_UP_"), "Bot never climbed Berlin's ladder")
    exiting = first(ascent, lambda s: s.state == "GET_OFF_LADDER_TOP", "Bot never reached the top exit", climbing)
    first(ascent, lambda s: not s.on_ladder() and s.x < 2475 and s.z >= 24, "Bot never walked on the bridge", exiting)

    descent = samples(output, "descent")
    climbing = first(descent, lambda s: s.state.startswith("LADDER_DOWN_"), "Bot never descended the clear ladder")
    exiting = first(descent, lambda s: s.state == "GET_OFF_LADDER_BOTTOM", "Bot never reached the bottom exit", climbing)
    first(descent, lambda s: not s.on_ladder() and s.x > 2530 and s.z < -150, "Bot never walked below the bridge", exiting)

    blocked = samples(output, "blocked_exit")
    waiting = first(blocked, lambda s: s.state.startswith("LADDER_IDLE_") and s.z > -60, "Bot never reached the blocked exit")
    retreating = first(blocked, lambda s: s.state.startswith("LADDER_DOWN_"), "Bot did not reverse its climb", waiting)
    if not (10 <= retreating - waiting <= 30):
        raise AssertionError("The bot should wait for a stall before reversing and recover promptly")
    exiting = first(blocked, lambda s: s.state == "GET_OFF_LADDER_BOTTOM", "Bot did not take the clear exit", retreating)
    clear = first(blocked, lambda s: not s.on_ladder() and s.z < -150, "Bot did not leave the blocked ladder", exiting)
    cooldown = blocked[clear:clear + 15]
    if not (len(cooldown) == 15 and not any(s.on_ladder() for s in cooldown)):
        raise AssertionError("Bot immediately reused the failed ladder")

    if "BOT_LADDER_RETREAT_BLOCKED" not in output.splitlines():
        raise AssertionError("The retreat blocker was never placed")
    trapped = samples(output, "blocked_rung")
    retreating = first(trapped, lambda s: s.state.startswith("LADDER_DOWN_"), "Bot did not try the reverse climb")
    stopped = first(trapped, lambda s: s.state.startswith("LADDER_IDLE_"), "Bot did not reach the blocked rung", retreating)
    jumping = first(
        trapped, lambda s: not s.on_ladder() and s.x > 2534 and s.z > trapped[stopped].z + 8,
        "Bot did not jump clear after both climb directions stalled", stopped,
    )
    if not (10 <= jumping - stopped <= 30):
        raise AssertionError("The escape jump should follow a bounded retreat attempt")
    if any(s.state == "GET_OFF_LADDER_BOTTOM" for s in trapped[stopped:jumping]):
        raise AssertionError("The bottom exit was blocked")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path, help="stock game directory containing main and mainta")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="openmohaa-bot-ladder-") as tmp:
        root = Path(tmp)
        install_fixture(args.data, root)
        result = run_server(args, root)
    verify(result)
    print("PASS Berlin ladder ascent, descent, blocked exit and stalled climb")
