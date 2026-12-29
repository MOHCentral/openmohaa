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

#include "anti_stwh.h"

#include <cstdio>
#include <cstdlib>

using namespace AntiSTWH;

static_assert(ShouldCheck(1, true, true));
static_assert(ShouldCheck(-1, true, true));
static_assert(!ShouldCheck(0, true, true));
static_assert(!ShouldCheck(1, false, true));
static_assert(!ShouldCheck(1, true, false));

static_assert((TraceMask & (CONTENTS_TRIGGER | CONTENTS_BODY | CONTENTS_CORPSE | CONTENTS_PLAYERCLIP)) == 0);
static_assert(TraceMask & CONTENTS_SOLID);
static_assert(TraceMask & CONTENTS_WEAPONCLIP);
static_assert(TraceMask & CONTENTS_FENCE);

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition); \
            std::abort();                                                                \
        }                                                                                \
    } while (false)

int main()
{
    trace_t trace {};
    trace.entityNum = ENTITYNUM_NONE;
    trace.fraction  = 1.0f;
    CHECK(!BlocksMuzzle(trace, false));

    // Starting inside a brush need not produce a surface hit or even an entity.
    trace.startsolid = qtrue;
    CHECK(BlocksMuzzle(trace, false));
    trace.startsolid = qfalse;
    trace.allsolid   = qtrue;
    CHECK(BlocksMuzzle(trace, false));
    trace.allsolid = qfalse;

    trace.entityNum = ENTITYNUM_WORLD;
    trace.contents  = CONTENTS_SOLID;
    trace.fraction  = 0.0f;
    CHECK(BlocksMuzzle(trace, false));
    trace.fraction = 0.999f;
    CHECK(BlocksMuzzle(trace, false));
    trace.fraction = 1.0f;
    CHECK(!BlocksMuzzle(trace, false));

    trace.fraction          = 0.5f;
    const int passThrough[] = {SURF_GLASS, SURF_FOLIAGE, SURF_PUDDLE, SURF_PAPER, SURF_NONSOLID};
    for (int surface : passThrough) {
        trace.surfaceFlags = surface | SURF_NOMARKS;
        CHECK(!BlocksMuzzle(trace, false));
    }

    // Wood and metal penetration belongs to the normal bullet path beyond the muzzle.
    trace.surfaceFlags = SURF_WOOD;
    CHECK(BlocksMuzzle(trace, false));
    trace.surfaceFlags = SURF_METAL;
    CHECK(BlocksMuzzle(trace, false));

    // A solid brush door counts, an ordinary bounding box or trigger does not.
    trace.entityNum    = 42;
    trace.surfaceFlags = 0;
    CHECK(BlocksMuzzle(trace, true));
    CHECK(!BlocksMuzzle(trace, false));
    trace.surfaceFlags = SURF_GLASS;
    CHECK(!BlocksMuzzle(trace, true));
    trace.surfaceFlags = 0;
    trace.contents     = CONTENTS_TRIGGER | CONTENTS_SOLID;
    CHECK(!BlocksMuzzle(trace, true));
    trace.startsolid = qtrue;
    CHECK(!BlocksMuzzle(trace, true));
    trace.contents = CONTENTS_SOLID;
    CHECK(!BlocksMuzzle(trace, false));
    CHECK(BlocksMuzzle(trace, true));
    return 0;
}
