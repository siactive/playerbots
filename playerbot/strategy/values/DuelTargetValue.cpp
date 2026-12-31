
#include "playerbot/playerbot.h"
#include "DuelTargetValue.h"
#include "PossibleTargetsValue.h"

using namespace ai;

ObjectGuid DuelTargetValue::Calculate()
{
    if (bot->duel)
    {
        Player* player = bot->duel->opponent;
        if (player && !PossibleTargetsValue::IsHiddenFrom(player, bot))
            return player->GetObjectGuid();
    }
    
    return ObjectGuid();
}
