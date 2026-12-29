
#include "playerbot/playerbot.h"
#include "WarlockTriggers.h"
#include "WarlockActions.h"

using namespace ai;

bool DemonArmorTrigger::IsActive() 
{
	Unit* target = GetTarget();
	return !ai->HasAura("demon skin", target) &&
		   !ai->HasAura("demon armor", target) &&
		   !ai->HasAura("fel armor", target);
}

bool SpellstoneTrigger::IsActive() 
{
    return BuffTrigger::IsActive() && AI_VALUE2(uint32, "item count", getName()) > 0;
}

bool InfernoTrigger::IsActive()
{
    if (bot->GetMap() && (bot->GetMap()->IsDungeon() || bot->GetMap()->IsRaid()))
        return false;

	return AI_VALUE(uint8, "possible attack targets count") > 1 && bot->HasSpell(1122) && bot->HasItemCount(5565, 1) && !urand(0, 2);
}

bool CorruptionTrigger::IsActive()
{
	Unit* target = GetTarget();
	return target && !ai->HasAura("corruption", target) && !ai->HasAura("seed of corruption", target) && !HasMaxDebuffs();
}

bool LifeTapTrigger::IsActive()
{
	const uint32 mana = AI_VALUE2(uint8, "mana", "self target");
	if (mana <= sPlayerbotAIConfig.lowMana)
	{
		const uint32 health = AI_VALUE2(uint8, "health", "self target");
		if (health >= sPlayerbotAIConfig.mediumHealth)
		{
			return true;
		}
	}

	return false;
}

bool DrainSoulTrigger::IsActive()
{
	// If no item cheats enabled
    if (!ai->HasCheat(BotCheatMask::item))
    {
        if (!AI_VALUE2(uint32, "spell id", "drain soul"))
            return false;

        // Check if it has less than 5 soul shards
        if (bot->HasItemCount(6265, 5))
            return false;

        // Verify actual bag / soul bag space for a Soul Shard
        // (BagSpaceValue returns percent full, so the old "bag space > 0" check was inverted)
        ItemPosCountVec dest;
        if (bot->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, 6265, 1) != EQUIP_ERR_OK)
            return false;

        Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (!target || !target->IsAlive() || !bot->isHonorOrXPTarget(target))
            return false;

        // Only channel Drain Soul when target is actually near death (avoid channeling at 15% on high-HP bosses)
        const uint32 targetHealth = AI_VALUE2(uint8, "health", "current target");
        if (targetHealth > 0 && targetHealth <= 15 &&
            (targetHealth <= 5 || target->GetHealth() <= bot->GetMaxHealth() * 2))
        {
            return true;
        }
    }

	return false;
}

bool CorruptionOnAttackerTrigger::IsActive()
{
    if (DebuffOnAttackerTrigger::IsActive())
    {
        return !ai->HasAura("seed of corruption", GetTarget(), false, true);
	}

	return false;
}

bool SeedOfCorruptionOnAttackerTrigger::IsActive()
{
    if (DebuffOnAttackerTrigger::IsActive())
    {
        return AI_VALUE(uint8, "possible attack targets count") >= 3;
    }

    return false;
}

bool NoCurseTrigger::IsActive()
{
	Unit* target = GetTarget();
	if (target)
	{
#ifdef MANGOSBOT_ZERO
		if (ai->GetAuras(target, false, false).size() >= 16)
			return false;
#endif
		return !ai->HasAura("curse of agony", target, false, true) &&
			   !ai->HasAura("curse of doom", target, false, true) &&
			   !ai->HasAura("curse of recklessness", target, false, true) &&
			   !ai->HasAura("curse of shadow", target, false, true) &&
			   !ai->HasAura("curse of the elements", target, false, true) &&
			   !ai->HasAura("curse of weakness", target, false, true) &&
			   !ai->HasAura("curse of tongues", target, false, true) &&
			   !ai->HasAura("curse of exhaustion", target, false, true);
	}

	return false;
}

bool NoCurseOnAttackerTrigger::IsActive()
{
    std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "possible attack targets");
    Unit* currentTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    for (std::list<ObjectGuid>::iterator i = attackers.begin(); i != attackers.end(); ++i)
    {
        Unit* attacker = ai->GetUnit(*i);
        if (attacker && attacker != currentTarget)
        {
#ifdef MANGOSBOT_ZERO
			if (ai->GetAuras(attacker, false, false).size() >= 16)
				continue;
#endif
			if (!ai->HasAura("curse of agony", attacker, false, true) &&
				!ai->HasAura("curse of doom", attacker, false, true) &&
				!ai->HasAura("curse of recklessness", attacker, false, true) &&
				!ai->HasAura("curse of shadow", attacker, false, true) &&
				!ai->HasAura("curse of the elements", attacker, false, true) &&
				!ai->HasAura("curse of weakness", attacker, false, true) &&
				!ai->HasAura("curse of tongues", attacker, false, true) &&
				!ai->HasAura("curse of exhaustion", attacker, false, true))
			{
				return true;
			}
        }
    }

	return false;
}

bool FearPvpTrigger::IsActive()
{
    Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
	if (target && target->IsPlayer())
	{
		// Check if low health
        const uint8 health = AI_VALUE2(uint8, "health", "self target");
        if (health <= sPlayerbotAIConfig.lowHealth)
        {
			// Check if targeting bot
			if (target->GetSelectionGuid() == bot->GetObjectGuid())
			{
                // Check if the bot has feared anyone
                bool alreadyFeared = false;
                std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
                for (std::list<ObjectGuid>::iterator i = attackers.begin(); i != attackers.end(); ++i)
                {
                    Unit* attacker = ai->GetUnit(*i);
                    if (ai->HasAura("fear", attacker, false, true))
                    {
                        alreadyFeared = true;
                        break;
                    }
                }

                if (!alreadyFeared)
                {
                    const float distance = target->GetDistance(bot);
                    return distance <= 10.0f;
                }
			}
		}
	}

	return false;
}

bool ConflagrateTrigger::IsActive()
{
	Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
	if (target)
	{
		// Check if immolate in target
		Aura* aura = ai->GetAura("immolate", target, true);
		if (aura)
		{
			// Check if immolate is about to expire
			if (aura->GetAuraDuration() <= 3500)
			{
				return true;
			}
		}
	}

	return false;
}

bool DemonicSacrificeTrigger::IsActive()
{
	if (ai->HasStrategy("pet", BotState::BOT_STATE_COMBAT))
	{
		return ai->HasSpell(18788) &&
			   !ai->HasAura(18789, bot) && // Burning Wish (Imp)
			   !ai->HasAura(18790, bot) && // Fel Stamina (Voidwalker)
			   !ai->HasAura(18791, bot) && // Touch of Shadow (Succubus)
			   !ai->HasAura(18792, bot) && // Fel Energy (Felhunter)
			   !ai->HasAura(35701, bot);   // Touch of Shadow (Felguard)
	}

	return false;
}

bool SoulLinkTrigger::IsActive()
{
	return ai->HasSpell(19028) && !ai->HasAura(19028, bot) && ai->GetUnit(AI_VALUE(ObjectGuid, "pet target"));
}

bool NoSpecificPetTrigger::IsActive()
{
    Unit* pet = ai->GetUnit(AI_VALUE(ObjectGuid, "pet target"));
    if (pet)
    {
        return pet->GetEntry() != entry;
    }

    return true;
}

uint32 SoulstoneTrigger::GetItemId()
{
    if (!ai->HasCheat(BotCheatMask::item))
    {
        static const uint32 soulstoneIds[] = { 36895, 22116, 16896, 16895, 16893, 16892, 5232 };
        for (uint32 id : soulstoneIds)
        {
            if (bot->HasItemCount(id, 1))
                return id;
        }
        return 0;
    }

    uint32 itemId = 0;
    const uint32 level = bot->GetLevel();
    if (level >= 18 && level < 30)
    {
        itemId = 5232;
    }
    else if (level >= 30 && level < 40)
    {
        itemId = 16892;
    }
    else if (level >= 40 && level < 50)
    {
        itemId = 16893;
    }
    else if (level >= 50 && level < 60)
    {
        itemId = 16895;
    }
    else if (level >= 60 && level < 70)
    {
        itemId = 16896;
    }
    else if (level >= 70 && level < 76)
    {
        itemId = 22116;
    }
    else if (level >= 76)
    {
        itemId = 36895;
    }

    return itemId;
}

namespace
{
    bool HasMagicCcDebuffWarlock(Unit* unit)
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

    bool IsHighValueDevourBuff(SpellEntry const* proto, Unit* target)
    {
        if (!proto || proto->Dispel != DISPEL_MAGIC || IsPassiveSpell(proto))
            return false;

        if (target && (target->HasAura(23333) || target->HasAura(23335) || target->HasAura(34976)))
            return true;

        std::string name = proto->SpellName[0] ? proto->SpellName[0] : "";
        return name == "Power Word: Shield" ||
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
               name == "Fear Ward";
    }

    Unit* GetReadyFelhunter(PlayerbotAI* ai, Player* bot)
    {
        Unit* pet = ai->GetUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("pet target")->Get());
        if (!pet || !sServerFacade.IsAlive(pet) || pet->GetEntry() != 417)
            return nullptr;
        if (bot->GetDistance(pet) > sPlayerbotAIConfig.sightDistance)
            return nullptr;
        uint32 spellId = ai->GetAiObjectContext()->GetValue<uint32>("spell id", "devour magic")->Get();
        if (!spellId || !pet->HasSpell(spellId) || !pet->IsSpellReady(spellId))
            return nullptr;
        return pet;
    }
}

bool DevourMagicTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.pvpTacticsOverhaul)
        return false;

    Unit* pet = GetReadyFelhunter(ai, bot);
    if (!pet)
        return false;

    Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (!target || !target->IsPlayer() || !sServerFacade.IsAlive(target) ||
        !sServerFacade.IsHostileTo(bot, target) || !pet->IsWithinDistInMap(target, 30.0f))
        return false;

    for (auto const& kv : target->GetSpellAuraHolderMap())
    {
        SpellAuraHolder const* holder = kv.second;
        if (!holder || !holder->IsPositive())
            continue;
        if (IsHighValueDevourBuff(holder->GetSpellProto(), target))
            return true;
    }

    return false;
}

bool DevourMagicOnPartyTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.pvpTacticsOverhaul)
        return false;

    Unit* pet = GetReadyFelhunter(ai, bot);
    if (!pet)
        return false;

    if (pet->IsWithinDistInMap(bot, 30.0f) && HasMagicCcDebuffWarlock(bot))
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot)
                continue;
            if (pet->IsWithinDistInMap(member, 30.0f) && HasMagicCcDebuffWarlock(member))
                return true;
        }
    }

    return false;
}
