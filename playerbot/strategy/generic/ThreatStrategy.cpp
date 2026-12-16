
#include "playerbot/playerbot.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "ThreatStrategy.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/strategy/actions/GenericSpellActions.h"

using namespace ai;

float ThreatMultiplier::GetValue(Action* action)
{
    if (action == NULL || action->getThreatType() == ActionThreatType::ACTION_THREAT_NONE || action->getThreatType() == ActionThreatType::ACTION_THREAT_LOW)
        return 1.0f;

    if (!AI_VALUE(bool, "group"))
        return 1.0f;

    // Safe Option B: never throttle tanks, healers, healing spells, open-world groups, or tankless pulls.
    if (ai->IsTank(bot) || ai->IsHeal(bot) || dynamic_cast<CastHealingSpellAction*>(action))
        return 1.0f;

    Map* map = bot->GetMap();
    if (!map || (!map->IsDungeon() && !map->IsRaid()))
        return 1.0f;

    Group* group = bot->GetGroup();
    bool hasLivingTankInCombat = false;
    if (group)
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !member->IsInWorld() || member->GetMapId() != bot->GetMapId())
                continue;

            if (sServerFacade.IsAlive(member) && member->IsInCombat() && ai->IsTank(member))
            {
                hasLivingTankInCombat = true;
                break;
            }
        }
    }

    if (!hasLivingTankInCombat)
        return 1.0f;

    if (action->getThreatType() == ActionThreatType::ACTION_THREAT_AOE)
    {
        uint8 threat = AI_VALUE2(uint8, "threat", "aoe");
        if (threat >= 50)
            return 0.0f;
    }    
    

    if (!ai::IsInParallelBotSense() && ai->HasStrategy("debug threat", BotState::BOT_STATE_COMBAT))
    {
        if (ai->GetMaster())
        {
            if (AI_VALUE2(bool, "trigger active", "high threat"))
            {
                ai->GetMaster()->GetSession()->SendPlaySpellVisual(ai->GetBot()->GetObjectGuid(), 6372);
            }
            else if (AI_VALUE2(bool, "trigger active", "medium threat"))
            {
                ai->GetMaster()->GetSession()->SendPlaySpellVisual(ai->GetBot()->GetObjectGuid(), 5036);
            }
        }
    }

    if (AI_VALUE2(bool, "trigger active", "high threat"))
        return 0.0;

    return 1.0f;
}

void ThreatStrategy::InitCombatMultipliers(std::list<Multiplier*> &multipliers)
{
    multipliers.push_back(new ThreatMultiplier(ai));
}
