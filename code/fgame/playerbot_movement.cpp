/*
===========================================================================
Copyright (C) 2024 the OpenMoHAA team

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
// playerbot_movement.cpp: Manages bot movements

#include "playerbot.h"
#include "debuglines.h"
#include "misc.h"
#include "navigation_recast_load.h"

#include <cmath>

static int maxFallHeight = 400;

static constexpr int   LADDER_STALL_TIME        = 2000;
static constexpr int   LADDER_RETRY_DELAY       = 3000;
static constexpr float LADDER_PROGRESS_DISTANCE = 8.0f;

static constexpr int   RECOVERY_SAMPLE_INTERVAL = 1000;
static constexpr int   RECOVERY_STEP_TIME       = 750;
static constexpr int   RECOVERY_WIDE_STEP_TIME  = 1250;
static constexpr int   RECOVERY_RETRY_DELAY     = 3000;
static constexpr int   RECOVERY_MAX_ATTEMPTS    = 3;
static constexpr float RECOVERY_STEP_DISTANCE   = 48.0f;

BotMovement::BotMovement()
{
    controlledEntity = NULL;

    m_pPath         = NULL;
    m_iLastMoveTime = 0;

    m_bPathing       = false;
    m_iTempAwayState = 0;
    m_fAttractTime   = 0;

    m_iCheckPathTime = 0;
    m_iTempAwayTime  = 0;
    m_iNumBlocks     = 0;

    m_bAvoidCollision     = false;
    m_iCollisionCheckTime = 0;
}

BotMovement::~BotMovement()
{
    delete m_pPath;
}

void BotMovement::SetControlledEntity(Player *newEntity)
{
    controlledEntity = newEntity;
    m_bAutoCrouched  = false;
    m_pLadder        = nullptr;
    m_pFailedLadder  = nullptr;
    ResetRecovery();
}

void BotMovement::ResetRecovery()
{
    m_recovery = {};
}

void BotMovement::MoveThink(usercmd_t& botcmd, BotRotation& rotation)
{
    Vector vWishDir;
    Vector vDelta;

    const bool wasCrouchPressed = botcmd.upmove < 0;
    botcmd.forwardmove = 0;
    botcmd.rightmove   = 0;
    if (wasCrouchPressed) {
        botcmd.upmove = 0;
    }

    CheckAttractiveNodes();

    if (auto *ladder = static_cast<FuncLadder *>(controlledEntity->GetLadder())) {
        MoveOnLadder(ladder, botcmd, rotation);
        return;
    }

    if (m_pLadder) {
        botcmd.upmove = 0;
        if (m_ladderMove != LadderMove::Climbing) {
            m_pFailedLadder    = m_pLadder;
            m_iLadderRetryTime = level.inttime + LADDER_RETRY_DELAY;
            m_iCheckPathTime   = level.inttime;
            m_iTempAwayState   = 0;
            ClearMove();
        }
        m_pLadder = nullptr;
    }

    if (!IsMoving() || !m_pPath) {
        CheckCrouch(botcmd, wasCrouchPressed);
        return;
    }

    if (m_pPath->GetNodeCount()) {
        m_vTargetPos = m_pPath->GetDestination();
    }

    if (m_pPath->IsQuerying()) {
        m_iLastMoveTime = level.inttime;
    }

    if (level.inttime >= m_iLastMoveTime + 5000 && m_vCurrentOrigin != controlledEntity->origin) {
        m_vCurrentOrigin = controlledEntity->origin;

        if (m_pPath->GetNodeCount()) {
            // recalculate paths because of a new origin

            PathSearchParameter parameters;
            parameters.entity     = controlledEntity;
            parameters.fallHeight = maxFallHeight;
            m_pPath->FindPath(controlledEntity->origin, m_pPath->GetDestination(), parameters);
        }

        m_iLastMoveTime = level.inttime;
    }

    if (m_iTempAwayState == 2 && level.inttime >= m_iTempAwayTime + 750) {
        m_iTempAwayState = 0;

        PathSearchParameter parameters;
        parameters.entity     = controlledEntity;
        parameters.fallHeight = maxFallHeight;
        m_pPath->FindPath(controlledEntity->origin, m_vTargetPos, parameters);

        m_iLastMoveTime  = level.inttime;
        m_iCheckPathTime = level.inttime;
    }

    static const cvar_t *botRecovery = gi.Cvar_Get("g_bot_recovery", "0", 0);
    const bool recoverStalls =
        botRecovery->integer && m_iTempAwayState != 2 && m_pPath->GetNodeCount() && !m_pPath->IsQuerying();
    if (recoverStalls) {
        m_iTempAwayState = 0;
    } else if (!botRecovery->integer
               && (m_recovery.lastThink >= 0 || m_recovery.attempts || m_recovery.cycles || m_recovery.retryAt)) {
        ResetRecovery();
    }

    vDelta = m_pPath->GetCurrentDelta();
    vDelta = FixDeltaFromCollision(vDelta);

    if (m_pPath->GetNodeCount()) {
        m_pPath->UpdatePos(controlledEntity->origin);

        m_vCurrentGoal = controlledEntity->origin;
        VectorAdd2D(m_vCurrentGoal, vDelta, m_vCurrentGoal);

        if (MoveDone()) {
            // Clear the path
            m_pPath->Clear();
        }
    }

    if (ai_debugpath->integer) {
        G_DebugLine(controlledEntity->centroid, m_vCurrentGoal + Vector(0, 0, 36), 1, 1, 0, 1);
    }

    // Check if we're blocked
    RecoveryMove recoveryMove = RecoveryMove::FollowPath;
    if (recoverStalls) {
        if (!m_pPath->GetNodeCount()) {
            ClearMove();
            recoveryMove = RecoveryMove::Wait;
        } else {
            recoveryMove = UpdateStallRecovery(vDelta);
        }

        if (recoveryMove == RecoveryMove::Wait) {
            // Stopping a path must still let the bot stand when the ceiling clears.
            botcmd.upmove = 0;
            CheckCrouch(botcmd, wasCrouchPressed);
            return;
        }
    } else if (level.inttime >= m_iCheckPathTime + 1000 && m_iTempAwayState != 2) {
        bool blocked = false;

        m_iCheckPathTime = level.inttime;

        if (m_iNumBlocks >= 5) {
            // Give up
            ClearMove();
        }

        if (!m_pPath->IsQuerying()) {
            if (controlledEntity->GetMoveResult() >= MOVERESULT_BLOCKED
                || controlledEntity->velocity.lengthSquared() <= Square(8)) {
                blocked = true;
            } else if ((controlledEntity->origin - m_vLastCheckPos[0]).lengthSquared() <= Square(64)
                       && (controlledEntity->origin - m_vLastCheckPos[1]).lengthSquared() <= Square(64)) {
                blocked = true;
            }
        }

        if (!blocked) {
            m_iTempAwayState = 0;
            m_iNumBlocks     = 0;

            if (!m_pPath->GetNodeCount()) {
                m_vTargetPos   = controlledEntity->origin + Vector(G_CRandom(512), G_CRandom(512), G_CRandom(512));
                m_vCurrentGoal = m_vTargetPos;
            }
        } else if (m_iTempAwayState == 0) {
            m_iLastBlockTime = level.inttime;
            m_iTempAwayState = 1;
        }

        if (m_iTempAwayState && level.inttime >= m_iLastBlockTime + 1000) {
            Vector delta;
            Vector dir;

            m_iTempAwayState = 2;
            m_iTempAwayTime  = level.inttime;
            m_iNumBlocks++;

            // Try to backward a little
            if (m_pPath->GetNodeCount()) {
                delta = m_pPath->GetCurrentDelta();
            } else {
                delta = m_vTargetPos - controlledEntity->origin;
            }

            m_pPath->Clear();

            if (m_iNumBlocks < 2) {
                dir   = -delta;
                dir.z = 0;
                dir.normalize();

                if (dir.x < -0.5 || dir.x > 0.5) {
                    dir.x *= 4;
                    dir.y /= 4;
                } else if (dir.y < -0.5 || dir.y > 0.5) {
                    dir.x /= 4;
                    dir.y *= 4;
                } else {
                    dir.x = G_CRandom(2);
                    dir.y = G_CRandom(2);
                }

                m_vCurrentGoal = controlledEntity->origin + delta + dir * 128;
            } else {
                m_vCurrentGoal = controlledEntity->origin + Vector(G_CRandom(512), G_CRandom(512), G_CRandom(512));
            }
        }

        m_vLastCheckPos[1] = m_vLastCheckPos[0];
        m_vLastCheckPos[0] = controlledEntity->origin;
    }

    if (ai_debugpath->integer) {
        int i;
        int nodecount = m_pPath->GetNodeCount();

        for (i = 0; i < nodecount - 1; i++) {
            PathNav      node1  = m_pPath->GetNode(i);
            PathNav      node2  = m_pPath->GetNode(i + 1);
            const Vector vStart = node1.origin + Vector(0, 0, 32);
            const Vector vEnd   = node2.origin + Vector(0, 0, 32);

            G_DebugLine(vStart, vEnd, 1, 0, 0, 1);
        }
    }

    if (m_pPath->GetNodeCount() || m_iTempAwayState != 0) {
        if ((m_vTargetPos - controlledEntity->origin).lengthSquared() <= Square(16)) {
            ClearMove();
        }
    } else {
        //if ((m_vTargetPos - controlledEntity->origin).lengthXYSquared() <= Square(16)) {
        ClearMove();
        //}
    }

    // Rotate the dir
    if (m_pPath->GetNodeCount()) {
        m_vCurrentDir = CalculateDir(vDelta);
    } else {
        m_vCurrentDir = CalculateDir(m_vCurrentGoal - controlledEntity->origin);
    }

    vWishDir = CalculateRelativeWishDirection(m_vCurrentDir);

    // Forward to the specified direction
    const bool wideRecoveryStep =
        recoveryMove == RecoveryMove::Step
        && Vector::DistanceSquared(m_recovery.stepTarget, m_recovery.lastOrigin) > Square(64.0f);
    const int moveScale = recoveryMove == RecoveryMove::Step ? (wideRecoveryStep ? 127 : 64) : 127;
    float     x         = vWishDir.x * moveScale;
    float     y         = -vWishDir.y * moveScale;

    botcmd.forwardmove = (signed char)Q_clamp(x, -127, 127);
    botcmd.rightmove   = (signed char)Q_clamp(y, -127, 127);
    botcmd.upmove      = 0;

    if (CheckCrouch(botcmd, wasCrouchPressed)) {
        m_bJump = false;
        return;
    }
    if (recoveryMove == RecoveryMove::Step) {
        return;
    }

    CheckJump(botcmd);

    if (!m_bJump) {
        CheckJumpOverEdge(botcmd);
    }
}

BotMovement::RecoveryMove BotMovement::UpdateStallRecovery(Vector& delta)
{
    const int     now    = level.inttime;
    const Vector& origin = controlledEntity->origin;
    const auto&   ps     = controlledEntity->client->ps;

    if (Vector::DistanceSquared(m_recovery.destination, m_vTargetPos) > Square(32)) {
        ResetRecovery();
        m_recovery.destination = m_vTargetPos;
    }

    if (level.playerfrozen || ps.pm_type != PM_NORMAL || (ps.pm_flags & (PMF_FROZEN | PMF_NO_MOVE | PMF_TURRET))) {
        m_recovery.lastThink = -1;
        m_recovery.stepUntil = 0;
        return RecoveryMove::FollowPath;
    }

    if (m_recovery.retryAt) {
        if (now < m_recovery.retryAt) {
            ClearMove();
            return RecoveryMove::Wait;
        }
        m_recovery.retryAt  = 0;
        m_recovery.attempts = 0;
    }

    // Restart progress sampling after pauses or ladder traversal.
    if (m_recovery.lastThink < 0 || now - m_recovery.lastThink > 250) {
        m_recovery.lastOrigin     = origin;
        m_recovery.previousOrigin = origin;
        m_recovery.nextSample     = now + RECOVERY_SAMPLE_INTERVAL;
        m_recovery.stalledSamples = 0;
        m_recovery.stepUntil      = 0;
    }
    m_recovery.lastThink = now;

    if (!controlledEntity->groundentity && !ps.walking) {
        return RecoveryMove::FollowPath;
    }

    if (!m_recovery.stepUntil) {
        if (now < m_recovery.nextSample) {
            return RecoveryMove::FollowPath;
        }

        const Vector travel  = origin - m_recovery.lastOrigin;
        const Vector earlier = m_recovery.lastOrigin - m_recovery.previousOrigin;
        const bool blocked = controlledEntity->GetMoveResult() >= MOVERESULT_BLOCKED
                          || controlledEntity->velocity.lengthXYSquared() <= Square(8);
        const bool backtracking =
            DotProduct(travel, earlier) < 0 && Vector::DistanceSquared(origin, m_recovery.previousOrigin) <= Square(32);
        const bool stalled = backtracking || travel.lengthSquared() <= Square(blocked ? 32 : 16);

        // Restore the attempt budget after sustained travel beyond the blocked area.
        if (!stalled && (m_recovery.attempts || m_recovery.cycles)
            && Vector::DistanceSquared(origin, m_recovery.firstAttemptOrigin) > Square(96)
            && Vector::DistanceSquared(m_recovery.lastOrigin, m_recovery.firstAttemptOrigin) > Square(96)) {
            m_recovery.attempts = 0;
            m_recovery.cycles   = 0;
        }

        m_recovery.previousOrigin = m_recovery.lastOrigin;
        m_recovery.lastOrigin     = origin;
        m_recovery.nextSample     = now + RECOVERY_SAMPLE_INTERVAL;
        m_recovery.stalledSamples = stalled ? m_recovery.stalledSamples + 1 : 0;
        if (m_recovery.stalledSamples < 2) {
            return RecoveryMove::FollowPath;
        }

        if (m_recovery.attempts >= RECOVERY_MAX_ATTEMPTS) {
            ++m_recovery.cycles;
            m_recovery.retryAt = now + RECOVERY_RETRY_DELAY;
            ClearMove();
            return RecoveryMove::Wait;
        }

        if (!m_recovery.attempts && !m_recovery.cycles) {
            m_recovery.firstAttemptOrigin = origin;
        }

        Vector forward = CalculateDir(m_pPath->GetCurrentDelta());
        if (forward == vec_zero) {
            forward = CalculateDir(m_vTargetPos - origin);
        }
        const Vector left(-forward.y, forward.x, 0);

        m_recovery.stepTarget = origin;
        int stepTime          = RECOVERY_STEP_TIME;
        if (m_recovery.cycles == 0) {
            const Vector directions[] = {left, -left, -forward};
            for (size_t i = 0; i < ARRAY_LEN(directions); ++i) {
                const Vector& direction = directions[(i + m_recovery.attempts) % ARRAY_LEN(directions)];
                const Vector  target    = origin + direction * RECOVERY_STEP_DISTANCE;
                if (direction != vec_zero && CanTakeRecoveryStep(target)) {
                    m_recovery.stepTarget = target;
                    break;
                }
            }
        } else {
            Vector backLeft  = left - forward;
            Vector backRight = -left - forward;
            backLeft.normalize();
            backRight.normalize();
            const Vector directions[] = {left, -left, backLeft, backRight, -forward};
            const float  distances[]  = {128.0f, 96.0f, RECOVERY_STEP_DISTANCE};
            bool         found        = false;
            for (float distance : distances) {
                for (size_t i = 0; i < ARRAY_LEN(directions); ++i) {
                    const Vector& direction = directions[(i + m_recovery.attempts) % ARRAY_LEN(directions)];
                    const Vector  target    = origin + direction * distance;
                    if (direction != vec_zero && CanTakeRecoveryStep(target)) {
                        m_recovery.stepTarget = target;
                        stepTime              = RECOVERY_WIDE_STEP_TIME;
                        found                 = true;
                        break;
                    }
                }
                if (found) {
                    break;
                }
            }
        }
        ++m_recovery.attempts;
        m_recovery.stepUntil = now + stepTime;
    }

    const Vector stepDelta     = m_recovery.stepTarget - origin;
    const Vector stepDirection = m_recovery.stepTarget - m_recovery.lastOrigin;
    if (now < m_recovery.stepUntil && stepDelta.lengthXYSquared() > Square(12)
        && DotProduct(stepDelta, stepDirection) > 0 && CanTakeRecoveryStep(m_recovery.stepTarget)) {
        delta = stepDelta;
        return RecoveryMove::Step;
    }

    // Replan once from the actual position, even when all candidate steps were blocked.
    m_recovery.stepUntil       = 0;
    m_recovery.lastOrigin      = origin;
    m_recovery.previousOrigin = origin;
    m_recovery.nextSample      = now + RECOVERY_SAMPLE_INTERVAL;
    m_recovery.stalledSamples  = 0;
    m_bAvoidCollision          = false;
    m_iLastMoveTime            = now;

    PathSearchParameter parameters{};
    parameters.entity     = controlledEntity;
    parameters.fallHeight = maxFallHeight;
    m_pPath->FindPath(origin, m_vTargetPos, parameters);
    if (!m_pPath->GetNodeCount() && !m_pPath->IsQuerying()) {
        ++m_recovery.cycles;
        m_recovery.retryAt = now + RECOVERY_RETRY_DELAY;
        ClearMove();
    }
    return RecoveryMove::Wait;
}

bool BotMovement::CanTakeRecoveryStep(const Vector& target) const
{
    const Vector& mins  = controlledEntity->mins;
    const Vector& maxs  = controlledEntity->maxs;
    const Vector  start = controlledEntity->origin + Vector(0, 0, 1);
    const Vector  end(target.x, target.y, start.z);
    const auto    trace = G_Trace(start, mins, maxs, end, controlledEntity, MASK_PLAYERSOLID, true, "Bot recovery");
    if (trace.startsolid || trace.fraction < 1) {
        return false;
    }

    // Check for walkable ground at regular intervals along the sweep as well as at its end.
    const Vector sweep    = end - start;
    const float  distance = sweep.lengthXY();
    const int    samples  = Q_max(2, static_cast<int>(std::ceil(distance / RECOVERY_STEP_DISTANCE)));
    for (int i = 1; i <= samples; ++i) {
        const Vector point  = start + sweep * (static_cast<float>(i) / samples);
        const auto   ground = G_Trace(
            point, mins, maxs, point - Vector(0, 0, STEPSIZE + 1),
            controlledEntity, MASK_PLAYERSOLID, true, "Bot recovery"
        );
        if (ground.startsolid || ground.fraction == 1 || ground.plane.normal[2] < MIN_WALK_NORMAL) {
            return false;
        }
    }
    return true;
}

void BotMovement::MoveOnLadder(FuncLadder *ladder, usercmd_t& botcmd, BotRotation& rotation)
{
    const float height = controlledEntity->origin.z;
    if (m_pLadder.Pointer() != ladder) {
        m_pLadder               = ladder;
        m_ladderMove            = LadderMove::Climbing;
        m_bClimbUp              = height + controlledEntity->maxs.z <= ladder->absmax.z;
        m_fLadderProgressHeight = height;
        m_iLadderProgressTime   = level.inttime;
    }

    m_bJump = false;

    const float gainedHeight = m_bClimbUp ? height - m_fLadderProgressHeight : m_fLadderProgressHeight - height;
    if (g_navigation_legacy->integer && !navigationMap.IsValid()) {
        // Legacy paths have no ladder traversal.
        m_ladderMove = LadderMove::Jumping;
    } else if (gainedHeight >= LADDER_PROGRESS_DISTANCE) {
        m_fLadderProgressHeight = height;
        m_iLadderProgressTime   = level.inttime;
    } else if (level.inttime - m_iLadderProgressTime >= LADDER_STALL_TIME) {
        if (m_ladderMove == LadderMove::Climbing) {
            // A blocked exit or rung can often be left by climbing back the way we came.
            m_ladderMove            = LadderMove::Backtracking;
            m_bClimbUp              = !m_bClimbUp;
            m_fLadderProgressHeight = height;
            m_iLadderProgressTime   = level.inttime;
        } else {
            m_ladderMove = LadderMove::Jumping;
        }
    }

    // The ladder states read forward/backward input and view pitch to choose the climb animation.
    // Keep that input steady even if the ground path changes while we are on the ladder.
    Vector aim = ladder->getFacingAngles();
    aim.x      = m_bClimbUp ? -60.0f : 60.0f;
    rotation.SetTargetAngles(aim);

    if (m_ladderMove == LadderMove::Jumping) {
        // Use the ordinary ladder jump-off state and its collision-tested movement.
        botcmd.upmove = botcmd.upmove ? 0 : 127;
        return;
    }

    botcmd.forwardmove = 127;
    botcmd.upmove      = 0;

    if (m_ladderMove == LadderMove::Climbing && m_pPath && m_pPath->GetNodeCount()) {
        m_pPath->UpdatePos(controlledEntity->origin);
    }
}

bool BotMovement::ShouldAvoidLadder(const Entity *ladder) const
{
    return static_cast<Entity *>(m_pFailedLadder) == ladder && level.inttime < m_iLadderRetryTime;
}

Entity *BotMovement::GetLadderClimbBlocker() const
{
    if (m_ladderMove != LadderMove::Climbing || !m_bClimbUp) {
        return nullptr;
    }

    Vector forward;
    controlledEntity->angles.AngleVectorsLeft(&forward);
    const Vector origin = controlledEntity->origin;
    const Vector mins   = controlledEntity->mins;
    const Vector maxs   = controlledEntity->maxs;
    const Vector head   = origin - forward * 12.06f + Vector(0, 0, maxs.z - 8.0f);

    // Match the clearance checks in Player::CondCanClimbUpLadder and CondCanGetOffLadderTop.
    constexpr char reason[] = "BotMovement::GetLadderClimbBlocker";
    trace_t trace = G_Trace(head, vec_zero, vec_zero, head + forward * 40, controlledEntity, MASK_LADDER, true, reason);
    if (trace.ent && trace.ent->entity == m_pLadder) {
        trace = G_Trace(origin, mins, maxs, origin + Vector(0, 0, 16), controlledEntity, MASK_BEAM, true, reason);
    } else if (trace.fraction == 1.0f) {
        const Vector top = origin + Vector(0, 0, 98);
        trace = G_Trace(origin, mins, maxs, top, controlledEntity, MASK_BEAM, true, reason);
        if (trace.fraction == 1.0f) {
            trace = G_Trace(top, mins, maxs, top + forward * 16, controlledEntity, MASK_BEAM, true, reason);
        }
    }

    return trace.fraction < 1.0f && trace.ent ? trace.ent->entity : nullptr;
}

Vector BotMovement::CalculateDir(const Vector& delta) const
{
    Vector dir;

    dir    = delta;
    dir[2] = 0;
    VectorNormalize2D(dir);

    return dir;
}

Vector BotMovement::CalculateRelativeWishDirection(const Vector& dir) const
{
    Vector angles;
    Vector wishdir;

    angles = dir.toAngles() - controlledEntity->angles;
    angles.AngleVectorsLeft(&wishdir);

    return wishdir;
}

void BotMovement::CheckAttractiveNodes()
{
    for (int i = m_attractList.NumObjects(); i > 0; i--) {
        nodeAttract_t *a = m_attractList.ObjectAt(i);

        if (a->m_pNode == NULL || !a->m_pNode->CheckTeam(controlledEntity) || level.time > a->m_fRespawnTime) {
            delete a;
            m_attractList.RemoveObjectAt(i);
        }
    }
}

void BotMovement::CheckEndPos(Entity *entity)
{
    Vector  start;
    Vector  end;
    trace_t trace;

    if (!m_pPath->GetNodeCount()) {
        return;
    }

    start = m_pPath->GetDestination();
    end   = m_vTargetPos;

    trace =
        G_Trace(start, entity->mins, entity->maxs, end, entity, MASK_TARGETPATH, true, "BotController::CheckEndPos");

    if (trace.fraction < 0.95f) {
        m_vTargetPos = trace.endpos;
    }
}

bool BotMovement::CheckCrouch(usercmd_t& botcmd, bool wasCrouchPressed)
{
    static cvar_t *enabled = gi.Cvar_Get("g_bot_crouch", "0", 0);
    if ((!enabled->integer && !m_bAutoCrouched) || botcmd.upmove > 0) {
        return false;
    }

    const playerState_t& ps = controlledEntity->client->ps;
    const bool crouched = controlledEntity->maxs.z == CROUCH_MAXS_Z || controlledEntity->maxs.z == CROUCH_RUN_MAXS_Z;
    if (!crouched) {
        m_bAutoCrouched = false;
    }
    if (ps.pm_type != PM_NORMAL || (ps.pm_flags & (PMF_NO_MOVE | PMF_FROZEN))
        || (!controlledEntity->groundentity && !ps.walking)) {
        return false;
    }

    const Vector start = controlledEntity->origin;
    const Vector mins(MINS_X, MINS_Y, MINS_Z);
    const auto hullBlocked = [&](float height, const Vector& end) {
        const Vector  maxs(MAXS_X, MAXS_Y, height);
        const trace_t trace =
            G_Trace(start, mins, maxs, end, controlledEntity, MASK_PLAYERSOLID, true, "BotMovement::CheckCrouch");
        return trace.startsolid || trace.allsolid || trace.fraction < 1.0f;
    };

    // A bot can stop or face away while its standing hull still intersects the ceiling.
    if (crouched && hullBlocked(MAXS_Z, start)) {
        return true;
    }
    if (botcmd.buttons & BUTTON_USE) {
        return false;
    }

    bool needsCrouch = false;
    if (enabled->integer && (botcmd.forwardmove || botcmd.rightmove)) {
        const Vector yaw(0, controlledEntity->GetViewAngles().y, 0);
        Vector       forward, right;
        yaw.AngleVectors(&forward, &right);
        Vector direction = forward * botcmd.forwardmove + right * botcmd.rightmove;
        direction.normalize();

        constexpr float lookAhead = 48.0f;
        const Vector    end       = start + direction * lookAhead;
        needsCrouch               = hullBlocked(MAXS_Z, end) && !hullBlocked(CROUCH_MAXS_Z, end);
    }

    // The stock player states toggle crouch on a new press.
    const bool changeStance = needsCrouch != crouched && (needsCrouch || m_bAutoCrouched);
    if (changeStance && !wasCrouchPressed) {
        botcmd.upmove   = -127;
        m_bAutoCrouched = true;
    }
    return needsCrouch || changeStance;
}

void BotMovement::CheckJump(usercmd_t& botcmd)
{
    Vector  start;
    Vector  end;
    Vector  dir;
    Vector  delta;
    trace_t trace;

    if (!controlledEntity->groundentity && !controlledEntity->client->ps.walking) {
        // Falling
        m_bJump = false;
        return;
    }

    dir = m_vCurrentDir;

    start = controlledEntity->origin + Vector(0, 0, STEPSIZE);
    end =
        controlledEntity->origin + Vector(0, 0, STEPSIZE) + dir * (controlledEntity->maxs.y - controlledEntity->mins.y);

    if (ai_debugpath->integer) {
        G_DebugLine(start, end, 1, 0, 1, 1);
    }

    // Check if the bot needs to jump
    trace = G_Trace(
        start,
        controlledEntity->mins,
        controlledEntity->maxs,
        end,
        controlledEntity,
        MASK_PLAYERSOLID,
        false,
        "BotController::CheckJump"
    );

    // No need to jump
    if (!trace.startsolid && trace.fraction > 0.5f) {
        m_bJump = false;
        return;
    }

    start = controlledEntity->origin;
    end   = controlledEntity->origin;
    end.z += STEPSIZE * 3;
    end.z += STEPSIZE / 1.5;

    if (ai_debugpath->integer) {
        G_DebugLine(start, end, 1, 0, 1, 1);
    }

    // Check if the bot can jump up
    trace = G_Trace(
        start,
        controlledEntity->mins,
        controlledEntity->maxs,
        end,
        controlledEntity,
        MASK_PLAYERSOLID,
        true,
        "BotController::CheckJump"
    );

    start = trace.endpos;
    end   = trace.endpos + dir * (controlledEntity->maxs.y - controlledEntity->mins.y);

    if (ai_debugpath->integer) {
        G_DebugLine(start, end, 1, 0, 1, 1);
    }

    Vector bounds[2];
    bounds[0] = Vector(controlledEntity->mins[0], controlledEntity->mins[1], 0);
    bounds[1] = Vector(
        controlledEntity->maxs[0],
        controlledEntity->maxs[1],
        (controlledEntity->maxs[0] + controlledEntity->maxs[1]) * 0.5
    );

    // Check if the bot can jump at the location
    trace = G_Trace(
        start, bounds[0], bounds[1], end, controlledEntity, MASK_PLAYERSOLID, false, "BotController::CheckJump"
    );

    if (trace.plane.normal[2] <= MIN_WALK_NORMAL && trace.fraction < 1) {
        m_bJump = false;
        return;
    }

    if (!m_bJump) {
        m_bJump          = true;
        m_iJumpCheckTime = level.inttime;
        m_vJumpLocation  = controlledEntity->origin;
    } else if (level.inttime > m_iJumpCheckTime + 100) {
        m_bJump = false;

        delta = m_vJumpLocation - controlledEntity->origin;
        if (delta.lengthSquared() < Square(32)) {
            botcmd.upmove = 127;
        }
    }
}

void BotMovement::CheckJumpOverEdge(usercmd_t& botcmd)
{
    Vector  start;
    Vector  end;
    Vector  dir;
    trace_t trace;

    if (!controlledEntity->groundentity && !controlledEntity->client->ps.walking) {
        // Falling
        return;
    }

    dir = m_vCurrentDir;

    start = controlledEntity->origin + Vector(0, 0, STEPSIZE);
    end =
        controlledEntity->origin + Vector(0, 0, STEPSIZE) + dir * (controlledEntity->maxs.y - controlledEntity->mins.y);

    if (ai_debugpath->integer) {
        G_DebugLine(start, end, 1, 0, 1, 1);
    }

    // Check if the bot needs to jump
    trace = G_Trace(
        start,
        controlledEntity->mins,
        controlledEntity->maxs,
        end,
        controlledEntity,
        MASK_PLAYERSOLID,
        false,
        "BotController::CheckJumpOverEdge"
    );

    if (trace.fraction < 1) {
        // Blocked
        return;
    }

    //
    // Check if falling
    //

    start = trace.endpos;
    end   = start - Vector(0, 0, STEPSIZE * 2);

    trace = G_Trace(
        start,
        controlledEntity->mins,
        controlledEntity->maxs,
        end,
        controlledEntity,
        MASK_PLAYERSOLID,
        false,
        "BotController::CheckJumpOverEdge"
    );

    if (trace.fraction != 1.0) {
        // Blocked
        return;
    }

    //
    // Check if there is an edge at the end
    //

    end = start + dir * controlledEntity->GetRunSpeed() / 2.0;
    end -= Vector(0, 0, STEPSIZE * 2);

    trace = G_Trace(
        start,
        controlledEntity->mins,
        controlledEntity->maxs,
        end,
        controlledEntity,
        MASK_PLAYERSOLID,
        false,
        "BotController::CheckJumpOverEdge"
    );

    if (trace.fraction == 1) {
        return;
    }

    if (!botcmd.upmove) {
        botcmd.upmove = 127;
    } else {
        botcmd.upmove = 0;
    }
}

/*
====================
AvoidPath

Avoid the specified position within the radius and start from a direction
====================
*/
void BotMovement::AvoidPath(
    Vector vAvoid, float fAvoidRadius, Vector vPreferredDir, float *vLeashHome, float fLeashRadius
)
{
    Vector vDir;

    if (vPreferredDir == vec_zero) {
        vDir = controlledEntity->origin - vAvoid;
        VectorNormalizeFast(vDir);
    } else {
        vDir = vPreferredDir;
    }

    PathSearchParameter parameters;
    parameters.entity     = controlledEntity;
    parameters.fallHeight = maxFallHeight;
    parameters.leashDist  = fLeashRadius;
    if (vLeashHome) {
        parameters.leashHome = vLeashHome;
    }

    if (!m_pPath) {
        m_pPath = IPather::CreatePather();
    }

    m_pPath->FindPathAway(controlledEntity->origin, vAvoid, vDir, fAvoidRadius, parameters);

    NewMove();

    if (!m_pPath->GetNodeCount()) {
        // Random movements
        m_vTargetPos = controlledEntity->origin + Vector(G_Random(256) - 128, G_Random(256) - 128, G_Random(256) - 128);
        m_vCurrentGoal = m_vTargetPos;
        return;
    }

    m_iLastMoveTime = level.inttime;
    m_vTargetPos    = m_pPath->GetDestination();
}

/*
====================
MoveNear

Move near the specified position within the radius
====================
*/
void BotMovement::MoveNear(Vector vNear, float fRadius, float *vLeashHome, float fLeashRadius)
{
    PathSearchParameter parameters;
    parameters.entity     = controlledEntity;
    parameters.fallHeight = maxFallHeight;
    parameters.leashDist  = fLeashRadius;
    if (vLeashHome) {
        parameters.leashHome = vLeashHome;
    }

    if (!m_pPath) {
        m_pPath = IPather::CreatePather();
    }

    m_pPath->FindPathNear(controlledEntity->origin, vNear, fRadius, parameters);
    NewMove();

    if (!m_pPath->GetNodeCount()) {
        m_bPathing = false;
        return;
    }

    m_iLastMoveTime = level.inttime;
    m_vTargetPos    = m_pPath->GetDestination();
}

/*
====================
MoveTo

Move to the specified position
====================
*/
void BotMovement::MoveTo(Vector vPos, float *vLeashHome, float fLeashRadius)
{
    m_vTargetPos = vPos;

    PathSearchParameter parameters;
    parameters.entity     = controlledEntity;
    parameters.fallHeight = maxFallHeight;
    parameters.leashDist  = fLeashRadius;
    if (vLeashHome) {
        parameters.leashHome = vLeashHome;
    }

    if (!m_pPath) {
        m_pPath = IPather::CreatePather();
    }

    m_pPath->FindPath(controlledEntity->origin, vPos, parameters);

    NewMove();

    if (!m_pPath->GetNodeCount()) {
        m_bPathing = false;
        return;
    }

    m_iLastMoveTime = level.inttime;
    CheckEndPos(controlledEntity);
}

/*
====================
MoveToBestAttractivePoint

Move to the nearest attractive point with a minimum priority
Returns true if no attractive point was found
====================
*/
bool BotMovement::MoveToBestAttractivePoint(int iMinPriority)
{
    Container<AttractiveNode *> list;
    AttractiveNode             *bestNode;
    float                       bestDistanceSquared;
    int                         bestPriority;

    if (m_pPrimaryAttract) {
        MoveTo(m_pPrimaryAttract->origin);

        if (!IsMoving()) {
            m_pPrimaryAttract = NULL;
        } else {
            if (MoveDone()) {
                if (!m_fAttractTime) {
                    m_fAttractTime = level.time + m_pPrimaryAttract->m_fMaxStayTime;
                }
                if (level.time > m_fAttractTime) {
                    nodeAttract_t *a  = new nodeAttract_t;
                    a->m_fRespawnTime = level.time + m_pPrimaryAttract->m_fRespawnTime;
                    a->m_pNode        = m_pPrimaryAttract;

                    m_pPrimaryAttract = NULL;
                }
            }

            return true;
        }
    }

    if (!attractiveNodes.NumObjects()) {
        return false;
    }

    bestNode            = NULL;
    bestDistanceSquared = 99999999.0f;
    bestPriority        = iMinPriority;

    for (int i = attractiveNodes.NumObjects(); i > 0; i--) {
        AttractiveNode *node = attractiveNodes.ObjectAt(i);
        float           distSquared;
        bool            m_bRespawning = false;

        for (int j = m_attractList.NumObjects(); j > 0; j--) {
            AttractiveNode *node2 = m_attractList.ObjectAt(j)->m_pNode;

            if (node2 == node) {
                m_bRespawning = true;
                break;
            }
        }

        if (m_bRespawning) {
            continue;
        }

        if (node->m_iPriority < bestPriority) {
            continue;
        }

        if (!node->CheckTeam(controlledEntity)) {
            continue;
        }

        distSquared = VectorLengthSquared(controlledEntity->origin - node->origin);

        if (node->m_fMaxDistanceSquared >= 0 && distSquared > node->m_fMaxDistanceSquared) {
            continue;
        }

        if (!CanMoveTo(node->origin)) {
            continue;
        }

        if (distSquared < bestDistanceSquared) {
            bestDistanceSquared = distSquared;
            bestNode            = node;
            bestPriority        = node->m_iPriority;
        }
    }

    if (bestNode) {
        m_pPrimaryAttract = bestNode;
        m_fAttractTime    = 0;
        MoveTo(bestNode->origin);
        return true;
    } else {
        // No attractive point found
        return false;
    }
}

/*
====================
NewMove

Called when there is a new move
====================
*/
void BotMovement::NewMove()
{
    m_bPathing         = true;
    m_vLastCheckPos[0] = controlledEntity->origin;
    m_vLastCheckPos[1] = controlledEntity->origin;
}

void BotMovement::CalculateBestFrontAvoidance(
    const Vector& targetOrg, float maxDist, const Vector& forward, const Vector& right, float& bestFrac, Vector& bestPos
)
{
    Vector  mins, maxs;
    bool    wasOnGround = true;
    Vector  start, step;
    Vector  entityStepOrg;
    trace_t trace;
    int     i;

    bestFrac = 0;
    bestPos  = vec_zero;

    mins = controlledEntity->mins;
    maxs = controlledEntity->maxs;
    maxs.z -= STEPSIZE;
    entityStepOrg = controlledEntity->origin + Vector(0, 0, STEPSIZE);

    for (i = 1; i < 5; i++) {
        start = entityStepOrg - forward + right * (32 * i);
        if (i == 1) {
            step = start;
        }

        //
        // Trace to the right
        //
        trace = G_Trace(entityStepOrg, mins, maxs, start, controlledEntity, MASK_PLAYERSOLID, qtrue, "GetCurrentDelta");

        if (trace.startsolid || trace.fraction <= 0) {
            break;
        }

        start   = trace.endpos;
        start.z = step.z;

        // Make sure the bot can jump after falling
        trace = G_Trace(
            start,
            mins,
            maxs,
            start - Vector(0, 0, STEPSIZE + STEPSIZE * 3),
            controlledEntity,
            MASK_PLAYERSOLID,
            qtrue,
            "GetCurrentDelta"
        );
        if (trace.fraction == 1) {
            if (!wasOnGround) {
                break;
            }

            wasOnGround = false;
            continue;
        }

        wasOnGround = true;
        step        = trace.endpos;

        //
        // Trace from the right to the node
        //
        trace = G_Trace(start, mins, maxs, targetOrg, controlledEntity, MASK_PLAYERSOLID, qtrue, "GetCurrentDelta");
        if (trace.fraction == 0) {
            trace = G_Trace(
                start,
                mins,
                maxs,
                start + forward * Q_min(maxDist, 64),
                controlledEntity,
                MASK_PLAYERSOLID,
                qtrue,
                "GetCurrentDelta"
            );
            trace = G_Trace(
                trace.endpos, mins, maxs, targetOrg, controlledEntity, MASK_PLAYERSOLID, qtrue, "GetCurrentDelta"
            );
        }

        if (trace.fraction > bestFrac) {
            bestFrac = trace.fraction;
            bestPos  = start;
        }
        if (trace.fraction >= 0.999) {
            break;
        }
    }
}

Vector BotMovement::FixDeltaFromCollision(const Vector& delta)
{
    trace_t trace;
    Vector  stepOrg;
    Vector  mins;
    Vector  maxs;
    Vector  newDelta;
    Vector  angles;
    Vector  forward, right, up;
    Vector  target;
    Vector  targetStepOrg;
    Vector  dest;
    Vector  front;
    float   dist;
    float   maxDist;

    if (level.inttime < m_iCollisionCheckTime + 250 || m_bJump) {
        if (m_bAvoidCollision) {
            newDelta = m_vTempCollisionAvoidance - controlledEntity->origin;
            if (newDelta.lengthSquared() > Square(16)) {
                // Not reached
                return newDelta;
            }

            // Path has been reached so clear the collision
            m_bAvoidCollision = false;
        }

        return delta;
    }

    m_iCollisionCheckTime = level.inttime;
    m_bAvoidCollision     = false;

    dest     = controlledEntity->origin + delta;
    newDelta = delta;
    dist     = VectorNormalize2(newDelta, forward);
    VectorToAngles(forward, angles);
    AngleVectors(angles, forward, right, up);

    mins = controlledEntity->mins;
    maxs = controlledEntity->maxs;
    maxs.z -= STEPSIZE;

    maxDist = Q_min(dist, 32);

    stepOrg       = controlledEntity->origin + Vector(0, 0, STEPSIZE);
    target        = controlledEntity->origin + forward * maxDist;
    targetStepOrg = target + Vector(0, 0, STEPSIZE);

    trace = G_Trace(stepOrg, mins, maxs, targetStepOrg, controlledEntity, MASK_PLAYERSOLID, qtrue, "GetCurrentDelta");
    if (trace.fraction < 1.0) {
        //
        // Try to use a flat plane instead
        //

        trace_t tmpTrace;
        Vector  forwardXY, rightXY, upXY;
        Vector  targetXY, targetStepOrgXY;

        angles.x = 0;
        AngleVectors(angles, forwardXY, rightXY, upXY);
        targetXY        = controlledEntity->origin + forwardXY * maxDist + Vector(0, 0, STEPSIZE);
        targetStepOrgXY = targetXY + Vector(0, 0, STEPSIZE);

        tmpTrace =
            G_Trace(stepOrg, mins, maxs, targetStepOrgXY, controlledEntity, MASK_PLAYERSOLID, qtrue, "GetCurrentDelta");

        if (tmpTrace.fraction > trace.fraction) {
            trace   = tmpTrace;
            forward = forwardXY;
            right   = rightXY;
            up      = upXY;
            target  = targetXY;
        }
    }

    if (trace.fraction < 1.0) {
        Vector start, step;
        float  bestLeftFrac = 0, bestRightFrac = 0;
        Vector bestLeftPos, bestRightPos;

        // 0 = parallel
        // -1 = perpendicular
        // If it's near parallel use the trace normal
        if (DotProduct(trace.plane.normal, forward) < -0.75) {
            VectorCopy(trace.plane.normal, forward);
            VectorNegate(forward, forward);
            VectorToAngles(forward, angles);
            AngleVectors(angles, forward, right, up);
        }

        //
        // Try to resolve following situation (schema from top):
        //
        // ┌───┐
        // ↑   │
        // p▌  t   ← Must be able to avoid the obstacle in front and move left or right, to target
        // ↓   ↑
        // └─→─┘
        //
        CalculateBestFrontAvoidance(target, 64, forward, right, bestRightFrac, bestRightPos);

        if (bestRightFrac != 1) {
            CalculateBestFrontAvoidance(target, 64, forward, -right, bestLeftFrac, bestLeftPos);
        }

        if (bestLeftFrac != 0 || bestRightFrac != 0) {
            m_bAvoidCollision = true;

            //
            // By default use the one with higher fraction
            //
            if (bestLeftFrac > bestRightFrac) {
                m_vTempCollisionAvoidance = bestLeftPos + forward * 64;
            } else if (bestLeftFrac < bestRightFrac) {
                m_vTempCollisionAvoidance = bestRightPos + forward * 64;
            } else {
                // Randomly choose direction if both are the same
                if (Vector::DistanceSquared(bestLeftPos, dest) > Vector::DistanceSquared(bestRightPos, dest)) {
                    m_vTempCollisionAvoidance = bestRightPos + forward * 64;
                } else {
                    m_vTempCollisionAvoidance = bestLeftPos + forward * 64;
                }
            }

            //
            // If falling, make sure to use the one that won't fall
            //
#if 0
            if (leftFallTrace.fraction != rightFallTrace.fraction
                && (leftFallTrace.fraction != 1 || rightFallTrace.fraction != 1)) {
                if (leftFallTrace.fraction == 1 && bestRightFrac) {
                    m_vTempCollisionAvoidance = bestRightPos + forward * 64;
                } else if (rightFallTrace.fraction == 1 && bestLeftFrac) {
                    m_vTempCollisionAvoidance = bestLeftPos + forward * 64;
                }
            }
#endif

            return m_vTempCollisionAvoidance - controlledEntity->origin;
        }
    }

    return delta;
}

/*
====================
CanMoveTo

Returns true if the bot has done moving
====================
*/
bool BotMovement::CanMoveTo(Vector vPos)
{
    PathSearchParameter parameters;
    parameters.fallHeight = maxFallHeight;
    parameters.entity     = controlledEntity;
    return m_pPath->TestPath(controlledEntity->origin, vPos, parameters);
}

/*
====================
MoveDone

Returns true if the bot has done moving
====================
*/
bool BotMovement::MoveDone()
{
    if (!m_bPathing) {
        return true;
    }

    if (m_iTempAwayState != 0) {
        return false;
    }

    if (!m_pPath->GetNodeCount()) {
        return true;
    }

    Vector delta = m_pPath->GetDestination() - controlledEntity->origin;
    if (delta.lengthXYSquared() < Square(16) && (m_pPath->GetNodeCount() == 1 || delta.z < controlledEntity->maxs.z)) {
        return true;
    }

    return false;
}

/*
====================
IsMoving

Returns true if the bot has a current path
====================
*/
bool BotMovement::IsMoving(void)
{
    return m_bPathing;
}

/*
====================
ClearMove

Stop the bot from moving
====================
*/
void BotMovement::ClearMove(void)
{
    m_bPathing   = false;
    m_iNumBlocks = 0;
    m_recovery.lastThink = -1;
    m_recovery.stepUntil = 0;

    if (m_pPath) {
        m_pPath->Clear();
    }
}

/*
====================
GetCurrentGoal

Return the current goal, usually the nearest node the player should look at
====================
*/
Vector BotMovement::GetCurrentGoal() const
{
    if (!m_pPath->GetNodeCount()) {
        return m_vCurrentGoal;
    }

    if (!m_pPath->HasReachedGoal(controlledEntity->origin) && m_pPath->GetNodeCount()) {
        const Vector delta = m_pPath->GetCurrentDelta();
        return controlledEntity->origin + Vector(delta[0], delta[1], 0);
    }

    return controlledEntity->origin;
}

Vector BotMovement::GetCurrentPathDirection() const
{
    return m_pPath->GetCurrentDirection();
}
