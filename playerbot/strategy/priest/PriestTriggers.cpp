
#include "playerbot/playerbot.h"
#include "PriestTriggers.h"
#include "PriestActions.h"

using namespace ai;

bool InnerFireTrigger::IsActive()
{
    Unit* target = GetTarget();
    return SpellTrigger::IsActive() && !ai->HasAura(spell, target);
}

bool ShadowformTrigger::IsActive()
{
    return !ai->HasAura("shadowform", bot);
}

bool ShadowfiendTrigger::IsActive()
{
    return BoostTrigger::IsActive() && bot->IsSpellReady(34433);
}

bool InnerFocusTrigger::IsActive()
{
    if (!BoostTrigger::IsActive() || !bot->IsSpellReady(14751))
        return false;

#ifdef MANGOSBOT_ZERO
    if (ai->ContainsStrategy(STRATEGY_TYPE_HEAL))
    {
        uint8 selfHp = AI_VALUE2(uint8, "health", "self target");
        Unit* partyTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "party member to heal"));
        uint8 partyHp = partyTarget ? uint8(partyTarget->GetHealthPercent()) : 100;
        return selfHp < sPlayerbotAIConfig.lowHealth || partyHp < sPlayerbotAIConfig.lowHealth ||
            AI_VALUE2(uint8, "aoe heal", "medium") >= 2;
    }
#endif

    return true;
}