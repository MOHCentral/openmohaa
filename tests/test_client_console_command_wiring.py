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

"""Check that the actual client dispatcher rejects console-only table entries."""

from pathlib import Path
import re
import sys


source = Path(sys.argv[1]).read_text()
table = source.split("consolecmd_t G_ConsoleCmds[] = {", 1)[1].split("};", 1)[0]
console = source.split("qboolean G_ConsoleCommand(void)", 1)[1]
console = console.split("void G_ClientCommand", 1)[0]
dispatch = source.split("qboolean G_ProcessClientCommand(gentity_t *ent)", 1)[1]
dispatch = dispatch.split("G_CreateMaster", 1)[0]

for name in ("script", "reloadmap", "compilescript", "addbot", "removebot"):
    assert re.search(r'\{"' + name + r'",\s*\w+,\s*qfalse\}', table), name
for name in ("say", "dumpallclasses"):
    assert re.search(r'\{"' + name + r'",\s*\w+,\s*qtrue\s*\}', table), name

assert "game.maxclients" not in dispatch
assert "return cmds->func(NULL);" in console
assert "G_RunRegisteredScriptCommand(NULL, cmd)" in console
assert "return G_RunRegisteredScriptCommand(ent->entity, cmd);" in dispatch
assert re.search(
    r"for\s*\(cmds\s*=\s*G_ConsoleCmds;.*?\)\s*\{\s*"
    r"if\s*\(!Q_stricmp\(cmd,\s*cmds->command\)\)\s*\{\s*"
    r"(?:/\*.*?\*/\s*|//[^\n]*\n\s*)*"
    r"if\s*\(!G_ClientConsoleCommandAllowed\(allowDev,\s*cmds->allclients\)\)\s*"
    r"\{\s*return\s+qfalse;\s*\}\s*return\s+cmds->func\(ent\);",
    dispatch,
    re.S,
)
