/*
===========================================================================
Copyright (C) 2026 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software: you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation, either version 2 of the License,
or (at your option) any later version.
===========================================================================
*/

#include "g_local.h"
#include "playerbot.h"

#include <memory>

namespace
{
    constexpr int   pressureTime      = 1800;
    constexpr int   retryDelay        = 2500;
    constexpr int   moveTime          = 1200;
    constexpr int   holdTime          = 350;
    constexpr float minThreatDistance = 128.0f;
    constexpr int   walkMask          = MASK_PLAYERSOLID & ~CONTENTS_TRIGGER;

    bool CoverEnabled()
    {
        static cvar_t *enabled = gi.Cvar_Get("g_bot_cover", "0", 0);
        return enabled->integer != 0;
    }

    bool BlocksShot(Player& bot, const Vector& from, const Vector& to)
    {
        constexpr int mask        = MASK_SHOT & ~(CONTENTS_BODY | CONTENTS_TRIGGER | CONTENTS_FENCE);
        constexpr int passThrough = SURF_FOLIAGE | SURF_GLASS | SURF_PUDDLE | SURF_PAPER | SURF_NONSOLID | SURF_GRILL;
        const trace_t hit         = G_Trace(from, vec_zero, vec_zero, to, &bot, mask, false, "bot cover shot");
        return hit.fraction < 1.0f && !hit.startsolid && !(hit.surfaceFlags & passThrough);
    }

    bool ProvidesCover(Player& bot, const Vector& threatEye, const Vector& spot)
    {
        return BlocksShot(bot, threatEye, spot + Vector(0, 0, DEFAULT_VIEWHEIGHT))
            && BlocksShot(bot, threatEye, spot + Vector(0, 0, MAXS_Z * 0.5f));
    }

    bool FindCover(Player& bot, const Vector& threatEye, Vector& destination)
    {
        Vector away = bot.origin - threatEye;
        away.z      = 0;
        if (away.lengthXYSquared() < Square(minThreatDistance)) {
            return false;
        }

        away.normalize();
        const Vector side(-away.y, away.x, 0);
        const Vector directions[] = {side, -side, away * 0.6f + side * 0.8f, away * 0.6f - side * 0.8f};
        const float  distances[]  = {104.0f, 160.0f};
        const Vector mins(MINS_X, MINS_Y, MINS_Z);
        const Vector maxs(MAXS_X, MAXS_Y, MAXS_Z);
        const Vector step(0, 0, STEPSIZE);
        std::unique_ptr<IPather> path;
        int                     pathChecks = 0;

        for (float distance : distances) {
            for (const Vector& direction : directions) {
                const Vector  sample = bot.origin + direction * distance;
                const trace_t floor  = G_Trace(
                    sample + step, mins, maxs, sample - step, &bot, walkMask, true, "bot cover floor"
                );
                if (floor.startsolid || floor.fraction >= 1.0f || floor.plane.normal[2] < MIN_WALK_NORMAL
                    || (floor.contents & CONTENTS_BODY)) {
                    continue;
                }

                const Vector spot = floor.endpos;
                if (!ProvidesCover(bot, threatEye, spot)) {
                    continue;
                }

                // Allow steps along the direct route. Navigation also checks the route around drops.
                const trace_t route = G_Trace(
                    bot.origin, mins + step, maxs, spot, &bot, walkMask, true, "bot cover route"
                );
                if (route.startsolid || route.fraction < 1.0f) {
                    continue;
                }

                if (!path) {
                    path.reset(IPather::CreatePather());
                }
                PathSearchParameter parameters{};
                parameters.entity     = &bot;
                parameters.fallHeight = static_cast<int>(STEPSIZE);
                path->FindPath(bot.origin, spot, parameters);
                // Recast may return a partial path or project the destination off the cover spot.
                if (path->GetNodeCount() && (path->GetDestination() - spot).lengthSquared() < Square(16.0f)) {
                    destination = spot;
                    return true;
                }
                if (++pathChecks == 2) {
                    return false;
                }
            }
        }
        return false;
    }
} // namespace

void BotController::RecordCoverDamage(const Event& ev)
{
    const auto& ps = controlledEnt->client->ps;
    if (!m_pEnemy || ev.GetEntity(1) != m_pEnemy || cover.moveUntil || cover.holdUntil
        || controlledEnt->IsDead() || (controlledEnt->flags & FL_GODMODE) || ev.GetFloat(2) <= 0.0f
        || level.playerfrozen || ps.pm_type != PM_NORMAL || (ps.pm_flags & (PMF_NO_MOVE | PMF_TURRET))) {
        return;
    }

    const int means = ev.GetInteger(9);
    if ((means == MOD_BULLET || means == MOD_FAST_BULLET || means == MOD_SHOTGUN) && CoverEnabled()) {
        cover.threat        = m_pEnemy;
        cover.pressureUntil = level.inttime + pressureTime;
    }
}

void BotController::StopCombatCover()
{
    if (cover.moveUntil || cover.holdUntil) {
        movement.ClearMove();
    }
    cover.moveUntil     = 0;
    cover.holdUntil     = 0;
    cover.pressureUntil = 0;
    cover.threat        = nullptr;
}

bool BotController::UpdateCombatCover(Weapon *weapon, bool canReact)
{
    const auto& ps = controlledEnt->client->ps;
    if (!CoverEnabled() || cover.threat != m_pEnemy || !weapon
        || (weapon->GetFireType(FIRE_PRIMARY) != FT_BULLET && weapon->GetFireType(FIRE_PRIMARY) != FT_PROJECTILE)
        || !weapon->HasAmmo(FIRE_PRIMARY) || controlledEnt->GetLadder() || controlledEnt->GetVehicle()
        || controlledEnt->GetTurret() || level.playerfrozen || ps.pm_type != PM_NORMAL
        || (ps.pm_flags & (PMF_FROZEN | PMF_NO_MOVE | PMF_TURRET))) {
        if (cover.threat || cover.moveUntil || cover.holdUntil) {
            StopCombatCover();
        }
        return false;
    }

    const int  now    = level.inttime;
    const bool active = cover.moveUntil || cover.holdUntil;
    if (active) {
        if (now >= (cover.holdUntil ? cover.holdUntil : cover.moveUntil)) {
            StopCombatCover();
            return false;
        }
    } else if (!canReact || now >= cover.pressureUntil || now < cover.nextSearch || !controlledEnt->groundentity) {
        return false;
    }

    if (canReact) {
        cover.threatEye = m_vLastEnemyPos + Vector(0, 0, m_pEnemy->viewheight);
    }

    if (!active) {
        cover.pressureUntil = 0;
        cover.nextSearch    = now + retryDelay;
        if (!FindCover(*controlledEnt, cover.threatEye, cover.destination)) {
            StopCombatCover();
            return false;
        }

        movement.MoveTo(cover.destination);
        if (movement.MoveDone()) {
            movement.ClearMove();
            StopCombatCover();
            return false;
        }

        cover.moveUntil        = now + moveTime;
        m_iContinuousFireTime = 0;
        controlledEnt->ZoomOff();
    } else if (cover.moveUntil && movement.MoveDone()) {
        if ((cover.destination - controlledEnt->origin).lengthSquared() > Square(24.0f)
            || !ProvidesCover(*controlledEnt, cover.threatEye, controlledEnt->origin)) {
            StopCombatCover();
            return false;
        }

        movement.ClearMove();
        cover.moveUntil = 0;
        cover.holdUntil = now + holdTime;
    }

    m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);
    m_iAttackTime = now + 1000;
    rotation.AimAt(cover.threatEye);
    return true;
}
