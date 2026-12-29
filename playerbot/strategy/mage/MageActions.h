#pragma once

#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/actions/GenericActions.h"
#include "playerbot/strategy/actions/UseItemAction.h"
#include "playerbot/strategy/values/AoeValues.h"

namespace ai
{
    BUFF_ACTION(CastFireWardAction, "fire ward");
    BUFF_ACTION(CastFrostWardAction, "frost ward");
    BUFF_ACTION(CastBlinkAction, "blink");
    SPELL_ACTION(CastIceLanceAction, "ice lance");

    class CastFireballAction : public CastSpellAction
    {
    public:
        CastFireballAction(PlayerbotAI* ai) : CastSpellAction(ai, "fireball") {}
    };

    class CastScorchAction : public CastSpellAction
    {
    public:
        CastScorchAction(PlayerbotAI* ai) : CastSpellAction(ai, "scorch") {}
    };

    class CastFireBlastAction : public CastSpellAction
    {
    public:
        CastFireBlastAction(PlayerbotAI* ai) : CastSpellAction(ai, "fire blast") {}
    };

    class CastArcaneBlastAction : public CastBuffSpellAction
    {
    public:
        CastArcaneBlastAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "arcane blast") {}
        virtual std::string GetTargetName() override { return "current target"; }
    };

    class CastArcaneBlastTBCAction : public CastSpellAction
    {
    public:
        CastArcaneBlastTBCAction(PlayerbotAI* ai) : CastSpellAction(ai, "arcane blast") {}
    };

    class CastArcaneBarrageAction : public CastSpellAction
    {
    public:
        CastArcaneBarrageAction(PlayerbotAI* ai) : CastSpellAction(ai, "arcane barrage") {}
    };

    class CastArcaneMissilesAction : public CastSpellAction
    {
    public:
        CastArcaneMissilesAction(PlayerbotAI* ai) : CastSpellAction(ai, "arcane missiles") {}
    };

    class CastPyroblastAction : public CastSpellAction
    {
    public:
        CastPyroblastAction(PlayerbotAI* ai) : CastSpellAction(ai, "pyroblast") {}
    };

    inline bool HasMageBreakableCCNearby(PlayerbotAI* ai, Player* bot, float range)
    {
        return AoeCountValue::HasBreakableCCOrCcMarkNearby(ai, bot, range);
    }

    class CastFlamestrikeAction : public CastSpellAction
    {
    public:
        CastFlamestrikeAction(PlayerbotAI* ai) : CastSpellAction(ai, "flamestrike") {}
        virtual ActionThreatType getThreatType() override { return ActionThreatType::ACTION_THREAT_AOE; }
    };

    class CastFrostNovaAction : public CastMeleeAoeSpellAction
    {
    public:
        CastFrostNovaAction(PlayerbotAI* ai) : CastMeleeAoeSpellAction(ai, "frost nova", 10.0f) {}
        virtual bool isUseful() override { return !HasMageBreakableCCNearby(ai, bot, 12.0f) && CastMeleeAoeSpellAction::isUseful(); }
    };

	class CastFrostboltAction : public CastSpellAction
	{
	public:
		CastFrostboltAction(PlayerbotAI* ai) : CastSpellAction(ai, "frostbolt") {}
	};

    SNARE_ACTION(CastFrostboltOnSnareTargetAction, "frostbolt");

	class CastBlizzardAction : public CastSpellAction
	{
	public:
		CastBlizzardAction(PlayerbotAI* ai) : CastSpellAction(ai, "blizzard") {}
        virtual ActionThreatType getThreatType() { return ActionThreatType::ACTION_THREAT_AOE; }
        virtual bool isUseful() override { return CastSpellAction::isUseful() && ai->GetCombatStartTime() && (time(0) - ai->GetCombatStartTime()) > 10; }
	};

	class CastArcaneIntellectAction : public CastBuffSpellAction
    {
	public:
		CastArcaneIntellectAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "arcane intellect") {}
	};

	class CastArcaneIntellectOnPartyAction : public BuffOnPartyAction
    {
	public:
		CastArcaneIntellectOnPartyAction(PlayerbotAI* ai) : BuffOnPartyAction(ai, "arcane intellect") {}
	};

    class CastArcaneBrillianceOnPartyAction : public GreaterBuffOnPartyAction
    {
    public:
        CastArcaneBrillianceOnPartyAction(PlayerbotAI* ai) : GreaterBuffOnPartyAction(ai, "arcane brilliance", "arcane intellect") {}
    };

	class CastRemoveCurseAction : public CastCureSpellAction
    {
	public:
		CastRemoveCurseAction(PlayerbotAI* ai) : CastCureSpellAction(ai, "remove curse") {}
	};

	class CastRemoveLesserCurseAction : public CastCureSpellAction
    {
	public:
		CastRemoveLesserCurseAction(PlayerbotAI* ai) : CastCureSpellAction(ai, "remove lesser curse") {}
	};

	class CastIcyVeinsAction : public CastBuffSpellAction
    {
	public:
		CastIcyVeinsAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "icy veins") {}
	};

	class CastCombustionAction : public CastBuffSpellAction
    {
	public:
		CastCombustionAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "combustion") {}
	};

    class CastCounterspellAction : public CastSpellAction
    {
    public:
        CastCounterspellAction(PlayerbotAI* ai) : CastSpellAction(ai, "counterspell") {}
        virtual ActionThreatType getThreatType() override { return ActionThreatType::ACTION_THREAT_NONE; }
    };

    class CastRemoveCurseOnPartyAction : public CurePartyMemberAction
    {
    public:
        CastRemoveCurseOnPartyAction(PlayerbotAI* ai) : CurePartyMemberAction(ai, "remove curse", DISPEL_CURSE) {}
    };

    class CastRemoveLesserCurseOnPartyAction : public CurePartyMemberAction
    {
    public:
        CastRemoveLesserCurseOnPartyAction(PlayerbotAI* ai) : CurePartyMemberAction(ai, "remove lesser curse", DISPEL_CURSE) {}
    };

	class CastConjureFoodAction : public CastBuffSpellAction
    {
	public:
		CastConjureFoodAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "conjure food") {}
	};

	class CastConjureWaterAction : public CastBuffSpellAction
    {
	public:
		CastConjureWaterAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "conjure water") {}
	};

    class CastConjureManaGemAction : public Action
    {
    public:
        CastConjureManaGemAction(PlayerbotAI* ai) : Action(ai, "conjure mana gem") {}

        bool Execute(Event& event) override
        {
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell(spellId, bot, nullptr, false, &spellDuration))
            {
                if (ai->HasCheat(BotCheatMask::attackspeed))
                {
                    spellDuration = 1;
                }

                SetDuration(spellDuration);
                return true;
            }

            return false;
        }

        bool isPossible() override 
        { 
            spellId = 0;
            if (!ai->HasCheat(BotCheatMask::item))
            {
                const uint32 level = bot->GetLevel();
                if (level >= 28 && level < 38)
                {
                    spellId = 759;
                }
                else if (level >= 38 && level < 48)
                {
                    spellId = 3552;
                }
                else if (level >= 48 && level < 58)
                {
                    spellId = 10053;
                }
                else if (level >= 58 && level < 68)
                {
                    spellId = 10054;
                }
                else if (level >= 68 && level < 77)
                {
                    spellId = 27101;
                }
                else if (level >= 77)
                {
                    spellId = 42985;
                }

                return spellId && ai->CanCastSpell(spellId, bot, 0);
            }

            return false;
        }

    private:
        uint32 spellId = 0;
    };

	class CastIceBlockAction : public CastBuffSpellAction
    {
	public:
		CastIceBlockAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "ice block") {}
		bool isUseful() override
		{
			if (bot->HasAura(23333) || bot->HasAura(23335) || bot->HasAura(34976))
				return false;
			return CastBuffSpellAction::isUseful();
		}
	};

    BUFF_ACTION(CastIceBarrierAction, "ice barrier");
    BUFF_ACTION(CastManaShieldAction, "mana shield");

    class CastMoltenArmorAction : public CastBuffSpellAction
    {
    public:
        CastMoltenArmorAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "molten armor") {}
    };

    class CastMageArmorAction : public CastBuffSpellAction
    {
    public:
        CastMageArmorAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "mage armor") {}
    };

    class CastIceArmorAction : public CastBuffSpellAction
    {
    public:
        CastIceArmorAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "ice armor") {}
    };

    class CastFrostArmorAction : public CastBuffSpellAction
    {
    public:
        CastFrostArmorAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "frost armor") {}
    };

    class CastPolymorphAction : public CastCrowdControlSpellAction
    {
    public:
        CastPolymorphAction(PlayerbotAI* ai) : CastCrowdControlSpellAction(ai, "polymorph") {}
        virtual bool isUseful() override
        {
            if (!CastCrowdControlSpellAction::isUseful())
                return false;

            Unit* target = GetTarget();
            return target && !ai->HasAnyAuraOf(target, "polymorph", "polymorph: turtle", "polymorph: pig", NULL);
        }
        virtual bool Execute(Event& event)
        {
            std::vector<std::string> polySpells;
            polySpells.push_back("polymorph");
            if (bot->HasSpell(28271))
                polySpells.push_back("polymorph: turtle");
            if (bot->HasSpell(28272))
                polySpells.push_back("polymorph: pig");

            return ai->CastSpell(polySpells[urand(0, polySpells.size() - 1)], GetTarget());
        }
    };

	class CastSpellstealAction : public CastSpellAction
	{
	public:
		CastSpellstealAction(PlayerbotAI* ai) : CastSpellAction(ai, "spellsteal") {}
	};

	class CastInvisibilityAction : public CastBuffSpellAction
	{
	public:
	    CastInvisibilityAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "invisibility") {}
	};

    class CastLesserInvisibilityAction : public CastBuffSpellAction
    {
    public:
        CastLesserInvisibilityAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "lesser invisibility") {}
    };

	class CastEvocationAction : public CastSpellAction
	{
	public:
	    CastEvocationAction(PlayerbotAI* ai) : CastSpellAction(ai, "evocation") {}
	    virtual std::string GetTargetName() override { return "self target"; }
        virtual ActionThreatType getThreatType() override { return ActionThreatType::ACTION_THREAT_NONE; }

	    bool isUseful() override
	    {
	        if (!CastSpellAction::isUseful())
	            return false;

	        // Don't stand still channeling Evocation at critical/low health
	        if (bot->GetHealthPercent() < sPlayerbotAIConfig.lowHealth)
	            return false;

	        // Avoid channeling Evocation while a mob is directly melee-pummeling or closing in unrooted on the mage
	        const std::list<ObjectGuid>& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
	        for (const ObjectGuid& guid : attackers)
	        {
	            Unit* attacker = ai->GetUnit(guid);
	            if (!attacker || !attacker->IsAlive())
	                continue;

	            if (attacker->GetVictim() != bot)
	                continue;

	            if (attacker->hasUnitState(UNIT_STAT_STUNNED | UNIT_STAT_CONFUSED | UNIT_STAT_FLEEING) ||
	                attacker->HasAuraType(SPELL_AURA_MOD_PACIFY))
	                continue;

	            const bool isRooted = attacker->hasUnitState(UNIT_STAT_ROOT | UNIT_STAT_AI_ROOT) || attacker->IsRooted();
	            if (attacker->CanReachWithMeleeAttack(bot) ||
	                (!isRooted && sServerFacade.IsDistanceLessOrEqualThan(sServerFacade.GetDistance2d(bot, attacker), 10.0f)))
	            {
	                return false;
	            }
	        }

	        return true;
	    }
	};

    class CastCounterspellOnEnemyHealerAction : public CastSpellOnEnemyHealerAction
    {
    public:
	    CastCounterspellOnEnemyHealerAction(PlayerbotAI* ai) : CastSpellOnEnemyHealerAction(ai, "counterspell") {}
        virtual ActionThreatType getThreatType() override { return ActionThreatType::ACTION_THREAT_NONE; }
    };

    class CastArcanePowerAction : public CastBuffSpellAction
    {
    public:
        CastArcanePowerAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "arcane power") {}
    };

    class CastPresenceOfMindAction : public CastBuffSpellAction
    {
    public:
        CastPresenceOfMindAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "presence of mind") {}
    };

    class CastColdSnapAction : public CastBuffSpellAction
    {
    public:
        CastColdSnapAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "cold snap") {}
    };

    class CastArcaneExplosionAction : public CastMeleeAoeSpellAction
    {
    public:
        CastArcaneExplosionAction(PlayerbotAI* ai) : CastMeleeAoeSpellAction(ai, "arcane explosion", 10.0f) {}
        virtual bool isUseful() override { return !AoeCountValue::HasBreakableCCOrCcMarkNearby(ai, bot, 12.0f) && CastMeleeAoeSpellAction::isUseful(); }
    };

    class CastConeOfColdAction : public CastMeleeAoeSpellAction
    {
    public:
        CastConeOfColdAction(PlayerbotAI* ai) : CastMeleeAoeSpellAction(ai, "cone of cold", 10.0f) {}
        virtual bool isUseful() override { return !HasMageBreakableCCNearby(ai, bot, 12.0f) && CastMeleeAoeSpellAction::isUseful(); }
    };
    
    BUFF_ACTION(CastSummonWaterElementalAction, "summon water elemental");

    class CastDragonsBreathAction : public CastMeleeAoeSpellAction
    {
    public:
        CastDragonsBreathAction(PlayerbotAI* ai) : CastMeleeAoeSpellAction(ai, "dragon's breath", 10.0f) {}
        virtual bool isUseful() override { return !AoeCountValue::HasBreakableCCOrCcMarkNearby(ai, bot, 12.0f) && CastMeleeAoeSpellAction::isUseful(); }
    };

    class CastBlastWaveAction : public CastMeleeAoeSpellAction
    {
    public:
        CastBlastWaveAction(PlayerbotAI* ai) : CastMeleeAoeSpellAction(ai, "blast wave", 10.0f) {}
        virtual bool isUseful() override { return !AoeCountValue::HasBreakableCCOrCcMarkNearby(ai, bot, 12.0f) && CastMeleeAoeSpellAction::isUseful(); }
    };

    class CastLivingBombAction : public CastRangedDebuffSpellAction
    {
    public:
        CastLivingBombAction(PlayerbotAI* ai) : CastRangedDebuffSpellAction(ai, "living bomb") {}
    };

    class CastFrostfireBoltAction : public CastSpellAction
    {
    public:
        CastFrostfireBoltAction(PlayerbotAI* ai) : CastSpellAction(ai, "frostfire bolt") {}
    };

    class DeepFreezeAction : public CastSpellAction
    {
    public:
        DeepFreezeAction(PlayerbotAI* ai) : CastSpellAction(ai, "deep freeze") {}
    };

    class MirrorImageAction : public CastBuffSpellAction
    {
    public:
        MirrorImageAction(PlayerbotAI* ai) : CastBuffSpellAction(ai, "mirror image") {}
    }; 

    class UseManaGemAction : public UseItemIdAction
    {
    public:
        UseManaGemAction(PlayerbotAI* ai) : UseItemIdAction(ai, "mana gem") {}

        uint32 GetItemId() override
        {
            uint32 itemId = 0;
            if (ai->HasCheat(BotCheatMask::item))
            {
                const uint32 level = bot->GetLevel();
                if (level >= 28 && level < 38)
                {
                    itemId = 5514;
                }
                else if (level >= 38 && level < 48)
                {
                    itemId = 5513;
                }
                else if (level >= 48 && level < 58)
                {
                    itemId = 8007;
                }
                else if (level >= 58 && level < 68)
                {
                    itemId = 8008;
                }
                else if (level >= 68 && level < 77)
                {
                    itemId = 22044;
                }
                else if (level >= 77)
                {
                    itemId = 33312;
                }
            }
            else
            {
                const std::vector<uint32> manaGemIds = { 33312, 22044, 8008, 8007, 5513, 5514 };
                for (const uint32 manaGemId : manaGemIds)
                {
                    if (bot->HasItemCount(manaGemId, 1))
                    {
                        itemId = manaGemId;
                        break;
                    }
                }
            }

            return itemId;
        }
    };

    class UpdateMagePveStrategiesAction : public UpdateStrategyDependenciesAction
    {
    public:
        UpdateMagePveStrategiesAction(PlayerbotAI* ai) : UpdateStrategyDependenciesAction(ai, "update pve strats")
        {
            std::vector<std::string> strategiesRequired = { "frost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "frost pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "frost pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "frost pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "frost pve", strategiesRequired);

            strategiesRequired = { "frost", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe frost pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe frost pve", strategiesRequired);

            strategiesRequired = { "frost", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure frost pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure frost pve", strategiesRequired);

            strategiesRequired = { "frost", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff frost pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff frost pve", strategiesRequired);

            strategiesRequired = { "frost", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost frost pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost frost pve", strategiesRequired);

            strategiesRequired = { "frost", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc frost pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc frost pve", strategiesRequired);

            strategiesRequired = { "fire" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "fire pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "fire pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "fire pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "fire pve", strategiesRequired);

            strategiesRequired = { "fire", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe fire pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe fire pve", strategiesRequired);

            strategiesRequired = { "fire", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure fire pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure fire pve", strategiesRequired);

            strategiesRequired = { "fire", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff fire pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff fire pve", strategiesRequired);

            strategiesRequired = { "fire", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost fire pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost fire pve", strategiesRequired);

            strategiesRequired = { "fire", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc fire pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc fire pve", strategiesRequired);

            strategiesRequired = { "arcane" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "arcane pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "arcane pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "arcane pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "arcane pve", strategiesRequired);

            strategiesRequired = { "arcane", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe arcane pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe arcane pve", strategiesRequired);

            strategiesRequired = { "arcane", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure arcane pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure arcane pve", strategiesRequired);

            strategiesRequired = { "arcane", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff arcane pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff arcane pve", strategiesRequired);

            strategiesRequired = { "arcane", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost arcane pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost arcane pve", strategiesRequired);

            strategiesRequired = { "arcane", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc arcane pve", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc arcane pve", strategiesRequired);
        }
    };

    class UpdateMagePvpStrategiesAction : public UpdateStrategyDependenciesAction
    {
    public:
        UpdateMagePvpStrategiesAction(PlayerbotAI* ai) : UpdateStrategyDependenciesAction(ai, "update pvp strats")
        {
            std::vector<std::string> strategiesRequired = { "frost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "frost pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "frost pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "frost pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "frost pvp", strategiesRequired);

            strategiesRequired = { "frost", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe frost pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe frost pvp", strategiesRequired);

            strategiesRequired = { "frost", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure frost pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure frost pvp", strategiesRequired);

            strategiesRequired = { "frost", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff frost pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff frost pvp", strategiesRequired);

            strategiesRequired = { "frost", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost frost pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost frost pvp", strategiesRequired);

            strategiesRequired = { "frost", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc frost pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc frost pvp", strategiesRequired);

            strategiesRequired = { "fire" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "fire pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "fire pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "fire pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "fire pvp", strategiesRequired);

            strategiesRequired = { "fire", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe fire pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe fire pvp", strategiesRequired);

            strategiesRequired = { "fire", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure fire pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure fire pvp", strategiesRequired);

            strategiesRequired = { "fire", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff fire pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff fire pvp", strategiesRequired);

            strategiesRequired = { "fire", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost fire pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost fire pvp", strategiesRequired);

            strategiesRequired = { "fire", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc fire pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc fire pvp", strategiesRequired);

            strategiesRequired = { "arcane" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "arcane pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "arcane pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "arcane pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "arcane pvp", strategiesRequired);

            strategiesRequired = { "arcane", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe arcane pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe arcane pvp", strategiesRequired);

            strategiesRequired = { "arcane", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure arcane pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure arcane pvp", strategiesRequired);

            strategiesRequired = { "arcane", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff arcane pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff arcane pvp", strategiesRequired);

            strategiesRequired = { "arcane", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost arcane pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost arcane pvp", strategiesRequired);

            strategiesRequired = { "arcane", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc arcane pvp", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc arcane pvp", strategiesRequired);
        }
    };

    class UpdateMageRaidStrategiesAction : public UpdateStrategyDependenciesAction
    {
    public:
        UpdateMageRaidStrategiesAction(PlayerbotAI* ai) : UpdateStrategyDependenciesAction(ai, "update raid strats")
        {
            std::vector<std::string> strategiesRequired = { "frost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "frost raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "frost raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "frost raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "frost raid", strategiesRequired);

            strategiesRequired = { "frost", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe frost raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe frost raid", strategiesRequired);

            strategiesRequired = { "frost", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure frost raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure frost raid", strategiesRequired);

            strategiesRequired = { "frost", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff frost raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff frost raid", strategiesRequired);

            strategiesRequired = { "frost", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost frost raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost frost raid", strategiesRequired);

            strategiesRequired = { "frost", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc frost raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc frost raid", strategiesRequired);

            strategiesRequired = { "fire" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "fire raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "fire raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "fire raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "fire raid", strategiesRequired);

            strategiesRequired = { "fire", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe fire raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe fire raid", strategiesRequired);

            strategiesRequired = { "fire", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure fire raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure fire raid", strategiesRequired);

            strategiesRequired = { "fire", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff fire raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff fire raid", strategiesRequired);

            strategiesRequired = { "fire", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost fire raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost fire raid", strategiesRequired);

            strategiesRequired = { "fire", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc fire raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc fire raid", strategiesRequired);

            strategiesRequired = { "arcane" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "arcane raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "arcane raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "arcane raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "arcane raid", strategiesRequired);

            strategiesRequired = { "arcane", "aoe" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe arcane raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe arcane raid", strategiesRequired);

            strategiesRequired = { "arcane", "cure" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure arcane raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure arcane raid", strategiesRequired);

            strategiesRequired = { "arcane", "buff" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff arcane raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff arcane raid", strategiesRequired);

            strategiesRequired = { "arcane", "boost" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost arcane raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost arcane raid", strategiesRequired);

            strategiesRequired = { "arcane", "cc" };
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc arcane raid", strategiesRequired);
            strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc arcane raid", strategiesRequired);
        }
    };
}
