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

#include "../code/server/server.h"
#include "../code/client/client.h"

#include <cstdio>
#include <cstdlib>

serverStatic_t svs;

static void RestoreStopwatch(stopWatch_t& stopwatch, int loadTime)
{
    // ArchiveSvsTime has read the saved offsets into the fields at this point.
    SV_AddSvsTimeFixup(&stopwatch.iStartTime);
    SV_AddSvsTimeFixup(&stopwatch.iEndTime);
    svs.time = loadTime;
    SV_FinishSvsTimeFixups();
}

static void CheckStopwatch(
    const char *scenario, const stopWatch_t& stopwatch, int startTime, int endTime, stopWatchType_t type
)
{
    if (stopwatch.iStartTime != startTime || stopwatch.iEndTime != endTime || stopwatch.eType != type) {
        std::fprintf(
            stderr,
            "%s: expected start %d, end %d, type %d; got start %d, end %d, type %d\n",
            scenario, startTime, endTime, type,
            stopwatch.iStartTime, stopwatch.iEndTime, stopwatch.eType
        );
        std::exit(EXIT_FAILURE);
    }
}

int main()
{
    // A compatible save made at 20000 stored the 17000 and 27000 endpoints as offsets.
    stopWatch_t stopwatch = {-3000, 7000, SWT_NORMAL};
    RestoreStopwatch(stopwatch, 60000);
    CheckStopwatch("active stopwatch", stopwatch, 57000, 67000, SWT_NORMAL);

    svs.time = 62000;
    SV_FinishSvsTimeFixups();
    CheckStopwatch("empty fixup queue", stopwatch, 57000, 67000, SWT_NORMAL);

    // Saving two seconds later leaves five seconds on the same ten-second timer.
    stopwatch = {-5000, 5000, SWT_NORMAL};
    RestoreStopwatch(stopwatch, 35000);
    CheckStopwatch("resaved active stopwatch", stopwatch, 30000, 40000, SWT_NORMAL);

    stopwatch = {-11000, -1000, SWT_NORMAL};
    RestoreStopwatch(stopwatch, 80000);
    CheckStopwatch("expired stopwatch", stopwatch, 69000, 79000, SWT_NORMAL);

    stopwatch = {-20000, -20000, SWT_NORMAL};
    RestoreStopwatch(stopwatch, 90000);
    CheckStopwatch("cleared stopwatch", stopwatch, 70000, 70000, SWT_NORMAL);

    stopwatch = {0, 6000, SWT_FUSE_WET};
    RestoreStopwatch(stopwatch, 45375);
    CheckStopwatch("expansion fuse saved at its start time", stopwatch, 45375, 51375, SWT_FUSE_WET);

    return EXIT_SUCCESS;
}
