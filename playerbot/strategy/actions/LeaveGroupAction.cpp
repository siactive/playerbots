
#include "playerbot/playerbot.h"
#include "LeaveGroupAction.h"
#include "playerbot/CapitalDungeonLfmMgr.h"
#include "playerbot/TravelMgr.h"

namespace ai
{
	bool LeaveGroupAction::Leave(Player* player) 
    {
        if (!player)
            return false;

        Group* group = bot->GetGroup();

        if (ai->HasActivePlayerMaster() && player != bot && player != ai->GetMaster() && player->GetSession() && player->GetSession()->GetSecurity() < SEC_MODERATOR)
            return false;

        bool aiMaster = (ai->GetMaster() && ai->GetMaster()->GetPlayerbotAI());

        ai->TellPlayer(player, BOT_TEXT("goodbye"), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_TALK, false);

        bool freeBot = sRandomPlayerbotMgr.IsFreeBot(bot);

        bool shouldStay = freeBot && bot->GetGroup() && player == bot;

        if (!shouldStay)
        {
            if (group)
                sPlayerbotAIConfig.logEvent(ai, "LeaveGroupAction", group->GetLeaderName(), std::to_string(group->GetMembersCount()-1));

            WorldPacket p;
            std::string member = bot->GetName();
            p << uint32(PARTY_OP_LEAVE) << member << uint32(0);
            bot->GetSession()->HandleGroupDisbandOpcode(p);
            ai->ReleaseGoalLeaseByKind(GoalKind::DungeonLfm);
            ai->ReleaseGoalLeaseByKind(GoalKind::RaidLfm);
            if (ai->HasRealPlayerMaster() && ai->GetMaster()->GetObjectGuid() != player->GetObjectGuid())
                bot->Whisper("I left my group", LANG_UNIVERSAL, player->GetObjectGuid());
        }

        if (freeBot)
        {
            bot->GetPlayerbotAI()->SetMaster(nullptr);
        }        

        if(!aiMaster)
            ai->ResetStrategies();
        ai->Reset();

        return true;
	}

    bool LeaveFarAwayAction::isUseful()
    {
        if (bot->InBattleGround())
            return false;

        if (!sPlayerbotAIConfig.safeTravelAndGraduation && bot->InBattleGroundQueue())
            return false;

        if (!bot->GetGroup())
            return false;      

        Player* groupMaster = ai->GetGroupMaster();

        if (!groupMaster)
            return false;

        if (ai->HasActivePlayerMaster())
            return false;

        for (GroupReference* gref = bot->GetGroup()->GetFirstMember(); gref; gref = gref->next())
        {
            Player* member = gref->getSource();
            if (!ai->IsSafe(member))
            {
                if (!sPlayerbotAIConfig.safeTravelAndGraduation || !member || member->isRealPlayer())
                    return false;
            }
        }

        if (!sPlayerbotAIConfig.randomBotGroupNearby)
            return true;

        uint32 dCount = AI_VALUE(uint32, "death count");

        if (ai->HasRealPlayerMaster() && !sRandomPlayerbotMgr.IsRandomBot(bot))
            return false;

        MapEntry const* masterMapEntry = sMapStore.LookupEntry(groupMaster->GetMapId());
        bool const inDungeon = (bot->GetMap() && bot->GetMap()->IsDungeon()) ||
            (masterMapEntry && masterMapEntry->IsDungeon());

        bool const hasActiveDungeonRun = sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
            (sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot) ||
             sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(groupMaster));

        bool const hasActiveRaidRun = sPlayerbotAIConfig.capitalRaidLfmEnabled &&
            (sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot) ||
             sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(groupMaster));

        if (hasActiveRaidRun &&
            (sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().IsWithinStagingGrace(bot) ||
             sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().IsWithinStagingGrace(groupMaster)))
            return false;

        bool const inDungeonOrRun = inDungeon || hasActiveDungeonRun || hasActiveRaidRun;

        if (ai->GetGrouperType() == GrouperType::SOLO && !inDungeonOrRun &&
            ai->GetActiveGoalTier() < GoalTier::DungeonOrRaid)
            return true;

        if (dCount > (hasActiveRaidRun ? 12u : 9u))
            return true;

        uint32 const deathLeaveThreshold = hasActiveRaidRun ? 12 : (inDungeonOrRun ? 8 : 4);
        if (dCount > deathLeaveThreshold && !ai->HasRealPlayerMaster())
            return true;

        if (bot->GetGuildId() == groupMaster->GetGuildId())
        {
            if (bot->GetLevel() > groupMaster->GetLevel() + 5)
            {
                if(AI_VALUE(bool, "should get money"))
                    return false;
            }
        }

        int32 const maxLevelSpread = (sPlayerbotAIConfig.safeTravelAndGraduation && !inDungeonOrRun && !ai->HasRealPlayerMaster()) ? 4 : 6;
        if (abs(int32(groupMaster->GetLevel()) - int32(bot->GetLevel())) > maxLevelSpread)
            return true;

        if (sPlayerbotAIConfig.safeTravelAndGraduation && !ai->HasRealPlayerMaster() && !ai->IsGroupLeader())
        {
            if (!AI_VALUE(bool, "near leader"))
            {
                if (auto* nearLeaderVal = MEM_AI_VALUE(bool, "near leader"))
                {
                    uint32 const sepSec = nearLeaderVal->LastChangeDelay();
                    if (!inDungeonOrRun)
                    {
                        if ((bot->GetMapId() != groupMaster->GetMapId() && sepSec > 60) || sepSec > 120)
                            return true;
                    }
                    else if (masterMapEntry && masterMapEntry->IsDungeon() &&
                             bot->GetMapId() != groupMaster->GetMapId() &&
                             sepSec > 480)
                    {
                        return true;
                    }
                    else if (!inDungeon && hasActiveDungeonRun && !hasActiveRaidRun &&
                             !(masterMapEntry && masterMapEntry->IsDungeon()) &&
                             !bot->GetTransport() &&
                             bot->GetMapId() != groupMaster->GetMapId() &&
                             sepSec > 240)
                    {
                        ExteriorRallyState rallyState;
                        bool isRaidRally = false;
                        bool const atRally = CapitalDungeonLfmMgr::GetActiveExteriorRallyState(bot, rallyState, isRaidRally) &&
                            rallyState.rallyPos &&
                            bot->GetMapId() == rallyState.rallyPos.getMapId() &&
                            WorldPosition(bot).sqDistance2d(rallyState.rallyPos) < (35.0f * 35.0f);
                        if (!atRally)
                            return true;
                    }
                }
            }
        }

        uint32 const idleXpLimit = sPlayerbotAIConfig.safeTravelAndGraduation ? (8 * MINUTE) : (15 * MINUTE);
        if (!inDungeonOrRun && bot->GetLevel() < DEFAULT_MAX_LEVEL &&
            MEM_AI_VALUE(uint32, "experience")->LastChangeDelay() > idleXpLimit &&
            MEM_AI_VALUE(uint32, "honor")->LastChangeDelay() > idleXpLimit)
        {
            bool hasDungeonOrBossTravelTarget = false;
            if (ai->IsSafe(groupMaster))
            {
                if (PlayerbotAI* masterAi = groupMaster->GetPlayerbotAI())
                {
                    if (AiObjectContext* masterContext = masterAi->GetAiObjectContext())
                    {
                        if (TravelTarget* masterTarget = masterContext->GetValue<TravelTarget*>("travel target")->Get())
                        {
                            if (masterTarget->IsActive())
                            {
                                TravelDestination* dest = masterTarget->GetDestination();
                                WorldPosition* pos = masterTarget->GetPosition();
                                if ((dest && (dest->GetPurpose() == TravelDestinationPurpose::Boss || dynamic_cast<BossTravelDestination*>(dest) != nullptr)) ||
                                    (pos && !pos->isOverworld()))
                                {
                                    hasDungeonOrBossTravelTarget = true;
                                }
                            }
                        }
                    }
                }
            }

            if (!hasDungeonOrBossTravelTarget)
                return true;
        }

        return false;
    }
}