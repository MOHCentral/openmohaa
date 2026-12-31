/*
===========================================================================
Copyright (C) 2026 the OpenMoHAA team

This file is part of OpenMoHAA source code.

OpenMoHAA source code is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by the Free
Software Foundation; either version 2 of the License, or (at your option) any
later version.
===========================================================================
*/

#include "g_local.h"
#include "playerbot.h"
#include "scriptslave.h"
#include "trigger.h"
#include "../script/scriptvariable.h"

#include <algorithm>

namespace
{

    constexpr int searchInterval = 500;
    constexpr int retryDelay     = 5000;
    constexpr int aimGracePeriod = 1500;
    constexpr int useSettleTime  = 250;

    bool ObjectivesEnabled()
    {
        static cvar_t *enabled = gi.Cvar_Get("g_bot_objectives", "0", 0);
        return enabled->integer != 0;
    }

    bool ObjectiveDebug()
    {
        static cvar_t *debug = gi.Cvar_Get("g_bot_objectives_debug", "0", 0);
        return debug->integer != 0;
    }

    teamtype_t GetPlantingTeam()
    {
        const const_str team = dmManager.GetBombPlantTeam();
        if (team == STRING_ALLIES) {
            return TEAM_ALLIES;
        }
        if (team == STRING_AXIS) {
            return TEAM_AXIS;
        }
        return TEAM_NONE;
    }

    bool IsBombModel(const Entity& bomb)
    {
        const char *model = bomb.getModel();
        if (!model) {
            return false;
        }

        const char *name = strrchr(model, '/');
        name             = name ? name + 1 : model;
        if (const char *separator = strrchr(name, '\\')) {
            name = separator + 1;
        }

        return !Q_stricmp(name, "pulse_explosive.tik") || !Q_stricmp(name, "explosive.tik");
    }

    bool IsEligibleBomb(Entity *bomb, bool planting)
    {
        if (!bomb || !bomb->edict->inuse || bomb->hidden() || !bomb->isSubclassOf(ScriptModel) || !IsBombModel(*bomb)) {
            return false;
        }

        const ScriptVariable *exploded = bomb->Vars()->GetVariable("exploded");
        if (exploded && exploded->IsNumeric() && exploded->intValue() != 0) {
            return false;
        }

        const ScriptVariable *live    = bomb->Vars()->GetVariable("live");
        const bool            planted = live && live->IsNumeric() && live->intValue() == 1;
        return planting ? !planted : planted;
    }

    str BombTriggerName(Entity *bomb)
    {
        const ScriptVariable *name = bomb->Vars()->GetVariable("trigger_name");
        return name && name->IsString() ? name->stringValue() : str();
    }

    bool IsUseTrigger(Entity *trigger)
    {
        return trigger && trigger->edict->inuse && trigger->isSubclassOf(TriggerUse) && trigger->TargetName().length();
    }

    float BombSetting(const char *name, float fallback)
    {
        const ScriptVariable *value = level.Vars()->GetVariable(name);
        return value && value->IsNumeric() ? value->floatValue() : fallback;
    }

} // namespace

void BotController::InitState_Objective(botfunc_t *func)
{
    func->CheckCondition = &BotController::CheckCondition_Objective;
    func->ThinkState     = &BotController::State_Objective;
}

void BotController::ClearObjectiveGoal()
{
    if (objective.requestedPath && !m_iAttackTime) {
        movement.ClearMove();
    }

    ReleaseObjectiveUse();
    objective.bomb          = nullptr;
    objective.trigger       = nullptr;
    objective.readyAt       = 0;
    objective.requestedPath = false;
    objective.wantsUse      = false;
    objective.nextSearch    = level.inttime + searchInterval;
}

void BotController::ResetObjectiveGoal()
{
    if (objective.team == TEAM_NONE) {
        return;
    }

    ClearObjectiveGoal();
    objective.retries.clear();
    objective.team         = TEAM_NONE;
    objective.plantingTeam = TEAM_NONE;
    objective.nextSearch   = 0;
}

bool BotController::CheckCondition_Objective()
{
    objective.wantsUse = false;

    if (!ObjectivesEnabled() || g_gametype->integer != GT_OBJECTIVE || !dmManager.RoundActive()) {
        ResetObjectiveGoal();
        return false;
    }

    const teamtype_t team         = controlledEnt->GetTeam();
    const teamtype_t plantingTeam = GetPlantingTeam();
    if (team != objective.team || plantingTeam != objective.plantingTeam) {
        ResetObjectiveGoal();
        objective.team         = team;
        objective.plantingTeam = plantingTeam;
    }

    if (plantingTeam == TEAM_NONE || (team != TEAM_ALLIES && team != TEAM_AXIS)) {
        return false;
    }

    if (m_iAttackTime) {
        // The attack state owns movement until combat ends.
        objective.readyAt       = 0;
        objective.requestedPath = false;
        return false;
    }

    const bool planting = team == plantingTeam;
    if (IsEligibleBomb(objective.bomb, planting) && IsUseTrigger(objective.trigger)
        && objective.trigger->TargetName() == BombTriggerName(objective.bomb)) {
        return true;
    }

    if (objective.bomb || objective.trigger || objective.requestedPath || objective.holdingUse) {
        ClearObjectiveGoal();
    }

    if (level.inttime >= objective.nextSearch) {
        FindObjectiveGoal(planting);
    }
    return objective.bomb;
}

void BotController::FindObjectiveGoal(bool planting)
{
    objective.nextSearch = level.inttime + searchInterval;
    auto& retries        = objective.retries;
    retries.erase(
        std::remove_if(
            retries.begin(),
            retries.end(),
            [](const ObjectiveGoal::Retry& retry) { return !retry.bomb || level.inttime >= retry.until; }
        ),
        retries.end()
    );

    float bestDistance = 0;
    for (Entity *bomb = G_NextEntity(nullptr); bomb; bomb = G_NextEntity(bomb)) {
        if (!IsEligibleBomb(bomb, planting)) {
            continue;
        }

        if (std::any_of(
                retries.begin(), retries.end(), [bomb](const ObjectiveGoal::Retry& retry) { return retry.bomb == bomb; }
            )) {
            continue;
        }

        const str name    = BombTriggerName(bomb);
        Entity   *trigger = G_FindTarget(nullptr, name.c_str());
        if (!IsUseTrigger(trigger)) {
            continue;
        }

        const float distance = (trigger->origin - controlledEnt->origin).lengthSquared();
        if (!objective.bomb || distance < bestDistance) {
            objective.bomb    = bomb;
            objective.trigger = trigger;
            bestDistance      = distance;
        }
    }

    if (objective.bomb && ObjectiveDebug()) {
        gi.Printf(
            "bot objective: %s %s %s (%.0f units away)\n",
            controlledEnt->client->pers.netname,
            planting ? "plant" : "defuse",
            objective.bomb->TargetName().c_str(),
            sqrt(bestDistance)
        );
    }
}

void BotController::RetryObjectiveGoal()
{
    objective.retries.push_back({objective.bomb, level.inttime + retryDelay});
    ClearObjectiveGoal();
}

void BotController::State_Objective()
{
    Entity *bomb    = objective.bomb;
    Entity *trigger = objective.trigger;

    m_botCmd.buttons &= ~(BUTTON_ATTACKLEFT | BUTTON_ATTACKRIGHT);

    if (objective.holdingUse && level.inttime >= objective.holdUntil) {
        if (ObjectiveDebug()) {
            gi.Printf(
                "bot objective: %s use timed out at %s\n",
                controlledEnt->client->pers.netname,
                bomb->TargetName().c_str()
            );
        }
        RetryObjectiveGoal();
        return;
    }

    const float useDistance = BombSetting("bomb_use_distance", 128);
    const bool  nearSite    = !controlledEnt->GetLadder()
                       && (bomb->centroid - controlledEnt->centroid).lengthXYSquared() <= Square(useDistance);
    if (nearSite) {
        rotation.AimAt(bomb->centroid);
        // Use must hit the trigger on the initial press. The stock script then
        // checks the player's sight and held button until the action finishes.
        const float useFov = BombSetting("bombusefov", 30);
        if (controlledEnt->CanSee(bomb, useFov, useDistance, false)
            && (objective.holdingUse || controlledEnt->canUse(trigger, true))) {
            movement.ClearMove();
            m_botCmd.upmove         = 0;
            objective.requestedPath = false;
            // Let movement and aim settle before pressing Use. A press while
            // still turning can fail the map script's sight check, and holding
            // the button afterwards does not produce another trigger event.
            if (!objective.readyAt) {
                objective.readyAt = level.inttime + useSettleTime;
            }
            objective.wantsUse = level.inttime >= objective.readyAt;
            return;
        }
    }

    objective.readyAt = 0;
    if (!objective.requestedPath || (objective.destination - trigger->origin).lengthSquared() > Square(32)) {
        objective.destination = trigger->origin;
        movement.MoveTo(objective.destination);
        objective.requestedPath   = true;
        objective.waitForAimUntil = level.inttime + aimGracePeriod;
    }

    if (movement.IsMoving()) {
        objective.waitForAimUntil = level.inttime + aimGracePeriod;
        if (!nearSite) {
            AimAtAimNode();
        }
    } else if (!nearSite || level.inttime >= objective.waitForAimUntil) {
        if (ObjectiveDebug()) {
            gi.Printf(
                "bot objective: %s could not reach %s\n",
                controlledEnt->client->pers.netname,
                bomb->TargetName().c_str()
            );
        }
        RetryObjectiveGoal();
    }
}

bool BotController::ApplyObjectiveUse(bool wasHoldingUse)
{
    if (!objective.wantsUse) {
        ReleaseObjectiveUse();
        // Keep the release in this command even if there is another usable object.
        return wasHoldingUse;
    }

    if (!objective.holdingUse) {
        if (wasHoldingUse || (m_botCmd.buttons & BUTTON_USE)) {
            // Release an earlier door or ladder press before starting a new use.
            m_botCmd.buttons &= ~BUTTON_USE;
            return true;
        }

        const bool  planting = objective.team == objective.plantingTeam;
        const float duration = planting ? BombSetting("bomb_set_time", 50) : BombSetting("bomb_defuse_time", 60);
        // Retry if the trigger never accepted the press. Allow for script timer
        // rounding to a server frame and give the stock interaction time to finish.
        objective.holdUntil =
            level.inttime + static_cast<int>(Q_clamp_float(duration, 1, 6000) * (100 + 1000 * level.frametime)) + 2000;
        objective.holdingUse = true;
        if (ObjectiveDebug()) {
            gi.Printf(
                "bot objective: %s use %s\n", controlledEnt->client->pers.netname, objective.bomb->TargetName().c_str()
            );
        }
    }

    m_botCmd.buttons |= BUTTON_USE;
    return true;
}

void BotController::ReleaseObjectiveUse()
{
    if (!objective.holdingUse) {
        return;
    }

    objective.holdingUse = false;
    m_botCmd.buttons &= ~BUTTON_USE;
    if (ObjectiveDebug()) {
        gi.Printf("bot objective: %s released use\n", controlledEnt->client->pers.netname);
    }
}
