"""Fill the Spearhead sound table on two maps without playing any audio."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from zipfile import ZipFile


def check(server, game, data):
    with tempfile.TemporaryDirectory(prefix="openmohaa-sounds-") as directory:
        root = Path(directory)
        home = root / "home"
        home.mkdir()
        for folder in ("main", "mainta"):
            (root / folder).mkdir()
            for pack in (data / folder).iterdir():
                if pack.is_file() and re.fullmatch(r"pak\d\w*\.pk3", pack.name, re.I):
                    (root / folder / pack.name.lower()).symlink_to(pack.resolve())

        # Index 0 is reserved. The protocol can carry 511 distinct sounds.
        script = ["main:", "level waittill spawn"]
        script.extend(f'cache "sound/test/{i}.wav"' for i in range(520))
        script.extend(['cache "sound/test/0.wav"', 'println "SOUND_TABLE_DONE"', "end", ""])
        with ZipFile(root / "mainta" / "zzz_sound_test.pk3", "w") as overlay:
            for name in ("mohdm1", "mohdm6"):
                overlay.writestr(f"maps/dm/{name}.scr", "\n".join(script))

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
        command.extend(["+map", "dm/mohdm1", "+wait", "250", "+gamemap", "dm/mohdm6", "+wait", "250", "+quit"])
        result = subprocess.run(
            command, cwd=root, env={**os.environ, "HOME": str(home)},
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", timeout=90,
        )
        log = result.stdout
        if result.returncode or log.splitlines().count("SOUND_TABLE_DONE") != 2:
            raise RuntimeError(f"Sound registration failed ({result.returncode})\n{log[-2500:]}")
        segments = log.split("SOUND_TABLE_DONE")[:2]
        if any(segment.count("SV_SoundIndex: sound table full") != 1 for segment in segments):
            raise RuntimeError(f"Expected one overflow warning per map\n{log[-2500:]}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    check(**vars(parser.parse_args()))
