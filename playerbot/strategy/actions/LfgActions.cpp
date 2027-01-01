
#include "playerbot/playerbot.h"
#include "Maps/BotSenseState.h"
#include "LfgActions.h"
#include "playerbot/strategy/ItemVisitors.h"
#include "playerbot/TravelMgr.h"

using namespace ai;

bool LfgJoinAction::Execute(Event& event)
{
    return JoinLFG();
}


bool LfgJoinAction::SetRoles()
{
    return true;
}

bool LfgJoinAction::JoinLFG()
{
    if (ai->GetActiveGoalTier() >= GoalTier::TownErrand)
        return false;

    if ((sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
         sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot)) ||
        (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
         sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot)))
        return false;

    //ItemCountByQuality visitor;
    //IterateItems(&visitor, ITERATE_ITEMS_IN_EQUIP);
    //bool raid = (urand(0, 100) < 50 && visitor.count[ITEM_QUALITY_EPIC] >= 5 && (bot->GetLevel() == 60 || bot->GetLevel() == 70 || bot->GetLevel() == 80));

    MeetingStoneSet stones = sWorld.GetLFGQueue().GetDungeonsForPlayer(bot);
    if (!stones.size())
        return false;

    std::vector<uint32> dungeons = sRandomPlayerbotMgr.GetLfgDungeonsCopy(bot->GetTeam());
    if (dungeons.empty())
        return false;

    std::vector<MeetingStoneInfo> selected;
    for (std::vector<uint32>::iterator i = dungeons.begin(); i != dungeons.end(); ++i)
    {
        uint32 zoneId = 0;
        uint32 dungeonId = (*i & 0xFFFF);
        zoneId = ((*i >> 16) & 0xFFFF);

        // join only if close to closest graveyard
        if (zoneId)
        {
            WorldSafeLocsEntry const* ClosestGrave = nullptr;
            ClosestGrave = sWorldSafeLocsStore.LookupEntry<WorldSafeLocsEntry>(zoneId);

            bool inCity = false;
            AreaTableEntry const* areaEntry = GetAreaEntryByAreaID(bot->GetAreaId());
            if (areaEntry)
            {
                if (areaEntry->zone)
                    areaEntry = GetAreaEntryByAreaID(areaEntry->zone);

                if (areaEntry && areaEntry->flags & AREA_FLAG_CAPITAL)
                    inCity = true;
            }

            if (ClosestGrave)
            {
                if (!(inCity || bot->GetMapId() == ClosestGrave->map_id))
                    continue;
            }
            else
                continue;
        }

        for (MeetingStoneSet::iterator i = stones.begin(); i != stones.end(); ++i)
        {
            if (i->area == dungeonId)
                selected.push_back(*i);
        }
    }

    if (!selected.size())
        return false;

    uint32 dungeon = urand(0, selected.size() - 1);
    MeetingStoneInfo stoneInfo = selected[dungeon];
    BotRoles botRoles = AiFactory::GetPlayerRoles(bot);
    std::string _botRoles;
    switch (botRoles)
    {
    case BOT_ROLE_TANK:
        _botRoles = "Tank";
        break;
    case BOT_ROLE_HEALER:
        _botRoles = "Healer";
        break;
    case BOT_ROLE_DPS:
    default:
        _botRoles = "Dps";
        break;
    }

    if (botRoles & BOT_ROLE_TANK && botRoles & BOT_ROLE_DPS)
        _botRoles = "Tank/Dps";
    /*for (MeetingStoneSet::const_iterator itr = stones.begin(); itr != stones.end(); ++itr)
    {
        auto data = *itr;

        idx.push_back(data.area);
    }

    if (idx.empty())
        return false;*/

    sLog.outDetail("Bot #%d %s:%d <%s>: uses LFG, Dungeon - %s (%s)", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName(), stoneInfo.name, _botRoles.c_str());

    sLFGMgr.AddToQueue(bot, stoneInfo.area);
    return true;
}

bool LfgRoleCheckAction::Execute(Event& event)
{
    return false;
}

bool LfgAcceptAction::Execute(Event& event)
{
    return true;
}

bool LfgLeaveAction::Execute(Event& event)
{
    // Don't leave if lfg strategy enabled
    //if (ai->HasStrategy("lfg", BotState::BOT_STATE_NON_COMBAT))
    //    return false;
    LFGPlayerQueueInfo qInfo;
    sWorld.GetLFGQueue().GetPlayerQueueInfo(&qInfo, bot->GetObjectGuid());
    AreaTableEntry const* area = GetAreaEntryByAreaID(qInfo.areaId);
    if (area)
    {
        sLog.outDetail("Bot #%d %s:%d <%s>: leaves LFG queue to %s after %u minutes", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName(), area->area_name[0], (qInfo.timeInLFG / 60000));
        sWorld.GetLFGQueue().GetMessager().AddMessage([guid = bot->GetObjectGuid()](LFGQueue* q)
        {
            q->RemovePlayerFromQueue(guid, PLAYER_CLIENT_LEAVE);
        });
    }
    return true;
}

bool LfgLeaveAction::isUseful()
{
    if (ai::IsInParallelBotSense())
        throw ai::SenseDeferredException{};
    if (!sWorld.GetLFGQueue().IsPlayerInQueue(bot->GetObjectGuid()))
        return false;
    else
    {
        bool const hasBusyGoalOrLfm =
            ai->GetActiveGoalTier() >= GoalTier::TownErrand ||
            (sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot)) ||
            (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
             sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot));
        LFGPlayerQueueInfo qInfo;
        sWorld.GetLFGQueue().GetPlayerQueueInfo(&qInfo, bot->GetObjectGuid());
        if (!(hasBusyGoalOrLfm && !ai->HasRealPlayerMaster()) &&
            qInfo.timeInLFG < (5 * MINUTE * IN_MILLISECONDS))
            return false;
    }

    if (bot->GetGroup() && !ai->IsGroupLeader())
    {
        if (sWorld.GetLFGQueue().IsPlayerInQueue(bot->GetGroup()->GetLeaderGuid()))
            return false;
    }

    if ((ai->GetMaster() && !ai->GetMaster()->GetPlayerbotAI()))
    {
        return false;
    }
    return true;
}

bool LfgTeleportAction::Execute(Event& event)
{
    return true;
}

bool LfgJoinAction::isUseful()
{
    if (!sPlayerbotAIConfig.randomBotJoinLfg)
    {
        //ai->ChangeStrategy("-lfg", BotState::BOT_STATE_NON_COMBAT);
        return false;
    }


    // don't use if active player master
    if (ai->HasRealPlayerMaster())
        return false;

    if (bot->GetGroup())
    {
        //ai->ChangeStrategy("-lfg", BotState::BOT_STATE_NON_COMBAT);
        return false;
    }

    if (bot->IsBeingTeleported())
        return false;

    if (bot->InBattleGround())
        return false;

    if (bot->InBattleGroundQueue())
        return false;

    if (bot->IsDead())
        return false;

    if (!sRandomPlayerbotMgr.IsFreeBot(bot))
        return false;

    if (ai->GetActiveGoalTier() >= GoalTier::TownErrand)
        return false;

    if ((sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
         sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot)) ||
        (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
         sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot)))
        return false;

    Map* map = bot->GetMap();
    if (map && map->Instanceable())
        return false;
    
    if (sRandomPlayerbotMgr.GetLfgDungeonsCopy(bot->GetTeam()).empty())
        return false;

    if (ai::IsInParallelBotSense())
        throw ai::SenseDeferredException{};

    if (sWorld.GetLFGQueue().IsPlayerInQueue(bot->GetObjectGuid()))
        return false;

    LfgRoles botRoles = sLFGMgr.CalculateTalentRoles(bot);

    LfgRolePriority prio = sLFGMgr.GetPriority((Classes)bot->getClass(), (LfgRoles)botRoles);
    if (prio == LFG_PRIORITY_NONE)
        return false;

    if (bot->GetGroup() && bot->GetGroup()->IsFull())
        return false;
    return true;
}
