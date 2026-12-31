"""Render stock Spearhead weapons on dm/mohdm1. Enable OPENMOHAA_TEST_GRENADE_CLIENT with xvfb-run."""

import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from zipfile import ZipFile

from test_grenade_viewmodel import stage_packs


# Each class selection uses the real inventory. Confirm the equipped model
# independently so that a failed switch cannot pass by drawing the pistol.
FRAG = "m2frag_grenade"
SMOKE = "m18_smoke_grenade"
STEPS = (
    ("rifle", "m1_garand"),
    ("grenade", FRAG),
    ("pistol", "colt45"),
    ("grenade", FRAG),
    ("hide", FRAG),
    ("restore", FRAG),
    ("grenade", SMOKE),
    ("pistol", "colt45"),
    ("grenade", FRAG),
    ("grenade", SMOKE),
    ("hide", SMOKE),
    ("restore", SMOKE),
)


def commands():
    yield "map dm/mohdm1\nwait 8500\njoin_team allies\nwait 1200\nprimarydmweapon rifle\nwait 3200"
    for index, (action, _) in enumerate(STEPS):
        if action in ("grenade", "pistol"):
            yield f"useweaponclass {action}\nwait 1800"
        yield f"set grenade_check {action}\nwait 350"
        # 1 draws the weapon without arms. 0 also hides the weapon.
        yield f"cg_drawviewmodel 1\nwait 170\nscreenshot weapon{index}\nwait 140"
        yield f"cg_drawviewmodel 0\nwait 170\nscreenshot scene{index}\nwait 140"
    yield "echo GRENADE_DONE\nquit\n"


def pixels(path):
    # The renderer writes uncompressed, bottom-up 24-bit TGA files in mode 3.
    data = path.read_bytes()
    if (len(data) != 18 + 640 * 480 * 3 or data[:3] != b"\0\0\2"
            or data[12:18] != b"\x80\x02\xe0\x01\x18\x00"):
        raise ValueError(f"Expected a 640x480 TGA screenshot at {path}")
    # Restrict the comparison to the lower view, away from center messages.
    return data[18 + 40 * 640 * 3:18 + 220 * 640 * 3]


def verify(log, shots):
    models = [line for line in log.splitlines() if line.startswith("GRENADE_CHECK ")]
    expected = [f"GRENADE_CHECK {action} models/weapons/{model}.tik" for action, model in STEPS]
    if "GRENADE_DONE" not in log or models != expected:
        raise RuntimeError(f"Unexpected weapon sequence {models}\n{log[-1800:]}")
    failures = []
    for index, (action, model) in enumerate(STEPS):
        shown = pixels(shots / f"weapon{index}.tga")
        hidden = pixels(shots / f"scene{index}.tga")
        changed = sum(abs(a - b) > 30 for a, b in zip(shown, hidden))
        print(f"{index} {action} {model}: {changed} changed color channels")
        if (changed > 500) != (action != "hide"):
            failures.append(f"step {index} {action} {model}")
    if failures:
        raise AssertionError("Unexpected weapon visibility at " + ", ".join(failures))


def check(client, game, cgame, data):
    with tempfile.TemporaryDirectory(prefix="openmohaa-grenade-client-") as directory:
        root = Path(directory)
        home = root / "home"
        home.mkdir()
        stage_packs(root, data)
        with ZipFile(root / "mainta/zzz_grenade_client.pk3", "w") as overlay:
            overlay.write(Path(__file__).with_name("grenade_client.scr"), "maps/dm/mohdm1.scr")
        (root / "mainta/check.cfg").write_text("\n".join(commands()))
        for binary in (client, game, cgame):
            shutil.copy2(binary, root)
        cmd = [str(root / client.name)]
        settings = {
            "fs_basepath": root, "fs_homepath": home, "com_target_game": 1,
            "net_enabled": 0, "sv_gamespy": 0, "com_updatecheck_enabled": 0,
            "s_initsound": 0, "com_introplayed": 1, "developer": 1,
            "r_fullscreen": 0, "r_mode": 3, "cg_draw2d": 0,
            "g_gametype": 1, "sv_maxclients": 4, "sv_maxbots": 0,
        }
        for key, value in settings.items():
            cmd.extend(["+set", key, str(value)])
        env = dict(os.environ, HOME=str(home), SDL_VIDEODRIVER="x11", LIBGL_ALWAYS_SOFTWARE="1",
                   SDL_AUDIODRIVER="dummy", ALSOFT_DRIVERS="null")
        result = subprocess.run(
            cmd + ["+exec", "check.cfg"], cwd=root, env=env, stdin=subprocess.DEVNULL,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", timeout=180,
        )
        if result.returncode:
            raise RuntimeError(f"Client exited with {result.returncode}\n{result.stdout[-1800:]}")
        verify(result.stdout, home / "mainta/screenshots")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("client", "game", "cgame", "data"):
        parser.add_argument("--" + name, required=True, type=Path)
    check(**vars(parser.parse_args()))
