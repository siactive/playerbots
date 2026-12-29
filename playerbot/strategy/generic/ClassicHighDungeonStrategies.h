#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    // 5 Per-Dungeon Coordinator Strategies
    class BlackrockDepthsDungeonStrategy : public Strategy
    {
    public:
        BlackrockDepthsDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "blackrock depths"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class BlackrockSpireDungeonStrategy : public Strategy
    {
    public:
        BlackrockSpireDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "blackrock spire"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class DireMaulDungeonStrategy : public Strategy
    {
    public:
        DireMaulDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dire maul"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class ScholomanceDungeonStrategy : public Strategy
    {
    public:
        ScholomanceDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scholomance"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class StratholmeDungeonStrategy : public Strategy
    {
    public:
        StratholmeDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "stratholme"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    // 1. Blackrock Depths (Map 230) - 8 Boss Strategies
    class BrdEmperorFightStrategy : public Strategy
    {
    public:
        BrdEmperorFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brd emperor"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrdFlamelashFightStrategy : public Strategy
    {
    public:
        BrdFlamelashFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brd flamelash"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrdAngerforgeFightStrategy : public Strategy
    {
    public:
        BrdAngerforgeFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brd angerforge"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrdBaelgarFightStrategy : public Strategy
    {
    public:
        BrdBaelgarFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brd baelgar"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrdLoregrainFightStrategy : public Strategy
    {
    public:
        BrdLoregrainFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brd loregrain"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrdGerstahnFightStrategy : public Strategy
    {
    public:
        BrdGerstahnFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brd gerstahn"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrdIncendiusFightStrategy : public Strategy
    {
    public:
        BrdIncendiusFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brd incendius"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrdDarkvireMagmusFightStrategy : public Strategy
    {
    public:
        BrdDarkvireMagmusFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brd darkvire magmus"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 2. Blackrock Spire (Map 229 - LBRS & UBRS) - 9 Boss Strategies
    class BrsDrakkisathFightStrategy : public Strategy
    {
    public:
        BrsDrakkisathFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brs drakkisath"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrsRendGythFightStrategy : public Strategy
    {
    public:
        BrsRendGythFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brs rend gyth"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };
    class BrsBeastFightStrategy : public Strategy
    {
    public:
        BrsBeastFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brs beast"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrsEmberseerFightStrategy : public Strategy
    {
    public:
        BrsEmberseerFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brs emberseer"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrsWyrmthalakFightStrategy : public Strategy
    {
    public:
        BrsWyrmthalakFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brs wyrmthalak"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrsSmolderwebFightStrategy : public Strategy
    {
    public:
        BrsSmolderwebFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brs smolderweb"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrsVoshgajinFightStrategy : public Strategy
    {
    public:
        BrsVoshgajinFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brs voshgajin"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrsVooneFightStrategy : public Strategy
    {
    public:
        BrsVooneFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brs voone"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BrsOmokkFightStrategy : public Strategy
    {
    public:
        BrsOmokkFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "brs omokk"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 3. Dire Maul (Map 429 - East, West & North) - 11 Boss Strategies
    class DmAlzzinFightStrategy : public Strategy
    {
    public:
        DmAlzzinFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm alzzin"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmHydrospawnFightStrategy : public Strategy
    {
    public:
        DmHydrospawnFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm hydrospawn"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmZevrimFightStrategy : public Strategy
    {
    public:
        DmZevrimFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm zevrim"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmLethtendrisFightStrategy : public Strategy
    {
    public:
        DmLethtendrisFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm lethtendris"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmTendrisFightStrategy : public Strategy
    {
    public:
        DmTendrisFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm tendris"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmImmoltharFightStrategy : public Strategy
    {
    public:
        DmImmoltharFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm immolthar"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmTortheldrinFightStrategy : public Strategy
    {
    public:
        DmTortheldrinFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm tortheldrin"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmKalendrisFightStrategy : public Strategy
    {
    public:
        DmKalendrisFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm kalendris"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmGordokFightStrategy : public Strategy
    {
    public:
        DmGordokFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm gordok"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmKromcrushFightStrategy : public Strategy
    {
    public:
        DmKromcrushFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm kromcrush"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class DmGuardsFightStrategy : public Strategy
    {
    public:
        DmGuardsFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dm guards"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 4. Scholomance (Map 289) - 7 Boss Strategies
    class ScholoJandiceFightStrategy : public Strategy
    {
    public:
        ScholoJandiceFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scholo jandice"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class ScholoRasFightStrategy : public Strategy
    {
    public:
        ScholoRasFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scholo ras"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class ScholoRattlegoreFightStrategy : public Strategy
    {
    public:
        ScholoRattlegoreFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scholo rattlegore"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class ScholoKirtonosFightStrategy : public Strategy
    {
    public:
        ScholoKirtonosFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scholo kirtonos"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class ScholoVectusMardukFightStrategy : public Strategy
    {
    public:
        ScholoVectusMardukFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scholo vectus marduk"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class ScholoMinibossesFightStrategy : public Strategy
    {
    public:
        ScholoMinibossesFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scholo minibosses"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class ScholoGandlingFightStrategy : public Strategy
    {
    public:
        ScholoGandlingFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scholo gandling"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 5. Stratholme (Map 329 - Live & Undead) - 10 Boss Strategies
    class StratAnastariFightStrategy : public Strategy
    {
    public:
        StratAnastariFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat anastari"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StratBalnazzarFightStrategy : public Strategy
    {
    public:
        StratBalnazzarFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat balnazzar"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StratWilleyFightStrategy : public Strategy
    {
    public:
        StratWilleyFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat willey"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StratRamsteinFightStrategy : public Strategy
    {
    public:
        StratRamsteinFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat ramstein"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StratRivendareFightStrategy : public Strategy
    {
    public:
        StratRivendareFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat rivendare"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StratMalekiFightStrategy : public Strategy
    {
    public:
        StratMalekiFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat maleki"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StratNerubenkanFightStrategy : public Strategy
    {
    public:
        StratNerubenkanFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat nerubenkan"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StratBarthilasFightStrategy : public Strategy
    {
    public:
        StratBarthilasFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat barthilas"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StratGalfordFightStrategy : public Strategy
    {
    public:
        StratGalfordFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat galford"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StratForrestenTimmyFightStrategy : public Strategy
    {
    public:
        StratForrestenTimmyFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "strat forresten timmy"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
}
