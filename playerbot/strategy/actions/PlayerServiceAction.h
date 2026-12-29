#pragma once

#include "playerbot/strategy/Action.h"

namespace ai
{
    class PlayerServiceAction : public Action
    {
    public:
        PlayerServiceAction(PlayerbotAI* ai, std::string name = "player service") : Action(ai, name) {}
        virtual bool Execute(Event& event) override;

        static bool IsServiceProviderOrPending(Player* bot, Player* trader);
        static bool HandleTradeBegin(Player* bot, Player* trader);
        static bool TryFulfillTradeService(Player* bot, Player* trader);
        static bool IsValidServiceTradeAccept(Player* bot, Player* trader);
        static void TickActiveServices();
        static std::string BuildTradeServiceAd(Player* bot);
        static bool TrySendTradeServiceAd(Player* bot);
    };
}
