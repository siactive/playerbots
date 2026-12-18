#pragma once
#include "ChooseTravelTargetAction.h"
#include "playerbot/strategy/values/BudgetValues.h"
#include "playerbot/ServerFacade.h"

namespace ai
{
    class TravelTarget;

    class BuyPetitionAction : public Action 
    {
    public:
        BuyPetitionAction(PlayerbotAI* ai) : Action(ai, "buy petition") {}
        virtual bool Execute(Event& event) override;
        virtual bool isUseful() override;
        static bool canBuyPetition(Player* bot);
    };

    class PetitionOfferAction : public Action 
    {
    public:
        PetitionOfferAction(PlayerbotAI* ai, std::string name = "petition offer") : Action(ai, name) {}
        virtual bool Execute(Event& event) override;
        virtual bool isUseful() override { return sPlayerbotAIConfig.randomBotFormGuild && !bot->GetGuildId(); };
        static bool DestroyInvalidGuildCharters(Player* bot, PlayerbotAI* ai);
    };

    class PetitionOfferNearbyAction : public PetitionOfferAction 
    {
    public:
        PetitionOfferNearbyAction(PlayerbotAI* ai) : PetitionOfferAction(ai, "petition offer nearby") {}
        virtual bool Execute(Event& event) override;
        virtual bool isUseful() override
        {
            if (!bot->HasItemCount(5863, 1))
                return false;

            // Allow guilded bots holding an orphaned guild charter to enter Execute() once
            // so DestroyInvalidGuildCharters() cleans it up safely on the map thread.
            if (bot->GetGuildId())
                return true;

            return sPlayerbotAIConfig.randomBotFormGuild && AI_VALUE(uint8, "petition signs") < sWorld.getConfig(CONFIG_UINT32_MIN_PETITION_SIGNS);
        }
    };

    class PetitionTurnInAction : public ChooseTravelTargetAction 
    {
    public:
        PetitionTurnInAction(PlayerbotAI* ai) : ChooseTravelTargetAction(ai, "turn in petition") {}
        virtual bool Execute(Event& event) override;
        virtual bool isUseful() override;
    };

    class BuyTabardAction : public ChooseTravelTargetAction 
    {
    public:
        BuyTabardAction(PlayerbotAI* ai) : ChooseTravelTargetAction(ai, "buy tabard") {}
        virtual bool Execute(Event& event) override;
        virtual bool isUseful() override;
    };
}
