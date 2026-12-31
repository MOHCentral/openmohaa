"""Check BSP entity identity on an isolated stock map with different bot slots."""

import argparse
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zipfile


SCRIPT = """main:
    level waittill prespawn
    level waittill spawn

    local.target = getmapentity 45
    local.guard = getmapentity 46
    local.other = getmapentity 47
    if (local.target == NULL || local.guard == NULL || local.other == NULL)
    {
        println "MAP_ID FAIL missing entity"
        end
    }
    if (local.target.mapentitynum != 45 || local.guard.mapentitynum != 46 || local.other.mapentitynum != 47)
    {
        println "MAP_ID FAIL wrong BSP identity"
        end
    }
    println ("MAP_ID RUNTIME " + local.target.entnum)

    // The old command still acts on the runtime number of BSP entity 46.
    local.guardnum = local.guard.entnum
    removeent local.guardnum
    wait 0.1
    local.check = getmapentity 46
    if (local.check != NULL)
    {
        println "MAP_ID FAIL runtime removeent"
        end
    }
    local.check = getmapentity 45
    if (local.check != local.target)
    {
        println "MAP_ID FAIL runtime remove affected target"
        end
    }

    removemapentity 45
    wait 0.1
    local.check = getmapentity 45
    if (local.check != NULL)
    {
        println "MAP_ID FAIL map removal"
        end
    }
    local.check = getmapentity 47
    if (local.check != local.other)
    {
        println "MAP_ID FAIL map removal affected unrelated entity"
        end
    }
    println "MAP_ID PASS"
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
    return root


def stock_packs(root):
    return sorted((p for p in (root / "main").iterdir()
                   if re.fullmatch(r"pak[0-9][a-z0-9]*\.pk3", p.name, re.I)),
                  key=lambda p: p.name.lower(), reverse=True)


def check_stock_map(root):
    # Retail and dedicated installations put the BSP in different packs.
    for path in stock_packs(root):
        with zipfile.ZipFile(path) as pack:
            entry = next((name for name in pack.namelist() if name.lower() == "maps/dm/mohdm1.bsp"), None)
            if entry:
                bsp = pack.read(entry)
                break
    else:
        raise RuntimeError("Southern France BSP missing from stock packs")
    if bsp[:4] != b"2015":
        raise RuntimeError("Unexpected Southern France BSP format")
    offset, length = struct.unpack_from("<ii", bsp, 12 + 14 * 8)
    text = bsp[offset:offset + length].decode("latin1")
    entities = re.findall(r"\{([^}]*)\}", text, re.S)
    classes = [re.search(r'"classname"\s*"([^"]+)"', entities[index]) for index in (45, 46, 47)]
    if [m.group(1) if m else None for m in classes] != ["func_rotatingdoor"] * 3:
        raise RuntimeError("Unexpected Southern France BSP entity order")


def run_case(root, server, game, bot_slots):
    with tempfile.TemporaryDirectory(prefix="openmohaa-map-identity-") as temp:
        base = Path(temp)
        home = base / "home"
        main = base / "main"
        home.mkdir()
        main.mkdir()
        for pack in stock_packs(root):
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
            "sv_maxclients": 4,
            "sv_maxbots": bot_slots,
            "sv_numbots": int(bot_slots > 0),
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
                deadline = time.monotonic() + 120
                while time.monotonic() < deadline:
                    output = log.read_text(errors="replace")
                    if "MAP_ID FAIL" in output:
                        raise RuntimeError(output[-4000:])
                    if "MAP_ID PASS" in output:
                        match = re.search(r"MAP_ID RUNTIME (\d+)", output)
                        if not match:
                            raise RuntimeError("Missing runtime number in script output")
                        runtime = int(match.group(1))
                        process.stdin.write(b"quit\n")
                        process.stdin.flush()
                        if process.wait(timeout=10) != 0:
                            raise RuntimeError("Server failed to shut down cleanly")
                        return runtime
                    if process.poll() is not None:
                        break
                    time.sleep(0.05)
                raise RuntimeError(f"No MAP_ID PASS with {bot_slots} bot slots:\n{output[-4000:]}")
            finally:
                if process.poll() is None:
                    process.kill()
                    process.wait()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    args = parser.parse_args()
    data = stock_data_root()
    check_stock_map(data)
    without_bots = run_case(data, args.server, args.game, 0)
    with_bots = run_case(data, args.server, args.game, 4)
    if with_bots == without_bots:
        raise RuntimeError("Runtime entity number did not change with reserved bot slots")
    print(f"PASS BSP entity 45: runtime {without_bots} then {with_bots}; unrelated entities preserved")
