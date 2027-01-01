"""Exercise bot stall recovery on an offline Allied Assault dedicated server."""

import argparse
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time


MAP = "dm/mohdm6"


def run_server(args, root):
    home = root / "home"
    home.mkdir()
    main = root / "main"
    fixture = main / "maps" / f"{MAP}.scr"
    fixture.parent.mkdir(parents=True)
    shutil.copyfile(Path(__file__).with_name("bot_recovery.scr"), fixture)
    for pack in (args.data / "main").iterdir():
        if pack.is_file() and re.fullmatch(r"pak(?:[0-5]|6enuk)\.pk3", pack.name, re.I):
            (main / pack.name.lower()).symlink_to(pack.resolve())

    server = shutil.copy2(args.server, root / args.server.name)
    shutil.copy2(args.game, root / args.game.name)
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
        "sv_fps": 20,
        "sv_maxclients": 2,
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
        deadline = time.monotonic() + 100
        try:
            while time.monotonic() < deadline and proc.poll() is None:
                output = log.read_text(errors="replace")
                if "BOT_RECOVERY_DONE" in output.splitlines():
                    proc.stdin.write(b"quit\n")
                    proc.stdin.flush()
                    if proc.wait(timeout=5) == 0:
                        return output
                    break
                time.sleep(0.1)
            raise RuntimeError(f"Bot recovery fixture failed\n{log.read_text(errors='replace')[-3500:]}")
        finally:
            if proc.poll() is None:
                proc.kill()


def samples(output, scenario, count):
    trace = [
        tuple(map(float, coordinate)) for coordinate in re.findall(
            rf"^BOT_RECOVERY_SAMPLE {scenario} (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)$", output, re.M
        )
    ]
    if len(trace) != count:
        raise AssertionError(f"Expected {count} {scenario} samples, got {len(trace)}")
    if any(math.dist(a, b) > 40 for a, b in zip(trace, trace[1:])):
        raise AssertionError(f"Bot exceeded expected travel between {scenario} samples")
    return trace


def x_samples(output, scenario, count):
    return [point[0] for point in samples(output, scenario, count)]


def verify(output):
    assert "BOT_RECOVERY_PLAYER 1" in output.splitlines(), "Expected a server bot"
    assert "BOT_RECOVERY_DEFAULT 0" in output.splitlines(), "Recovery must default to off"

    hold = x_samples(output, "hold", 32)
    assert max(hold) - min(hold) < 2, "Bot moved during an intentional hold"
    clear = x_samples(output, "clear", 25)
    assert clear[8] > 100 and max(clear) > 300, "Bot did not promptly walk to its goal after the hold"

    retreat = x_samples(output, "retreat", 35)
    assert 32 < max(retreat[:18]) < 50, "Bot did not reach the closed front wall"
    assert min(retreat[18:]) < 18, "Bot did not retreat when both side sweeps were blocked"
    assert min(retreat) > -25, "Bot retreated too far from the blocked path"
    assert max(x_samples(output, "replanned", 25)) > 300, "Bot did not resume toward the original goal"

    boxed = x_samples(output, "boxed", 85)
    assert 36 < min(boxed[5:]) <= max(boxed) < 50, "Bot moved through a blocker in the closed box"
    released = x_samples(output, "released", 45)
    assert max(released[:12]) < 50, "Bot retried a persistent stall before the cooldown"
    assert max(released) > 380, "Bot did not resume after the blocker was removed and cooldown elapsed"

    backtracking = samples(output, "backtracking", 25)
    assert any(y > 848 for _, y, _ in backtracking[:9]), "Backtracking did not trigger a clear sidestep"
    assert any(x > 280 for x, _, _ in backtracking), "Bot did not rejoin the path after backtracking"

    wide = samples(output, "wide", 220)
    wide_x = [point[0] for point in wide]
    wide_y = [point[1] for point in wide]
    assert 570 < max(wide_x[:110]) < 590, "Bot did not hit the dynamic pocket front wall"
    assert min(wide_x[20:115]) > 516, "Bot escaped the dynamic pocket before retry cycle 1"
    assert min(wide_x[115:]) < 490, "Bot did not take a wide retreat out of the dynamic pocket after cooldown"
    assert max(wide_x[115:]) > 730 and max(wide_y[115:]) > 80, (
        f"Bot did not route around the dynamic pocket to reach its goal "
        f"(min_x={min(wide_x[115:]):.1f}, max_x={max(wide_x[115:]):.1f}, max_y={max(wide_y[115:]):.1f})"
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path, help="stock game directory containing main")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="openmohaa-bot-recovery-") as temp:
        verify(run_server(args, Path(temp)))
