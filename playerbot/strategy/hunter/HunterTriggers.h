#pragma once

#include "Maps/BotSenseState.h"
#include "playerbot/strategy/triggers/GenericTriggers.h"

namespace ai
{
    HAS_AURA_TRIGGER_TIME(FeignDeathTrigger, "feign death", 2);

    BEGIN_TRIGGER(HunterNoStingsActiveTrigger, Trigger)
    END_TRIGGER()

    class AspectOfTheHawkTrigger : public BuffTrigger
    {
    public:
        AspectOfTheHawkTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "aspect of the hawk") {}

        bool IsActive() override
        {
            if (!BuffTrigger::IsActive())
                return false;

            if (!AI_VALUE2(uint32, "spell id", "aspect of the hawk"))
            {
                // Pre-Hawk Hunters fall back to Aspect of the Monkey via ACTION_NODE_A; stop re-triggering once Monkey is up or unlearned.
                if (!AI_VALUE2(uint32, "spell id", "aspect of the monkey") || ai->HasAura("aspect of the monkey", bot))
                    return false;
            }

            return true;
        }
    };

    class AspectOfTheWildTrigger : public BuffTrigger
    {
    public:
        AspectOfTheWildTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "aspect of the wild") {}
    };

    class AspectOfTheViperTrigger : public BuffTrigger
    {
    public:
        AspectOfTheViperTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "aspect of the viper") {}
    };

    class AspectOfThePackTrigger : public BuffTrigger
    {
    public:
        AspectOfThePackTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "aspect of the pack") {}
    };

    class AspectOfTheMonkeyTrigger : public BuffTrigger
    {
    public:
        AspectOfTheMonkeyTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "aspect of the monkey") {}
    };

    class AspectOfTheBeastTrigger : public BuffTrigger
    {
    public:
        AspectOfTheBeastTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "aspect of the beast") {}
    };

    class AspectOfTheCheetahTrigger : public BuffTrigger
    {
    public:
        AspectOfTheCheetahTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "aspect of the cheetah") {}
    };

    class AspectOfTheDragonhawkTrigger : public BuffTrigger
    {
    public:
        AspectOfTheDragonhawkTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "aspect of the dragonhawk") {}
    
        bool IsActive() override
        {
            return BuffTrigger::IsActive() && !ai->HasAura("aspect of the hawk", bot);
        }
    };

    BEGIN_TRIGGER(HuntersPetDeadTrigger, Trigger)
    END_TRIGGER()

    BEGIN_TRIGGER(HuntersPetLowHealthTrigger, Trigger)
    END_TRIGGER()

    class BlackArrowTrigger : public DebuffTrigger
    {
    public:
        BlackArrowTrigger(PlayerbotAI* ai) : DebuffTrigger(ai, "black arrow") {}
    };

    SNARE_TRIGGER(BlackArrowSnareTrigger, "black arrow");

    class HuntersMarkTrigger : public DebuffTrigger
    {
    public:
        HuntersMarkTrigger(PlayerbotAI* ai) : DebuffTrigger(ai, "hunter's mark") {}
    };

    class FreezingTrapTrigger : public HasCcTargetTrigger
    {
    public:
        FreezingTrapTrigger(PlayerbotAI* ai) : HasCcTargetTrigger(ai, "freezing trap") {}

#ifdef MANGOSBOT_ZERO
        bool IsActive() override
        {
            if (!bot->IsInCombat() && sPlayerbotAIConfig.smartRtiAndCc)
                return HasCcTargetTrigger::IsActive();

            // Check if feign death is known and not on cooldown
            if (bot->HasSpell(5384) && sServerFacade.IsSpellReady(bot, 5384))
            {
                return HasCcTargetTrigger::IsActive();
            }

            return false;
        }
#endif
    };

    class FrostTrapTrigger : public MeleeLightAoeTrigger
    {
    public:
        FrostTrapTrigger(PlayerbotAI* ai, std::string spell = "frost trap") : MeleeLightAoeTrigger(ai), trapSpell(spell) {}

        bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            if (!bot->HasSpell(5384) || !sServerFacade.IsSpellReady(bot, 5384))
            {
                return false;
            }
#endif
            uint32 spellId = AI_VALUE2(uint32, "spell id", trapSpell);
            return spellId && sServerFacade.IsSpellReady(bot, spellId) && MeleeLightAoeTrigger::IsActive();
        }

    private:
        std::string trapSpell;
    };

    class ExplosiveTrapTrigger : public RangedMediumAoeTrigger
    {
    public:
        ExplosiveTrapTrigger(PlayerbotAI* ai, std::string spell = "explosive trap") : RangedMediumAoeTrigger(ai), trapSpell(spell) {}

        bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            if (!bot->HasSpell(5384) || !sServerFacade.IsSpellReady(bot, 5384))
            {
                return false;
            }
#endif
            uint32 spellId = AI_VALUE2(uint32, "spell id", trapSpell);
            return spellId && sServerFacade.IsSpellReady(bot, spellId) && RangedMediumAoeTrigger::IsActive();
        }

    private:
        std::string trapSpell;
    };

    class RapidFireTrigger : public BoostTrigger
    {
    public:
        RapidFireTrigger(PlayerbotAI* ai) : BoostTrigger(ai, "rapid fire") {}
    };

    class TrueshotAuraTrigger : public BuffTrigger
    {
    public:
        TrueshotAuraTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "trueshot aura") {}
    };

    class SerpentStingOnAttackerTrigger : public DebuffOnAttackerTrigger
    {
    public:
        SerpentStingOnAttackerTrigger(PlayerbotAI* ai) : DebuffOnAttackerTrigger(ai, "serpent sting") {}
        virtual bool IsActive() override;
    };

    class ViperStingOnAttackerTrigger : public DebuffOnAttackerTrigger
    {
    public:
        ViperStingOnAttackerTrigger(PlayerbotAI* ai) : DebuffOnAttackerTrigger(ai, "viper sting") {}
        virtual bool IsActive() override;
    };

    BEGIN_TRIGGER(HunterPetNotHappy, Trigger)
    END_TRIGGER()

    class ConsussiveShotSnareTrigger : public SnareTargetTrigger
    {
    public:
        ConsussiveShotSnareTrigger(PlayerbotAI* ai) : SnareTargetTrigger(ai, "concussive shot") {}
    };

    SNARE_TRIGGER(ScatterShotSnareTrigger, "scatter shot");
    SNARE_TRIGGER(WingClipSnareTrigger, "wing clip");

    class ScareBeastTrigger : public HasCcTargetTrigger
    {
    public:
        ScareBeastTrigger(PlayerbotAI* ai) : HasCcTargetTrigger(ai, "scare beast") {}
    };

    class HunterLowAmmoTrigger : public AmmoCountTrigger
    {
    public:
        HunterLowAmmoTrigger(PlayerbotAI* ai) : AmmoCountTrigger(ai, "ammo", 1, 30) {}
        virtual bool IsActive() override { return bot->GetGroup() && (AI_VALUE2(uint32, "item count", "ammo") < 100) && (AI_VALUE2(uint32, "item count", "ammo") > 0); }
    };

    class HunterNoAmmoTrigger : public AmmoCountTrigger
    {
    public:
        HunterNoAmmoTrigger(PlayerbotAI* ai) : AmmoCountTrigger(ai, "ammo", 1, 3) {}
        bool IsActive() override;
    };
    class HunterHasAmmoTrigger : public AmmoCountTrigger
    {
    public:
        HunterHasAmmoTrigger(PlayerbotAI* ai) : AmmoCountTrigger(ai, "ammo", 1, 10) {}
        virtual bool IsActive() override { return !AmmoCountTrigger::IsActive(); }
    };

    class SwitchToRangedTrigger : public Trigger
    {
    public:
        SwitchToRangedTrigger(PlayerbotAI* ai) : Trigger(ai, "switch to ranged", 1) {}

        bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            bool hasAmmo = ai->HasCheat(BotCheatMask::item) || AI_VALUE2(uint32, "item count", "ammo");
#else
            bool hasAmmo = ai->HasCheat(BotCheatMask::item) || bot->HasAura(46699) || AI_VALUE2(uint32, "item count", "ammo");
#endif
            if (!hasAmmo)
                return false;

            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            float distance = AI_VALUE2(float, "distance", "current target");
            return target && ai->HasStrategy("close", BotState::BOT_STATE_COMBAT) &&
                ((target->GetVictim() != bot && distance > 8.0f) ||
                (target->IsImmobilizedState() && distance > 8.0f) ||
                ((target->GetSpeed(MOVE_RUN) <= (bot->GetSpeed(MOVE_RUN) / 2) && !((!bot->GetPet() || bot->GetPet()->IsDead()) && target->IsCreature() && target->GetHealthPercent() < 50.f && target->GetHealth() < bot->GetHealth())) && distance > 8.0f) ||
                distance > 8.5f);
        }
    };

    class SwitchToRangedNonCombatTrigger : public Trigger
    {
    public:
        SwitchToRangedNonCombatTrigger(PlayerbotAI* ai) : Trigger(ai, "switch to ranged non combat", 2) {}

        bool IsActive() override
        {
            if (bot->IsInCombat() || !ai->HasStrategy("close", BotState::BOT_STATE_COMBAT))
                return false;
#ifdef MANGOSBOT_ZERO
            return ai->HasCheat(BotCheatMask::item) || AI_VALUE2(uint32, "item count", "ammo") > 0;
#else
            return ai->HasCheat(BotCheatMask::item) || bot->HasAura(46699) || AI_VALUE2(uint32, "item count", "ammo") > 0;
#endif
        }
    };

    class SwitchToMeleeTrigger : public Trigger
    {
    public:
        SwitchToMeleeTrigger(PlayerbotAI* ai) : Trigger(ai, "switch to melee", 1) {}

        bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            bool hasAmmo = ai->HasCheat(BotCheatMask::item) || AI_VALUE2(uint32, "item count", "ammo");
#else
            bool hasAmmo = ai->HasCheat(BotCheatMask::item) || bot->HasAura(46699) || AI_VALUE2(uint32, "item count", "ammo");
#endif
            if (!hasAmmo)
                return true;

            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (!target || !ai->HasStrategy("ranged", BotState::BOT_STATE_COMBAT))
                return false;

            float distance = AI_VALUE2(float, "distance", "current target");
            if (!sServerFacade.IsDistanceLessOrEqualThan(distance, 8.0f))
                return false;

            // If a tank or pet holds aggro (victim != bot), stay in ranged strategy so positioning steps back past 8y
            if (target->GetVictim() != bot)
                return false;

            return ((target->GetSpeed(MOVE_RUN) > (bot->GetSpeed(MOVE_RUN) / 2)) ||
                ((!bot->GetPet() || bot->GetPet()->IsDead()) && target->GetHealthPercent() < 50.f && target->IsCreature() && target->GetHealth() < bot->GetHealth())) &&
                !target->IsImmobilizedState() &&
                target->GetVictim() == bot;
        }
    };

    CAN_CAST_TRIGGER(ChimeraShotCanCastTrigger, "chimera shot");
    CAN_CAST_TRIGGER(ExplosiveShotCanCastTrigger, "explosive shot");
    CAN_CAST_TRIGGER(MultishotCanCastTrigger, "multi-shot");
    CAN_CAST_TRIGGER(SteadyShotCanCastTrigger, "steady shot");
    CAN_CAST_TRIGGER(ArcaneShotTrigger, "arcane shot");
#ifdef MANGOSBOT_TWO
    BOOST_TRIGGER(KillCommandBoostTrigger, "kill command");
#else
    CAN_CAST_TRIGGER(KillCommandBoostTrigger, "kill command");
#endif
    SNARE_TRIGGER(IntimidationSnareTrigger, "intimidation");
    CAN_CAST_TRIGGER(CounterattackCanCastTrigger, "counterattack");
    SNARE_TRIGGER(WybernStingSnareTrigger, "wyvern sting");
    CAN_CAST_TRIGGER(MongooseBiteCastTrigger, "mongoose bite");
    BOOST_TRIGGER(BestialWrathBoostTrigger, "bestial wrath");

    INTERRUPT_TRIGGER(SilencingShotInterruptTrigger, "silencing shot");
    INTERRUPT_HEALER_TRIGGER(SilencingShotInterruptHealerTrigger, "silencing shot");

    class ViperStingTrigger : public DebuffTrigger
    {
    public:
        ViperStingTrigger(PlayerbotAI* ai) : DebuffTrigger(ai, "viper sting") {}

        virtual bool IsActive() override
        {
            return DebuffTrigger::IsActive() && AI_VALUE2(uint8, "mana", "current target") >= 10;
        }
    };

    class AimedShotTrigger : public Trigger
    {
    public:
        AimedShotTrigger(PlayerbotAI* ai) : Trigger(ai, "aimed shot", 2) {}
        virtual std::string GetTargetName() override { return "current target"; }

        virtual bool IsActive() override
        {
            if (!bot->HasSpell(19434) || !bot->IsSpellReady(19434))
                return false;

            Unit* target = GetTarget();
            if (!target)
                return false;

            float distanceTo = AI_VALUE2(float, "distance", GetTargetName());
            if (target->GetSelectionGuid() != bot->GetObjectGuid() && sServerFacade.IsDistanceGreaterOrEqualThan(distanceTo, 8.0f))
                return true;

            // victim
            if (target->GetSelectionGuid() == bot->GetObjectGuid())
            {
                if (sServerFacade.IsDistanceGreaterOrEqualThan(distanceTo, 15.0f))
                    return true;
            }
            return false;
        }
    };

    class HunterHasDismissedPetTrigger : public Trigger
    {
    public:
        HunterHasDismissedPetTrigger(PlayerbotAI* ai) : Trigger(ai, "has dismissed pet", 5) {}
        virtual bool IsActive() override;
    };

    class HunterNoPet : public Trigger 
    {
    public:
        HunterNoPet(PlayerbotAI* ai) : Trigger(ai, "no pet", 5) {}
        virtual bool IsActive() override;
    };

    class StealthedNearbyTrigger : public Trigger 
    {
    public:
        StealthedNearbyTrigger(PlayerbotAI* ai) : Trigger(ai, "stealthed nearby", 5) {}
        virtual bool IsActive() override
        {
            if (!bot->HasSpell(1543))
                return false;

            Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "nearest stealthed unit"));
            return target;
        }
    };
}

