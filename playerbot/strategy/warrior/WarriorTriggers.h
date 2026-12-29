#pragma once
#include "playerbot/strategy/triggers/GenericTriggers.h"
#include "playerbot/strategy/values/AoeValues.h"

namespace ai
{
    BUFF_TRIGGER(BattleStanceTrigger, "battle stance");
    BUFF_TRIGGER(DefensiveStanceTrigger, "defensive stance");
    BUFF_TRIGGER(BerserkerStanceTrigger, "berserker stance");
    BUFF_TRIGGER_A(ShieldBlockTrigger, "shield block");
    BUFF_TRIGGER_A(CommandingShoutTrigger, "commanding shout");
    DEBUFF_TRIGGER(RendDebuffTrigger, "rend");
    DEBUFF_TRIGGER(DisarmDebuffTrigger, "disarm");
    DEBUFF_TRIGGER_A(SunderArmorDebuffTrigger, "sunder armor");
    DEBUFF_TRIGGER_A(DemoralizingShoutDebuffTrigger, "demoralizing shout");
    DEBUFF_ENEMY_TRIGGER(RendDebuffOnAttackerTrigger, "rend");
    CAN_CAST_TRIGGER(DevastateAvailableTrigger, "devastate");
    CAN_CAST_TRIGGER(RevengeAvailableTrigger, "revenge");
    BUFF_TRIGGER(RampageAvailableTrigger, "rampage");
    BUFF_TRIGGER_A(BloodrageBuffTrigger, "bloodrage");
    CAN_CAST_TRIGGER(VictoryRushTrigger, "victory rush");
    HAS_AURA_TRIGGER(SwordAndBoardTrigger, "sword and board");
    SNARE_TRIGGER(ConcussionBlowTrigger, "concussion blow");
    SNARE_TRIGGER(HamstringTrigger, "hamstring");
    SNARE_TRIGGER(MockingBlowTrigger, "mocking blow");
    SNARE_TRIGGER(ThunderClapSnareTrigger, "thunder clap");
    DEBUFF_TRIGGER(ThunderClapTrigger, "thunder clap");
    SNARE_TRIGGER(TauntSnareTrigger, "taunt");
    SNARE_TRIGGER(InterceptSnareTrigger, "intercept");
    CD_TRIGGER(InterceptCanCastTrigger, "intercept");
    SNARE_TRIGGER(ShockwaveSnareTrigger, "shockwave");
    DEBUFF_TRIGGER(ShockwaveTrigger, "shockwave");
    BOOST_TRIGGER(DeathWishTrigger, "death wish");
    BOOST_TRIGGER(RecklessnessTrigger, "recklessness");
    INTERRUPT_HEALER_TRIGGER(ShieldBashInterruptEnemyHealerSpellTrigger, "shield bash");
    INTERRUPT_TRIGGER(ShieldBashInterruptSpellTrigger, "shield bash");
    INTERRUPT_HEALER_TRIGGER(PummelInterruptEnemyHealerSpellTrigger, "pummel");
    INTERRUPT_TRIGGER(PummelInterruptSpellTrigger, "pummel");
    INTERRUPT_HEALER_TRIGGER(InterceptInterruptEnemyHealerSpellTrigger, "intercept");
    INTERRUPT_TRIGGER(InterceptInterruptSpellTrigger, "intercept");
    DEFLECT_TRIGGER(SpellReflectionTrigger, "spell reflection");
    HAS_AURA_TRIGGER(SuddenDeathTrigger, "sudden death");
    HAS_AURA_TRIGGER(SlamInstantTrigger, "slam!");
    HAS_AURA_TRIGGER(TasteForBloodTrigger, "taste for blood");

    class BattleShoutTrigger : public Trigger
    {
    public:
        BattleShoutTrigger(PlayerbotAI* ai) : Trigger(ai, "battle shout") {}

        bool IsActive() override
        {
            uint32 comShout = AI_VALUE2(uint32, "spell id", "commanding shout");
            uint32 batShout = AI_VALUE2(uint32, "spell id", "battle shout");
            if (!batShout)
                return false;

            if (comShout && bot->HasSpell(comShout))
                return !ai->HasAura("battle shout", bot) && !ai->HasMyAura("commanding shout", bot);

            if (bot->HasSpell(batShout))
                return !ai->HasAura("battle shout", bot);

            return false;
        }
    };

    class BerserkerRageBuffTrigger : public TargetOfFearCastTrigger
    {
    public:
        BerserkerRageBuffTrigger(PlayerbotAI* ai) : TargetOfFearCastTrigger(ai) {}
        bool IsActive() override
        {
            // Check for spell cooldown
            uint32 spellid = AI_VALUE2(uint32, "spell id", "berserker rage");
            if (spellid && bot->IsSpellReady(spellid))
            {
                return TargetOfFearCastTrigger::IsActive();
            }

            return false;
        }
    };

    class SweepingStrikesTrigger : public SpellCanBeCastedTrigger
    {
    public:
        SweepingStrikesTrigger(PlayerbotAI* ai) : SpellCanBeCastedTrigger(ai, "sweeping strikes") {}
        bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            return bot->HasSpell(12292) && bot->IsSpellReady(12292) && !bot->HasAura(12292);
#else
            return SpellCanBeCastedTrigger::IsActive();
#endif
        }
    };

    class MortalStrikeDebuffTrigger : public SpellCanBeCastedTrigger
    {
    public:
        MortalStrikeDebuffTrigger(PlayerbotAI* ai) : SpellCanBeCastedTrigger(ai, "mortal strike") {}
        bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            return SpellCanBeCastedTrigger::IsActive() && (AI_VALUE2(uint8, "health", "current target") >= 20 || ai->IsTank(bot));
#else
            return SpellCanBeCastedTrigger::IsActive();
#endif
        }
    };

    class OverpowerAvailableTrigger : public Trigger
    {
    public:
        OverpowerAvailableTrigger(PlayerbotAI* ai) : Trigger(ai, "overpower") {}
        bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            uint32 spellId = AI_VALUE2(uint32, "spell id", "overpower");
            if (!spellId || !bot->IsSpellReady(spellId))
                return false;
            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (!target || !target->IsAlive() || !bot->CanReachWithMeleeAttack(target))
                return false;
            // CMaNGOS Classic marks Warrior Overpower proc via GetComboTargetGuid() == target->GetObjectGuid()
            if (bot->GetComboTargetGuid() != target->GetObjectGuid())
                return false;
            uint8 rage = AI_VALUE2(uint8, "rage", "self target");
            if (rage < 5)
                return false;
            if (bot->HasAura(2457))
                return true;
            return rage <= 30;
#else
            return ai->CanCastSpell("overpower", ai->GetUnit(AI_VALUE(ObjectGuid, "current target")), 0);
#endif
        }
    };

    class CleaveTrigger : public SpellCanBeCastedTrigger
    {
    public:
        CleaveTrigger(PlayerbotAI* ai) : SpellCanBeCastedTrigger(ai, "cleave") {}
        bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            uint8 minRage = ai->IsTank(bot) ? 40 : 50;
            return AI_VALUE2(uint8, "rage", "self target") >= minRage && SpellCanBeCastedTrigger::IsActive();
#else
            return SpellCanBeCastedTrigger::IsActive();
#endif
        }
    };

    class BloodthirstTrigger : public SpellCanBeCastedTrigger
    {
    public:
        BloodthirstTrigger(PlayerbotAI* ai) : SpellCanBeCastedTrigger(ai, "bloodthirst") {}
        bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            return SpellCanBeCastedTrigger::IsActive() && (AI_VALUE2(uint8, "health", "current target") >= 20 || ai->IsTank(bot));
#elif MANGOSBOT_ONE
            return SpellCanBeCastedTrigger::IsActive()
                && (AI_VALUE2(uint8, "health", "current target") > 20 || AI_VALUE2(uint8, "rage", "self target") >= 40);
#else
            return SpellCanBeCastedTrigger::IsActive();
#endif

        }
    };

    class WhirlwindTrigger : public SpellCanBeCastedTrigger
    {
    public:
        WhirlwindTrigger(PlayerbotAI* ai) : SpellCanBeCastedTrigger(ai, "whirlwind") {}
        bool IsActive() override
        {
            if (AoeCountValue::HasBreakableCCOrCcMarkNearby(ai, bot, 10.0f))
                return false;
#ifdef MANGOSBOT_TWO
            return SpellCanBeCastedTrigger::IsActive();
#elif defined(MANGOSBOT_ZERO)
            uint32 spellId = AI_VALUE2(uint32, "spell id", "whirlwind");
            if (!spellId || !bot->IsSpellReady(spellId))
                return false;
            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (!target || !target->IsAlive() || !bot->CanReachWithMeleeAttack(target))
                return false;
            return AI_VALUE2(uint8, "rage", "self target") >= 25 && AI_VALUE2(uint8, "health", "current target") >= 20;
#else
            return SpellCanBeCastedTrigger::IsActive() && AI_VALUE2(uint8, "health", "current target") > 20;
#endif
        }
    };

    class HeroicStrikeTrigger : public SpellCanBeCastedTrigger
    {
    public:
        HeroicStrikeTrigger(PlayerbotAI* ai) : SpellCanBeCastedTrigger(ai, "heroic strike") {}
        bool IsActive() override
        {
#ifdef MANGOSBOT_TWO
            return SpellCanBeCastedTrigger::IsActive();
#else
#ifdef MANGOSBOT_ZERO
            // Tank AI refinement: for tanks Heroic Strike is strictly an excess-rage dump (>= 45 rage) so it
            // never starves Sunder Armor / Revenge or eats the white-swing rage generation.
            if (ai->IsTank(bot))
                return AI_VALUE2(uint8, "rage", "self target") >= 45 && SpellCanBeCastedTrigger::IsActive();
#endif
            bool hasTalents = bot->HasSpell(12294) || bot->HasSpell(21551) || bot->HasSpell(21552) || bot->HasSpell(21553) || bot->HasSpell(25248) || bot->HasSpell(30330) || bot->HasSpell(23881) || bot->HasSpell(23892) || bot->HasSpell(23893) || bot->HasSpell(23894) || bot->HasSpell(25251) || bot->HasSpell(30335);
            if ((hasTalents && AI_VALUE2(uint8, "rage", "self target") > 60) || (!hasTalents && AI_VALUE2(uint8, "rage", "self target") >= 15))
            {
                return SpellCanBeCastedTrigger::IsActive()
                    && (AI_VALUE2(uint8, "health", "current target") >= 20 || ai->IsTank(bot));
            }
            return false;
#endif
        }
    };

    class SlamTrigger : public SpellCanBeCastedTrigger
    {
    public:
        SlamTrigger(PlayerbotAI* ai) : SpellCanBeCastedTrigger(ai, "slam") {}
    };
}
