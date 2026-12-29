#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    // 8 Per-Dungeon Coordinator Strategies
    class ShadowfangKeepDungeonStrategy : public Strategy
    {
    public:
        ShadowfangKeepDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "shadowfang keep"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class BlackfathomDeepsDungeonStrategy : public Strategy
    {
    public:
        BlackfathomDeepsDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "blackfathom deeps"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class GnomereganDungeonStrategy : public Strategy
    {
    public:
        GnomereganDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "gnomeregan"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class RazorfenDownsDungeonStrategy : public Strategy
    {
    public:
        RazorfenDownsDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "razorfen downs"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class UldamanDungeonStrategy : public Strategy
    {
    public:
        UldamanDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "uldaman"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class ZulFarrakDungeonStrategy : public Strategy
    {
    public:
        ZulFarrakDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "zulfarrak"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class MaraudonDungeonStrategy : public Strategy
    {
    public:
        MaraudonDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "maraudon"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class SunkenTempleDungeonStrategy : public Strategy
    {
    public:
        SunkenTempleDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sunken temple"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void OnStrategyRemoved(BotState state) override;
    };

    // 1. Shadowfang Keep (Map 33)
    class SfkArugalFightStrategy : public Strategy
    {
    public:
        SfkArugalFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sfk arugal"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class SfkNandosFightStrategy : public Strategy
    {
    public:
        SfkNandosFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sfk nandos"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class SfkOdoFightStrategy : public Strategy
    {
    public:
        SfkOdoFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sfk odo"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 2. Blackfathom Deeps (Map 48)
    class BfdKelrisFightStrategy : public Strategy
    {
    public:
        BfdKelrisFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "bfd kelris"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class BfdAkumaiFightStrategy : public Strategy
    {
    public:
        BfdAkumaiFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "bfd akumai"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 3. Gnomeregan (Map 90)
    class GnomerElectrocutionerFightStrategy : public Strategy
    {
    public:
        GnomerElectrocutionerFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "gnomer electrocutioner"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class GnomerPummelerFightStrategy : public Strategy
    {
    public:
        GnomerPummelerFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "gnomer pummeler"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class GnomerThermapluggFightStrategy : public Strategy
    {
    public:
        GnomerThermapluggFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "gnomer thermaplugg"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 4. Razorfen Downs (Map 129)
    class RfdAmnennarFightStrategy : public Strategy
    {
    public:
        RfdAmnennarFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rfd amnennar"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class RfdPlaguemawFightStrategy : public Strategy
    {
    public:
        RfdPlaguemawFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rfd plaguemaw"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class RfdMordreshFightStrategy : public Strategy
    {
    public:
        RfdMordreshFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rfd mordresh"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 5. Uldaman (Map 70)
    class UldArchaedasFightStrategy : public Strategy
    {
    public:
        UldArchaedasFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "uld archaedas"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class UldIronayaFightStrategy : public Strategy
    {
    public:
        UldIronayaFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "uld ironaya"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class UldStoneKeeperFightStrategy : public Strategy
    {
    public:
        UldStoneKeeperFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "uld stone keeper"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 6. Zul'Farrak (Map 209)
    class ZfZumrahFightStrategy : public Strategy
    {
    public:
        ZfZumrahFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "zf zumrah"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class ZfGahzrillaFightStrategy : public Strategy
    {
    public:
        ZfGahzrillaFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "zf gahzrilla"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class ZfAntusulFightStrategy : public Strategy
    {
    public:
        ZfAntusulFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "zf antusul"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class ZfUkorzFightStrategy : public Strategy
    {
    public:
        ZfUkorzFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "zf ukorz"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 7. Maraudon (Map 349)
    class MaraPrincessFightStrategy : public Strategy
    {
    public:
        MaraPrincessFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "mara princess"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };
    class MaraNoxxionFightStrategy : public Strategy
    {
    public:
        MaraNoxxionFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "mara noxxion"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class MaraCelebrasFightStrategy : public Strategy
    {
    public:
        MaraCelebrasFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "mara celebras"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class MaraGizlockFightStrategy : public Strategy
    {
    public:
        MaraGizlockFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "mara gizlock"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class MaraLandslideFightStrategy : public Strategy
    {
    public:
        MaraLandslideFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "mara landslide"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };

    // 8. Sunken Temple (Map 109)
    class StEranikusFightStrategy : public Strategy
    {
    public:
        StEranikusFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "st eranikus"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StJammalanFightStrategy : public Strategy
    {
    public:
        StJammalanFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "st jammalan"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
    class StDrakesFightStrategy : public Strategy
    {
    public:
        StDrakesFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "st drakes"; }
    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
    };
}
