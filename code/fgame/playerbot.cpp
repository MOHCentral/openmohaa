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
// playerbot.cpp: Multiplayer bot system.
//
// FIXME: Refactor code and use OOP-based state system

#include "g_local.h"
#include "actor.h"
#include "playerbot.h"
#include "consoleevent.h"
#include "debuglines.h"
#include "doors.h"
#include "scriptexception.h"
#include "vehicleturret.h"
#include "weaputils.h"
#include "windows.h"
#include "g_bot.h"

#include <cmath>

// We assume that we have limited access to the server-side
// and that most logic come from the playerstate_s structure

CLASS_DECLARATION(Listener, BotController, NULL) {
    {NULL, NULL}
};

BotController::botfunc_t BotController::botfuncs[MAX_BOT_FUNCTIONS];

BotController::BotController()
{
    if (LoadingSavegame) {
        return;
    }

    m_botCmd.serverTime = 0;
    m_botCmd.msec       = 0;
    m_botCmd.buttons    = 0;
    m_botCmd.angles[0]  = ANGLE2SHORT(0);
    m_botCmd.angles[1]  = ANGLE2SHORT(0);
    m_botCmd.angles[2]  = ANGLE2SHORT(0);

    m_botCmd.forwardmove = 0;
    m_botCmd.rightmove   = 0;
    m_botCmd.upmove      = 0;

    m_botEyes.angles[0] = 0;
    m_botEyes.angles[1] = 0;
    m_botEyes.ofs[0]    = 0;
    m_botEyes.ofs[1]    = 0;
    m_botEyes.ofs[2]    = DEFAULT_VIEWHEIGHT;

    m_iCuriousTime        = 0;
    m_iAttackTime         = 0;
    m_iEnemyEyesTag       = -1;
    m_iContinuousFireTime = 0;
    m_iLastSeenTime       = 0;
    m_iLastUnseenTime     = 0;
    m_iLastBurstTime      = 0;
    m_iLastAimTime        = 0;

    m_iNextTauntTime = 0;

    m_StateFlags = 0;
}

BotController::~BotController()
{
    if (controlledEnt) {
        controlledEnt->delegate_gotKill.Remove(delegateHandle_gotKill);
        controlledEnt->delegate_killed.Remove(delegateHandle_killed);
        controlledEnt->delegate_stufftext.Remove(delegateHandle_stufftext);
        controlledEnt->delegate_spawned.Remove(delegateHandle_spawned);
        controlledEnt->delegate_damage.Remove(delegateHandle_coverDamage);
    }
}

BotMovement& BotController::GetMovement()
{
    return movement;
}

void BotController::Init(void)
{
    for (int i = 0; i < MAX_BOT_FUNCTIONS; i++) {
        botfuncs[i].BeginState = &BotController::State_DefaultBegin;
        botfuncs[i].EndState   = &BotController::State_DefaultEnd;
    }

    InitState_Attack(&botfuncs[0]);
    InitState_Objective(&botfuncs[1]);
    InitState_Curious(&botfuncs[2]);
    InitState_Grenade(&botfuncs[3]);
    InitState_Idle(&botfuncs[4]);
}

void BotController::GetUsercmd(usercmd_t *ucmd)
{
    *ucmd = m_botCmd;
}

void BotController::GetEyeInfo(usereyes_t *eyeinfo)
{
    *eyeinfo = m_botEyes;
}

void BotController::UpdateBotStates(void)
{
    m_botCmd.serverTime = level.svsTime;

    if (g_bot_manualmove->integer) {
        ResetObjectiveGoal();
        m_botCmd.buttons = 0;
        m_botCmd.forwardmove = m_botCmd.rightmove = m_botCmd.upmove = 0;
        return;
    }

    if (m_botCmd.upmove < 0 && (controlledEnt->IsDead() || controlledEnt->IsSpectator())) {
        m_botCmd.upmove = 0;
    }

    if (!controlledEnt->client->pers.dm_primary[0]) {
        ChoosePrimaryWeapon();
    }

    if (controlledEnt->GetTeam() == TEAM_NONE || controlledEnt->GetTeam() == TEAM_SPECTATOR) {
        ResetObjectiveGoal();
        float time;

        // Add some delay to avoid telefragging
        time = controlledEnt->entnum / 20.0;

        if (controlledEnt->EventPending(EV_Player_AutoJoinDMTeam)
            || controlledEnt->EventPending(EV_Player_JoinDMTeam)) {
            return;
        }

        controlledEnt->PostEvent(EV_Player_AutoJoinDMTeam, time);
        return;
    }

    if (controlledEnt->IsDead() || controlledEnt->IsSpectator()) {
        ResetObjectiveGoal();
        // The bot should respawn
        m_botCmd.buttons ^= BUTTON_ATTACKLEFT;
        return;
    }

    m_botCmd.buttons |= BUTTON_RUN;

    m_botEyes.ofs[0]    = 0;
    m_botEyes.ofs[1]    = 0;
    m_botEyes.ofs[2]    = controlledEnt->viewheight;
    m_botEyes.angles[0] = 0;
    m_botEyes.angles[1] = 0;

    const bool wasHoldingObjectiveUse = objective.holdingUse;
    CheckStates();

    movement.MoveThink(m_botCmd, rotation);
    rotation.TurnThink(m_botCmd, m_botEyes);
    if (!ApplyObjectiveUse(wasHoldingObjectiveUse)) {
        CheckUse();
    }

    CheckValidWeapon();
}

void BotController::CheckUse(void)
{
    static cvar_t *useDoors = gi.Cvar_Get("g_bot_use_doors", "0", 0);
    const bool     onLadder = controlledEnt->GetLadder() != nullptr;

    if (useDoors->integer) {
        // A brief loss of sight doesn't reset the retry budget. Walking away does.
        if (doorUse.master && (controlledEnt->origin - doorUse.approachOrigin).lengthSquared() > Square(128)) {
            doorUse = {};
        }

        Entity *blocker = onLadder ? movement.GetLadderClimbBlocker() : GetPathBlocker();
        if (blocker && blocker->IsSubclassOfDoor()) {
            TryUseDoor(static_cast<Door&>(*blocker));
            return;
        }

        if (onLadder) {
            m_botCmd.buttons &= ~BUTTON_USE;
        }
    } else if (doorUse.master) {
        doorUse = {};
    }

    if (onLadder) {
        return;
    }

    Vector dir;
    controlledEnt->angles.AngleVectorsLeft(&dir);

    const Vector  start = controlledEnt->origin + Vector(0, 0, controlledEnt->viewheight);
    const Vector  end   = start + dir * 64;
    const trace_t trace = G_Trace(
        start, vec_zero, vec_zero, end, controlledEnt, MASK_USABLE | MASK_LADDER, false, "BotController::CheckUse"
    );

    if (!trace.ent || !trace.ent->entity || trace.ent->entity == world) {
        m_botCmd.buttons &= ~BUTTON_USE;
        return;
    }

    if (trace.ent->entity->IsSubclassOfDoor()) {
        Door *door = static_cast<Door *>(trace.ent->entity);
        if (useDoors->integer || door->isOpen()) {
            m_botCmd.buttons &= ~BUTTON_USE;
            return;
        }
    } else if (!trace.ent->entity->isSubclassOf(FuncLadder) || movement.ShouldAvoidLadder(trace.ent->entity)) {
        m_botCmd.buttons &= ~BUTTON_USE;
        return;
    }

    m_botCmd.buttons ^= BUTTON_USE;
}

Entity *BotController::GetPathBlocker()
{
    if (!movement.IsMoving() || !(m_botCmd.forwardmove || m_botCmd.rightmove)) {
        return nullptr;
    }

    Vector dir           = movement.GetCurrentGoal() - controlledEnt->origin;
    dir.z                = 0;
    const float distance = dir.normalize();
    if (distance == 0) {
        return nullptr;
    }

    const Vector  start = controlledEnt->origin + Vector(0, 0, STEPSIZE);
    const Vector  end   = start + dir * Q_min(distance, 64.0f);
    const Vector  maxs  = controlledEnt->maxs - Vector(0, 0, STEPSIZE);
    const trace_t trace = G_Trace(
        start, controlledEnt->mins, maxs, end, controlledEnt, MASK_PLAYERSOLID, true, "BotController::GetPathBlocker"
    );
    return trace.fraction < 1.0f && trace.ent ? trace.ent->entity : nullptr;
}

void BotController::TryUseDoor(Door& door)
{
    const bool wasPressed = (m_botCmd.buttons & BUTTON_USE) != 0;
    m_botCmd.buttons &= ~BUTTON_USE;

    Door *master = door.GetClosedUseMaster();
    if (wasPressed || !master || controlledEnt->CurrentCamera() || controlledEnt->GetTurret()
        || controlledEnt->GetVehicle() || (controlledEnt->edict->r.svFlags & SVF_NOCLIENT)
        || (g_protocol >= protocol_e::PROTOCOL_MOHTA_MIN
            && (m_botCmd.buttons & (BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT)))) {
        return;
    }

    constexpr int maxPresses    = 3;
    constexpr int pressInterval = 500;
    const bool    sameDoor      = doorUse.master == master;
    if (level.inttime < doorUse.nextPress || (sameDoor && doorUse.presses >= maxPresses)) {
        return;
    }

    // ClientThink reads the pending eye info before dispatching Use.
    const Vector viewPos    = controlledEnt->origin + Vector(m_botEyes.ofs[0], m_botEyes.ofs[1], m_botEyes.ofs[2]);
    const Vector viewAngles = Vector(m_botEyes.angles[0], m_botEyes.angles[1], 0);
    int          touch[MAX_GENTITIES];
    const int    count     = controlledEnt->getUseableEntities(touch, MAX_GENTITIES, viewPos, viewAngles, true);
    bool         reachable = false;
    for (int i = 0; i < count; ++i) {
        const gentity_t& hit = g_entities[touch[i]];
        if (hit.inuse && hit.entity && hit.entity->IsSubclassOfDoor()) {
            // Use can reach multiple entities. Only press for the blocking door's group.
            if (static_cast<Door *>(hit.entity)->GetClosedUseMaster() != master) {
                return;
            }
            reachable = true;
        }
    }

    if (reachable) {
        if (!sameDoor) {
            doorUse = {master, controlledEnt->origin};
        }
        m_botCmd.buttons |= BUTTON_USE;
        doorUse.nextPress = level.inttime + pressInterval;
        ++doorUse.presses;
    }
}

bool BotController::CheckWindows(void)
{
    trace_t trace;
    Vector  start, end;
    Vector  dir;

    controlledEnt->angles.AngleVectorsLeft(&dir);
    start = controlledEnt->origin + Vector(0, 0, controlledEnt->viewheight);
    end   = controlledEnt->origin + Vector(0, 0, controlledEnt->viewheight) + dir * 64;

    trace = G_Trace(start, vec_zero, vec_zero, end, controlledEnt, MASK_PLAYERSOLID, false, "BotController::CheckUse");

    if (trace.fraction != 1 && trace.ent) {
        if (trace.ent->entity->isSubclassOf(WindowObject)) {
            return true;
        }
    }

    return false;
}

static bool IsIdleWeaponAnim(int anim)
{
    return anim == VM_ANIM_IDLE || (anim >= VM_ANIM_IDLE_0 && anim <= VM_ANIM_IDLE_2);
}

void BotController::CheckValidWeapon()
{
    Weapon *weapon = controlledEnt->GetActiveWeapon(WEAPON_MAIN);
    if (!weapon) {
        // If holstered, use the best weapon available
        UseWeaponWithAmmo();
    } else if (!weapon->HasAmmo(FIRE_PRIMARY) && !controlledEnt->GetNewActiveWeapon()) {
        // In case the current weapon has no ammo, use the best available weapon
        UseWeaponWithAmmo();
    } else if ((weapon->GetWeaponClass() & WEAPON_CLASS_GRENADE)
               && !controlledEnt->GetNewActiveWeapon() && !controlledEnt->GetWeaponChargeStartTime()
               && !(m_botCmd.buttons & (BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT))
               && IsIdleWeaponAnim(controlledEnt->client->ps.iViewModelAnim)) {
        // Prefer a newly acquired firearm without interrupting an active throw.
        Weapon *best = FindWeaponWithAmmo();
        if (best && !(best->GetWeaponClass() & WEAPON_CLASS_GRENADE)) {
            controlledEnt->useWeapon(best, WEAPON_MAIN);
        }
    }
}

void BotController::SendCommand(const char *text)
{
    char        *buffer;
    char        *data;
    size_t       len;
    ConsoleEvent ev;

    len = strlen(text) + 1;

    buffer = (char *)gi.Malloc(len);
    data   = buffer;
    Q_strncpyz(data, text, len);

    const char *com_token = COM_Parse(&data);

    if (!com_token) {
        return;
    }

    controlledEnt->m_lastcommand = com_token;

    if (!Event::GetEvent(com_token)) {
        return;
    }

    ev = ConsoleEvent(com_token);

    if (!(ev.GetEventFlags(ev.eventnum) & EV_CONSOLE)) {
        gi.Free(buffer);
        return;
    }

    ev.SetConsoleEdict(controlledEnt->edict);

    while (1) {
        com_token = COM_Parse(&data);

        if (!com_token || !*com_token) {
            break;
        }

        ev.AddString(com_token);
    }

    gi.Free(buffer);

    try {
        controlledEnt->ProcessEvent(ev);
    } catch (ScriptException& exc) {
        gi.DPrintf("*** Bot Command Exception *** %s\n", exc.string.c_str());
    }
}

/*
====================
AimAtAimNode

Make the bot face toward the current path
====================
*/
void BotController::AimAtAimNode(void)
{
    if (!movement.IsMoving() || controlledEnt->GetLadder()) {
        return;
    }

    Vector targetAngles = movement.GetCurrentPathDirection().toAngles();
    targetAngles.x      = 0;
    rotation.SetTargetAngles(targetAngles);
}

/*
====================
CheckReload

Make the bot reload if necessary
====================
*/
void BotController::CheckReload(void)
{
    Weapon *weap;

    if (level.inttime < m_iLastFireTime + 2000) {
        // Don't reload while attacking
        return;
    }

    weap = controlledEnt->GetActiveWeapon(WEAPON_MAIN);

    if (weap && weap->CheckReload(FIRE_PRIMARY)) {
        SendCommand("reload");
    }
}

/*
====================
NoticeEvent

Warn the bot of an event
====================
*/
void BotController::NoticeEvent(Vector vPos, int iType, Entity *pEnt, float fDistanceSquared, float fRadiusSquared)
{
    Sentient *pSentOwner;
    float     fRangeFactor;
    Vector    delta1, delta2;

    if (m_iCuriousTime) {
        delta1 = vPos - controlledEnt->origin;
        delta2 = m_vNewCuriousPos - controlledEnt->origin;
        if (delta1.lengthSquared() < delta2.lengthSquared()) {
            return;
        }
    }

    fRangeFactor = 1.0 - (fDistanceSquared / fRadiusSquared);

    if (fRangeFactor < random()) {
        return;
    }

    if (pEnt->IsSubclassOfSentient()) {
        pSentOwner = static_cast<Sentient *>(pEnt);
    } else if (pEnt->IsSubclassOfVehicleTurretGun()) {
        VehicleTurretGun *pVTG = static_cast<VehicleTurretGun *>(pEnt);
        pSentOwner             = pVTG->GetSentientOwner();
    } else if (pEnt->IsSubclassOfItem()) {
        Item *pItem = static_cast<Item *>(pEnt);
        pSentOwner  = pItem->GetOwner();
    } else if (pEnt->IsSubclassOfProjectile()) {
        Projectile *pProj = static_cast<Projectile *>(pEnt);
        pSentOwner        = pProj->GetOwner();
    } else {
        pSentOwner = NULL;
    }

    if (pSentOwner) {
        if (pSentOwner == controlledEnt) {
            // Ignore self
            return;
        }

        if ((pSentOwner->flags & FL_NOTARGET) || pSentOwner->getSolidType() == SOLID_NOT) {
            return;
        }

        // Ignore teammates
        if (pSentOwner->IsSubclassOfPlayer()) {
            Player *p = static_cast<Player *>(pSentOwner);

            if (g_gametype->integer >= GT_TEAM && p->GetTeam() == controlledEnt->GetTeam()) {
                return;
            }
        }
    }

    switch (iType) {
    case AI_EVENT_MISC:
    case AI_EVENT_MISC_LOUD:
        break;
    case AI_EVENT_WEAPON_FIRE:
    case AI_EVENT_WEAPON_IMPACT:
    case AI_EVENT_EXPLOSION:
    case AI_EVENT_AMERICAN_VOICE:
    case AI_EVENT_GERMAN_VOICE:
    case AI_EVENT_AMERICAN_URGENT:
    case AI_EVENT_GERMAN_URGENT:
    case AI_EVENT_FOOTSTEP:
    case AI_EVENT_GRENADE:
    default:
        m_iCuriousTime   = level.inttime + 20000;
        m_vNewCuriousPos = vPos;
        break;
    }
}

/*
====================
ClearEnemy

Clear the bot's enemy
====================
*/
void BotController::ClearEnemy(void)
{
    m_iAttackTime   = 0;
    m_pEnemy        = NULL;
    m_iEnemyEyesTag = -1;
    m_vOldEnemyPos  = vec_zero;
    m_vLastEnemyPos = vec_zero;
}

/*
====================
Bot states
--------------------
____________________
--------------------
____________________
--------------------
____________________
--------------------
____________________
====================
*/

void BotController::CheckStates(void)
{
    m_StateCount = 0;

    for (int i = 0; i < MAX_BOT_FUNCTIONS; i++) {
        botfunc_t *func = &botfuncs[i];

        if (func->CheckCondition) {
            if ((this->*func->CheckCondition)()) {
                if (!(m_StateFlags & (1 << i))) {
                    m_StateFlags |= 1 << i;

                    if (func->BeginState) {
                        (this->*func->BeginState)();
                    }
                }

                if (func->ThinkState) {
                    m_StateCount++;
                    (this->*func->ThinkState)();
                }
            } else {
                if ((m_StateFlags & (1 << i))) {
                    m_StateFlags &= ~(1 << i);

                    if (func->EndState) {
                        (this->*func->EndState)();
                    }
                }
            }
        } else {
            if (func->ThinkState) {
                m_StateCount++;
                (this->*func->ThinkState)();
            }
        }
    }

    assert(m_StateCount);
    if (!m_StateCount) {
        gi.DPrintf("*** WARNING *** %s was stuck with no states !!!", controlledEnt->client->pers.netname);
        State_Reset();
    }
}

/*
====================
Default state


====================
*/
void BotController::State_DefaultBegin(void)
{
    movement.ClearMove();
}

void BotController::State_DefaultEnd(void) {}

void BotController::State_Reset(void)
{
    m_iCuriousTime    = 0;
    m_iAttackTime     = 0;
    m_vLastCuriousPos = vec_zero;
    m_vOldEnemyPos    = vec_zero;
    m_vLastEnemyPos   = vec_zero;
    m_vLastDeathPos   = vec_zero;
    m_pEnemy          = NULL;
    m_iEnemyEyesTag   = -1;
}

/*
====================
Idle state

Make the bot move to random directions
====================
*/
void BotController::InitState_Idle(botfunc_t *func)
{
    func->CheckCondition = &BotController::CheckCondition_Idle;
    func->ThinkState     = &BotController::State_Idle;
}

bool BotController::CheckCondition_Idle(void)
{
    if (objective.bomb) {
        return false;
    }

    if (m_iCuriousTime) {
        return false;
    }

    if (m_iAttackTime) {
        return false;
    }

    return true;
}

void BotController::State_Idle(void)
{
    if (CheckWindows()) {
        m_botCmd.buttons ^= BUTTON_ATTACKLEFT;
        m_iLastFireTime = level.inttime;
    } else {
        m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);
        CheckReload();
    }

    AimAtAimNode();

    if (!movement.MoveToBestAttractivePoint() && !movement.IsMoving()) {
        if (m_vLastDeathPos != vec_zero) {
            movement.MoveTo(m_vLastDeathPos);

            if (movement.MoveDone()) {
                m_vLastDeathPos = vec_zero;
            }
        } else {
            Vector randomDir(G_CRandom(16), G_CRandom(16), G_CRandom(16));
            Vector preferredDir;
            float  radius = 512 + G_Random(2048);

            preferredDir += Vector(controlledEnt->orientation[0]) * (rand() % 5 ? 1024 : -1024);
            preferredDir += Vector(controlledEnt->orientation[2]) * (rand() % 5 ? 1024 : -1024);
            movement.AvoidPath(controlledEnt->origin + randomDir, radius, preferredDir);
        }
    }
}

/*
====================
Curious state

Forward to the last event position
====================
*/
void BotController::InitState_Curious(botfunc_t *func)
{
    func->CheckCondition = &BotController::CheckCondition_Curious;
    func->ThinkState     = &BotController::State_Curious;
}

bool BotController::CheckCondition_Curious(void)
{
    if (m_iAttackTime) {
        m_iCuriousTime = 0;
        return false;
    }

    if (objective.bomb) {
        return false;
    }

    if (level.inttime > m_iCuriousTime) {
        if (m_iCuriousTime) {
            movement.ClearMove();
            m_iCuriousTime = 0;
        }

        return false;
    }

    return true;
}

void BotController::State_Curious(void)
{
    if (CheckWindows()) {
        m_botCmd.buttons ^= BUTTON_ATTACKLEFT;
        m_iLastFireTime = level.inttime;
    } else {
        m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);
    }

    AimAtAimNode();

    if (!movement.MoveToBestAttractivePoint(3) && (!movement.IsMoving() || m_vLastCuriousPos != m_vNewCuriousPos)) {
        movement.MoveTo(m_vNewCuriousPos);
        m_vLastCuriousPos = m_vNewCuriousPos;
    }

    if (movement.MoveDone()) {
        m_iCuriousTime = 0;
    }
}

/*
====================
Attack state

Attack the enemy
====================
*/
void BotController::InitState_Attack(botfunc_t *func)
{
    func->CheckCondition = &BotController::CheckCondition_Attack;
    func->EndState       = &BotController::State_EndAttack;
    func->ThinkState     = &BotController::State_Attack;
}

static Vector bot_origin;

static int sentients_compare(const void *elem1, const void *elem2)
{
    const Sentient *e1 = *static_cast<Sentient *const *>(elem1);
    const Sentient *e2 = *static_cast<Sentient *const *>(elem2);
    float delta[3];
    float d1, d2;

    VectorSubtract(bot_origin, e1->origin, delta);
    d1 = VectorLengthSquared(delta);

    VectorSubtract(bot_origin, e2->origin, delta);
    d2 = VectorLengthSquared(delta);

    if (d2 <= d1) {
        return d1 > d2;
    } else {
        return -1;
    }
}

bool BotController::IsValidEnemy(Sentient *sent) const
{
    if (sent == controlledEnt) {
        return false;
    }

    if (sent->hidden() || (sent->flags & FL_NOTARGET)) {
        // Ignore hidden / non-target enemies
        return false;
    }

    if (sent->IsDead()) {
        // Ignore dead enemies
        return false;
    }

    if (sent->getSolidType() == SOLID_NOT) {
        // Ignore non-solid, like spectators
        return false;
    }

    if (sent->IsSubclassOfPlayer()) {
        Player *player = static_cast<Player *>(sent);

        if (g_gametype->integer >= GT_TEAM && player->GetTeam() == controlledEnt->GetTeam()) {
            return false;
        }
    } else {
        if (sent->m_Team == controlledEnt->m_Team) {
            return false;
        }
    }

    return true;
}

bool BotController::CheckCondition_Attack(void)
{
    Container<Sentient *> sents;
    sents.Resize(SentientList.NumObjects());
    for (int i = 1; i <= SentientList.NumObjects(); i++) {
        Sentient *sent = SentientList.ObjectAt(i);
        if (IsValidEnemy(sent)) {
            sents.AddObject(sent);
        }
    }

    // qsort can order equal distances differently when its input changes. In that case
    // use the original list and ordering so the bot still picks the same target.
    bool fullList = false;
    bot_origin = controlledEnt->origin;
    if (sents.NumObjects() > 1) {
        sents.Sort(sentients_compare);
        for (int i = 2; i <= sents.NumObjects(); i++) {
            if (sentients_compare(&sents.ObjectAt(i - 1), &sents.ObjectAt(i)) == 0) {
                sents = SentientList;
                sents.Sort(sentients_compare);
                fullList = true;
                break;
            }
        }
    }

    const float maxDistance = Q_min(world->m_fAIVisionDistance, world->farplane_distance * 0.828);
    for (int i = 1; i <= sents.NumObjects(); i++) {
        Sentient *sent = sents.ObjectAt(i);
        if (fullList && !IsValidEnemy(sent)) {
            continue;
        }

        if (controlledEnt->CanSee(sent, 80, maxDistance, false)) {
            if (m_pEnemy != sent) {
                m_iEnemyEyesTag = -1;
            }

            if (!m_pEnemy) {
                m_iLastUnseenTime = level.inttime;
            }

            m_pEnemy        = sent;
            m_vLastEnemyPos = m_pEnemy->origin;
        }

        if (m_pEnemy) {
            m_iAttackTime = level.inttime + 1000;
            return true;
        }
    }

    if (level.inttime > m_iAttackTime) {
        if (m_iAttackTime) {
            movement.ClearMove();
            m_iAttackTime = 0;
        }

        return false;
    }

    return true;
}

void BotController::State_EndAttack(void)
{
    StopCombatCover();
    m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);
    controlledEnt->ZoomOff();
}

void BotController::State_Attack(void)
{
    const bot_preferences::SkillSettings skill =
        bot_preferences::GetSkillSettings(G_GetBotSkillValue(controlledEnt->edict));
    bool    bMelee              = false;
    bool    bCanSee             = false;
    bool    bCanAttack          = false;
    float   fMinDistance        = 128;
    float   fMinDistanceSquared = fMinDistance * fMinDistance;
    float   fEnemyDistanceSquared;
    Weapon *pWeap   = controlledEnt->GetActiveWeapon(WEAPON_MAIN);
    bool    bNoMove = false;
    bool    bFiring = false;

    if (pWeap && (pWeap->GetWeaponClass() & WEAPON_CLASS_GRENADE)) {
        StopCombatCover();
        State_AttackGrenade(*pWeap);
        return;
    }

    if (!m_pEnemy || !IsValidEnemy(m_pEnemy)) {
        // Ignore dead enemies
        StopCombatCover();
        m_iAttackTime = 0;
        return;
    }

    float fDistanceSquared = (m_pEnemy->origin - controlledEnt->origin).lengthSquared();

    m_vOldEnemyPos = m_vLastEnemyPos;

    const float maxSightDistance = Q_min(world->m_fAIVisionDistance, world->farplane_distance * 0.828);
    bCanSee = controlledEnt->CanSee(m_pEnemy, 20, maxSightDistance, false);

    if (bCanSee) {
        if (!pWeap) {
            StopCombatCover();
            return;
        }

        bCanAttack = true;
        if (m_iLastUnseenTime) {
            const unsigned int minDelay = Q_max(0.0f, g_bot_attack_react_min_delay->value) * 1000 * skill.reaction;
            const unsigned int randomDelay =
                Q_max(0.0f, g_bot_attack_react_random_delay->value) * 1000 * skill.reaction;
            if (level.inttime <= m_iLastUnseenTime + minDelay + G_Random(randomDelay)) {
                bCanAttack = false;
            } else {
                m_iLastUnseenTime = 0;
            }
        }
    }

    if (bCanAttack) {
        m_iAttackTime        = level.inttime + 1000;
        m_iAttackStopAimTime = level.inttime + 3000;
        m_iLastSeenTime      = level.inttime;
        m_vLastEnemyPos      = m_pEnemy->origin;
    }

    if (UpdateCombatCover(pWeap, bCanAttack)) {
        return;
    }

    if (bCanSee) {
        if (bCanAttack) {
            const int fireDelay                    = pWeap->FireDelay(FIRE_PRIMARY) * 1000;
            float     fPrimaryBulletRange          = pWeap->GetBulletRange(FIRE_PRIMARY) / 1.25f;
            float     fPrimaryBulletRangeSquared   = fPrimaryBulletRange * fPrimaryBulletRange;
            float     fSecondaryBulletRange        = pWeap->GetBulletRange(FIRE_SECONDARY);
            float     fSecondaryBulletRangeSquared = fSecondaryBulletRange * fSecondaryBulletRange;
            float     fSpreadFactor                = pWeap->GetSpreadFactor(FIRE_PRIMARY);

            const int maxcontinuousFireTime = fireDelay + g_bot_attack_continuousfire_min_firetime->value * 1000
                                           + G_Random(g_bot_attack_continuousfire_random_firetime->value * 1000);
            const int maxBurstTime = fireDelay + g_bot_attack_burst_min_time->value * 1000
                                   + G_Random(g_bot_attack_burst_random_delay->value * 1000);

            //
            // check the fire movement speed if the weapon has a max fire movement
            //
            if (pWeap->GetMaxFireMovement() < 1 && pWeap->HasAmmoInClip(FIRE_PRIMARY)) {
                float length;

                length = controlledEnt->velocity.length();
                if ((length / sv_runspeed->value) > (pWeap->GetMaxFireMovementMult())) {
                    bNoMove = true;
                    movement.ClearMove();
                }
            }

            fMinDistance = fPrimaryBulletRange;

            if (fMinDistance > 256) {
                fMinDistance = 256;
            }

            fMinDistanceSquared = fMinDistance * fMinDistance;

            if (controlledEnt->client->ps.stats[STAT_AMMO] <= 0
                && controlledEnt->client->ps.stats[STAT_CLIPAMMO] <= 0) {
                m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);
                controlledEnt->ZoomOff();
            } else if (fDistanceSquared > fPrimaryBulletRangeSquared) {
                m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);
                controlledEnt->ZoomOff();
            } else {
                //
                // Attacking
                //

                if (pWeap->IsSemiAuto()) {
                    if (controlledEnt->client->ps.iViewModelAnim != VM_ANIM_IDLE
                        && (controlledEnt->client->ps.iViewModelAnim < VM_ANIM_IDLE_0
                            || controlledEnt->client->ps.iViewModelAnim > VM_ANIM_IDLE_2)) {
                        m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);
                        controlledEnt->ZoomOff();
                    } else if (fSpreadFactor < 0.25) {
                        bFiring = true;
                        m_botCmd.buttons ^= BUTTON_ATTACKLEFT;
                        if (pWeap->GetZoom()) {
                            if (!controlledEnt->IsZoomed()) {
                                m_botCmd.buttons |= BUTTON_ATTACKRIGHT;
                            } else {
                                m_botCmd.buttons &= ~BUTTON_ATTACKRIGHT;
                            }
                        }
                    } else {
                        bNoMove = true;
                        movement.ClearMove();
                    }
                } else {
                    bFiring = true;
                    m_botCmd.buttons |= BUTTON_ATTACKLEFT;
                }
            }

            //
            // Burst
            //

            if (m_iLastBurstTime) {
                if (level.inttime > m_iLastBurstTime + maxBurstTime) {
                    m_iLastBurstTime      = 0;
                    m_iContinuousFireTime = 0;
                } else {
                    m_botCmd.buttons &= ~BUTTON_ATTACKLEFT;
                }
            } else {
                if (bFiring) {
                    m_iContinuousFireTime += level.intframetime;
                } else {
                    m_iContinuousFireTime = 0;
                }

                if (!m_iLastBurstTime && m_iContinuousFireTime > maxcontinuousFireTime) {
                    m_iLastBurstTime      = level.inttime;
                    m_iContinuousFireTime = 0;
                }
            }

            m_iLastFireTime = level.inttime;

            if (pWeap->GetFireType(FIRE_SECONDARY) == FT_MELEE) {
                if (controlledEnt->client->ps.stats[STAT_AMMO] <= 0
                    && controlledEnt->client->ps.stats[STAT_CLIPAMMO] <= 0) {
                    bMelee = true;
                } else if (fDistanceSquared <= fSecondaryBulletRangeSquared) {
                    bMelee = true;
                }
            }

            if (bMelee) {
                m_botCmd.buttons &= ~BUTTON_ATTACKLEFT;

                if (fDistanceSquared <= fSecondaryBulletRangeSquared) {
                    m_botCmd.buttons ^= BUTTON_ATTACKRIGHT;
                } else {
                    m_botCmd.buttons &= ~BUTTON_ATTACKRIGHT;
                }
            }
        }
    } else {
        m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);
        fMinDistanceSquared = 0;

        if (level.inttime > m_iLastSeenTime + 2000) {
            m_iLastUnseenTime = level.inttime;
        }
    }

    // A bot facing a bomb can spot an enemy before its weapon points at it.
    const bool turnToEnemy =
        objective.bomb && !bCanSee && controlledEnt->CanSee(m_pEnemy, 0, maxSightDistance, false);
    if (turnToEnemy) {
        rotation.AimAt(m_pEnemy->centroid);
    } else if (bCanSee || level.inttime < m_iAttackStopAimTime) {
        Vector        vRandomOffset;
        Vector        vTarget;
        orientation_t eyes_or;

        if (m_iEnemyEyesTag == -1) {
            // Cache the tag
            m_iEnemyEyesTag = gi.Tag_NumForName(m_pEnemy->edict->tiki, "eyes bone");
        }

        if (m_iEnemyEyesTag != -1) {
            // Use the enemy's eyes bone
            m_pEnemy->GetTag(m_iEnemyEyesTag, &eyes_or);

            //vRandomOffset = Vector(G_CRandom(8), G_CRandom(8), -G_Random(32));
            vTarget = eyes_or.origin;
        } else {
            //vRandomOffset = Vector(G_CRandom(8), G_CRandom(8), 16 + G_Random(m_pEnemy->viewheight - 16));
            vTarget = m_pEnemy->origin;
        }

        if (level.inttime >= m_iLastAimTime + 100) {
            if (m_iEnemyEyesTag != -1) {
                m_vAimOffset[0] = G_CRandom((m_pEnemy->maxs.x - m_pEnemy->mins.x) * 0.5);
                m_vAimOffset[1] = G_CRandom((m_pEnemy->maxs.y - m_pEnemy->mins.y) * 0.5);
                m_vAimOffset[2] = -G_Random(m_pEnemy->maxs.z * 0.5);
            } else {
                m_vAimOffset[0] = G_CRandom((m_pEnemy->maxs.x - m_pEnemy->mins.x) * 0.5);
                m_vAimOffset[1] = G_CRandom((m_pEnemy->maxs.y - m_pEnemy->mins.y) * 0.5);
                m_vAimOffset[2] = 16 + G_Random(m_pEnemy->viewheight - 16);
            }
            m_iLastAimTime = level.inttime;
        }

        rotation.AimAt(vTarget + m_vAimOffset * (g_bot_attack_spreadmult->value * skill.spread));
    } else {
        AimAtAimNode();
    }

    if (bNoMove) {
        return;
    }

    fEnemyDistanceSquared = (controlledEnt->origin - m_vLastEnemyPos).lengthSquared();

    if ((!movement.MoveToBestAttractivePoint(5) && !movement.IsMoving())
        || (m_vOldEnemyPos != m_vLastEnemyPos && !movement.MoveDone()) || fEnemyDistanceSquared < fMinDistanceSquared) {
        if (!bMelee || !bCanSee) {
            if (fEnemyDistanceSquared < fMinDistanceSquared) {
                Vector vDir = controlledEnt->origin - m_vLastEnemyPos;
                VectorNormalizeFast(vDir);

                movement.AvoidPath(m_vLastEnemyPos, fMinDistance, Vector(controlledEnt->orientation[1]) * 512);
            } else {
                movement.MoveTo(m_vLastEnemyPos);
            }

            if (!bCanSee && !turnToEnemy && movement.MoveDone()) {
                // Lost track of the enemy
                ClearEnemy();
                return;
            }
        } else {
            movement.MoveTo(m_vLastEnemyPos);
        }
    }

    if (movement.IsMoving()) {
        m_iAttackTime = level.inttime + 1000;
    }
}

Vector BotController::LeadGrenadeAim(Sentient& enemy, float remainingChargeTime)
{
    const Vector aimPoint     = enemy.centroid;
    const Vector displacement = enemy.origin - grenadeLeadSample.origin;
    const int    elapsed      = level.inttime - grenadeLeadSample.time;
    const bool   consecutive  = grenadeLeadSample.enemy.Pointer() == &enemy && elapsed == level.intframetime;
    grenadeLeadSample.enemy   = &enemy;
    grenadeLeadSample.origin  = enemy.origin;
    grenadeLeadSample.time    = level.inttime;

    // Both positions must come from consecutive visible frames of the same target.
    if (!consecutive || elapsed <= 0 || elapsed > 200) {
        return aimPoint;
    }

    constexpr float minTargetSpeed         = 12.0f;
    constexpr float maxTargetSpeed         = 400.0f;
    const Vector    motion                 = displacement * (1000.0f / elapsed);
    const float     speedSquared           = motion.lengthSquared();
    const float     horizontalSpeedSquared = motion.lengthXYSquared();
    if (!std::isfinite(speedSquared) || speedSquared > Square(maxTargetSpeed)
        || horizontalSpeedSquared < Square(minTargetSpeed)) {
        return aimPoint;
    }

    // Stock primary grenades launch around 650 units/s after a minimum charge.
    // The torso release command runs two animation frames after the button is released.
    constexpr float stockThrowSpeed   = 650.0f;
    constexpr float stockReleaseDelay = 0.1f;
    constexpr float maxLeadTime       = 1.5f;
    constexpr float maxLeadDistance   = 384.0f;
    const float releaseDelay = Q_clamp_float(remainingChargeTime + stockReleaseDelay, stockReleaseDelay, maxLeadTime);
    if (!std::isfinite(releaseDelay)) {
        return aimPoint;
    }

    const Vector velocity(motion.x, motion.y, 0.0f);
    const Vector atLaunch        = aimPoint - controlledEnt->EyePosition() + velocity * releaseDelay;
    const float  speedDifference = Square(stockThrowSpeed) - horizontalSpeedSquared;
    const float  alongMotion     = DotProduct(atLaunch, velocity);
    // Solve the horizontal intercept from the target's estimated position at launch.
    const float flightTime =
        (alongMotion + std::sqrt(Square(alongMotion) + speedDifference * atLaunch.lengthXYSquared())) / speedDifference;
    const float leadTime    = Q_min(releaseDelay + flightTime, maxLeadTime);
    const float boundedTime = Q_min(leadTime, maxLeadDistance / std::sqrt(horizontalSpeedSquared));
    return aimPoint + velocity * boundedTime;
}

void BotController::State_AttackGrenade(Weapon& weapon)
{
    static cvar_t  *grenadeLead      = gi.Cvar_Get("g_bot_grenade_lead", "0", 0);
    constexpr float minThrowDistance = 256.0f;
    constexpr float maxThrowDistance = 768.0f;
    const int       viewModelAnim    = controlledEnt->client->ps.iViewModelAnim;
    m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);

    // Keep the aim steady until the release animation spawns the projectile.
    if (viewModelAnim == VM_ANIM_FIRE) {
        movement.ClearMove();
        m_iLastFireTime = level.inttime;
        return;
    }
    if (!m_pEnemy || !IsValidEnemy(m_pEnemy)) {
        m_iAttackTime = 0;
        return;
    }

    // The enemy has already been acquired. Check sight independently of the current aim.
    const float maxSightDistance = Q_min(world->m_fAIVisionDistance, world->farplane_distance * 0.828);
    const bool  canSee           = controlledEnt->CanSee(m_pEnemy, 0, maxSightDistance, false);
    if (canSee) {
        m_vLastEnemyPos = m_pEnemy->origin;
    }
    const float distanceSquared = (m_vLastEnemyPos - controlledEnt->origin).lengthSquared();
    if (!canSee || distanceSquared < Square(minThrowDistance) || distanceSquared > Square(maxThrowDistance)) {
        if (viewModelAnim == VM_ANIM_CHARGE) {
            // Let the player state release the grenade while still facing the last aim point.
            return;
        }
        if (canSee && distanceSquared < Square(minThrowDistance)) {
            movement.AvoidPath(m_vLastEnemyPos, minThrowDistance);
        } else {
            movement.MoveTo(m_vLastEnemyPos);
        }
        AimAtAimNode();
        if (!canSee && movement.MoveDone()) {
            ClearEnemy();
        }
        return;
    }

    movement.ClearMove();
    const float chargeStart = controlledEnt->GetWeaponChargeStartTime();
    // The stock primary projectiles already get upward velocity at launch.
    Vector aimPoint = m_pEnemy->centroid;
    if (grenadeLead->integer && weapon.GetFireType(FIRE_PRIMARY) == FT_PROJECTILE) {
        const float elapsedCharge = chargeStart ? level.time - chargeStart : 0.0f;
        aimPoint                  = LeadGrenadeAim(*m_pEnemy, weapon.GetMinChargeTime(FIRE_PRIMARY) - elapsedCharge);
    }
    rotation.AimAt(aimPoint);

    if (!weapon.HasAmmo(FIRE_PRIMARY) || controlledEnt->GetNewActiveWeapon()) {
        return;
    }

    // Measure the hold from the player's charge event, which runs during the animation.
    if (chargeStart) {
        if (level.time - chargeStart >= weapon.GetMinChargeTime(FIRE_PRIMARY)) {
            return;
        }
    } else if (viewModelAnim != VM_ANIM_CHARGE) {
        // A new grenade charge needs a fresh press after the weapon is ready.
        if (!IsIdleWeaponAnim(viewModelAnim) || !weapon.ReadyToFire(FIRE_PRIMARY, qfalse)) {
            return;
        }

        Vector forward;
        Vector aimDirection = aimPoint - controlledEnt->EyePosition();
        aimDirection.normalize();
        AngleVectors(controlledEnt->GetViewAngles(), forward, NULL, NULL);
        if (DotProduct(forward, aimDirection) < 0.995f) {
            return;
        }

        // Leave the button up so CheckValidWeapon can select a newly loaded firearm.
        Weapon *best = FindWeaponWithAmmo();
        if (best && !(best->GetWeaponClass() & WEAPON_CLASS_GRENADE)) {
            return;
        }
    }
    m_botCmd.buttons |= BUTTON_ATTACKLEFT;
}

/*
====================
Grenade state

Avoid any grenades
====================
*/
void BotController::InitState_Grenade(botfunc_t *func)
{
    func->CheckCondition = &BotController::CheckCondition_Grenade;
    func->ThinkState     = &BotController::State_Grenade;
}

bool BotController::CheckCondition_Grenade(void)
{
    // FIXME: TODO
    return false;
}

void BotController::State_Grenade(void)
{
    // FIXME: TODO
}

/*
====================
Weapon state

Change weapon when necessary
====================
*/
void BotController::InitState_Weapon(botfunc_t *func)
{
    func->CheckCondition = &BotController::CheckCondition_Weapon;
    func->BeginState     = &BotController::State_BeginWeapon;
}

bool BotController::CheckCondition_Weapon(void)
{
    return controlledEnt->GetActiveWeapon(WEAPON_MAIN)
        != controlledEnt->BestWeapon(NULL, false, WEAPON_CLASS_THROWABLE);
}

void BotController::State_BeginWeapon(void)
{
    Weapon *weap = controlledEnt->BestWeapon(NULL, false, WEAPON_CLASS_THROWABLE);

    if (weap == NULL) {
        SendCommand("safeholster 1");
        return;
    }

    SendCommand(va("use \"%s\"", weap->model.c_str()));
}

Weapon *BotController::FindWeaponWithAmmo()
{
    const Container<int>& inventory   = controlledEnt->getInventory();
    Weapon               *bestWeapon  = NULL;
    Weapon               *bestGrenade = NULL;

    for (int i = 1; i <= inventory.NumObjects(); i++) {
        Entity *item = G_GetEntity(inventory.ObjectAt(i));
        if (!item || !item->IsSubclassOfWeapon() || item->IsSubclassOfInventoryItem()) {
            continue;
        }

        Weapon   *weapon      = static_cast<Weapon *>(item);
        const int weaponClass = weapon->GetWeaponClass();
        if ((weaponClass & WEAPON_CLASS_ITEM) || !weapon->HasAmmo(FIRE_PRIMARY)) {
            continue;
        }

        Weapon *&best = (weaponClass & WEAPON_CLASS_GRENADE) ? bestGrenade : bestWeapon;
        if (!best || weapon->GetRank() >= best->GetRank()) {
            best = weapon;
        }
    }

    return bestWeapon ? bestWeapon : bestGrenade;
}

Weapon *BotController::FindMeleeWeapon()
{
    Weapon               *next;
    int                   n;
    int                   j;
    int                   bestrank;
    Weapon               *bestweapon;
    const Container<int>& inventory = controlledEnt->getInventory();

    n = inventory.NumObjects();

    // Search until we find the best weapon with ammo
    bestweapon = NULL;
    bestrank   = -999999;

    for (j = 1; j <= n; j++) {
        next = (Weapon *)G_GetEntity(inventory.ObjectAt(j));

        assert(next);
        if (!next->IsSubclassOfWeapon() || next->IsSubclassOfInventoryItem()) {
            continue;
        }

        if (next->GetRank() < bestrank) {
            continue;
        }

        if (next->GetFireType(FIRE_SECONDARY) != FT_MELEE) {
            continue;
        }

        bestweapon = (Weapon *)next;
        bestrank   = bestweapon->GetRank();
    }

    return bestweapon;
}

void BotController::UseWeaponWithAmmo()
{
    Weapon *bestWeapon = FindWeaponWithAmmo();
    if (!bestWeapon) {
        //
        // If there is no weapon with ammo, fallback to a weapon that can melee
        //
        bestWeapon = FindMeleeWeapon();
    }

    if (!bestWeapon || bestWeapon == controlledEnt->GetActiveWeapon(WEAPON_MAIN)) {
        return;
    }

    controlledEnt->useWeapon(bestWeapon, WEAPON_MAIN);
}

void BotController::ChoosePrimaryWeapon(void)
{
    Event event(EV_Player_PrimaryDMWeapon);
    event.AddString(G_GetBotPrimaryPreference(controlledEnt->edict));
    controlledEnt->ProcessEvent(event);
    gi.DPrintf("Bot %s selected primary weapon %s\n", controlledEnt->client->pers.netname,
               controlledEnt->client->pers.dm_primary);
}

void BotController::Spawned(void)
{
    movement.ResetRecovery();
    StopCombatCover();
    cover.nextSearch = 0;
    ClearEnemy();
    ResetObjectiveGoal();
    doorUse          = {};
    m_iCuriousTime   = 0;
    m_botCmd.buttons = 0;
}

void BotController::Think()
{
    usercmd_t  ucmd;
    usereyes_t eyeinfo;

    UpdateBotStates();
    GetUsercmd(&ucmd);
    GetEyeInfo(&eyeinfo);

    G_ClientThink(controlledEnt->edict, &ucmd, &eyeinfo);
}

void BotController::Killed(const Event& ev)
{
    Entity *attacker;

    ResetObjectiveGoal();

    // send the respawn buttons
    if (!(m_botCmd.buttons & BUTTON_ATTACKLEFT)) {
        m_botCmd.buttons |= BUTTON_ATTACKLEFT;
    } else {
        m_botCmd.buttons &= ~BUTTON_ATTACKLEFT;
    }

    m_botEyes.ofs[0]    = 0;
    m_botEyes.ofs[1]    = 0;
    m_botEyes.ofs[2]    = 0;
    m_botEyes.angles[0] = 0;
    m_botEyes.angles[1] = 0;

    attacker = ev.GetEntity(1);

    if (attacker && rand() % 5 == 0) {
        // 1/5 chance to go back to the attacker position
        m_vLastDeathPos = attacker->origin;
    } else {
        m_vLastDeathPos = vec_zero;
    }

    // Apply the bot's preference to its next spawn.
    ChoosePrimaryWeapon();

    //
    // This is useful to change nationality in Spearhead and Breakthrough
    // this allows the AI to use more weapons
    //
    Info_SetValueForKey(controlledEnt->client->pers.userinfo, "dm_playermodel", G_GetRandomAlliedPlayerModel());
    Info_SetValueForKey(controlledEnt->client->pers.userinfo, "dm_playergermanmodel", G_GetRandomGermanPlayerModel());

    G_ClientUserinfoChanged(controlledEnt->edict, controlledEnt->client->pers.userinfo);
}

void BotController::GotKill(const Event& ev)
{
    ClearEnemy();
    m_iCuriousTime = 0;

    if (g_bot_instamsg_chance->integer && level.inttime >= m_iNextTauntTime && (rand() % g_bot_instamsg_chance->integer) == 0) {
        //
        // Randomly play a taunt
        //
        Event event("dmmessage");

        event.AddInteger(0);

        if (g_protocol >= protocol_e::PROTOCOL_MOHTA_MIN) {
            event.AddString("*5" + str(1 + (rand() % 8)));
        } else {
            event.AddString("*4" + str(1 + (rand() % 9)));
        }

        controlledEnt->ProcessEvent(event);

        m_iNextTauntTime = level.inttime + g_bot_instamsg_delay->integer;
    }
}

void BotController::EventStuffText(const str& text)
{
    SendCommand(text);
}

void BotController::setControlledEntity(Player *player)
{
    controlledEnt = player;
    movement.SetControlledEntity(player);
    rotation.SetControlledEntity(player);

    delegateHandle_gotKill =
        player->delegate_gotKill.Add(std::bind(&BotController::GotKill, this, std::placeholders::_1));
    delegateHandle_killed = player->delegate_killed.Add(std::bind(&BotController::Killed, this, std::placeholders::_1));
    delegateHandle_stufftext =
        player->delegate_stufftext.Add(std::bind(&BotController::EventStuffText, this, std::placeholders::_1));
    delegateHandle_spawned     = player->delegate_spawned.Add(std::bind(&BotController::Spawned, this));
    delegateHandle_coverDamage =
        player->delegate_damage.Add(std::bind(&BotController::RecordCoverDamage, this, std::placeholders::_1));
}

Player *BotController::getControlledEntity() const
{
    return controlledEnt;
}

BotController *BotControllerManager::createController(Player *player)
{
    BotController *controller = new BotController();
    controller->setControlledEntity(player);

    controllers.AddObject(controller);

    return controller;
}

void BotControllerManager::removeController(BotController *controller)
{
    controllers.RemoveObject(controller);
    delete controller;
}

BotController *BotControllerManager::findController(Entity *ent)
{
    int i;

    for (i = 1; i <= controllers.NumObjects(); i++) {
        BotController *controller = controllers.ObjectAt(i);
        if (controller->getControlledEntity() == ent) {
            return controller;
        }
    }

    return nullptr;
}

const Container<BotController *>& BotControllerManager::getControllers() const
{
    return controllers;
}

BotControllerManager::~BotControllerManager()
{
    Cleanup();
}

void BotControllerManager::Init()
{
    BotController::Init();
}

void BotControllerManager::Cleanup()
{
    int i;

    BotController::Init();

    for (i = 1; i <= controllers.NumObjects(); i++) {
        BotController *controller = controllers.ObjectAt(i);
        delete controller;
    }

    controllers.FreeObjectList();
}

void BotControllerManager::ThinkControllers()
{
    int i;

    // Delete controllers that don't have associated player entity
    // This cannot happen unless some mods remove them
    for (i = controllers.NumObjects(); i > 0; i--) {
        BotController *controller = controllers.ObjectAt(i);
        if (!controller->getControlledEntity()) {
            gi.DPrintf(
                "Bot %d has no associated player entity. This shouldn't happen unless the entity has been removed by a "
                "script. The controller will be removed, please fix.\n",
                i
            );

            // Remove the controller, it will be recreated later to match `sv_numbots`
            delete controller;
            controllers.RemoveObjectAt(i);
        }
    }

    for (i = 1; i <= controllers.NumObjects(); i++) {
        BotController *controller = controllers.ObjectAt(i);
        controller->Think();
    }
}
