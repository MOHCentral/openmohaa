"""Exercise script command registration in a private stock-data dedicated server."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import zipfile


FIRST_MAP_SCRIPT = """main:
    local.status = registercmd "m2_once" first_handler
    println "M2_STATUS " local.status
    registercmd "m2_once" second_handler
    local.replaced = registercmd "m2_once" NIL
    println "M2_NIL " local.replaced
    registercmd "m2_other" other_handler
end

first_handler local.first local.second:
    println "M2_FIRST " local.first " " local.second
end

second_handler local.first local.second:
    println "M2_SECOND " local.first " " local.second
end

other_handler local.first:
    println "M2_OTHER " local.first
end
"""

SECOND_MAP_SCRIPT = """main:
    println "M2_NEW_MAP"
end
"""


def run(server: Path, game: Path, data: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="openmohaa-registercmd-") as temp:
        root = Path(temp)
        main = root / "main"
        main.mkdir()
        home = root / "home"
        home.mkdir()

        for pack in (data / "main").iterdir():
            if pack.is_file() and re.fullmatch(r"pak\d\w*\.pk3", pack.name, re.I):
                (main / pack.name.lower()).symlink_to(pack.resolve())

        with zipfile.ZipFile(main / "zzz_registercmd_test.pk3", "w") as archive:
            archive.writestr("maps/dm/mohdm1_precache.scr", FIRST_MAP_SCRIPT)
            archive.writestr("maps/dm/mohdm2_precache.scr", SECOND_MAP_SCRIPT)

        shutil.copy2(game, root / game.name)
        executable = shutil.copy2(server, root / "omohaaded")
        settings = {
            "fs_basepath": root,
            "fs_homepath": home,
            "dedicated": 1,
            "developer": 1,
            "net_enabled": 0,
            "sv_gamespy": 0,
            "com_updatecheck_enabled": 0,
            "g_gametype": 2,
            "sv_maxclients": 1,
            "sv_maxbots": 0,
        }
        cmd = [str(executable)]
        for key, value in settings.items():
            cmd.extend(["+set", key, str(value)])
        cmd.extend(["+map", "dm/mohdm1"])

        log = root / "server.log"
        with log.open("wb") as output, subprocess.Popen(
            cmd,
            cwd=root,
            env={**os.environ, "HOME": str(home)},
            stdin=subprocess.PIPE,
            stdout=output,
            stderr=subprocess.STDOUT,
        ) as process:
            offset = 0

            def expect(pattern: str, timeout: float = 10) -> None:
                nonlocal offset
                deadline = time.monotonic() + timeout
                while True:
                    text = log.read_text(errors="replace")
                    found = re.search(pattern, text[offset:], re.I)
                    if found:
                        offset += found.end()
                        return
                    if process.poll() is not None or time.monotonic() >= deadline:
                        raise AssertionError(f"Missing {pattern!r}\n{text[-2500:]}")
                    time.sleep(0.05)

            def send(command: str) -> None:
                assert process.stdin is not None
                process.stdin.write((command + "\n").encode())
                process.stdin.flush()

            try:
                expect(r"M2_STATUS\s+1", 90)
                expect(r"M2_NIL\s+0")
                expect("Server Initialization Complete", 45)
                send("m2_once alpha beta")
                expect(r"M2_SECOND\s+alpha\s+beta")
                send("M2_ONCE upper case")
                expect(r"M2_SECOND\s+upper\s+case")
                send("m2_other gamma")
                expect(r"M2_OTHER\s+gamma")
                send("status")
                expect(r"map:\s+dm/mohdm1")

                before_change = log.read_text(errors="replace")
                assert "M2_FIRST alpha beta" not in before_change
                assert before_change.count("M2_SECOND alpha beta") == 1
                assert before_change.count("M2_SECOND upper case") == 1

                send("set developer 0")
                send("restart")
                expect("Server Initialization Complete", 45)
                send("set developer 1")
                send("m2_once round trip")
                expect(r"M2_SECOND\s+round\s+trip")

                before_change = log.read_text(errors="replace")
                send("map dm/mohdm2")
                expect("M2_NEW_MAP", 45)
                expect("Server Initialization Complete", 45)
                send("m2_once stale")
                send("status")
                expect(r"map:\s+dm/mohdm2")
                after_change = log.read_text(errors="replace")
                assert process.poll() is None, after_change[-2500:]
                assert after_change.count("M2_SECOND") == before_change.count("M2_SECOND")

                send("quit")
                assert process.wait(timeout=10) == 0
            finally:
                if process.poll() is None:
                    process.kill()
                    process.wait(timeout=10)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=Path)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--data", required=True, type=Path)
    args = parser.parse_args()
    run(args.server, args.game, args.data)
    print("registercmd dedicated stock-data test passed", flush=True)
