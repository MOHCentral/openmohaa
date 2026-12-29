# ===========================================================================
# Copyright (C) 2026 the OpenMoHAA team
#
# This file is part of OpenMoHAA source code.
#
# OpenMoHAA source code is free software; you can redistribute it
# and/or modify it under the terms of the GNU General Public License as
# published by the Free Software Foundation; either version 2 of the License,
# or (at your option) any later version.
#
# OpenMoHAA source code is distributed in the hope that it will be
# useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with OpenMoHAA source code; if not, write to the Free Software
# Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
# ===========================================================================

"""Exercise chat commands on an offline dedicated server using two game bots."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time


def check(args, root):
    folders = ("main", "mainta", "maintt")[:args.target + 1]
    for folder in folders:
        (root / folder).mkdir()
        for pack in (args.data / folder).iterdir():
            if re.fullmatch(r"pak\d\w*\.pk3", pack.name, re.I):
                (root / folder / pack.name.lower()).symlink_to(pack.resolve())

    home = root / "home"
    home.mkdir()
    server = shutil.copy2(args.server, root / "omohaaded")
    shutil.copy2(args.game, root / ("game" + args.game.suffix))
    settings = {
        "fs_basepath": root, "fs_homepath": home, "com_target_game": args.target,
        "dedicated": 1, "net_enabled": 0, "sv_gamespy": 0, "com_updatecheck_enabled": 0,
        "g_gametype": 1, "sv_maxclients": 4, "sv_maxbots": 2, "sv_numbots": 2,
        "g_bot_instamsg_chance": 0, "g_textmsg_minDelay": 0, "g_instamsg_minDelay": 0,
    }
    cmd = [server]
    for key, value in settings.items():
        cmd.extend(["+set", key, str(value)])
    cmd.extend(["+devmap", "dm/mohdm1"])

    log = root / "server.log"
    env = {**os.environ, "HOME": str(home), "SDL_AUDIODRIVER": "dummy"}
    with log.open("wb") as stream, subprocess.Popen(
        cmd, cwd=root, env=env, stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT,
    ) as proc:
        offset = 0

        def read_until(marker, timeout=10):
            nonlocal offset
            deadline = time.monotonic() + timeout
            while True:
                output = log.read_text(errors="replace")
                end = output.find(marker, offset)
                if end >= 0:
                    result = output[offset:end]
                    offset = end + len(marker)
                    return result
                if proc.poll() is not None or time.monotonic() >= deadline:
                    raise RuntimeError(f"Missing {marker!r}\n{output[-1200:]}")
                time.sleep(0.05)

        def run(*commands):
            proc.stdin.write(("\n".join((*commands, "echo check-complete")) + "\n").encode())
            proc.stdin.flush()
            return read_until("check-complete")

        try:
            read_until("bot2 has entered the battle", 90)
            # Wait for both bots to leave spectator mode before checking voice messages.
            messages = ("script *4 dmmessage 0 alpha", "script *5 dmmessage 0 bravo",
                        "script *4 dmmessage 0 *11", "script *5 dmmessage 0 *11")
            expected = ("bot1 says @all: alpha", "bot2 says @all: bravo",
                        "bot1 shouts @all:", "bot2 shouts @all:")
            for _ in range(30):
                output = run(*messages)
                if all(line in output for line in expected):
                    break
                time.sleep(0.25)
            else:
                raise RuntimeError(f"Baseline chat failed\n{output}")

            def verify(active, *commands):
                output = run(*commands, *messages)
                actual = tuple(line in output for line in expected)
                if actual != active:
                    raise RuntimeError(f"{commands}: expected {active}, got {actual}\n{output}")

            verify((True, True, True, True), "dischat 4x", "mutetaunt 5 2", "dischat 9999999999999")
            verify((False, False, True, True), "set g_textmsg_allowed 0")
            verify((True, True, False, False), "set g_textmsg_allowed 1", "set g_instamsg_allowed 0")
            verify((False, True, True, False), "set g_instamsg_allowed 1", "dischat 4 1", "mutetaunt 5")
            verify((True, True, True, True), "undischat 4", "unmutetaunt 5")
            verify((True, False, False, True), "dischat 5", "mutetaunt 4 1")
            verify((True, True, True, True), "dischat 5 0", "mutetaunt 4 0")
            verify((False, True, True, True), "chatfilteradd ALPHA")
            verify((True, True, True, True), "set g_chatFilterFile empty.cfg")
            verify((False, True, True, True), "set g_chatFilterFile chatfilter.cfg")
            verify((True, True, True, True), "chatfilterremove Alpha")
            if (home / folders[-1] / "chatfilter.cfg").read_bytes():
                raise RuntimeError("Last entry was not removed from disk")
            entries = "".join(f"entry{i:03}\n" for i in range(400))
            (home / folders[-1] / "pages.cfg").write_text(entries)
            page = run("set g_chatFilterFile pages.cfg", "listchatfilter 20")
            if "381. entry380" not in page or "400. entry399" not in page or "entry379" in page:
                raise RuntimeError(f"Incorrect final page\n{page}")
            for invalid in ("0", "21", "1x"):
                if "Usage: listchatfilter" not in run(f"listchatfilter {invalid}"):
                    raise RuntimeError(f"Accepted invalid page {invalid}")
            proc.stdin.write(b"quit\n")
            proc.stdin.flush()
            if proc.wait(timeout=10) != 0:
                raise RuntimeError("Dedicated server shutdown failed")
        finally:
            if proc.poll() is None:
                proc.kill()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path, help="stock game directory containing main")
    parser.add_argument("--target", type=int, default=0, choices=(0, 1, 2), help="0 AA, 1 SH, 2 BT")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="openmohaa-") as tmp:
        check(options, Path(tmp))
    print(f"PASS chat filter (target {options.target})")
