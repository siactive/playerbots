
#include "playerbot/playerbot.h"
#include "AoeHealValues.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"

using namespace ai;

uint8 AoeHealValue::Calculate()
{
    Group* group = bot->GetGroup();
    if (!group)
    	return 0;

    float range = 0;
    if (qualifier == "low")
    	range = sPlayerbotAIConfig.lowHealth;
    else if (qualifier == "medium")
    	range = sPlayerbotAIConfig.mediumHealth;
    else if (qualifier == "critical")
    	range = sPlayerbotAIConfig.criticalHealth;

    uint8 count = 0;
    std::vector<Player*> injured;
    uint8 botClass = bot->getClass();
    float maxRange = (botClass == CLASS_SHAMAN) ? 40.0f : (botClass == CLASS_DRUID ? 20.0f : 30.0f);
    bool sameSubgroupOnly = (botClass == CLASS_PRIEST || botClass == CLASS_DRUID);

    Group::MemberSlotList const& groupSlot = group->GetMemberSlots();
    for (Group::member_citerator itr = groupSlot.begin(); itr != groupSlot.end(); itr++)
    {
        Player* player = sObjectMgr.GetPlayer(itr->guid);
        if (!player || !sServerFacade.IsAlive(player) || player->GetMapId() != bot->GetMapId() ||
            sServerFacade.GetDistance2d(bot, player) > maxRange)
            continue;

        if (sameSubgroupOnly && !bot->IsInGroup(player, true))
            continue;

        if (player->GetHealthPercent() <= range)
        {
            count++;
            injured.push_back(player);
        }
    }

#ifdef MANGOSBOT_ZERO
    // Chain Heal only jumps ~12.5y between allies; require a real cluster before firing
    if (botClass == CLASS_SHAMAN && injured.size() >= 2)
    {
        uint8 bestCluster = 1;
        for (Player* anchor : injured)
        {
            uint8 localCount = 0;
            for (Player* other : injured)
            {
                if (sServerFacade.GetDistance2d(anchor, other) <= 15.0f)
                    ++localCount;
            }
            if (localCount > bestCluster)
                bestCluster = localCount;
        }
        return bestCluster;
    }
#endif

    return count;
}

