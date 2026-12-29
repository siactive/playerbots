#pragma once
#include "playerbot/strategy/Strategy.h"
#include "playerbot/strategy/Multiplier.h"

class InstanceData;

namespace ai
{
    namespace RuinsOfAhnqiraj
    {
        constexpr uint32 MAP_RUINS_OF_AHNQIRAJ = 509;

        // Instance encounter types (ruins_of_ahnqiraj.h)
        constexpr uint32 TYPE_KURINNAXX = 0;
        constexpr uint32 TYPE_RAJAXX    = 1;
        constexpr uint32 TYPE_MOAM      = 2;
        constexpr uint32 TYPE_BURU      = 3;
        constexpr uint32 TYPE_AYAMISS   = 4;
        constexpr uint32 TYPE_OSSIRIAN  = 5;

        // Trash & Shared NPCs
        constexpr uint32 NPC_ANUBISATH_GUARDIAN = 15355;

        // Kurinnaxx
        constexpr uint32 NPC_KURINNAXX = 15348;
        constexpr uint32 GO_SAND_TRAP  = 180647;

        // Rajaxx & Event
        constexpr uint32 NPC_RAJAXX           = 15341;
        constexpr uint32 NPC_GENERAL_ANDOROV  = 15471;
        constexpr uint32 NPC_KALDOREI_ELITE   = 15473;
        constexpr uint32 NPC_COLONEL_ZERRAN   = 15385;
        constexpr uint32 NPC_MAJOR_YEGGETH    = 15386;
        constexpr uint32 NPC_QIRAJI_WARRIOR   = 15387;
        constexpr uint32 NPC_MAJOR_PAKKON     = 15388;
        constexpr uint32 NPC_CAPTAIN_DRENN    = 15389;
        constexpr uint32 NPC_CAPTAIN_XURREM   = 15390;
        constexpr uint32 NPC_CAPTAIN_QEEZ     = 15391;
        constexpr uint32 NPC_CAPTAIN_TUUBID   = 15392;
        constexpr uint32 NPC_SWARMGUARD_NEEDLER = 15344;

        // Moam
        constexpr uint32 NPC_MOAM       = 15340;
        constexpr uint32 NPC_MANA_FIEND = 15527;

        // Buru
        constexpr uint32 NPC_BURU             = 15370;
        constexpr uint32 NPC_BURU_EGG         = 15514;
        constexpr uint32 NPC_BURU_HATCHLING   = 15521;
        constexpr uint32 NPC_BURU_EGG_TRIGGER = 15964;

        // Ayamiss
        constexpr uint32 NPC_AYAMISS = 15369;
        constexpr uint32 NPC_LARVA   = 15555;
        constexpr uint32 NPC_SWARMER = 15546;
        constexpr uint32 NPC_HORNET  = 15934;

        // Ossirian
        constexpr uint32 NPC_OSSIRIAN         = 15339;
        constexpr uint32 NPC_SAND_VORTEX      = 15428;
        constexpr uint32 NPC_OSSIRIAN_TRIGGER = 15590;
        constexpr uint32 GO_OSSIRIAN_CRYSTAL  = 180619;

        // Anubisath Guardian spells
        constexpr uint32 SPELL_REFLECT_ARFR   = 13022;
        constexpr uint32 SPELL_REFLECT_FSSH   = 19595;
        constexpr uint32 SPELL_PLAGUE         = 22997;
        constexpr uint32 SPELL_METEOR         = 24340;
        constexpr uint32 SPELL_EXPLODE        = 25698;

        // Kurinnaxx spells
        constexpr uint32 SPELL_MORTAL_WOUND   = 25646;
        constexpr uint32 SPELL_WIDE_SLASH     = 25814;
        constexpr uint32 SPELL_SAND_TRAP      = 26524;
        constexpr uint32 SPELL_KURINNAXX_ENRAGE = 26527;

        // Rajaxx spells
        constexpr uint32 SPELL_LIGHTNING_CLOUD  = 26550;
        constexpr uint32 SPELL_SHIELD_OF_RAJAXX = 25282;
        constexpr uint32 SPELL_ENLARGE          = 25462;
        constexpr uint32 SPELL_THUNDERCRASH     = 25599;

        // Moam spells
        constexpr uint32 SPELL_ENERGIZE         = 25685;
        constexpr uint32 SPELL_MOAM_DRAIN_MANA  = 25676;
        constexpr uint32 SPELL_ARCANE_ERUPTION  = 25672;

        // Buru spells
        constexpr uint32 SPELL_BURU_TRANSFORM   = 24721;
        constexpr uint32 SPELL_CREEPING_PLAGUE  = 20512;
        constexpr uint32 SPELL_EGG_EXPLODE      = 19593;
        constexpr uint32 SPELL_THORNS           = 25640;

        // Ayamiss spells
        constexpr uint32 SPELL_POISON_STINGER   = 25748;
        constexpr uint32 SPELL_STINGER_SPRAY    = 25749;
        constexpr uint32 SPELL_PARALYZE         = 25725;
        constexpr uint32 SPELL_FEED             = 25721;

        // Ossirian spells
        constexpr uint32 SPELL_SUPREME          = 25176;
        constexpr uint32 SPELL_CYCLONE          = 25189;
        constexpr uint32 SPELL_CURSE_OF_TONGUES = 25195;
        constexpr uint32 SPELL_STOMP            = 25188;
        constexpr uint32 SPELL_WEAKNESS_FIRE    = 25177;
        constexpr uint32 SPELL_WEAKNESS_FROST   = 25178;
        constexpr uint32 SPELL_WEAKNESS_NATURE  = 25180;
        constexpr uint32 SPELL_WEAKNESS_ARCANE  = 25181;
        constexpr uint32 SPELL_WEAKNESS_SHADOW  = 25183;

        // Player utility spells
        constexpr uint32 SPELL_FEAR_WARD        = 6346;
        constexpr uint32 SPELL_TREMOR_TOTEM     = 8143;
        constexpr uint32 SPELL_BERSERKER_RAGE   = 18499;
        constexpr uint32 SPELL_PURGE_R1         = 370;
        constexpr uint32 SPELL_PURGE_R2         = 8012;
        constexpr uint32 SPELL_DISPEL_MAGIC_R1  = 527;
        constexpr uint32 SPELL_DISPEL_MAGIC_R2  = 988;
        constexpr uint32 SPELL_REMOVE_LESSER_CURSE = 475;
        constexpr uint32 SPELL_REMOVE_CURSE     = 2782;
        constexpr uint32 SPELL_BANISH_R1        = 710;
        constexpr uint32 SPELL_BANISH_R2        = 18647;

        // Progression & travel-hold helpers for Phase 2 Integration (TravelMgr / DungeonStrategy / TravelStrategy)
        bool IsAq20ProgressionEntryLocked(uint32 entry, InstanceData const* inst);
        bool ShouldHoldDungeonTravelForAq20Event(Player const* bot);

        // Thread-safe lookup & state helpers
        bool IsRajaxxWaveNpcEntry(uint32 entry);
        bool IsRajaxxOfficerEntry(uint32 entry);
        bool IsAq20EnemyInCombat(PlayerbotAI* ai, uint32 entry);
        Creature* FindAq20Creature(PlayerbotAI* ai, uint32 entry, float maxRange = 120.0f);
        std::list<Creature*> FindAq20AliveCreatures(Player* bot, uint32 entry, float maxRange = 100.0f);
        std::list<GameObject*> FindAq20GameObjects(Player* bot, uint32 entry, float maxRange = 80.0f);
        std::list<DynamicObject*> FindAq20DynamicObjects(Player* bot, uint32 spellId, float maxRange = 30.0f);
        bool IsPrimaryAq20Tank(PlayerbotAI* ai, Player const* bot, Unit const* boss = nullptr);
        uint32 GetAuraStacksSafe(Unit const* unit, uint32 spellId);
        uint32 GetOssirianWeaknessSchoolMask(Unit const* boss);
        bool IsUnitBanished(Unit const* unit);
        bool IsInFrontCone(Unit const* source, float x, float y, float maxDist = 25.0f, float halfAngleRad = 1.15f);
    }

    class RuinsOfAhnqirajAnubisathReflectMultiplier : public Multiplier
    {
    public:
        RuinsOfAhnqirajAnubisathReflectMultiplier(PlayerbotAI* ai) : Multiplier(ai, "aq20 anubisath reflect") {}
        float GetValue(Action* action) override;
    };

    class RuinsOfAhnqirajDungeonStrategy : public Strategy
    {
    public:
        RuinsOfAhnqirajDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "ruins of ahnqiraj"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
        void OnStrategyAdded(BotState state) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class KurinnaxxCombatMultiplier : public Multiplier
    {
    public:
        KurinnaxxCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "kurinnaxx combat") {}
        float GetValue(Action* action) override;
    };

    class KurinnaxxFightStrategy : public Strategy
    {
    public:
        KurinnaxxFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "kurinnaxx"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class RajaxxCombatMultiplier : public Multiplier
    {
    public:
        RajaxxCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "rajaxx combat") {}
        float GetValue(Action* action) override;
    };

    class RajaxxFightStrategy : public Strategy
    {
    public:
        RajaxxFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "rajaxx"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class MoamCombatMultiplier : public Multiplier
    {
    public:
        MoamCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "moam combat") {}
        float GetValue(Action* action) override;
    };

    class MoamFightStrategy : public Strategy
    {
    public:
        MoamFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "moam"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class BuruCombatMultiplier : public Multiplier
    {
    public:
        BuruCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "buru combat") {}
        float GetValue(Action* action) override;
    };

    class BuruFightStrategy : public Strategy
    {
    public:
        BuruFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "buru"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class AyamissCombatMultiplier : public Multiplier
    {
    public:
        AyamissCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "ayamiss combat") {}
        float GetValue(Action* action) override;
    };

    class AyamissFightStrategy : public Strategy
    {
    public:
        AyamissFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "ayamiss"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class OssirianCombatMultiplier : public Multiplier
    {
    public:
        OssirianCombatMultiplier(PlayerbotAI* ai) : Multiplier(ai, "ossirian combat") {}
        float GetValue(Action* action) override;
    };

    class OssirianFightStrategy : public Strategy
    {
    public:
        OssirianFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "ossirian"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };
}
