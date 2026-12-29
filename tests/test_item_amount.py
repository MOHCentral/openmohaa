"""Verify script access to health pickup amounts using local stock game data."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from zipfile import ZipFile


CASES = (
    ("Allied Assault multiplayer", 0, 2, "dm/mohdm1"),
    ("Spearhead t1l3", 1, 0, "t1l3"),
    ("Spearhead multiplayer", 1, 2, "dm/mohdm1"),
    ("Breakthrough multiplayer", 2, 2, "dm/mohdm1"),
)


def check(args, name, target, gametype, map_name):
    with tempfile.TemporaryDirectory(prefix="openmohaa-item-amount-") as directory:
        root = Path(directory)
        home = root / "home"
        home.mkdir()
        folders = ("main", "mainta", "maintt")[: target + 1]
        for folder in folders:
            target_folder = root / folder
            target_folder.mkdir()
            for pack in (args.data / folder).iterdir():
                if pack.is_file() and re.fullmatch(r"pak\d\w*\.pk3", pack.name, re.I):
                    (target_folder / pack.name.lower()).symlink_to(pack.resolve())

        with ZipFile(root / folders[-1] / "zzz_test_item_amount.pk3", "w") as overlay:
            overlay.write(Path(__file__).with_suffix(".scr"), f"maps/{map_name}.scr")
        shutil.copy2(args.game, root / args.game.name)
        server = shutil.copy2(args.server, root / args.server.name)

        settings = {
            "fs_basepath": root,
            "fs_homepath": home,
            "com_target_game": target,
            "dedicated": 1,
            "developer": 1,
            "g_scriptdebug": 1,
            "net_enabled": 0,
            "sv_gamespy": 0,
            "com_updatecheck_enabled": 0,
            "g_gametype": gametype,
            "sv_maxclients": 1,
            "sv_maxbots": 0,
        }
        cmd = [server]
        for key, value in settings.items():
            cmd.extend(["+set", key, str(value)])
        cmd.extend(["+map", map_name, "+wait", "1000", "+quit"])
        result = subprocess.run(
            cmd, cwd=root, env={**os.environ, "HOME": str(home)},
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace",
            timeout=60,
        )
        if result.returncode or "ITEM_AMOUNT: PASS" not in result.stdout.splitlines():
            raise RuntimeError(f"{name} exited with {result.returncode}\n{result.stdout[-4000:]}")
        print(f"PASS {name}", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path, help="built game module")
    parser.add_argument("--data", required=True, type=Path, help="stock game directory")
    options = parser.parse_args()
    for case in CASES:
        check(options, *case)
