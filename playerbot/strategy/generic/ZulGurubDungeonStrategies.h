#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    class ZulGurubDungeonStrategy : public Strategy
    {
    public:
        ZulGurubDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "zulgurub"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class JeklikFightStrategy : public Strategy
    {
    public:
        JeklikFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "jeklik"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class VenoxisFightStrategy : public Strategy
    {
    public:
        VenoxisFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "venoxis"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class MarliFightStrategy : public Strategy
    {
    public:
        MarliFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "marli"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class MandokirFightStrategy : public Strategy
    {
    public:
        MandokirFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "mandokir"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class ThekalFightStrategy : public Strategy
    {
    public:
        ThekalFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "thekal"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class ArlokkFightStrategy : public Strategy
    {
    public:
        ArlokkFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "arlokk"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class JindoFightStrategy : public Strategy
    {
    public:
        JindoFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "jindo"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class HakkarFightStrategy : public Strategy
    {
    public:
        HakkarFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "hakkar"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class EdgeOfMadnessFightStrategy : public Strategy
    {
    public:
        EdgeOfMadnessFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "edge of madness"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class GahzrankaFightStrategy : public Strategy
    {
    public:
        GahzrankaFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "gahzranka"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
}
