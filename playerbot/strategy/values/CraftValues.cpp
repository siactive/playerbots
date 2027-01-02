#include "CraftValues.h"
#include "ItemUsageValue.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/FactionMarketLedger.h"
#include "playerbot/RandomItemMgr.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/PlayerbotAI.h"
#include "Entities/Bag.h"
#include <algorithm>
#include <unordered_map>

using namespace ai;

static bool IsEndgameRaidCraftSpell(uint32 spellId)
{
    switch (spellId)
    {
        case 17574: // Greater Fire Protection Potion
        case 17575: // Greater Frost Protection Potion
        case 17576: // Greater Nature Protection Potion
        case 17577: // Greater Arcane Protection Potion
        case 17578: // Greater Shadow Protection Potion
        case 17580: // Major Mana Potion
        case 17634: // Flask of Petrification
        case 17635: // Flask of the Titans
        case 17636: // Flask of Distilled Wisdom
        case 17637: // Flask of Supreme Power
        case 17638: // Flask of Chromatic Resistance
        case 20034: // Enchant Weapon - Crusader
        case 22749: // Enchant Weapon - Spell Power
        case 22750: // Enchant Weapon - Healing Power
            return true;
        case 17187: // Transmute: Arcanite
        case 18560: // Mooncloth
        case 19047: // Cured Rugged Hide
        case 19566: // Salt Shaker (Refined Deeprock Salt)
            return sPlayerbotAIConfig.endgameEconomyAndResistance;
        default:
            return false;
    }
}

std::vector<uint32> CraftSpellsValue::Calculate()
{
    std::vector<uint32> spellIds;

    PlayerSpellMap const& spellMap = bot->GetSpellMap();

    for (auto& spell : spellMap)
    {
        uint32 spellId = spell.first;

        if (spell.second.state == PLAYERSPELL_REMOVED || spell.second.disabled || IsPassiveSpell(spellId))
            continue;

        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            continue;


        if (spellId == 818 && pSpellInfo->Effect[0] == SPELL_EFFECT_TRANS_DOOR) // Basic Campfire
        {
            spellIds.push_back(spellId);
            continue;
        }

        if (pSpellInfo->Effect[0] != SPELL_EFFECT_CREATE_ITEM)
            continue;      

        for (uint8 i = 0; i < MAX_EFFECT_INDEX; i++)
        {
            if (pSpellInfo->EffectItemType[i])
            {
                // Exclude class conjuration spells (Mage Conjure Food/Water/Mana Gem, Warlock stones)
                // from generic crafting: HasReagentsForValue returns 9999 for 0-reagent spells, causing
                // CraftRandomItemAction to dispatch `castnc <conjure> 20` and flood bags with 10-30 stacks.
                // Class strategies already handle conjuration via NoFoodTrigger/NoDrinkTrigger/etc.
                if (sPlayerbotAIConfig.livingEconomyOverhaul)
                {
                    ItemPrototype const* outProto = ObjectMgr::GetItemPrototype(pSpellInfo->EffectItemType[i]);
                    if (outProto && (outProto->Flags & ITEM_FLAG_CONJURED))
                        break;
                }

                spellIds.push_back(spellId);
                break;
            }
        }
    }

    if (sPlayerbotAIConfig.endgameEconomyAndResistance &&
        bot->GetSkillValue(SKILL_LEATHERWORKING) >= 250 &&
        bot->HasItemCount(15846, 1) &&
        std::find(spellIds.begin(), spellIds.end(), 19566u) == spellIds.end())
    {
        if (SpellEntry const* shakerSpell = sServerFacade.LookupSpellInfo(19566))
            spellIds.push_back(19566);
    }

    return spellIds;
}

SelfEnchantCandidate CraftSpellsValue::FindSelfEnchantCandidate(PlayerbotAI* ai)
{
    if (!ai || !sPlayerbotAIConfig.professionProgressionFixes)
        return {};

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context || !ai->HasSkill(SKILL_ENCHANTING))
        return {};

    std::vector<uint32> enchantSpells = AI_VALUE(std::vector<uint32>, "enchant spells");
    if (enchantSpells.empty())
        return {};

    uint32 const specId = sRandomItemMgr.GetPlayerSpecId(bot);

    SelfEnchantCandidate bestUpgrade;
    uint32 bestUpgradeGain = 0;
    bool bestUpgradeUnenchanted = false;

    SelfEnchantCandidate bestSkillUp;
    bool bestSkillUpUnenchanted = false;
    uint32 bestSkillUpExistingWeight = UINT32_MAX;

    auto isEndgameWeaponEnchantId = [](uint32 eid) -> bool
    {
        if (!eid)
            return false;
        static constexpr uint32 kEndgameEnchantSpells[] = { 20034, 22749, 22750 };
        for (uint32 spId : kEndgameEnchantSpells)
        {
            SpellEntry const* sp = sServerFacade.LookupSpellInfo(spId);
            if (sp && sp->EffectMiscValue[0] == static_cast<int32>(eid))
                return true;
        }
        return false;
    };

    bool const isHealer = PlayerbotAI::IsHeal(bot, false);
    bool const isCaster = !isHealer && ai->IsRanged(bot, false) && bot->HasMana() && bot->getClass() != CLASS_HUNTER;
    bool const isMelee = !isHealer && !isCaster && bot->getClass() != CLASS_HUNTER;

    for (uint32 spellId : enchantSpells)
    {
        SpellEntry const* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo || pSpellInfo->Effect[0] != SPELL_EFFECT_ENCHANT_ITEM)
            continue;

        if (!AI_VALUE2(bool, "can craft spell", spellId))
            continue;

        bool const isEndgameEnchant = IsEndgameRaidCraftSpell(spellId);
        bool matchesEndgameRole = false;
        if (isEndgameEnchant)
        {
            if (spellId == 20034)
                matchesEndgameRole = isMelee;
            else if (spellId == 22749)
                matchesEndgameRole = isCaster;
            else if (spellId == 22750)
                matchesEndgameRole = isHealer;

            if (!matchesEndgameRole)
                continue;
        }

        bool const givesSkillUp = ShouldCraftSpellValue::SpellGivesSkillUp(spellId, bot);
        uint32 const enchantId = pSpellInfo->EffectMiscValue[0];
        uint32 const newWeight = sRandomItemMgr.CalculateEnchantWeight(bot->getClass(), specId, enchantId);
        uint32 const effectiveNewWeight = (isEndgameEnchant && matchesEndgameRole)
            ? std::max<uint32>(newWeight, 100000u)
            : newWeight;

        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            Item* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!item || !item->IsFitToSpellRequirements(pSpellInfo))
                continue;

            uint32 const existingId = item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT);
            if (existingId == enchantId || (isEndgameEnchant && isEndgameWeaponEnchantId(existingId)))
                continue;

            uint32 const curWeight = existingId ? sRandomItemMgr.CalculateEnchantWeight(bot->getClass(), specId, existingId) : 0;

            if (effectiveNewWeight > curWeight)
            {
                uint32 const gain = effectiveNewWeight - curWeight;
                bool const unenchanted = (existingId == 0);
                if (!bestUpgrade.spellId || gain > bestUpgradeGain || (gain == bestUpgradeGain && unenchanted && !bestUpgradeUnenchanted))
                {
                    bestUpgrade = { spellId, item };
                    bestUpgradeGain = gain;
                    bestUpgradeUnenchanted = unenchanted;
                }
            }
            else if (givesSkillUp && effectiveNewWeight >= curWeight)
            {
                bool const unenchanted = (existingId == 0);
                if (!bestSkillUp.spellId ||
                    (unenchanted && !bestSkillUpUnenchanted) ||
                    (unenchanted == bestSkillUpUnenchanted && curWeight < bestSkillUpExistingWeight))
                {
                    bestSkillUp = { spellId, item };
                    bestSkillUpUnenchanted = unenchanted;
                    bestSkillUpExistingWeight = curWeight;
                }
            }
        }
    }

    return bestUpgrade.spellId ? bestUpgrade : bestSkillUp;
}

bool CraftSpellsValue::IsMarketFinishedGood(ItemPrototype const* proto)
{
    if (!proto || proto->Bonding == BIND_WHEN_PICKED_UP)
        return false;

    if (proto->Class == ITEM_CLASS_CONTAINER && proto->SubClass == ITEM_SUBCLASS_CONTAINER)
        return true;

    if (ItemUsageValue::IsArmorKit(proto))
        return true;

    if (proto->Class == ITEM_CLASS_CONSUMABLE && !ItemUsageValue::IsBandage(proto))
        return true;

    if (!sPlayerbotAIConfig.cheatFreeAmmo && proto->Class == ITEM_CLASS_PROJECTILE &&
        !ItemUsageValue::GetAllReagentItemIdsForCraftingItem(proto).empty())
        return true;

    if (proto->Class == ITEM_CLASS_TRADE_GOODS)
    {
        if (proto->SubClass == ITEM_SUBCLASS_EXPLOSIVES || proto->SubClass == ITEM_SUBCLASS_DEVICES)
            return true;

        if (SpellEntry const* sp = proto->Spells[0].SpellId ? sServerFacade.LookupSpellInfo(proto->Spells[0].SpellId) : nullptr)
        {
            for (int i = 0; i < MAX_EFFECT_INDEX; ++i)
            {
                if (sp->Effect[i] == SPELL_EFFECT_ENCHANT_ITEM_TEMPORARY)
                    return true;
            }
        }
    }

    if ((proto->Class == ITEM_CLASS_ARMOR || proto->Class == ITEM_CLASS_WEAPON) && proto->Quality >= ITEM_QUALITY_UNCOMMON)
        return true;

    if (sPlayerbotAIConfig.endgameEconomyAndResistance)
    {
        switch (proto->ItemId)
        {
            case 12360: // Arcanite Bar
            case 14342: // Mooncloth
            case 15407: // Cured Rugged Hide
            case 15409: // Refined Deeprock Salt
                return true;
            default:
                break;
        }
    }

    return false;
}

uint8 CraftSpellsValue::GetCraftMarketTier(uint32 spellId, Player* bot)
{
    SpellEntry const* info = sServerFacade.LookupSpellInfo(spellId);
    if (!info || !info->EffectItemType[0])
        return 4;

    uint32 const outItemId = info->EffectItemType[0];
    switch (outItemId)
    {
        case 6218:  // Runed Copper Rod
        case 6339:  // Runed Silver Rod
        case 11130: // Runed Golden Rod
        case 11145: // Runed Truesilver Rod
        case 16207: // Runed Arcanite Rod
        case 6219:  // Arclight Spanner
            if (bot && !bot->HasItemCount(outItemId, 1))
                return 1;
            break;
        default:
            break;
    }

    ItemPrototype const* proto = ObjectMgr::GetItemPrototype(outItemId);
    if (!proto)
        return 4;

    if (IsEndgameRaidCraftSpell(spellId))
        return 1;

    if (IsMarketFinishedGood(proto))
    {
        uint32 const factionLots = sFactionMarketLedger.GetFactionListingCount(bot, proto->ItemId);
        float const scarcity = sFactionMarketLedger.GetFactionScarcityScore(bot, proto->ItemId);
        bool const isOrganicNeedCraft =
            (!sPlayerbotAIConfig.cheatFreeAmmo && proto->Class == ITEM_CLASS_PROJECTILE) ||
            (!sPlayerbotAIConfig.cheatFreeFoodAndWater && ItemUsageValue::IsHpFoodOrDrink(proto));
        if (isOrganicNeedCraft && factionLots < 3u && scarcity >= 1.3f)
            return 1;
        return (factionLots < 6u || scarcity >= 1.5f) ? 2 : 3;
    }

    if (proto->Class == ITEM_CLASS_TRADE_GOODS || ItemUsageValue::IsBandage(proto))
        return 3;

    return 4;
}

uint32 CraftSpellsValue::GetFreeRegularBagSlots(Player* bot)
{
    if (!bot)
        return 0;

    uint32 freeSlots = 0;
    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
    {
        if (!bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
            ++freeSlots;
    }

    for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        if (Bag const* pBag = static_cast<Bag const*>(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag)))
        {
            ItemPrototype const* pBagProto = pBag->GetProto();
            if (pBagProto && pBagProto->Class == ITEM_CLASS_CONTAINER && pBagProto->SubClass == ITEM_SUBCLASS_CONTAINER)
                freeSlots += pBag->GetFreeSlots();
        }
    }

    return freeSlots;
}

bool CraftSpellsValue::HasBagSpaceForCraft(PlayerbotAI* ai, uint32 spellId, SpellEntry const* pSpellInfo, uint8 bagSpace)
{
    if (!ai || !pSpellInfo)
        return false;

    if (bagSpace <= 80)
        return true;

    if (bagSpace >= 100)
        return false;

    uint32 const outItemId = pSpellInfo->EffectItemType[0];
    if (!outItemId)
        return true;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context)
        return false;

    if (AI_VALUE2(uint32, "stack space for item", outItemId) > 0)
        return true;

    uint32 const freeSlots = GetFreeRegularBagSlots(bot);
    if (freeSlots == 0)
        return false;

    ItemPrototype const* outProto = ObjectMgr::GetItemPrototype(outItemId);
    if (!outProto)
        return false;

    uint32 const craftable = AI_VALUE2(uint32, "has reagents for", spellId);
    if (craftable == 0)
        return false;

    uint32 const outMaxStack = std::max<uint32>(1u, outProto->GetMaxStackSize());
    uint32 batchCount = 1u;
    if (outMaxStack > 1u)
        batchCount = std::min<uint32>(craftable, outMaxStack);
    else if (ShouldCraftSpellValue::SpellGivesSkillUp(spellId, bot))
        batchCount = std::min<uint32>(craftable, std::min<uint32>(5u, freeSlots));

    for (uint8 r = 0; r < MAX_SPELL_REAGENTS; ++r)
    {
        if (pSpellInfo->Reagent[r] <= 0 || !pSpellInfo->ReagentCount[r])
            continue;

        uint32 const rId = static_cast<uint32>(pSpellInfo->Reagent[r]);
        uint32 const reqCnt = pSpellInfo->ReagentCount[r];

        ItemPrototype const* rProto = ObjectMgr::GetItemPrototype(rId);
        uint32 const rMaxStack = rProto ? std::max<uint32>(1u, rProto->GetMaxStackSize()) : 1u;
        uint32 const held = bot->GetItemCount(rId, false);
        if (held == 0)
            continue;

        uint32 const curSlots = (held + rMaxStack - 1u) / rMaxStack;
        uint64 const consumed = static_cast<uint64>(batchCount) * reqCnt;
        uint32 const remaining = (consumed >= held) ? 0u : static_cast<uint32>(held - consumed);
        uint32 const newSlots = (remaining + rMaxStack - 1u) / rMaxStack;
        if (newSlots < curSlots)
            return true;
    }

    return false;
}

uint32 CraftSpellsValue::GetNeededSpellFocus(PlayerbotAI* ai, bool inCapital)
{
    if (!ai)
        return 0;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context || !bot->IsInWorld())
        return 0;

    Map const* map = bot->GetMap();
    if (!map || map->IsDungeon() || map->IsBattleGround() || bot->InBattleGround())
        return 0;

    if (ai->GetGroupMaster() && ai->GetGroupMaster() != bot)
        return 0;

    uint8 const bagSpace = AI_VALUE(uint8, "bag space");
    if (bagSpace >= 98)
        return 0;

    if (ai->HasFreeCraftingCheat() && bagSpace > 60)
        return 0;

    std::vector<uint32> const spellIds = AI_VALUE(std::vector<uint32>, "craft spells");
    if (spellIds.empty())
        return 0;

    bool hasForge = false;
    bool hasAnvil = false;
    bool hasTier1Anvil = false;
    bool hasOrangeAnvil = false;
    bool hasAlchemyLab = false;
    bool hasMoonwell = false;
    std::unordered_map<uint32, uint32> primaryReagentCrafts;
    std::unordered_map<uint32, uint32> reagentToProcess;

    for (uint32 spellId : spellIds)
    {
        SpellEntry const* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            continue;

        bool const isEndgameFocus = sPlayerbotAIConfig.endgameEconomyAndResistance &&
            (pSpellInfo->RequiresSpellFocus == 663 || pSpellInfo->RequiresSpellFocus == 883);
        if (pSpellInfo->RequiresSpellFocus != 1 && pSpellInfo->RequiresSpellFocus != 3 && !isEndgameFocus)
            continue;

        if (!AI_VALUE2(bool, "can craft spell", spellId))
            continue;

        if (!AI_VALUE2(bool, "should craft spell", spellId))
            continue;

        uint32 const craftable = AI_VALUE2(uint32, "has reagents for", spellId);
        if (craftable == 0)
            continue;

        if (bagSpace > 80 && !HasBagSpaceForCraft(ai, spellId, pSpellInfo, bagSpace))
            continue;

        if (pSpellInfo->RequiresSpellFocus == 663)
        {
            hasAlchemyLab = true;
        }
        else if (pSpellInfo->RequiresSpellFocus == 883)
        {
            hasMoonwell = true;
        }
        else if (pSpellInfo->RequiresSpellFocus == 3)
        {
            hasForge = true;
        }
        else
        {
            hasAnvil = true;
            if (GetCraftMarketTier(spellId, bot) == 1u)
                hasTier1Anvil = true;
            if (ShouldCraftSpellValue::GetSpellSkillUpColor(spellId, bot) >= 3u)
                hasOrangeAnvil = true;
        }

        if (!inCapital)
        {
            uint32 const cappedCrafts = std::min<uint32>(craftable, 20u);
            uint32 const primaryReagent = pSpellInfo->Reagent[0] > 0 ? static_cast<uint32>(pSpellInfo->Reagent[0]) : 0u;
            uint32& maxPrimary = primaryReagentCrafts[primaryReagent];
            if (cappedCrafts > maxPrimary)
                maxPrimary = cappedCrafts;

            for (uint8 r = 0; r < MAX_SPELL_REAGENTS; ++r)
            {
                if (pSpellInfo->Reagent[r] <= 0 || !pSpellInfo->ReagentCount[r])
                    continue;

                uint32 const rId = static_cast<uint32>(pSpellInfo->Reagent[r]);
                uint32 const reqCnt = pSpellInfo->ReagentCount[r];

                uint32 const held = bot->GetItemCount(rId, false);
                uint64 const needed = static_cast<uint64>(cappedCrafts) * reqCnt;
                uint32 const used = (needed >= held) ? held : static_cast<uint32>(needed);
                uint32& bestUsed = reagentToProcess[rId];
                if (used > bestUsed)
                    bestUsed = used;
            }
        }
    }

    if (hasAlchemyLab)
    {
        for (ObjectGuid const& guid : AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los"))
        {
            GameObject* go = ai->GetGameObject(guid);
            if (!go || !sServerFacade.isSpawned(go))
                continue;

            GameObjectInfo const* goInfo = go->GetGOInfo();
            if (goInfo && goInfo->type == GAMEOBJECT_TYPE_SPELL_FOCUS && goInfo->spellFocus.focusId == 663)
                return 663u;
        }
    }

    if (hasMoonwell)
        return 883u;

    if (hasTier1Anvil)
        return 1u;

    if (!hasForge && !hasAnvil)
        return hasAlchemyLab ? 663u : 0u;

    if (inCapital)
        return hasForge ? 3u : 1u;

    uint32 totalCrafts = 0;
    for (auto const& kv : primaryReagentCrafts)
        totalCrafts += kv.second;

    uint32 totalReagents = 0;
    for (auto const& kv : reagentToProcess)
        totalReagents += kv.second;

    if (totalCrafts >= 2u || totalReagents >= 6u || (hasOrangeAnvil && totalReagents >= 4u))
        return hasForge ? 3u : 1u;

    return hasAlchemyLab ? 663u : 0u;
}

bool CraftSpellsValue::HasReadySpellForFocus(PlayerbotAI* ai, uint32 focusId)
{
    if (!ai || !focusId)
        return false;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context)
        return false;

    uint8 const bagSpace = AI_VALUE(uint8, "bag space");
    if (bagSpace >= 100)
        return false;

    for (uint32 spellId : AI_VALUE(std::vector<uint32>, "craft spells"))
    {
        SpellEntry const* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo || pSpellInfo->RequiresSpellFocus != focusId)
            continue;

        if (!AI_VALUE2(bool, "can craft spell", spellId) || !AI_VALUE2(bool, "should craft spell", spellId))
            continue;

        if (bagSpace > 80 && !HasBagSpaceForCraft(ai, spellId, pSpellInfo, bagSpace))
            continue;

        return true;
    }

    return false;
}

std::vector<uint32> EnchantSpellsValue::Calculate()
{
    std::vector<uint32> spellIds;

    PlayerSpellMap const& spellMap = bot->GetSpellMap();

    for (auto& spell : spellMap)
    {
        uint32 spellId = spell.first;

        if (spell.second.state == PLAYERSPELL_REMOVED || spell.second.disabled || IsPassiveSpell(spellId))
            continue;

        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            continue;

        if (pSpellInfo->Effect[0] != SPELL_EFFECT_ENCHANT_ITEM || !pSpellInfo->ReagentCount[0])
            continue;

        spellIds.push_back(spellId);
    }

    return spellIds;
}

uint32 HasReagentsForValue::Calculate()
{
    uint32 spellId = stoi(getQualifier());

    bool const campfireCheat = sPlayerbotAIConfig.livingEconomyOverhaul && spellId == 818;
    bool const roguePoisonSpell = PlayerbotAI::IsRoguePoisonSpell(spellId);
    if (ai->HasCheat(BotCheatMask::item) &&
        (campfireCheat ||
         (roguePoisonSpell && sPlayerbotAIConfig.cheatFreePoisons) ||
         (!roguePoisonSpell && (sPlayerbotAIConfig.cheatFreeCrafting ||
          (!PlayerbotAI::IsTradeCraftSpell(spellId) && spellId != 818 &&
           !(sPlayerbotAIConfig.endgameEconomyAndResistance && spellId == 19566))))))
        return true;

    const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);

    if (!pSpellInfo)
        return false;

    uint32 craftCount = 9999;

    for (uint8 i = 0; i < MAX_SPELL_REAGENTS; i++)
    {
        if (pSpellInfo->ReagentCount[i] > 0 && pSpellInfo->Reagent[i])
        {
            const ItemPrototype* reqProto = sObjectMgr.GetItemPrototype(pSpellInfo->Reagent[i]);

            uint32 count = AI_VALUE2(uint32, "item count", ChatHelper::formatItem(reqProto));

            if (count < pSpellInfo->ReagentCount[i])
                return 0;

            if (craftCount > count / pSpellInfo->ReagentCount[i])
                craftCount = count / pSpellInfo->ReagentCount[i];
        }
    }

    return craftCount;
}

bool CanCraftSpellValue::Calculate()
{
    uint32 spellId = stoi(getQualifier());

    const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);

    if (!pSpellInfo)
        return false;

    if (sPlayerbotAIConfig.endgameEconomyAndResistance)
    {
        ItemPrototype const* itemProto = nullptr;
        if (spellId == 19566) // Salt Shaker item-bound craft
        {
            if (bot->GetSkillValue(SKILL_LEATHERWORKING) < 250 || !bot->HasItemCount(15846, 1))
                return false;
            itemProto = sObjectMgr.GetItemPrototype(15846);
            if (!itemProto)
                return false;
        }

        if (!ai->HasCheat(BotCheatMask::cooldown) && !bot->IsSpellReady(spellId, itemProto))
        {
            if (itemProto || pSpellInfo->RecoveryTime > 0 || pSpellInfo->CategoryRecoveryTime > 0 || !bot->HasGCD(pSpellInfo))
                return false;
        }
    }

    if (AI_VALUE2(uint32, "has reagents for", spellId) == 0)
        return false;

    bool const ignoreCampfireTotem = sPlayerbotAIConfig.livingEconomyOverhaul && spellId == 818 && ai->HasCheat(BotCheatMask::item);
    if (!ai->HasFreeCraftingCheat() && !ignoreCampfireTotem)
    {
        for (uint8 i = 0; i < MAX_SPELL_TOTEMS; i++)
        {
            if (pSpellInfo->Totem[i] && !bot->HasItemCount(pSpellInfo->Totem[i], 1))
                return false;
        }
    }

    return true;
}

bool ShouldCraftSpellValue::Calculate()
{
    uint32 spellId = stoi(getQualifier());

    if (spellId == 818) // Basic Campfire
    {
        if (!bot->IsSpellReady(818))
            return false;

        for (ObjectGuid const& guid : AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los"))
        {
            GameObject* go = ai->GetGameObject(guid);
            if (!go || !sServerFacade.isSpawned(go))
                continue;

            GameObjectInfo const* goInfo = go->GetGOInfo();
            if (!goInfo || goInfo->type != GAMEOBJECT_TYPE_SPELL_FOCUS || goInfo->spellFocus.focusId != 4)
                continue;

            const float focusDist = std::max<float>(10.0f, static_cast<float>(goInfo->spellFocus.dist));
            if (go->IsWithinDistInMap(bot, focusDist))
                return false;
        }

        for (uint32 otherSpellId : AI_VALUE(std::vector<uint32>, "craft spells"))
        {
            if (otherSpellId == 818)
                continue;

            const SpellEntry* otherInfo = sServerFacade.LookupSpellInfo(otherSpellId);
            if (!otherInfo || otherInfo->RequiresSpellFocus != 4)
                continue;

            if (AI_VALUE2(bool, "can craft spell", otherSpellId) && AI_VALUE2(bool, "should craft spell", otherSpellId))
                return true;
        }

        return false;
    }

    const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
    if (!pSpellInfo)
        return false;

    if (IsEndgameRaidCraftSpell(spellId) && !ai->HasFreeCraftingCheat())
    {
        uint32 const outItemId = pSpellInfo->EffectItemType[0];
        ItemPrototype const* outProto = outItemId ? ObjectMgr::GetItemPrototype(outItemId) : nullptr;
        uint32 const heldOut = outItemId ? bot->GetItemCount(outItemId, false) : 0u;
        if (heldOut < 20u &&
            (AI_VALUE2(uint32, "has reagents for", spellId) > 0 ||
             (outProto && ItemUsageValue::GetFactionAHListingCount(outProto, bot) < 12u)))
            return true;
    }

    if (sPlayerbotAIConfig.livingEconomyOverhaul && pSpellInfo->EffectItemType[0])
    {
        ItemPrototype const* outProto = ObjectMgr::GetItemPrototype(pSpellInfo->EffectItemType[0]);
        if (outProto && ItemUsageValue::IsBandage(outProto))
        {
            SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(spellId);
            for (SkillLineAbilityMap::const_iterator itr = bounds.first; itr != bounds.second; ++itr)
            {
                if (itr->second && itr->second->skillId == SKILL_FIRST_AID)
                {
                    if (bot->GetItemCount(outProto->ItemId, false) >= 15)
                        return false;
                    break;
                }
            }
        }

        // Do not let Smelt Bronze (Mining 65-115) burn a Blacksmith (< 95) or Engineer (< 105)
        // bot's Copper Bars before Bronze recipes unlock for their crafting profession.
        if (spellId == 2659) // Smelt Bronze
        {
            bool const needsCopperBarsForCraft =
                (ai->HasSkill(SKILL_BLACKSMITHING) && bot->GetSkillValue(SKILL_BLACKSMITHING) < 95) ||
                (ai->HasSkill(SKILL_ENGINEERING) && bot->GetSkillValue(SKILL_ENGINEERING) < 105);
            if (needsCopperBarsForCraft && bot->GetItemCount(2840, false) <= 12u)
                return false;
        }

        // Prevent the multi-reagent "greedy craft" trap:
        // - Tier 3 intermediates (e.g., Handful of Copper Bolts, Copper Tube) must not burn
        //   reagents needed for a missing Tier-1 crafted tool (Arclight Spanner, Runed Rods).
        // - Tier 4 white filler must not burn non-vendor intermediates when the bot knows a
        //   Tier-1/Tier-2 craft needing more of that reagent, unless the Tier-4 craft has a
        //   strictly higher skill-up color (e.g., Orange Reinforced Linen Cape vs Yellow/Green
        //   Brown Linen Robe or Yellow Linen Bag).
        uint8 const myTier = CraftSpellsValue::GetCraftMarketTier(spellId, bot);
        if (!ai->HasFreeCraftingCheat() &&
            (myTier == 3u || myTier == 4u) &&
            AI_VALUE(uint8, "bag space") <= 85)
        {
            uint8 const myColor = GetSpellSkillUpColor(spellId, bot);
            uint8 const maxOtherTier = (myTier == 3u) ? 1u : 2u;
            std::vector<uint32> const allCraftSpells = AI_VALUE(std::vector<uint32>, "craft spells");
            for (uint8 r = 0; r < MAX_SPELL_REAGENTS; ++r)
            {
                uint32 const rId = pSpellInfo->Reagent[r];
                if (!rId || !pSpellInfo->ReagentCount[r])
                    continue;

                ItemPrototype const* rProto = ObjectMgr::GetItemPrototype(rId);
                if (!rProto || ItemUsageValue::IsItemSoldByAnyVendor(rProto))
                    continue;

                uint32 const heldCount = bot->GetItemCount(rId, false);
                uint32 const saveCap = std::max<uint32>(12u, rProto->GetMaxStackSize());
                for (uint32 otherId : allCraftSpells)
                {
                    if (otherId == spellId)
                        continue;

                    uint8 const otherTier = CraftSpellsValue::GetCraftMarketTier(otherId, bot);
                    if (otherTier > maxOtherTier)
                        continue;

                    SpellEntry const* otherInfo = sServerFacade.LookupSpellInfo(otherId);
                    if (!otherInfo)
                        continue;

                    if (otherTier == 2u)
                    {
                        uint8 const otherColor = GetSpellSkillUpColor(otherId, bot);
                        if (myColor > otherColor)
                            continue;

                        if (otherColor == 0u)
                        {
                            ItemPrototype const* otherOut = otherInfo->EffectItemType[0]
                                ? ObjectMgr::GetItemPrototype(otherInfo->EffectItemType[0])
                                : nullptr;
                            if (!otherOut ||
                                (otherOut->Class != ITEM_CLASS_CONTAINER &&
                                 !ItemUsageValue::IsArmorKit(otherOut) &&
                                 otherOut->Quality < ITEM_QUALITY_UNCOMMON))
                                continue;
                        }
                    }

                    for (uint8 orIdx = 0; orIdx < MAX_SPELL_REAGENTS; ++orIdx)
                    {
                        uint32 const reqCnt = otherInfo->ReagentCount[orIdx];
                        if (otherInfo->Reagent[orIdx] != rId || reqCnt <= heldCount || reqCnt > saveCap)
                            continue;

                        bool otherReady = true;
                        if (sPlayerbotAIConfig.endgameEconomyAndResistance && !ai->HasCheat(BotCheatMask::cooldown))
                        {
                            ItemPrototype const* otherItemProto = (otherId == 19566) ? sObjectMgr.GetItemPrototype(15846) : nullptr;
                            if ((otherItemProto || otherInfo->RecoveryTime > 0 || otherInfo->CategoryRecoveryTime > 0) &&
                                !bot->IsSpellReady(otherId, otherItemProto))
                                otherReady = false;
                        }

                        for (uint8 t = 0; t < MAX_SPELL_TOTEMS; ++t)
                        {
                            if (otherInfo->Totem[t] && !bot->HasItemCount(otherInfo->Totem[t], 1))
                            {
                                otherReady = false;
                                break;
                            }
                        }

                        if (otherReady)
                        {
                            for (uint8 k = 0; k < MAX_SPELL_REAGENTS; ++k)
                            {
                                if (k == orIdx || otherInfo->Reagent[k] <= 0 || !otherInfo->ReagentCount[k])
                                    continue;

                                uint32 const otherReagId = static_cast<uint32>(otherInfo->Reagent[k]);
                                ItemPrototype const* otherReagProto = ObjectMgr::GetItemPrototype(otherReagId);
                                if (!otherReagProto || !ItemUsageValue::IsItemSoldByAnyVendor(otherReagProto))
                                {
                                    if (bot->GetItemCount(otherReagId, false) < otherInfo->ReagentCount[k])
                                    {
                                        otherReady = false;
                                        break;
                                    }
                                }
                            }
                        }

                        if (otherReady)
                            return false;
                    }
                }
            }
        }
    }

    if (SpellGivesSkillUp(spellId, bot))
        return true;


    for (uint8 i = 0; i < MAX_EFFECT_INDEX; i++)
    {
        if (pSpellInfo->EffectItemType[i])
        {
            ItemUsage usage = AI_VALUE2_LAZY(ItemUsage, "item usage", std::to_string(pSpellInfo->EffectItemType[i]));

            bool needItem = false;

            switch (usage)
            {
                case ItemUsage::ITEM_USAGE_EQUIP:
                case ItemUsage::ITEM_USAGE_BAD_EQUIP:
                case ItemUsage::ITEM_USAGE_QUEST:
                case ItemUsage::ITEM_USAGE_USE:
                case ItemUsage::ITEM_USAGE_FORCE_NEED:
                {
                    needItem = true;
                    break;
                }
                case ItemUsage::ITEM_USAGE_SKILL:
                case ItemUsage::ITEM_USAGE_DISENCHANT:
                {
                    needItem = !ai->HasFreeCraftingCheat();
                    break;
                }
                case ItemUsage::ITEM_USAGE_AH:
                case ItemUsage::ITEM_USAGE_BROKEN_AH:
                {
                    if (ai->HasFreeCraftingCheat())
                    {
                        needItem = false;
                        break;
                    }

                    if (sPlayerbotAIConfig.livingEconomyOverhaul)
                    {
                        ItemPrototype const* outProto = ObjectMgr::GetItemPrototype(pSpellInfo->EffectItemType[i]);
                        if (!outProto || !CraftSpellsValue::IsMarketFinishedGood(outProto))
                        {
                            needItem = false;
                            break;
                        }

                        ItemMarketStats outStats;
                        bool const hasOutStats = sFactionMarketLedger.GetItemStats(bot, outProto->ItemId, outStats);
                        uint32 const factionLots = hasOutStats ? outStats.activeListingCount : 0u;
                        bool const isCraftedAmmo = (!sPlayerbotAIConfig.cheatFreeAmmo && outProto->Class == ITEM_CLASS_PROJECTILE);
                        uint32 const maxLots = isCraftedAmmo
                            ? 12u
                            : ((hasOutStats && outStats.scarcityScore >= 1.5f) ? 10u : 6u);
                        if (factionLots >= maxLots)
                        {
                            needItem = false;
                            break;
                        }

                        int32 const bp = pSpellInfo->EffectBasePoints[i];
                        uint32 const outCount = (bp >= 0 && bp < 500) ? uint32(bp + 1) : 1u;
                        uint32 const liveOutUnit = sFactionMarketLedger.GetFactionClearingOrMarketPrice(bot, outProto->ItemId);
                        uint32 const marketUnit = std::max<uint32>(liveOutUnit, ItemUsageValue::GetBotSellPrice(outProto, bot));
                        uint64 const outputVal = uint64(marketUnit) * outCount;

                        uint64 reagentVal = 0;
                        for (uint8 r = 0; r < MAX_SPELL_REAGENTS; ++r)
                        {
                            if (!pSpellInfo->Reagent[r] || !pSpellInfo->ReagentCount[r])
                                continue;
                            if (ItemPrototype const* rProto = sObjectMgr.GetItemPrototype(pSpellInfo->Reagent[r]))
                            {
                                uint32 rUnit = 0;
                                if (ItemUsageValue::IsItemSoldByAnyVendor(rProto) &&
                                    !ItemUsageValue::IsItemSoldByAnyVendorButHasLimitedMaxCount(rProto) &&
                                    rProto->BuyPrice > 0)
                                {
                                    rUnit = rProto->BuyPrice;
                                }
                                else
                                {
                                    rUnit = sFactionMarketLedger.GetFactionClearingOrMarketPrice(bot, rProto->ItemId);
                                    if (rUnit == 0)
                                        rUnit = ItemUsageValue::GetItemBaseValue(rProto);
                                }
                                reagentVal += uint64(rUnit) * pSpellInfo->ReagentCount[r];
                            }
                        }

                        needItem = (outputVal > reagentVal) ||
                            (hasOutStats && outStats.scarcityScore >= 1.8f && outputVal * 100ull >= reagentVal * 90ull);
                    }
                    else
                    {
                        needItem = true;
                    }
                    break;
                }
                case ItemUsage::ITEM_USAGE_AMMO:
                {
                    needItem = !sPlayerbotAIConfig.cheatFreeAmmo || !ai->HasCheat(BotCheatMask::item);
                    break;
                }
                case ItemUsage::ITEM_USAGE_VENDOR:
                case ItemUsage::ITEM_USAGE_FORCE_GREED:
                {
                    needItem = !ai->HasCheat(BotCheatMask::item);
                    break;
                }
                case ItemUsage::ITEM_USAGE_NONE:
                case ItemUsage::ITEM_USAGE_KEEP:
                case ItemUsage::ITEM_USAGE_BROKEN_EQUIP:
                case ItemUsage::ITEM_USAGE_GUILD_TASK:
                {
                    needItem = false;
                    break;
                }
                default:
                {
                    needItem = false;
                    break;
                }
            }

            if (needItem)
                return true;
        }
    }

    return false;
}

inline int SkillGainChance(uint32 SkillValue, uint32 GrayLevel, uint32 GreenLevel, uint32 YellowLevel)
{
    if (SkillValue >= GrayLevel)
        return sWorld.getConfig(CONFIG_UINT32_SKILL_CHANCE_GREY) * 10;
    else if (SkillValue >= GreenLevel)
        return sWorld.getConfig(CONFIG_UINT32_SKILL_CHANCE_GREEN) * 10;
    else if (SkillValue >= YellowLevel)
        return sWorld.getConfig(CONFIG_UINT32_SKILL_CHANCE_YELLOW) * 10;

    return sWorld.getConfig(CONFIG_UINT32_SKILL_CHANCE_ORANGE) * 10;
}

uint8 ShouldCraftSpellValue::GetSpellSkillUpColor(uint32 spellId, Player* bot)
{
    if (!bot)
        return 0u;

    uint8 bestColor = 0u;
    SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(spellId);
    for (SkillLineAbilityMap::const_iterator _spell_idx = bounds.first; _spell_idx != bounds.second; ++_spell_idx)
    {
        SkillLineAbilityEntry const* skill = _spell_idx->second;
        if (!skill || !skill->skillId)
            continue;

        uint32 const skillValue = bot->GetSkillValuePure(skill->skillId);
        uint32 const maxSkillValue = bot->GetSkillMaxPure(skill->skillId);
        if (maxSkillValue <= skillValue)
            continue;

        uint32 const grayLevel = skill->max_value;
        uint32 const yellowLevel = skill->min_value;
        uint32 const greenLevel = (grayLevel + yellowLevel) / 2;

        if (SkillGainChance(skillValue, grayLevel, greenLevel, yellowLevel) <= 0)
            continue;

        uint8 color = 0u;
        if (skillValue < yellowLevel)
            color = 3u; // Orange
        else if (skillValue < greenLevel)
            color = 2u; // Yellow
        else if (skillValue < grayLevel)
            color = 1u; // Green

        if (color > bestColor)
            bestColor = color;
    }

    return bestColor;
}

bool ShouldCraftSpellValue::SpellGivesSkillUp(uint32 spellId, Player* bot)
{
    return GetSpellSkillUpColor(spellId, bot) > 0u;
}