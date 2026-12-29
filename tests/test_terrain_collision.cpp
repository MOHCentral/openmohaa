/*
 * Regression tests for terrain collision and sight traces in cm_terrain.c
 * (issue #189: grenades at max range losing splash damage on terrain).
 */

#include "cm_local.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #condition);       \
            std::abort();                                                                      \
        }                                                                                      \
    } while (false)

static bool NearlyEqual(float a, float b, float eps = 1e-3f)
{
    return std::fabs(a - b) <= eps;
}

extern "C" {
clipMap_t cm;
sphere_t  sphere;
cvar_t   *cm_ter_usesphere = nullptr;

qboolean CM_PlaneFromPoints(vec4_t plane, vec3_t a, vec3_t b, vec3_t c)
{
    vec3_t d1, d2;

    VectorSubtract(b, a, d1);
    VectorSubtract(c, a, d2);
    CrossProduct(d2, d1, plane);
    if (VectorNormalize(plane) == 0) {
        return qfalse;
    }

    plane[3] = DotProduct(a, plane);
    return qtrue;
}
}

static cvar_t g_useSphereCvar = {};

static void SetupTerrainEnv()
{
    std::memset(&cm, 0, sizeof(cm));
    std::memset(&sphere, 0, sizeof(sphere));
    g_useSphereCvar.integer = 1;
    cm_ter_usesphere        = &g_useSphereCvar;
    CM_PrepareGenerateTerrainCollide();
}

static traceWork_t MakePointTraceWork(const vec3_t start, const vec3_t end)
{
    traceWork_t tw;
    std::memset(&tw, 0, sizeof(tw));
    tw.trace.fraction = 1.0f;
    tw.isPoint        = qtrue;
    VectorCopy(start, tw.start);
    VectorCopy(end, tw.end);
    for (int i = 0; i < 3; ++i) {
        if (start[i] < end[i]) {
            tw.bounds[0][i] = start[i];
            tw.bounds[1][i] = end[i];
        } else {
            tw.bounds[0][i] = end[i];
            tw.bounds[1][i] = start[i];
        }
    }
    return tw;
}

static traceWork_t MakeSphereTraceWork(const vec3_t start, const vec3_t end, float radius)
{
    traceWork_t tw;
    std::memset(&tw, 0, sizeof(tw));
    tw.trace.fraction = 1.0f;
    tw.isPoint        = qfalse;
    VectorCopy(start, tw.start);
    VectorCopy(end, tw.end);
    VectorSet(tw.size[0], -radius, -radius, -radius);
    VectorSet(tw.size[1], radius, radius, radius);
    tw.radius = radius;
    tw.height = radius;
    for (int i = 0; i < 3; ++i) {
        if (start[i] < end[i]) {
            tw.bounds[0][i] = start[i] - radius;
            tw.bounds[1][i] = end[i] + radius;
        } else {
            tw.bounds[0][i] = end[i] - radius;
            tw.bounds[1][i] = start[i] + radius;
        }
    }
    return tw;
}

static trace_t RunSphereTrace(terrainCollide_t *tc, const vec3_t start, const vec3_t end, float radius)
{
    traceWork_t tw = MakeSphereTraceWork(start, end, radius);
    sphere.use     = qtrue;
    sphere.radius  = radius;
    VectorClear(sphere.offset);
    CM_TraceThroughTerrainCollide(&tw, tc);
    sphere.use = qfalse;
    for (int i = 0; i < 3; ++i) {
        tw.trace.endpos[i] = start[i] + tw.trace.fraction * (end[i] - start[i]);
    }
    return tw.trace;
}

static qboolean RunPointSightTrace(terrainCollide_t *tc, const vec3_t start, const vec3_t end, trace_t *outTrace = nullptr)
{
    traceWork_t tw = MakePointTraceWork(start, end);
    sphere.use     = qfalse;
    CM_TraceThroughTerrainCollide(&tw, tc);
    qboolean clear = (tw.trace.allsolid || tw.trace.startsolid || tw.trace.fraction < 1.0f) ? qfalse : qtrue;

    traceWork_t sightTw    = MakePointTraceWork(start, end);
    qboolean    sightClear = CM_SightTraceThroughTerrainCollide(&sightTw, tc);
    CHECK(sightClear == clear);

    if (outTrace) {
        *outTrace = tw.trace;
        for (int i = 0; i < 3; ++i) {
            outTrace->endpos[i] = start[i] + outTrace->fraction * (end[i] - start[i]);
        }
    }
    return clear;
}

static terrainCollide_t BuildFlatPatch()
{
    cTerraPatch_t    patch;
    terrainCollide_t tc;
    std::memset(&patch, 0, sizeof(patch));
    std::memset(&tc, 0, sizeof(tc));
    CM_GenerateTerrainCollide(&patch, &tc);
    return tc;
}

static terrainCollide_t BuildSlopedPatch()
{
    cTerraPatch_t    patch;
    terrainCollide_t tc;
    std::memset(&patch, 0, sizeof(patch));
    std::memset(&tc, 0, sizeof(tc));
    for (int j = 0; j < 9; ++j) {
        for (int i = 0; i < 9; ++i) {
            // Rise linearly along +X by 16 units per cell (heightmap is doubled).
            patch.heightmap[j * 9 + i] = static_cast<byte>(i * 8);
        }
    }
    CM_GenerateTerrainCollide(&patch, &tc);
    return tc;
}

static terrainCollide_t BuildRidgeOrValleyPatch(bool ridge)
{
    cTerraPatch_t    patch;
    terrainCollide_t tc;
    std::memset(&patch, 0, sizeof(patch));
    std::memset(&tc, 0, sizeof(tc));
    // Cell (0,0) has (i+j)&1 == 0, diagonal runs from (0,0) to (64,64).
    // For ridge (eMode == 1): diagonal vertices high (z=64), off-diagonal vertices low (z=0).
    // For valley (eMode == 2): diagonal vertices low (z=0), off-diagonal vertices high (z=64).
    for (int j = 0; j < 9; ++j) {
        for (int i = 0; i < 9; ++i) {
            bool onDiag = ((i + j) % 2) == 0;
            bool high   = ridge ? onDiag : !onDiag;
            patch.heightmap[j * 9 + i] = static_cast<byte>(high ? 32 : 0);
        }
    }
    CM_GenerateTerrainCollide(&patch, &tc);
    return tc;
}

static float PlaneHeightAt(const vec4_t plane, float x, float y)
{
    return (plane[3] - plane[0] * x - plane[1] * y) / plane[2];
}

static void CheckLandingAndPlayerSight(terrainCollide_t *tc, int cellI, int cellJ, int planeIdx, float startX, float startY)
{
    const vec4_t& plane = tc->squares[cellI][cellJ].plane[planeIdx];
    const float   radius = 2.0f;
    // Choose a high-speed max-range landing step (~36.85 horizontal, -41.6 vertical at 20 Hz).
    vec3_t start = {startX - 18.0f, startY, PlaneHeightAt(plane, startX, startY) + 22.0f};
    vec3_t end   = {start[0] + 36.85f, start[1], start[2] - 41.6f};

    trace_t tr = RunSphereTrace(tc, start, end, radius);
    CHECK(std::isfinite(tr.fraction));
    CHECK(!tr.startsolid);
    CHECK(tr.fraction > 0.0f && tr.fraction < 1.0f);

    float dEnd = DotProduct(tr.endpos, plane) - plane[3];
    // For convex ridges or sloped edges we may hit the neighbor plane slightly earlier;
    // verify the resting center is strictly above the target plane (never tunneled underneath).
    CHECK(dEnd >= radius + SURFACE_CLIP_EPSILON - 1e-2f);

    vec3_t playerCentroid = {tr.endpos[0] + 40.0f, tr.endpos[1], tr.endpos[2] + 47.0f};
    trace_t sightTr;
    qboolean clear = RunPointSightTrace(tc, tr.endpos, playerCentroid, &sightTr);
    CHECK(clear == qtrue);
    CHECK(sightTr.fraction == 1.0f);
    CHECK(!sightTr.startsolid);
}

static void TestMaxRangeGrenadeLanding()
{
    terrainCollide_t flat   = BuildFlatPatch();
    terrainCollide_t sloped = BuildSlopedPatch();
    terrainCollide_t ridge  = BuildRidgeOrValleyPatch(true);
    terrainCollide_t valley = BuildRidgeOrValleyPatch(false);

    CHECK(ridge.squares[0][0].eMode == 1);
    CHECK(valley.squares[0][0].eMode == 2);

    // Flat interior and patch edge (i = 7).
    CheckLandingAndPlayerSight(&flat, 2, 2, 0, 160.0f, 160.0f);
    CheckLandingAndPlayerSight(&flat, 7, 3, 0, 480.0f, 224.0f);

    // Sloped interior and patch edge (i = 7).
    CheckLandingAndPlayerSight(&sloped, 2, 2, 0, 160.0f, 160.0f);
    CheckLandingAndPlayerSight(&sloped, 7, 3, 0, 480.0f, 224.0f);

    // Ridge and valley cells.
    CheckLandingAndPlayerSight(&ridge, 0, 0, 0, 20.0f, 44.0f);
    CheckLandingAndPlayerSight(&ridge, 0, 0, 1, 44.0f, 20.0f);
    CheckLandingAndPlayerSight(&valley, 0, 0, 0, 20.0f, 44.0f);
    CheckLandingAndPlayerSight(&valley, 0, 0, 1, 44.0f, 20.0f);

    // Specifically verify exact landing clearance on the sloped patch (dx=+36.85, dz=-41.6).
    const vec4_t& slopePlane = sloped.squares[3][3].plane[0];
    vec3_t start = {210.0f, 210.0f, PlaneHeightAt(slopePlane, 228.0f, 210.0f) + 22.0f};
    vec3_t end   = {start[0] + 36.85f, start[1], start[2] - 41.6f};
    trace_t tr   = RunSphereTrace(&sloped, start, end, 2.0f);
    float dEnd   = DotProduct(tr.endpos, slopePlane) - slopePlane[3];
    CHECK(NearlyEqual(dEnd, 2.0f + SURFACE_CLIP_EPSILON, 1e-2f));
}

static void TestUpwardBounceAndHorizontalSlide()
{
    terrainCollide_t flat = BuildFlatPatch();

    // Sphere overlapping clip margin (d1 = 1.9 < radius 2.0), bouncing upward to d2 = 20.
    vec3_t upStart = {160.0f, 160.0f, 1.9f};
    vec3_t upEnd   = {160.0f, 160.0f, 20.0f};
    trace_t upTr   = RunSphereTrace(&flat, upStart, upEnd, 2.0f);
    CHECK(std::isfinite(upTr.fraction));
    CHECK(upTr.fraction == 1.0f);

    // Sphere sliding parallel to the surface (d1 == d2 == 1.9).
    vec3_t slideStart = {160.0f, 160.0f, 1.9f};
    vec3_t slideEnd   = {190.0f, 160.0f, 1.9f};
    trace_t slideTr   = RunSphereTrace(&flat, slideStart, slideEnd, 2.0f);
    CHECK(std::isfinite(slideTr.fraction));
    CHECK(slideTr.fraction == 1.0f);

    // Sphere sliding parallel while slightly below the surface (d1 == d2 == -1.0): must not NaN.
    vec3_t belowSlideStart = {160.0f, 160.0f, -1.0f};
    vec3_t belowSlideEnd   = {190.0f, 160.0f, -1.0f};
    trace_t belowSlideTr   = RunSphereTrace(&flat, belowSlideStart, belowSlideEnd, 2.0f);
    CHECK(std::isfinite(belowSlideTr.fraction));
    CHECK(belowSlideTr.fraction >= 0.0f && belowSlideTr.fraction <= 1.0f);
}

static void TestRidgeSightTrace()
{
    terrainCollide_t ridge = BuildRidgeOrValleyPatch(true);
    CHECK(ridge.squares[0][0].eMode == 1);

    // Cell (0,0) has ridge along x == y at z == 64; off-diagonal corners (0,64) and (64,0) are z == 0.
    // A line from (10, 50, 50) to (50, 10, 50) crosses the ridge at (30, 30, 50) -> BLOCKED!
    // A line from (10, 50, 68) to (50, 10, 68) stays strictly above the ridge crest -> CLEAR!
    vec3_t highStart = {10.0f, 50.0f, 68.0f};
    vec3_t highEnd   = {50.0f, 10.0f, 68.0f};
    trace_t highTr;
    CHECK(RunPointSightTrace(&ridge, highStart, highEnd, &highTr) == qtrue);
    CHECK(highTr.fraction == 1.0f);

    // Verify a sight trace over the sloped side but above the ridge crest also passes cleanly.
    // At (10, 50), ridge height is 24 (plane[0]: z = x - y + 64 = 10 - 50 + 64 = 24).
    // At (30, 30), crest height is 64.
    // At (50, 10), plane[1] height is 24 (z = y - x + 64 = 10 - 50 + 64 = 24).
    // Start at z = 65, end at z = 65: strictly above crest, no phantom hit.
    vec3_t crestStart = {10.0f, 50.0f, 65.0f};
    vec3_t crestEnd   = {50.0f, 10.0f, 65.0f};
    trace_t crestTr;
    CHECK(RunPointSightTrace(&ridge, crestStart, crestEnd, &crestTr) == qtrue);
    CHECK(crestTr.fraction == 1.0f);

    // Now start at (10, 50, 30) (above plane[0], where z=24) going straight to (50, 10, 30)
    // (above plane[1], where z=24). It crosses plane[0] at (16, 44, 30) -> must hit plane[0]
    // and report plane[0]'s exact normal (NOT plane[1]'s normal!).
    vec3_t lowStart = {10.0f, 50.0f, 30.0f};
    vec3_t lowEnd   = {50.0f, 10.0f, 30.0f};
    trace_t lowTr;
    CHECK(RunPointSightTrace(&ridge, lowStart, lowEnd, &lowTr) == qfalse);
    CHECK(lowTr.fraction > 0.0f && lowTr.fraction < 1.0f);

    const vec4_t& p0 = ridge.squares[0][0].plane[0];
    CHECK(NearlyEqual(lowTr.plane.normal[0], p0[0]));
    CHECK(NearlyEqual(lowTr.plane.normal[1], p0[1]));
    CHECK(NearlyEqual(lowTr.plane.normal[2], p0[2]));
    CHECK(NearlyEqual(lowTr.plane.dist, p0[3]));

    // Reverse direction: start at (50, 10, 30) going to (10, 50, 30) -> must hit plane[1] normal.
    trace_t revTr;
    CHECK(RunPointSightTrace(&ridge, lowEnd, lowStart, &revTr) == qfalse);
    CHECK(revTr.fraction > 0.0f && revTr.fraction < 1.0f);

    const vec4_t& p1 = ridge.squares[0][0].plane[1];
    CHECK(NearlyEqual(revTr.plane.normal[0], p1[0]));
    CHECK(NearlyEqual(revTr.plane.normal[1], p1[1]));
    CHECK(NearlyEqual(revTr.plane.normal[2], p1[2]));
    CHECK(NearlyEqual(revTr.plane.dist, p1[3]));

    // Also verify a trace above triangle 0 going diagonally along the slope above the crest (never crossing either plane)
    // previously could hit the extended plane of triangle 1 before reaching the ridge.
    // Start at (5, 59, 12) (above plane[0]: z=10) to (5, 5, 66) (above crest: z=64).
    // Extended plane[1] at (5, 59) is z = 59 - 5 + 64 = 118 (above the ray!).
    vec3_t alongTri0Start = {5.0f, 59.0f, 12.0f};
    vec3_t alongTri0End   = {5.0f, 5.0f, 66.0f};
    trace_t alongTr;
    CHECK(RunPointSightTrace(&ridge, alongTri0Start, alongTri0End, &alongTr) == qtrue);
    CHECK(alongTr.fraction == 1.0f);
}

static void TestUnderTerrainBlockingPreserved()
{
    terrainCollide_t flat = BuildFlatPatch();

    // Point trace straight up from z = -50 to z = +50 must be blocked.
    vec3_t ptStart = {160.0f, 160.0f, -50.0f};
    vec3_t ptEnd   = {160.0f, 160.0f, 50.0f};
    trace_t ptTr;
    CHECK(RunPointSightTrace(&flat, ptStart, ptEnd, &ptTr) == qfalse);
    CHECK(ptTr.fraction >= 0.0f && ptTr.fraction < 1.0f);

    // Point trace starting just inside clip margin below terrain (z = -0.05 to z = +50):
    // fraction must be clamped to >= 0.0f (never negative).
    vec3_t epsStart = {160.0f, 160.0f, -0.05f};
    vec3_t epsEnd   = {160.0f, 160.0f, 50.0f};
    trace_t epsTr;
    CHECK(RunPointSightTrace(&flat, epsStart, epsEnd, &epsTr) == qfalse);
    CHECK(epsTr.fraction >= 0.0f && epsTr.fraction < 1.0f);

    // Point trace entering patch from just outside horizontally and just below plane (z = -0.05):
    // bypasses CM_CheckStartInsideTerrain and directly tests CM_TestTerrainPlaneTri leave-branch clamp to 0.
    vec3_t edgeEpsStart = {-0.01f, 160.0f, -0.05f};
    vec3_t edgeEpsEnd   = {100.0f, 160.0f, 10.0f};
    trace_t edgeEpsTr;
    CHECK(RunPointSightTrace(&flat, edgeEpsStart, edgeEpsEnd, &edgeEpsTr) == qfalse);
    CHECK(edgeEpsTr.fraction == 0.0f);
    CHECK(!edgeEpsTr.startsolid);

    // Sphere trace (radius = 2) moving upward from below terrain must be blocked with valid fraction.
    vec3_t spStart = {160.0f, 160.0f, -50.0f};
    vec3_t spEnd   = {160.0f, 160.0f, 50.0f};
    trace_t spTr   = RunSphereTrace(&flat, spStart, spEnd, 2.0f);
    CHECK(std::isfinite(spTr.fraction));
    CHECK(spTr.fraction >= 0.0f && spTr.fraction < 1.0f);

    // Sphere trace starting just below terrain (z = -0.05 to z = +50).
    vec3_t spEpsStart = {160.0f, 160.0f, -0.05f};
    vec3_t spEpsEnd   = {160.0f, 160.0f, 50.0f};
    trace_t spEpsTr   = RunSphereTrace(&flat, spEpsStart, spEpsEnd, 2.0f);
    CHECK(std::isfinite(spEpsTr.fraction));
    CHECK(spEpsTr.fraction >= 0.0f && spEpsTr.fraction < 1.0f);
}

static void TestValleyAndSingleTriangleModes()
{
    terrainCollide_t valley = BuildRidgeOrValleyPatch(false);
    CHECK(valley.squares[0][0].eMode == 2);

    // Valley cell (0,0): diagonal (0,0)-(64,64) at z=0; off-diagonal corners (0,64) and (64,0) at z=64.
    // Trace across the valley at z = 30 stays strictly above both planes -> CLEAR.
    vec3_t clearStart = {20.0f, 44.0f, 50.0f};
    vec3_t clearEnd   = {44.0f, 20.0f, 50.0f};
    trace_t clearTr;
    CHECK(RunPointSightTrace(&valley, clearStart, clearEnd, &clearTr) == qtrue);
    CHECK(clearTr.fraction == 1.0f);

    // Vertical hit into triangle 0 at (16, 48): plane[0] has z = y - x = 32.
    const vec4_t& vp0 = valley.squares[0][0].plane[0];
    vec3_t hit0Start  = {16.0f, 48.0f, 64.0f};
    vec3_t hit0End    = {16.0f, 48.0f, 0.0f};
    trace_t hit0Tr;
    CHECK(RunPointSightTrace(&valley, hit0Start, hit0End, &hit0Tr) == qfalse);
    float expectedFrac0 = (64.0f - 32.0f - SURFACE_CLIP_EPSILON) / 64.0f;
    CHECK(NearlyEqual(hit0Tr.fraction, expectedFrac0, 1e-2f));
    CHECK(NearlyEqual(hit0Tr.plane.normal[0], vp0[0]));
    CHECK(NearlyEqual(hit0Tr.plane.normal[1], vp0[1]));
    CHECK(NearlyEqual(hit0Tr.plane.normal[2], vp0[2]));
    CHECK(NearlyEqual(hit0Tr.plane.dist, vp0[3]));

    // Vertical hit into triangle 1 at (48, 16): plane[1] has z = x - y = 32.
    const vec4_t& vp1 = valley.squares[0][0].plane[1];
    vec3_t hit1Start  = {48.0f, 16.0f, 64.0f};
    vec3_t hit1End    = {48.0f, 16.0f, 0.0f};
    trace_t hit1Tr;
    CHECK(RunPointSightTrace(&valley, hit1Start, hit1End, &hit1Tr) == qfalse);
    float expectedFrac1 = (64.0f - 32.0f - SURFACE_CLIP_EPSILON) / 64.0f;
    CHECK(NearlyEqual(hit1Tr.fraction, expectedFrac1, 1e-2f));
    CHECK(NearlyEqual(hit1Tr.plane.normal[0], vp1[0]));
    CHECK(NearlyEqual(hit1Tr.plane.normal[1], vp1[1]));
    CHECK(NearlyEqual(hit1Tr.plane.normal[2], vp1[2]));
    CHECK(NearlyEqual(hit1Tr.plane.dist, vp1[3]));

    // Single-triangle modes 3..6: verify each hits inside its own triangle and misses the empty half.
    struct ModeCase {
        int   i;
        int   j;
        int   mode;
        int   srcPlane;
        float insideX, insideY;
        float outsideX, outsideY;
    };
    const ModeCase cases[] = {
        {1, 0, 3, 0, 112.0f, 48.0f, 80.0f, 16.0f},  // (i+j)&1==1, upper-right
        {0, 0, 4, 0, 16.0f, 48.0f, 48.0f, 16.0f},   // (i+j)&1==0, upper-left
        {0, 0, 5, 1, 48.0f, 16.0f, 16.0f, 48.0f},   // (i+j)&1==0, lower-right
        {1, 0, 6, 1, 80.0f, 16.0f, 112.0f, 48.0f},  // (i+j)&1==1, lower-left
    };

    for (const auto& c : cases) {
        terrainCollide_t tc = BuildSlopedPatch();
        terrainCollideSquare_t& sq = tc.squares[c.i][c.j];
        if (c.srcPlane == 1) {
            VectorCopy(sq.plane[1], sq.plane[0]);
            sq.plane[0][3] = sq.plane[1][3];
        }
        sq.eMode = c.mode;

        float zIn  = PlaneHeightAt(sq.plane[0], c.insideX, c.insideY);
        float zOut = PlaneHeightAt(sq.plane[0], c.outsideX, c.outsideY);

        vec3_t inStart  = {c.insideX, c.insideY, zIn + 40.0f};
        vec3_t inEnd    = {c.insideX, c.insideY, zIn - 40.0f};
        trace_t inTr;
        CHECK(RunPointSightTrace(&tc, inStart, inEnd, &inTr) == qfalse);
        CHECK(inTr.fraction > 0.0f && inTr.fraction < 1.0f);
        CHECK(NearlyEqual(inTr.plane.normal[0], sq.plane[0][0]));
        CHECK(NearlyEqual(inTr.plane.normal[1], sq.plane[0][1]));
        CHECK(NearlyEqual(inTr.plane.normal[2], sq.plane[0][2]));

        vec3_t outStart = {c.outsideX, c.outsideY, zOut + 40.0f};
        vec3_t outEnd   = {c.outsideX, c.outsideY, zOut - 40.0f};
        trace_t outTr;
        CHECK(RunPointSightTrace(&tc, outStart, outEnd, &outTr) == qtrue);
        CHECK(outTr.fraction == 1.0f);
    }
}

int main()
{
    SetupTerrainEnv();

    TestMaxRangeGrenadeLanding();
    TestUpwardBounceAndHorizontalSlide();
    TestRidgeSightTrace();
    TestUnderTerrainBlockingPreserved();
    TestValleyAndSingleTriangleModes();

    std::printf("test_terrain_collision passed\n");
    return 0;
}
