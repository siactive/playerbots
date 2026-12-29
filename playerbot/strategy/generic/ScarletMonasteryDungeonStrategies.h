#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    class ScarletMonasteryDungeonStrategy : public Strategy
    {
    public:
        ScarletMonasteryDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scarlet monastery"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class ThalnosFightStrategy : public Strategy
    {
    public:
        ThalnosFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sm thalnos"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class LokseyFightStrategy : public Strategy
    {
    public:
        LokseyFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sm loksey"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class DoanFightStrategy : public Strategy
    {
    public:
        DoanFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sm doan"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class HerodFightStrategy : public Strategy
    {
    public:
        HerodFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sm herod"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class FairbanksFightStrategy : public Strategy
    {
    public:
        FairbanksFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sm fairbanks"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class MograineWhitemaneFightStrategy : public Strategy
    {
    public:
        MograineWhitemaneFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sm cathedral"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
}
