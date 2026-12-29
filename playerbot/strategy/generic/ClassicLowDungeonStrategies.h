#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    // 5 Per-Dungeon Coordinator Strategies (Classic Low-Tier 5-Man Dungeons)
    class RagefireChasmDungeonStrategy : public Strategy
    {
    public:
        RagefireChasmDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "ragefire chasm"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class DeadminesDungeonStrategy : public Strategy
    {
    public:
        DeadminesDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "deadmines"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class WailingCavernsDungeonStrategy : public Strategy
    {
    public:
        WailingCavernsDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "wailing caverns"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class StockadeDungeonStrategy : public Strategy
    {
    public:
        StockadeDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "stockade"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class RazorfenKraulDungeonStrategy : public Strategy
    {
    public:
        RazorfenKraulDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "razorfen kraul"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    // 1. Ragefire Chasm (Map 389)
    class RfcTaragamanOggleflintFightStrategy : public Strategy
    {
    public:
        RfcTaragamanOggleflintFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rfc taragaman"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class RfcJergoshBazzalanFightStrategy : public Strategy
    {
    public:
        RfcJergoshBazzalanFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rfc jergosh"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 2. The Deadmines (Map 36)
    class DeadmRhahkzorGilnidFightStrategy : public Strategy
    {
    public:
        DeadmRhahkzorGilnidFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "deadm rhahkzor"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class DeadmSneedFightStrategy : public Strategy
    {
    public:
        DeadmSneedFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "deadm sneed"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class DeadmSmiteFightStrategy : public Strategy
    {
    public:
        DeadmSmiteFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "deadm smite"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class DeadmGreenskinCookieFightStrategy : public Strategy
    {
    public:
        DeadmGreenskinCookieFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "deadm greenskin"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class DeadmVanCleefFightStrategy : public Strategy
    {
    public:
        DeadmVanCleefFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "deadm vancleef"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 3. Wailing Caverns (Map 43)
    class WcFanglordsFightStrategy : public Strategy
    {
    public:
        WcFanglordsFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "wc fanglords"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class WcVerdanSkumKreshFightStrategy : public Strategy
    {
    public:
        WcVerdanSkumKreshFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "wc verdan"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class WcMutanusFightStrategy : public Strategy
    {
    public:
        WcMutanusFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "wc mutanus"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 4. The Stockade (Map 34)
    class StockTargorrKamBruegalFightStrategy : public Strategy
    {
    public:
        StockTargorrKamBruegalFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "stock targorr"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class StockHamhockFightStrategy : public Strategy
    {
    public:
        StockHamhockFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "stock hamhock"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class StockBazilDextrenFightStrategy : public Strategy
    {
    public:
        StockBazilDextrenFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "stock bazil"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 5. Razorfen Kraul (Map 47)
    class RfkRoogugHalmgarFightStrategy : public Strategy
    {
    public:
        RfkRoogugHalmgarFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rfk halmgar"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class RfkAggemJargbaFightStrategy : public Strategy
    {
    public:
        RfkAggemJargbaFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rfk jargba"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class RfkRamtuskAgathelosHunterFightStrategy : public Strategy
    {
    public:
        RfkRamtuskAgathelosHunterFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rfk ramtusk"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class RfkCharlgaFightStrategy : public Strategy
    {
    public:
        RfkCharlgaFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rfk charlga"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };
}
