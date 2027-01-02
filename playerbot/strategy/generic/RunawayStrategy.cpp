
#include "playerbot/playerbot.h"
#include "RunawayStrategy.h"

using namespace ai;

void RunawayStrategy::InitCombatTriggers(std::list<TriggerNode*> &triggers)
{
    triggers.push_back(new TriggerNode(
        "enemy too close for spell",
        NextAction::array(0, new NextAction("runaway", static_cast<float>(ACTION_MOVE + 2)), NULL)));
}
