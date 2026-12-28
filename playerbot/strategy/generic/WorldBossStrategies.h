#pragma once
#include "playerbot/strategy/Strategy.h"
#include "playerbot/strategy/Multiplier.h"

namespace ai
{
    namespace WorldBoss
    {
        constexpr uint32 NPC_LORD_KAZZAK = 12397;
        constexpr uint32 NPC_AZUREGOS    = 6109;
        constexpr uint32 NPC_YSONDRE     = 14887;
        constexpr uint32 NPC_LETHON      = 14888;
        constexpr uint32 NPC_EMERISS     = 14889;
        constexpr uint32 NPC_TAERAR      = 14890;
        constexpr uint32 NPC_DREAM_FOG   = 15224;

        // Lord Kazzak spells
        constexpr uint32 SPELL_CAPTURE_SOUL       = 21053;
        constexpr uint32 SPELL_MARK_OF_KAZZAK     = 21056;
        constexpr uint32 SPELL_TWISTED_REFLECTION = 21063;

        // Azuregos spells
        constexpr uint32 SPELL_AZUREGOS_REFLECT   = 22067;
        constexpr uint32 SPELL_ARCANE_VACUUM      = 21147;

        // Emerald Dragon spells
        constexpr uint32 SPELL_TAIL_SWEEP         = 15847;
        constexpr uint32 SPELL_NOXIOUS_BREATH     = 24818;

        // Player counter spells (Classic 1.12.1)
        constexpr uint32 SPELL_REMOVE_LESSER_CURSE = 475;
        constexpr uint32 SPELL_REMOVE_CURSE        = 2782;
        constexpr uint32 SPELL_DISPEL_MAGIC_R1     = 527;
        constexpr uint32 SPELL_DISPEL_MAGIC_R2     = 988;
        constexpr uint32 SPELL_CLEANSE             = 4987;
        constexpr uint32 SPELL_DISMISS_PET         = 2641;

        constexpr uint32 SPELL_TAUNT               = 355;
        constexpr uint32 SPELL_MOCKING_BLOW        = 694;
        constexpr uint32 SPELL_CHALLENGING_SHOUT   = 1161;
        constexpr uint32 SPELL_CHARGE              = 100;
        constexpr uint32 SPELL_INTERCEPT           = 20252;
        constexpr uint32 SPELL_DEFENSIVE_STANCE    = 71;
        constexpr uint32 SPELL_BERSERKER_STANCE    = 2458;

        constexpr uint32 SPELL_GROWL               = 6795;
        constexpr uint32 SPELL_CHALLENGING_ROAR    = 5209;
        constexpr uint32 SPELL_FERAL_CHARGE        = 16979;
        constexpr uint32 SPELL_BEAR_FORM           = 5487;
        constexpr uint32 SPELL_DIRE_BEAR_FORM      = 9634;

        constexpr uint32 SPELL_RIGHTEOUS_FURY      = 25780;
        constexpr uint32 SPELL_JUDGEMENT           = 20271;
        constexpr uint32 SPELL_HAMMER_OF_JUSTICE   = 853;

        inline bool IsEmeraldDragonEntry(uint32 entry)
        {
            return entry >= NPC_YSONDRE && entry <= NPC_TAERAR;
        }

        Creature* FindWorldBossInCombat(PlayerbotAI* ai, uint32 entry, float fallbackRange = 90.0f);
        Creature* FindEmeraldDragonInCombat(PlayerbotAI* ai, float fallbackRange = 80.0f);
        bool IsEquippedWand(Player const* bot);
        bool IsCastingHarmfulMagicSpell(Unit const* caster);
        bool IsPrimaryWorldBossTank(PlayerbotAI* ai, Player const* bot);
        float GetAngleDiff(float a, float b);
        bool IsInEmeraldDragonTailCone(Unit const* boss, float x, float y);
        bool IsInEmeraldDragonBreathCone(Unit const* boss, float x, float y);
    }

    class WorldBossAzuregosReflectMultiplier : public Multiplier
    {
    public:
        WorldBossAzuregosReflectMultiplier(PlayerbotAI* ai) : Multiplier(ai, "world boss azuregos reflect") {}
        float GetValue(Action* action) override;
    };

    class WorldBossStrategy : public Strategy
    {
    public:
        WorldBossStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "world boss"; }

#ifdef GenerateBotHelp
        virtual std::string GetHelpName() override { return "world boss"; }
        virtual std::string GetHelpDescription() override
        {
            return "Handles Classic World Boss combat mechanics for Lord Kazzak, Azuregos, and the Emerald Dragons.";
        }
#endif

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitReactionTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };
}
