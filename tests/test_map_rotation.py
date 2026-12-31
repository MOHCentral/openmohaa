"""Rotate stock Allied Assault maps in a private, network-disabled dedicated server."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def check(server, game, data):
    with tempfile.TemporaryDirectory(prefix="openmohaa-rotation-") as directory:
        root = Path(directory)
        home = root / "home"
        (home / "main").mkdir(parents=True)
        (root / "main").mkdir()
        for pack in (data / "main").iterdir():
            if pack.is_file() and re.fullmatch(r"pak\d\w*\.pk3", pack.name, re.I):
                (root / "main" / pack.name.lower()).symlink_to(pack.resolve())

        shutil.copy2(game, root / game.name)
        command = [shutil.copy2(server, root / server.name)]
        settings = {
            "fs_basepath": root,
            "fs_homepath": home,
            "dedicated": 1,
            "net_enabled": 0,
            "sv_gamespy": 0,
            "com_updatecheck_enabled": 0,
            "com_target_game": 0,
            "developer": 1,
            "g_gametype": 2,
            "sv_maxclients": 8,
            "sv_maxbots": 0,
        }
        for key, value in settings.items():
            command.extend(["+set", key, str(value)])

        # A same-map restart does not exercise unloading the game module.
        maps = ["dm/mohdm6", "dm/mohdm1"] * 2
        # Keep the sequence out of the engine's limited startup command array.
        commands = []
        for index, name in enumerate(maps):
            commands.append(f"{'gamemap' if index else 'map'} {name}")
            commands.append("wait 250")
        commands.append("quit")
        (home / "main" / "rotate.cfg").write_text("\n".join(commands) + "\n")
        command.extend(["+exec", "rotate.cfg"])
        try:
            result = subprocess.run(
                command, cwd=root, env={**os.environ, "HOME": str(home)},
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=150,
            )
        except subprocess.TimeoutExpired as exc:
            tail = (exc.stdout or b"")[-2000:].decode(errors="replace")
            raise RuntimeError(f"Map rotation timed out\n{tail}") from exc

        log = result.stdout.decode(errors="replace")
        if result.returncode:
            raise RuntimeError(f"Server exited with {result.returncode}\n{log[-2000:]}")
        counts = re.findall(r"Event system initialized: (\d+) classes (\d+) events", log)
        if len(counts) != len(maps) or len(set(counts)) != 1 or "0" in counts[0]:
            raise RuntimeError(f"Expected stable class and event registrations on every load, got {counts}")
        for name in maps:
            for marker in (f"Server: {name}", f"Adding script: 'maps/{name}.scr'", "Server Initialization Complete"):
                _, found, rest = log.partition(marker)
                if not found:
                    raise RuntimeError(f"Missing {marker!r}\n{log[-2000:]}")
                log = rest
            print(f"PASS {name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    check(**vars(parser.parse_args()))
