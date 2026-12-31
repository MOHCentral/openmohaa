"""Check Spearhead grenade idle entry commands on a dedicated server."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
from zipfile import ZipFile


def stage_packs(root, data):
    for folder in ("main", "mainta"):
        (root / folder).mkdir()
        for pack in (data / folder).iterdir():
            if pack.is_file() and re.fullmatch(r"pak\d\w*\.pk3", pack.name, re.I):
                (root / folder / pack.name.lower()).symlink_to(pack.resolve())


def check(server, game, data):
    with tempfile.TemporaryDirectory(prefix="openmohaa-grenade-") as directory:
        root = Path(directory)
        home = root / "home"
        home.mkdir()
        stage_packs(root, data)

        # Add observable markers beside the stock visibility commands in a
        # temporary overlay. No game assets are modified or bundled.
        path = "models/weapons/M18_smoke_grenade_base.txt"
        # The dedicated distribution only has the earlier copy in pak1.
        # Prefer the last stock override, as the game does.
        for pack in sorted((root / "mainta").glob("pak*.pk3"), reverse=True):
            with ZipFile(pack) as original:
                if path in original.namelist():
                    body = original.read(path)
                    break
        else:
            raise FileNotFoundError(f"{path} missing from the Spearhead packs in {data / 'mainta'}")
        for flag, scale in ((b"-nodraw", b"1.5"), (b"+nodraw", b"0.5")):
            command = b"enter surface all " + flag
            body = body.replace(command, b"enter scale " + scale + b"\n" + command)

        script = """main:
    level waittill spawn
    local.w = spawn models/weapons/M18_smoke_grenade.tik
    waitframe
    local.w anim idle_empty
    println ("EMPTY=" + local.w.scale)
    local.w anim idle
    println ("IDLE=" + local.w.scale)
    local.w.scale = 0.75
    local.w anim idle
    println ("REPEATED=" + local.w.scale)
end
"""
        with ZipFile(root / "mainta" / "zzz_grenade_test.pk3", "w") as overlay:
            overlay.writestr(path, body)
            overlay.writestr("maps/dm/mohdm1.scr", script)

        shutil.copy2(game, root / game.name)
        command = [shutil.copy2(server, root / server.name)]
        settings = {
            "fs_basepath": root,
            "fs_homepath": home,
            "com_target_game": 1,
            "dedicated": 1,
            "net_enabled": 0,
            "sv_gamespy": 0,
            "com_updatecheck_enabled": 0,
            "developer": 1,
            "sv_precache": 1,
            "g_gametype": 2,
            "sv_maxclients": 1,
            "sv_maxbots": 0,
        }
        for key, value in settings.items():
            command.extend(["+set", key, str(value)])
        command.extend(["+map", "dm/mohdm1"])
        # Map loading can consume a fixed +wait before the first script frame.
        # Let the final animation marker signal when it is safe to quit.
        path = root / "server.log"
        with path.open("wb") as stream, subprocess.Popen(
            command, cwd=root, env={**os.environ, "HOME": str(home)},
            stdin=subprocess.PIPE, stdout=stream, stderr=subprocess.STDOUT,
        ) as server_process:
            try:
                deadline = time.monotonic() + 85
                while server_process.poll() is None:
                    if time.monotonic() >= deadline:
                        raise TimeoutError("Timed out waiting for grenade idle entry markers")
                    if re.search(rb"^REPEATED=", path.read_bytes(), re.M):
                        server_process.stdin.write(b"quit\n")
                        server_process.stdin.flush()
                        server_process.wait(timeout=5)
                        break
                    time.sleep(0.1)
            finally:
                if server_process.poll() is None:
                    server_process.kill()
        log = path.read_text(errors="replace")
        markers = [line for line in log.splitlines() if line.startswith(("EMPTY=", "IDLE=", "REPEATED="))]
        if server_process.returncode or markers != ["EMPTY=0.500", "IDLE=1.500", "REPEATED=0.750"]:
            raise RuntimeError(f"Unexpected grenade entry markers {markers} ({server_process.returncode})\n{log[-2000:]}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    check(**vars(parser.parse_args()))
