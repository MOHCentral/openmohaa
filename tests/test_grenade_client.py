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

"""Render stock Spearhead weapons on dm/mohdm1. Enable OPENMOHAA_TEST_GRENADE_CLIENT with xvfb-run."""

import argparse
import os
from pathlib import Path
import shutil
from struct import unpack_from
import subprocess
import tempfile
from zipfile import ZipFile

from test_grenade_viewmodel import StagePacks


# Each class selection uses the real inventory. Confirm the equipped model
# independently so that a failed switch cannot pass by drawing the pistol.
rifle = "m1_garand"
pistol = "colt45"
frag = "m2frag_grenade"
smoke = "m18_smoke_grenade"
steps = (
    ("rifle", rifle),
    ("grenade", frag),
    ("pistol", pistol),
    ("grenade", frag),
    ("empty", frag),
    ("restore", frag),
    ("grenade", smoke),
    ("pistol", pistol),
    ("grenade", frag),
    ("grenade", smoke),
    ("empty", smoke),
    ("restore", smoke),
)


def Commands():
    yield "map dm/mohdm1"
    yield "wait 8500\njoin_team allies"
    yield "wait 1200\nprimarydmweapon rifle\nwait 3200"
    for index, (action, _) in enumerate(steps):
        if action in ("grenade", "pistol"):
            yield f"useweaponclass {action}\nwait 1800"
        yield f"set grenade_check {action}"
        yield "wait 1200" if action == "rifle" else "wait 350"
        # 1 draws the weapon without arms. 0 also hides the weapon.
        yield f"cg_drawviewmodel 1\nwait 170\nscreenshot weapon{index}\nwait 140"
        yield f"cg_drawviewmodel 0\nwait 170\nscreenshot scene{index}\nwait 140"
    yield "echo GRENADE_DONE\nquit\n"


def ReadFrame(path):
    # Mode 3 uses 640x480. The renderer writes uncompressed, bottom-up BGR.
    data = path.read_bytes()
    if (len(data) != 18 + 640 * 480 * 3 or unpack_from("<BBB", data) != (0, 0, 2)
            or unpack_from("<HHBB", data, 12) != (640, 480, 24, 0)):
        raise ValueError(f"Expected a 640x480 TGA screenshot at {path}")
    return data


def ChangedPixels(first, second):
    # Crop out HUD elements, center messages and animated foliage.
    changed = set()
    for y in range(60, 215):
        for x in range(320, 495):
            offset = 18 + 3 * (640 * y + x)
            if any(abs(first[i] - second[i]) > 25 for i in range(offset, offset + 3)):
                changed.add((x, y))
    return changed


def MatchesPose(action, model, changed):
    if action == "empty":
        return len(changed) < 100
    # Check separate regions of each stock silhouette at 640x480. The M2
    # sits near center, while the M18 leans right from a wider base.
    right = sum(x >= 405 for x, y in changed)
    if model == frag:
        base = sum(x < 355 and y < 110 for x, y in changed)
        neck = sum(355 <= x < 390 and y >= 110 for x, y in changed)
        return base > 350 and neck > 350 and right < 300
    if model == smoke:
        base = sum(x < 390 and y < 110 for x, y in changed)
        return base > 300 and right > 3000 and sum(y > 175 for x, y in changed) > 350
    if model == rifle:
        return right > 3000 and sum(x >= 460 and y >= 110 for x, y in changed) > 750
    if model == pistol:
        return 1000 < right < 3000 and sum(x >= 425 and y < 110 for x, y in changed) > 500
    raise ValueError(f"No visibility check for {model}")


def Verify(log, shots):
    models = [line for line in log.splitlines() if line.startswith("GRENADE_CHECK ")]
    expected = [f"GRENADE_CHECK {action} models/weapons/{model}.tik" for action, model in steps]
    if "GRENADE_DONE" not in log or models != expected:
        raise RuntimeError(f"Unexpected weapon sequence {models}\n{log[-1800:]}")
    background = ReadFrame(shots / "scene0.tga")
    references = {}
    failures = []
    for index, (action, model) in enumerate(steps):
        shown = ReadFrame(shots / f"weapon{index}.tga")
        hidden = ReadFrame(shots / f"scene{index}.tga")
        if len(ChangedPixels(background, hidden)) >= 100:
            raise AssertionError(f"Background moved at step {index}")
        changed = ChangedPixels(shown, hidden)
        print(f"{index} {action} {model}: {len(changed)} changed pixels")
        if not MatchesPose(action, model, changed):
            failures.append(f"step {index} {action} {model}")
        elif action != "empty":
            reference = references.setdefault(model, changed)
            if len(reference & changed) < 0.75 * len(reference | changed):
                failures.append(f"step {index} differs from first {model} silhouette")
    if failures:
        raise AssertionError("Unexpected weapon visibility at " + ", ".join(failures))


def Check(client, game, cgame, data):
    with tempfile.TemporaryDirectory(prefix="openmohaa-grenade-client-") as directory:
        root = Path(directory)
        home = root / "home"
        home.mkdir()
        StagePacks(root, data)
        with ZipFile(root / "mainta/zzz_grenade_client.pk3", "w") as overlay:
            overlay.write(Path(__file__).with_name("grenade_client.scr"), "maps/dm/mohdm1.scr")
        (root / "mainta/check.cfg").write_text("\n".join(Commands()))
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
        Verify(result.stdout, home / "mainta/screenshots")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("client", "game", "cgame", "data"):
        parser.add_argument("--" + name, required=True, type=Path)
    Check(**vars(parser.parse_args()))
