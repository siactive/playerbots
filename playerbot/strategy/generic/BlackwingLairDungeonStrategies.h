#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    class BlackwingLairDungeonStrategy : public Strategy
    {
    public:
        BlackwingLairDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "blackwing lair"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyAdded(BotState state) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class SuppressionRoomStrategy : public Strategy
    {
    public:
        SuppressionRoomStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "suppression room"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
        void InitNonCombatMultipliers(std::list<Multiplier*>& multipliers) override;
        void OnStrategyAdded(BotState state) override;
    };

    class RazorgoreFightStrategy : public Strategy
    {
    public:
        RazorgoreFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "razorgore"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class VaelastraszFightStrategy : public Strategy
    {
    public:
        VaelastraszFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "vaelastrasz"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class BroodlordFightStrategy : public Strategy
    {
    public:
        BroodlordFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "broodlord"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class FiremawFightStrategy : public Strategy
    {
    public:
        FiremawFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "firemaw"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class EbonrocFightStrategy : public Strategy
    {
    public:
        EbonrocFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "ebonroc"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class FlamegorFightStrategy : public Strategy
    {
    public:
        FlamegorFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "flamegor"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class ChromaggusFightStrategy : public Strategy
    {
    public:
        ChromaggusFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "chromaggus"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class NefarianFightStrategy : public Strategy
    {
    public:
        NefarianFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "nefarian"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };
}
