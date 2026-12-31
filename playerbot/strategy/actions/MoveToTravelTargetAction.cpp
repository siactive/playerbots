
#include "playerbot/playerbot.h"
#include "MoveToTravelTargetAction.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/LootObjectStack.h"
#include "MotionGenerators/PathFinder.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/strategy/values/FreeMoveValues.h"
#include <cmath>
#include <iomanip>

using namespace ai;

bool MoveToTravelTargetAction::Execute(Event& event)
{
    TravelTarget* target = AI_VALUE(TravelTarget*, "travel target");

    if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_READY)
    {
        ai->TellDebug(ai->GetMaster(), "The target is ready to travel start now.", "debug travel");
        target->SetStatus(TravelStatus::TRAVEL_STATUS_TRAVEL);
    }

    target->CheckStatus();

    if (target->GetStatus() != TravelStatus::TRAVEL_STATUS_TRAVEL)
        return true;

    WorldPosition botLocation(bot);
    WorldPosition location = *target->GetPosition();

    if (botLocation.isDungeon() && ai->IsGroupLeader() && !bot->IsInCombat() && !AI_VALUE(bool, "group ready"))
    {
        uint32 const pauseMs = 2000;
        target->SetExpireIn(target->GetTimeLeft() + pauseMs);
        SetDuration(pauseMs);
        return true;
    }

    Group* group = bot->GetGroup();
    if (botLocation.isDungeon() && ai->IsGroupLeader() && !bot->IsInCombat() && group)
    {
        bool hasLaggingFollower = false;
        for (auto const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || member == bot || !member->IsInWorld() || !member->IsAlive() || member->InBattleGround())
                continue;

            if (member->GetMapId() != bot->GetMapId())
                continue;

            if (member->GetPlayerbotAI() &&
                !(member->GetPlayerbotAI()->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) ||
                  member->GetPlayerbotAI()->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT)))
                continue;

            if (botLocation.distance(WorldPosition(member)) > 25.0f)
            {
                hasLaggingFollower = true;
                break;
            }
        }

        if (hasLaggingFollower)
        {
            time_t const now = time(nullptr);
            time_t regroupStart = AI_VALUE2_EXISTS(time_t, "manual time", "dungeon regroup wait start", 0);
            if (regroupStart == 0 || (now - regroupStart) > 120)
            {
                regroupStart = now;
                SET_AI_VALUE2(time_t, "manual time", "dungeon regroup wait start", regroupStart);
            }

            if ((now - regroupStart) < 45)
            {
                uint32 const pauseMs = 2000;
                target->SetExpireIn(target->GetTimeLeft() + pauseMs);
                SetDuration(pauseMs);
                return true;
            }
        }
        else if (AI_VALUE2_EXISTS(time_t, "manual time", "dungeon regroup wait start", 0) != 0)
        {
            SET_AI_VALUE2(time_t, "manual time", "dungeon regroup wait start", 0);
        }
    }
    else if (AI_VALUE2_EXISTS(time_t, "manual time", "dungeon regroup wait start", 0) != 0)
    {
        SET_AI_VALUE2(time_t, "manual time", "dungeon regroup wait start", 0);
    }

    bool const isCapitalExit = sPlayerbotAIConfig.safeTravelAndGraduation &&
        ai->IsGroupLeader() &&
        !bot->IsInCombat() &&
        botLocation.HasAreaFlag(AREA_FLAG_CAPITAL) &&
        !location.HasAreaFlag(AREA_FLAG_CAPITAL);
    uint32 const waitRollMax = (isCapitalExit || sPlayerbotAIConfig.safeTravelAndGraduation) ? 4u : 1u;
    if (ai->IsGroupLeader() && !bot->IsInCombat() && !urand(0, waitRollMax))
    {
        float const maxWaitDist = isCapitalExit ? 200.0f
            : (sPlayerbotAIConfig.safeTravelAndGraduation ? 250.0f : (sPlayerbotAIConfig.reactDistance * 20.0f));
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot)
                continue;

            if (isCapitalExit && member->GetMapId() != bot->GetMapId())
                continue;

            if (!member->IsAlive())
                continue;

            if (!member->IsMoving())
                continue;

            if (member->GetPlayerbotAI() &&
                !(member->GetPlayerbotAI()->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) || member->GetPlayerbotAI()->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT)))
                continue;

            WorldPosition memberPos(member);
            WorldPosition targetPos = *target->GetPosition();

            float memberDistance = std::min(botLocation.distance(memberPos), location.distance(memberPos));

            if (memberDistance < 50.0f)
                continue;
            if (memberDistance > maxWaitDist)
                continue;

           // float memberAngle = botLocation.getAngleBetween(targetPos, memberPos);

           // if (botLocation.getMapId() == targetPos.getMapId() && botLocation.getMapId() == memberPos.getMapId() && memberAngle < M_PI_F / 2) //We are heading that direction anyway.
           //     continue;

            if (!urand(0, 5))
            {
                std::ostringstream out;
                if ((ai->GetMaster() && !bot->GetGroup()->IsMember(ai->GetMaster()->GetObjectGuid())) || !ai->HasActivePlayerMaster())
                    out << "Waiting a bit for ";
                else
                    out << "Please hurry up ";

                out << member->GetName();

                if (bot->GetPlayerbotAI() && !ai->HasActivePlayerMaster())
                {
                    out << " who is " << round(memberDistance) << "y away";
                    if (!memberPos.getAreaName().empty())
                        out << " in " << memberPos.getAreaName();
                }

                ai->TellPlayerNoFacing(GetMaster(), out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
            }

            // Introduce a random delay between 80% and 120% of maxWaitForMove to make waiting more natural
            uint32 randomDelay = sPlayerbotAIConfig.maxWaitForMove * (urand(80, 120) / 100.0f);
            target->SetExpireIn(target->GetTimeLeft() + randomDelay);

            SetDuration(randomDelay);

            // Occasionally face the member and perform an emote
            if (urand(0, 3) == 0) { // 25% chance to emote
                bot->SetFacingToObject(member);
                uint32 emoteChoice = urand(0, 2);
                switch (emoteChoice) {
                    case 0:
                        bot->HandleEmoteCommand(EMOTE_ONESHOT_POINT);
                        break;
                    case 1:
                        bot->HandleEmoteCommand(EMOTE_ONESHOT_TALK);
                        break;
                    case 2:
                        bot->HandleEmoteCommand(EMOTE_ONESHOT_EXCLAMATION);
                        break;
                }
            }

            return true;
        }
    }

    float x = location.getX();
    float y = location.getY();
    float z = location.getZ();
    float mapId = location.getMapId();

    if (botLocation.getMapId() == location.getMapId() && botLocation.sqDistance2d(location) < 10000.0f)
    {
        bool const isDungeonBossTarget = botLocation.isDungeon() &&
            dynamic_cast<BossTravelDestination*>(target->GetDestination()) != nullptr;
        if (!isDungeonBossTarget)
        {
            float maxDistance = target->GetDestination()->GetRadiusMin();

            float angle = 2 * M_PI * urand(0, 100) / 100.0;
            float mod = urand(50, 100) / 100.0;

            x += cos(angle) * maxDistance * mod;
            y += sin(angle) * maxDistance * mod;
        }

        if (ai->HasStrategy("debug move", BotState::BOT_STATE_NON_COMBAT))
        {
            std::ostringstream out;
            out << "Moving to ";
            out << target->GetDestination()->GetTitle();
            if (!(*target->GetPosition() == WorldPosition()))
            {
                out << " at " << uint32(target->GetPosition()->distance(bot)) << "y";
            }
            if (target->GetStatus() != TravelStatus::TRAVEL_STATUS_EXPIRED)
                out << " for " << (target->GetTimeLeft() / 1000) << "s";
            if (target->GetRetryCount(true))
                out << " (move retry: " << target->GetRetryCount(true) << ")";
            else if (target->GetRetryCount(false))
                out << " (retry: " << target->GetRetryCount(false) << ")";
            ai->TellPlayerNoFacing(GetMaster(), out);
        }
    }

    bool canMove = MoveTo(mapId, x, y, z, false, false);

    if (!canMove)
    {
        target->IncRetry(true);

        if (target->IsMaxRetry(true))
        {
            ai->TellDebug(ai->GetMaster(), "The target is cooling down because we failed to move to it a few times in a row.", "debug travel");
            target->SetStatus(TravelStatus::TRAVEL_STATUS_COOLDOWN);      
            target->SetForced(false);
        }
    }
    else
        target->DecRetry(true);

    if (ai->HasStrategy("debug move", BotState::BOT_STATE_NON_COMBAT))
    {
        WorldPosition* pos = target->GetPosition();
        GuidPosition* guidP = dynamic_cast<GuidPosition*>(pos);

        std::string name = (guidP && guidP->GetWorldObject(bot->GetInstanceId())) ? chat->formatWorldobject(guidP->GetWorldObject(bot->GetInstanceId())) : "travel target";

        if (mapId == bot->GetMapId())
        {
            ai->Poi(x, y, name);
        }
        else
        {
            LastMovement& lastMove = *context->GetValue<LastMovement&>("last movement");
            if (!lastMove.lastPath.empty() && lastMove.lastPath.getBack().distance(location) < 20.0f)
            {
                for (auto& p : lastMove.lastPath.getPointPath())
                {
                    if (p.getMapId() == bot->GetMapId())
                        ai->Poi(p.getX(), p.getY(), name);
                }
            }
        }
    }
     
    return canMove;
}

bool MoveToTravelTargetAction::isUseful()
{
    if (!ai->AllowActivity(TRAVEL_ACTIVITY))
        return false;

    if (!AI_VALUE(bool, "travel target traveling") && AI_VALUE(TravelTarget*, "travel target")->GetStatus() != TravelStatus::TRAVEL_STATUS_READY)
        return false;

    if (bot->IsTaxiFlying())
        return false;

    if (MEM_AI_VALUE(WorldPosition, "current position")->LastChangeDelay() < 10)
#ifndef MANGOSBOT_ZERO
        if (bot->IsMovingIgnoreFlying())
            return false;
#else
        if (bot->IsMoving())
            return false;
#endif

    if (!AI_VALUE(bool, "can move around"))
        return false;

    TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");

    if (ai->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT))
    {
        auto conditions = travelTarget->GetConditions();
        for (auto& cond : conditions)
        {
            if (cond == "should travel named::guild order")
                return false;
        }
    }

    if (bot->GetGroup() && !bot->GetGroup()->IsLeader(bot->GetObjectGuid()))
        if (ai->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) ||
            (sPlayerbotAIConfig.safeTravelAndGraduation && ai->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT)) ||
            ai->HasStrategy("stay", BotState::BOT_STATE_NON_COMBAT) ||
            ai->HasStrategy("guard", BotState::BOT_STATE_NON_COMBAT))
            if (!travelTarget->IsForced())
                return false;

    WorldPosition travelPos(*travelTarget->GetPosition());

    if (bot->GetGroup() && bot->GetGroup()->IsLeader(bot->GetObjectGuid()) &&
        travelPos && travelPos.getMapEntry() && travelPos.isDungeon())
    {
        Group* group = bot->GetGroup();
        time_t const now = time(nullptr);
        bool const botInTargetDungeon = bot->GetMap() && bot->GetMap()->IsDungeon() && bot->GetMapId() == travelPos.getMapId();

        if (!botInTargetDungeon)
        {
            if (AI_VALUE2_EXISTS(time_t, "manual time", "dungeon entry wait start", 0) != 0)
                SET_AI_VALUE2(time_t, "manual time", "dungeon entry wait start", 0);

            WorldPosition portalFrom;
            float distToPortal2d = FLT_MAX;
            bool const hasDirectPortal = sTravelMgr.FindNearestMapPortal(bot, travelPos.getMapId(), portalFrom, distToPortal2d);
            float const portalDeltaZ = hasDirectPortal ? std::fabs(bot->GetPositionZ() - portalFrom.getZ()) : FLT_MAX;
            if (hasDirectPortal && distToPortal2d < 45.0f && portalDeltaZ < 12.0f)
            {
                uint32 aliveEligible = 0;
                uint32 rallied = 0;
                for (auto const& slot : group->GetMemberSlots())
                {
                    Player* m = sObjectMgr.GetPlayer(slot.guid);
                    if (!m || !m->IsInWorld() || !m->IsAlive() || m->InBattleGround())
                        continue;

                    ++aliveEligible;
                    if (m == bot)
                    {
                        ++rallied;
                        continue;
                    }

                    if (m->GetMapId() == bot->GetMapId() &&
                        std::fabs(m->GetPositionZ() - bot->GetPositionZ()) < 25.0f)
                    {
                        float const dx = m->GetPositionX() - bot->GetPositionX();
                        float const dy = m->GetPositionY() - bot->GetPositionY();
                        if ((dx * dx + dy * dy) < (50.0f * 50.0f))
                            ++rallied;
                    }
                }

                if (rallied < aliveEligible)
                {
                    time_t rallyStart = AI_VALUE2_EXISTS(time_t, "manual time", "portal rally start", 0);
                    if (rallyStart == 0 || (now - rallyStart) > 600)
                    {
                        rallyStart = now;
                        SET_AI_VALUE2(time_t, "manual time", "portal rally start", rallyStart);
                    }

                    // Party: 180s for full party, 300s hard cap (4/5 rallied).
                    // Raid: 300s for full raid, 420s hard cap (min(aliveEligible, minZoneIn) rallied).
                    time_t const elapsed = now - rallyStart;
                    if (group->IsRaidGroup())
                    {
                        uint32 const minZoneIn = sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().GetMinZoneInForMap(travelPos.getMapId());
                        uint32 const targetRally = std::min<uint32>(aliveEligible, minZoneIn);
                        if (elapsed < 300)
                            return false;
                        if (elapsed < 420 && rallied < targetRally)
                            return false;
                    }
                    else
                    {
                        if (elapsed < 180)
                            return false;
                        if (elapsed < 300 && rallied < 4)
                            return false;
                    }
                }
                else if (AI_VALUE2_EXISTS(time_t, "manual time", "portal rally start", 0) != 0)
                {
                    SET_AI_VALUE2(time_t, "manual time", "portal rally start", 0);
                }
            }
            else if ((!hasDirectPortal || distToPortal2d > 60.0f || portalDeltaZ > 18.0f) &&
                AI_VALUE2_EXISTS(time_t, "manual time", "portal rally start", 0) != 0)
            {
                SET_AI_VALUE2(time_t, "manual time", "portal rally start", 0);
            }
        }
        else
        {
            if (AI_VALUE2_EXISTS(time_t, "manual time", "portal rally start", 0) != 0)
                SET_AI_VALUE2(time_t, "manual time", "portal rally start", 0);

            if (travelPos.distance(bot) > 40.0f)
            {
                bool hasOutsideAliveFollower = false;
                for (auto const& slot : group->GetMemberSlots())
                {
                    Player* m = sObjectMgr.GetPlayer(slot.guid);
                    if (!m || m == bot || m->InBattleGround())
                        continue;

                    if (m->IsBeingTeleported())
                    {
                        hasOutsideAliveFollower = true;
                        break;
                    }

                    if (!m->IsInWorld() || !m->IsAlive())
                        continue;

                    if (m->GetMapId() != bot->GetMapId())
                    {
                        hasOutsideAliveFollower = true;
                        break;
                    }
                }

                if (hasOutsideAliveFollower)
                {
                    time_t entryWaitStart = AI_VALUE2_EXISTS(time_t, "manual time", "dungeon entry wait start", 0);
                    if (entryWaitStart == 0)
                    {
                        entryWaitStart = now;
                        SET_AI_VALUE2(time_t, "manual time", "dungeon entry wait start", entryWaitStart);
                    }

                    if ((now - entryWaitStart) < 45)
                        return false;
                }
                else if (AI_VALUE2_EXISTS(time_t, "manual time", "dungeon entry wait start", 0) != 0)
                {
                    SET_AI_VALUE2(time_t, "manual time", "dungeon entry wait start", 0);
                }
            }
        }
    }
     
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

    if (!travelTarget->IsForced())
        if (!CanFreeMoveValue::CanFreeMoveTo(ai, *travelTarget->GetPosition()))
            return false;

    return true;
}

