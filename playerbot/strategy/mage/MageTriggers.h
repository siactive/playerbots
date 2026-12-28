#pragma once
#include "playerbot/strategy/triggers/GenericTriggers.h"

namespace ai
{
    DEFLECT_TRIGGER(FireWardTrigger, "fire ward");
    DEFLECT_TRIGGER(FrostWardTrigger, "frost ward");
    SNARE_TRIGGER(FrostboltSnareTrigger, "frostbolt");

    class BlinkTrigger : public Trigger
    {
    public:
        BlinkTrigger(PlayerbotAI* ai) : Trigger(ai, "blink", 2) {}

        virtual bool IsActive() override
        {
            return bot->HasAuraType(SPELL_AURA_MOD_ROOT) ||
                   bot->HasAuraType(SPELL_AURA_MOD_STUN);
        }
    };

    class ArcaneIntellectOnPartyTrigger : public BuffOnPartyTrigger
    {
    public:
        ArcaneIntellectOnPartyTrigger(PlayerbotAI* ai) : BuffOnPartyTrigger(ai, "arcane intellect", 4) {}
        virtual bool IsActive() override { return BuffOnPartyTrigger::IsActive() && !ai->HasAura("arcane brilliance", GetTarget()); }
    };

    class ArcaneIntellectTrigger : public BuffTrigger 
    {
    public:
        ArcaneIntellectTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "arcane intellect", 4) {}
        virtual bool IsActive() override { return BuffTrigger::IsActive() && !ai->HasAura("arcane brilliance", GetTarget()); }
    };

    class ArcaneBrillianceOnPartyTrigger : public GreaterBuffOnPartyTrigger
    {
    public:
        ArcaneBrillianceOnPartyTrigger(PlayerbotAI* ai) : GreaterBuffOnPartyTrigger(ai, "arcane brilliance", "arcane intellect", 4) {}
    };

    class AnyMageArmorTrigger : public BuffTrigger 
    {
    public:
        AnyMageArmorTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "any mage armor", 5) {}
        virtual bool IsActive() override;
    };

    class MageArmorTrigger : public BuffTrigger
    {
    public:
        MageArmorTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "mage armor", 5) {}
        virtual bool IsActive() override;
    };

    class IceArmorTrigger : public BuffTrigger
    {
    public:
        IceArmorTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "ice armor", 5) {}
        virtual bool IsActive() override;
    };

    class MoltenArmorTrigger : public BuffTrigger
    {
    public:
        MoltenArmorTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "molten armor", 5) {}
        virtual bool IsActive() override;
    };

    class FireballTrigger : public DebuffTrigger 
    {
    public:
        FireballTrigger(PlayerbotAI* ai) : DebuffTrigger(ai, "fireball") {}
	};

    class PyroblastTrigger : public DebuffTrigger 
    {
    public:
        PyroblastTrigger(PlayerbotAI* ai) : DebuffTrigger(ai, "pyroblast", 10) {}
#ifdef MANGOSBOT_ZERO
        virtual bool IsActive() override
        {
            if (!DebuffTrigger::IsActive())
                return false;
            Unit* target = GetTarget();
            // Never hard-cast 6s Pyroblast mid-fight; allow only as an opener on an unengaged 100% HP target (PoM has its own trigger).
            return target && target->GetHealthPercent() >= 99.0f && (!target->IsInCombat() || !target->GetVictim());
        }
#endif
    };

    class MissileBarrageTrigger : public HasAuraTrigger 
    {
    public:
        MissileBarrageTrigger(PlayerbotAI* ai) : HasAuraTrigger(ai, "missile barrage") {}
    };

    class ArcaneBlastTrigger : public BuffTrigger 
    {
    public:
        ArcaneBlastTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "arcane blast") {}
        virtual bool IsActive() override;
    };

    class ArcaneBlastFullTrigger : public BuffTrigger
    {
    public:
        ArcaneBlastFullTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "arcane blast") {}
        virtual bool IsActive() override;
    };

    class CounterspellInterruptSpellTrigger : public InterruptSpellTrigger
    {
    public:
        CounterspellInterruptSpellTrigger(PlayerbotAI* ai) : InterruptSpellTrigger(ai, "counterspell") {}
    };

    class CombustionTrigger : public BoostTrigger
    {
    public:
        CombustionTrigger(PlayerbotAI* ai) : BoostTrigger(ai, "combustion") {}
    };

    class IcyVeinsTrigger : public BoostTrigger
    {
    public:
        IcyVeinsTrigger(PlayerbotAI* ai) : BoostTrigger(ai, "icy veins") {}
    };

    BOOST_TRIGGER(WaterElementalBoostTrigger, "summon water elemental");

    class PolymorphTrigger : public HasCcTargetTrigger
    {
    public:
        PolymorphTrigger(PlayerbotAI* ai) : HasCcTargetTrigger(ai, "polymorph") {}
    };

    class RemoveCurseTrigger : public NeedCureTrigger
    {
    public:
        RemoveCurseTrigger(PlayerbotAI* ai) : NeedCureTrigger(ai, "remove curse", DISPEL_CURSE) {}
    };

    class PartyMemberRemoveCurseTrigger : public PartyMemberNeedCureTrigger
    {
    public:
        PartyMemberRemoveCurseTrigger(PlayerbotAI* ai) : PartyMemberNeedCureTrigger(ai, "remove curse", DISPEL_CURSE) {}
    };

    class SpellstealTrigger : public TargetAuraDispelTrigger
    {
    public:
        SpellstealTrigger(PlayerbotAI* ai) : TargetAuraDispelTrigger(ai, "spellsteal", DISPEL_MAGIC) {}
    };

    class CounterspellEnemyHealerTrigger : public InterruptEnemyHealerTrigger
    {
    public:
        CounterspellEnemyHealerTrigger(PlayerbotAI* ai) : InterruptEnemyHealerTrigger(ai, "counterspell") {}
    };

    class ArcanePowerTrigger : public BoostTrigger
    {
    public:
        ArcanePowerTrigger(PlayerbotAI* ai) : BoostTrigger(ai, "arcane power") {}
    };

    class PresenceOfMindTrigger : public BoostTrigger
    {
    public:
        PresenceOfMindTrigger(PlayerbotAI* ai) : BoostTrigger(ai, "presence of mind") {}
    };

    HAS_AURA_TRIGGER(PresenceOfMindAuraTrigger, "presence of mind");

    class ManaShieldTrigger : public BuffTrigger
    {
    public:
        ManaShieldTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "mana shield", 5) {}
        virtual bool IsActive() override;
    };

    class IceBarrierTrigger : public BuffTrigger
    {
    public:
        IceBarrierTrigger(PlayerbotAI* ai) : BuffTrigger(ai, "ice barrier", 5) {}
    };

    class FireSpellsLocked : public Trigger
    {
    public:
        FireSpellsLocked(PlayerbotAI* ai) : Trigger(ai, "fire spells locked", 2) {}

        virtual bool IsActive() override
        {
            // Fireball has 0s CD; if Frostbolt IS ready (so not on GCD or globally silenced) while Fireball is not, Fire school is locked.
            uint32 fbId = AI_VALUE2(uint32, "spell id", "fireball");
            uint32 frId = AI_VALUE2(uint32, "spell id", "frostbolt");
            if (!fbId || !frId)
                return false;
            return bot->IsSpellReady(frId) && !bot->IsSpellReady(fbId);
        }
    };

    class FrostSpellsLocked : public Trigger
    {
    public:
        FrostSpellsLocked(PlayerbotAI* ai) : Trigger(ai, "frost spells locked", 2) {}

        virtual bool IsActive() override
        {
            // Frostbolt has 0s CD; if Fireball IS ready (not on GCD or silenced) while Frostbolt is not, Frost school is locked.
            uint32 frId = AI_VALUE2(uint32, "spell id", "frostbolt");
            uint32 fbId = AI_VALUE2(uint32, "spell id", "fireball");
            if (!frId || !fbId)
                return false;
            return bot->IsSpellReady(fbId) && !bot->IsSpellReady(frId);
        }
    };

    class IceLanceTrigger : public Trigger
    {
    public:
        IceLanceTrigger(PlayerbotAI* ai) : Trigger(ai, "ice lance") {}
        bool IsActive() override;
        std::string GetTargetName() override { return "current target"; }
    };

    BUFF_TRIGGER(MirrorImageTrigger, "mirror image");
    BUFF_TRIGGER_A(HotStreakTrigger, "hot streak");
    BUFF_TRIGGER_A(FireballOrFrostfireBoltFreeTrigger, "fireball!");
    DEBUFF_TRIGGER_A(NoImprovedScorchDebuffTrigger, "improved scorch");
    HAS_AURA_TRIGGER(FingersOfFrostTrigger, "fingers of frost");

    class NoFireVulnerabilityTrigger : public Trigger
    {
    public:
        NoFireVulnerabilityTrigger(PlayerbotAI* ai) : Trigger(ai, "no fire vulnerability") {}

        virtual bool IsActive() override
        {
            // Required non-player high-HP/boss/elite target (don't spend 5 Scorches on short-lived trash)
            Unit* target = GetTarget();
            if (target && !target->IsPlayer() && target->GetMaxHealth() >= bot->GetMaxHealth() * 3)
            {
                // Required Improved Scorch talent
                if (bot->HasSpell(11095) || bot->HasSpell(12872) || bot->HasSpell(12873))
                {
                    // Check if have max stacks of fire vulnerability expiring in less than 7 seconds
                    Aura* aura = ai->GetAura(22959, target);
                    if (aura)
                    {
                        // Check if the stack is at the maximum
                        const uint32 maxStackAmount = aura->GetSpellProto()->StackAmount;
                        const uint32 stackAmount = aura->GetHolder()->GetStackAmount();
                        if (stackAmount >= maxStackAmount)
                        {
                            // Check if the aura is about to expire
                            if (aura->GetHolder()->GetAuraDuration() > 7000)
                            {
                                return false;
                            }
                        }
                    }

                    return true;
                }                    
            }

            return false;
        }

        virtual std::string GetTargetName() override { return "current target"; }
    };

    class LivingBombTrigger : public DebuffTrigger 
    {
    public:
        LivingBombTrigger(PlayerbotAI* ai) : DebuffTrigger(ai, "living bomb") {}
    };

    class ColdSnapTrigger : public Trigger
    {
    public:
        ColdSnapTrigger(PlayerbotAI* ai) : Trigger(ai, "cold snap", 2) {}

        virtual bool IsActive() override
        {
#ifdef MANGOSBOT_ZERO
            // Classic 1.12.1: Cold Snap is 12472 (Ice Block is 11958). IsSpellReady(12472) guarantees GCD is expired & Frost isn't locked.
            if (!bot->HasSpell(12472) || !bot->IsSpellReady(12472))
                return false;

            if (bot->HasSpell(11958) && !bot->IsSpellReady(11958)) // Ice Block on CD
                return true;

            uint32 ibId = AI_VALUE2(uint32, "spell id", "ice barrier");
            if (ibId && !bot->IsSpellReady(ibId) && !ai->HasAura("ice barrier", bot))
                return true;

            uint32 fnId = AI_VALUE2(uint32, "spell id", "frost nova");
            if (fnId && !bot->IsSpellReady(fnId) && bot->GetHealthPercent() < 60.0f)
                return true;

            return false;
#else
            return !bot->IsSpellReady(12472)    //icy veins on cooldown
                && bot->IsSpellReady(11958);    //cold snap not on cooldown
#endif
        }
    };

    class NoFoodTrigger : public Trigger
    {
    public:
        NoFoodTrigger(PlayerbotAI* ai) : Trigger(ai, "no food trigger", 5) {}

        virtual bool IsActive() override
        {
            return !ai->HasCheat(BotCheatMask::item) && AI_VALUE2(std::list<Item*>, "inventory items", "conjured food").empty();
        }
    };

    class NoDrinkTrigger : public Trigger
    {
    public:
        NoDrinkTrigger(PlayerbotAI* ai) : Trigger(ai, "no drink trigger", 5) {}

        virtual bool IsActive() override
        {
            return !ai->HasCheat(BotCheatMask::item) && AI_VALUE2(std::list<Item*>, "inventory items", "conjured water").empty();
        }
    };

    class NoManaGemTrigger : public Trigger
    {
    public:
        NoManaGemTrigger(PlayerbotAI* ai) : Trigger(ai, "no mana gem trigger", 5) {}

        virtual bool IsActive() override
        {
            if (!ai->HasCheat(BotCheatMask::item))
            {
                uint32 itemId = 0;
                const uint32 level = bot->GetLevel();
                const std::vector<uint32> manaGemIds = { 5514, 5513, 8007, 8008, 22044, 33312 };
                for (const uint32 manaGemId : manaGemIds)
                {
                    if (bot->HasItemCount(manaGemId, 1))
                    {
                        return false;
                    }
                }

                return true;
            }

            return false;
        }
    };

    class EvocationTrigger : public Trigger
    {
    public:
        EvocationTrigger(PlayerbotAI* ai) : Trigger(ai, "evocation") {}
        bool IsActive() override;
    };
}
