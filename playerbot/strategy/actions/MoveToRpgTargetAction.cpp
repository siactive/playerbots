
#include "playerbot/playerbot.h"
#include "MoveToRpgTargetAction.h"
#include "ChooseRpgTargetAction.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/LootObjectStack.h"
#include "playerbot/strategy/values/PossibleRpgTargetsValue.h"
#include "playerbot/strategy/values/PossibleTargetsValue.h"
#include "playerbot/strategy/values/FreeMoveValues.h"
#include "playerbot/TravelMgr.h"

using namespace ai;

bool MoveToRpgTargetAction::Execute(Event& event)
{
    GuidPosition guidP = AI_VALUE(GuidPosition, "rpg target");
    Unit* unit = ai->GetUnit(guidP);
    GameObject* go = ai->GetGameObject(guidP);
    Player* player = guidP.GetPlayer();

    WorldObject* wo;
    if (unit)
    {
        if (PossibleTargetsValue::IsHiddenFrom(unit, bot))
        {
            RESET_AI_VALUE(GuidPosition, "rpg target");
            ai->StopMoving();
            return false;
        }
        wo = unit;
    }
    else if(go)
        wo = go;
    else
        return false;

    if (sPlayerbotAIConfig.safeTravelAndGraduation && bot->GetGroup() && !ai->IsGroupLeader())
    {
        Player* leader = ai->GetGroupMaster();
        if (leader && leader != bot && ai->IsSafe(leader) && leader->GetPlayerbotAI())
        {
            Player* player = leader;
            if (TravelTarget* leaderTarget = PAI_VALUE(TravelTarget*, "travel target"))
                if (leaderTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_READY || leaderTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL)
                    return false;
        }
    }

    if (guidP.IsPlayer())
    {
        Player* player = guidP.GetPlayer();

        if (player && ai->IsSafe(player) && player->GetPlayerbotAI())
        {
            GuidPosition guidPP = PAI_VALUE(GuidPosition, "rpg target");

            if (guidPP.IsPlayer())
            {
                AI_VALUE(std::set<ObjectGuid>&,"ignore rpg target").insert(AI_VALUE(GuidPosition, "rpg target"));

                RESET_AI_VALUE(GuidPosition, "rpg target");

                if (ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
                {
                    ai->TellPlayerNoFacing(GetMaster(), "Rpg player target is targeting me. Drop target");
                }
                return false;
            }
        }
    }

    if (unit && unit->IsMoving() && !urand(0, 20) && guidP.sqDistance2d(bot) < INTERACTION_DISTANCE * INTERACTION_DISTANCE * 2)
    {
        AI_VALUE(std::set<ObjectGuid>&,"ignore rpg target").insert(AI_VALUE(GuidPosition, "rpg target"));

        RESET_AI_VALUE(GuidPosition,"rpg target");

        if (ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
        {
            ai->TellPlayerNoFacing(GetMaster(), "Rpg target is moving. Random drop target.");
        }
        return false;
    }

    if (!CanFreeMoveValue::CanFreeMoveTo(ai, wo))
    {
        AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target").insert(AI_VALUE(GuidPosition, "rpg target"));

        RESET_AI_VALUE(GuidPosition, "rpg target");

        if (ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
        {
            ai->TellPlayerNoFacing(GetMaster(), "Rpg target is far from mater. Random drop target.");
        }
        return false;
    }

    if (guidP.distance(bot) > sPlayerbotAIConfig.reactDistance * 2)
    {
        AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target").insert(AI_VALUE(GuidPosition, "rpg target"));

        RESET_AI_VALUE(GuidPosition, "rpg target");

        if (ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
        {
            ai->TellPlayerNoFacing(GetMaster(), "Rpg target is beyond react distance. Drop target");
        }
        return false;
    }

    if (guidP.IsGameObject() && guidP.sqDistance2d(bot) < INTERACTION_DISTANCE * INTERACTION_DISTANCE && guidP.distance(bot) > INTERACTION_DISTANCE * 1.5 && !urand(0, 5))
    {
        AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target").insert(AI_VALUE(GuidPosition, "rpg target"));

        RESET_AI_VALUE(GuidPosition, "rpg target");

        if (ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
        {
            ai->TellPlayerNoFacing(GetMaster(), "Under/above object drop rpg target");
        }
        return false;
    }

    if (!ai->GetTownErrandPlan().IsActive() && !urand(0, 50))
    {
        AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target").insert(AI_VALUE(GuidPosition, "rpg target"));

        RESET_AI_VALUE(GuidPosition, "rpg target");

        if (ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
        {
            ai->TellPlayerNoFacing(GetMaster(), "Random drop rpg target");
        }
        return false;
    }

    float x = wo->GetPositionX();
    float y = wo->GetPositionY();
    float z = wo->GetPositionZ();
    uint32 mapId = wo->GetMapId();

    if (ai->HasStrategy("debug move", BotState::BOT_STATE_NON_COMBAT))
    {
        std::string name = chat->formatWorldobject(wo);

        ai->Poi(x, y, name);
    }
	
	if (sPlayerbotAIConfig.RandombotsWalkingRPG)
        if (!bot->GetTerrain()->IsOutdoors(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ()))
            bot->m_movementInfo.AddMovementFlag(MOVEFLAG_WALK_MODE);

    float angle;
    float distance = 1.0f;
    
    if (bot->IsWithinLOS(x, y, z, true))
    {
        if (!unit || !unit->IsMoving())
            angle = wo->GetAngle(bot) + (M_PI * irand(-25, 25) / 100.0); //Closest 45 degrees towards the target
        else if (!unit->HasInArc(bot))
            angle = wo->GetOrientation() + (M_PI * irand(-10, 10) / 100.0); //20 degrees infront of target (leading it's movement)
        else
            angle = wo->GetAngle(bot); //Current approuch angle.

        if (guidP.sqDistance2d(bot) < INTERACTION_DISTANCE * INTERACTION_DISTANCE)
            distance = std::min(1.0f, sqrt(guidP.sqDistance2d(bot)) / INTERACTION_DISTANCE); //Stay at this distance.
        else if(unit || !urand(0, 5)) //Stay futher away from npc's and sometimes gameobjects (for large hitbox objects).
            distance = frand(0.5, 1);
        else
            distance = frand(0, 0.5);
    }
    else
        angle = 2 * M_PI * urand(0, 100) / 100.0; //A circle around the target.

    if (guidP.IsGameObject())
    {
        if (GameObject* go = ai->GetGameObject(guidP))
        {
            bool const isWideSpellFocus = (sPlayerbotAIConfig.livingEconomyOverhaul || sPlayerbotAIConfig.endgameEconomyAndResistance) &&
                go->GetGOInfo() && go->GetGOInfo()->type == GAMEOBJECT_TYPE_SPELL_FOCUS &&
                go->GetGOInfo()->spellFocus.dist > INTERACTION_DISTANCE;
            if (!isWideSpellFocus)
                distance = frand(0.15f, 0.45f);
        }
    }
    else if (unit && !guidP.IsPlayer())
    {
        distance = frand(0.20f, 0.55f);
    }

    x += cos(angle) * INTERACTION_DISTANCE * distance;
    y += sin(angle) * INTERACTION_DISTANCE * distance;

    WorldPosition movePos(mapId, x, y, z);
    
    if (movePos.distance(bot) < sPlayerbotAIConfig.sightDistance)
    {
        if (!movePos.ClosestCorrectPoint(5.0f, 5.0f, bot->GetInstanceId()) || std::fabs(movePos.getZ() - z) > 10.0f)
        {
            ai->TellDebug(GetMaster(), "Can not path to desired location around " + chat->formatWorldobject(guidP.GetWorldObject(bot->GetInstanceId())) + " trying again later.", "debug move");

            return false;
        }
    }

    bool couldMove;

    if (unit && !guidP.IsPlayer() && unit->IsCreature() && unit->IsMoving() && bot->GetDistance(unit) < INTERACTION_DISTANCE * 2 && unit->GetMotionMaster()->GetCurrentMovementGeneratorType() != IDLE_MOTION_TYPE)
    {
        Creature* creature = static_cast<Creature*>(unit);

        if (uint32 pauseTimer = creature->GetInteractionPauseTimer())
            creature->GetMotionMaster()->PauseWaypoints(pauseTimer);
    }
    couldMove = MoveTo(movePos.getMapId(), movePos.getX(), movePos.getY(), movePos.getZ(), false, false);

    if (!couldMove && movePos.distance(bot) > INTERACTION_DISTANCE)
    {
        AI_VALUE(std::set<ObjectGuid>&,"ignore rpg target").insert(AI_VALUE(GuidPosition, "rpg target"));

        if (ai->GetTownErrandPlan().IsActive() && ai->GetTownErrandPlan().currentTargetGuid == (ObjectGuid)guidP)
            ai->GetTownErrandPlan().currentTargetGuid.Clear();

        RESET_AI_VALUE(GuidPosition, "rpg target");

        if (ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
        {
            ai->TellPlayerNoFacing(GetMaster(), "Could not move to rpg target. Drop rpg target");
        }

        return false;
    }

    if ((ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("debug move", BotState::BOT_STATE_NON_COMBAT)) && guidP.GetWorldObject(bot->GetInstanceId()))
    {
        if (couldMove)
        {
            std::ostringstream out;
            out << "Heading to: ";
            out << chat->formatWorldobject(guidP.GetWorldObject(bot->GetInstanceId()));
            ai->TellPlayerNoFacing(GetMaster(), out);
        }
        else
        {
            std::ostringstream out;
            out << "Near: ";
            out << chat->formatWorldobject(guidP.GetWorldObject(bot->GetInstanceId()));
            ai->TellPlayerNoFacing(GetMaster(), out);
        }
    }

    return couldMove;
}

bool MoveToRpgTargetAction::isUseful()
{
    if (!MovementAction::isUseful())
        return false;

    if (!ai->CanMove())
        return false;

    GuidPosition guidP = AI_VALUE(GuidPosition, "rpg target");

    if (!guidP)
        return false;

    Unit* unit = ai->GetUnit(guidP);
    GameObject* go = unit ? nullptr : ai->GetGameObject(guidP);
    if (!unit && !go)
        return false;

    if (unit && PossibleTargetsValue::IsHiddenFrom(unit, bot))
        return false;

    if(MEM_AI_VALUE(WorldPosition, "current position")->LastChangeDelay() < 60)
        if (bot->IsMoving() && bot->GetMotionMaster() && bot->GetMotionMaster()->GetCurrentMovementGeneratorType() != FOLLOW_MOTION_TYPE)
            return false;

    bool const isUrgentNearbyArmorer = sPlayerbotAIConfig.livingEconomyOverhaul &&
        !ai->HasRealPlayerMaster() &&
        (!bot->GetGroup() || ai->IsGroupLeader()) &&
        unit && unit->IsAlive() &&
        unit->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_REPAIR) &&
        !sServerFacade.IsHostileTo(unit, bot) &&
        sServerFacade.GetDistance2d(bot, unit) <= 55.0f &&
        fabs(unit->GetPositionZ() - bot->GetPositionZ()) <= 12.0f &&
        !AI_VALUE(bool, "can fight equal") &&
        AI_VALUE(bool, "can repair");

    if (!isUrgentNearbyArmorer)
    {
        if (AI_VALUE(bool, "travel target traveling") || AI_VALUE(bool, "travel target ready"))
            return false;

        if (!ai->HasRealPlayerMaster() && (!bot->GetMap() || !bot->GetMap()->IsDungeon()) &&
            ai->GetActiveGoalTier() == ai::GoalTier::DungeonOrRaid)
            return false;

        if (!bot->GetGroup() || ai->IsGroupLeader())
        {
            if (TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target"))
            {
                TravelStatus const st = travelTarget->GetStatus();
                if (st == TravelStatus::TRAVEL_STATUS_PREPARE ||
                    st == TravelStatus::TRAVEL_STATUS_READY ||
                    st == TravelStatus::TRAVEL_STATUS_TRAVEL)
                    return false;
            }
        }
        else
        {
            Player* leader = ai->GetGroupMaster();
            if (leader && leader != bot && leader->GetMapId() != bot->GetMapId())
                return false;

            if (sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
                bot->GetMap() && !bot->GetMap()->IsDungeon() &&
                sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot))
                return false;

            if (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
                bot->GetMap() && !bot->GetMap()->IsDungeon() &&
                sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
                return false;

            if (leader && leader != bot && ai->IsSafe(leader) && leader->GetPlayerbotAI() && leader->GetPlayerbotAI()->GetAiObjectContext())
            {
                if (auto* leaderTargetVal = leader->GetPlayerbotAI()->GetAiObjectContext()->GetValue<TravelTarget*>("travel target"))
                {
                    if (TravelTarget* leaderTarget = leaderTargetVal->Get())
                    {
                        TravelStatus const st = leaderTarget->GetStatus();
                        if (st == TravelStatus::TRAVEL_STATUS_PREPARE ||
                            st == TravelStatus::TRAVEL_STATUS_READY ||
                            st == TravelStatus::TRAVEL_STATUS_TRAVEL)
                            return false;
                    }
                }
            }
        }
    }

    if (go)
    {
        float interactDist = go->GetInteractionDistance();
        if ((sPlayerbotAIConfig.livingEconomyOverhaul || sPlayerbotAIConfig.endgameEconomyAndResistance) &&
            go->GetGOInfo() && go->GetGOInfo()->type == GAMEOBJECT_TYPE_SPELL_FOCUS && go->GetGOInfo()->spellFocus.dist > 0)
        {
            interactDist = std::max(interactDist, static_cast<float>(go->GetGOInfo()->spellFocus.dist));
        }
        if (go->IsSpawned() && go->IsWithinDistInMap(bot, interactDist))
            return false;
    }
    else if (unit && !guidP.IsPlayer())
    {
        if (unit->IsWithinDistInMap(bot, INTERACTION_DISTANCE))
            return false;
    }
    else if (AI_VALUE2(float, "distance", "rpg target") < INTERACTION_DISTANCE)
        return false;

    if (!AI_VALUE(bool, "can move around"))
        return false;

    //Should the bot still loot something?
    if (AI_VALUE(bool, "has available loot"))
    {
        LootObject lootObject = AI_VALUE(LootObjectStack*, "available loot")->GetLoot(ai->GetRange("loot"));
        if (lootObject.IsLootPossible(bot))
            return false;
    }

    //Is the bot still going to loot something?
    LootObject loot = AI_VALUE(LootObject, "loot target");

    if (loot.IsLootPossible(bot))
        return false;

    return true;
}


