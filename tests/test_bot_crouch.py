"""Exercise crouch clearance with a stock map and an offline dedicated bot."""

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


MAP = "dm/mohdm1"
FIXTURE = Path(__file__).with_name("bot_crouch.scr")


def run_fixture(server, game, data, root, recovery):
    home = root / "home"
    main = root / "main"
    home.mkdir()
    main.mkdir()
    for pack in (data / "main").iterdir():
        if pack.is_file() and re.fullmatch(r"pak(?:[0-7]|6[a-z]{4})\.pk3", pack.name, re.I):
            (main / pack.name.lower()).symlink_to(pack.resolve())
    with ZipFile(main / "zz_bot_crouch_test.pk3", "w") as overlay:
        overlay.write(FIXTURE, f"maps/{MAP}.scr")

    executable = shutil.copy2(server, root / server.name)
    shutil.copy2(game, root / game.name)
    settings = {
        "fs_basepath": root,
        "fs_homepath": home,
        "com_target_game": 0,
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
    if recovery:
        settings["g_bot_recovery"] = 1
    command = [executable]
    for key, value in settings.items():
        command.extend(("+set", key, str(value)))
    command.extend(("+map", MAP))

    log = root / "server.log"
    with log.open("wb") as stream, subprocess.Popen(
        command, cwd=root, env={**os.environ, "HOME": str(home)},
        stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT,
    ) as process:
        deadline = time.monotonic() + 60
        try:
            while time.monotonic() < deadline and process.poll() is None:
                output = log.read_text(errors="replace")
                if "BOT_CROUCH_DONE" in output.splitlines():
                    process.stdin.write(b"quit\n")
                    process.stdin.flush()
                    if process.wait(timeout=5) == 0:
                        return output
                    break
                time.sleep(0.1)
            raise RuntimeError(f"Crouch fixture did not finish cleanly\n{log.read_text(errors='replace')[-4500:]}")
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()


class Sample(NamedTuple):
    state: str
    x: float
    y: float
    z: float
    height: float

    def crouched(self):
        return self.state.startswith("CROUCH_") and self.height == 54


def samples(output, scenario):
    matches = re.findall(
        rf"^BOT_CROUCH_SAMPLE {scenario} (\w+) (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) ([\d.]+)$", output, re.M
    )
    if not matches:
        raise AssertionError(f"Missing movement samples for {scenario}")
    return [Sample(state, float(x), float(y), float(z), float(height)) for state, x, y, z, height in matches]


def verify(output):
    lines = output.splitlines()
    if "BOT_CROUCH_PLAYER 1" not in lines or "BOT_CROUCH_DEFAULT 0" not in lines:
        raise AssertionError("Expected a real server bot with crouch disabled by default")

    # The front of the roof is at -799, so a standing bot's hull stops near -814.
    for scenario in ("disabled", "too_low"):
        approach = samples(output, scenario)
        farthest = max(sample.x for sample in approach)
        if not -822 < farthest < -799 or any(sample.height != 94 for sample in approach):
            raise AssertionError(f"{scenario} should reach the roof and stay standing, farthest x={farthest}")

    passage = samples(output, "passage")
    if not any(sample.x < -814 and sample.crouched() for sample in passage):
        raise AssertionError("The bot never crouched on approach")
    under_roof = [sample for sample in passage if -799 < sample.x < -691 and abs(sample.y - 1755) < 80]
    if not under_roof or any(not sample.crouched() for sample in under_roof):
        raise AssertionError("The bot should cross the passage at crouched height")
    if not any(sample.x > -650 and sample.height == 94 for sample in passage):
        raise AssertionError("The bot never stood up beyond the roof")

    stopped = samples(output, "stopped_under_roof")[2:]
    if len(stopped) < 4 or any(
        not (-770 < sample.x < -720 and sample.state == "CROUCH_IDLE" and sample.crouched()) for sample in stopped
    ):
        raise AssertionError("The stopped bot should stay crouched until it has room to stand")
    if not any(sample.state == "STAND" and sample.height == 94 for sample in samples(output, "roof_removed")):
        raise AssertionError("The stopped bot never returned to standing after the roof was removed")

    jump = samples(output, "jump")
    if not any(sample.state.startswith("JUMP_") for sample in jump):
        raise AssertionError("The bot never jumped at the floor-level hurdle")
    if not any(sample.x > -740 and abs(sample.z - 128.125) < 2 for sample in jump):
        raise AssertionError("The bot did not land beyond the hurdle")
    if any(sample.crouched() for sample in jump):
        raise AssertionError("The bot crouched while trying to cross the hurdle")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path, help="stock game directory containing main")
    parser.add_argument("--recovery", action="store_true", help="enable stall recovery during the crouch test")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="openmohaa-bot-crouch-") as temp:
        result = run_fixture(args.server, args.game, args.data, Path(temp), args.recovery)
    verify(result)
    print("PASS bot crouch default, clearance, traversal, return to standing and jumping")
