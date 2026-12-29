
#include "playerbot/playerbot.h"
#include "PriestTriggers.h"
#include "PriestActions.h"

using namespace ai;

bool InnerFireTrigger::IsActive()
{
    Unit* target = GetTarget();
    return SpellTrigger::IsActive() && !ai->HasAura(spell, target);
}

bool ShadowformTrigger::IsActive()
{
    return !ai->HasAura("shadowform", bot);
}

bool ShadowfiendTrigger::IsActive()
{
    return BoostTrigger::IsActive() && bot->IsSpellReady(34433);
}

bool InnerFocusTrigger::IsActive()
{
    if (!BoostTrigger::IsActive() || !bot->IsSpellReady(14751))
        return false;

#ifdef MANGOSBOT_ZERO
    if (ai->ContainsStrategy(STRATEGY_TYPE_HEAL))
    {
        uint8 selfHp = AI_VALUE2(uint8, "health", "self target");
        Unit* partyTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "party member to heal"));
        uint8 partyHp = partyTarget ? uint8(partyTarget->GetHealthPercent()) : 100;
        return selfHp < sPlayerbotAIConfig.lowHealth || partyHp < sPlayerbotAIConfig.lowHealth ||
            AI_VALUE2(uint8, "aoe heal", "medium") >= 2;
    }
#endif

    return true;
}

namespace
{
    bool HasMagicCcDebuff(Unit* unit)
    {
        if (!unit || !sServerFacade.IsAlive(unit))
            return false;

        for (auto const& kv : unit->GetSpellAuraHolderMap())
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
                    case SPELL_AURA_MOD_ROOT:
                        return true;
                    default:
                        break;
                }
            }
        }

        return false;
    }

    bool IsHighValueMagicBuff(SpellEntry const* proto, Unit* target)
    {
        if (!proto || proto->Dispel != DISPEL_MAGIC || IsPassiveSpell(proto))
            return false;

        if (target && (target->HasAura(23333) || target->HasAura(23335) || target->HasAura(34976)))
            return true;

        std::string name = proto->SpellName[0] ? proto->SpellName[0] : "";
        if (name == "Power Word: Shield" ||
            name == "Blessing of Freedom" ||
            name == "Hand of Freedom" ||
            name == "Blessing of Protection" ||
            name == "Hand of Protection" ||
            name == "Blessing of Sacrifice" ||
            name == "Hand of Sacrifice" ||
            name == "Innervate" ||
            name == "Nature's Swiftness" ||
            name == "Ice Barrier" ||
            name == "Mana Shield" ||
            name == "Divine Favor" ||
            name == "Arcane Power" ||
            name == "Power Infusion" ||
            name == "Presence of Mind" ||
            name == "Heroism" ||
            name == "Bloodlust" ||
            name == "Rejuvenation" ||
            name == "Regrowth" ||
            name == "Renew" ||
            name == "Fear Ward")
            return true;

        return false;
    }
}

bool DispelMagicCcPartyMemberTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.pvpTacticsOverhaul || !AI_VALUE2(uint32, "spell id", "dispel magic"))
        return false;

    if (HasMagicCcDebuff(bot))
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot)
                continue;
            if (bot->IsWithinDistInMap(member, 30.0f) && HasMagicCcDebuff(member))
                return true;
        }
    }

    return false;
}

bool DispelMagicOnEnemyTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.pvpTacticsOverhaul || !AI_VALUE2(uint32, "spell id", "dispel magic"))
        return false;

    if (AI_VALUE2(uint8, "mana", "self target") < sPlayerbotAIConfig.lowMana)
        return false;

    Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (!target || !target->IsPlayer() || !sServerFacade.IsAlive(target) ||
        !sServerFacade.IsHostileTo(bot, target) || !bot->IsWithinDistInMap(target, 30.0f))
        return false;

    for (auto const& kv : target->GetSpellAuraHolderMap())
    {
        SpellAuraHolder const* holder = kv.second;
        if (!holder || !holder->IsPositive())
            continue;
        if (IsHighValueMagicBuff(holder->GetSpellProto(), target))
            return true;
    }

    return false;
}

bool ManaBurnTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.pvpTacticsOverhaul || !AI_VALUE2(uint32, "spell id", "mana burn"))
        return false;

    if (AI_VALUE2(uint8, "mana", "self target") < sPlayerbotAIConfig.mediumMana ||
        AI_VALUE2(uint8, "health", "self target") < sPlayerbotAIConfig.lowHealth)
        return false;

    if (ai->ContainsStrategy(STRATEGY_TYPE_HEAL))
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !sServerFacade.IsAlive(member))
                    continue;
                if (bot->IsWithinDistInMap(member, 40.0f) && member->GetHealthPercent() < sPlayerbotAIConfig.lowHealth)
                    return false;
            }
        }
    }

    Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (!target || !target->IsPlayer() || !sServerFacade.IsAlive(target) ||
        target->GetPowerType() != POWER_MANA || !sServerFacade.IsHostileTo(bot, target) ||
        !bot->IsWithinDistInMap(target, 30.0f))
        return false;

    return AI_VALUE2(uint8, "mana", "current target") >= 20;
}