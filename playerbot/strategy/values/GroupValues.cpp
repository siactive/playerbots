
#include "playerbot/playerbot.h"
#include "GroupValues.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/TravelMgr.h"

using namespace ai;

std::list<ObjectGuid> GroupMembersValue::Calculate()
{
    std::list<ObjectGuid> members;

    Group* group = bot->GetGroup();
    if (group)
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            if (Player* member = ref->getSource())
                members.push_back(member->GetObjectGuid());
        }
    }
    else
        members.push_back(bot->GetObjectGuid());

    return members;
}


bool IsFollowingPartyValue::Calculate()
{
    if (ai->GetGroupMaster() == bot)
        return true;

    if (ai->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) ||
        ai->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT))
        return true;

    return false;
}

bool IsNearLeaderValue::Calculate()
{
    Player* groupMaster = ai->GetGroupMaster();

    if (!groupMaster)
        return false;

    if (groupMaster == bot)
        return true;

    if (sPlayerbotAIConfig.safeTravelAndGraduation)
    {
        if (bot->GetMapId() != groupMaster->GetMapId())
            return false;

        if (std::fabs(bot->GetPositionZ() - groupMaster->GetPositionZ()) >= 25.0f)
            return false;

        float const maxDist = WorldPosition(groupMaster).HasAreaFlag(AREA_FLAG_CAPITAL)
            ? 50.0f
            : sPlayerbotAIConfig.reactDistance;
        return sServerFacade.GetDistance2d(bot, groupMaster) < maxDist;
    }

    return sServerFacade.GetDistance2d(bot, ai->GetGroupMaster()) < sPlayerbotAIConfig.reactDistance;
}

uint32 GroupBoolCountValue::Calculate()
{
    uint32 count = 0;

    for (ObjectGuid guid : AI_VALUE(std::list<ObjectGuid>, "group members"))
    {
        Player* player = sObjectMgr.GetPlayer(guid);

        if (!player)
            continue;

        if (!ai->IsSafe(player))
            continue;

        if (!player->GetPlayerbotAI())
            continue;

        if (PAI_VALUE2(bool, "and", getQualifier()))
            count++;
    }

    return count;
};

bool GroupBoolANDValue::Calculate()
{
    for (ObjectGuid guid : AI_VALUE(std::list<ObjectGuid>, "group members"))
    {
        Player* player = sObjectMgr.GetPlayer(guid);

        if (!player)
            continue;

        if (!ai->IsSafe(player))
            continue;

        if (!player->GetPlayerbotAI())
            continue;

        if (!PAI_VALUE2(bool,"and", getQualifier()))
            return false;
    }

    return true;
};

bool GroupBoolORValue::Calculate()
{
    for (ObjectGuid guid : AI_VALUE(std::list<ObjectGuid>, "group members"))
    {
        Player* player = sObjectMgr.GetPlayer(guid);

        if (!player)
            continue;

        if (!ai->IsSafe(player))
            continue;

        if (!player->GetPlayerbotAI())
            continue;

        if (PAI_VALUE2(bool, "and", getQualifier()))
            return true;
    }

    return false;
};

bool GroupReadyValue::Calculate()
{
    bool inDungeon = !WorldPosition(bot).isOverworld();

    for (ObjectGuid guid : AI_VALUE(std::list<ObjectGuid>, "group members"))
    {
        Player* member = sObjectMgr.GetPlayer(guid);

        if (!member)
            continue;

        if (inDungeon) // In dungeons all following members on this map need to be alive before continuing.
        {
            if (member->GetMapId() != bot->GetMapId())
                continue;

            PlayerbotAI* memberAi = member->GetPlayerbotAI();

            bool isFollowing = memberAi
                ? (memberAi->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) ||
                    memberAi->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT))
                : true;

            if (!member->IsAlive() && isFollowing)
                return false;
        }
        //We only wait for members that are in range otherwise we might be waiting for bots stuck in dead loops forever.
        float const readyRange = inDungeon ? 120.0f : sPlayerbotAIConfig.sightDistance;
        if (Player* groupMaster = ai->GetGroupMaster())
            if (groupMaster->GetMapId() == member->GetMapId() && sServerFacade.GetDistance2d(member, groupMaster) > readyRange)
                continue;

        bool hasAttackers = AI_VALUE_LAZY(bool, "has attackers") || AI_VALUE_LAZY(bool, "has enemy player targets") || ai->GetUnit(AI_VALUE_LAZY(ObjectGuid, "dps target"));

        //Wait for members to recover health/mana.
        if (hasAttackers && member->GetHealthPercent() < sPlayerbotAIConfig.almostFullHealth && !member->IsInCombat())
            return false;

        bool isSitting = member->getStandState() == UNIT_STAND_STATE_SIT;
        if (inDungeon && member->IsAlive() && !member->IsInCombat())
        {
            float hpPct = member->GetHealthPercent();
            if (hpPct < 75.0f || (isSitting && hpPct < 85.0f))
                return false;
        }

        if (member->GetMaxPower(POWER_MANA) == 0)
            continue;

        float manaPct = (static_cast<float>(member->GetPower(POWER_MANA)) / member->GetMaxPower(POWER_MANA)) * 100.0f;

        if (!member->IsInCombat())
        {
            if (manaPct < sPlayerbotAIConfig.mediumMana)
                return false;

            if (inDungeon && member->IsAlive() && (manaPct < 65.0f || (isSitting && manaPct < 85.0f)))
                return false;
        }
    }

    return true;
};