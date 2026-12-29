#pragma once
#include "playerbot/strategy/Strategy.h"
#include "playerbot/strategy/Multiplier.h"

namespace ai
{
    namespace TempleOfAhnqiraj
    {
        constexpr uint32 MAP_TEMPLE_OF_AHNQIRAJ = 531;
        constexpr uint32 AQ40_ENC_DONE = 3;

        // InstanceData encounter indices (temple_of_ahnqiraj.h)
        constexpr uint32 TYPE_SKERAM      = 0;
        constexpr uint32 TYPE_BUG_TRIO    = 1;
        constexpr uint32 TYPE_SARTURA     = 2;
        constexpr uint32 TYPE_FANKRISS    = 3;
        constexpr uint32 TYPE_VISCIDUS    = 4;
        constexpr uint32 TYPE_HUHURAN     = 5;
        constexpr uint32 TYPE_TWINS       = 6;
        constexpr uint32 TYPE_OURO        = 7;
        constexpr uint32 TYPE_CTHUN       = 8;
        constexpr uint32 TYPE_TWINS_INTRO = 9;

        // Trash & event NPCs
        constexpr uint32 NPC_ANUBISATH_SENTINEL   = 15264;
        constexpr uint32 NPC_ANUBISATH_DEFENDER   = 15277;
        constexpr uint32 NPC_OBSIDIAN_ERADICATOR  = 15262;
        constexpr uint32 NPC_OBSIDIAN_NULLIFIER   = 15312;
        constexpr uint32 NPC_QIRAJI_MINDSLAYER    = 15246;
        constexpr uint32 NPC_QIRAJI_BRAINWASHER   = 15247;
        constexpr uint32 NPC_ANDORGOS             = 15502;
        constexpr uint32 NPC_OURO_SPAWNER         = 15957;

        // Bosses & Encounter Adds
        constexpr uint32 NPC_SKERAM               = 15263;

        constexpr uint32 NPC_KRI                  = 15511;
        constexpr uint32 NPC_YAUJ                 = 15543;
        constexpr uint32 NPC_VEM                  = 15544;
        constexpr uint32 NPC_YAUJ_BROOD           = 15621;
        constexpr uint32 NPC_POISON_CLOUD         = 15933;

        constexpr uint32 NPC_SARTURA              = 15516;
        constexpr uint32 NPC_SARTURA_GUARD        = 15984;

        constexpr uint32 NPC_FANKRISS             = 15510;
        constexpr uint32 NPC_SPAWN_OF_FANKRISS    = 15630;
        constexpr uint32 NPC_VEKNISS_HATCHLING    = 15962;

        constexpr uint32 NPC_VISCIDUS             = 15299;
        constexpr uint32 NPC_GLOB_OF_VISCIDUS     = 15667;
        constexpr uint32 NPC_TOXIC_SLIME          = 15925;

        constexpr uint32 NPC_HUHURAN              = 15509;

        constexpr uint32 NPC_VEKNILASH            = 15275;
        constexpr uint32 NPC_VEKLOR               = 15276;
        constexpr uint32 NPC_QIRAJI_SCARAB        = 15316;
        constexpr uint32 NPC_QIRAJI_SCORPION      = 15317;

        constexpr uint32 NPC_OURO                 = 15517;
        constexpr uint32 NPC_DIRT_MOUND           = 15712;
        constexpr uint32 NPC_OURO_SCARAB          = 15718;

        constexpr uint32 NPC_EYE_OF_CTHUN         = 15589;
        constexpr uint32 NPC_CTHUN                = 15727;
        constexpr uint32 NPC_CLAW_TENTACLE        = 15725;
        constexpr uint32 NPC_EYE_TENTACLE         = 15726;
        constexpr uint32 NPC_GIANT_CLAW_TENTACLE  = 15728;
        constexpr uint32 NPC_GIANT_EYE_TENTACLE   = 15334;
        constexpr uint32 NPC_FLESH_TENTACLE       = 15802;

        // Trash & Boss Spells
        constexpr uint32 SPELL_SENTINEL_MENDING        = 2147;
        constexpr uint32 SPELL_FIRE_ARCANE_REFLECT     = 13022;
        constexpr uint32 SPELL_SHADOW_FROST_REFLECT    = 19595;
        constexpr uint32 SPELL_DEFENDER_PLAGUE         = 26556;
        constexpr uint32 SPELL_DEFENDER_METEOR         = 26558;
        constexpr uint32 SPELL_DEFENDER_EXPLODE        = 25698;

        constexpr uint32 SPELL_SKERAM_ARCANE_EXPLOSION = 26192;
        constexpr uint32 SPELL_SKERAM_EARTH_SHOCK      = 26194;
        constexpr uint32 SPELL_SKERAM_TRUE_FULFILLMENT = 785;

        constexpr uint32 SPELL_YAUJ_HEAL               = 25807;
        constexpr uint32 SPELL_YAUJ_FEAR               = 26580;
        constexpr uint32 SPELL_KRI_TOXIC_VAPORS        = 25786;

        constexpr uint32 SPELL_SARTURA_WHIRLWIND       = 26083;
        constexpr uint32 SPELL_SARTURA_GUARD_WHIRLWIND = 26038;

        constexpr uint32 SPELL_FANKRISS_MORTAL_WOUND   = 25646;
        constexpr uint32 SPELL_FANKRISS_ENRAGE         = 26662;

        constexpr uint32 SPELL_VISCIDUS_FREEZE         = 25937;
        constexpr uint32 SPELL_VISCIDUS_TOXIN          = 25989;
        constexpr uint32 SPELL_VISCIDUS_INVIS          = 25905;
        constexpr uint32 SPELL_VISCIDUS_STUN_SELF      = 25900;

        constexpr uint32 SPELL_HUHURAN_FRENZY          = 26051;
        constexpr uint32 SPELL_HUHURAN_NOXIOUS_POISON  = 26053;
        constexpr uint32 SPELL_HUHURAN_BERSERK         = 26068;
        constexpr uint32 SPELL_HUHURAN_WYVERN_STING    = 26180;

        constexpr uint32 SPELL_TWINS_HEAL_BROTHER      = 7393;
        constexpr uint32 SPELL_TWINS_TELEPORT_STUN     = 800;
        constexpr uint32 SPELL_TWINS_TELEPORT_VISUAL   = 26638;
        constexpr uint32 SPELL_TWINS_MUTATE_BUG        = 802;
        constexpr uint32 SPELL_TWINS_EXPLODE_BUG       = 804;
        constexpr uint32 SPELL_VEKLOR_ARCANE_BURST     = 568;
        constexpr uint32 SPELL_VEKLOR_BLIZZARD         = 26607;

        constexpr uint32 SPELL_OURO_SANDBLAST          = 26102;
        constexpr uint32 SPELL_OURO_SWEEP              = 26103;
        constexpr uint32 SPELL_OURO_QUAKE              = 26093;
        constexpr uint32 SPELL_OURO_SUBMERGE_VISUAL    = 26063;

        constexpr uint32 SPELL_CTHUN_EYE_BEAM          = 26134;
        constexpr uint32 SPELL_CTHUN_EYE_BEAM_INIT     = 32950;
        constexpr uint32 SPELL_CTHUN_MIND_FLAY         = 26143;
        constexpr uint32 SPELL_CTHUN_DARK_GLARE        = 26029;
        constexpr uint32 SPELL_CTHUN_ROTATE_LEFT       = 26009;
        constexpr uint32 SPELL_CTHUN_ROTATE_RIGHT      = 26136;
        constexpr uint32 SPELL_CARAPACE_CTHUN          = 26156;
        constexpr uint32 SPELL_CTHUN_VULNERABLE        = 26235;
        constexpr uint32 SPELL_CTHUN_DIGESTIVE_ACID    = 26476;

        // Player spells & consumables
        constexpr uint32 ITEM_GNPP                     = 13458;
        constexpr uint32 SPELL_GNPP_BUFF               = 17546;
        constexpr uint32 SPELL_FROSTBOLT_RANK1         = 116;
        constexpr uint32 SPELL_FROST_SHOCK_RANK1       = 8056;
        constexpr uint32 SPELL_SEARING_PAIN_MAX        = 17926; // fallback lookup by name too
        constexpr uint32 SPELL_TRANQUILIZING_SHOT      = 19801;
        constexpr uint32 SPELL_FEAR_WARD               = 6346;
        constexpr uint32 SPELL_TREMOR_TOTEM            = 8143;
        constexpr uint32 SPELL_BERSERKER_RAGE          = 18499;

        // Arena coordinates
        constexpr float TWINS_LEFT_X   = -8885.0f;
        constexpr float TWINS_LEFT_Y   = 1220.0f;
        constexpr float TWINS_LEFT_Z   = -100.3f;
        constexpr float TWINS_RIGHT_X  = -8995.0f;
        constexpr float TWINS_RIGHT_Y  = 1200.0f;
        constexpr float TWINS_RIGHT_Z  = -100.3f;

        constexpr float CTHUN_CENTER_X = -8578.0f;
        constexpr float CTHUN_CENTER_Y = 1986.0f;
        constexpr float CTHUN_CENTER_Z = 100.22f;
        constexpr float CTHUN_STOMACH_Z_THRESHOLD = -50.0f;
        constexpr float CTHUN_STOMACH_EXIT_X = -8546.25f;
        constexpr float CTHUN_STOMACH_EXIT_Y = 1987.52f;
        constexpr float CTHUN_STOMACH_EXIT_Z = -96.44f;

        Creature* FindAQ40CreatureInCombat(PlayerbotAI* ai, uint32 entry, float fallbackRange = 90.0f);
        Creature* FindNearestAliveAQ40Creature(Player* bot, uint32 entry, float maxRange = 90.0f);
        bool IsAQ40MagicReflectBlockingAction(Player const* bot, ai::Action* action, Unit const* target);
        bool IsCastingSpellId(Unit const* unit, uint32 spellId);
        bool IsBossCastingAny(Unit const* unit, uint32 spellId1, uint32 spellId2 = 0);
        bool IsWarlockTankForTwins(PlayerbotAI* ai, Player const* bot);
        bool IsLeftTwinSideAssigned(PlayerbotAI* ai, Player const* bot);
        bool IsPrimaryAQ40Tank(PlayerbotAI* ai, Player const* bot);
        bool IsHuhuranSoaker(PlayerbotAI* ai, Player const* bot);
        bool IsViscidusFrozen(Creature const* viscidus);
        bool IsViscidusShattered(Creature const* viscidus);
        bool HasFrostWandEquipped(Player const* bot);
        Item* FindFrostWandInBags(Player* bot);
        uint32 GetAuraStacks(Unit const* unit, uint32 spellId);
        float GetAngleDiffAQ40(float a, float b);
    }

    class TempleOfAhnqirajDungeonStrategy : public Strategy
    {
    public:
        TempleOfAhnqirajDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "temple of ahnqiraj"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
        void OnStrategyAdded(BotState state) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class SkeramFightStrategy : public Strategy
    {
    public:
        SkeramFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "skeram"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class BugTrioFightStrategy : public Strategy
    {
    public:
        BugTrioFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "bug trio"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
    };

    class SarturaFightStrategy : public Strategy
    {
    public:
        SarturaFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sartura"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class FankrissFightStrategy : public Strategy
    {
    public:
        FankrissFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "fankriss"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class ViscidusFightStrategy : public Strategy
    {
    public:
        ViscidusFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "viscidus"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
        void OnStrategyAdded(BotState state) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class HuhuranFightStrategy : public Strategy
    {
    public:
        HuhuranFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "huhuran"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
        void OnStrategyAdded(BotState state) override;
        void OnStrategyRemoved(BotState state) override;
    };

    class TwinEmperorsFightStrategy : public Strategy
    {
    public:
        TwinEmperorsFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "twin emperors"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class OuroFightStrategy : public Strategy
    {
    public:
        OuroFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "ouro"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };

    class CthunFightStrategy : public Strategy
    {
    public:
        CthunFightStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "cthun"; }

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitDeadTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };
}
