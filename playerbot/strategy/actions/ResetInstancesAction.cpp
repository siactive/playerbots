
#include "playerbot/playerbot.h"
#include "ResetInstancesAction.h"

using namespace ai;

bool ResetInstancesAction::Execute(Event& event)
{
    // A reset writes instance maps and saves shared by all maps: the world thread resets
    if (ai->RunActionInWorldThread(getName(), event))
        return true;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    WorldPacket packet(CMSG_RESET_INSTANCES, 0);
    bot->GetSession()->HandleResetInstancesOpcode(packet);

    ai->TellPlayer(requester, "Resetting all instances", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
    return true;
}

bool ResetRaidsAction::Execute(Event& event)
{
    {
        Player::BoundInstancesMap& binds = bot->GetBoundInstances();
        for (Player::BoundInstancesMap::iterator itr = binds.begin(); itr != binds.end();)
        {
            if (itr->first != bot->GetMapId())
            {
                bot->UnbindInstance(itr);
            }
            else
            {
                ++itr;
            }
        }
    }

    return true;
}