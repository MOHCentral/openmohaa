/*
===========================================================================
Copyright (C) 2025 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.
===========================================================================
*/

#include "../tr_ghost.h"
#include <cassert>
#include <cstdlib>
#include <iostream>

extern int frameTime;

extern "C" void Z_Free(void *ptr)
{
    free(ptr);
}

#ifdef ZONE_DEBUG
extern "C" void *Z_MallocDebug(int size, const char *label, const char *file, int line)
{
    return calloc(1, size);
}

extern "C" void *Z_TagMallocDebug(int size, int tag, const char *label, const char *file, int line)
{
    return malloc(size);
}
#else
extern "C" void *Z_Malloc(int size)
{
    return calloc(1, size);
}

extern "C" void *Z_TagMalloc(int size, int tag)
{
    return malloc(size);
}
#endif

extern "C" void Com_Error(int code, const char *fmt, ...)
{
    std::cerr << "Com_Error called!" << std::endl;
    exit(1);
}

extern "C" void GL_Bind(image_t *image) {}
TexImage2Dproc *qglTexImage2D;
extern "C" void Com_Printf(const char *fmt, ...) {}

trGlobals_t tr;
refimport_t ri;

static ParticleEmitter *makeEmitter(
    Vector   pos,
    float    minRate,
    float    maxRate,
    qboolean particles,
    qboolean gravityWell,
    qboolean ballLightning,
    int      radius,
    int      subdivisions
)
{
    return new ParticleEmitter(
        pos,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        0.0f,
        minRate,
        maxRate,
        0xFFFFFFFF,
        0xFFFFFFFF,
        1.0f,
        1.0f,
        qfalse,
        0.0f,
        0.0f,
        1.0f,
        1.0f,
        particles,
        gravityWell,
        0.0f,
        ballLightning,
        radius,
        radius,
        5.0f,
        subdivisions,
        qfalse,
        0,
        0
    );
}

static bool test_ghost_texture_update_no_emitters()
{
    GhostTexture gt;
    tr.refdef.time = 1000;
    gt.m_width     = 100;
    gt.m_height    = 100;
    gt.m_texture   = new unsigned int[gt.m_width * gt.m_height]();

    gt.Update();

    delete[] gt.m_texture;
    gt.m_texture = NULL;
    return true;
}

static bool test_ghost_texture_update_basic_emitter()
{
    GhostTexture gt;
    tr.refdef.time = 1000;
    gt.m_width     = 100;
    gt.m_height    = 100;
    gt.m_texture   = new unsigned int[gt.m_width * gt.m_height]();

    ParticleEmitter *pe = makeEmitter(Vector(0, 0, 0), 0.0f, 0.0f, qfalse, qfalse, qfalse, 0, 0);
    gt.m_emitterList.AddObject(pe);
    gt.Update();

    assert(gt.m_texture[0] == 0xFFFFFFFF);

    delete pe;
    delete[] gt.m_texture;
    gt.m_texture = NULL;
    return true;
}

static bool test_ghost_texture_update_gravity_well()
{
    GhostTexture gt;
    tr.refdef.time = 1000;
    gt.m_width     = 100;
    gt.m_height    = 100;
    gt.m_texture   = new unsigned int[gt.m_width * gt.m_height]();

    ParticleEmitter *pe = makeEmitter(Vector(0, 0, 0), 0.0f, 0.0f, qfalse, qtrue, qfalse, 0, 0);
    gt.m_emitterList.AddObject(pe);
    gt.Update();

    assert(gt.m_texture[0] == 0);

    delete pe;
    delete[] gt.m_texture;
    gt.m_texture = NULL;
    return true;
}

static bool test_ghost_texture_update_particles()
{
    GhostTexture gt;
    tr.refdef.time = 1000;
    frameTime      = 16;
    gt.m_width     = 100;
    gt.m_height    = 100;
    gt.m_texture   = new unsigned int[gt.m_width * gt.m_height]();

    ParticleEmitter *pe = makeEmitter(Vector(50, 50, 0), 0.1f, 0.1f, qtrue, qfalse, qfalse, 0, 0);
    gt.m_emitterList.AddObject(pe);
    gt.Update();

    assert(pe->particleList.NumObjects() > 0);

    for (int i = pe->particleList.NumObjects(); i > 0; i--) {
        delete pe->particleList.ObjectAt(i);
    }
    delete pe;
    delete[] gt.m_texture;
    gt.m_texture = NULL;
    return true;
}

static bool test_ghost_texture_update_particle_alive()
{
    GhostTexture gt;
    tr.refdef.time = 1000;
    frameTime      = 16;
    gt.m_width     = 100;
    gt.m_height    = 100;
    gt.m_texture   = new unsigned int[gt.m_width * gt.m_height]();

    ParticleEmitter *pe = makeEmitter(Vector(50, 50, 0), 0.0f, 0.0f, qtrue, qfalse, qfalse, 0, 0);
    Particle        *p  = new Particle(
        Vector(50, 50, 0),
        Vector(0, 0, 0),
        Vector(0, 0, 0),
        0xFFFFFFFF,
        0xFFFFFFFF,
        1.0f,
        qfalse,
        0.0f,
        0.0f,
        1.5f,
        0,
        Vector(0, 0, 0),
        qfalse,
        0,
        0
    );
    p->m_color = 0xFFFFFFFF;
    pe->particleList.AddObject(p);

    gt.m_emitterList.AddObject(pe);
    gt.Update();

    assert(pe->particleList.NumObjects() == 1);

    delete p;
    delete pe;
    delete[] gt.m_texture;
    gt.m_texture = NULL;
    return true;
}

static bool test_ghost_texture_update_ball_lightning()
{
    GhostTexture gt;
    tr.refdef.time = 1000;
    gt.m_width     = 100;
    gt.m_height    = 100;
    gt.m_texture   = new unsigned int[gt.m_width * gt.m_height]();

    ParticleEmitter *pe = makeEmitter(Vector(50, 50, 0), 0.0f, 0.0f, qfalse, qfalse, qtrue, 10, 2);
    gt.m_emitterList.AddObject(pe);
    gt.Update();

    bool foundTexel = false;
    for (int i = 0; i < gt.m_width * gt.m_height; i++) {
        if (gt.m_texture[i] != 0) {
            foundTexel = true;
            break;
        }
    }
    assert(foundTexel);

    delete pe;
    delete[] gt.m_texture;
    gt.m_texture = NULL;
    return true;
}

int main()
{
    if (!test_ghost_texture_update_no_emitters()) {
        std::cerr << "test_ghost_texture_update_no_emitters failed!" << std::endl;
        return 1;
    }
    if (!test_ghost_texture_update_basic_emitter()) {
        std::cerr << "test_ghost_texture_update_basic_emitter failed!" << std::endl;
        return 1;
    }
    if (!test_ghost_texture_update_gravity_well()) {
        std::cerr << "test_ghost_texture_update_gravity_well failed!" << std::endl;
        return 1;
    }
    if (!test_ghost_texture_update_particles()) {
        std::cerr << "test_ghost_texture_update_particles failed!" << std::endl;
        return 1;
    }
    if (!test_ghost_texture_update_particle_alive()) {
        std::cerr << "test_ghost_texture_update_particle_alive failed!" << std::endl;
        return 1;
    }
    if (!test_ghost_texture_update_ball_lightning()) {
        std::cerr << "test_ghost_texture_update_ball_lightning failed!" << std::endl;
        return 1;
    }
    std::cout << "All GhostTexture tests passed!" << std::endl;
    return 0;
}
