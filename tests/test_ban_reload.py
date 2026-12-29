"""Verify that the dedicated server reloads bans from its writable state directory."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time


LEGACY_BAN = "Ban #1: 203.0.113.1/32"
UNRELATED_BAN = "198.51.100.0/24 - Reason: unrelated ban"
EXCEPTION = "Except #1: 198.51.100.20/32 - Reason: unrelated exception"


def check(args):
    with tempfile.TemporaryDirectory(prefix="openmohaa-ban-reload-") as directory:
        root = Path(directory)
        paths = {
            "fs_basepath": root,
            "fs_homepath": root / "home",
            "fs_homeconfigpath": root / "config",
            "fs_homedatapath": root / "data",
            "fs_homestatepath": root / "state",
        }
        for path in paths.values():
            (path / "main").mkdir(parents=True)

        for pack in (args.data / "main").iterdir():
            if pack.is_file() and re.fullmatch(r"pak\d\w*\.pk3", pack.name, re.I):
                (root / "main" / pack.name.lower()).symlink_to(pack.resolve())
        shutil.copy2(args.game, root / args.game.name)
        server = shutil.copy2(args.server, root / args.server.name)

        config = paths["fs_homeconfigpath"] / "main/serverbans.dat"
        state = paths["fs_homestatepath"] / "main/serverbans.dat"
        legacy = "0 203.0.113.1 32\n"
        config.write_text(legacy)
        settings = {
            **paths,
            "com_target_game": 0,
            "dedicated": 1,
            "net_enabled": 1,
            "net_ip": "127.0.0.1",
            "net_port": 0,
            "sv_gamespy": 0,
            "com_updatecheck_enabled": 0,
            "g_gametype": 2,
            "sv_maxclients": 1,
            "sv_maxbots": 0,
        }
        cmd = [server]
        for key, value in settings.items():
            cmd.extend(["+set", key, str(value)])
        cmd.extend(["+map", "dm/mohdm1"])

        log = root / "server.log"
        with log.open("wb") as stream, subprocess.Popen(
            cmd, cwd=root, env={**os.environ, "HOME": str(paths["fs_homepath"])},
            stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT, text=True,
        ) as process:
            offset = 0

            def read_until(marker):
                nonlocal offset
                deadline = time.monotonic() + 30
                while True:
                    output = log.read_text(errors="replace")
                    end = output.find(marker, offset)
                    if end >= 0:
                        chunk = output[offset:end]
                        offset = end + len(marker)
                        return chunk
                    if process.poll() is not None or time.monotonic() >= deadline:
                        raise RuntimeError(f"Missing {marker!r}\n{output[-4000:]}")
                    time.sleep(0.05)

            def send(*commands):
                process.stdin.write("\n".join(commands) + "\n")
                process.stdin.flush()

            def check_bans(case, expected, *commands, warning=None):
                marker = f"BAN_RELOAD_DONE_{case}"
                send(*commands, "listbans", f"echo {marker}")
                block = read_until(f"{marker}\n")
                bans = [line for line in block.splitlines() if line.startswith(("Ban #", "Except #"))]
                if bans != expected or (warning and warning not in block):
                    raise RuntimeError(f"{case}: expected {expected!r}\n{block}")
                print(f"PASS {case}", flush=True)

            try:
                read_until("Server Initialization Complete")
                check_bans("startup_legacy", [LEGACY_BAN])

                config.unlink()
                check_bans(
                    "saved_state", [LEGACY_BAN, f"Ban #2: {UNRELATED_BAN}", EXCEPTION],
                    "banaddr 198.51.100.0/24 unrelated ban",
                    "exceptaddr 198.51.100.20 unrelated exception", "rehashbans",
                )
                saved = state.read_text()
                if not saved.startswith(legacy):
                    raise RuntimeError(f"Expected initial ban in state file, got {saved!r}")

                config.write_text(legacy)
                state.write_text(saved[len(legacy):])
                state_bans = [f"Ban #1: {UNRELATED_BAN}", EXCEPTION]
                check_bans("competing_files", state_bans, "rehashbans")

                state.unlink()
                state.mkdir()
                check_bans(
                    "state_read_error", state_bans, "rehashbans",
                    warning="Couldn't read ban file",
                )
                state.rmdir()

                check_bans("empty_state", [], "flushbans", "rehashbans")
                if state.read_bytes() != b"" or config.read_text() != legacy:
                    raise RuntimeError("Flush did not leave an empty state file and preserve the config copy")
                state.unlink()
                check_bans("missing_state", [LEGACY_BAN], "rehashbans")
                config.unlink()
                config.mkdir()
                check_bans(
                    "legacy_read_error", [LEGACY_BAN], "rehashbans",
                    warning="Couldn't read ban file",
                )
                config.rmdir()
                check_bans("missing_all", [], "rehashbans")

                send("quit")
                if process.wait(timeout=10) != 0:
                    raise RuntimeError(log.read_text(errors="replace")[-4000:])
            finally:
                if process.poll() is None:
                    process.kill()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path, help="built game module")
    parser.add_argument("--data", required=True, type=Path, help="stock game directory")
    check(parser.parse_args())
