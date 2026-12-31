"""Exercise bot door and ladder use on an offline Spearhead dedicated server."""

import argparse
from pathlib import Path
import re
import tempfile
from typing import NamedTuple

from test_bot_ladder import install_fixture, run_server


FIXTURE = Path(__file__).with_name("bot_doors.scr")


class Sample(NamedTuple):
    state: str
    x: float
    z: float
    use: int
    opened: int
    time_ms: int


def samples(output, scenario):
    trace = [
        Sample(state, float(x), float(z), int(use), int(opened), round(float(time) * 1000))
        for state, x, z, use, opened, time in re.findall(
            rf"^BOT_DOORS_SAMPLE {scenario} (\w+) (-?[\d.]+) (-?[\d.]+) ([01]) ([01]) ([\d.]+)$", output, re.M
        )
    ]
    if not trace:
        raise AssertionError(f"Missing samples for {scenario}")
    return trace


def verify(output):
    lines = output.splitlines()
    if "BOT_DOORS_PLAYER 1" not in lines or "BOT_DOORS_DEFAULT 0" not in lines:
        raise AssertionError("Expected a real bot and g_bot_use_doors defaulting to 0")

    locked = samples(output, "locked")
    if any(s.opened or s.use for s in locked):
        raise AssertionError("Bot pressed Use against a locked door")

    closed = samples(output, "closed")
    if sum(s.use for s in closed) != 1 or not any(s.opened and s.x < 2405 for s in closed):
        raise AssertionError("Bot did not press Use once and pass through the sliding door")

    opened = samples(output, "open")
    if any(not s.opened or s.use for s in opened):
        raise AssertionError("Bot tried to use a door that was already open")

    for scenario in ("disabled", "out_of_reach"):
        trace = samples(output, scenario)
        if any(s.opened for s in trace) or not any(s.state == "GET_OFF_LADDER_BOTTOM" for s in trace):
            raise AssertionError(f"Bot did not retreat from the closed hatch in {scenario}")

    retry = samples(output, "retry")
    presses = [s.time_ms for s in retry if s.use and s.state.startswith("LADDER_")]
    if len(presses) != 3 or any(later - earlier < 500 for earlier, later in zip(presses, presses[1:])):
        raise AssertionError(f"Expected exactly three spaced Use presses, got {presses}")
    if not any(s.time_ms >= presses[-1] + 500 and s.state.startswith("LADDER_IDLE_") for s in retry):
        raise AssertionError("Expected the bot to reach the retry limit while still facing the closed hatch")
    if not any(s.time_ms > presses[-1] and s.state == "GET_OFF_LADDER_BOTTOM" for s in retry):
        raise AssertionError("Bot did not retreat after its hatch attempts were exhausted")

    hatch = samples(output, "hatch")
    if sum(s.use for s in hatch if s.state.startswith("LADDER_")) != 1:
        raise AssertionError("Expected one Use press during ladder ascent")
    if not any(s.opened and s.state == "GET_OFF_LADDER_TOP" for s in hatch):
        raise AssertionError("Bot did not leave the ladder after opening the hatch")
    if not any(s.opened and s.x < 2475 and s.z >= 24 and "LADDER" not in s.state for s in hatch):
        raise AssertionError("Bot did not reach the bridge after opening the hatch")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="openmohaa-bot-doors-") as temp:
        root = Path(temp)
        install_fixture(args.data, root, FIXTURE)
        result = run_server(args, root, "BOT_DOORS_DONE")
    verify(result)
    print("PASS ground door, locked and open doors, ladder hatch, retry limit, and retreat")
