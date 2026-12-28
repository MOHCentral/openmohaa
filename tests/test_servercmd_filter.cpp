/*
===========================================================================
Copyright (C) 2026 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

OpenMoHAA source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with OpenMoHAA source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// Added in OPM
//  Regression tests for server-supplied console commands.

#include "../code/cgame/cg_servercmds_filter.h"

#include <cstdio>

extern "C" {
cgs_t              cgs = {};
clientGameImport_t cgi = {};

static cvar_t userCreatedCvar = {};

static cvar_t *FindUserCvar(const char *)
{
    return &userCreatedCvar;
}
}

static bool Check(const char *text, bool expected)
{
    char command[MAX_STRING_CHARS];

    Q_strncpyz(command, text, sizeof(command));
    bool actual = CG_IsStatementAllowed(command) != qfalse;
    if (actual != expected) {
        std::fprintf(stderr, "unexpected server command filter result for %s\n", text);
        return false;
    }
    return true;
}

int main()
{
    cgs.localServer = qfalse;
    userCreatedCvar.flags = CVAR_USER_CREATED;
    cgi.Cvar_Find        = FindUserCvar;

    return Check("echo hello", true)
        && Check("echo; play music", true)
        && Check("set name player", true)
        && Check("name player", false)
        && Check("echo;quit", false)
        && Check("echo;saveshot", false)
        && Check("echo\rquit", false)
        && Check("// comment\rquit", false)
        && Check("set custom;quit", false)
        && Check("screenshot capture 65536 65536", false)
        && Check("screenshotJPEG capture", false)
        && Check("levelshot", false)
        && Check("custom_command", false)
        && Check("quit", false)
        ? 0 : 1;
}
