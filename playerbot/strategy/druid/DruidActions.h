#pragma once
#include "playerbot/strategy/actions/GenericActions.h"

namespace ai
{
	class CastFaerieFireAction : public CastRangedDebuffSpellAction
	{
	public:
		CastFaerieFireAction(PlayerbotAI* ai) : CastRangedDebuffSpellAction(ai, "faerie fire") {}
	};

    class CastFaerieFireFeralAction : public CastRangedDebuffSpellAction
    {
    public:
        CastFaerieFireFeralAction(PlayerbotAI* ai) : CastRangedDebuffSpellAction(ai, "faerie fire (feral)") {}
    };

	class CastRejuvenationAction : public CastHealingSpellAction 
	{
	public:
		CastRejuvenationAction(PlayerbotAI* ai) : CastHealingSpellAction(ai, "rejuvenation", 15, HealingManaEfficiency::VERY_HIGH) {}
	};

	class CastRegrowthAction : public CastHealingSpellAction 
	{
	public:
		CastRegrowthAction(PlayerbotAI* ai) : CastHealingSpellAction(ai, "regrowth", 35, HealingManaEfficiency::LOW) {}
#ifdef MANGOSBOT_ZERO
        bool isUseful() override { return !bot->HasAura(17116) && CastHealingSpellAction::isUseful(); } // save Nature's Swiftness for Healing Touch
#endif
	};

    class CastSwiftmendAction : public CastHealingSpellAction 
	{
	public:
        CastSwiftmendAction(PlayerbotAI* ai) : CastHealingSpellAction(ai, "swiftmend") {}
        virtual bool isPossible() override
		{
            return CastHealingSpellAction::isPossible() && (ai->HasAura("regrowth", GetTarget()) || ai->HasAura("rejuvenation", GetTarget()));
		}
	};

    class CastHealingTouchAction : public CastHealingSpellAction 
	{
    public:
        CastHealingTouchAction(PlayerbotAI* ai) : CastHealingSpellAction(ai, "healing touch", 50, HealingManaEfficiency::HIGH) {}
    };

    class CastRejuvenationOnPartyAction : public HealHotPartyMemberAction
    {
    public:
        CastRejuvenationOnPartyAction(PlayerbotAI* ai) : HealHotPartyMemberAction(ai, "rejuvenation", 15, HealingManaEfficiency::VERY_HIGH) {}
    };

    class CastRegrowthOnPartyAction : public HealHotPartyMemberAction
    {
    public:
        CastRegrowthOnPartyAction(PlayerbotAI* ai) : HealHotPartyMemberAction(ai, "regrowth", 35, HealingManaEfficiency::LOW) {}
#ifdef MANGOSBOT_ZERO
        bool isUseful() override { return !bot->HasAura(17116) && HealHotPartyMemberAction::isUseful(); } // save Nature's Swiftness for Healing Touch
#endif
    };

    class CastSwiftmendOnPartyAction : public HealPartyMemberAction
    {
    public:
        CastSwiftmendOnPartyAction(PlayerbotAI* ai) : HealPartyMemberAction(ai, "swiftmend") {}
        virtual bool isPossible() override
        {
            return HealPartyMemberAction::isPossible() && (ai->HasAura("regrowth", GetTarget()) || ai->HasAura("rejuvenation", GetTarget()));
        }
    };

    class CastHealingTouchOnPartyAction : public HealPartyMemberAction
    {
    public:
        CastHealingTouchOnPartyAction(PlayerbotAI* ai) : HealPartyMemberAction(ai, "healing touch", 50, HealingManaEfficiency::HIGH) {}
    };

	class CastReviveAction : public ResurrectPartyMemberAction
	{
	public:
		CastReviveAction(PlayerbotAI* ai) : ResurrectPartyMemberAction(ai, "revive") {}

		virtual NextAction** getPrerequisites() 
		{
			return NextAction::merge( NextAction::array(0, new NextAction("restoration caster form"), NULL), ResurrectPartyMemberAction::getPrerequisites());
		}
	};

	class CastRebirthAction : public CastSpellTargetAction
	{
	public:
		CastRebirthAction(PlayerbotAI* ai) : CastSpellTargetAction(ai, "rebirth", "revive targets") {}
        std::string GetReachActionName() override { return "reach party member to heal"; }
        std::string GetTargetName() override { return "party member to resurrect"; }
        ActionThreatType getThreatType() override { return ActionThreatType::ACTION_THREAT_NONE; }
        bool isUseful() override
        {
            if (!CastSpellTargetAction::isUseful())
                return false;

            // Out of combat: save 30m Rebirth CD if an alive Priest/Paladin/Shaman in the group can normal-rez.
            if (!bot->IsInCombat())
            {
                if (Group* group = bot->GetGroup())
                {
                    for (GroupReference* itr = group->GetFirstMember(); itr != nullptr; itr = itr->next())
                    {
                        Player* member = itr->getSource();
                        if (!member || member == bot || !member->IsAlive() || !member->IsInWorld())
                            continue;
                        if (member->GetMapId() != bot->GetMapId())
                            continue;
                        uint8 cls = member->getClass();
                        if (cls == CLASS_PRIEST || cls == CLASS_PALADIN || cls == CLASS_SHAMAN)
                            return false;
                    }
                }
            }

            return true;
        }
	};

	BUFF_ACTION(CastMarkOfTheWildAction, "mark of the wild");
	BUFF_PARTY_ACTION(CastMarkOfTheWildOnPartyAction, "mark of the wild");
	GREATER_BUFF_PARTY_ACTION(CastGiftOfTheWildOnPartyAction, "gift of the wild", "mark of the wild");

	class CastSurvivalInstinctsAction : public CastBuffSpellAction 
	{
	public:
		CastSurvivalInstinctsAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "survival instincts") {}
	};

	class CastThornsAction : public CastBuffSpellAction 
	{
	public:
		CastThornsAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "thorns") {}
	};

    class CastThornsOnPartyAction : public BuffOnTankAction 
	{
    public:
        CastThornsOnPartyAction(PlayerbotAI* ai) : BuffOnTankAction(ai, "thorns") {}
    };

	class CastOmenOfClarityAction : public CastBuffSpellAction 
	{
	public:
	    CastOmenOfClarityAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "omen of clarity") {}
		virtual bool isUseful() override { return CastBuffSpellAction::isUseful() && ai->HasSpell("omen of clarity"); }
	};

	class CastWrathAction : public CastSpellAction
	{
	public:
		CastWrathAction(PlayerbotAI* ai) : CastSpellAction(ai, "wrath") {}
	};

	class CastStarfallAction : public CastSpellAction
	{
	public:
		CastStarfallAction(PlayerbotAI* ai) : CastSpellAction(ai, "starfall") {}
	};

	class CastHurricaneAction : public CastSpellAction
	{
	public:
	    CastHurricaneAction(PlayerbotAI* ai) : CastSpellAction(ai, "hurricane") {}
	};

	class CastMoonfireAction : public CastRangedDebuffSpellAction
	{
	public:
		CastMoonfireAction(PlayerbotAI* ai) : CastRangedDebuffSpellAction(ai, "moonfire") {}
	};

	class CastInsectSwarmAction : public CastRangedDebuffSpellAction
	{
	public:
		CastInsectSwarmAction(PlayerbotAI* ai) : CastRangedDebuffSpellAction(ai, "insect swarm") {}
	};

	class CastStarfireAction : public CastSpellAction
	{
	public:
		CastStarfireAction(PlayerbotAI* ai) : CastSpellAction(ai, "starfire") {}
	};

	class CastEntanglingRootsAction : public CastSpellAction
	{
	public:
		CastEntanglingRootsAction(PlayerbotAI* ai) : CastSpellAction(ai, "entangling roots") {}
	};

    class CastEntanglingRootsCcAction : public CastCrowdControlSpellAction
    {
    public:
        CastEntanglingRootsCcAction(PlayerbotAI* ai) : CastCrowdControlSpellAction(ai, "entangling roots") {}
    };

	SNARE_ACTION(CastEntanglingRootsSnareAction, "entangling roots");

    class CastHibernateAction : public CastSpellAction
	{
	public:
        CastHibernateAction(PlayerbotAI* ai) : CastSpellAction(ai, "hibernate") {}
	};

    class CastHibernateCcAction : public CastCrowdControlSpellAction
    {
    public:
        CastHibernateCcAction(PlayerbotAI* ai) : CastCrowdControlSpellAction(ai, "hibernate") {}
    };

    class CastNaturesGraspAction : public CastBuffSpellAction
	{
	public:
        CastNaturesGraspAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "nature's grasp") {}
	};

	class CastCurePoisonAction : public CastCureSpellAction
	{
	public:
		CastCurePoisonAction(PlayerbotAI* ai) : CastCureSpellAction(ai, "cure poison") {}
        virtual bool isUseful() override { return !(ai->IsTank(bot) && bot->IsInCombat()) && CastCureSpellAction::isUseful(); }
	};

    class CastCurePoisonOnPartyAction : public CurePartyMemberAction
    {
    public:
        CastCurePoisonOnPartyAction(PlayerbotAI* ai) : CurePartyMemberAction(ai, "cure poison", DISPEL_POISON) {}
        virtual bool isUseful() override { return !(ai->IsTank(bot) && bot->IsInCombat()) && CurePartyMemberAction::isUseful(); }
    };

	class CastAbolishPoisonAction : public CastCureSpellAction
	{
	public:
		CastAbolishPoisonAction(PlayerbotAI* ai) : CastCureSpellAction(ai, "abolish poison") {}
        virtual bool isUseful() override { return !(ai->IsTank(bot) && bot->IsInCombat()) && CastCureSpellAction::isUseful(); }
	};

    class CastAbolishPoisonOnPartyAction : public CurePartyMemberAction
    {
    public:
        CastAbolishPoisonOnPartyAction(PlayerbotAI* ai) : CurePartyMemberAction(ai, "abolish poison", DISPEL_POISON) {}
        virtual bool isUseful() override { return !(ai->IsTank(bot) && bot->IsInCombat()) && CurePartyMemberAction::isUseful(); }
    };

    class CastRemoveCurseAction : public CastCureSpellAction
    {
    public:
        CastRemoveCurseAction(PlayerbotAI* ai) : CastCureSpellAction(ai, "remove curse") {}
        virtual bool isUseful() override { return !(ai->IsTank(bot) && bot->IsInCombat()) && CastCureSpellAction::isUseful(); }
    };

    class CastRemoveCurseOnPartyAction : public CurePartyMemberAction
    {
    public:
        CastRemoveCurseOnPartyAction(PlayerbotAI* ai) : CurePartyMemberAction(ai, "remove curse", DISPEL_CURSE) {}
        virtual bool isUseful() override { return !(ai->IsTank(bot) && bot->IsInCombat()) && CurePartyMemberAction::isUseful(); }
    };

    class CastBarkskinAction : public CastBuffSpellAction
    {
    public:
        CastBarkskinAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "barkskin") {}
    };

    class CastInnervateAction : public CastSpellTargetAction
    {
    public:
        CastInnervateAction(PlayerbotAI* ai) : CastSpellTargetAction(ai, "innervate", "boost targets", true, true) {}
        std::string GetTargetName() override { return "self target"; }
        std::string GetReachActionName() override { return ""; }

        static Unit* FindInnervateTarget(PlayerbotAI* ai, uint32 spellId = 0);

        Unit* GetTarget() override { return FindInnervateTarget(ai, GetSpellID()); }
    };

    class CastTranquilityAction : public CastAoeHealSpellAction
    {
    public:
        CastTranquilityAction(PlayerbotAI* ai) : CastAoeHealSpellAction(ai, "tranquility") {}
        virtual std::string GetTargetName() override { return "self target"; }
    };

    class CastNaturesSwiftnessAction : public CastBuffSpellAction
    {
    public:
        CastNaturesSwiftnessAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "nature's swiftness") {}
    };

	class CastBearFormAction : public CastBuffSpellAction
	{
	public:
		CastBearFormAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "bear form") {}

		virtual bool isPossible()
		{
			return CastBuffSpellAction::isPossible() && !ai->HasAura("dire bear form", GetTarget());
		}

		virtual bool isUseful()
		{
			return CastBuffSpellAction::isUseful() && !ai->HasAura("dire bear form", GetTarget());
		}
	};

	class CastDireBearFormAction : public CastBuffSpellAction
	{
	public:
		CastDireBearFormAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "dire bear form") {}

		virtual NextAction** getAlternatives() 
		{
			return NextAction::merge(NextAction::array(0, new NextAction("bear form"), NULL), CastSpellAction::getAlternatives());
		}
	};

	class CastCatFormAction : public CastBuffSpellAction
	{
	public:
		CastCatFormAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "cat form") {}
	};

	class CastTreeFormAction : public CastBuffSpellAction
	{
	public:
		CastTreeFormAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "tree of life") {}
	};

	class CastMoonkinFormAction : public CastBuffSpellAction
	{
	public:
		CastMoonkinFormAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "moonkin form") {}
	};

	class CastAquaticFormAction : public CastBuffSpellAction
	{
	public:
		CastAquaticFormAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "aquatic form") {}
	};

	class CastTravelFormAction : public CastBuffSpellAction
	{
	public:
		CastTravelFormAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "travel form") {}
		
		virtual bool isUseful()
		{
			bool firstmount = bot->GetLevel() >=
#ifdef MANGOSBOT_ZERO
				40
#else
#ifdef MANGOSBOT_ONE
				30
#else
				20
#endif
#endif
				;

			// useful if no mount or with wsg flag
			return !bot->IsMounted() || !firstmount;
		}
	};

	class CastCasterFormAction : public CastBuffSpellAction
	{
	public:
		CastCasterFormAction(PlayerbotAI* ai, std::string spell = "caster form") : CastBuffSpellAction(ai, spell) {}

		virtual bool isUseful() override
		{
			return ai->HasAnyAuraOf(GetTarget(), "dire bear form", "bear form", "cat form", "travel form", "aquatic form", "flight form", "swift flight form", "moonkin form", "tree of life", NULL);
		}

		virtual bool isPossible() { return true; }

		virtual bool Execute(Event& event);
	};

    class CastBalanceCasterFormAction : public CastCasterFormAction
	{
	public:
		CastBalanceCasterFormAction(PlayerbotAI* ai) : CastCasterFormAction(ai, "balance caster form") {}

		bool isUseful() override
		{
			return ai->HasAnyAuraOf(GetTarget(), "dire bear form", "bear form", "cat form", "travel form", "aquatic form", "flight form", "swift flight form", "tree of life", NULL);
		}
	};

    class CastRestorationCasterFormAction : public CastCasterFormAction
	{
	public:
		CastRestorationCasterFormAction(PlayerbotAI* ai) : CastCasterFormAction(ai, "restoration caster form") {}

		bool isUseful() override
		{
			return ai->HasAnyAuraOf(GetTarget(), "dire bear form", "bear form", "cat form", "travel form", "aquatic form", "flight form", "swift flight form", "moonkin form", NULL);
		}
	};

    class CastBalanceOrRestorationCasterFormAction : public CastCasterFormAction
	{
	public:
		CastBalanceOrRestorationCasterFormAction(PlayerbotAI* ai) : CastCasterFormAction(ai, "balance or restoration caster form") {}

		bool isUseful() override
		{
			return ai->HasAnyAuraOf(GetTarget(), "dire bear form", "bear form", "cat form", "travel form", "aquatic form", "flight form", "swift flight form", NULL);
		}
	};

    class CastPvpRootShiftAction : public Action
    {
    public:
        CastPvpRootShiftAction(PlayerbotAI* ai) : Action(ai, "pvp root shift") {}

        virtual bool isUseful() override
        {
            if (!sPlayerbotAIConfig.pvpTacticsOverhaul)
                return false;

            if (ai->HasStrategy("tank feral", BotState::BOT_STATE_COMBAT))
                return false;

            if (bot->HasStealthAura())
                return false;

            if (bot->GetShapeshiftForm() != FORM_NONE)
                return true;

            bool needsShiftOutOfCaster =
                bot->HasAuraType(SPELL_AURA_MOD_ROOT) ||
                bot->HasAura(23333) || bot->HasAura(23335) || bot->HasAura(34976) ||
                ai->HasStrategy("dps feral", BotState::BOT_STATE_COMBAT);

            if (!needsShiftOutOfCaster)
                return false;

            if (AI_VALUE2(uint8, "mana", "self target") < sPlayerbotAIConfig.lowMana)
                return false;

            return AI_VALUE2(uint32, "spell id", "travel form") ||
                   AI_VALUE2(uint32, "spell id", "cat form") ||
                   AI_VALUE2(uint32, "spell id", "dire bear form") ||
                   AI_VALUE2(uint32, "spell id", "bear form");
        }

        virtual bool isPossible() override
        {
            if (bot->GetShapeshiftForm() != FORM_NONE)
                return true;

            return ai->CanCastSpell("travel form", bot, 0) ||
                   ai->CanCastSpell("cat form", bot, 0) ||
                   ai->CanCastSpell("dire bear form", bot, 0) ||
                   ai->CanCastSpell("bear form", bot, 0);
        }

        virtual bool Execute(Event& event) override
        {
            if (bot->GetShapeshiftForm() != FORM_NONE)
            {
                ai->RemoveShapeshift();
                SetDuration(sPlayerbotAIConfig.globalCoolDown);
                return true;
            }

            static const char* forms[] = { "travel form", "cat form", "dire bear form", "bear form" };
            for (const char* form : forms)
            {
                if (ai->CanCastSpell(form, bot, 0) && ai->CastSpell(form, bot))
                {
                    SetDuration(sPlayerbotAIConfig.globalCoolDown);
                    return true;
                }
            }

            return false;
        }
    };

    class CastFeralChargeCatAction : public CastReachTargetSpellAction
    {
    public:
        CastFeralChargeCatAction(PlayerbotAI* ai) : CastReachTargetSpellAction(ai, "feral charge - cat", 1.5f) {}
    };

    class CastCowerAction : public CastMeleeSpellAction
    {
    public:
        CastCowerAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "cower") {}
        virtual ActionThreatType getThreatType() override { return ActionThreatType::ACTION_THREAT_NONE; }
    };

    class CastBerserkAction : public CastBuffSpellAction
    {
    public:
        CastBerserkAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "berserk") {}
    };

    class CastTigersFuryAction : public CastBuffSpellAction
    {
    public:
        CastTigersFuryAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "tiger's fury") {}
    };

    class CastRakeAction : public CastMeleeDebuffSpellAction
    {
    public:
        CastRakeAction(PlayerbotAI* ai) : CastMeleeDebuffSpellAction(ai, "rake") {}
    };

    class CastClawAction : public CastMeleeSpellAction
    {
    public:
        CastClawAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "claw") {}
    };

    class CastMangleCatAction : public CastMeleeSpellAction
    {
    public:
        CastMangleCatAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "mangle (cat)") {}
    };

    class CastSwipeCatAction : public CastMeleeSpellAction
    {
    public:
        CastSwipeCatAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "swipe (cat)") {}
    };

    class CastFerociousBiteAction : public CastMeleeSpellAction
    {
    public:
        CastFerociousBiteAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "ferocious bite") {}
    };

    class CastRipAction : public CastMeleeSpellAction
    {
    public:
        CastRipAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "rip") {}
    };

    class CastShredAction : public CastMeleeSpellAction
    {
    public:
        CastShredAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "shred") {}
    };

    class CastProwlAction : public CastBuffSpellAction
    {
    public:
        CastProwlAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "prowl") {}

        virtual std::string GetTargetName() override { return "self target"; }

        virtual bool isUseful()
        {
            if (ai->HasAura("prowl", bot))
            {
                return false;
            }

            // do not use with WSG flag
            return !ai->HasAura(23333, bot) && !ai->HasAura(23335, bot) && !ai->HasAura(34976, bot);
        }

        virtual bool Execute(Event& event)
        {
            if (ai->CastSpell("prowl", bot))
            {
                ai->ChangeStrategy("+stealthed", BotState::BOT_STATE_COMBAT);
                ai->ChangeStrategy("+stealthed", BotState::BOT_STATE_NON_COMBAT);
                bot->InterruptSpell(CURRENT_MELEE_SPELL);
            }

            return true;
        }
    };

    class DruidUnstealthAction : public Action
    {
    public:
        DruidUnstealthAction(PlayerbotAI* ai) : Action(ai, "unstealth") {}

        bool Execute(Event& event) override
        {
            if (ai->HasAura("prowl", bot))
            {
                ai->RemoveAura("prowl");
                ai->ChangeStrategy("-stealthed", BotState::BOT_STATE_COMBAT);
                ai->ChangeStrategy("-stealthed", BotState::BOT_STATE_NON_COMBAT);
                return true;
            }

            return false;
        }
    };

    class CheckStealthAction : public Action
    {
    public:
        CheckStealthAction(PlayerbotAI* ai) : Action(ai, "check stealth") {}

        bool Execute(Event& event) override
        {
            const bool isStealthed = ai->HasAura("prowl", bot);
            const bool hasStealthStrategy = ai->HasStrategy("stealthed", BotState::BOT_STATE_COMBAT);

            if (isStealthed && !hasStealthStrategy)
            {
                ai->ChangeStrategy("+stealthed", BotState::BOT_STATE_COMBAT);
                ai->ChangeStrategy("+stealthed", BotState::BOT_STATE_NON_COMBAT);
                return true;
            }
            else if (!isStealthed && hasStealthStrategy)
            {
                ai->ChangeStrategy("-stealthed", BotState::BOT_STATE_COMBAT);
                ai->ChangeStrategy("-stealthed", BotState::BOT_STATE_NON_COMBAT);
                return true;
            }

            return false;
        }

        bool isUseful() override
        {
            const bool isStealthed = ai->HasAura("prowl", bot);
            const bool hasStealthStrategy = ai->HasStrategy("stealthed", BotState::BOT_STATE_COMBAT);
            return (isStealthed && !hasStealthStrategy) || (!isStealthed && hasStealthStrategy);
        }
    };

    class CastDashAction : public CastBuffSpellAction
    {
    public:
        CastDashAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "dash") {}
    };

    class CastRavageAction : public CastMeleeSpellAction
    {
    public:
        CastRavageAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "ravage") {}
    };

    class CastPounceAction : public CastMeleeSpellAction
    {
    public:
        CastPounceAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "pounce") {}
    };

    class CastFeralChargeBearAction : public CastReachTargetSpellAction
    {
    public:
        CastFeralChargeBearAction(PlayerbotAI* ai) 
#ifdef MANGOSBOT_TWO
        : CastReachTargetSpellAction(ai, "feral charge - bear", 1.5f) {}
#else
        : CastReachTargetSpellAction(ai, "feral charge", 1.5f) {}
#endif
        virtual bool isUseful() override
        {
            if (sPlayerbotAIConfig.pvpTacticsOverhaul)
            {
                if (ai->HasStrategy("stay", ai->GetState()))
                    return false;
                Unit* target = GetTarget();
                if (!target)
                    return false;
                float dist = sServerFacade.GetDistance2d(bot, target);
                if (dist < 8.0f || dist > 30.0f)
                    return false;
                return !IsDungeonSafetyBlocked(target);
            }
            return CastReachTargetSpellAction::isUseful();
        }
    };

    class CastGrowlAction : public CastSpellAction
    {
    public:
        CastGrowlAction(PlayerbotAI* ai) : CastSpellAction(ai, "growl") {}
    };

    class CastMaulAction : public CastMeleeSpellAction
    {
    public:
        CastMaulAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "maul") {}
        virtual bool isUseful() override { return CastMeleeSpellAction::isUseful() && AI_VALUE2(uint8, "rage", "self target") >= 15; }
    };

    class CastBashAction : public CastMeleeSpellAction
    {
    public:
        CastBashAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "bash") {}
    };

    class CastSwipeAction : public CastMeleeSpellAction
    {
    public:
        CastSwipeAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "swipe") {}
    };

    class CastDemoralizingRoarAction : public CastMeleeDebuffSpellAction
    {
    public:
        CastDemoralizingRoarAction(PlayerbotAI* ai) : CastMeleeDebuffSpellAction(ai, "demoralizing roar") {}
    };

    class CastMangleBearAction : public CastMeleeSpellAction
    {
    public:
        CastMangleBearAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "mangle (bear)") {}
    };

    class CastSwipeBearAction : public CastMeleeSpellAction
    {
    public:
#ifdef MANGOSBOT_TWO
        CastSwipeBearAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "swipe (bear)") {}
#else
        CastSwipeBearAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "swipe") {}
#endif
    };

    class CastLacerateAction : public CastMeleeSpellAction
    {
    public:
        CastLacerateAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "lacerate") {}
    };

    class CastBashOnEnemyHealerAction : public CastSpellOnEnemyHealerAction
    {
    public:
        CastBashOnEnemyHealerAction(PlayerbotAI* ai) : CastSpellOnEnemyHealerAction(ai, "bash")
        {
            if (sPlayerbotAIConfig.pvpTacticsOverhaul)
                range = ATTACK_DISTANCE;
        }
    protected:
        virtual std::string GetReachActionName() override
        {
            return sPlayerbotAIConfig.pvpTacticsOverhaul ? "reach melee" : CastSpellOnEnemyHealerAction::GetReachActionName();
        }
    };

    class CastFrenziedRegenerationAction : public CastBuffSpellAction
    {
    public:
        CastFrenziedRegenerationAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "frenzied regeneration") {}
    };

    class CastChallengingRoarAction : public CastMeleeSpellAction
    {
    public:
        CastChallengingRoarAction(PlayerbotAI* ai) : CastMeleeSpellAction(ai, "challenging roar") {}
    };

    class CastEnrageAction : public CastBuffSpellAction
    {
    public:
        CastEnrageAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "enrage") {}
    };

    class CastLifebloomAction : public CastSpellAction
    {
    public:
        explicit CastLifebloomAction(PlayerbotAI* ai) : CastSpellAction(ai, "lifebloom") {}

        std::string GetTargetName() override { return "party tank without lifebloom"; }
    };

    class UpdateDruidPveStrategiesAction : public UpdateStrategyDependenciesAction
    {
    public:
        UpdateDruidPveStrategiesAction(PlayerbotAI* ai) : UpdateStrategyDependenciesAction(ai, "update pve strats")
        {
            std::vector<std::string> strategiesRequired = { "tank feral/bear/tank" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "tank feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "tank feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "tank feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "tank feral pve", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe tank feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe tank feral pve", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc tank feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc tank feral pve", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth tank feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth tank feral pve", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure tank feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure tank feral pve", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff tank feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff tank feral pve", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost tank feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost tank feral pve", strategiesRequired);

            strategiesRequired = { "dps feral/cat" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "dps feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "dps feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "dps feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "dps feral pve", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe dps feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe dps feral pve", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc dps feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc dps feral pve", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth dps feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth dps feral pve", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure dps feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure dps feral pve", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff dps feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff dps feral pve", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost dps feral pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost dps feral pve", strategiesRequired);

            strategiesRequired = { "restoration/heal" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "restoration pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "restoration pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "restoration pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "restoration pve", strategiesRequired);

            strategiesRequired = { "restoration/heal", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe restoration pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe restoration pve", strategiesRequired);

            strategiesRequired = { "restoration/heal", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc restoration pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc restoration pve", strategiesRequired);

            strategiesRequired = { "restoration/heal", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth restoration pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth restoration pve", strategiesRequired);

            strategiesRequired = { "restoration/heal", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure restoration pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure restoration pve", strategiesRequired);

            strategiesRequired = { "restoration/heal", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff restoration pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff restoration pve", strategiesRequired);

            strategiesRequired = { "restoration/heal", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost restoration pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost restoration pve", strategiesRequired);

            strategiesRequired = { "balance" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "balance pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "balance pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "balance pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "balance pve", strategiesRequired);

            strategiesRequired = { "balance", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe balance pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe balance pve", strategiesRequired);

            strategiesRequired = { "balance", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc balance pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc balance pve", strategiesRequired);

            strategiesRequired = { "balance", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth balance pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth balance pve", strategiesRequired);

            strategiesRequired = { "balance", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure balance pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure balance pve", strategiesRequired);

            strategiesRequired = { "balance", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff balance pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff balance pve", strategiesRequired);
            
            strategiesRequired = { "balance", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost balance pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost balance pve", strategiesRequired);

            strategiesRequired = { "offheal" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "offheal pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "offheal pve", strategiesRequired);
        }
    };

    class UpdateDruidPvpStrategiesAction : public UpdateStrategyDependenciesAction
    {
    public:
        UpdateDruidPvpStrategiesAction(PlayerbotAI* ai) : UpdateStrategyDependenciesAction(ai, "update pvp strats")
        {
            std::vector<std::string> strategiesRequired = { "tank feral/bear/tank" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "tank feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "tank feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "tank feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "tank feral pvp", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe tank feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe tank feral pvp", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc tank feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc tank feral pvp", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth tank feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth tank feral pvp", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure tank feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure tank feral pvp", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff tank feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff tank feral pvp", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost tank feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost tank feral pvp", strategiesRequired);

            strategiesRequired = { "dps feral/cat" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "dps feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "dps feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "dps feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "dps feral pvp", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe dps feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe dps feral pvp", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc dps feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc dps feral pvp", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth dps feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth dps feral pvp", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure dps feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure dps feral pvp", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff dps feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff dps feral pvp", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost dps feral pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost dps feral pvp", strategiesRequired);

            strategiesRequired = { "restoration/heal" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "restoration pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "restoration pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "restoration pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "restoration pvp", strategiesRequired);

            strategiesRequired = { "restoration/heal", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe restoration pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe restoration pvp", strategiesRequired);

            strategiesRequired = { "restoration/heal", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc restoration pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc restoration pvp", strategiesRequired);

            strategiesRequired = { "restoration/heal", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth restoration pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth restoration pvp", strategiesRequired);

            strategiesRequired = { "restoration/heal", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure restoration pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure restoration pvp", strategiesRequired);

            strategiesRequired = { "restoration/heal", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff restoration pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff restoration pvp", strategiesRequired);

            strategiesRequired = { "restoration/heal", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost restoration pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost restoration pvp", strategiesRequired);

            strategiesRequired = { "balance" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "balance pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "balance pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "balance pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "balance pvp", strategiesRequired);

            strategiesRequired = { "balance", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe balance pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe balance pvp", strategiesRequired);

            strategiesRequired = { "balance", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc balance pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc balance pvp", strategiesRequired);

            strategiesRequired = { "balance", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth balance pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth balance pvp", strategiesRequired);

            strategiesRequired = { "balance", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure balance pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure balance pvp", strategiesRequired);

            strategiesRequired = { "balance", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff balance pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff balance pvp", strategiesRequired);

            strategiesRequired = { "balance", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost balance pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost balance pvp", strategiesRequired);

            strategiesRequired = { "offheal" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "offheal pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "offheal pvp", strategiesRequired);
        }
    };

    class UpdateDruidRaidStrategiesAction : public UpdateStrategyDependenciesAction
    {
    public:
        UpdateDruidRaidStrategiesAction(PlayerbotAI* ai) : UpdateStrategyDependenciesAction(ai, "update raid strats")
        {
            std::vector<std::string> strategiesRequired = { "tank feral/bear/tank" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "tank feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "tank feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "tank feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "tank feral raid", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe tank feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe tank feral raid", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc tank feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc tank feral raid", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth tank feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth tank feral raid", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure tank feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure tank feral raid", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff tank feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff tank feral raid", strategiesRequired);

            strategiesRequired = { "tank feral/bear/tank", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost tank feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost tank feral raid", strategiesRequired);

            strategiesRequired = { "dps feral/cat" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "dps feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "dps feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "dps feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "dps feral raid", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe dps feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe dps feral raid", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc dps feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc dps feral raid", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth dps feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth dps feral raid", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure dps feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure dps feral raid", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff dps feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff dps feral raid", strategiesRequired);

            strategiesRequired = { "dps feral/cat", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost dps feral raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost dps feral raid", strategiesRequired);

            strategiesRequired = { "restoration/heal" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "restoration raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "restoration raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "restoration raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "restoration raid", strategiesRequired);

            strategiesRequired = { "restoration/heal", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe restoration raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe restoration raid", strategiesRequired);

            strategiesRequired = { "restoration/heal", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc restoration raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc restoration raid", strategiesRequired);

            strategiesRequired = { "restoration/heal", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth restoration raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth restoration raid", strategiesRequired);

            strategiesRequired = { "restoration/heal", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure restoration raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure restoration raid", strategiesRequired);

            strategiesRequired = { "restoration/heal", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff restoration raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff restoration raid", strategiesRequired);

            strategiesRequired = { "restoration/heal", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost restoration raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost restoration raid", strategiesRequired);

            strategiesRequired = { "balance" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "balance raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "balance raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "balance raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "balance raid", strategiesRequired);

            strategiesRequired = { "balance", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe balance raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe balance raid", strategiesRequired);

            strategiesRequired = { "balance", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc balance raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc balance raid", strategiesRequired);

            strategiesRequired = { "balance", "stealth" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "stealth balance raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "stealth balance raid", strategiesRequired);

            strategiesRequired = { "balance", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure balance raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure balance raid", strategiesRequired);

            strategiesRequired = { "balance", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff balance raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff balance raid", strategiesRequired);

            strategiesRequired = { "balance", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost balance raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost balance raid", strategiesRequired);

            strategiesRequired = { "offheal" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "offheal raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "offheal raid", strategiesRequired);
        }
    };
}
