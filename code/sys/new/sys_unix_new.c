/*
===========================================================================
Copyright (C) 2023 the OpenMoHAA team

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

#include "../sys_local.h"

#include <signal.h>
#include <unistd.h>
#ifdef HAVE_EXECINFO
#    include <execinfo.h>
#endif

/*
==================
Sys_PlatformInit_New
==================
*/
void Sys_PlatformInit_New() {

}

/*
==================
Sys_PrepareBackTrace
==================
*/
void Sys_PrepareBackTrace() {
}

/*
==================
Sys_PrintBackTrace
==================
*/
void Sys_PrintBackTrace() {
#ifdef HAVE_EXECINFO
    void* backtrace_arr[128];
    char** backtrace_symbols_arr;
    int backtrace_size;
    int i;

    // Fetch the backtrace starting from the current function
    backtrace_size = backtrace(backtrace_arr, ARRAY_LEN(backtrace_arr));
    backtrace_symbols_arr = backtrace_symbols(backtrace_arr, backtrace_size);
    if (!backtrace_symbols_arr) {
        return;
    }

    for (i = 0; i < backtrace_size; i++) {
        fprintf(stderr, "=> %s\n", backtrace_symbols_arr[i]);
    }
    free(backtrace_symbols_arr);
#else
    fprintf(stderr, "Backtrace unavailable in this build.\n");
#endif
}

/*
==============
Sys_DebugPrint
==============
*/
void Sys_DebugPrint(const char* message) {
    fprintf(stderr, "%s", message);
}

/*
==============
Sys_PumpMessageLoop
==============
*/
void Sys_PumpMessageLoop(void)
{
}

/*
==================
SetNormalThreadPriority
==================
*/
void SetNormalThreadPriority(void)
{
}

/*
==================
SetBelowNormalThreadPriority
==================
*/
void SetBelowNormalThreadPriority(void)
{
}
