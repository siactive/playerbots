
#include "playerbot/playerbot.h"
#include "FollowActions.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/values/Formations.h"
#include "playerbot/strategy/values/FreeMoveValues.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/CapitalDungeonLfmMgr.h"
#include "playerbot/LootObjectStack.h"
#include <cmath>

using namespace ai;

bool FollowAction::Execute(Event& event)
{
    bool moved = false;
    Unit* followTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "follow target"));
    Formation* formation = AI_VALUE(Formation*, "formation");

    // Phase 1 exterior rally fallback when the leader is mid-teleport, on a taxi, or on another map.
    ExteriorRallyState rallyState;
    bool isRaidRally = false;
    bool const inDungeon = bot->GetMap() && bot->GetMap()->IsDungeon();
    bool hasPhase1Rally = !inDungeon && bot->IsAlive() &&
        bot->GetGroup() && !bot->GetGroup()->IsLeader(bot->GetObjectGuid()) &&
        CapitalDungeonLfmMgr::GetActiveExteriorRallyState(bot, rallyState, isRaidRally) &&
        !rallyState.rallyComplete && rallyState.rallyPos;
    if (hasPhase1Rally && followTarget && followTarget->GetMapId() == rallyState.targetMapId)
        hasPhase1Rally = false;

    if (hasPhase1Rally)
    {
        bool const leaderUnavailable = !followTarget ||
            followTarget->GetTypeId() != TYPEID_PLAYER ||
            static_cast<Player*>(followTarget)->IsBeingTeleported() ||
            followTarget->IsTaxiFlying();
        if (leaderUnavailable)
        {
            WorldPosition const botPos(bot);
            bool const atRally = (botPos.getMapId() == rallyState.rallyPos.getMapId() &&
                std::fabs(botPos.getZ() - rallyState.rallyPos.getZ()) < 12.0f &&
                botPos.sqDistance2d(rallyState.rallyPos) < (24.0f * 24.0f));
            if (atRally)
                return false;

            float rx = rallyState.rallyPos.getX();
            float ry = rallyState.rallyPos.getY();
            float rz = rallyState.rallyPos.getZ();
            if (botPos.getMapId() == rallyState.rallyPos.getMapId() &&
                botPos.sqDistance2d(rallyState.rallyPos) < (40.0f * 40.0f))
            {
                float const scatterAngle = float(bot->GetGUIDLow() % 360) * (M_PI_F / 180.0f);
                float const scatterDist = 3.5f + float((bot->GetGUIDLow() / 7) % 3);
                WorldPosition scatterPos(rallyState.rallyPos.getMapId(), rx + std::cos(scatterAngle) * scatterDist, ry + std::sin(scatterAngle) * scatterDist, rz);
                if (scatterPos.ClosestCorrectPoint(4.0f, 6.0f, bot->GetInstanceId()) &&
                    MoveTo(scatterPos.getMapId(), scatterPos.getX(), scatterPos.getY(), scatterPos.getZ()))
                    return true;
            }
            if (MoveTo(rallyState.rallyPos.getMapId(), rx, ry, rz))
                return true;
            if (!bot->IsInCombat())
                ai->SetActionDuration(3000);
            return false;
        }
    }

    if (ai->IsSafe(followTarget))
    {
        if (formation)
        {
            WorldLocation loc = formation->GetLocation();
            if (!Formation::IsNullLocation(loc) && loc.mapid != -1)
            {
                moved = Follow(followTarget, formation->GetOffset(), formation->GetAngle());
            }
        }
    }
    else
        moved = Follow(followTarget, 0, 0);

    return moved;
}

bool FollowAction::isUseful()
{
    if (!ai->CanMove())
        return false;

    float distance = 0;
    Unit* followTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "follow target"));
    Formation* formation = AI_VALUE(Formation*, "formation");

    bool const inDungeon = bot->GetMap() && bot->GetMap()->IsDungeon();
    ExteriorRallyState rallyState;
    bool isRaidRally = false;
    bool hasPhase1Rally = !inDungeon && bot->IsAlive() && !bot->IsTaxiFlying() &&
        bot->GetGroup() && !bot->GetGroup()->IsLeader(bot->GetObjectGuid()) &&
        CapitalDungeonLfmMgr::GetActiveExteriorRallyState(bot, rallyState, isRaidRally) &&
        !rallyState.rallyComplete && rallyState.rallyPos;
    if (hasPhase1Rally && followTarget && followTarget->GetMapId() == rallyState.targetMapId)
        hasPhase1Rally = false;

    if (hasPhase1Rally)
    {
        WorldPosition const botPos(bot);
        bool const atRally = (botPos.getMapId() == rallyState.rallyPos.getMapId() &&
            std::fabs(botPos.getZ() - rallyState.rallyPos.getZ()) < 12.0f &&
            botPos.sqDistance2d(rallyState.rallyPos) < (24.0f * 24.0f));
        bool const leaderNear = (followTarget && followTarget->IsInWorld() &&
            !followTarget->IsTaxiFlying() &&
            !(followTarget->GetTypeId() == TYPEID_PLAYER && static_cast<Player*>(followTarget)->IsBeingTeleported()) &&
            followTarget->GetMapId() == bot->GetMapId() &&
            std::fabs(bot->GetPositionZ() - followTarget->GetPositionZ()) < 20.0f &&
            sServerFacade.GetDistance2d(bot, followTarget) <= 50.0f);

        // Early arrivals stand guard at the rally point (allowing buffing/drinking/defending) until leader arrives.
        if (atRally && !leaderNear)
            return false;

        // Travel in parallel toward rallyPos even while the leader is airborne on a taxi or mid-teleport.
        if (!atRally && !leaderNear)
            return true;
    }

    bool const hasActiveLfmFollow = !inDungeon && bot->GetGroup() && !bot->GetGroup()->IsLeader(bot->GetObjectGuid()) &&
        (hasPhase1Rally ||
         sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot) ||
         sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot));

    if (!hasActiveLfmFollow && followTarget && followTarget->IsPlayer() && followTarget->GetMapId() == bot->GetMapId())
    {
        if (AI_VALUE(GuidPosition, "rpg target") && CanFreeMoveValue::CanFreeMoveTo(ai, AI_VALUE(GuidPosition, "rpg target")))
        {
            return false;
        }
    }

    if (followTarget)
    {
        bool taxiFollowBlocked = false;
        if (followTarget->IsTaxiFlying())
        {
            bool const sameMapFlightSpline = (followTarget->GetTypeId() == TYPEID_PLAYER &&
                followTarget->GetMapId() == bot->GetMapId() &&
                followTarget->GetMotionMaster()->GetCurrentMovementGeneratorType() == TAXI_MOTION_TYPE &&
                !static_cast<Player*>(followTarget)->GetTaxiPathSpline().empty());
            taxiFollowBlocked = !(hasPhase1Rally || sameMapFlightSpline);
        }
        if (taxiFollowBlocked || !CanDeadFollow(followTarget) || followTarget->GetGUIDLow() == bot->GetGUIDLow())
        {
            return false;
        }
    }

    bool use3d = inDungeon;
#ifndef MANGOSBOT_ZERO
    use3d = use3d || bot->IsFreeFlying() || bot->IsFlying() || bot->IsSwimming();
#endif

    float targetZ = bot->GetPositionZ();
    if (followTarget)
    {
        targetZ = followTarget->GetPositionZ();
        distance = use3d ? sServerFacade.GetDistance(bot, followTarget) : sServerFacade.GetDistance2d(bot, followTarget);
    }
    else
    {
        WorldLocation loc = formation->GetLocation();
        if (Formation::IsNullLocation(loc) || bot->GetMapId() != loc.mapid)
        {
            return false;
        }
        targetZ = loc.coord_z;
        distance = use3d ? sServerFacade.GetDistance(bot, loc.coord_x, loc.coord_y, loc.coord_z) : sServerFacade.GetDistance2d(bot, loc.coord_x, loc.coord_y);
    }

    if ((inDungeon && fabs(bot->GetPositionZ() - targetZ) > 8.0f) ||
        fabs(bot->GetPositionZ() - targetZ) > 25.0f)
    {
        return true;
    }

    if (sServerFacade.IsDistanceGreaterThan(distance, sPlayerbotAIConfig.sightDistance))
    {
        return true;
    }

    // maybe jump is faster?
    if (ai->HasStrategy("follow jump", BotState::BOT_STATE_NON_COMBAT) && ai->AllowActivity())
    {
        return true;
    }

    if (followTarget && sServerFacade.GetChaseTarget(bot) && sServerFacade.GetChaseTarget(bot)->GetObjectGuid() == followTarget->GetObjectGuid() && formation->GetAngle() == sServerFacade.GetChaseAngle(bot) && formation->GetOffset() == sServerFacade.GetChaseOffset(bot))
    {
        return false;
    }

    return true;
}

bool FollowAction::CanDeadFollow(Unit* target)
{
    //Move to corpse when dead and player is alive or not a ghost.
    if (!sServerFacade.IsAlive(bot) && (sServerFacade.IsAlive(target) || !target->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_GHOST)))
    {
        return false;
    }
    
    return true;
}

bool StopFollowAction::isUseful()
{
    if (bot->GetMotionMaster()->GetCurrentMovementGeneratorType() != FOLLOW_MOTION_TYPE)
        return false;

    if (sServerFacade.GetChaseTarget(bot) && !sServerFacade.GetChaseTarget(bot)->IsPlayer() && sServerFacade.GetChaseTarget(bot)->IsMoving())
        return false;

    return true;
}

bool FleeToMasterAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    Unit* fTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "master target"));
    bool canFollow = Follow(fTarget);
    if (!canFollow)
    {
        //SetDuration(5000);
        return false;
    }

    WorldPosition targetPos(fTarget);
    WorldPosition bosPos(bot);
    float distance = bosPos.fDist(targetPos);


    uint32 scale = 5;
    if (bot->GetGroup() && bot->GetGroup()->GetMembersCount() > 5)
        scale = bot->GetGroup()->GetMembersCount();
        

    if (distance > sPlayerbotAIConfig.reactDistance && bot->IsInCombat())
    {
        if (!urand(0, scale))
            ai->TellPlayerNoFacing(requester, "I'm heading to your location but I'm in combat", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
            //ai->TellPlayer(BOT_TEXT("wait_travel_combat"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
    }
    else if (distance < sPlayerbotAIConfig.reactDistance * 3)
    {
        if (!urand(0, scale))
            ai->TellPlayerNoFacing(requester, BOT_TEXT("wait_travel_close"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
    }
    else if (distance < 1000)
    {
        if (!urand(0, scale*4))
            ai->TellPlayerNoFacing(requester, BOT_TEXT("wait_travel_medium"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
    }
    else
        if (!urand(0, scale*6))
            ai->TellPlayerNoFacing(requester, BOT_TEXT("wait_travel_medium"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
           
    SetDuration(3000U);
    return true;
}

bool FleeToMasterAction::isUseful()
{
    if (!ai->CanMove())
        return false;

    if (!ai->GetGroupMaster())
        return false;

    if (ai->GetGroupMaster() == bot)
        return false;

    Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));

    if (target && ai->GetGroupMaster()->HasTarget(target->GetObjectGuid()))
        return false;

    if (!(ai->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) ||
      ai->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT)))
        return false;

    Unit* fTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "master target"));
    
    if (!CanDeadFollow(fTarget))
        return false;

    if (fTarget && fTarget->IsPlayer())
    {
        if (AI_VALUE(GuidPosition, "rpg target") && CanFreeMoveValue::CanFreeMoveTo(ai, AI_VALUE(GuidPosition, "rpg target")))
            return false;
    }

    LootObject loot = AI_VALUE(LootObject, "loot target");
    if (loot.IsLootPossible(bot))
        return false;

    return true;
}

