
#include "playerbot/playerbot.h"
#include "KiteStrategy.h"

using namespace ai;

void KiteStrategy::InitCombatTriggers(std::list<TriggerNode*> &triggers)
{
    triggers.push_back(new TriggerNode(
        "has aggro",
        NextAction::array(0, new NextAction("runaway", static_cast<float>(ACTION_MOVE + 4)), NULL)));
}
