#include "playerbot/strategy/Action.h"
#include "ChooseTargetActions.h"
#include "MotionGenerators/MovementGenerator.h"
#include "AI/BaseAI/CreatureAI.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/strategy/generic/PullStrategy.h"
#include "playerbot/strategy/values/FreeMoveValues.h"
#include "playerbot/strategy/values/PossibleTargetsValue.h"
#include <cmath>

static bool IsPatrollingCreature(Creature const* creature)
{
    if (!creature)
        return false;
    MovementGeneratorType const cur = creature->GetMotionMaster()->GetCurrentMovementGeneratorType();
    MovementGeneratorType const def = creature->GetDefaultMovementType();
    return cur == WAYPOINT_MOTION_TYPE || cur == PATH_MOTION_TYPE ||
           def == WAYPOINT_MOTION_TYPE || def == PATH_MOTION_TYPE;
}

bool DpsAssistAction::isUseful()
{
    // if carry flag, do not start fight
    if (bot->HasAura(23333) || bot->HasAura(23335) || bot->HasAura(34976))
        return false;

    Unit* target = GetTarget();

    if (!target)
        return true;

    if (AI_VALUE(ObjectGuid, "rti target") == target->GetObjectGuid())
        return true;

    if (ai->IsStuckDroppedTarget(target->GetObjectGuid()) && sServerFacade.GetDistance2d(bot, target) > ai->GetRange("spell"))
        return false;

    return true;
}

bool DpsAssistAction::Execute(Event& event)
{
    bool const result = AttackAction::Execute(event);
    if (result && bot->GetMap() && bot->GetMap()->IsDungeon() && !bot->InBattleGround())
    {
        if (Unit* target = GetTarget())
        {
            if (ai::SquadBlackboard* squad = ai->GetSquadBlackboard())
            {
                MovementGeneratorType const mt = target->GetMotionMaster()
                    ? target->GetMotionMaster()->GetCurrentMovementGeneratorType()
                    : IDLE_MOTION_TYPE;
                bool const fleeing = !target->IsPlayer() && (target->hasUnitState(UNIT_STAT_FLEEING) ||
                    mt == FLEEING_MOTION_TYPE || mt == TIMED_FLEEING_MOTION_TYPE);
                if (fleeing)
                    squad->SetFocusTarget(target->GetObjectGuid(), 4000u);
            }
        }
    }
    return result;
}

bool TankAssistAction::Execute(Event& event)
{
    bool const result = AttackAction::Execute(event);
    if (result)
    {
        if (Unit* target = GetTarget())
        {
            if (ai::SquadBlackboard* squad = ai->GetSquadBlackboard())
            {
                if (ai->IsTank(bot) || squad->IsPrimaryTank(bot->GetObjectGuid()))
                    squad->SetFocusTarget(target->GetObjectGuid(), 4000u);
            }
        }
    }
    return result;
}

bool AttackAnythingAction::isUseful() 
{
    if (!ai->AllowActivity(GRIND_ACTIVITY)) //Bot not allowed to be active
        return false;

    if (!AI_VALUE(bool, "can move around"))
        return false;

    Unit* target = GetTarget();

    if (!target || !ai->IsSafe(target))
        return false;

    bool pinnedByOrder = ai->HasStrategy("stay", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("guard", BotState::BOT_STATE_NON_COMBAT);
    if (pinnedByOrder && target->GetDistance(bot) >= ai->GetRange("spell"))
        return false;

    if (ai->ContainsStrategy(STRATEGY_TYPE_HEAL) && !ai->HasStrategy("offdps", BotState::BOT_STATE_COMBAT))
        return false;

    bool const inDungeon = bot->GetMap() && bot->GetMap()->IsDungeon();
    if (inDungeon && bot->GetGroup())
    {
        // Prevent non-tank followers from ninja-pulling OOC dungeon packs ahead of the bot leader.
        if (Player* leader = ai->GetGroupMaster())
        {
            if (leader != bot && leader->GetPlayerbotAI() &&
                leader->GetMapId() == bot->GetMapId() && leader->IsAlive())
            {
                bool const botCanTank = PlayerbotAI::IsTank(bot, false) ||
                    (bot->GetLevel() < 50 && (bot->getClass() == CLASS_WARRIOR ||
                        (bot->getClass() == CLASS_DRUID && bot->HasSpell(5487) && !PlayerbotAI::IsHeal(bot, false)) ||
                        (bot->getClass() == CLASS_PALADIN && bot->HasSpell(25780) && !PlayerbotAI::IsHeal(bot, false))));
                bool const isTankPullerForNonTankLeader =
                    botCanTank && !PlayerbotAI::IsTank(leader, false);
                if (!isTankPullerForNonTankLeader)
                    return false;
            }
        }

        // Immediately defend a friendly dungeon NPC (e.g. WC Disciple of Naralex escort) under attack
        // without waiting for full healer mana/drink recovery or patrol holds.
        if (target->IsInCombat())
        {
            if (Unit* victim = target->GetVictim())
            {
                if (!victim->IsPlayer() && sServerFacade.IsFriendlyTo(bot, victim) &&
                    bot->IsWithinDistInMap(target, 35.0f))
                {
                    return true;
                }
            }
        }

        // Wait for party recovery (healer mana, res, health) before pulling a fresh dungeon pack.
        if (!AI_VALUE(bool, "group ready"))
            return false;

        // Briefly hold pulling a static pack if an unaggroed patrol is passing within 20y (capped at 4s w/ 15s cooldown).
        if (!bot->InBattleGround() && !bot->IsInCombat() && !target->IsInCombat())
        {
            Creature const* targetCreature = dynamic_cast<Creature const*>(target);
            if (targetCreature && !IsPatrollingCreature(targetCreature) &&
                sServerFacade.GetDistance2d(bot, target) > 12.0f)
            {
                bool patrolNear = false;
                std::list<ObjectGuid> const allNoLos = AI_VALUE(std::list<ObjectGuid>, "possible targets no los");
                for (ObjectGuid const& pGuid : allNoLos)
                {
                    if (!pGuid.IsCreature() || pGuid == target->GetObjectGuid())
                        continue;
                    Creature* c = ai->GetCreature(pGuid);
                    if (!c || !c->IsInWorld() || c->GetMapId() != bot->GetMapId() || !c->IsAlive())
                        continue;
                    if (c->IsCritter() || c->IsTotem())
                        continue;
                    if (c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PLAYER | UNIT_FLAG_SPAWNING))
                        continue;
                    if (!sServerFacade.IsHostileTo(c, bot))
                        continue;
                    bool const aggroedOnParty = c->IsInCombat() &&
                        (c->getThreatManager().getThreat(bot) > 0.0f ||
                         (c->GetVictim() && c->GetVictim()->IsControlledByPlayer()));
                    if (aggroedOnParty || !IsPatrollingCreature(c))
                        continue;
                    if (std::fabs(c->GetPositionZ() - target->GetPositionZ()) <= 8.0f &&
                        sServerFacade.GetDistance2d(target, c) <= 20.0f)
                    {
                        patrolNear = true;
                        break;
                    }
                }

                if (!patrolNear)
                {
                    patrolHoldStart = 0;
                    patrolHoldTargetGuid.Clear();
                }
                else
                {
                    time_t const now = time(nullptr);
                    if (now >= patrolHoldCooldownUntil)
                    {
                        if (patrolHoldStart == 0 || patrolHoldTargetGuid != target->GetObjectGuid())
                        {
                            patrolHoldStart = now;
                            patrolHoldTargetGuid = target->GetObjectGuid();
                            return false;
                        }
                        if (now - patrolHoldStart < 4)
                            return false;

                        patrolHoldStart = 0;
                        patrolHoldTargetGuid.Clear();
                        patrolHoldCooldownUntil = now + 15;
                    }
                }
            }
        }

        // Actively pull hostile packs blocking our corridor toward the boss even while travelTarget is > 60y away.
        if (!target->IsPlayer() && target->CanAttackOnSight(bot) &&
            fabs(bot->GetPositionZ() - target->GetPositionZ()) < 8.0f &&
            sServerFacade.IsDistanceLessOrEqualThan(sServerFacade.GetDistance2d(bot, target), 28.0f))
            return true;
    }

    if(!target->IsPlayer() && bot->isInFront(target,target->GetAttackDistance(bot)*1.5f, M_PI_F*0.5f) && target->CanAttackOnSight(bot) && target->GetLevel() < bot->GetLevel() + 3.0) //Attack before being attacked.
        return true;

    if (AI_VALUE(bool, "travel target traveling") && CanFreeMoveValue::CanFreeMoveTo(ai, *AI_VALUE(TravelTarget*,"travel target")->GetPosition()) &&
        sServerFacade.IsDistanceGreaterThan(AI_VALUE2(float, "distance", "travel target"), sPlayerbotAIConfig.sightDistance)) 
        return false;

    return true;
}

bool ai::AttackAnythingAction::isPossible()
{
    return AttackAction::isPossible() && GetTarget();
}

bool ai::AttackAnythingAction::Execute(Event& event)
{
    Unit* grindTarget = GetTarget();
    if (grindTarget)
    {
        if (!bot->IsInCombat() && bot->GetMap() && bot->GetMap()->IsDungeon())
        {
            if (ai::SquadBlackboard* squad = ai->GetSquadBlackboard())
            {
                if (ai->IsTank(bot) || squad->IsPrimaryTank(bot->GetObjectGuid()))
                    squad->RecordClearedBreadcrumb(bot->GetMapId(), bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
            }
        }

        std::string grindName = grindTarget->GetName();
        if (!grindName.empty())
        {
            if (ai->HasStrategy("pull", BotState::BOT_STATE_COMBAT))
            {
                if (PullStrategy* strategy = PullStrategy::Get(ai))
                {
                    if (strategy->CanDoPullAction(grindTarget) && (bot->getClass() == CLASS_DRUID || bot->getClass() == CLASS_PALADIN || AI_VALUE2(uint32, "item count", "ammo")))
                    {
                        sPlayerbotAIConfig.logEvent(ai, "AttackAnythingAction", grindName, std::to_string(grindTarget->GetEntry()));
                        Event pullEvent("attack anything", grindTarget->GetObjectGuid());
                        if (ai->DoSpecificAction("pull my target", pullEvent, true))
                        {
                            return true;
                        }
                    }
                }
            }
        }
    }

    bool result = AttackAction::Execute(event);
    if (result)
    {
        if (grindTarget)
        {
            std::string grindName = grindTarget->GetName();
            if (!grindName.empty())
            {
                sPlayerbotAIConfig.logEvent(ai, "AttackAnythingAction", grindName, std::to_string(grindTarget->GetEntry()));
                context->GetValue<ObjectGuid>("attack target")->Set(grindTarget->GetObjectGuid());
                ai->StopMoving();
            }
            if (ai::SquadBlackboard* squad = ai->GetSquadBlackboard())
            {
                if (ai->IsTank(bot) || squad->IsPrimaryTank(bot->GetObjectGuid()))
                    squad->SetFocusTarget(grindTarget->GetObjectGuid(), 6000u);
            }
        }
    }

    return result;
}

bool AttackEnemyPlayerAction::isUseful()
{
    if (sPlayerbotAIConfig.IsInPvpProhibitedZone(sServerFacade.GetAreaId(bot)))
        return false;

    if (sPlayerbotAIConfig.pvpTacticsOverhaul && bot->InBattleGround())
    {
        if (bot->HasAura(23333) || bot->HasAura(23335) || bot->HasAura(34976))
            return false;

        if (bot->GetBattleGroundTypeId() == BATTLEGROUND_WS)
        {
            std::list<ObjectGuid> const gos = AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los");
            for (ObjectGuid const& guid : gos)
            {
                GameObject* go = ai->GetGameObject(guid);
                if (!go || !sServerFacade.isSpawned(go) || go->IsInUse() || go->GetGoState() != GO_STATE_READY)
                    continue;

                uint32 const entry = go->GetEntry();
                bool const clickableFlag =
                    (entry == 179785 || entry == 179786) ||
                    (bot->GetTeam() == ALLIANCE && entry == 179831) ||
                    (bot->GetTeam() == HORDE && entry == 179830);
                if (clickableFlag && bot->IsWithinDistInMap(go, 15.0f))
                    return false;
            }
        }
    }

    return true;
}

bool AttackEnemyFlagCarrierAction::isUseful()
{
    if (bot->HasAura(23333) || bot->HasAura(23335) || bot->HasAura(34976))
        return false;

    Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "enemy flag carrier"));
    return target && sServerFacade.IsAlive(target) &&
           (target->HasAura(23333) || target->HasAura(23335) || target->HasAura(34976)) &&
           sServerFacade.IsDistanceLessOrEqualThan(sServerFacade.GetDistance2d(bot, target), 75.0f);
}

bool SelectNewTargetAction::Execute(Event& event)
{
    Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (target && sServerFacade.UnitIsDead(target))
    {
        // Save the dead target for later looting
        ObjectGuid guid = target->GetObjectGuid();
        if (guid)
        {
            AI_VALUE(LootObjectStack*, "available loot")->Add(guid);
        }

        if (bot->GetMap() && bot->GetMap()->IsDungeon() && !target->IsPlayer())
        {
            if (TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target"))
                travelTarget->RefreshDungeonProgressTimer();
        }
    }

    // Clear the target variables
    ObjectGuid attackTarget = AI_VALUE(ObjectGuid, "attack target");
    std::list<ObjectGuid> possible = AI_VALUE(std::list<ObjectGuid>, "possible targets no los");
    if (attackTarget && find(possible.begin(), possible.end(), attackTarget) == possible.end())
    {
        SET_AI_VALUE(ObjectGuid, "attack target", ObjectGuid());
    }
    ObjectGuid pullTarget = AI_VALUE(ObjectGuid, "pull target");
    if (pullTarget)
    {
        Unit* pullUnit = ai->GetUnit(pullTarget);
        if (!pullUnit || PossibleTargetsValue::IsHiddenFrom(pullUnit, bot))
            SET_AI_VALUE(ObjectGuid, "pull target", ObjectGuid());
    }

    // Save the old target and clear the current target
    if(target)
    {
        SET_AI_VALUE(ObjectGuid, "old target", target->GetObjectGuid());
        SET_AI_VALUE(ObjectGuid, "current target", ObjectGuid());
    }
    
    // Stop attacking
    bot->SetSelectionGuid(ObjectGuid());
    ai->InterruptSpell();
    bot->AttackStop();
    if (bot->GetMotionMaster() && bot->GetMotionMaster()->GetCurrentMovementGeneratorType() == CHASE_MOTION_TYPE)
    {
        ai->StopMoving();
    }
    // Stop pet attacking without overwriting an explicit COMMAND_STAY order
    Pet* pet = bot->GetPet();
    if (pet)
    {
        UnitAI* creatureAI = ((Creature*)pet)->AI();
        if (creatureAI)
        {
            CharmInfo* charmInfo = pet->GetCharmInfo();
            if (charmInfo && charmInfo->HasCommandState(COMMAND_STAY))
            {
                if (!creatureAI->GetCombatScriptStatus())
                    pet->AttackStop(true, true);
            }
            else
            {
                // Send pet action packet
                const ObjectGuid& petGuid = pet->GetObjectGuid();
                const ObjectGuid& targetGuid = ObjectGuid();
                const uint8 flag = ACT_COMMAND;
                const uint32 spellId = COMMAND_FOLLOW;
                const uint32 command = (flag << 24) | spellId;

                WorldPacket data(CMSG_PET_ACTION);
                data << petGuid;
                data << command;
                data << targetGuid;
                bot->GetSession()->HandlePetAction(data);
            }
        }
    }

    bool moreAttackers = false;
    // Check if there is any enemy targets available to attack
    if (AI_VALUE(bool, "has attackers"))
    {
        if (ai->HasStrategy("pvp", BotState::BOT_STATE_COMBAT) ||
            ai->HasStrategy("duel", BotState::BOT_STATE_COMBAT))
        {
            // Check if there is an enemy player nearby
            if (AI_VALUE(bool, "has enemy player targets"))
            {
                moreAttackers = true;
                return ai->DoSpecificAction("attack enemy player", event, true);
            }
        }

        // Let the dps/tank assist pick a target to attack
        if (ai->HasStrategy("dps assist", BotState::BOT_STATE_NON_COMBAT))
        {
            moreAttackers = true;
            return ai->DoSpecificAction("dps assist", event, true);
        }
        else if (ai->HasStrategy("tank assist", BotState::BOT_STATE_NON_COMBAT))
        {
            moreAttackers = true;
            return ai->DoSpecificAction("tank assist", event, true);
        }
    }

    return false;
}