#pragma once
#include "playerbot/strategy/actions/GenericActions.h"

namespace ai
{
    // disc
    BUFF_ACTION(CastPowerWordFortitudeAction, "power word: fortitude");
    BUFF_PARTY_ACTION(CastPowerWordFortitudeOnPartyAction, "power word: fortitude");
    GREATER_BUFF_PARTY_ACTION(CastPrayerOfFortitudeOnPartyAction, "prayer of fortitude", "power word: fortitude");
    BUFF_ACTION(CastPowerWordShieldAction, "power word: shield");
    class CastPowerWordShieldOnPartyAction : public HealPartyMemberAction
    {
    public:
        CastPowerWordShieldOnPartyAction(PlayerbotAI* ai) : HealPartyMemberAction(ai, "power word: shield") {}
        virtual bool isUseful() override
        {
            if (!HealPartyMemberAction::isUseful())
                return false;

            Unit* target = GetTarget();
            Player* targetPlayer = (target && target->IsPlayer()) ? (Player*)target : nullptr;
            if (targetPlayer && PlayerbotAI::IsTank(targetPlayer) && targetPlayer->GetHealthPercent() >= 40.0f)
            {
                const uint8 cls = targetPlayer->getClass();
                if (cls == CLASS_WARRIOR || (cls == CLASS_DRUID && (targetPlayer->HasAura(5487) || targetPlayer->HasAura(9634))))
                    return false;
            }

            return true;
        }
    };
    BUFF_ACTION(CastInnerFireAction, "inner fire");
    CURE_ACTION(CastDispelMagicAction, "dispel magic");
    CURE_PARTY_ACTION(CastDispelMagicOnPartyAction, "dispel magic", DISPEL_MAGIC);
    SPELL_ACTION(CastDispelMagicOnTargetAction, "dispel magic");

    class CastDispelMagicCcOnPartyAction : public CastSpellAction
    {
    public:
        CastDispelMagicCcOnPartyAction(PlayerbotAI* ai) : CastSpellAction(ai, "dispel magic") {}
        virtual std::string getName() override { return "dispel magic cc on party"; }
        virtual ActionThreatType getThreatType() override { return ActionThreatType::ACTION_THREAT_NONE; }
        virtual bool isUseful() override { return sPlayerbotAIConfig.pvpTacticsOverhaul && CastSpellAction::isUseful(); }
        virtual Unit* GetTarget() override
        {
            if (!sPlayerbotAIConfig.pvpTacticsOverhaul)
                return nullptr;

            auto scoreMember = [this](Unit* member) -> int
            {
                if (!member || !sServerFacade.IsAlive(member) || !bot->IsWithinDistInMap(member, 30.0f))
                    return 0;

                int best = 0;
                for (auto const& kv : member->GetSpellAuraHolderMap())
                {
                    SpellAuraHolder const* holder = kv.second;
                    if (!holder || holder->IsPositive())
                        continue;

                    SpellEntry const* proto = holder->GetSpellProto();
                    if (!proto || proto->Dispel != DISPEL_MAGIC)
                        continue;

                    for (int32 eff = 0; eff < MAX_EFFECT_INDEX; ++eff)
                    {
                        Aura const* aura = holder->GetAuraByEffectIndex(SpellEffectIndex(eff));
                        if (!aura)
                            continue;
                        switch (aura->GetModifier()->m_auraname)
                        {
                            case SPELL_AURA_MOD_CONFUSE:
                            case SPELL_AURA_TRANSFORM:
                            case SPELL_AURA_MOD_FEAR:
                            case SPELL_AURA_MOD_CHARM:
                            case SPELL_AURA_MOD_STUN:
                            case SPELL_AURA_MOD_PACIFY_SILENCE:
                            case SPELL_AURA_MOD_SILENCE:
                                best = std::max(best, 100);
                                break;
                            case SPELL_AURA_MOD_ROOT:
                                best = std::max(best, 50);
                                break;
                            default:
                                break;
                        }
                    }
                }

                if (best > 0 && (member->HasAura(23333) || member->HasAura(23335) || member->HasAura(34976)))
                    best += 50;

                return best;
            };

            Unit* bestTarget = nullptr;
            int bestScore = scoreMember(bot);
            if (bestScore > 0)
                bestTarget = bot;

            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->getSource();
                    if (!member || member == bot)
                        continue;
                    int score = scoreMember(member);
                    if (score > bestScore)
                    {
                        bestScore = score;
                        bestTarget = member;
                    }
                }
            }

            return bestTarget;
        }
    };

    CC_ACTION(CastShackleUndeadAction, "shackle undead");

    class CastManaBurnAction : public CastSpellAction
    {
    public:
        CastManaBurnAction(PlayerbotAI* ai) : CastSpellAction(ai, "mana burn") {}
        virtual bool isUseful() override
        {
            if (!CastSpellAction::isUseful())
                return false;

            if (sPlayerbotAIConfig.pvpTacticsOverhaul)
            {
                Unit* target = GetTarget();
                return target && target->IsPlayer() && target->GetPowerType() == POWER_MANA &&
                       AI_VALUE2(uint8, "mana", "self target") >= sPlayerbotAIConfig.lowMana &&
                       AI_VALUE2(uint8, "mana", "current target") >= 15;
            }

            return AI_VALUE2(uint8, "mana", "self target") < 50 && AI_VALUE2(uint8, "mana", "current target") >= 20;
        }
    };
    BUFF_ACTION(CastLevitateAction, "levitate");
    BUFF_ACTION(CastDivineSpiritAction, "divine spirit");
    BUFF_PARTY_ACTION(CastDivineSpiritOnPartyAction, "divine spirit");
    GREATER_BUFF_PARTY_ACTION(CastPrayerOfSpiritOnPartyAction, "prayer of spirit", "divine spirit");
    //disc 2.4.3
    SPELL_ACTION(CastMassDispelAction, "mass dispel");

    // disc talents
    BUFF_ACTION(CastInnerFocusAction, "inner focus");
    // disc 2.4.3 talents
    BUFF_ACTION(CastPainSuppressionAction, "pain suppression");
    PROTECT_ACTION(CastPainSuppressionProtectAction, "pain suppression");

    // holy
    HEAL_ACTION_E(CastLesserHealAction, "lesser heal", 20, HealingManaEfficiency::HIGH);
    HEAL_PARTY_ACTION_E(CastLesserHealOnPartyAction, "lesser heal", 20, HealingManaEfficiency::HIGH);
    HEAL_ACTION_E(CastHealAction, "heal", 40, HealingManaEfficiency::HIGH);
    HEAL_PARTY_ACTION_E(CastHealOnPartyAction, "heal", 40, HealingManaEfficiency::HIGH);
    HEAL_ACTION_E(CastGreaterHealAction, "greater heal", 55, HealingManaEfficiency::HIGH);
    HEAL_PARTY_ACTION_E(CastGreaterHealOnPartyAction, "greater heal", 55, HealingManaEfficiency::HIGH);
    HEAL_ACTION_E(CastFlashHealAction, "flash heal", 30, HealingManaEfficiency::LOW);
    HEAL_PARTY_ACTION_E(CastFlashHealOnPartyAction, "flash heal", 30, HealingManaEfficiency::LOW);
    HEAL_ACTION_E(CastRenewAction, "renew", 15, HealingManaEfficiency::VERY_HIGH);
    HEAL_HOT_PARTY_ACTION_E(CastRenewOnPartyAction, "renew", 15, HealingManaEfficiency::VERY_HIGH);
    // holy 2.4.3
    HEAL_PARTY_ACTION(CastPrayerOfMendingAction, "prayer of mending");
    HEAL_PARTY_ACTION(CastBindingHealAction, "binding heal");
    
    class CastPrayerOfHealingAction : public CastAoeHealSpellAction
    {
    public:
        CastPrayerOfHealingAction(PlayerbotAI* ai) : CastAoeHealSpellAction(ai, "prayer of healing") {}
        virtual std::string GetTargetName() override { return "self target"; }
    };
    AOE_HEAL_ACTION(CastLightwellAction, "lightwell");
    AOE_HEAL_ACTION(CastCircleOfHealingAction, "circle of healing");

    SPELL_ACTION(CastSmiteAction, "smite");
    SPELL_ACTION(CastHolyNovaAction, "holy nova");

    RESS_ACTION(CastResurrectionAction, "resurrection");

    CURE_ACTION(CastCureDiseaseAction, "cure disease");
    CURE_PARTY_ACTION(CastCureDiseaseOnPartyAction, "cure disease", DISPEL_DISEASE);
    CURE_ACTION(CastAbolishDiseaseAction, "abolish disease");
    CURE_PARTY_ACTION(CastAbolishDiseaseOnPartyAction, "abolish disease", DISPEL_DISEASE);

    RANGED_DEBUFF_ACTION(CastHolyFireAction, "holy fire");

    // shadow
    RANGED_DEBUFF_ACTION(CastPowerWordPainAction, "shadow word: pain");
    RANGED_DEBUFF_ENEMY_ACTION(CastPowerWordPainOnAttackerAction, "shadow word: pain");
    class CastMindBlastAction : public CastSpellAction
    {
    public:
        CastMindBlastAction(PlayerbotAI* ai) : CastSpellAction(ai, "mind blast") {}
        virtual bool isUseful() override
        {
            if (!CastSpellAction::isUseful())
                return false;
            // Mind Blast has 2x threat in Classic; hold it when grouped with a tank and threat is already high.
            if (bot->GetGroup() && !ai->IsTank(bot) && AI_VALUE2(uint8, "threat", "current target") >= 80)
                return false;
            return true;
        }
    };
    SPELL_ACTION(CastPsychicScreamAction, "psychic scream");
    RANGED_DEBUFF_ACTION(CastMindSootheAction, "mind soothe");
    BUFF_ACTION_U(CastFadeAction, "fade", bot->GetGroup());
    BUFF_ACTION(CastShadowProtectionAction, "shadow protection");
    BUFF_PARTY_ACTION(CastShadowProtectionOnPartyAction, "shadow protection");
    GREATER_BUFF_PARTY_ACTION(CastPrayerOfShadowProtectionAction, "prayer of shadow protection", "shadow protection");
    // shadow 2.4.3
    BUFF_ACTION(CastShadowfiendAction, "shadowfiend");
    SPELL_ACTION(CastShadowWordDeathAction, "shadow word: death");

    // shadow talents
    SPELL_ACTION(CastMindFlayAction, "mind flay");
    RANGED_DEBUFF_ACTION(CastVampiricEmbraceAction, "vampiric embrace");
    BUFF_ACTION(CastShadowformAction, "shadowform");
    class CastSilenceAction : public CastSpellAction
    {
    public:
        CastSilenceAction(PlayerbotAI* ai) : CastSpellAction(ai, "silence") {}
        virtual ActionThreatType getThreatType() override { return ActionThreatType::ACTION_THREAT_NONE; }
    };
    ENEMY_HEALER_ACTION(CastSilenceOnEnemyHealerAction, "silence");
    // shadow talents 2.4.3
    RANGED_DEBUFF_ACTION(CastVampiricTouchAction, "vampiric touch");
    RANGED_DEBUFF_ENEMY_ACTION(CastVampiricTouchActionOnAttacker, "vampiric touch on attacker");

    // racials
    RANGED_DEBUFF_ACTION(CastDevouringPlagueAction, "devouring plague");
    BUFF_ACTION(CastTouchOfWeaknessAction, "touch of weakness");
    RANGED_DEBUFF_ACTION(CastHexOfWeaknessAction, "hex of weakness");
    BUFF_ACTION(CastShadowguardAction, "shadowguard");
    HEAL_ACTION(CastDesperatePrayerAction, "desperate prayer");
    SPELL_ACTION_U(CastStarshardsAction, "starshards", (AI_VALUE2(uint8, "mana", "self target") > 50 && ai->GetUnit(AI_VALUE(ObjectGuid, "current target")) && AI_VALUE2(float, "distance", "current target") > 15.0f));
    BUFF_ACTION(CastElunesGraceAction, "elune's grace");
    BUFF_ACTION(CastFeedbackAction, "feedback");
    BUFF_ACTION(CastSymbolOfHopeAction, "symbol of hope");
    SPELL_ACTION(CastConsumeMagicAction, "consume magic");
    SNARE_ACTION(CastChastiseAction, "chastise");

    class CastRemoveShadowformAction : public Action 
    {
    public:
        CastRemoveShadowformAction(PlayerbotAI* ai) : Action(ai, "remove shadowform") {}
        virtual bool isUseful() override { return ai->HasAura("shadowform", ai->GetUnit(AI_VALUE(ObjectGuid, "self target"))); }
        virtual bool isPossible() { return true; }

        virtual bool Execute(Event& event) override
        {
            ai->RemoveAura("shadowform");
            return true;
        }
    };

    class CastPowerInfusionAction : public CastSpellTargetAction
    {
    public:
        CastPowerInfusionAction(PlayerbotAI* ai) : CastSpellTargetAction(ai, "power infusion", "boost targets", true, true) {}
        std::string GetTargetName() override { return "self target"; }
    };

    inline Unit* FindDefaultFearWardTarget(PlayerbotAI* ai, Player* bot)
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !member->IsInWorld() || member->GetMapId() != bot->GetMapId() || !sServerFacade.IsAlive(member))
                    continue;

                if (PlayerbotAI::IsTank(member) && sServerFacade.GetDistance2d(bot, member) < sPlayerbotAIConfig.sightDistance)
                    return member;
            }
        }

        return bot;
    }

    class CastFearWardAction : public CastSpellTargetAction
    {
    public:
        CastFearWardAction(PlayerbotAI* ai) : CastSpellTargetAction(ai, "fear ward", "buff targets", true, true) {}
        std::string GetTargetName() override { return "self target"; }
        Unit* GetTarget() override
        {
            const std::list<ObjectGuid>& possibleTargets = AI_VALUE(std::list<ObjectGuid>, "buff targets");
            if (!possibleTargets.empty())
                return CastSpellTargetAction::GetTarget();

            Unit* fallback = FindDefaultFearWardTarget(ai, bot);
            return IsTargetValid(fallback) ? fallback : nullptr;
        }
    };
}

class UpdatePriestPveStrategiesAction : public UpdateStrategyDependenciesAction
{
public:
    UpdatePriestPveStrategiesAction(PlayerbotAI* ai) : UpdateStrategyDependenciesAction(ai, "update pve strats")
    {
        std::vector<std::string> strategiesRequired = { "holy/heal" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "holy pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "holy pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "holy pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "holy pve", strategiesRequired);

        strategiesRequired = { "holy/heal", "aoe" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe holy pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe holy pve", strategiesRequired);

        strategiesRequired = { "holy/heal", "cure" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure holy pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure holy pve", strategiesRequired);

        strategiesRequired = { "holy/heal", "buff" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff holy pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff holy pve", strategiesRequired);

        strategiesRequired = { "holy/heal", "boost" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost holy pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost holy pve", strategiesRequired);

        strategiesRequired = { "holy/heal", "cc" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc holy pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc holy pve", strategiesRequired);

        strategiesRequired = { "shadow/dps" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "shadow pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "shadow pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "shadow pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "shadow pve", strategiesRequired);

        strategiesRequired = { "shadow/dps", "aoe" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe shadow pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe shadow pve", strategiesRequired);

        strategiesRequired = { "shadow/dps", "cure" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure shadow pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure shadow pve", strategiesRequired);

        strategiesRequired = { "shadow/dps", "buff" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff shadow pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff shadow pve", strategiesRequired);

        strategiesRequired = { "shadow/dps", "boost" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost shadow pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost shadow pve", strategiesRequired);

        strategiesRequired = { "shadow/dps", "cc" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc shadow pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc shadow pve", strategiesRequired);

        strategiesRequired = { "discipline" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "discipline pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "discipline pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "discipline pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "discipline pve", strategiesRequired);

        strategiesRequired = { "discipline", "aoe" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe discipline pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe discipline pve", strategiesRequired);

        strategiesRequired = { "discipline", "cure" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure discipline pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure discipline pve", strategiesRequired);

        strategiesRequired = { "discipline", "buff" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff discipline pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff discipline pve", strategiesRequired);

        strategiesRequired = { "discipline", "boost" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost discipline pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost discipline pve", strategiesRequired);

        strategiesRequired = { "discipline", "cc" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc discipline pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc discipline pve", strategiesRequired);

        strategiesRequired = { "offheal" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "offheal pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "offheal pve", strategiesRequired);

        strategiesRequired = { "offdps" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "offdps pve", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "offdps pve", strategiesRequired);
    }
};

class UpdatePriestPvpStrategiesAction : public UpdateStrategyDependenciesAction
{
public:
    UpdatePriestPvpStrategiesAction(PlayerbotAI* ai) : UpdateStrategyDependenciesAction(ai, "update pvp strats")
    {
        std::vector<std::string> strategiesRequired = { "holy/heal" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "holy pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "holy pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "holy pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "holy pvp", strategiesRequired);

        strategiesRequired = { "holy/heal", "aoe" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe holy pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe holy pvp", strategiesRequired);

        strategiesRequired = { "holy/heal", "cure" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure holy pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure holy pvp", strategiesRequired);

        strategiesRequired = { "holy/heal", "buff" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff holy pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff holy pvp", strategiesRequired);

        strategiesRequired = { "holy/heal", "boost" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost holy pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost holy pvp", strategiesRequired);

        strategiesRequired = { "holy/heal", "cc" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc holy pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc holy pvp", strategiesRequired);

        strategiesRequired = { "shadow/dps" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "shadow pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "shadow pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "shadow pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "shadow pvp", strategiesRequired);

        strategiesRequired = { "shadow/dps", "aoe" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe shadow pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe shadow pvp", strategiesRequired);

        strategiesRequired = { "shadow/dps", "cure" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure shadow pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure shadow pvp", strategiesRequired);

        strategiesRequired = { "shadow/dps", "buff" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff shadow pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff shadow pvp", strategiesRequired);

        strategiesRequired = { "shadow/dps", "boost" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost shadow pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost shadow pvp", strategiesRequired);

        strategiesRequired = { "shadow/dps", "cc" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc shadow pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc shadow pvp", strategiesRequired);

        strategiesRequired = { "discipline" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "discipline pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "discipline pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "discipline pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "discipline pvp", strategiesRequired);

        strategiesRequired = { "discipline", "aoe" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe discipline pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe discipline pvp", strategiesRequired);

        strategiesRequired = { "discipline", "cure" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure discipline pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure discipline pvp", strategiesRequired);

        strategiesRequired = { "discipline", "buff" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff discipline pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff discipline pvp", strategiesRequired);

        strategiesRequired = { "discipline", "boost" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost discipline pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost discipline pvp", strategiesRequired);

        strategiesRequired = { "discipline", "cc" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc discipline pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc discipline pvp", strategiesRequired);

        strategiesRequired = { "offheal" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "offheal pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "offheal pvp", strategiesRequired);

        strategiesRequired = { "offdps" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "offdps pvp", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "offdps pvp", strategiesRequired);
    }
};

class UpdatePriestRaidStrategiesAction : public UpdateStrategyDependenciesAction
{
public:
    UpdatePriestRaidStrategiesAction(PlayerbotAI* ai) : UpdateStrategyDependenciesAction(ai, "update raid strats")
    {
        std::vector<std::string> strategiesRequired = { "holy/heal" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "holy raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "holy raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "holy raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "holy raid", strategiesRequired);

        strategiesRequired = { "holy/heal", "aoe" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe holy raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe holy raid", strategiesRequired);

        strategiesRequired = { "holy/heal", "cure" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure holy raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure holy raid", strategiesRequired);

        strategiesRequired = { "holy/heal", "buff" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff holy raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff holy raid", strategiesRequired);

        strategiesRequired = { "holy/heal", "boost" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost holy raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost holy raid", strategiesRequired);

        strategiesRequired = { "holy/heal", "cc" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc holy raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc holy raid", strategiesRequired);

        strategiesRequired = { "shadow/dps" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "shadow raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "shadow raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "shadow raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "shadow raid", strategiesRequired);

        strategiesRequired = { "shadow/dps", "aoe" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe shadow raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe shadow raid", strategiesRequired);

        strategiesRequired = { "shadow/dps", "cure" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure shadow raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure shadow raid", strategiesRequired);

        strategiesRequired = { "shadow/dps", "buff" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff shadow raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff shadow raid", strategiesRequired);

        strategiesRequired = { "shadow/dps", "boost" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost shadow raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost shadow raid", strategiesRequired);

        strategiesRequired = { "shadow/dps", "cc" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc shadow raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc shadow raid", strategiesRequired);

        strategiesRequired = { "discipline" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "discipline raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "discipline raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_DEAD, "discipline raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_REACTION, "discipline raid", strategiesRequired);

        strategiesRequired = { "discipline", "aoe" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "aoe discipline raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "aoe discipline raid", strategiesRequired);

        strategiesRequired = { "discipline", "cure" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cure discipline raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cure discipline raid", strategiesRequired);

        strategiesRequired = { "discipline", "buff" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "buff discipline raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "buff discipline raid", strategiesRequired);

        strategiesRequired = { "discipline", "boost" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "boost discipline raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "boost discipline raid", strategiesRequired);

        strategiesRequired = { "discipline", "cc" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "cc discipline raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "cc discipline raid", strategiesRequired);

        strategiesRequired = { "offheal" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "offheal raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "offheal raid", strategiesRequired);

        strategiesRequired = { "offdps" };
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_COMBAT, "offdps raid", strategiesRequired);
        strategiesToUpdate.emplace_back(BotState::BOT_STATE_NON_COMBAT, "offdps raid", strategiesRequired);
    }
};