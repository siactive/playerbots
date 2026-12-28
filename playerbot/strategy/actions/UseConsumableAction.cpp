#include "playerbot/playerbot.h"
#include "UseConsumableAction.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/AiFactory.h"

using namespace ai;

// Flasks vanilla
const std::vector<uint32> UseConsumableAction::knownFlaskAuras = {
    17626,  // Flask of the Titans
    17627,  // Flask of Distilled Wisdom
    17628,  // Flask of Supreme Power
    17629,  // Flask of Chromatic Resistance
    17624,  // Flask of Petrification
};

// Food buffs vanilla (actual triggered buff aura IDs, not eating channel spell IDs)
const std::vector<uint32> UseConsumableAction::knownFoodBuffAuras = {
    18191,  // Increased Stamina (Cooked Glossy Mightfish)
    18192,  // Increased Agility (Grilled Squid)
    18193,  // Increased Spirit (Hot Smoked Bass)
    18194,  // Mana Regeneration (Nightfin Soup)
    18125,  // Blessed Sunfruit
    18141,  // Blessed Sunfruit Juice
    18222,  // Health Regeneration (Poached Sunscale Salmon)
    19705,  // Well Fed (+2 Sta/Spi)
    19706,  // Well Fed (+4 Sta/Spi)
    19708,  // Well Fed (+6 Sta/Spi)
    19709,  // Well Fed (+8 Sta/Spi)
    19710,  // Well Fed (+12 Sta/Spi)
    19711,  // Well Fed (+14 Sta/Spi)
    22730,  // Increased Intellect (Runn Tum Tuber Surprise)
    24799,  // Well Fed (+20 Str, Smoked Desert Dumplings)
    25661,  // Increased Stamina (+25 Sta, Dirge's Kickin' Chimaerok Chops)
    25694,  // Well Fed (+3 MP5, Smoked Sagefish)
    25941,  // Well Fed (+6 MP5, Sagefish Delight)
};

const std::vector<uint32> UseConsumableAction::alcoholItemIds = {
    21151,
};

// Never use these items 
const std::vector<uint32> UseConsumableAction::excludedItemIds = {
    13455,  // Greater Stoneshield Potion
    13461,  // Mighty Rage Potion
    5634,   // Free Action Potion
    13457,  // Greater Fire Protection Potion
    13456,  // Greater Frost Protection Potion
    13460,  // Greater Holy Protection Potion
    13458,  // Greater Nature Protection Potion
    13459,  // Greater Shadow Protection Potion
    13462,  // Greater Arcane Protection Potion
};

bool UseConsumableAction::IsProtectionConsumable(const ItemPrototype* proto) const
{
    for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
    {
        uint32 spellId = proto->Spells[i].SpellId;
        if (!spellId)
            continue;

        const SpellEntry* spellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!spellInfo)
            continue;

        for (int j = 0; j < 3; ++j)
        {
            if (spellInfo->EffectApplyAuraName[j] == SPELL_AURA_SCHOOL_ABSORB)
                return true;
        }

        bool hasMagicResistance = false;
        bool hasOtherBuff = false;
        for (int j = 0; j < 3; ++j)
        {
            if (spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_RESISTANCE)
            {
                // Physical armor elixirs (SPELL_SCHOOL_MASK_NORMAL only) are stat buffs, not magic protection potions.
                if (spellInfo->EffectMiscValue[j] & ~SPELL_SCHOOL_MASK_NORMAL)
                    hasMagicResistance = true;
                else if (spellInfo->EffectMiscValue[j] & SPELL_SCHOOL_MASK_NORMAL)
                    hasOtherBuff = true;
            }
            else if (spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_STAT ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_ATTACK_POWER ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_RANGED_ATTACK_POWER ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_DAMAGE_DONE ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_HIT_CHANCE ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_CRIT_PERCENT ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_POWER_REGEN ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_PERIODIC_ENERGIZE ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_HEALING_DONE ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_INCREASE_HEALTH ||
                spellInfo->EffectApplyAuraName[j] == SPELL_AURA_MOD_INCREASE_ENERGY)
                hasOtherBuff = true;
        }

        if (hasMagicResistance && !hasOtherBuff)
            return true;
    }
    return false;
}

bool UseConsumableAction::IsPotionLike(const ItemPrototype* proto) const
{
    for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
    {
        uint32 spellId = proto->Spells[i].SpellId;
        if (!spellId)
            continue;

        if (proto->Spells[i].SpellCategory == 4)
            return true;

        // Classic elixirs such as Mageblood Potion and Troll's Blood Potion carry item SpellCategory 79
        // (1-hour elixir buff) even though their underlying spell_template Category is 4.
        if (proto->Spells[i].SpellCategory != 79)
        {
            const SpellEntry* spellInfo = sServerFacade.LookupSpellInfo(spellId);
            if (spellInfo && spellInfo->Category == 4)
                return true;
        }
    }
    return false;
}

bool UseConsumableAction::IsFoodOrDrink(const ItemPrototype* proto) const
{
    if (proto->Class != ITEM_CLASS_CONSUMABLE)
        return false;

    for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
    {
        if (proto->Spells[i].SpellId &&
            (proto->Spells[i].SpellCategory == 11 || proto->Spells[i].SpellCategory == 59))
            return true;
    }
    return false;
}

bool UseConsumableAction::IsDirectStatBuffSpell(const SpellEntry* spellInfo) const
{
    if (!spellInfo)
        return false;

    if (spellInfo->SpellName[0])
    {
        std::string name = spellInfo->SpellName[0];
        if (name == "Food" || name == "Drink" || name == "Brain Food")
            return false;
    }

    // Require genuine buff duration (>= 5 minutes) to exclude short tactical/combat potions, mana gems, tea, etc.
    if (GetSpellDuration(spellInfo) < 5 * MINUTE * IN_MILLISECONDS)
        return false;

    for (int j = 0; j < 3; ++j)
    {
        if (spellInfo->EffectBasePoints[j] < 0)
            continue;

        switch (spellInfo->EffectApplyAuraName[j])
        {
        case SPELL_AURA_MOD_STAT:
        case SPELL_AURA_MOD_ATTACK_POWER:
        case SPELL_AURA_MOD_RANGED_ATTACK_POWER:
        case SPELL_AURA_MOD_DAMAGE_DONE:
        case SPELL_AURA_MOD_HIT_CHANCE:
        case SPELL_AURA_MOD_CRIT_PERCENT:
        case SPELL_AURA_MOD_POWER_REGEN:
        case SPELL_AURA_PERIODIC_ENERGIZE:
        case SPELL_AURA_MOD_HEALING_DONE:
        case SPELL_AURA_MOD_INCREASE_HEALTH:
        case SPELL_AURA_MOD_INCREASE_ENERGY:
        case SPELL_AURA_MOD_HEALTH_REGEN_IN_COMBAT:
        case SPELL_AURA_PERIODIC_HEAL:
            return true;
        case SPELL_AURA_MOD_RESISTANCE:
            if ((spellInfo->EffectMiscValue[j] & SPELL_SCHOOL_MASK_NORMAL) != 0 &&
                (spellInfo->EffectMiscValue[j] & ~SPELL_SCHOOL_MASK_NORMAL) == 0)
                return true;
            break;
        default:
            break;
        }
    }

    return false;
}

bool UseConsumableAction::IsStatBuffSpell(uint32 spellId) const
{
    return ResolveBuffAuraSpellId(spellId) != 0;
}

uint32 UseConsumableAction::ResolveBuffAuraSpellId(uint32 spellId, uint8 depth) const
{
    const SpellEntry* spellInfo = sServerFacade.LookupSpellInfo(spellId);
    if (!spellInfo)
        return 0;

    if (IsDirectStatBuffSpell(spellInfo))
        return spellId;

    if (depth < 2)
    {
        for (int j = 0; j < 3; ++j)
        {
            uint32 trigId = spellInfo->EffectTriggerSpell[j];
            if (trigId && trigId != spellId)
            {
                if (uint32 resolved = ResolveBuffAuraSpellId(trigId, depth + 1))
                    return resolved;
            }
        }
    }

    return 0;
}

void UseConsumableAction::CollectPossibleAuraIds(uint32 spellId, std::vector<uint32>& outIds, uint8 depth) const
{
    outIds.push_back(spellId);

    if (depth >= 2)
        return;

    const SpellEntry* spellInfo = sServerFacade.LookupSpellInfo(spellId);
    if (!spellInfo)
        return;

    for (int j = 0; j < 3; ++j)
    {
        uint32 trigId = spellInfo->EffectTriggerSpell[j];
        if (trigId && trigId != spellId)
            CollectPossibleAuraIds(trigId, outIds, depth + 1);
    }
}

bool UseConsumableAction::ClassifyConsumable(const ItemPrototype* proto, ConsumableType& outType, uint32& outSpellId) const
{
    if (!proto || proto->Class != ITEM_CLASS_CONSUMABLE)
        return false;

    if (proto->SubClass == ITEM_SUBCLASS_POTION)
        return false;

    for (uint32 id : excludedItemIds)
    {
        if (proto->ItemId == id)
            return false;
    }

    auto isOnUseTrigger = [](uint32 trigger) -> bool {
#ifdef MANGOSBOT_ZERO
        return trigger == ITEM_SPELLTRIGGER_ON_USE || trigger == ITEM_SPELLTRIGGER_ON_NO_DELAY_USE;
#else
        return trigger == ITEM_SPELLTRIGGER_ON_USE;
#endif
    };

    for (uint32 id : alcoholItemIds)
    {
        if (proto->ItemId == id)
        {
            for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
            {
                if (proto->Spells[i].SpellId && isOnUseTrigger(proto->Spells[i].SpellTrigger))
                {
                    outSpellId = proto->Spells[i].SpellId;
                    outType = ConsumableType::Alcohol;
                    return true;
                }
            }
            return false;
        }
    }

    if (proto->SubClass == ITEM_SUBCLASS_FLASK)
    {
        bool isRealFlask = false;
        uint32 flaskSpellId = 0;
        for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
        {
            uint32 spellId = proto->Spells[i].SpellId;
            if (!spellId || !isOnUseTrigger(proto->Spells[i].SpellTrigger))
                continue;

            std::vector<uint32> possibleAuras;
            CollectPossibleAuraIds(spellId, possibleAuras);
            for (uint32 auraId : possibleAuras)
            {
                for (uint32 flaskAura : knownFlaskAuras)
                {
                    if (auraId == flaskAura)
                    {
                        isRealFlask = true;
                        flaskSpellId = auraId;
                        break;
                    }
                }
                if (isRealFlask)
                    break;
            }
            if (isRealFlask)
                break;
        }

        if (isRealFlask && flaskSpellId)
        {
            outSpellId = flaskSpellId;
            outType = ConsumableType::Flask;
            return true;
        }

        if (IsPotionLike(proto) || IsProtectionConsumable(proto) || IsFoodOrDrink(proto))
            return false;

        for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
        {
            uint32 spellId = proto->Spells[i].SpellId;
            if (!spellId || !isOnUseTrigger(proto->Spells[i].SpellTrigger))
                continue;

            if (uint32 resolved = ResolveBuffAuraSpellId(spellId))
            {
                outSpellId = resolved;
                outType = ConsumableType::Elixir;
                return true;
            }
        }
        return false;
    }

    if (proto->SubClass == ITEM_SUBCLASS_ELIXIR)
    {
        if (IsPotionLike(proto) || IsProtectionConsumable(proto) || IsFoodOrDrink(proto))
            return false;

        for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
        {
            uint32 spellId = proto->Spells[i].SpellId;
            if (!spellId || !isOnUseTrigger(proto->Spells[i].SpellTrigger))
                continue;

            if (uint32 resolved = ResolveBuffAuraSpellId(spellId))
            {
                outSpellId = resolved;
                outType = ConsumableType::Elixir;
                return true;
            }
        }
        return false;
    }

    if (proto->SubClass == ITEM_SUBCLASS_FOOD ||
        proto->SubClass == ITEM_SUBCLASS_CONSUMABLE ||
        proto->SubClass == ITEM_SUBCLASS_CONSUMABLE_OTHER)
    {
        if (IsProtectionConsumable(proto) || IsPotionLike(proto))
            return false;

        for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
        {
            uint32 spellId = proto->Spells[i].SpellId;
            if (!spellId || !isOnUseTrigger(proto->Spells[i].SpellTrigger))
                continue;

            uint32 resolved = ResolveBuffAuraSpellId(spellId);
            if (!resolved)
                continue;

            outSpellId = resolved;
            if (proto->Spells[i].SpellCategory == 11 || proto->Spells[i].SpellCategory == 59)
                outType = ConsumableType::FoodBuff;
            else
                outType = ConsumableType::Elixir;
            return true;
        }
        return false;
    }

    if (proto->SubClass == ITEM_SUBCLASS_SCROLL)
    {
        for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
        {
            uint32 spellId = proto->Spells[i].SpellId;
            if (!spellId || !isOnUseTrigger(proto->Spells[i].SpellTrigger))
                continue;

            if (uint32 resolved = ResolveBuffAuraSpellId(spellId))
            {
                outSpellId = resolved;
                outType = ConsumableType::Scroll;
                return true;
            }
        }
        return false;
    }

    return false;
}

bool UseConsumableAction::HasActiveFlask() const
{
    for (uint32 id : knownFlaskAuras)
        if (ai->HasAura(id, bot))
            return true;
    return false;
}

bool UseConsumableAction::HasActiveFoodBuff() const
{
    for (uint32 id : knownFoodBuffAuras)
        if (ai->HasAura(id, bot))
            return true;

    if (ai->HasAura("well fed", bot))
        return true;

    if (ai->HasAura("food", bot) || ai->HasAura("drink", bot))
        return true;

    if (bot->IsNonMeleeSpellCasted(false, false, true))
        return true;

    return false;
}

bool UseConsumableAction::HasAnyCandidateAura(const ConsumableCandidate& candidate) const
{
    std::vector<uint32> auraIds;
    CollectPossibleAuraIds(candidate.spellId, auraIds);

    const ItemPrototype* proto = candidate.item ? candidate.item->GetProto() : nullptr;
    if (proto)
    {
        for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
        {
            uint32 itemSpellId = proto->Spells[i].SpellId;
            if (itemSpellId)
            {
                CollectPossibleAuraIds(itemSpellId, auraIds);
            }
        }
    }

    for (uint32 id : auraIds)
    {
        if (ai->HasAura(id, bot))
            return true;
    }

    // Prevent bouncing lower-rank scrolls/elixirs against an already-active same-named buff
    // (e.g. Scroll of Strength I when Scroll of Strength II is already active).
    const SpellEntry* candSpell = sServerFacade.LookupSpellInfo(candidate.spellId);
    if (candSpell && candSpell->SpellName[0] && candSpell->SpellName[0][0] != '\0')
    {
        const char* candName = candSpell->SpellName[0];
        if (strcmp(candName, "Food") != 0 && strcmp(candName, "Drink") != 0 &&
            strcmp(candName, "Brain Food") != 0 && strcmp(candName, "Well Fed") != 0)
        {
            Unit::SpellAuraHolderMap const& auras = bot->GetSpellAuraHolderMap();
            for (auto const& pair : auras)
            {
                SpellEntry const* activeProto = pair.second ? pair.second->GetSpellProto() : nullptr;
                if (activeProto && activeProto->SpellName[0] && strcmp(activeProto->SpellName[0], candName) == 0)
                    return true;
            }
        }
    }

    return false;
}

BotConsumableRole UseConsumableAction::GetBotRole() const
{
    const uint8 cls = bot->getClass();
    const int tab = AiFactory::GetPlayerSpecTab(bot);

    switch (cls)
    {
        // --- Warrior -----------------------------------------------------------
    case CLASS_WARRIOR:
        if (ai->IsTank(bot) || tab == 2)        // Protection / active tank
            return BotConsumableRole::Tank;
        return BotConsumableRole::MeleeDps;     // Arms / Fury

        // --- Paladin -----------------------------------------------------------
    case CLASS_PALADIN:
        if (ai->IsTank(bot))                    // Active tank
            return BotConsumableRole::Tank;
        if (ai->IsHeal(bot))                    // Active healer
            return BotConsumableRole::Healer;
        if (tab == 0)                           // Holy
            return BotConsumableRole::Healer;
        if (tab == 1)                           // Protection
            return BotConsumableRole::Tank;
        return BotConsumableRole::MeleeDps;     // Retribution

        // --- Hunter ------------------------------------------------------------
    case CLASS_HUNTER:
        return BotConsumableRole::RangedPhysDps; // All specs

        // --- Rogue -------------------------------------------------------------
    case CLASS_ROGUE:
        return BotConsumableRole::MeleeDps;     // All specs

        // --- Priest ------------------------------------------------------------
    case CLASS_PRIEST:
        if (ai->IsHeal(bot))                    // Active healer
            return BotConsumableRole::Healer;
        if (tab == 2)                           // Shadow
            return BotConsumableRole::CasterDps;
        return BotConsumableRole::Healer;       // Discipline / Holy

        // --- Shaman ------------------------------------------------------------
    case CLASS_SHAMAN:
        if (ai->IsHeal(bot))                    // Active healer
            return BotConsumableRole::Healer;
        if (tab == 0)                           // Elemental
            return BotConsumableRole::CasterDps;
        if (tab == 1)                           // Enhancement
            return BotConsumableRole::MeleeDps;
        return BotConsumableRole::Healer;       // Restoration

        // --- Mage --------------------------------------------------------------
    case CLASS_MAGE:
        return BotConsumableRole::CasterDps;    // All specs

        // --- Warlock -----------------------------------------------------------
    case CLASS_WARLOCK:
        return BotConsumableRole::CasterDps;    // All specs

        // --- Druid -------------------------------------------------------------
    case CLASS_DRUID:
        if (ai->IsTank(bot))                    // Active bear tank
            return BotConsumableRole::Tank;
        if (ai->IsHeal(bot))                    // Active healer
            return BotConsumableRole::Healer;
        if (tab == 0)                           // Balance
            return BotConsumableRole::CasterDps;
        if (tab == 1)                           // Feral
            return BotConsumableRole::MeleeDps;
        return BotConsumableRole::Healer;       // Restoration

    default:
        return BotConsumableRole::MeleeDps;
    }
}

float UseConsumableAction::GetStatWeight(uint32 statType) const
{
    const BotConsumableRole role = GetBotRole();

    // Irrelevant stats return 0.0f so bots do not waste off-role scrolls/elixirs/food buffs.
    switch (statType)
    {
    case 0: // Strength
        switch (role)
        {
        case BotConsumableRole::MeleeDps:       return 1.0f;
        case BotConsumableRole::RangedPhysDps:  return 0.0f;
        case BotConsumableRole::CasterDps:      return 0.0f;
        case BotConsumableRole::Healer:         return 0.0f;
        case BotConsumableRole::Tank:           return 0.6f;
        }
        break;

    case 1: // Agility
        switch (role)
        {
        case BotConsumableRole::MeleeDps:       return 1.0f;
        case BotConsumableRole::RangedPhysDps:  return 1.0f;
        case BotConsumableRole::CasterDps:      return 0.0f;
        case BotConsumableRole::Healer:         return 0.0f;
        case BotConsumableRole::Tank:           return 0.8f;
        }
        break;

    case 2: // Stamina
        switch (role)
        {
        case BotConsumableRole::MeleeDps:       return 0.3f;
        case BotConsumableRole::RangedPhysDps:  return 0.3f;
        case BotConsumableRole::CasterDps:      return 0.3f;
        case BotConsumableRole::Healer:         return 0.3f;
        case BotConsumableRole::Tank:           return 1.0f;
        }
        break;

    case 3: // Intellect
        switch (role)
        {
        case BotConsumableRole::MeleeDps:       return bot->HasMana() ? 0.15f : 0.0f;
        case BotConsumableRole::RangedPhysDps:  return 0.3f;
        case BotConsumableRole::CasterDps:      return 1.0f;
        case BotConsumableRole::Healer:         return 1.0f;
        case BotConsumableRole::Tank:           return bot->HasMana() ? 0.15f : 0.0f;
        }
        break;

    case 4: // Spirit
        switch (role)
        {
        case BotConsumableRole::MeleeDps:       return 0.0f;
        case BotConsumableRole::RangedPhysDps:  return 0.0f;
        case BotConsumableRole::CasterDps:      return 0.4f;
        case BotConsumableRole::Healer:         return 0.6f;
        case BotConsumableRole::Tank:           return 0.0f;
        }
        break;
    }

    return 0.0f;
}

float UseConsumableAction::ScoreSpellStats(uint32 spellId) const
{
    const SpellEntry* spellInfo = sServerFacade.LookupSpellInfo(spellId);
    if (!spellInfo)
        return 0.0f;

    const BotConsumableRole role = GetBotRole();
    const uint8 cls = bot->getClass();
    const int tab = AiFactory::GetPlayerSpecTab(bot);
    float score = 0.0f;

    for (int i = 0; i < 3; ++i)
    {
        if (spellInfo->EffectBasePoints[i] < 0)
            continue;

        float amount = float(spellInfo->EffectBasePoints[i] + 1);

        switch (spellInfo->EffectApplyAuraName[i])
        {
        case SPELL_AURA_MOD_STAT:
        {
            int32 stat = spellInfo->EffectMiscValue[i];
            if (stat == -1) // all stats
            {
                for (uint32 s = 0; s < 5; ++s)
                    score += amount * GetStatWeight(s);
            }
            else if (stat >= 0 && stat <= 4)
            {
                score += amount * GetStatWeight((uint32)stat);
            }
            break;
        }
        case SPELL_AURA_MOD_ATTACK_POWER:
        {
            float w = 0.0f;
            switch (role)
            {
            case BotConsumableRole::MeleeDps:       w = 1.0f; break;
            case BotConsumableRole::Tank:           w = 0.5f; break;
            default:                                w = 0.0f; break;
            }
            score += amount * w;
            break;
        }
        case SPELL_AURA_MOD_RANGED_ATTACK_POWER:
        {
            if (role == BotConsumableRole::RangedPhysDps)
                score += amount;
            break;
        }
        case SPELL_AURA_MOD_DAMAGE_DONE:
        {
            if (role != BotConsumableRole::CasterDps)
                break;

            uint32 schoolMask = uint32(spellInfo->EffectMiscValue[i]);
            uint32 magicBits = schoolMask & (SPELL_SCHOOL_MASK_ARCANE | SPELL_SCHOOL_MASK_FIRE | SPELL_SCHOOL_MASK_FROST | SPELL_SCHOOL_MASK_SHADOW | SPELL_SCHOOL_MASK_NATURE | SPELL_SCHOOL_MASK_HOLY);
            // Count set school bits; multi-school (e.g. Arcane Elixir / Supreme Power) fits all caster DPS.
            uint32 schoolCount = 0;
            for (uint32 m = magicBits; m; m &= (m - 1))
                ++schoolCount;

            bool matchesCaster = (schoolMask == 0 || schoolCount >= 2);
            if (!matchesCaster)
            {
                if ((magicBits & SPELL_SCHOOL_MASK_FIRE) && ((cls == CLASS_MAGE && tab == 1) || cls == CLASS_WARLOCK))
                    matchesCaster = true;
                else if ((magicBits & SPELL_SCHOOL_MASK_FROST) && (cls == CLASS_MAGE && tab == 2))
                    matchesCaster = true;
                else if ((magicBits & SPELL_SCHOOL_MASK_SHADOW) && (cls == CLASS_WARLOCK || (cls == CLASS_PRIEST && tab == 2)))
                    matchesCaster = true;
                else if ((magicBits & SPELL_SCHOOL_MASK_NATURE) && ((cls == CLASS_DRUID && tab == 0) || (cls == CLASS_SHAMAN && tab == 0)))
                    matchesCaster = true;
                else if ((magicBits & SPELL_SCHOOL_MASK_ARCANE) && ((cls == CLASS_MAGE && tab == 0) || (cls == CLASS_DRUID && tab == 0)))
                    matchesCaster = true;
            }

            if (matchesCaster)
                score += amount;
            break;
        }
        case SPELL_AURA_MOD_HIT_CHANCE:
        case SPELL_AURA_MOD_CRIT_PERCENT:
        {
            if (role == BotConsumableRole::MeleeDps || role == BotConsumableRole::RangedPhysDps || role == BotConsumableRole::Tank)
                score += amount * 10.0f;
            break;
        }
        case SPELL_AURA_MOD_HEALING_DONE:
        {
            if (role == BotConsumableRole::Healer)
                score += amount;
            break;
        }
        case SPELL_AURA_MOD_POWER_REGEN:
        case SPELL_AURA_PERIODIC_ENERGIZE:
        {
            float w = 0.0f;
            switch (role)
            {
            case BotConsumableRole::Healer:         w = 3.0f; break;
            case BotConsumableRole::CasterDps:      w = 2.0f; break;
            case BotConsumableRole::RangedPhysDps:  w = 1.0f; break;
            default:                                w = bot->HasMana() ? 0.5f : 0.0f; break;
            }
            score += amount * w;
            break;
        }
        case SPELL_AURA_MOD_INCREASE_HEALTH:
        {
            float w = (role == BotConsumableRole::Tank) ? 0.15f : 0.05f;
            score += amount * w;
            break;
        }
        case SPELL_AURA_MOD_INCREASE_ENERGY:
        {
            if (role == BotConsumableRole::Healer || role == BotConsumableRole::CasterDps)
                score += amount * 0.05f;
            break;
        }
        case SPELL_AURA_MOD_HEALTH_REGEN_IN_COMBAT:
        case SPELL_AURA_PERIODIC_HEAL:
        {
            float w = (role == BotConsumableRole::Tank) ? 1.5f : ((role == BotConsumableRole::MeleeDps) ? 0.8f : 0.4f);
            score += amount * w;
            break;
        }
        case SPELL_AURA_MOD_RESISTANCE:
        {
            if ((spellInfo->EffectMiscValue[i] & SPELL_SCHOOL_MASK_NORMAL) != 0 &&
                (spellInfo->EffectMiscValue[i] & ~SPELL_SCHOOL_MASK_NORMAL) == 0)
            {
                float w = (role == BotConsumableRole::Tank) ? 0.08f : ((role == BotConsumableRole::MeleeDps) ? 0.02f : 0.01f);
                score += amount * w;
            }
            else
            {
                float w = (role == BotConsumableRole::Tank) ? 0.5f : 0.2f;
                score += amount * w;
            }
            break;
        }
        default:
            break;
        }
    }

    return score;
}

float UseConsumableAction::ScoreCandidate(const ConsumableCandidate& candidate) const
{
    if (candidate.type == ConsumableType::ArmorKit)
        return 600.0f + float(candidate.item ? candidate.item->GetProto()->ItemLevel : 0);

    if (candidate.type == ConsumableType::WeaponEnhancement)
        return 400.0f + float(candidate.item ? candidate.item->GetProto()->ItemLevel : 0);

    float base = ScoreSpellStats(candidate.spellId);
    if (base <= 0.0f)
        return 0.0f;

    // Priority: Flask -> Elixir -> WeaponEnhancement -> Scroll -> Food -> Alcohol
    switch (candidate.type)
    {
    case ConsumableType::Flask:    base += 1000.0f; break;
    case ConsumableType::Elixir:   base += 500.0f;  break;
    case ConsumableType::Scroll:   base += 300.0f;  break;
    case ConsumableType::FoodBuff: base += 200.0f;  break;
    case ConsumableType::Alcohol:  base += 100.0f;  break;
    default: break;
    }

    return base;
}

bool UseConsumableAction::FindWeaponEnhancementCandidate(ConsumableCandidate& outCandidate) const
{
    if (bot->GetLevel() > 70)
        return false;

    const BotConsumableRole role = GetBotRole();
    const uint8 cls = bot->getClass();

    if (role == BotConsumableRole::MeleeDps || role == BotConsumableRole::Tank)
    {
        // Shamans use class weapon imbues, Rogues use poisons, Feral Druids do not gain stone damage in forms.
        if (cls == CLASS_SHAMAN || cls == CLASS_ROGUE || cls == CLASS_DRUID)
            return false;

        bool allowMainhand = true;
#ifndef MANGOSBOT_TWO
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || member == bot || !member->IsInWorld() || !group->SameSubGroup(bot, member))
                    continue;

                if (member->getClass() == CLASS_SHAMAN && member->GetLevel() > 32)
                {
                    allowMainhand = false;
                    break;
                }
            }
        }
#endif

        auto trySlot = [&](uint8 slot) -> bool {
            Item* weapon = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!weapon || weapon->GetEnchantmentId(TEMP_ENCHANTMENT_SLOT) != 0)
                return false;

            Item* stone = ai->FindStoneFor(weapon);
            if (!stone || !stone->GetProto())
                return false;

            if (stone->GetProto()->DisplayInfoID == ELEMENTAL_SHARPENING_DISPLAYID && bot->GetInstanceId() == 0)
                return false;

            if (HasItemCooldown(stone->GetEntry()))
                return false;

            outCandidate.item = stone;
            outCandidate.targetWeapon = weapon;
            outCandidate.spellId = stone->GetProto()->Spells[0].SpellId;
            outCandidate.type = ConsumableType::WeaponEnhancement;
            return true;
        };

        if (allowMainhand && trySlot(EQUIPMENT_SLOT_MAINHAND))
            return true;

        if (trySlot(EQUIPMENT_SLOT_OFFHAND))
            return true;
    }
    else if (role == BotConsumableRole::CasterDps || role == BotConsumableRole::Healer)
    {
        Item* weapon = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
        if (weapon && weapon->GetEnchantmentId(TEMP_ENCHANTMENT_SLOT) == 0)
        {
            Item* oil = ai->FindOilFor(weapon);
            if (oil && oil->GetProto() && !HasItemCooldown(oil->GetEntry()))
            {
                outCandidate.item = oil;
                outCandidate.targetWeapon = weapon;
                outCandidate.spellId = oil->GetProto()->Spells[0].SpellId;
                outCandidate.type = ConsumableType::WeaponEnhancement;
                return true;
            }
        }
    }

    return false;
}

bool UseConsumableAction::FindArmorKitCandidate(ConsumableCandidate& outCandidate) const
{
    if (!sPlayerbotAIConfig.livingEconomyOverhaul)
        return false;

    static constexpr uint32 kArmorKitIds[] = { 15564, 8173, 4265, 2313, 2304 }; // Rugged -> Light
    static constexpr uint8 kArmorKitSlots[] = { EQUIPMENT_SLOT_CHEST, EQUIPMENT_SLOT_LEGS, EQUIPMENT_SLOT_HANDS, EQUIPMENT_SLOT_FEET };

    auto findItemInBags = [&](uint32 entry) -> Item*
    {
        for (uint32 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        {
            if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                if (pItem->GetEntry() == entry)
                    return pItem;
        }
        for (int bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
        {
            if (Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag))
            {
                for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
                {
                    if (Item* pItem = pBag->GetItemByPos(slot))
                        if (pItem->GetEntry() == entry)
                            return pItem;
                }
            }
        }
        return nullptr;
    };

    for (uint32 kitId : kArmorKitIds)
    {
        if (HasItemCooldown(kitId))
            continue;

        Item* kitItem = findItemInBags(kitId);
        if (!kitItem)
            continue;

        ItemPrototype const* proto = kitItem->GetProto();
        if (!proto || bot->CanUseItem(proto) != EQUIP_ERR_OK)
            continue;

        uint32 const spellId = proto->Spells[0].SpellId;
        SpellEntry const* spellInfo = spellId ? sServerFacade.LookupSpellInfo(spellId) : nullptr;
        if (!spellInfo)
            continue;

        for (uint8 eqSlot : kArmorKitSlots)
        {
            Item* armor = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, eqSlot);
            if (!armor || armor->GetEnchantmentId(PERM_ENCHANTMENT_SLOT) != 0)
                continue;

            if (!armor->IsFitToSpellRequirements(spellInfo))
                continue;

            outCandidate.item = kitItem;
            outCandidate.targetWeapon = armor;
            outCandidate.spellId = spellId;
            outCandidate.type = ConsumableType::ArmorKit;
            return true;
        }
    }

    return false;
}

std::vector<ConsumableCandidate> UseConsumableAction::CollectCandidates() const
{
    std::vector<ConsumableCandidate> results;

    auto inspectItem = [&](Item* item) {
        if (!item)
            return;

        const ItemPrototype* proto = item->GetProto();
        if (!proto || proto->Class != ITEM_CLASS_CONSUMABLE)
            return;

        if (bot->CanUseItem(proto) != EQUIP_ERR_OK)
            return;

        if (HasItemCooldown(proto->ItemId))
            return;

        ConsumableType type;
        uint32 spellId;
        if (!ClassifyConsumable(proto, type, spellId))
            return;

        ConsumableCandidate c;
        c.item = item;
        c.spellId = spellId;
        c.type = type;
        c.score = 0.0f;
        results.push_back(c);
    };

    for (int bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
        if (!pBag)
            continue;

        for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
            inspectItem(bot->GetItemByPos(bag, slot));
    }

    for (uint32 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        inspectItem(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));

    ConsumableCandidate weaponEnhancement;
    if (FindWeaponEnhancementCandidate(weaponEnhancement))
        results.push_back(weaponEnhancement);

    ConsumableCandidate armorKit;
    if (FindArmorKitCandidate(armorKit))
        results.push_back(armorKit);

    return results;
}

bool UseConsumableAction::SelectBestCandidate(ConsumableCandidate& outCandidate) const
{
    std::vector<ConsumableCandidate> candidates = CollectCandidates();
    if (candidates.empty())
        return false;

    for (auto& c : candidates)
        c.score = ScoreCandidate(c);

    std::sort(candidates.begin(), candidates.end(), [](const ConsumableCandidate& a, const ConsumableCandidate& b)
        {
            return a.score > b.score;
        });

    const bool hasFlask = HasActiveFlask();
    const bool hasFoodBuff = HasActiveFoodBuff();
    const bool inInstance = bot->IsInWorld() && bot->GetMap() && (bot->GetMap()->IsDungeon() || bot->GetMap()->IsRaid());

    for (const auto& c : candidates)
    {
        if (c.score <= 0.0f)
            continue;

        if (c.type == ConsumableType::WeaponEnhancement || c.type == ConsumableType::ArmorKit)
        {
            if (bot->IsMoving())
                continue;

            outCandidate = c;
            return true;
        }

        if (HasAnyCandidateAura(c))
            continue;

        switch (c.type)
        {
        case ConsumableType::Flask:
            if (hasFlask || !inInstance)
                continue;
            outCandidate = c;
            return true;

        case ConsumableType::Elixir:
        case ConsumableType::Alcohol:
        case ConsumableType::Scroll:
            outCandidate = c;
            return true;

        case ConsumableType::FoodBuff:
            if (hasFoodBuff || bot->IsMoving())
                continue;
            outCandidate = c;
            return true;

        default:
            continue;
        }
    }

    return false;
}

bool UseConsumableAction::isPossible()
{
    return !bot->InBattleGround() && !bot->IsTaxiFlying();
}

bool UseConsumableAction::isUseful()
{
    if (bot->IsInCombat() || !bot->IsAlive())
        return false;

    if (ai->HasCheat(BotCheatMask::item) && sPlayerbotAIConfig.cheatFreePotions)
        return false;

    if (bot->IsTaxiFlying() || bot->InBattleGround() || bot->IsMounted())
        return false;

    if (bot->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_RESTING))
        return false;

    if (bot->GetLevel() < 5)
        return false;

    if (bot->IsNonMeleeSpellCasted(false, false, true) || ai->HasAura("food", bot) || ai->HasAura("drink", bot))
        return false;

    ConsumableCandidate ready;
    return SelectBestCandidate(ready);
}

bool UseConsumableAction::Execute(Event& event)
{
    selectedItemId = 0;

    if (bot->IsInCombat() || !bot->IsAlive() || bot->IsMounted() || bot->IsNonMeleeSpellCasted(false, false, true) ||
        ai->HasAura("food", bot) || ai->HasAura("drink", bot))
        return false;

    ConsumableCandidate chosen;
    if (!SelectBestCandidate(chosen) || !chosen.item)
        return false;

    if ((chosen.type == ConsumableType::WeaponEnhancement || chosen.type == ConsumableType::ArmorKit) && chosen.targetWeapon)
    {
        if (bot->HasAuraType(SPELL_AURA_MOD_STEALTH))
            bot->RemoveSpellsCausingAura(SPELL_AURA_MOD_STEALTH);

        if (bot->getStandState() != UNIT_STAND_STATE_STAND)
            bot->SetStandState(UNIT_STAND_STATE_STAND);

        return UseItem(event.getOwner(), chosen.item->GetEntry(), chosen.targetWeapon);
    }

    if (chosen.type == ConsumableType::FoodBuff && IsFoodOrDrink(chosen.item->GetProto()))
        ai->StopMoving();

    selectedItemId = chosen.item->GetProto()->ItemId;
    return UseItemIdAction::Execute(event);
}