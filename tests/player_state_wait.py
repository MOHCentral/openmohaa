"""Exercise one-shot player state waits on an offline dedicated stock map."""

import argparse
import os
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time


SCRIPT = """main:
    println "STATE_TEST SCRIPT_STARTED"
    level waittill prespawn
    level waittill spawn
    println ("STATE_TEST PLAYER_COUNT " + $player.size)
    while ($player.size < 1)
        wait 0.1
    local.player = $player[1]
    local.team = local.player.dmteam
    while (local.team == "spectator" || local.team == "freeforall")
    {
        wait 0.1
        local.team = local.player.dmteam
    }
    wait 0.1
    println ("STATE_TEST ACTIVE_TEAM " + local.team)
    local.legs = local.player getlegsstate
    while (local.legs == "none")
    {
        wait 0.1
        local.legs = local.player getlegsstate
    }
    println ("STATE_TEST ACTIVE_LEGS " + local.legs)

    // The original command must remain non-blocking.
    local.player waitForState RAISE
    println "STATE_TEST LEGACY_RETURNED"

    local.player thread await_torso
    local.player thread await_legs
    local.player thread await_prefix
    local.player thread await_wrong_part
    wait 0.2

    println "STATE_TEST LEGS_FORCING"
    local.player forcelegsstate CROUCH_IDLE
    local.legs = local.player getlegsstate
    println ("STATE_TEST FORCED_LEGS " + local.legs)
    wait 0.2
    println "STATE_TEST TORSO_FORCING"
    local.player forcetorsostate RAISE_WEAPON
    local.player waitforplayerstate torso raise_weapon
    println "STATE_TEST IMMEDIATE_RETURNED"
    wait 0.2
    local.player forcelegsstate CROUCH_IDLE
    local.player thread await_reset
    println "STATE_TEST RESETTING"
    local.player resetstate
    local.player waitforplayerstate legs STAND

    // A torso callback can start a new legs wait during the same reset.
    local.player forcetorsostate RAISE_WEAPON
    local.player thread await_both
    local.player resetstate
    println "STATE_TEST SECOND_RESET"
    local.player resetstate
    println "STATE_TEST PASS"
end

await_both:
    self waitforplayerstate torso STAND
    self forcelegsstate CROUCH_IDLE
    println "STATE_TEST WAIT_AGAIN"
    self waitforplayerstate legs STAND
    local.legs = self getlegsstate
    println ("STATE_TEST RESUMED " + local.legs)
end

await_reset:
    self waitforplayerstate legs STAND
    println "STATE_TEST RESET_DONE"
end

await_torso:
    self waitforplayerstate torso raise_weapon
    println "STATE_TEST TORSO_DONE"
end

await_legs:
    self waitforplayerstate legs crouch_idle
    println "STATE_TEST LEGS_DONE"
end

await_prefix:
    self waitforplayerstate torso RAISE
    println "STATE_TEST PREFIX_DONE"
end

await_wrong_part:
    self waitforplayerstate torso CROUCH_IDLE
    println "STATE_TEST WRONG_PART_DONE"
end
"""


def stock_data_root():
    raw = os.environ.get("OPENMOHAA_TEST_GAME_DATA")
    if not raw:
        print("SKIP: set OPENMOHAA_TEST_GAME_DATA to the stock game directory")
        sys.exit(77)
    root = Path(raw).resolve()
    if root.name.lower() == "main":
        root = root.parent
    if not any(p.name.lower() == "pak0.pk3" for p in (root / "main").iterdir()):
        raise RuntimeError(f"Stock pak0.pk3 not found under {root / 'main'}")
    return root


def run(server, game, data):
    with tempfile.TemporaryDirectory(prefix="openmohaa-state-wait-") as temp:
        base = Path(temp)
        home = base / "home"
        main = base / "main"
        home.mkdir()
        main.mkdir()
        for pack in (data / "main").iterdir():
            if re.fullmatch(r"pak[0-9][a-z0-9]*\.pk3", pack.name, re.I):
                (main / pack.name.lower()).symlink_to(pack.resolve())
        script = main / "maps" / "dm" / "mohdm1.scr"
        script.parent.mkdir(parents=True)
        script.write_text(SCRIPT)
        executable = shutil.copy2(server, base / "omohaaded")
        shutil.copy2(game, base / game.name)
        settings = {
            "fs_basepath": base,
            "fs_homepath": home,
            "com_target_game": 0,
            "dedicated": 1,
            "net_enabled": 0,
            "sv_gamespy": 0,
            "com_updatecheck_enabled": 0,
            "g_gametype": 2,
            "g_navigation_legacy": 1,
            "sv_maxclients": 4,
            "sv_maxbots": 1,
            "sv_numbots": 1,
            "developer": 1,
        }
        cmd = [str(executable)]
        for key, value in settings.items():
            cmd.extend(("+set", key, str(value)))
        cmd.extend(("+map", "dm/mohdm1"))
        log = base / "server.log"
        with log.open("wb") as stream, subprocess.Popen(
            cmd, cwd=base, env={**os.environ, "HOME": str(home)},
            stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT,
        ) as process:
            try:
                deadline = time.monotonic() + 90
                while time.monotonic() < deadline:
                    output = log.read_text(errors="replace")
                    if "STATE_TEST PASS" in output:
                        break
                    if process.poll() is not None:
                        break
                    time.sleep(0.05)
                else:
                    raise RuntimeError(f"State script timed out:\n{output[-4000:]}")
                if "STATE_TEST PASS" not in output:
                    raise RuntimeError(f"State script did not finish:\n{output[-4000:]}")

                expected = (
                    "STATE_TEST LEGACY_RETURNED",
                    "STATE_TEST LEGS_FORCING",
                    "STATE_TEST LEGS_DONE",
                    "STATE_TEST FORCED_LEGS CROUCH_IDLE",
                    "STATE_TEST TORSO_FORCING",
                    "STATE_TEST TORSO_DONE",
                    "STATE_TEST IMMEDIATE_RETURNED",
                    "STATE_TEST RESETTING",
                    "STATE_TEST RESET_DONE",
                    "STATE_TEST WAIT_AGAIN",
                    "STATE_TEST SECOND_RESET",
                    "STATE_TEST RESUMED STAND",
                    "STATE_TEST PASS",
                )
                positions = [output.find(marker) for marker in expected]
                if any(position < 0 for position in positions) or positions != sorted(positions):
                    raise RuntimeError(f"Missing or out-of-order state transition:\n{output[-4000:]}")
                if any(output.count(marker) != 1 for marker in expected):
                    raise RuntimeError(f"State wait resumed more than once:\n{output[-4000:]}")
                for marker in ("STATE_TEST PREFIX_DONE", "STATE_TEST WRONG_PART_DONE"):
                    if marker in output:
                        raise RuntimeError(f"Unexpected state wait resume:\n{output[-4000:]}")

                # The unmatched waits are still registered when the player is
                # torn down. A clean server exit exercises that cleanup path.
                process.stdin.write(b"quit\n")
                process.stdin.flush()
                if process.wait(timeout=10) != 0:
                    raise RuntimeError(f"Server failed to shut down cleanly:\n{log.read_text(errors='replace')[-4000:]}")
                print("PASS torso and legs waits, legacy return, exact matching, and teardown")
            finally:
                if process.poll() is None:
                    process.kill()
                    process.wait()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    args = parser.parse_args()
    run(args.server, args.game, stock_data_root())
