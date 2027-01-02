
#include "playerbot/playerbot.h"
#include "ItemUsageValue.h"
#include "CraftValues.h"
#include "MountValues.h"
#include "BudgetValues.h"
#include "GuildValues.h"

#include "playerbot/FactionMarketLedger.h"
#include "playerbot/RandomItemMgr.h"
#include "playerbot/ServerFacade.h"
#include "Entities/Pet.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"
#include <algorithm>

using namespace ai;

std::unordered_map<uint32, std::unordered_set<uint32>> ItemUsageValue::m_reagentItemIdsForCraftingSkills;
std::unordered_set<uint32> ItemUsageValue::m_allReagentItemIdsForCraftingSkills;
std::vector<uint32> ItemUsageValue::m_allReagentItemIdsForCraftingSkillsVector;

std::unordered_map<uint32, std::vector<std::pair<uint32, uint32>>> ItemUsageValue::m_craftingReagentItemIdsForCraftableItem;

std::unordered_set<uint32> ItemUsageValue::m_allItemIdsSoldByAnyVendors;
std::unordered_set<uint32> ItemUsageValue::m_itemIdsSoldByAnyVendorsWithLimitedMaxCount;

static bool IsVanillaCloth(uint32 itemId)
{
    switch (itemId)
    {
        case 2589:  // Linen Cloth
        case 2592:  // Wool Cloth
        case 4306:  // Silk Cloth
        case 4338:  // Mageweave Cloth
        case 14047: // Runecloth
        case 14256: // Felcloth
            return true;
        default:
            return false;
    }
}

static bool IsLeatherOrHide(uint32 itemId)
{
    switch (itemId)
    {
        case 2934: // Ruined Leather Scraps
        case 2318: // Light Leather
        case 2319: // Medium Leather
        case 4234: // Heavy Leather
        case 4304: // Thick Leather
        case 8170: // Rugged Leather
        case 783:  // Light Hide
        case 4232: // Medium Hide
        case 4235: // Heavy Hide
        case 8169: // Thick Hide
        case 8171: // Rugged Hide
        case 15417: // Devilsaur Leather
            return true;
        default:
            return false;
    }
}

static bool IsEnchantingMaterial(uint32 itemId)
{
    switch (itemId)
    {
        // Dusts
        case 10940: // Strange Dust
        case 11083: // Soul Dust
        case 11137: // Vision Dust
        case 11176: // Dream Dust
        case 16204: // Illusion Dust
        // Essences
        case 10938: // Lesser Magic Essence
        case 10939: // Greater Magic Essence
        case 10998: // Lesser Astral Essence
        case 11082: // Greater Astral Essence
        case 11134: // Lesser Mystic Essence
        case 11135: // Greater Mystic Essence
        case 11174: // Lesser Nether Essence
        case 11175: // Greater Nether Essence
        case 16202: // Lesser Eternal Essence
        case 16203: // Greater Eternal Essence
        // Shards
        case 10978: // Small Glimmering Shard
        case 11084: // Large Glimmering Shard
        case 11138: // Small Glowing Shard
        case 11139: // Large Glowing Shard
        case 11177: // Small Radiant Shard
        case 11178: // Large Radiant Shard
        case 14343: // Small Brilliant Shard
        case 14344: // Large Brilliant Shard
        // Crystals
        case 20725: // Nexus Crystal
            return true;
        default:
            return false;
    }
}

static bool IsSmeltedBarOrMiningStone(uint32 itemId)
{
    switch (itemId)
    {
        // Mining Stones
        case 2835:  // Rough Stone
        case 2836:  // Coarse Stone
        case 2838:  // Heavy Stone
        case 7912:  // Solid Stone
        case 12365: // Dense Stone
        // Smelted Bars (intentionally excluding rare endgame Arcanite 12360 / Elementium 17771)
        case 2840:  // Copper Bar
        case 3576:  // Tin Bar
        case 2841:  // Bronze Bar
        case 2842:  // Silver Bar
        case 3575:  // Iron Bar
        case 3577:  // Gold Bar
        case 3859:  // Steel Bar
        case 3860:  // Mithril Bar
        case 6037:  // Truesilver Bar
        case 11371: // Dark Iron Bar
        case 12359: // Thorium Bar
        case 12655: // Enchanted Thorium Bar
            return true;
        default:
            return false;
    }
}

static bool IsClothBolt(uint32 itemId)
{
    switch (itemId)
    {
        case 2996:  // Bolt of Linen Cloth
        case 2997:  // Bolt of Woolen Cloth
        case 4305:  // Bolt of Silk Cloth
        case 4339:  // Bolt of Mageweave
        case 14048: // Bolt of Runecloth
            return true;
        default:
            return false;
    }
}

static bool IsHealerClass(uint8 cls)
{
    return cls == CLASS_PRIEST || cls == CLASS_PALADIN || cls == CLASS_DRUID || cls == CLASS_SHAMAN;
}

static bool IsEndgameAlchemyOrEnchantRecipe(uint32 itemId)
{
    switch (itemId)
    {
        case 13494: // Recipe: Greater Fire Protection Potion
        case 13495: // Recipe: Greater Frost Protection Potion
        case 13496: // Recipe: Greater Nature Protection Potion
        case 13497: // Recipe: Greater Arcane Protection Potion
        case 13499: // Recipe: Greater Shadow Protection Potion
        case 13501: // Recipe: Major Mana Potion
        case 13518: // Recipe: Flask of Petrification
        case 13519: // Recipe: Flask of the Titans
        case 13520: // Recipe: Flask of Distilled Wisdom
        case 13521: // Recipe: Flask of Supreme Power
        case 13522: // Recipe: Flask of Chromatic Resistance
        case 16252: // Formula: Enchant Weapon - Crusader
        case 18259: // Formula: Enchant Weapon - Spell Power
        case 18260: // Formula: Enchant Weapon - Healing Power
            return true;
        default:
            return false; // Explicitly excludes 13498 (Pattern: Handcrafted Mastersmith Leggings)
    }
}

static bool IsEndgameFireRaidBot(Player const* bot)
{
    if (!bot || bot->GetLevel() < 55 || bot->GetLevel() > 60)
        return false;

    uint32 const mapId = bot->GetMapId();
    if (mapId == 249 || mapId == 409)
        return true;

    if (bot->GetGroup() && bot->GetGroup()->IsRaidGroup())
        return true;

    if (sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
        return true;

    if (sPlayerbotAIConfig.randomBotRaidNearby || (bot->GetLevel() >= 60 && !bot->InBattleGround()))
        return true;

    return false;
}

static bool IsEndgameProtectionPotionBot(Player const* bot)
{
    if (!bot || bot->GetLevel() < 55 || bot->GetLevel() > 60)
        return false;

    uint32 const mapId = bot->GetMapId();
    if (mapId == 249 || mapId == 309 || mapId == 409 || mapId == 469 || mapId == 509 || mapId == 531 || mapId == 533)
        return true;

    if (bot->GetGroup() && bot->GetGroup()->IsRaidGroup())
        return true;

    if (sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
        return true;

    if (sPlayerbotAIConfig.randomBotRaidNearby || (bot->GetLevel() >= 60 && !bot->InBattleGround()))
        return true;

    return false;
}

static bool IsEndgameHighValueTradeGood(uint32 itemId)
{
    switch (itemId)
    {
        case 13506: // Flask of Petrification
        case 13510: // Flask of the Titans
        case 13511: // Flask of Distilled Wisdom
        case 13512: // Flask of Supreme Power
        case 13513: // Flask of Chromatic Resistance
        case 14342: // Mooncloth
        case 15417: // Devilsaur Leather
        case 15407: // Cured Rugged Hide
        case 15409: // Refined Deeprock Salt
        case 12360: // Arcanite Bar
        case 12811: // Righteous Orb
        case 13468: // Black Lotus
        case 7076:  // Essence of Earth
        case 7078:  // Essence of Fire
        case 7080:  // Essence of Water
        case 7082:  // Essence of Air
        case 12803: // Living Essence
        case 12808: // Essence of Undeath
            return true;
        default:
            return false;
    }
}

static uint32 GetEndgameTradeGoodMinBaseValue(uint32 itemId)
{
    switch (itemId)
    {
        case 13510: // Flask of the Titans
        case 13511: // Flask of Distilled Wisdom
        case 13512: // Flask of Supreme Power
        case 13513: // Flask of Chromatic Resistance
            return 600000u; // 60g
        case 13506: // Flask of Petrification
            return 350000u; // 35g
        case 13468: // Black Lotus
            return 250000u; // 25g
        case 12360: // Arcanite Bar
            return 180000u; // 18g
        case 12811: // Righteous Orb
            return 150000u; // 15g
        case 14342: // Mooncloth
        case 15407: // Cured Rugged Hide
            return 140000u; // 14g
        case 15409: // Refined Deeprock Salt
            return 100000u; // 10g
        case 15417: // Devilsaur Leather
        case 7078:  // Essence of Fire
        case 7080:  // Essence of Water
        case 7082:  // Essence of Air
            return 45000u;  // 4g 50s
        case 7076:  // Essence of Earth
        case 12803: // Living Essence
        case 12808: // Essence of Undeath
            return 25000u;  // 2g 50s
        default:
            return 0u;
    }
}

static bool IsRaidResistanceEligibleInvType(uint32 invType)
{
    switch (invType)
    {
        case INVTYPE_HEAD:
        case INVTYPE_NECK:
        case INVTYPE_SHOULDERS:
        case INVTYPE_CLOAK:
        case INVTYPE_CHEST:
        case INVTYPE_ROBE:
        case INVTYPE_WRISTS:
        case INVTYPE_HANDS:
        case INVTYPE_WAIST:
        case INVTYPE_LEGS:
        case INVTYPE_FEET:
        case INVTYPE_FINGER:
        case INVTYPE_TRINKET:
            return true;
        default:
            return false;
    }
}

static uint32 GetRaidResistanceMinThreshold(uint32 invType)
{
    switch (invType)
    {
        case INVTYPE_HEAD:
        case INVTYPE_SHOULDERS:
        case INVTYPE_CHEST:
        case INVTYPE_ROBE:
        case INVTYPE_LEGS:
            return 10u;
        default:
            return 8u;
    }
}

static uint32 GetRaidResistanceEquipBonus(uint32 resVal)
{
    return (resVal >= 5u) ? (resVal * 25u) : 0u;
}

static bool IsFirstAidSpell(uint32 spellId)
{
    SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(spellId);
    for (SkillLineAbilityMap::const_iterator itr = bounds.first; itr != bounds.second; ++itr)
    {
        if (itr->second && itr->second->skillId == SKILL_FIRST_AID)
            return true;
    }
    return false;
}

static bool IsCookingSpell(uint32 spellId)
{
    SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(spellId);
    for (SkillLineAbilityMap::const_iterator itr = bounds.first; itr != bounds.second; ++itr)
    {
        if (itr->second && itr->second->skillId == SKILL_COOKING)
            return true;
    }
    return false;
}

bool ItemUsageValue::IsZeroStatNoveltyHoldable(ItemPrototype const* proto, int32 randomPropertyId)
{
    if (!proto || proto->InventoryType != INVTYPE_HOLDABLE)
        return false;

    if (proto->Armor > 0 || proto->Block > 0 || proto->RandomProperty != 0 || randomPropertyId != 0 || proto->ItemSet != 0)
        return false;

    for (uint8 i = 0; i < MAX_ITEM_PROTO_STATS; ++i)
    {
        if (proto->ItemStat[i].ItemStatValue != 0)
            return false;
    }

    for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
    {
        if (proto->Spells[i].SpellId != 0)
            return false;
    }

    return true;
}

bool ItemUsageValue::IsRealCombatMainhand(ItemPrototype const* proto)
{
    return proto &&
        proto->Class == ITEM_CLASS_WEAPON &&
        proto->SubClass != ITEM_SUBCLASS_WEAPON_FISHING_POLE &&
        proto->SubClass != ITEM_SUBCLASS_WEAPON_MISC &&
        (proto->InventoryType == INVTYPE_WEAPON ||
         proto->InventoryType == INVTYPE_WEAPONMAINHAND ||
         proto->InventoryType == INVTYPE_2HWEAPON);
}

static bool IsReserveTankClass(Player const* bot)
{
    return bot && (bot->getClass() == CLASS_WARRIOR || bot->getClass() == CLASS_PALADIN);
}

bool ItemUsageValue::HasRealPlayerInGroup(Player* bot)
{
    if (!bot)
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->getSource();
        if (member && member != bot && member->IsInWorld() && !member->GetPlayerbotAI())
            return true;
    }

    return false;
}

static bool IsInventoryItemBroken(Item const* item)
{
    return item &&
        item->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0 &&
        item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0;
}

static uint32 ScoreReserveTankShieldProto(ItemPrototype const* proto, int32 randomPropertyId)
{
    if (!proto)
        return 0u;

    uint32 score = proto->Armor + proto->Block * 20u + proto->Quality * 40u + proto->ItemLevel * 10u;
    for (uint8 i = 0; i < MAX_ITEM_PROTO_STATS; ++i)
    {
        int32 const val = proto->ItemStat[i].ItemStatValue;
        if (val <= 0)
            continue;
        switch (proto->ItemStat[i].ItemStatType)
        {
            case ITEM_MOD_STAMINA:
                score += static_cast<uint32>(val) * 12u;
                break;
            case ITEM_MOD_STRENGTH:
            case ITEM_MOD_AGILITY:
                score += static_cast<uint32>(val) * 6u;
                break;
            case ITEM_MOD_INTELLECT:
                score += static_cast<uint32>(val) * 4u;
                break;
            default:
                break;
        }
    }
    if (randomPropertyId != 0)
        score += 40u;
    return score;
}

static uint32 ScoreReserveTankOneHandProto(ItemPrototype const* proto, int32 randomPropertyId)
{
    if (!proto)
        return 0u;

    float dps = 0.0f;
    if (proto->Delay > 0)
    {
        for (int i = 0; i < MAX_ITEM_PROTO_DAMAGES; ++i)
        {
            if (proto->Damage[i].DamageMax == 0)
                break;
            dps += (proto->Damage[i].DamageMin + proto->Damage[i].DamageMax) / (proto->Delay / 1000.0f) / 2.0f;
        }
    }
    uint32 score = static_cast<uint32>(dps * 10.0f) + proto->Quality * 30u + proto->ItemLevel * 5u;
    if (randomPropertyId != 0)
        score += 25u;
    return score;
}

bool ItemUsageValue::IsUsableTankShieldProto(Player* bot, ItemPrototype const* proto)
{
    return IsReserveTankClass(bot) && proto &&
        proto->Class == ITEM_CLASS_ARMOR &&
        proto->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD &&
        proto->Quality >= ITEM_QUALITY_NORMAL &&
        proto->Armor > 0 &&
        bot->CanUseItem(proto) == EQUIP_ERR_OK;
}

bool ItemUsageValue::IsUsableTankOneHandProto(Player* bot, ItemPrototype const* proto)
{
    if (!IsReserveTankClass(bot) || !proto ||
        proto->Class != ITEM_CLASS_WEAPON ||
        proto->SubClass == ITEM_SUBCLASS_WEAPON_FISHING_POLE ||
        proto->SubClass == ITEM_SUBCLASS_WEAPON_MISC ||
        proto->Quality < ITEM_QUALITY_NORMAL ||
        (proto->InventoryType != INVTYPE_WEAPON && proto->InventoryType != INVTYPE_WEAPONMAINHAND))
        return false;

    if (bot->getClass() == CLASS_PALADIN)
    {
        if (proto->SubClass != ITEM_SUBCLASS_WEAPON_SWORD &&
            proto->SubClass != ITEM_SUBCLASS_WEAPON_AXE &&
            proto->SubClass != ITEM_SUBCLASS_WEAPON_MACE)
            return false;
    }
    else
    {
        if (proto->SubClass != ITEM_SUBCLASS_WEAPON_SWORD &&
            proto->SubClass != ITEM_SUBCLASS_WEAPON_AXE &&
            proto->SubClass != ITEM_SUBCLASS_WEAPON_MACE &&
            proto->SubClass != ITEM_SUBCLASS_WEAPON_DAGGER &&
            proto->SubClass != ITEM_SUBCLASS_WEAPON_FIST)
            return false;
    }

    return bot->CanUseItem(proto) == EQUIP_ERR_OK;
}

Item* ItemUsageValue::FindBestReserveTankShield(Player* bot, bool includeEquipped, bool ignoreBroken)
{
    if (!IsReserveTankClass(bot))
        return nullptr;

    Item* best = nullptr;
    bool bestBroken = true;
    uint32 bestScore = 0u;
    uint32 bestIlvl = 0u;
    uint32 bestQual = 0u;

    auto consider = [&](Item* item)
    {
        if (!item)
            return;
        ItemPrototype const* proto = item->GetProto();
        if (!IsUsableTankShieldProto(bot, proto))
            return;
        bool const broken = IsInventoryItemBroken(item);
        if (ignoreBroken && broken)
            return;
        uint32 const score = ScoreReserveTankShieldProto(proto, item->GetItemRandomPropertyId());
        if (!best ||
            (bestBroken && !broken) ||
            (bestBroken == broken &&
             (score > bestScore ||
              (score == bestScore && proto->ItemLevel > bestIlvl) ||
              (score == bestScore && proto->ItemLevel == bestIlvl && proto->Quality > bestQual))))
        {
            best = item;
            bestBroken = broken;
            bestScore = score;
            bestIlvl = proto->ItemLevel;
            bestQual = proto->Quality;
        }
    };

    if (includeEquipped)
        consider(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND));

    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        consider(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));

    for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
        if (!bagItem || !bagItem->IsBag())
            continue;
        Bag* pBag = static_cast<Bag*>(bagItem);
        for (uint8 slot = 0; slot < pBag->GetBagSize(); ++slot)
            consider(pBag->GetItemByPos(slot));
    }

    return best;
}

Item* ItemUsageValue::FindBestReserveTankOneHand(Player* bot, bool includeEquipped, bool ignoreBroken)
{
    if (!IsReserveTankClass(bot))
        return nullptr;

    Item* best = nullptr;
    bool bestBroken = true;
    uint32 bestScore = 0u;
    uint32 bestIlvl = 0u;
    uint32 bestQual = 0u;

    auto consider = [&](Item* item)
    {
        if (!item)
            return;
        ItemPrototype const* proto = item->GetProto();
        if (!IsUsableTankOneHandProto(bot, proto))
            return;
        bool const broken = IsInventoryItemBroken(item);
        if (ignoreBroken && broken)
            return;
        uint32 const score = ScoreReserveTankOneHandProto(proto, item->GetItemRandomPropertyId());
        if (!best ||
            (bestBroken && !broken) ||
            (bestBroken == broken &&
             (score > bestScore ||
              (score == bestScore && proto->ItemLevel > bestIlvl) ||
              (score == bestScore && proto->ItemLevel == bestIlvl && proto->Quality > bestQual))))
        {
            best = item;
            bestBroken = broken;
            bestScore = score;
            bestIlvl = proto->ItemLevel;
            bestQual = proto->Quality;
        }
    };

    if (includeEquipped)
        consider(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND));

    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        consider(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));

    for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
        if (!bagItem || !bagItem->IsBag())
            continue;
        Bag* pBag = static_cast<Bag*>(bagItem);
        for (uint8 slot = 0; slot < pBag->GetBagSize(); ++slot)
            consider(pBag->GetItemByPos(slot));
    }

    return best;
}

bool ItemUsageValue::NeedsReserveTankShield(Player* bot, ItemPrototype const* candidateProto)
{
    if (!IsReserveTankClass(bot) || bot->GetLevel() < 10 || !bot->HasSkill(SKILL_SHIELD))
        return false;

    Item* bestOwned = FindBestReserveTankShield(bot, true, false);
    bool const missingShield = (bestOwned == nullptr);
    bool const outdatedShield = bestOwned && (bestOwned->GetProto()->ItemLevel + 16u < bot->GetLevel());
    if (!missingShield && !outdatedShield)
        return false;

    if (!candidateProto)
        return true;

    if (!IsUsableTankShieldProto(bot, candidateProto))
        return false;

    // Require a level-appropriate shield so higher-level bots do not buy lowbie Elwynn/Durotar bucklers.
    if (candidateProto->ItemLevel + 12u < bot->GetLevel())
        return false;

    if (bestOwned)
    {
        ItemPrototype const* ownedProto = bestOwned->GetProto();
        if (candidateProto->ItemLevel < ownedProto->ItemLevel + 6u)
            return false;
        if (ScoreReserveTankShieldProto(candidateProto, 0) <= ScoreReserveTankShieldProto(ownedProto, bestOwned->GetItemRandomPropertyId()))
            return false;
    }

    return true;
}

bool ItemUsageValue::IsReserveTankShieldToKeep(ItemQualifier& itemQualifier, Player* bot)
{
    if (!IsReserveTankClass(bot))
        return false;

    ItemPrototype const* proto = itemQualifier.GetProto();
    if (!proto || proto->Class != ITEM_CLASS_ARMOR || proto->SubClass != ITEM_SUBCLASS_ARMOR_SHIELD)
        return false;

    // Only mark shields already in inventory as KEEP so loot/rolls on unowned drops still work normally.
    if (!CurrentItem(proto, bot))
        return false;

    // Already wearing a usable, non-broken shield in offhand -> no need to reserve a second one in bags.
    Item* equippedOh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
    if (equippedOh && IsUsableTankShieldProto(bot, equippedOh->GetProto()) && !IsInventoryItemBroken(equippedOh))
        return false;

    Item* bestBagShield = FindBestReserveTankShield(bot, false, false);
    return bestBagShield &&
        bestBagShield->GetProto()->ItemId == proto->ItemId &&
        bestBagShield->GetItemRandomPropertyId() == itemQualifier.GetRandomPropertyId();
}

bool ItemUsageValue::IsReserveTankOneHandToKeep(ItemQualifier& itemQualifier, Player* bot)
{
    if (!IsReserveTankClass(bot))
        return false;

    ItemPrototype const* proto = itemQualifier.GetProto();
    if (!proto || proto->Class != ITEM_CLASS_WEAPON ||
        (proto->InventoryType != INVTYPE_WEAPON && proto->InventoryType != INVTYPE_WEAPONMAINHAND))
        return false;

    // Only keep a backup 1H in bags when currently wielding a 2H weapon so the bot has a 1H+shield swap set.
    Item* equippedMh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
    if (!equippedMh || equippedMh->GetProto()->InventoryType != INVTYPE_2HWEAPON)
        return false;

    if (!CurrentItem(proto, bot))
        return false;

    Item* bestBagOneHand = FindBestReserveTankOneHand(bot, false, false);
    return bestBagOneHand &&
        bestBagOneHand->GetProto()->ItemId == proto->ItemId &&
        bestBagOneHand->GetItemRandomPropertyId() == itemQualifier.GetRandomPropertyId();
}

static bool IsUnlimitedVendorItem(ItemPrototype const* proto)
{
    return proto &&
        ItemUsageValue::IsItemSoldByAnyVendor(proto) &&
        !ItemUsageValue::IsItemSoldByAnyVendorButHasLimitedMaxCount(proto);
}

bool ItemUsageValue::IsPureMiner(PlayerbotAI* ai)
{
    if (!ai)
        return false;

    return ai->HasSkill(SKILL_MINING) &&
        !ai->HasSkill(SKILL_BLACKSMITHING) &&
        !ai->HasSkill(SKILL_ENGINEERING)
        ;
}

bool ItemUsageValue::IsMiningSmeltSpell(uint32 spellId)
{
    SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(spellId);
    for (SkillLineAbilityMap::const_iterator itr = bounds.first; itr != bounds.second; ++itr)
    {
        if (itr->second && itr->second->skillId == SKILL_MINING)
            return true;
    }
    return false;
}

ItemQualifier::ItemQualifier(std::string qualifier, bool linkQualifier) : itemId(0), enchantId(0), randomPropertyId(0), gem1(0), gem2(0), gem3(0), gem4(0), proto(nullptr) {
    std::vector<std::string> numbers = Qualified::getMultiQualifiers(qualifier, ":");

    if (numbers.empty())
        return;

    if (!std::all_of(numbers[0].begin(), numbers[0].end(), ::isdigit))
        return;

    itemId = stoi(numbers[0]);

    uint32 propertyPosition = linkQualifier ? 2 : 6;

    if (numbers.size() > 1 && !numbers[1].empty())
        enchantId = stoi(numbers[1]);

    if (numbers.size() > propertyPosition && !numbers[propertyPosition].empty())
        randomPropertyId = stoi(numbers[propertyPosition]);

}

uint32 ItemQualifier::GemId(Item* item, uint8 gemSlot)
{
    return 0;
}

ItemUsage ItemUsageValue::Calculate()
{
    ItemQualifier itemQualifier(qualifier, false);
    uint32 itemId = itemQualifier.GetId();
    if (!itemId)
        return ItemUsage::ITEM_USAGE_NONE;

    const ItemPrototype* proto = sObjectMgr.GetItemPrototype(itemId);
    if (!proto)
        return ItemUsage::ITEM_USAGE_NONE;

    //FORCE
    ForceItemUsage forceUsage = AI_VALUE2_EXISTS(ForceItemUsage, "force item usage", proto->ItemId, ForceItemUsage::FORCE_USAGE_NONE);

    if (forceUsage == ForceItemUsage::FORCE_USAGE_GREED)
        return ItemUsage::ITEM_USAGE_FORCE_GREED;

    if (forceUsage == ForceItemUsage::FORCE_USAGE_NEED)
        return ItemUsage::ITEM_USAGE_FORCE_NEED;

    if (forceUsage == ForceItemUsage::FORCE_USAGE_KEEP)
    {
        ItemUsage equip = QueryItemUsageForEquip(itemQualifier, bot);
        if (equip == ItemUsage::ITEM_USAGE_EQUIP || equip == ItemUsage::ITEM_USAGE_BAD_EQUIP || equip == ItemUsage::ITEM_USAGE_BROKEN_EQUIP)
            return equip;
        return ItemUsage::ITEM_USAGE_KEEP;
    }

    if (forceUsage == ForceItemUsage::FORCE_USAGE_EQUIP)
    {
        ItemUsage equip = QueryItemUsageForEquip(itemQualifier, bot);
        if (equip == ItemUsage::ITEM_USAGE_EQUIP || equip == ItemUsage::ITEM_USAGE_BAD_EQUIP || equip == ItemUsage::ITEM_USAGE_BROKEN_EQUIP)
            return equip;
        if (bot->CanUseItem(proto) == EQUIP_ERR_OK && proto->InventoryType != INVTYPE_NON_EQUIP)
            return ItemUsage::ITEM_USAGE_EQUIP;
        return ItemUsage::ITEM_USAGE_KEEP;
    }

    if (forceUsage == ForceItemUsage::FORCE_USAGE_BAG)
        return ItemUsage::ITEM_USAGE_KEEP;

    if (bot->GetGuildId())
    {
        std::vector<GuildShareItemEntry> shareList = AI_VALUE(std::vector<GuildShareItemEntry>, "guild share list");
        if (!shareList.empty())
        {
            for (const auto& entry : shareList)
            {
                if (entry.itemId == itemId)
                {
                    // Cap finished guild-share items so guilded bots do not hoard unbounded stacks.
                    uint32 const keepCap = std::max<uint32>(entry.amount, proto->GetMaxStackSize());
                    if (ai->GetInventoryItemsCountWithId(itemId) <= keepCap || CurrentStacks(ai, proto) < 2.0f)
                        return ItemUsage::ITEM_USAGE_KEEP;
                    continue;
                }

                ItemPrototype const* craftProto = sObjectMgr.GetItemPrototype(entry.itemId);
                if (craftProto)
                {
                    std::vector<std::pair<uint32, uint32>> reagents = GetAllReagentItemIdsForCraftingItem(craftProto);
                    for (const auto& [reagentId, reagentCount] : reagents)
                    {
                        if (reagentId == itemId)
                        {
                            // In Classic (MANGOSBOT_ZERO) Guild Banks do not exist and GuildShareItemAction only shares
                            // finished share-list items, not raw reagents. Only keep reagents on bots whose professions
                            // can actually use them, and cap at 2 stacks to prevent bag bloat.
                            bool const skipFirstAidClothLock = sPlayerbotAIConfig.livingEconomyOverhaul &&
                                IsVanillaCloth(itemId) && !ai->HasSkill(SKILL_TAILORING);
                            bool const skipPureMinerOreLock = sPlayerbotAIConfig.livingEconomyOverhaul &&
                                IsPureMiner(ai) && IsItemUsedBySkill(proto, SKILL_MINING);
                            bool const skipUnlimitedVendorLock = sPlayerbotAIConfig.livingEconomyOverhaul &&
                                IsUnlimitedVendorItem(proto);
                            if (!skipFirstAidClothLock && !skipPureMinerOreLock && !skipUnlimitedVendorLock &&
                                IsItemUsefulForSkill(proto) && CurrentStacks(ai, proto) < 2.0f)
                                return ItemUsage::ITEM_USAGE_KEEP;
                        }
                    }
                }
            }
        }
    }

    //KEEP HEARTHSTONE/SCOURGESTONE
    if (proto->ItemId == 6948 || proto->ItemId == 40582)
        return ItemUsage::ITEM_USAGE_KEEP;

    //KEEP SHAMAN TOTEMS (Earth, Fire, Water, Air)
    if (bot->getClass() == CLASS_SHAMAN &&
        (proto->ItemId == 5175 || proto->ItemId == 5176 || proto->ItemId == 5177 || proto->ItemId == 5178))
        return ItemUsage::ITEM_USAGE_KEEP;

    //KEEP PROTECTED QUEST/DUNGEON KEY ITEMS (e.g. Seal of Ascension, Mallet, Scepter, Shadowforge Torch, Executioner's Key)
    if (proto->Class != ITEM_CLASS_KEY && sPlayerbotAIConfig.IsInRandomQuestItemList(proto->ItemId))
        return ItemUsage::ITEM_USAGE_KEEP;

    //KEEP MC AQUAL QUINTESSENCE (17333) ALONGSIDE ETERNAL QUINTESSENCE (22754)
    if (proto->ItemId == 17333 || proto->ItemId == 22754)
        return ItemUsage::ITEM_USAGE_KEEP;

    //KEEP BG MARKS OF HONOR FOR TURN-IN AT BRIGADIER GENERAL / WARBRINGER
    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        (proto->ItemId == 20558 || proto->ItemId == 20559 || proto->ItemId == 20560))
        return ItemUsage::ITEM_USAGE_KEEP;

    //KEEP AV WAR-CHEST TURN-IN ITEMS AND RECALL TRINKETS WHILE IN BATTLEGROUND
    if (bot->InBattleGround() && (IsAvWarChestItem(proto->ItemId) || IsAvRecallTrinket(proto->ItemId)))
        return ItemUsage::ITEM_USAGE_KEEP;

    //WARLOCKS GOT TO KEEP SOULSHARDS (keep at least 10)
    if (bot->getClass() == CLASS_WARLOCK && proto->ItemId == 6265 && CurrentStacks(ai, proto) <= 10)
        return ItemUsage::ITEM_USAGE_KEEP;

    //KEEP AND ROLL NEED ON ELIGIBLE CLASSIC RAID TIER TOKENS
    if (sPlayerbotAIConfig.endgameEconomyAndResistance && RandomItemMgr::IsClassicRaidTierToken(itemId))
    {
        if (CurrentItem(proto, bot) != nullptr)
            return ItemUsage::ITEM_USAGE_KEEP;

        return RandomItemMgr::IsBotEligibleForRaidTierToken(bot, proto)
            ? ItemUsage::ITEM_USAGE_QUEST
            : ItemUsage::ITEM_USAGE_NONE;
    }

    //SKILL
    if (ai->HasActivePlayerMaster())
    {
        if (IsItemUsefulForSkill(proto))
            return ItemUsage::ITEM_USAGE_SKILL;

        if (IsItemNeededForSkill(proto))
        {
            float stacks = CurrentStacks(ai, proto);
            if (stacks < 1)
                return ItemUsage::ITEM_USAGE_SKILL; //Buy more.
            else if (stacks < 2)
                return ItemUsage::ITEM_USAGE_KEEP; //Keep in inventory.
        }
    }
    else
    {
        bool needItem = false;
        bool usedByNonFirstAid = false;

        if (IsItemNeededForSkill(proto))
        {
            if (sPlayerbotAIConfig.livingEconomyOverhaul && proto->ItemId == 4470)
            {
                uint32 const heldCount = ai->GetInventoryItemsCountWithId(proto->ItemId);
                if (heldCount < 5u)
                    return ItemUsage::ITEM_USAGE_SKILL;
                else if (heldCount == 5u)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
            else
            {
                float stacks = CurrentStacks(ai, proto);
                if (stacks < 1)
                    return ItemUsage::ITEM_USAGE_SKILL; //Buy more.
                else if (stacks < 2)
                    return ItemUsage::ITEM_USAGE_KEEP; //Keep in inventory.
            }
        }
        else
        {
            uint8 const bagSpace = AI_VALUE(uint8, "bag space");
            uint8 const reagentBagThreshold = sPlayerbotAIConfig.professionProgressionFixes ? 80 : 50;
            bool lowBagSpace = bagSpace > reagentBagThreshold;
            bool const isRoguePoisonMat = !sPlayerbotAIConfig.cheatFreePoisons &&
                bot->getClass() == CLASS_ROGUE &&
                ai->HasSkill(SKILL_POISONS) &&
                IsItemUsedBySkill(proto, SKILL_POISONS);
            bool const checkPartnerReagents = lowBagSpace && !(isRoguePoisonMat && ai->NeedsPoisonRestock() && bagSpace < 95);

            if (proto->Class == ITEM_CLASS_TRADE_GOODS || proto->Class == ITEM_CLASS_MISC || proto->Class == ITEM_CLASS_REAGENT)
                needItem = (!ai->HasFreeCraftingCheat() || isRoguePoisonMat) && IsItemNeededForUsefullCraft(proto, checkPartnerReagents, &usedByNonFirstAid);
            else if (proto->Class == ITEM_CLASS_RECIPE)
            {
                uint32 const recipeSpell = GetRecipeSpell(proto);
                if (recipeSpell && bot->HasSpell(recipeSpell))
                    needItem = false;
                else
                {
                    needItem = bot->CanUseItem(proto) == EQUIP_ERR_OK;
                    if (!needItem && IsEndgameAlchemyOrEnchantRecipe(proto->ItemId) &&
                        bot->GetLevel() >= 55 && bot->GetLevel() <= 60 &&
                        AI_VALUE(uint8, "bag space") <= 95)
                    {
                        bool const matchesProf =
                            (proto->SubClass == ITEM_SUBCLASS_ALCHEMY_RECIPE && ai->HasSkill(SKILL_ALCHEMY)) ||
                            (proto->SubClass == ITEM_SUBCLASS_ENCHANTING_FORMULA && ai->HasSkill(SKILL_ENCHANTING));
                        if (matchesProf)
                            needItem = true;
                    }
                }
            }
        }

        if (needItem)
        {
            float stacks = CurrentStacks(ai, proto);

            if (proto->Class == ITEM_CLASS_RECIPE && stacks > 0) //Only buy one recipe.
                return ItemUsage::ITEM_USAGE_KEEP;

            if (sPlayerbotAIConfig.livingEconomyOverhaul &&
                IsVanillaCloth(proto->ItemId) && !ai->HasSkill(SKILL_TAILORING))
            {
                uint32 const heldCount = ai->GetInventoryItemsCountWithId(proto->ItemId);
                if (usedByNonFirstAid)
                {
                    if (heldCount < 6u)
                        return ItemUsage::ITEM_USAGE_SKILL;
                    else if (heldCount <= 10u)
                        return ItemUsage::ITEM_USAGE_KEEP;
                }
                else if (heldCount > 0 && heldCount <= 2u)
                {
                    return ItemUsage::ITEM_USAGE_KEEP;
                }
            }
            else if (sPlayerbotAIConfig.livingEconomyOverhaul && IsUnlimitedVendorItem(proto))
            {
                uint32 const heldCount = ai->GetInventoryItemsCountWithId(proto->ItemId);
                uint32 const buyStep = std::max<uint32>(1u, proto->BuyCount);
                uint32 const maxStack = std::max<uint32>(1u, proto->GetMaxStackSize());
                bool const isRoguePoisonVendorMat = !sPlayerbotAIConfig.cheatFreePoisons &&
                    bot->getClass() == CLASS_ROGUE &&
                    ai->HasSkill(SKILL_POISONS) &&
                    IsItemUsedBySkill(proto, SKILL_POISONS);

                if (isRoguePoisonVendorMat)
                {
                    if (heldCount < 10u && heldCount + buyStep <= maxStack)
                        return ItemUsage::ITEM_USAGE_SKILL;
                    else if (heldCount <= 20u && heldCount <= maxStack)
                        return ItemUsage::ITEM_USAGE_KEEP;
                }
                else if (IsItemUsedBySkill(proto, SKILL_COOKING))
                {
                    if (heldCount < 5u && heldCount + buyStep <= maxStack)
                        return ItemUsage::ITEM_USAGE_SKILL;
                    else if (heldCount <= 10u && heldCount <= maxStack)
                        return ItemUsage::ITEM_USAGE_KEEP;
                }
                else
                {
                    if (heldCount + buyStep <= maxStack)
                        return ItemUsage::ITEM_USAGE_SKILL;
                    else if (heldCount <= maxStack)
                        return ItemUsage::ITEM_USAGE_KEEP;
                }
            }
            else
            {
                if (stacks < 1)
                    return ItemUsage::ITEM_USAGE_SKILL; //Buy more.
                else if (stacks < 2)
                    return ItemUsage::ITEM_USAGE_KEEP; //Do not buy more.
            }
        }
    }

    //USE
    if (proto->Class == ITEM_CLASS_KEY)
        return ItemUsage::ITEM_USAGE_USE;

    // Retain real conjured Warlock Healthstones (SubClass 6 in Classic 1.12.1) so bots never discard them.
    if ((proto->Flags & ITEM_FLAG_CONJURED) &&
        proto->Class == ITEM_CLASS_CONSUMABLE &&
        proto->SubClass == ITEM_SUBCLASS_ITEM_ENHANCEMENT &&
        bot->CanUseItem(proto) == EQUIP_ERR_OK)
    {
        for (int j = 0; j < MAX_ITEM_PROTO_SPELLS; ++j)
        {
            if (SpellEntry const* sp = proto->Spells[j].SpellId ? sServerFacade.LookupSpellInfo(proto->Spells[j].SpellId) : nullptr)
            {
                if (sp->Effect[0] == SPELL_EFFECT_HEAL || sp->Effect[1] == SPELL_EFFECT_HEAL || sp->Effect[2] == SPELL_EFFECT_HEAL)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
        }
    }

    bool const allowPotionUsage = !sPlayerbotAIConfig.cheatFreePotions && (IsHealingPotion(proto) || IsManaPotion(proto) || IsBandage(proto));
    bool const allowFoodWaterUsage = !sPlayerbotAIConfig.cheatFreeFoodAndWater && (IsHpFoodOrDrink(proto) || IsManaFoodOrDrink(proto));
    if (proto->Class == ITEM_CLASS_CONSUMABLE && (!ai->HasCheat(BotCheatMask::item) || allowPotionUsage || allowFoodWaterUsage))
    {
        std::string foodType = "";

        if (IsHpFoodOrDrink(proto))
        {
            foodType = "food";
        }
        else if (IsManaFoodOrDrink(proto))
        {
            foodType = "drink";
        }
        else if (IsHealingPotion(proto))
        {
            foodType = "healing potion";
        }
        else if (IsManaPotion(proto))
        {
            foodType = "mana potion";
        }
        else if (IsBandage(proto))
        {
            foodType = "bandage";
        }

        bool botHasHealingSpells = bot->getClass() == CLASS_PALADIN || bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_DRUID || bot->getClass() == CLASS_SHAMAN;

        //itemlevel 1 consumables are mostly level-independent; allow small ilvl gap for top-tier Classic potions/food
        bool isAppropriateConsumableLevel = proto->RequiredLevel <= bot->GetLevel()
            && (proto->ItemLevel == 1 || proto->ItemLevel + 8 >= bot->GetLevel());

        bool isAppropriateConsumable = isAppropriateConsumableLevel
            && (IsHpFoodOrDrink(proto) || IsHealingPotion(proto) || (IsBandage(proto) && !botHasHealingSpells) || (bot->HasMana() && (IsManaFoodOrDrink(proto) || IsManaPotion(proto))));

        // Mages conjure their own basic food and water from level 4+; skip buying plain vendor bread/water
        // while still keeping conjured items and crafted buff food.
        bool const skipMageVendorFoodWater = !sPlayerbotAIConfig.cheatFreeFoodAndWater &&
            bot->getClass() == CLASS_MAGE &&
            bot->GetLevel() >= 4 &&
            !(proto->Flags & ITEM_FLAG_CONJURED) &&
            IsItemSoldByAnyVendor(proto) &&
            (IsHpFoodOrDrink(proto) || IsManaFoodOrDrink(proto));

        if (isAppropriateConsumable && !skipMageVendorFoodWater && bot->CanUseItem(proto) == EQUIP_ERR_OK)
        {
            float stacks = BetterStacks(proto, foodType);

            if (stacks < 1)
            {
                stacks += CurrentStacks(ai, proto);

                if (stacks < 1)
                    return ItemUsage::ITEM_USAGE_USE; //Buy some to get to 1 stack
                else if (stacks < 2)
                    return ItemUsage::ITEM_USAGE_KEEP; //Keep the item if less than 2 stack
            }
        }
    }

    // Organic Hunter pet food: buy/keep diet-matched food for active Hunter pets when cheatFreeFoodAndWater is disabled.
    if (!sPlayerbotAIConfig.cheatFreeFoodAndWater &&
        bot->getClass() == CLASS_HUNTER &&
        proto->Quality <= ITEM_QUALITY_NORMAL &&
        (proto->Class == ITEM_CLASS_CONSUMABLE || (proto->Class == ITEM_CLASS_TRADE_GOODS && proto->FoodType != 0)))
    {
        Pet* pet = bot->GetPet();
        if (pet && pet->getPetType() == HUNTER_PET &&
            pet->HaveInDiet(proto) &&
            pet->GetCurrentFoodBenefitLevel(proto->ItemLevel) > 0 &&
            proto->ItemLevel + 15 >= pet->GetLevel() &&
            proto->ItemLevel <= bot->GetLevel() + 5 &&
            proto->RequiredLevel <= bot->GetLevel())
        {
            uint32 dietFoodCount = 0;
            auto countDietFood = [&](Item* invItem)
            {
                if (!invItem)
                    return;
                ItemPrototype const* invProto = invItem->GetProto();
                if (!invProto || invProto->Quality > ITEM_QUALITY_NORMAL)
                    return;
                if (invProto->Class != ITEM_CLASS_CONSUMABLE &&
                    !(invProto->Class == ITEM_CLASS_TRADE_GOODS && invProto->FoodType != 0))
                    return;
                if (pet->HaveInDiet(invProto) && pet->GetCurrentFoodBenefitLevel(invProto->ItemLevel) > 0)
                    dietFoodCount += invItem->GetCount();
            };

            for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
                countDietFood(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
            for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
            {
                if (Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag))
                {
                    if (bagItem->IsBag())
                    {
                        Bag const* pBag = static_cast<Bag const*>(bagItem);
                        for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
                            countDietFood(pBag->GetItemByPos(slot));
                    }
                }
            }

            if (proto->Class == ITEM_CLASS_CONSUMABLE)
            {
                if (dietFoodCount < 10u)
                    return ItemUsage::ITEM_USAGE_USE;
                if (dietFoodCount < 20u)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
            else if (dietFoodCount < 10u)
            {
                return ItemUsage::ITEM_USAGE_KEEP;
            }
        }
    }

    if (proto->Class == ITEM_CLASS_REAGENT &&
        !(sPlayerbotAIConfig.livingEconomyOverhaul && ai->HasCheat(BotCheatMask::item) && sPlayerbotAIConfig.cheatFreeClassReagents) &&
        SpellsUsingItem(proto->ItemId, bot).size())
    {
        float stacks = CurrentStacks(ai, proto);

        if (stacks < 1)
            return ItemUsage::ITEM_USAGE_USE;
        else if (stacks < 2)
            return ItemUsage::ITEM_USAGE_KEEP;
    }

    if (sPlayerbotAIConfig.livingEconomyOverhaul && (!ai->HasCheat(BotCheatMask::item) || !sPlayerbotAIConfig.cheatFreePotions) && bot->CanUseItem(proto) == EQUIP_ERR_OK)
    {
        if (proto->ItemId == 13457 && !sPlayerbotAIConfig.cheatFreePotions && IsEndgameFireRaidBot(bot))
        {
            uint32 const cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
            if (cnt < 5u)
                return ItemUsage::ITEM_USAGE_USE;
            if (cnt < 10u)
                return ItemUsage::ITEM_USAGE_KEEP;
        }
        if (sPlayerbotAIConfig.endgameEconomyAndResistance &&
            !sPlayerbotAIConfig.cheatFreePotions &&
            (proto->ItemId == 13456 || proto->ItemId == 13458 || proto->ItemId == 13459) &&
            IsEndgameProtectionPotionBot(bot))
        {
            uint32 const cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
            if (cnt < 5u)
                return ItemUsage::ITEM_USAGE_USE;
            if (cnt < 10u)
                return ItemUsage::ITEM_USAGE_KEEP;
        }
        if (!sPlayerbotAIConfig.cheatFreePotions)
        {
            // Free Action Potion (lvl 20+ PvP/BG combat consumable)
            if (proto->ItemId == 5634 && bot->GetLevel() >= 20)
            {
                uint32 const cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
                if (cnt < 3u)
                    return ItemUsage::ITEM_USAGE_USE;
                if (cnt < 5u)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
            // Oil of Immolation (lvl 31+ melee/tank specs that trigger oil of immolation)
            if (proto->ItemId == 8956 && bot->GetLevel() >= 31)
            {
                uint8 const cls = bot->getClass();
                bool const usesImmolation =
                    cls == CLASS_WARRIOR || cls == CLASS_ROGUE || cls == CLASS_PALADIN ||
                    ((cls == CLASS_SHAMAN || cls == CLASS_DRUID) && !PlayerbotAI::IsHeal(bot, false));
                if (usesImmolation)
                {
                    uint32 const cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
                    if (cnt < 3u)
                        return ItemUsage::ITEM_USAGE_USE;
                    if (cnt < 5u)
                        return ItemUsage::ITEM_USAGE_KEEP;
                }
            }
            // Greater Stoneshield Potion (lvl 46+ tanks)
            if (proto->ItemId == 13455 && bot->GetLevel() >= 46 && PlayerbotAI::IsTank(bot, false))
            {
                uint32 const cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
                if (cnt < 5u)
                    return ItemUsage::ITEM_USAGE_USE;
                if (cnt < 10u)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
            // Dark Rune (lvl 55+ non-Mage mana users; Mages use Mana Gem)
            if (proto->ItemId == 20520 && bot->GetLevel() >= 55 && bot->HasMana() && bot->getClass() != CLASS_MAGE)
            {
                uint32 const cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
                if (cnt < 3u)
                    return ItemUsage::ITEM_USAGE_USE;
                if (cnt < 5u)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
            // Goblin Sapper Charge (Engineering >= 205)
            if (proto->ItemId == 10646 && bot->GetSkillValue(SKILL_ENGINEERING) >= 205)
            {
                uint32 const cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
                if (cnt < 3u)
                    return ItemUsage::ITEM_USAGE_USE;
                if (cnt < 5u)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
            // Iron / Thorium Grenades (Engineering >= 175/260, lvl >= 52 matching ThrowGrenadeAction)
            if ((proto->ItemId == 4390 && bot->GetLevel() >= 52 && bot->GetSkillValue(SKILL_ENGINEERING) >= 175) ||
                (proto->ItemId == 15993 && bot->GetLevel() >= 52 && bot->GetSkillValue(SKILL_ENGINEERING) >= 260))
            {
                uint32 const cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
                if (cnt < 5u)
                    return ItemUsage::ITEM_USAGE_USE;
                if (cnt < 10u)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
        }
        if (IsArmorKit(proto) && proto->RequiredLevel <= bot->GetLevel() &&
            (proto->ItemLevel == 1 || proto->ItemLevel + 18 >= bot->GetLevel()))
        {
            static constexpr uint8 kKitSlots[] = { EQUIPMENT_SLOT_CHEST, EQUIPMENT_SLOT_LEGS, EQUIPMENT_SLOT_HANDS, EQUIPMENT_SLOT_FEET };
            SpellEntry const* kitSpell = proto->Spells[0].SpellId ? sServerFacade.LookupSpellInfo(proto->Spells[0].SpellId) : nullptr;
            bool hasUnenchantedSlot = false;
            if (kitSpell)
            {
                for (uint8 slot : kKitSlots)
                {
                    Item* eq = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
                    if (eq && eq->GetEnchantmentId(PERM_ENCHANTMENT_SLOT) == 0 && eq->IsFitToSpellRequirements(kitSpell))
                    {
                        hasUnenchantedSlot = true;
                        break;
                    }
                }
            }
            if (hasUnenchantedSlot)
            {
                uint32 cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
                if (cnt < 2)
                    return ItemUsage::ITEM_USAGE_USE;
                if (cnt < 4)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
        }
        else if (IsUsefulElixirForBot(proto, bot) && proto->RequiredLevel <= bot->GetLevel() &&
            (proto->ItemLevel == 1 || proto->ItemLevel + 12 >= bot->GetLevel()))
        {
            uint32 cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
            if (cnt < 5)
                return ItemUsage::ITEM_USAGE_USE;
            if (cnt < 10)
                return ItemUsage::ITEM_USAGE_KEEP;
        }
        else if (IsWeaponBuffConsumable(proto, bot) && proto->RequiredLevel <= bot->GetLevel() &&
            (proto->ItemLevel == 1 || proto->ItemLevel + 15 >= bot->GetLevel()))
        {
            bool const isOil = (proto->ItemId >= 20744 && proto->ItemId <= 20750);
            uint32 const wantUse = isOil ? 2u : 5u;
            uint32 const wantKeep = isOil ? 4u : 10u;
            uint32 cnt = ai->GetInventoryItemsCountWithId(proto->ItemId);
            if (cnt < wantUse)
                return ItemUsage::ITEM_USAGE_USE;
            if (cnt < wantKeep)
                return ItemUsage::ITEM_USAGE_KEEP;
        }
    }

    //EQUIP
    if (MountValue::GetMountSpell(itemId) && bot->CanUseItem(proto) == EQUIP_ERR_OK && MountValue::GetSpeed(MountValue::GetMountSpell(itemId)))
    {
        std::vector<MountValue> mounts = AI_VALUE(std::vector<MountValue>, "mount list");

        if (mounts.empty())
            return ItemUsage::ITEM_USAGE_EQUIP;

        uint32 newSpeed[2] = { MountValue::GetSpeed(MountValue::GetMountSpell(itemId), false), MountValue::GetSpeed(MountValue::GetMountSpell(itemId), true) };

        bool hasBetterMount = false, hasSameMount = false;

        for (auto& mount : mounts)
        {
            for (bool canFly : {true, false})
            {
                if (!newSpeed[canFly])
                    continue;

                uint32 currentSpeed = mount.GetSpeed(canFly);

                if (currentSpeed > newSpeed[canFly])
                    hasBetterMount = true;
                else if (currentSpeed == newSpeed[canFly])
                    hasSameMount = true;
            }

            if (hasBetterMount)
                break;
        }

        if (!hasBetterMount)
            return hasSameMount ? ItemUsage::ITEM_USAGE_KEEP : ItemUsage::ITEM_USAGE_EQUIP;
    }

    ItemUsage equip = QueryItemUsageForEquip(itemQualifier, bot);
    if (equip != ItemUsage::ITEM_USAGE_NONE)
        return equip;

    // Keep 1 reserve shield (and 1 reserve 1H when wearing a 2H) in Warrior/Paladin bags for group tanking.
    if (IsReserveTankShieldToKeep(itemQualifier, bot) || IsReserveTankOneHandToKeep(itemQualifier, bot))
        return ItemUsage::ITEM_USAGE_KEEP;

    if (sPlayerbotAIConfig.classicRaidMechanics && itemId == 19183 && bot->GetLevel() >= 55)
        return ItemUsage::ITEM_USAGE_KEEP;

    auto isFrostWandProto = [](ItemPrototype const* p) -> bool
    {
        if (!p || p->Class != ITEM_CLASS_WEAPON || p->SubClass != ITEM_SUBCLASS_WEAPON_WAND)
            return false;
        for (uint32 i = 0; i < MAX_ITEM_PROTO_DAMAGES; ++i)
        {
            if (p->Damage[i].DamageType == SPELL_SCHOOL_FROST)
                return true;
        }
        return false;
    };

    if (sPlayerbotAIConfig.classicRaidMechanics &&
        bot->GetLevel() >= 60 &&
        (bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_WARLOCK) &&
        isFrostWandProto(proto) &&
        bot->CanUseItem(proto) == EQUIP_ERR_OK)
    {
        bool strictlyBetterOwned = false;
        auto checkWand = [&](Item* other)
        {
            if (!other)
                return;
            ItemPrototype const* op = other->GetProto();
            if (!op || op->ItemId == proto->ItemId || !isFrostWandProto(op) || bot->CanUseItem(op) != EQUIP_ERR_OK)
                return;
            if (op->ItemLevel > proto->ItemLevel ||
                (op->ItemLevel == proto->ItemLevel && (op->Quality > proto->Quality || (op->Quality == proto->Quality && op->ItemId > proto->ItemId))))
                strictlyBetterOwned = true;
        };
        checkWand(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED));
        for (uint8 slot = INVENTORY_SLOT_ITEM_START; !strictlyBetterOwned && slot < INVENTORY_SLOT_ITEM_END; ++slot)
            checkWand(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
        for (uint8 bag = INVENTORY_SLOT_BAG_START; !strictlyBetterOwned && bag < INVENTORY_SLOT_BAG_END; ++bag)
        {
            if (Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag))
            {
                if (bagItem->IsBag())
                {
                    Bag* pBag = static_cast<Bag*>(bagItem);
                    for (uint32 slot = 0; !strictlyBetterOwned && slot < pBag->GetBagSize(); ++slot)
                        checkWand(pBag->GetItemByPos(slot));
                }
            }
        }
        if (!strictlyBetterOwned)
            return ItemUsage::ITEM_USAGE_KEEP;
    }

    if (sPlayerbotAIConfig.endgameEconomyAndResistance)
    {
        if (itemId == 15138 && bot->GetLevel() >= 55)
            return ItemUsage::ITEM_USAGE_KEEP;

        if (CurrentItem(proto, bot) != nullptr && GetActiveRaidResistanceSchool(bot) != SPELL_SCHOOL_NORMAL)
        {
            ItemUsage normalEquip = QueryItemUsageForEquip(itemQualifier, bot, true);
            if (normalEquip == ItemUsage::ITEM_USAGE_EQUIP ||
                normalEquip == ItemUsage::ITEM_USAGE_BAD_EQUIP ||
                normalEquip == ItemUsage::ITEM_USAGE_BROKEN_EQUIP)
                return ItemUsage::ITEM_USAGE_KEEP;
        }

        if (IsEndgameResistanceGearToKeep(itemQualifier, bot))
            return ItemUsage::ITEM_USAGE_KEEP;
    }


    if (forceUsage == ForceItemUsage::FORCE_USAGE_EQUIP)
        return ItemUsage::ITEM_USAGE_KEEP;

    //DISENCHANT
    // Cap auto-disenchant for an organic Classic economy:
    // - Never auto-disenchant Epic+ items at all (neither BoE nor BoP).
    // - Never auto-disenchant BoE items of quality >= ITEM_QUALITY_RARE (let them go to AH/equip instead).
    // - Allow Uncommon BoE/BoP non-upgrades and Rare BoP non-upgrades (unless under a real player master)
    //   so Enchanters can still obtain dusts, essences, and Large Radiant/Brilliant Shards organically.
    bool const allowAutoDisenchant =
        (proto->Quality == ITEM_QUALITY_UNCOMMON && proto->Bonding != BIND_QUEST_ITEM) ||
        (proto->Quality == ITEM_QUALITY_RARE && proto->Bonding == BIND_WHEN_PICKED_UP && !ai->HasRealPlayerMaster());
    if ((proto->Class == ITEM_CLASS_ARMOR || proto->Class == ITEM_CLASS_WEAPON) &&
        ai->HasSkill(SKILL_ENCHANTING) && allowAutoDisenchant && proto->DisenchantID &&
        !IsNeededForQuest(bot, itemId, true))
    {
            Item* item = CurrentItem(proto, bot);

            // Never treat unseen vendor-sold BoP gear as a disenchant purchase target.
            if (!(proto->Bonding == BIND_WHEN_PICKED_UP && !item && IsItemSoldByAnyVendor(proto)))
            {
                // BoP non-upgrades cannot be posted on AH, so always let Enchanters disenchant them for shards/mats;
                // BoE Uncommon items check tradeskill surplus budget so gold-starved bots still sell them on AH,
                // except low-skill Enchanters who need initial Strange Dust / Lesser Magic Essence to craft rods and level.
                bool const lowSkillGreenDe = sPlayerbotAIConfig.professionProgressionFixes &&
                    proto->Quality == ITEM_QUALITY_UNCOMMON &&
                    (bot->GetSkillValue(SKILL_ENCHANTING) < 75 ||
                     bot->GetItemCount(10940, false) < 5 ||
                     (sPlayerbotAIConfig.livingEconomyOverhaul &&
                      bot->GetSkillValue(SKILL_ENCHANTING) < 150 &&
                      bot->GetItemCount(10940, false) < 10 &&
                      proto->ItemLevel >= 5 && proto->ItemLevel <= 25));
                if (proto->Bonding == BIND_WHEN_PICKED_UP || !item || !sRandomPlayerbotMgr.IsRandomBot(bot) ||
                    lowSkillGreenDe ||
                    AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::tradeskill) > proto->BuyPrice)
                    return ItemUsage::ITEM_USAGE_DISENCHANT;
            }

    }

    //QUEST
    if (!ai->GetMaster() || !sPlayerbotAIConfig.syncQuestWithPlayer || !IsNeededForQuest(ai->GetMaster(), itemId))
    {
        if (IsNeededForQuest(bot, itemId))
            return ItemUsage::ITEM_USAGE_QUEST;
        else if (IsNeededForQuest(bot, itemId, true) && CurrentStacks(ai, proto) < 2) //Do not sell quest items unless selling a full stack will stil keep enough in inventory.
            return ItemUsage::ITEM_USAGE_KEEP;
    }

    // AMMO
if ((proto->Class == ITEM_CLASS_PROJECTILE || 
     (proto->Class == ITEM_CLASS_WEAPON && proto->SubClass == ITEM_SUBCLASS_WEAPON_THROWN)) &&
    bot->CanUseItem(proto) == EQUIP_ERR_OK)
{
    if ((bot->getClass() == CLASS_HUNTER && proto->Class != ITEM_CLASS_WEAPON) ||
        bot->getClass() == CLASS_ROGUE ||
        bot->getClass() == CLASS_WARRIOR)
    {
        Item* const pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
        if (pItem)
        {
            uint32 ammoClass = ITEM_CLASS_PROJECTILE;
            uint32 subClass = 0;

            switch (pItem->GetProto()->SubClass)
            {
                case ITEM_SUBCLASS_WEAPON_GUN:
                    subClass = ITEM_SUBCLASS_BULLET;
                    break;
                case ITEM_SUBCLASS_WEAPON_BOW:
                case ITEM_SUBCLASS_WEAPON_CROSSBOW:
                    subClass = ITEM_SUBCLASS_ARROW;
                    break;
                case ITEM_SUBCLASS_WEAPON_THROWN:
                    ammoClass = ITEM_CLASS_WEAPON;
                    subClass = ITEM_SUBCLASS_WEAPON_THROWN;
                    break;
            }

            if (proto->Class == ammoClass && proto->SubClass == subClass)
            {
                bool const isThrownAmmo = sPlayerbotAIConfig.livingEconomyOverhaul && (ammoClass == ITEM_CLASS_WEAPON);
                uint32 currentAmmoId = isThrownAmmo ? pItem->GetProto()->ItemId : bot->GetUInt32Value(PLAYER_AMMO_ID);
                const ItemPrototype* currentAmmoProto = nullptr;
                if (currentAmmoId)
                    currentAmmoProto = sObjectMgr.GetItemPrototype(currentAmmoId);

                float betterAmmoStacks = BetterStacks(proto, "ammo"); // how much better ammo we have
                float needAmmo = 1.0f;
                if (ai->HasCheat(BotCheatMask::item) && sPlayerbotAIConfig.cheatFreeAmmo)
                {
                    needAmmo = 1.0f;
                }
                else if (bot->getClass() == CLASS_HUNTER)
                {
                    needAmmo = 6.0f; // ~1,200 arrows/bullets (6 stacks of 200) for organic Hunter quiver replenishment
                }
                else if (isThrownAmmo)
                {
                    needAmmo = std::max<float>(1.0f, 40.0f / static_cast<float>(std::max<uint32>(1u, proto->GetMaxStackSize())));
                }
                else
                {
                    needAmmo = sPlayerbotAIConfig.cheatFreeAmmo ? 2.0f : 1.0f; // 1 stack of pulling arrows/bullets
                }

                // fallback: equip any ammo if no ammo equipped
                if (!currentAmmoId)
                {
                    // check if this proto exists in bags
                    if (ai->HasItemInInventory(proto->ItemId))
                        return ItemUsage::ITEM_USAGE_EQUIP;
                }

                // If no better ammo exists
                if (betterAmmoStacks <= 0)
                {
                    // Equip this ammo if not already equipped
                    if (!isThrownAmmo)
                    {
                        if (currentAmmoId != proto->ItemId)
                            return ItemUsage::ITEM_USAGE_EQUIP;
                    }
                    else if (currentAmmoId != proto->ItemId &&
                        proto->ItemLevel > pItem->GetProto()->ItemLevel &&
                        !ai->HasItemInInventory(proto->ItemId))
                    {
                        return ItemUsage::ITEM_USAGE_EQUIP;
                    }
                }

                // Don't buy obsolete low-tier ammo if bot already carries at least 1 stack of better ammo
                if (!sPlayerbotAIConfig.cheatFreeAmmo && betterAmmoStacks >= 1.0f && proto->ItemLevel + 20 < bot->GetLevel())
                {
                    // Allow falling through to vendor/AH/none
                }
                else
                {
                    // If this ammo is already equipped or after equipping
                    float totalStacks = betterAmmoStacks + CurrentStacks(ai, proto);
                    float keepMargin = (bot->getClass() == CLASS_HUNTER && !sPlayerbotAIConfig.cheatFreeAmmo) ? 2.0f : 1.0f;

                    if (totalStacks < needAmmo)                 // Not enough ammo, buy more
                        return ItemUsage::ITEM_USAGE_AMMO;
                    else if (totalStacks < needAmmo + keepMargin) // Enough ammo, keep buffer
                        return ItemUsage::ITEM_USAGE_KEEP;
                }
            }
        }
    }
}

    //KEEP
    if (proto->Quality >= ITEM_QUALITY_EPIC && sPlayerbotAIConfig.botsSaveEpics && !sRandomPlayerbotMgr.IsRandomBot(bot))
        return ItemUsage::ITEM_USAGE_KEEP;

    //BANK - items for future use
    if (!ai->HasActivePlayerMaster() && sRandomPlayerbotMgr.IsFreeBot(bot))
    {
        if (IsItemUsefulForFutureEquip(proto))
            return ItemUsage::ITEM_USAGE_BANK;

        if (IsItemUsefulForFutureCraft(proto))
            return ItemUsage::ITEM_USAGE_BANK;
    }

    if (proto->Class == ItemClass::ITEM_CLASS_CONSUMABLE)
    {
        uint8 maxExpansionCharacterLevel = 60;

        //keep relevant class consumables (e.g. rogue poisons)
        if ((proto->AllowableClass & CLASSMASK_ALL_PLAYABLE) != CLASSMASK_ALL_PLAYABLE &&
            (proto->AllowableClass & bot->getClassMask()) &&
            bot->CanUseItem(proto) == EQUIP_ERR_OK)
        {
            uint32 levelWindow = (bot->GetLevel() == maxExpansionCharacterLevel ||
                (!sPlayerbotAIConfig.cheatFreePoisons && bot->getClass() == CLASS_ROGUE)) ? 10 : 6;
            if (!sPlayerbotAIConfig.cheatFreePoisons && bot->getClass() == CLASS_ROGUE)
            {
                // Crippling I (L20->L50) and Mind-numbing I/II (L24->L38->L52) have >10-level gaps between Vanilla ranks.
                if (proto->ItemId == 3775)
                    levelWindow = 31;
                else if (proto->ItemId == 5237 || proto->ItemId == 6951)
                    levelWindow = 15;
            }
            if (proto->RequiredLevel + levelWindow >= bot->GetLevel())
            {
                float stacks = CurrentStacks(ai, proto);
                if (stacks < 1)
                    return ItemUsage::ITEM_USAGE_USE;
                else if (stacks < 2)
                    return ItemUsage::ITEM_USAGE_KEEP;
            }
        }
    }

    uint32 ahPrice = 0;
    bool const endgameProtectGood = sPlayerbotAIConfig.endgameEconomyAndResistance && IsEndgameHighValueTradeGood(itemId);

    //VENDOR/AH
    if (proto->SellPrice > 0 || endgameProtectGood || AI_VALUE2_EXISTS(int, "manual int", "expected ah sell price for " + std::to_string(itemId),-1) != 0)
    {
        // Items with SellPrice == 0 cannot be sold to vendors; fall back to NONE instead of VENDOR.
        // High-value Classic endgame goods/reagents are kept rather than vendored or trashed.
        ItemUsage sellUsage = endgameProtectGood
            ? ItemUsage::ITEM_USAGE_KEEP
            : (proto->SellPrice > 0 ? ItemUsage::ITEM_USAGE_VENDOR : ItemUsage::ITEM_USAGE_NONE);
        Item* item = CurrentItem(proto, bot);

        // Only skip looting items worth less than 0.1% of bot's gold per stack when not already in bags;
        // sellable items already in bags keep ITEM_USAGE_VENDOR so CanSellValue / RpgSellAction clear them.
        if (!endgameProtectGood && !ai->HasActivePlayerMaster() && sellUsage == ItemUsage::ITEM_USAGE_VENDOR && !item)
        {
            uint32 maxSellPrice = proto->SellPrice;

            if (proto->Stackable)
                maxSellPrice *= proto->Stackable;

            uint32 minimumSellPrice = bot->GetMoney() / 1000;

            if (maxSellPrice < minimumSellPrice) //Do not loot items less than 0.1% of bot's gold per stack. 
                sellUsage = ItemUsage::ITEM_USAGE_NONE;
        }


        //if item value is significantly higher than its vendor sell price and we actually have money to place the item on ah.
        uint32 ahMoney = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::ah);

        if(!ahMoney && AI_VALUE(uint8, "bag space") > 80)
            return sellUsage;

        if (!IsMoreProfitableToSellToAHThanToVendor(proto, bot))
            return sellUsage;

        uint32 count = item ? item->GetCount() : 1;

        uint32 sellPrice = proto->SellPrice * count;

        uint32 depositCost = GetAhDepositCost(proto, count);
        
        uint32 ahPrice = ItemUsageValue::GetBotSellPrice(proto, bot) * count;

        if(proto->SellPrice == 0)
            SET_AI_VALUE2(int, "manual int", "expected ah sell price for " + std::to_string(itemId), ahPrice);

        if (ahPrice < depositCost)
            return sellUsage; //The AH desposit is higher than the money gained.

        if (ahPrice - depositCost < sellPrice)
            return sellUsage; //It costs more to AH then sell.

        bool const bypassTradeGoodMarkup = (sPlayerbotAIConfig.professionProgressionFixes &&
            proto->Class == ITEM_CLASS_TRADE_GOODS &&
            (sPlayerbotAIConfig.livingEconomyOverhaul
                ? (count >= 1 && !IsItemSoldByAnyVendor(proto))
                : (count >= 3))) ||
            (endgameProtectGood && count >= 1);
        if (!bypassTradeGoodMarkup && ahPrice - depositCost - sellPrice < bot->GetMoney() / 500)
            return sellUsage; //Do not move to AH for items with less than 0.2% of bots gold markup.

        if(depositCost > ahMoney && AI_VALUE(uint8, "bag space") > 80) 
            return sellUsage; //We simply do not have the money to put this on AH.

        if(!item) 
            return ItemUsage::ITEM_USAGE_AH;   //We can't determine if this item is soulboud (yet) or broken so we assume we can AH this.      

        bool soulBound = (proto->Bonding == BIND_WHEN_EQUIPPED) && item->IsSoulBound();

        if (soulBound)
            return sellUsage; //Item is soulbound so can't AH.

        uint32 repairCost = RepairCostValue::RepairCost(item);

        if (ahPrice < proto->SellPrice + repairCost)
            return sellUsage;  //Repairing costs more than the AH profit.

        if (repairCost > 0)
            return ItemUsage::ITEM_USAGE_BROKEN_AH; //Keep until repaired so we can AH later.

        return ItemUsage::ITEM_USAGE_AH;
    }

    //NONE
    return ItemUsage::ITEM_USAGE_NONE;
}

SpellSchools ItemUsageValue::GetActiveRaidResistanceSchool(Player* bot)
{
    if (!bot || !sPlayerbotAIConfig.endgameEconomyAndResistance || bot->GetLevel() < 55)
        return SPELL_SCHOOL_NORMAL;

    auto checkBossEntry = [](Unit* unit) -> SpellSchools
    {
        if (!unit || !unit->IsAlive())
            return SPELL_SCHOOL_NORMAL;
        switch (unit->GetEntry())
        {
            case 15509: // Princess Huhuran
            case 15299: // Viscidus
                return SPELL_SCHOOL_NATURE;
            case 15989: // Sapphiron
                return SPELL_SCHOOL_FROST;
            case 10184: // Onyxia
            case 11583: // Nefarian
            case 10162: // Lord Victor Nefarius
            case 11502: // Ragnaros
            case 12056: // Baron Geddon
            case 13020: // Vaelastrasz the Corrupt
            case 11983: // Firemaw
            case 14601: // Ebonroc
            case 11981: // Flamegor
                return SPELL_SCHOOL_FIRE;
            default:
                return SPELL_SCHOOL_NORMAL;
        }
    };

    if (PlayerbotAI* ai = bot->GetPlayerbotAI())
    {
        if (AiObjectContext* context = ai->GetAiObjectContext())
        {
            if (SpellSchools s = checkBossEntry(ai->GetUnit(AI_VALUE(ObjectGuid, "current target"))))
                return s;
            if (SpellSchools s = checkBossEntry(ai->GetUnit(AI_VALUE(ObjectGuid, "tank target"))))
                return s;
        }
    }

    switch (bot->GetMapId())
    {
        case 249: // Onyxia's Lair
        case 409: // Molten Core
        case 469: // Blackwing Lair
            return SPELL_SCHOOL_FIRE;
        case 531: // Temple of Ahn'Qiraj (AQ40)
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics)
                return SPELL_SCHOOL_NATURE;

            if (bot->IsInWorld() && !bot->IsBeingTeleported())
            {
                for (uint32 entry : { 15509u, 15299u }) // Huhuran, Viscidus
                {
                    std::list<Unit*> bossList;
                    MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, 120.0f);
                    MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(bossList, u_check);
                    Cell::VisitAllObjects(bot, searcher, 120.0f, ai::IsInParallelBotSense());
                    for (Unit* u : bossList)
                    {
                        if (u && u->IsAlive())
                            return SPELL_SCHOOL_NATURE;
                    }
                }

                if (bot->IsWithinDist3d(-8000.2f, 928.6f, -51.9f, 120.0f))
                {
                    if (InstanceData* inst = bot->GetInstanceData())
                    {
                        if (inst->GetData(4 /* TYPE_VISCIDUS */) != 3 /* DONE */)
                            return SPELL_SCHOOL_NATURE;
                    }
                }
            }
            return SPELL_SCHOOL_NORMAL;
        }
        case 533: // Naxxramas
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics)
                return SPELL_SCHOOL_FROST;

            if (bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetPositionY() < -5000.0f)
            {
                if (InstanceData* inst = bot->GetInstanceData())
                {
                    if (inst->GetData(13 /* TYPE_SAPPHIRON */) != 3 /* DONE */)
                        return SPELL_SCHOOL_FROST;
                }
            }
            return SPELL_SCHOOL_NORMAL;
        }
        default:
            return SPELL_SCHOOL_NORMAL;
    }
}

bool ItemUsageValue::IsOnyxiaCloakRequired(Player* bot)
{
    if (!bot || !sPlayerbotAIConfig.endgameEconomyAndResistance || bot->GetLevel() < 55)
        return false;

    uint32 const mapId = bot->GetMapId();
    if (mapId == 249 || mapId == 469)
        return true;

    auto isOnyxiaCloakBoss = [](Unit* unit) -> bool
    {
        if (!unit || !unit->IsAlive())
            return false;
        switch (unit->GetEntry())
        {
            case 10184: // Onyxia
            case 11583: // Nefarian
            case 10162: // Lord Victor Nefarius
            case 11983: // Firemaw
            case 14601: // Ebonroc
            case 11981: // Flamegor
                return true;
            default:
                return false;
        }
    };

    if (PlayerbotAI* ai = bot->GetPlayerbotAI())
    {
        if (AiObjectContext* context = ai->GetAiObjectContext())
        {
            if (isOnyxiaCloakBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "current target"))) ||
                isOnyxiaCloakBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "tank target"))))
                return true;
        }
    }

    return false;
}

bool ItemUsageValue::IsEndgameResistanceGearToKeep(ItemQualifier& itemQualifier, Player* bot)
{
    if (!bot || !sPlayerbotAIConfig.endgameEconomyAndResistance || bot->GetLevel() < 55 || bot->GetLevel() > 60)
        return false;

    ItemPrototype const* proto = itemQualifier.GetProto();
    if (!proto || proto->Class != ITEM_CLASS_ARMOR || proto->Quality < ITEM_QUALITY_UNCOMMON)
        return false;

    if (!IsRaidResistanceEligibleInvType(proto->InventoryType))
        return false;

    if (proto->ItemLevel < 45 && proto->RequiredLevel < 45)
        return false;

    if (bot->CanUseItem(proto) != EQUIP_ERR_OK)
        return false;

    switch (proto->InventoryType)
    {
        case INVTYPE_HEAD:
        case INVTYPE_SHOULDERS:
        case INVTYPE_CHEST:
        case INVTYPE_ROBE:
        case INVTYPE_WAIST:
        case INVTYPE_LEGS:
        case INVTYPE_FEET:
        case INVTYPE_WRISTS:
        case INVTYPE_HANDS:
            if (!sRandomItemMgr.ShouldEquipArmorForSpec(bot->getClass(), sRandomItemMgr.GetPlayerSpecId(bot), proto))
                return false;
            break;
        default:
            break;
    }

    ItemResistanceValues const candRes = RandomItemMgr::GetItemResistances(proto, itemQualifier.GetRandomPropertyId(), itemQualifier.GetEnchantId());
    uint32 const minRes = GetRaidResistanceMinThreshold(proto->InventoryType);

    auto sameInvTypeSlot = [proto](ItemPrototype const* other) -> bool
    {
        if (!other || other->Class != ITEM_CLASS_ARMOR)
            return false;
        if ((proto->InventoryType == INVTYPE_CHEST || proto->InventoryType == INVTYPE_ROBE) &&
            (other->InventoryType == INVTYPE_CHEST || other->InventoryType == INVTYPE_ROBE))
            return true;
        return other->InventoryType == proto->InventoryType;
    };

    uint32 const slotCapacity = (proto->InventoryType == INVTYPE_FINGER || proto->InventoryType == INVTYPE_TRINKET) ? 2u : 1u;
    Item* candItem = CurrentItem(proto, bot);
    uint32 const candWeight = sRandomItemMgr.ItemStatWeight(bot, itemQualifier);
    bool const candEquipped = candItem && candItem->GetBagSlot() == INVENTORY_SLOT_BAG_0 && candItem->GetSlot() < EQUIPMENT_SLOT_END;

    static constexpr SpellSchools kResSchools[] = { SPELL_SCHOOL_FIRE, SPELL_SCHOOL_NATURE, SPELL_SCHOOL_FROST };
    for (SpellSchools school : kResSchools)
    {
        uint32 const candVal = RandomItemMgr::GetSchoolResistance(candRes, school);
        if (candVal < minRes)
            continue;

        uint32 strictlyBetter = 0;
        auto checkOwnedItem = [&](Item* other, bool isEquipped)
        {
            if (!other || other == candItem)
                return;
            ItemPrototype const* otherProto = other->GetProto();
            if (!sameInvTypeSlot(otherProto) || otherProto->Quality < ITEM_QUALITY_UNCOMMON || bot->CanUseItem(otherProto) != EQUIP_ERR_OK)
                return;

            ItemResistanceValues const otherRes = RandomItemMgr::GetItemResistances(otherProto, other->GetItemRandomPropertyId(), other->GetEnchantmentId(PERM_ENCHANTMENT_SLOT));
            uint32 const otherVal = RandomItemMgr::GetSchoolResistance(otherRes, school);
            if (otherVal < minRes)
                return;

            if (otherVal > candVal)
            {
                ++strictlyBetter;
                return;
            }
            if (otherVal < candVal)
                return;

            uint32 const otherWeight = sRandomItemMgr.ItemStatWeight(bot, other);
            if (otherWeight > candWeight)
            {
                ++strictlyBetter;
                return;
            }
            if (otherWeight < candWeight)
                return;

            if (!candItem)
            {
                ++strictlyBetter;
                return;
            }
            if (isEquipped && !candEquipped)
            {
                ++strictlyBetter;
                return;
            }
            if (isEquipped == candEquipped && other->GetGUIDLow() < candItem->GetGUIDLow())
                ++strictlyBetter;
        };

        for (uint8 eqSlot = EQUIPMENT_SLOT_START; eqSlot < EQUIPMENT_SLOT_END; ++eqSlot)
            checkOwnedItem(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, eqSlot), true);

        for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
            checkOwnedItem(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot), false);

        for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
        {
            Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
            if (!bagItem || !bagItem->IsBag())
                continue;
            Bag* pBag = static_cast<Bag*>(bagItem);
            for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
                checkOwnedItem(pBag->GetItemByPos(slot), false);
        }

        if (strictlyBetter < slotCapacity)
            return true;
    }

    return false;
}

uint8 ItemUsageValue::SelectBestDualEquipSlot(Player* bot, ItemPrototype const* proto, uint8 defaultSlot, bool ignoreRaidResistance)
{
    if (!bot || !proto)
        return defaultSlot;

    SpellSchools const activeSchool = (!ignoreRaidResistance && sPlayerbotAIConfig.endgameEconomyAndResistance)
        ? GetActiveRaidResistanceSchool(bot)
        : SPELL_SCHOOL_NORMAL;

    auto isWeaker = [bot, activeSchool](Item* a, Item* b) -> bool
    {
        if (!a)
            return true;
        if (!b)
            return false;
        uint32 wa = sRandomItemMgr.ItemStatWeight(bot, a);
        uint32 wb = sRandomItemMgr.ItemStatWeight(bot, b);
        if (activeSchool != SPELL_SCHOOL_NORMAL)
        {
            ItemResistanceValues const ra = RandomItemMgr::GetItemResistances(a->GetProto(), a->GetItemRandomPropertyId(), a->GetEnchantmentId(PERM_ENCHANTMENT_SLOT));
            ItemResistanceValues const rb = RandomItemMgr::GetItemResistances(b->GetProto(), b->GetItemRandomPropertyId(), b->GetEnchantmentId(PERM_ENCHANTMENT_SLOT));
            wa += GetRaidResistanceEquipBonus(RandomItemMgr::GetSchoolResistance(ra, activeSchool));
            wb += GetRaidResistanceEquipBonus(RandomItemMgr::GetSchoolResistance(rb, activeSchool));
        }
        if (wa != wb)
            return wa < wb;
        if (a->GetProto()->Quality != b->GetProto()->Quality)
            return a->GetProto()->Quality < b->GetProto()->Quality;
        return a->GetProto()->ItemLevel < b->GetProto()->ItemLevel;
    };

    bool const isUnique = (proto->MaxCount == 1);

    if (proto->InventoryType == INVTYPE_FINGER)
    {
        Item* f1 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_FINGER1);
        Item* f2 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_FINGER2);
        if (!f1)
            return EQUIPMENT_SLOT_FINGER1;
        if (!f2)
            return EQUIPMENT_SLOT_FINGER2;
        if (isUnique)
        {
            if (f1->GetProto()->ItemId == proto->ItemId)
                return EQUIPMENT_SLOT_FINGER1;
            if (f2->GetProto()->ItemId == proto->ItemId)
                return EQUIPMENT_SLOT_FINGER2;
        }
        return isWeaker(f2, f1) ? EQUIPMENT_SLOT_FINGER2 : EQUIPMENT_SLOT_FINGER1;
    }

    if (proto->InventoryType == INVTYPE_TRINKET)
    {
        Item* t1 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET1);
        Item* t2 = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_TRINKET2);
        if (!t1)
            return EQUIPMENT_SLOT_TRINKET1;
        if (!t2)
            return EQUIPMENT_SLOT_TRINKET2;
        if (isUnique)
        {
            if (t1->GetProto()->ItemId == proto->ItemId)
                return EQUIPMENT_SLOT_TRINKET1;
            if (t2->GetProto()->ItemId == proto->ItemId)
                return EQUIPMENT_SLOT_TRINKET2;
        }
        return isWeaker(t2, t1) ? EQUIPMENT_SLOT_TRINKET2 : EQUIPMENT_SLOT_TRINKET1;
    }

    if (proto->InventoryType == INVTYPE_WEAPON && bot->CanDualWield())
    {
        uint32 const specId = sRandomItemMgr.GetPlayerSpecId(bot);
        if (specId != 3 && specId != 5) // Never dual-wield compare for Prot tanks
        {
            Item* mh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
            Item* oh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
            if (mh && oh &&
                mh->GetProto()->Class == ITEM_CLASS_WEAPON &&
                oh->GetProto()->Class == ITEM_CLASS_WEAPON)
            {
                if (isUnique)
                {
                    if (mh->GetProto()->ItemId == proto->ItemId)
                        return EQUIPMENT_SLOT_MAINHAND;
                    if (oh->GetProto()->ItemId == proto->ItemId)
                        return EQUIPMENT_SLOT_OFFHAND;
                }
                return isWeaker(oh, mh) ? EQUIPMENT_SLOT_OFFHAND : EQUIPMENT_SLOT_MAINHAND;
            }
        }
    }

    return defaultSlot;
}

ItemUsage ItemUsageValue::QueryItemUsageForEquip(ItemQualifier& itemQualifier, Player* bot, bool ignoreRaidResistance)
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();
    ChatHelper* chat = ai->GetChatHelper();
    ItemPrototype const* itemProto = itemQualifier.GetProto();

    if (bot->CanUseItem(itemProto) != EQUIP_ERR_OK)
        return ItemUsage::ITEM_USAGE_NONE;

    if (itemProto->InventoryType == INVTYPE_NON_EQUIP)
        return ItemUsage::ITEM_USAGE_NONE;

    uint8 targetEquipSlot = NULL_SLOT;
    std::vector<Bag*> equippedQuivers;
    if (itemProto->Class == ITEM_CLASS_QUIVER)
    {
        equippedQuivers = bot->GetPlayerbotAI()->GetEquippedQuivers();
        if (!equippedQuivers.empty())
            targetEquipSlot = equippedQuivers.front()->GetSlot();
    }

    uint16 dest;

    std::list<Item*> items = AI_VALUE2(std::list<Item*>, "inventory items", chat->formatItem(itemQualifier));
    InventoryResult result;
    if (!items.empty())
    {
        result = bot->CanEquipItem(targetEquipSlot, dest, items.front(), true, false);
    }
    else
    {
        result = RandomPlayerbotMgr::CanEquipUnseenItem(bot, targetEquipSlot, dest, itemProto->ItemId);
    }

    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        (result == EQUIP_ERR_ITEMS_CANT_BE_SWAPPED || result == EQUIP_ERR_INVENTORY_FULL) &&
        itemProto->InventoryType == INVTYPE_2HWEAPON &&
        bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND) != nullptr)
    {
        bool const uniqueOk = !items.empty()
            ? (!items.front()->HasTemporaryLoot() &&
               !items.front()->IsBindedNotWith(bot) &&
               bot->CanEquipUniqueItem(items.front(), EQUIPMENT_SLOT_MAINHAND) == EQUIP_ERR_OK)
            : (bot->CanEquipUniqueItem(itemProto, EQUIPMENT_SLOT_MAINHAND) == EQUIP_ERR_OK);
        if (uniqueOk)
        {
            dest = ((INVENTORY_SLOT_BAG_0 << 8) | EQUIPMENT_SLOT_MAINHAND);
            result = EQUIP_ERR_OK;
        }
    }

    // Allow active shield-using specs (e.g. Warrior/Paladin switched to +protection while holding a 2H)
    // to evaluate shields as real equip upgrades so they can buy/roll/equip them cleanly.
    if (result == EQUIP_ERR_CANT_EQUIP_WITH_TWOHANDED &&
        itemProto->InventoryType == INVTYPE_SHIELD &&
        IsReserveTankClass(bot) &&
        sRandomItemMgr.ShouldEquipWeaponForPlayer(bot, sRandomItemMgr.GetPlayerSpecId(bot), itemProto))
    {
        bool const uniqueOk = !items.empty()
            ? (!items.front()->HasTemporaryLoot() &&
               !items.front()->IsBindedNotWith(bot) &&
               bot->CanEquipUniqueItem(items.front(), EQUIPMENT_SLOT_OFFHAND) == EQUIP_ERR_OK)
            : (bot->CanEquipUniqueItem(itemProto, EQUIPMENT_SLOT_OFFHAND) == EQUIP_ERR_OK);
        if (uniqueOk)
        {
            dest = ((INVENTORY_SLOT_BAG_0 << 8) | EQUIPMENT_SLOT_OFFHAND);
            result = EQUIP_ERR_OK;
        }
    }

    if (result != EQUIP_ERR_OK)
        return ItemUsage::ITEM_USAGE_NONE;

    // For dual-slot items (rings, trinkets, dual-wield 1H), evaluate against the weaker occupied slot rather than always slot 1.
    if (itemProto->InventoryType == INVTYPE_FINGER ||
        itemProto->InventoryType == INVTYPE_TRINKET ||
        (itemProto->InventoryType == INVTYPE_WEAPON && bot->CanDualWield()))
    {
        uint8 const defaultSlot = dest & 255;
        uint8 const bestSlot = SelectBestDualEquipSlot(bot, itemProto, defaultSlot, ignoreRaidResistance);
        if (bestSlot != defaultSlot)
            dest = ((INVENTORY_SLOT_BAG_0 << 8) | bestSlot);
    }

    if (itemProto->Class == ITEM_CLASS_QUIVER)
    {
        Item* equippedRangedWeapon = bot->GetWeaponForAttack(WeaponAttackType::RANGED_ATTACK, false, false);

        if (bot->getClass() == CLASS_HUNTER && equippedRangedWeapon)
        {
            ItemPrototype const* rangedWeaponItemProto = equippedRangedWeapon->GetProto();
            if (!rangedWeaponItemProto)
                return ItemUsage::ITEM_USAGE_NONE;

            bool isCorrectQuiverTypeForCurrentWeapon = false;

            if (itemProto->SubClass == ITEM_SUBCLASS_AMMO_POUCH)
            {
                if (rangedWeaponItemProto->SubClass == ItemSubclassWeapon::ITEM_SUBCLASS_WEAPON_GUN)
                {
                    isCorrectQuiverTypeForCurrentWeapon = true;
                }
            }
            else {
                if (rangedWeaponItemProto->SubClass == ItemSubclassWeapon::ITEM_SUBCLASS_WEAPON_BOW
                    || rangedWeaponItemProto->SubClass == ItemSubclassWeapon::ITEM_SUBCLASS_WEAPON_CROSSBOW)
                {
                    isCorrectQuiverTypeForCurrentWeapon = true;
                }
            }

            if (!isCorrectQuiverTypeForCurrentWeapon)
                return ItemUsage::ITEM_USAGE_NONE;

            if (equippedQuivers.empty())
                return ItemUsage::ITEM_USAGE_EQUIP;

            for (auto quiver : equippedQuivers)
            {
                if (quiver->GetProto()->ItemLevel < itemProto->ItemLevel)
                {
                    return ItemUsage::ITEM_USAGE_EQUIP;
                }

                if (quiver->GetProto()->ItemLevel == itemProto->ItemLevel && quiver->GetProto()->Quality < itemProto->Quality)
                {
                    return ItemUsage::ITEM_USAGE_EQUIP;
                }

                //no need to check for quiver container slots size, higher ilvl/quality checks is enough
            }
        }

        return ItemUsage::ITEM_USAGE_NONE;
    }

    if (itemProto->Class == ITEM_CLASS_CONTAINER)
    {
        if (itemProto->SubClass != ITEM_SUBCLASS_CONTAINER)
            return ItemUsage::ITEM_USAGE_NONE; //Todo add logic for non-bag containers. We want to look at professions/class and only replace if non-bag is larger than bag.

        if (GetSmallestBagSize(bot) >= itemProto->ContainerSlots)
            return ItemUsage::ITEM_USAGE_NONE;

        return ItemUsage::ITEM_USAGE_EQUIP;
    }

    bool shouldEquip = false;

    // Weapon equip fix: auto-equip never puts a Fishing Pole into a combat slot (FishAction equips poles directly
    // while actively fishing). Keep poles in the bags of bots that can fish.
    if (itemProto->Class == ITEM_CLASS_WEAPON && itemProto->SubClass == ITEM_SUBCLASS_WEAPON_FISHING_POLE)
        return ai->HasSkill(SKILL_FISHING) ? ItemUsage::ITEM_USAGE_KEEP : ItemUsage::ITEM_USAGE_NONE;

    if (sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        if (itemProto->Class == ITEM_CLASS_WEAPON &&
            itemProto->SubClass == ITEM_SUBCLASS_WEAPON_MISC &&
            !MustEquipForQuest(itemProto, bot))
            return ItemUsage::ITEM_USAGE_NONE;

        if (IsZeroStatNoveltyHoldable(itemProto, itemQualifier.GetRandomPropertyId()) &&
            !MustEquipForQuest(itemProto, bot))
            return ItemUsage::ITEM_USAGE_NONE;
    }

    uint32 specId = sRandomItemMgr.GetPlayerSpecId(bot);

    auto isAllowedForSpec = [&](ItemPrototype const* proto) -> bool {
        if (proto->Class == ITEM_CLASS_WEAPON)
            return sRandomItemMgr.ShouldEquipWeaponForPlayer(bot, specId, proto);

        if (proto->Class == ITEM_CLASS_ARMOR)
        {
            if (proto->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD ||
                (proto->SubClass == ITEM_SUBCLASS_ARMOR_MISC && proto->InventoryType == INVTYPE_HOLDABLE))
                return sRandomItemMgr.ShouldEquipWeaponForPlayer(bot, specId, proto);

            switch (proto->InventoryType)
            {
                case INVTYPE_HEAD:
                case INVTYPE_SHOULDERS:
                case INVTYPE_CHEST:
                case INVTYPE_ROBE:
                case INVTYPE_WAIST:
                case INVTYPE_LEGS:
                case INVTYPE_FEET:
                case INVTYPE_WRISTS:
                case INVTYPE_HANDS:
                case INVTYPE_RELIC:
                    return sRandomItemMgr.ShouldEquipArmorForSpec(bot->getClass(), specId, proto);
                default:
                    return true;
            }
        }

        return true;
    };

    uint32 statWeight = sRandomItemMgr.ItemStatWeight(bot, itemQualifier);
    if (statWeight)
        shouldEquip = true;

    bool newAllowedForSpec = isAllowedForSpec(itemProto);
    if (!newAllowedForSpec)
        shouldEquip = false;

    SpellSchools const activeRaidResSchool = (!ignoreRaidResistance && sPlayerbotAIConfig.endgameEconomyAndResistance)
        ? GetActiveRaidResistanceSchool(bot)
        : SPELL_SCHOOL_NORMAL;
    bool const onyxiaCloakRequired = (!ignoreRaidResistance && sPlayerbotAIConfig.endgameEconomyAndResistance)
        ? IsOnyxiaCloakRequired(bot)
        : false;

    if (activeRaidResSchool != SPELL_SCHOOL_NORMAL && newAllowedForSpec && IsRaidResistanceEligibleInvType(itemProto->InventoryType))
    {
        ItemResistanceValues const newResVals = RandomItemMgr::GetItemResistances(itemProto, itemQualifier.GetRandomPropertyId(), itemQualifier.GetEnchantId());
        uint32 const resBonus = GetRaidResistanceEquipBonus(RandomItemMgr::GetSchoolResistance(newResVals, activeRaidResSchool));
        if (resBonus)
        {
            statWeight += resBonus;
            shouldEquip = true;
        }
    }

    if (onyxiaCloakRequired && itemProto->ItemId == 15138)
        shouldEquip = true;

    Item* oldItem = bot->GetItemByPos(dest);
    uint8 slot = dest & 255;

    // Weapon equip fix: a Fishing Pole in the main hand counts as an empty slot for any real weapon.
    if (oldItem && oldItem->GetProto()->Class == ITEM_CLASS_WEAPON && oldItem->GetProto()->SubClass == ITEM_SUBCLASS_WEAPON_FISHING_POLE)
        oldItem = nullptr;

    if (oldItem && sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        ItemPrototype const* oldProtoCheck = oldItem->GetProto();
        if ((oldProtoCheck->Class == ITEM_CLASS_WEAPON &&
             oldProtoCheck->SubClass == ITEM_SUBCLASS_WEAPON_MISC &&
             !MustEquipForQuest(oldProtoCheck, bot)) ||
            (slot == EQUIPMENT_SLOT_OFFHAND &&
             IsZeroStatNoveltyHoldable(oldProtoCheck, oldItem->GetItemRandomPropertyId()) &&
             !MustEquipForQuest(oldProtoCheck, bot)))
        {
            oldItem = nullptr;
        }
    }

    if (sPlayerbotAIConfig.classicRaidMechanics &&
        bot->GetLevel() >= 60 &&
        bot->GetMapId() == 531 &&
        (bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_WARLOCK) &&
        itemProto->Class == ITEM_CLASS_WEAPON &&
        itemProto->SubClass == ITEM_SUBCLASS_WEAPON_WAND &&
        (itemProto->Damage[0].DamageType == SPELL_SCHOOL_FROST || itemProto->Damage[1].DamageType == SPELL_SCHOOL_FROST))
    {
        bool const oldIsFrostWand = oldItem && oldItem->GetProto() &&
            oldItem->GetProto()->Class == ITEM_CLASS_WEAPON &&
            oldItem->GetProto()->SubClass == ITEM_SUBCLASS_WEAPON_WAND &&
            (oldItem->GetProto()->Damage[0].DamageType == SPELL_SCHOOL_FROST ||
             oldItem->GetProto()->Damage[1].DamageType == SPELL_SCHOOL_FROST);
        if (!oldIsFrostWand)
        {
            auto isUnfrozenViscidus = [](Unit* u) -> bool
            {
                return u && u->GetEntry() == 15299 && u->IsAlive() && !u->HasAura(25937);
            };
            if (isUnfrozenViscidus(ai->GetUnit(AI_VALUE(ObjectGuid, "current target"))) ||
                isUnfrozenViscidus(ai->GetUnit(AI_VALUE(ObjectGuid, "tank target"))))
                return ItemUsage::ITEM_USAGE_EQUIP;
        }
    }

    ai->TellDebug(ai->GetMaster(), "Checking equip: " + chat->formatItem(itemProto) + " to " + chat->formatSlot(slot) + " vs " + (oldItem ? chat->formatItem(oldItem->GetProto()) : "empty"), "debug equip");



    // Warriors need any usable ranged/thrown weapon for pulling even when white vendor items have 0 statWeight.
    if (!oldItem && bot->getClass() == CLASS_WARRIOR && newAllowedForSpec &&
        itemProto->Class == ITEM_CLASS_WEAPON && itemProto->Quality >= ITEM_QUALITY_NORMAL &&
        (itemProto->SubClass == ITEM_SUBCLASS_WEAPON_THROWN ||
         itemProto->SubClass == ITEM_SUBCLASS_WEAPON_BOW ||
         itemProto->SubClass == ITEM_SUBCLASS_WEAPON_CROSSBOW ||
         itemProto->SubClass == ITEM_SUBCLASS_WEAPON_GUN))
    {
        shouldEquip = true;
    }

    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        !oldItem &&
        slot == EQUIPMENT_SLOT_MAINHAND &&
        newAllowedForSpec &&
        IsRealCombatMainhand(itemProto) &&
        itemProto->Quality >= ITEM_QUALITY_NORMAL)
    {
        shouldEquip = true;
    }

    if (!oldItem &&
        slot == EQUIPMENT_SLOT_OFFHAND &&
        newAllowedForSpec &&
        IsUsableTankShieldProto(bot, itemProto))
    {
        shouldEquip = true;
    }

    //No item equiped
    if (!oldItem)
    {
        if (shouldEquip)
            return ItemUsage::ITEM_USAGE_EQUIP;

        // Level 15+ bots skip zero-stat / off-class armor clutter in empty main armor slots.
        if (bot->GetLevel() >= 15 && !newAllowedForSpec && itemProto->Class == ITEM_CLASS_ARMOR)
        {
            switch (itemProto->InventoryType)
            {
            case INVTYPE_HEAD:
            case INVTYPE_SHOULDERS:
            case INVTYPE_CHEST:
            case INVTYPE_ROBE:
            case INVTYPE_WAIST:
            case INVTYPE_LEGS:
            case INVTYPE_FEET:
            case INVTYPE_WRISTS:
            case INVTYPE_HANDS:
                return ItemUsage::ITEM_USAGE_NONE;
            default:
                break;
            }
        }

        return ItemUsage::ITEM_USAGE_BAD_EQUIP;
    }

    const ItemPrototype* oldItemProto = oldItem->GetProto();

    if (onyxiaCloakRequired)
    {
        if (itemProto->ItemId == 15138 && oldItemProto->ItemId != 15138)
        {
            Item* newCloakItem = CurrentItem(itemProto, bot);
            bool const newCloakBroken = newCloakItem && newCloakItem->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0 && newCloakItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0;
            bool const oldCloakBroken = oldItem->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0 && oldItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0;
            return (newCloakBroken && !oldCloakBroken) ? ItemUsage::ITEM_USAGE_BROKEN_EQUIP : ItemUsage::ITEM_USAGE_EQUIP;
        }
        if (oldItemProto->ItemId == 15138 && itemProto->ItemId != 15138)
            return ItemUsage::ITEM_USAGE_NONE;
    }

    if(MustEquipForQuest(itemProto, bot) && !MustEquipForQuest(oldItemProto, bot))
        return ItemUsage::ITEM_USAGE_EQUIP;

    if (MustEquipForQuest(oldItemProto, bot))
        return ItemUsage::ITEM_USAGE_KEEP;

    if (itemProto->Class == ITEM_CLASS_ARMOR && itemProto->InventoryType == INVTYPE_TABARD)
    {
        uint32 currentStacks = CurrentStacks(ai, itemProto);

        if (currentStacks > 0)
        {
            if (itemProto->ItemId != oldItemProto->ItemId && urand(1, 100) <= 10) //Not equiped. Random 10% equip it.
                return ItemUsage::ITEM_USAGE_EQUIP;

            return ItemUsage::ITEM_USAGE_KEEP;
        }

        return ItemUsage::ITEM_USAGE_EQUIP; //Do not have it yet. Buy/get it.
    }

    if (AI_VALUE2_EXISTS(ForceItemUsage, "force item usage", oldItemProto->ItemId, ForceItemUsage::FORCE_USAGE_NONE) == ForceItemUsage::FORCE_USAGE_EQUIP) //Current equip is forced. Do not unequip.
    {
        if (AI_VALUE2_EXISTS(ForceItemUsage, "force item usage", itemProto->ItemId, ForceItemUsage::FORCE_USAGE_NONE) == ForceItemUsage::FORCE_USAGE_EQUIP)
            return ItemUsage::ITEM_USAGE_KEEP;
        else
            return ItemUsage::ITEM_USAGE_NONE;
    }

    uint32 oldStatWeight = sRandomItemMgr.ItemStatWeight(bot, oldItem);
    if (activeRaidResSchool != SPELL_SCHOOL_NORMAL && IsRaidResistanceEligibleInvType(oldItemProto->InventoryType))
    {
        ItemResistanceValues const oldResVals = RandomItemMgr::GetItemResistances(oldItemProto, oldItem->GetItemRandomPropertyId(), oldItem->GetEnchantmentId(PERM_ENCHANTMENT_SLOT));
        oldStatWeight += GetRaidResistanceEquipBonus(RandomItemMgr::GetSchoolResistance(oldResVals, activeRaidResSchool));
    }
    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        itemProto->InventoryType == INVTYPE_2HWEAPON &&
        slot == EQUIPMENT_SLOT_MAINHAND)
    {
        Item* curOh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
        if (curOh && !IsZeroStatNoveltyHoldable(curOh->GetProto(), curOh->GetItemRandomPropertyId()))
        {
            uint64 const combined = static_cast<uint64>(oldStatWeight) + sRandomItemMgr.ItemStatWeight(bot, curOh);
            oldStatWeight = combined > UINT32_MAX ? UINT32_MAX : static_cast<uint32>(combined);
        }
    }
    bool oldAllowedForSpec = isAllowedForSpec(oldItemProto);

    // Weapon equip fix: an off-spec weapon may replace junk / off-spec / badly outleveled gear (as BAD_EQUIP, so loot
    // rolls still respect RollBadItemsWithPlayer), but never a real spec weapon of similar level.
    if (itemProto->Class == ITEM_CLASS_WEAPON && !newAllowedForSpec)
    {
        if (itemProto->ItemId == oldItemProto->ItemId)
            return ItemUsage::ITEM_USAGE_NONE;

        if (itemProto->SubClass == ITEM_SUBCLASS_WEAPON_THROWN &&
            oldItemProto->IsRangedWeapon() &&
            oldItemProto->SubClass != ITEM_SUBCLASS_WEAPON_THROWN)
            return ItemUsage::ITEM_USAGE_NONE;

        bool offSpecBetter;
        if (oldStatWeight)
            offSpecBetter = statWeight > oldStatWeight;
        else if (itemProto->ItemLevel != oldItemProto->ItemLevel)
            offSpecBetter = itemProto->ItemLevel > oldItemProto->ItemLevel;
        else
            offSpecBetter = itemProto->Quality > oldItemProto->Quality;

        // Spec-allowed shields / holdables are never replaced by off-spec weapons; spec weapons only when outleveled by 10+.
        // Active Warrior/Paladin tanks holding a usable 1H with a shield available never swap to an off-spec 2H.
        bool const protKeepOneHand = itemProto->InventoryType == INVTYPE_2HWEAPON &&
            IsReserveTankClass(bot) &&
            PlayerbotAI::IsTank(bot) &&
            oldAllowedForSpec &&
            FindBestReserveTankShield(bot, true, true) != nullptr;
        bool oldIsRealSpecGear = protKeepOneHand || (oldAllowedForSpec &&
            (oldItemProto->Class != ITEM_CLASS_WEAPON || itemProto->ItemLevel <= oldItemProto->ItemLevel + 10));

        if (!offSpecBetter || oldIsRealSpecGear)
            return ItemUsage::ITEM_USAGE_NONE;

        Item* newItem = CurrentItem(itemProto, bot);
        if (newItem && newItem->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0 && newItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0)
            return ItemUsage::ITEM_USAGE_NONE;

        return ItemUsage::ITEM_USAGE_BAD_EQUIP;
    }

    if (!newAllowedForSpec)
    {
        shouldEquip = false;
    }
    else if (statWeight && oldStatWeight)
    {
        shouldEquip = statWeight >= oldStatWeight;
    }
    else if (statWeight && !oldStatWeight)
    {
        shouldEquip = true;
    }
    else
    {
        shouldEquip = itemProto->Quality >= oldItemProto->Quality && itemProto->ItemLevel > oldItemProto->ItemLevel;
    }

    if (AI_VALUE2_EXISTS(ForceItemUsage, "force item usage", itemProto->ItemId, ForceItemUsage::FORCE_USAGE_NONE) == ForceItemUsage::FORCE_USAGE_EQUIP) //New item is forced. Always equip it.
        return ItemUsage::ITEM_USAGE_EQUIP;

    bool existingShouldEquip = oldAllowedForSpec;
    if (oldItemProto->Class == ITEM_CLASS_WEAPON && !oldStatWeight)
        existingShouldEquip = false;
    if (oldItemProto->Class == ITEM_CLASS_ARMOR && !oldStatWeight)
        existingShouldEquip = false;

    //Compare items based on item level, quality.
    bool isBetter = false;
    if (statWeight > oldStatWeight)
        isBetter = true;
    else if (statWeight == oldStatWeight && itemProto->Quality > oldItemProto->Quality)
        isBetter = true;
    else if (statWeight == oldStatWeight && itemProto->Quality == oldItemProto->Quality && itemProto->ItemLevel > oldItemProto->ItemLevel)
        isBetter = true;

    // Allow lvl 40+ Plate wearers (Warrior, Prot/Ret Paladin) to upgrade non-Plate armor into Plate.
    // Weapon equip fix: finally found a spec-preferred weapon while holding an off-spec one - switch as long as it is
    // level-appropriate (within 5 item levels), so a lvl 19 doesn't trade an iLvl 19 1H for a lvl 1 white 2H.
    if (itemProto->Class == ITEM_CLASS_WEAPON && newAllowedForSpec && !oldAllowedForSpec &&
        oldItemProto->Class == ITEM_CLASS_WEAPON && itemProto->ItemLevel + 5 >= oldItemProto->ItemLevel &&
        (statWeight || !oldStatWeight))
    {
        shouldEquip = true;
        isBetter = true;
    }
    bool const isPlateTank = bot->GetLevel() >= 40 &&
        ((bot->getClass() == CLASS_WARRIOR && specId == 3) ||
         (bot->getClass() == CLASS_PALADIN && specId == 5));
    bool const isPlateDps = bot->GetLevel() >= 40 &&
        ((bot->getClass() == CLASS_WARRIOR && specId != 3) ||
         (bot->getClass() == CLASS_PALADIN && specId == 6));
    if (newAllowedForSpec &&
        itemProto->Class == ITEM_CLASS_ARMOR && itemProto->SubClass == ITEM_SUBCLASS_ARMOR_PLATE &&
        oldItemProto->Class == ITEM_CLASS_ARMOR && oldItemProto->SubClass < ITEM_SUBCLASS_ARMOR_PLATE)
    {
        // Prot tanks always transition into Plate >= 40; DPS Plate wearers only auto-swap to Plate when not downgrading stats.
        if (isPlateTank && (statWeight > 0 || (oldStatWeight == 0 && itemProto->ItemLevel >= oldItemProto->ItemLevel)))
        {
            shouldEquip = true;
            isBetter = true;
        }
        else if (isPlateDps && ((statWeight > 0 && statWeight >= oldStatWeight) || (oldStatWeight == 0 && itemProto->ItemLevel >= oldItemProto->ItemLevel)))
        {
            shouldEquip = true;
            isBetter = true;
        }
    }

    // Allow shield-using specs to replace a non-shield offhand weapon with a shield.
    if (itemProto->Class == ITEM_CLASS_ARMOR && itemProto->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD &&
        newAllowedForSpec && oldItemProto->Class == ITEM_CLASS_WEAPON)
    {
        shouldEquip = true;
        isBetter = true;
        existingShouldEquip = false;
    }

    Item* item = CurrentItem(itemProto, bot);
    bool itemIsBroken = item && item->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0 && item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0;
    bool oldItemIsBroken = oldItem->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0 && oldItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0;
    if (itemProto->ItemId != oldItemProto->ItemId && (shouldEquip || !existingShouldEquip) && isBetter)
    {
        switch (itemProto->Class)
        {
        case ITEM_CLASS_ARMOR:
            // When shouldEquip is true, newAllowedForSpec and statWeight > oldStatWeight are already verified,
            // allowing Classic cross-armor upgrades (e.g., Holy Paladin Plate->Cloth, Fury Warrior Plate->Mail/Leather).
            if (shouldEquip || oldItemProto->Class != ITEM_CLASS_ARMOR || oldItemProto->SubClass <= itemProto->SubClass || itemProto->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD) {
                if (itemIsBroken && !oldItemIsBroken)
                    return ItemUsage::ITEM_USAGE_BROKEN_EQUIP;
                else
                    if (shouldEquip)
                        return ItemUsage::ITEM_USAGE_EQUIP;
                    else
                        return ItemUsage::ITEM_USAGE_BAD_EQUIP;
            }
            break;
        default:
            if (itemIsBroken && !oldItemIsBroken)
                return ItemUsage::ITEM_USAGE_BROKEN_EQUIP;
            else
                if (shouldEquip)
                    return ItemUsage::ITEM_USAGE_EQUIP;
                else
                    return ItemUsage::ITEM_USAGE_BAD_EQUIP;
        }
    }
    //Item is not better but current item is broken and new one is not.
    if (oldItemIsBroken && !itemIsBroken)
        return ItemUsage::ITEM_USAGE_EQUIP;

    return ItemUsage::ITEM_USAGE_NONE;
}

//Return smaltest bag size equipped
uint32 ItemUsageValue::GetSmallestBagSize(Player* bot)
{
    uint8 curSlot = 0;
    uint32 curSlots = 0;
    for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        const Bag* const pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
        if (pBag)
        {
            const ItemPrototype* proto = pBag->GetProto();
            if (!proto || proto->Class != ITEM_CLASS_CONTAINER || proto->SubClass != ITEM_SUBCLASS_CONTAINER)
                continue;

            if (curSlot > 0 && curSlots <= pBag->GetBagSize())
                continue;

            curSlot = pBag->GetSlot();
            curSlots = pBag->GetBagSize();
        }
        else
            return 0;
    }

    return curSlot > 0 ? curSlots : UINT32_MAX;
}

std::string ItemUsageValue::ReasonForNeed(ItemUsage usage, ItemQualifier qualifier, uint32 count, Player* bot)
{
    std::map<std::string, std::string> placeholders;
    placeholders["%item"] = ChatHelper::formatItem(qualifier);

    switch (usage)
    {
    case ItemUsage::ITEM_USAGE_EQUIP:
    {
        if (!qualifier || !bot)
            return BOT_TEXT2("for equiping as upgrade.", placeholders);

        Item* currentItem = ItemUsageValue::CurrentItemInSlot(qualifier.GetProto(), bot);
        if (!currentItem)
            return BOT_TEXT2("for equiping as upgrade because the slot is empty.", placeholders);

        placeholders["%current"] = ChatHelper::formatItem(currentItem);

        if (currentItem->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0 && currentItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0)
            return BOT_TEXT2("for equiping as a replacement of %current because it is broken.", placeholders);

        uint32 currentStatWeight = sRandomItemMgr.ItemStatWeight(bot, currentItem);
        uint32 newStatWeight = sRandomItemMgr.ItemStatWeight(bot, qualifier);
        placeholders["%cPower"] = std::to_string(currentStatWeight);
        placeholders["%nPower"] = std::to_string(newStatWeight);
        if (newStatWeight && currentStatWeight)
            return BOT_TEXT2("for equiping as a replacement of %current (%cPower) because it is stronger (%nPower).", placeholders);

        return BOT_TEXT2("for equiping as a replacement of %current because it has a higher level or quality.", placeholders);     
    }
    case ItemUsage::ITEM_USAGE_BAD_EQUIP:
        return BOT_TEXT2("for equiping until I can find something better.", placeholders);
    case ItemUsage::ITEM_USAGE_USE:
        return BOT_TEXT2("to use it when I need it.", placeholders);
    case ItemUsage::ITEM_USAGE_SKILL:
    case ItemUsage::ITEM_USAGE_DISENCHANT:
        return BOT_TEXT2("to use it for my profession.", placeholders);
    case ItemUsage::ITEM_USAGE_AMMO:
        return BOT_TEXT2("to use as ammo.", placeholders);
    case ItemUsage::ITEM_USAGE_QUEST:
        return BOT_TEXT2("to complete an objective for a quest.", placeholders);
    case ItemUsage::ITEM_USAGE_AH:
        if (!qualifier)
            return BOT_TEXT2("to repost on AH.", placeholders);

        placeholders["%price_min"] = ChatHelper::formatMoney(ItemUsageValue::GetBotSellPrice(qualifier.GetProto(), bot) * 0.75 * count);
        placeholders["%price_max"] = ChatHelper::formatMoney(ItemUsageValue::GetBotSellPrice(qualifier.GetProto(), bot) * count);
        return BOT_TEXT2("to repost on AH for %price_min to %price_max.", placeholders);
    case ItemUsage::ITEM_USAGE_VENDOR:
        if (!qualifier)
            return BOT_TEXT2("to sell to a vendor.", placeholders);

        placeholders["%price"] = ChatHelper::formatMoney(qualifier.GetProto()->SellPrice * count);
        return BOT_TEXT2("to sell to a vendor for %price.", placeholders);
    case ItemUsage::ITEM_USAGE_FORCE_NEED:
    case ItemUsage::ITEM_USAGE_FORCE_GREED:
        return BOT_TEXT2("because I was told to get this item.", placeholders);
    case ItemUsage::ITEM_USAGE_BANK:
        return BOT_TEXT2("to bank for future use.", placeholders);
    }

    return "";
}

uint32 ItemUsageValue::GetAhDepositCost(ItemPrototype const* proto, uint32 count)
{
    uint32 time;
    time = 8 * HOUR;

    float deposit = float(proto->SellPrice * count * (time / MIN_AUCTION_TIME));

    if (sPlayerbotAIConfig.professionProgressionFixes)
        deposit = deposit * 5.0f / 100.0f; // AuctionHouse.dbc faction depositPercent = 5 (20% for 8h)
    else
        deposit = deposit * 15 * 3.0f / 100.0f;

    float min_deposit = float(sWorld.getConfig(CONFIG_UINT32_AUCTION_DEPOSIT_MIN));

    if (deposit < min_deposit)
        deposit = min_deposit;

    deposit *= sWorld.getConfig(CONFIG_FLOAT_RATE_AUCTION_DEPOSIT);

    return deposit;
}

uint32 ItemUsageValue::ItemCreatedFrom(uint32 wantItemId)
{
    switch (wantItemId) {
    case 38631: //Runebladed Sword 
        return 38607; //Battle-worn Sword
    default:
        return 0;
    }

    return 0;
}

bool ItemUsageValue::IsNeededForQuest(Player* player, uint32 itemId, bool ignoreInventory)
{
    if (!itemId)
        return false;

    for (uint8 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 entry = player->GetQuestSlotQuestId(slot);
        Quest const* quest = sObjectMgr.GetQuestTemplate(entry);
        if (!quest)
            continue;

        QuestStatusData& qData = player->getQuestStatusMap()[quest->GetQuestId()];
        if (qData.m_status != QUEST_STATUS_INCOMPLETE)
            continue;

        for (int i = 0; i < 4; i++)
        {
            if (!quest->ReqItemCount[i])
                continue;

            if (quest->ReqItemId[i] != itemId && ItemCreatedFrom(quest->ReqItemId[i]) != itemId)
                continue;

            if (!ignoreInventory && player->GetItemCount(itemId, false) >= quest->ReqItemCount[i])
                continue;

            return true;
        }
    }

    return false;
}

bool ItemUsageValue::IsItemNeededForSkill(ItemPrototype const* proto)
{
    switch (proto->ItemId)
    {
    case 2901: //Mining pick
        return ai->HasSkill(SKILL_MINING);
    case 5956: //Blacksmith Hammer
        return ai->HasSkill(SKILL_BLACKSMITHING) || ai->HasSkill(SKILL_ENGINEERING);
    case 6219: //Arclight Spanner
        return ai->HasSkill(SKILL_ENGINEERING);
    case 6217: //Copper rod (needed to craft Runed Copper Rod 6218)
        return sPlayerbotAIConfig.professionProgressionFixes && ai->HasSkill(SKILL_ENCHANTING) && !bot->HasItemCount(6218, 1);
    case 6218: //Runed copper rod
        return ai->HasSkill(SKILL_ENCHANTING);
    case 6339: //Runed silver rod
        return ai->HasSkill(SKILL_ENCHANTING);
    case 11130: //Runed golden rod
        return ai->HasSkill(SKILL_ENCHANTING);
    case 11145: //Runed truesilver rod
        return ai->HasSkill(SKILL_ENCHANTING);
    case 16207: //Runed Arcanite Rod
        return ai->HasSkill(SKILL_ENCHANTING);
    case 7005: //Skinning Knife
        return ai->HasSkill(SKILL_SKINNING);
    case 4471: //Flint and Tinder
        return ai->HasSkill(SKILL_COOKING) && !(sPlayerbotAIConfig.livingEconomyOverhaul && ai->HasCheat(BotCheatMask::item));
    case 4470: //Simple Wood
        return ai->HasSkill(SKILL_COOKING) && !(sPlayerbotAIConfig.livingEconomyOverhaul && ai->HasCheat(BotCheatMask::item));
    case 6256: //Fishing Rod
        return ai->HasSkill(SKILL_FISHING);
    case 15846: //Salt Shaker
        return sPlayerbotAIConfig.endgameEconomyAndResistance && ai->HasSkill(SKILL_LEATHERWORKING) && bot->GetSkillValue(SKILL_LEATHERWORKING) >= 250;
    }

    return false;
}


bool ItemUsageValue::IsItemUsefulForSkill(ItemPrototype const* proto)
{
    switch (proto->Class)
    {
    case ITEM_CLASS_TRADE_GOODS:
    case ITEM_CLASS_MISC:
    case ITEM_CLASS_REAGENT:
    {
        if (ai->HasSkill(SKILL_TAILORING) && IsItemUsedBySkill(proto, SKILL_TAILORING))
            return true;
        if (ai->HasSkill(SKILL_LEATHERWORKING) && IsItemUsedBySkill(proto, SKILL_LEATHERWORKING))
            return true;
        if (ai->HasSkill(SKILL_ENGINEERING) && IsItemUsedBySkill(proto, SKILL_ENGINEERING))
            return true;
        if (ai->HasSkill(SKILL_BLACKSMITHING) && IsItemUsedBySkill(proto, SKILL_BLACKSMITHING))
            return true;
        if (ai->HasSkill(SKILL_ALCHEMY) && IsItemUsedBySkill(proto, SKILL_ALCHEMY))
            return true;
        if (ai->HasSkill(SKILL_ENCHANTING) && IsItemUsedBySkill(proto, SKILL_ENCHANTING))
            return true;
        if (ai->HasSkill(SKILL_FISHING) && IsItemUsedBySkill(proto, SKILL_FISHING))
            return true;
        if (ai->HasSkill(SKILL_FIRST_AID) && IsItemUsedBySkill(proto, SKILL_FIRST_AID))
            return true;
        if (ai->HasSkill(SKILL_COOKING) && IsItemUsedBySkill(proto, SKILL_COOKING))
            return true;
        if (ai->HasSkill(SKILL_MINING) &&
            (
                IsItemUsedBySkill(proto, SKILL_MINING)// ||
                //IsItemUsedBySkill(proto, SKILL_BLACKSMITHING) ||
                //IsItemUsedBySkill(proto, SKILL_ENGINEERING)
                ))
            return true;
        if (ai->HasSkill(SKILL_SKINNING) &&
            (IsItemUsedBySkill(proto, SKILL_SKINNING)))// || IsItemUsedBySkill(proto, SKILL_LEATHERWORKING)))
            return true;
        if (ai->HasSkill(SKILL_HERBALISM) &&
            (IsItemUsedBySkill(proto, SKILL_HERBALISM)))// || IsItemUsedBySkill(proto, SKILL_ALCHEMY)))
            return true;
        break;
    }
    case ITEM_CLASS_RECIPE:
    {
        if (bot->HasSpell(GetRecipeSpell(proto)))
            break;

        switch (proto->SubClass)
        {
        case ITEM_SUBCLASS_LEATHERWORKING_PATTERN:
            return ai->HasSkill(SKILL_LEATHERWORKING);
        case ITEM_SUBCLASS_TAILORING_PATTERN:
            return ai->HasSkill(SKILL_TAILORING);
        case ITEM_SUBCLASS_ENGINEERING_SCHEMATIC:
            return ai->HasSkill(SKILL_ENGINEERING);
        case ITEM_SUBCLASS_BLACKSMITHING:
            return ai->HasSkill(SKILL_BLACKSMITHING);
        case ITEM_SUBCLASS_COOKING_RECIPE:
            return ai->HasSkill(SKILL_COOKING);
        case ITEM_SUBCLASS_ALCHEMY_RECIPE:
            return ai->HasSkill(SKILL_ALCHEMY);
        case ITEM_SUBCLASS_FIRST_AID_MANUAL:
            return ai->HasSkill(SKILL_FIRST_AID);
        case ITEM_SUBCLASS_ENCHANTING_FORMULA:
            return ai->HasSkill(SKILL_ENCHANTING);
        case ITEM_SUBCLASS_FISHING_MANUAL:
            return ai->HasSkill(SKILL_FISHING);
        }
    }
    }
    return false;
}

bool ItemUsageValue::IsItemNeededForUsefullCraft(ItemPrototype const* proto, bool checkAllReagents, bool* outUsedByNonFirstAid)
{
    if (outUsedByNonFirstAid)
        *outUsedByNonFirstAid = false;

    std::vector<uint32> spellIds = AI_VALUE(std::vector<uint32>, "craft spells");
    bool const livingEco = sPlayerbotAIConfig.livingEconomyOverhaul;
    bool const limitFirstAidCloth = livingEco &&
        IsVanillaCloth(proto->ItemId) && !ai->HasSkill(SKILL_TAILORING);
    bool const skipPureMinerSmelt = livingEco && IsPureMiner(ai);
    bool const skipCheatCampfire = livingEco && ai->HasCheat(BotCheatMask::item);
    bool const isUnlimitedVendor = livingEco && IsUnlimitedVendorItem(proto);
    bool foundFirstAidMatch = false;

    for (uint32 spellId : spellIds)
    {
        if (skipCheatCampfire && spellId == 818)
            continue;

        if (skipPureMinerSmelt && IsMiningSmeltSpell(spellId))
            continue;

        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);

        if (!pSpellInfo)
            continue;

        bool const requirePartnerReagents = checkAllReagents || (isUnlimitedVendor && IsCookingSpell(spellId));

        bool isReagentFor = false;
        bool hasOtherReagents = true;

        for (uint8 i = 0; i < MAX_SPELL_REAGENTS; i++)
        {
            if (!pSpellInfo->ReagentCount[i] || pSpellInfo->Reagent[i] <= 0)
                continue;

            uint32 const reagentId = static_cast<uint32>(pSpellInfo->Reagent[i]);
            if (reagentId == proto->ItemId)
            {
                isReagentFor = true;
            }
            else if (requirePartnerReagents)
            {
                if (livingEco)
                {
                    if (ai->GetInventoryItemsCountWithId(reagentId) < pSpellInfo->ReagentCount[i])
                        hasOtherReagents = false;
                }
                else
                {
                    const ItemPrototype* reqProto = sObjectMgr.GetItemPrototype(reagentId);
                    if (!reqProto)
                    {
                        hasOtherReagents = false;
                        continue;
                    }

                    uint32 count = AI_VALUE2(uint32, "item count", reqProto->Name1);

                    if (count < pSpellInfo->ReagentCount[i])
                        hasOtherReagents = false;
                }
            }
        }

        if (!isReagentFor || !hasOtherReagents)
            continue;

        bool const isFirstAid = IsFirstAidSpell(spellId);
        if (limitFirstAidCloth && isFirstAid)
        {
            if (IsHealerClass(bot->getClass()))
                continue;

            uint32 const outItemId = pSpellInfo->EffectItemType[0];
            uint32 const heldBandages = outItemId ? bot->GetItemCount(outItemId, false) : 0u;
            uint32 const heldCloth = ai->GetInventoryItemsCountWithId(proto->ItemId);
            if (!ShouldCraftSpellValue::SpellGivesSkillUp(spellId, bot) ||
                heldBandages >= 5u ||
                heldCloth == 0u ||
                heldCloth > 2u)
                continue;
        }

        if (!AI_VALUE2(bool, "should craft spell", spellId))
            continue;

        if (!isFirstAid)
        {
            if (outUsedByNonFirstAid)
                *outUsedByNonFirstAid = true;
            return true;
        }

        if (outUsedByNonFirstAid && limitFirstAidCloth)
        {
            foundFirstAidMatch = true;
            continue;
        }

        return true;
    }

    if (foundFirstAidMatch)
        return true;

    if (!ai->HasFreeCraftingCheat() && ai->HasSkill(SKILL_ENCHANTING))
    {
        std::vector<uint32> enchantIds = AI_VALUE(std::vector<uint32>, "enchant spells");
        for (uint32 spellId : enchantIds)
        {
            const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
            if (!pSpellInfo)
                continue;

            bool isReagentFor = false;
            bool hasOtherReagents = true;
            for (uint8 i = 0; i < MAX_SPELL_REAGENTS; i++)
            {
                if (!pSpellInfo->ReagentCount[i] || !pSpellInfo->Reagent[i])
                    continue;

                if (pSpellInfo->Reagent[i] == proto->ItemId)
                    isReagentFor = true;
                else if (checkAllReagents)
                {
                    const ItemPrototype* reqProto = sObjectMgr.GetItemPrototype(pSpellInfo->Reagent[i]);
                    if (!reqProto || AI_VALUE2(uint32, "item count", reqProto->Name1) < pSpellInfo->ReagentCount[i])
                        hasOtherReagents = false;
                }
            }

            if (!isReagentFor || !hasOtherReagents)
                continue;

            if (ShouldCraftSpellValue::SpellGivesSkillUp(spellId, bot))
                return true;
        }
    }

    return false;
}

Item* ItemUsageValue::CurrentItem(ItemPrototype const* proto, Player* bot)
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();
    ChatHelper* chat = ai->GetChatHelper();
    Item* bestItem = nullptr;
    std::list<Item*> found = AI_VALUE2(std::list < Item*>, "inventory items", chat->formatItem(proto));

    for (auto item : found)
    {
        if (bestItem && item->GetUInt32Value(ITEM_FIELD_DURABILITY) < bestItem->GetUInt32Value(ITEM_FIELD_DURABILITY))
            continue;

        if (bestItem && item->GetCount() < bestItem->GetCount())
            continue;

        bestItem = item;
    }

    return bestItem;
}

Item* ItemUsageValue::CurrentItemInSlot(ItemPrototype const* proto, Player* bot)
{
    uint16 dest;

    InventoryResult result;
    result = RandomPlayerbotMgr::CanEquipUnseenItem(bot, NULL_SLOT, dest, proto->ItemId);

    if (result != EQUIP_ERR_OK)
        return nullptr;

    return bot->GetItemByPos(dest);    
}

float ItemUsageValue::CurrentStacks(PlayerbotAI* ai, ItemPrototype const* proto)
{
    uint32 maxStack = proto->GetMaxStackSize();

    AiObjectContext* context = ai->GetAiObjectContext();
    ChatHelper* chat = ai->GetChatHelper();

    std::list<Item*> found = AI_VALUE2(std::list<Item*>, "inventory items", chat->formatItem(proto));

    float itemCount = 0;

    for (auto stack : found)
    {
        itemCount += stack->GetCount();
    }

    return itemCount / maxStack;
}

float ItemUsageValue::BetterStacks(ItemPrototype const* proto, std::string itemType)
{
    std::list<Item*> items = AI_VALUE2(std::list<Item*>, "inventory items", itemType);

    float stacks = 0;

    for (auto& otherItem : items)
    {
        const ItemPrototype* otherProto = otherItem->GetProto();

        if (otherProto->Class != proto->Class || otherProto->SubClass != proto->SubClass)
            continue;

        if (otherProto->ItemLevel < proto->ItemLevel)
            continue;

        if (otherProto->ItemId == proto->ItemId)
            continue;

        stacks += CurrentStacks(ai, otherProto);
    }

    return stacks;
}


std::vector<uint32> ItemUsageValue::SpellsUsingItem(uint32 itemId, Player* bot)
{
    std::vector<uint32> retSpells;

    PlayerSpellMap const& spellMap = bot->GetSpellMap();

    for (auto& spell : spellMap)
    {
        uint32 spellId = spell.first;

        if (spell.second.state == PLAYERSPELL_REMOVED || spell.second.disabled || IsPassiveSpell(spellId))
            continue;

        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            continue;

        for (uint8 i = 0; i < MAX_SPELL_REAGENTS; i++)
            if (pSpellInfo->ReagentCount[i] > 0 && pSpellInfo->Reagent[i] == itemId)
                retSpells.push_back(spellId);
    }

    return retSpells;
}

bool ItemUsageValue::IsHpFoodOrDrink(ItemPrototype const* proto)
{
    if (proto->Class == ItemClass::ITEM_CLASS_CONSUMABLE
        && (proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_CONSUMABLE
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_FOOD
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_CONSUMABLE_OTHER))
    {
        for (auto spell : proto->Spells)
        {
            if (spell.SpellCategory == 11)
            {
                return true;
            }
        }
    }

    return false;
}

bool ItemUsageValue::IsManaFoodOrDrink(ItemPrototype const* proto)
{
    if (proto->Class == ItemClass::ITEM_CLASS_CONSUMABLE
        && (proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_CONSUMABLE
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_FOOD
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_CONSUMABLE_OTHER))
    {
        for (auto spell : proto->Spells)
        {
            if (spell.SpellCategory == 59)
            {
                return true;
            }
        }
    }

    return false;
}

bool ItemUsageValue::IsHealingPotion(ItemPrototype const* proto)
{
    if (proto->Class == ItemClass::ITEM_CLASS_CONSUMABLE &&
        (proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_CONSUMABLE
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_POTION
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_FLASK
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_CONSUMABLE_OTHER))
    {
        for (int j = 0; j < MAX_ITEM_PROTO_SPELLS; j++)
        {
            const SpellEntry* const spellInfo = sServerFacade.LookupSpellInfo(proto->Spells[j].SpellId);
            if (spellInfo)
                for (int i = 0; i < 3; i++)
                {
                    if (spellInfo->Effect[i] == SPELL_EFFECT_HEAL)
                        return true;
                }
        }
    }

    return false;
}

bool ItemUsageValue::IsManaPotion(ItemPrototype const* proto)
{
    if (proto->Class == ItemClass::ITEM_CLASS_CONSUMABLE &&
        (proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_CONSUMABLE
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_POTION
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_FLASK
            || proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_CONSUMABLE_OTHER))
    {
        for (int j = 0; j < MAX_ITEM_PROTO_SPELLS; j++)
        {
            const SpellEntry* const spellInfo = sServerFacade.LookupSpellInfo(proto->Spells[j].SpellId);
            if (spellInfo)
                for (int i = 0; i < 3; i++)
                {
                    if (spellInfo->Effect[i] == SPELL_EFFECT_ENERGIZE && spellInfo->EffectMiscValue[i] == POWER_MANA)
                        return true;
                }
        }
    }

    return false;
}

bool ItemUsageValue::IsBandage(ItemPrototype const* proto)
{
    if (proto->Class != ItemClass::ITEM_CLASS_CONSUMABLE)
        return false;

    return proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_BANDAGE ||
        (proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_FOOD && proto->Spells[0].SpellCategory == 150);
}

bool ItemUsageValue::IsAntiVenom(ItemPrototype const* proto)
{
    if (proto->Class == ItemClass::ITEM_CLASS_CONSUMABLE)
    {
        for (int j = 0; j < MAX_ITEM_PROTO_SPELLS; j++)
        {
            const SpellEntry* const spellInfo = sServerFacade.LookupSpellInfo(proto->Spells[j].SpellId);
            if (spellInfo)
            {
                for (int i = 0; i < 3; i++)
                {
                    if (spellInfo->Effect[i] == SPELL_EFFECT_DISPEL && spellInfo->EffectMiscValue[i] == DISPEL_POISON)
                        return true;
                }
            }
        }
    }

    return false;
}

bool ItemUsageValue::IsArmorKit(ItemPrototype const* proto)
{
    if (!proto)
        return false;

    switch (proto->ItemId)
    {
        case 2304:  // Light Armor Kit
        case 2313:  // Medium Armor Kit
        case 4265:  // Heavy Armor Kit
        case 8173:  // Thick Armor Kit
        case 15564: // Rugged Armor Kit
            return true;
        default:
            return false;
    }
}

bool ItemUsageValue::IsWeaponBuffConsumable(ItemPrototype const* proto, Player* bot)
{
    if (!proto || !bot)
        return false;

    // Classic Sharpening Stones, Weightstones, and Wizard/Mana Oils carry SPELL_EFFECT_ENCHANT_ITEM_TEMPORARY
    if (proto->Class != ITEM_CLASS_TRADE_GOODS && proto->Class != ITEM_CLASS_CONSUMABLE)
        return false;

    SpellEntry const* spellInfo = proto->Spells[0].SpellId ? sServerFacade.LookupSpellInfo(proto->Spells[0].SpellId) : nullptr;
    if (!spellInfo)
        return false;

    bool isTempWeaponEnchant = false;
    for (int i = 0; i < MAX_EFFECT_INDEX; ++i)
    {
        if (spellInfo->Effect[i] == SPELL_EFFECT_ENCHANT_ITEM_TEMPORARY)
        {
            isTempWeaponEnchant = true;
            break;
        }
    }
    if (!isTempWeaponEnchant)
        return false;

    // Exclude class-restricted rogue poisons (handled separately by class consumables)
    if ((proto->AllowableClass & CLASSMASK_ALL_PLAYABLE) != CLASSMASK_ALL_PLAYABLE)
        return false;

    bool const isOil = (proto->ItemId >= 20744 && proto->ItemId <= 20750);
    if (isOil)
    {
        if (!bot->HasMana() || bot->getClass() == CLASS_HUNTER)
            return false;
    }
    else
    {
        // Sharpening/Weightstones match UseConsumableAction: Warriors, Paladins, Hunters (skip cloth casters, Rogues with poisons, Shamans with imbues, Feral Druids)
        uint8 const cls = bot->getClass();
        if (cls == CLASS_MAGE || cls == CLASS_PRIEST || cls == CLASS_WARLOCK ||
            cls == CLASS_ROGUE || cls == CLASS_SHAMAN || cls == CLASS_DRUID)
            return false;
    }

    Item* mh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
    Item* oh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
    return (mh && mh->IsFitToSpellRequirements(spellInfo)) || (oh && oh->IsFitToSpellRequirements(spellInfo));
}

bool ItemUsageValue::IsUsefulElixirForBot(ItemPrototype const* proto, Player* bot)
{
    if (!proto || !bot || proto->Class != ITEM_CLASS_CONSUMABLE)
        return false;

    if (IsHpFoodOrDrink(proto) || IsManaFoodOrDrink(proto) || IsHealingPotion(proto) ||
        IsManaPotion(proto) || IsBandage(proto) || IsAntiVenom(proto) || IsArmorKit(proto))
        return false;

    // Skip scrolls, alcohol, flasks (below lvl 55), and combat-only protection/utility potions
    if (proto->SubClass == ITEM_SUBCLASS_SCROLL)
        return false;

    // Must be a crafted Alchemy consumable (prevents buying random vendor booze/novelties)
    if (GetAllReagentItemIdsForCraftingItem(proto).empty())
        return false;

    SpellEntry const* spellInfo = proto->Spells[0].SpellId ? sServerFacade.LookupSpellInfo(proto->Spells[0].SpellId) : nullptr;
    if (!spellInfo)
        return false;

    // Only long-duration buff elixirs (>= 5 minutes)
    if (GetSpellDuration(spellInfo) < 5 * MINUTE * IN_MILLISECONDS)
        return false;

    bool const isCaster = (bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_WARLOCK);
    bool const isMeleeOrHunter = !isCaster;

    bool hasUsefulAura = false;
    for (int i = 0; i < MAX_EFFECT_INDEX; ++i)
    {
        uint32 const aura = spellInfo->EffectApplyAuraName[i];
        if (aura == SPELL_AURA_SCHOOL_ABSORB)
            return false; // Skip protection potions

        switch (aura)
        {
            case SPELL_AURA_MOD_STAT:
            {
                int32 stat = spellInfo->EffectMiscValue[i];
                if (stat == -1 || stat == STAT_STAMINA)
                    hasUsefulAura = true;
                else if (isMeleeOrHunter && (stat == STAT_STRENGTH || stat == STAT_AGILITY))
                    hasUsefulAura = true;
                else if (bot->HasMana() && (stat == STAT_INTELLECT || stat == STAT_SPIRIT))
                    hasUsefulAura = true;
                break;
            }
            case SPELL_AURA_MOD_INCREASE_HEALTH:
            case SPELL_AURA_MOD_REGEN:
            case SPELL_AURA_MOD_HEALTH_REGEN_IN_COMBAT:
            case SPELL_AURA_PERIODIC_HEAL:
                hasUsefulAura = true;
                break;
            case SPELL_AURA_MOD_RESISTANCE:
                if (spellInfo->EffectMiscValue[i] == SPELL_SCHOOL_MASK_NORMAL)
                    hasUsefulAura = true; // Armor elixirs
                break;
            case SPELL_AURA_MOD_ATTACK_POWER:
            case SPELL_AURA_MOD_RANGED_ATTACK_POWER:
            case SPELL_AURA_MOD_CRIT_PERCENT:
                if (isMeleeOrHunter)
                    hasUsefulAura = true;
                break;
            case SPELL_AURA_MOD_DAMAGE_DONE:
            case SPELL_AURA_MOD_HEALING_DONE:
            case SPELL_AURA_MOD_POWER_REGEN:
            case SPELL_AURA_PERIODIC_ENERGIZE:
                if (bot->HasMana())
                    hasUsefulAura = true;
                break;
            default:
                break;
        }
    }

    return hasUsefulAura;
}

uint32 ItemUsageValue::GetRecipeSpell(ItemPrototype const* proto)
{

    if (proto->Spells[2].SpellId)
        return proto->Spells[2].SpellId;

    for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; i++)
    {
        if (proto->Spells[i].SpellId)
        {
            const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(proto->Spells[i].SpellId);

            if (!pSpellInfo)
                continue;

            for (int j = 0; j < MAX_EFFECT_INDEX; ++j)
            {
                if (pSpellInfo->Effect[j] == SPELL_EFFECT_LEARN_SPELL)
                {
                    if (pSpellInfo->EffectTriggerSpell[j])
                        return pSpellInfo->EffectTriggerSpell[j];
                }
            }
        }
    }
    return 0;
}

void ItemUsageValue::PopulateProfessionReagentIds()
{
    m_allReagentItemIdsForCraftingSkillsVector.clear();

    for (uint32 i = 0; i < sSkillLineStore.GetNumRows(); ++i)
    {
        SkillLineEntry const* skillInfo = sSkillLineStore.LookupEntry(i);
        if (!skillInfo)
            continue;

        if (skillInfo->categoryId == SKILL_CATEGORY_PROFESSION || skillInfo->categoryId == SKILL_CATEGORY_SECONDARY || skillInfo->id == SKILL_POISONS)
        {
            for (uint32 j = 0; j < sSkillLineAbilityStore.GetNumRows(); ++j)
            {
                SkillLineAbilityEntry const* skillLine = sSkillLineAbilityStore.LookupEntry(j);
                if (!skillLine)
                    continue;

                // wrong skill
                if (skillLine->skillId != skillInfo->id)
                    continue;

                SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(skillLine->spellId);
                if (spellInfo)
                {
                    bool isReagentFor = false;

                    for (uint8 i = 0; i < MAX_SPELL_REAGENTS; i++)
                    {
                        if (!spellInfo->ReagentCount[i] || !spellInfo->Reagent[i])
                            continue;

                        m_reagentItemIdsForCraftingSkills[skillLine->skillId].insert(spellInfo->Reagent[i]);
                        m_allReagentItemIdsForCraftingSkills.insert(spellInfo->Reagent[i]);
                        m_allReagentItemIdsForCraftingSkillsVector.push_back(spellInfo->Reagent[i]);
                    }
                }
            }
        }
    }
}

void ItemUsageValue::PopulateReagentItemIdsForCraftableItemIds()
{
    m_craftingReagentItemIdsForCraftableItem.clear();
    for (uint32 j = 0; j < sSkillLineAbilityStore.GetNumRows(); ++j)
    {
        SkillLineAbilityEntry const* skillLine = sSkillLineAbilityStore.LookupEntry(j);
        if (!skillLine)
            continue;

        SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(skillLine->spellId);
        if (spellInfo)
        {
            for (int i = 0; i < 3; ++i)
            {
                if (spellInfo->Effect[i] == SPELL_EFFECT_CREATE_ITEM)
                {
                    uint32 craftedItemId = spellInfo->EffectItemType[i];

                    if (craftedItemId)
                    {
                        for (uint32 x = 0; x < MAX_SPELL_REAGENTS; ++x)
                        {
                            if (spellInfo->Reagent[x] <= 0)
                            {
                                continue;
                            }

                            uint32 reagentItemId = spellInfo->Reagent[x];
                            uint32 reagentsRequiredCount = spellInfo->ReagentCount[x];
                            if (reagentItemId && ObjectMgr::GetItemPrototype(reagentItemId))
                            {
                                m_craftingReagentItemIdsForCraftableItem[craftedItemId].push_back({ reagentItemId , reagentsRequiredCount });
                            }
                        }
                    }
                }
            }
        }
    }
}

void ItemUsageValue::PopulateSoldByVendorItemIds()
{
    if (auto result = WorldDatabase.PQuery("%s", "SELECT DISTINCT item FROM npc_vendor UNION SELECT DISTINCT item FROM npc_vendor_template"))
    {
        BarGoLink bar(result->GetRowCount());
        do
        {
            bar.step();
            Field* fields = result->Fetch();
            uint32 entry = fields[0].GetUInt32();
            if (!entry)
                continue;

            if (!ObjectMgr::GetItemPrototype(entry))
                continue;

            m_allItemIdsSoldByAnyVendors.insert(fields[0].GetUInt32());
        } while (result->NextRow());
    }

    if (auto result = WorldDatabase.PQuery("%s", "SELECT DISTINCT item FROM npc_vendor WHERE maxcount > 0 UNION SELECT DISTINCT item FROM npc_vendor_template WHERE maxcount > 0"))
    {
        BarGoLink bar(result->GetRowCount());
        do
        {
            bar.step();
            Field* fields = result->Fetch();
            uint32 entry = fields[0].GetUInt32();
            if (!entry)
                continue;

            if (!ObjectMgr::GetItemPrototype(entry))
                continue;

            m_itemIdsSoldByAnyVendorsWithLimitedMaxCount.insert(fields[0].GetUInt32());
        } while (result->NextRow());
    }
}

std::vector<uint32> ItemUsageValue::GetAllReagentItemIdsForCraftingSkillsVector()
{
    return m_allReagentItemIdsForCraftingSkillsVector;
}

std::vector<std::pair<uint32, uint32>> ItemUsageValue::GetAllReagentItemIdsForCraftingItem(ItemPrototype const* proto)
{
    auto items = m_craftingReagentItemIdsForCraftableItem.find(proto->ItemId);

    if (items == m_craftingReagentItemIdsForCraftableItem.end())
        return {};

    return items->second;
}

bool ItemUsageValue::IsItemSoldByAnyVendor(ItemPrototype const* proto)
{
    return m_allItemIdsSoldByAnyVendors.count(proto->ItemId) > 0;
}

bool ItemUsageValue::MustEquipForQuest(ItemPrototype const* proto, Player* bot)
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    switch (proto->ItemId)
    {
    case 39371:
        return AI_VALUE2(bool, "need quest objective", 12720);
    }

    return false;
}

bool ItemUsageValue::IsItemSoldByAnyVendorButHasLimitedMaxCount(ItemPrototype const* proto)
{
    return m_itemIdsSoldByAnyVendorsWithLimitedMaxCount.count(proto->ItemId) > 0;
}

bool ItemUsageValue::IsItemUsedBySkill(ItemPrototype const* proto, SkillType skillType)
{
    auto it = m_reagentItemIdsForCraftingSkills.find(skillType);
    return it != m_reagentItemIdsForCraftingSkills.end() && it->second.count(proto->ItemId) > 0;
}

bool ItemUsageValue::IsItemUsedToCraftAnything(ItemPrototype const* proto)
{
    return m_allReagentItemIdsForCraftingSkills.count(proto->ItemId) > 0;
}

uint32 ItemUsageValue::GetAHMedianBuyoutPricePerItem(ItemPrototype const* proto, Player* bot)
{
    if (!proto || !sPlayerbotAIConfig.shouldQueryAHListingsOutsideOfAH)
        return 0;

    if (bot)
        return sFactionMarketLedger.GetFactionMedianBuyout(bot, proto->ItemId);

    ItemMarketStats st;
    if (sFactionMarketLedger.GetItemStats(MarketFaction::Alliance, proto->ItemId, st) && st.medianUnitBuyout > 0)
        return st.medianUnitBuyout;
    if (sFactionMarketLedger.GetItemStats(MarketFaction::Horde, proto->ItemId, st) && st.medianUnitBuyout > 0)
        return st.medianUnitBuyout;
    return 0;
}

uint32 ItemUsageValue::GetAHListingLowestBuyoutPricePerItem(ItemPrototype const* proto, Player* bot)
{
    if (!proto || !sPlayerbotAIConfig.shouldQueryAHListingsOutsideOfAH)
        return 0;

    if (bot)
        return sFactionMarketLedger.GetFactionLowestBuyout(bot, proto->ItemId);

    ItemMarketStats st;
    if (sFactionMarketLedger.GetItemStats(MarketFaction::Alliance, proto->ItemId, st) && st.lowestUnitBuyout > 0)
        return st.lowestUnitBuyout;
    if (sFactionMarketLedger.GetItemStats(MarketFaction::Horde, proto->ItemId, st) && st.lowestUnitBuyout > 0)
        return st.lowestUnitBuyout;
    return 0;
}

uint32 ItemUsageValue::GetFactionAHListingCount(ItemPrototype const* proto, Player* bot)
{
    if (!proto || !sPlayerbotAIConfig.shouldQueryAHListingsOutsideOfAH)
        return 0;

    return sFactionMarketLedger.GetFactionListingCount(bot, proto->ItemId);
}

uint32 ItemUsageValue::GetFactionAHLowestBuyoutPerItem(ItemPrototype const* proto, Player* bot)
{
    if (!proto || !sPlayerbotAIConfig.shouldQueryAHListingsOutsideOfAH)
        return 0;

    return sFactionMarketLedger.GetFactionLowestBuyout(bot, proto->ItemId);
}

uint32 ItemUsageValue::GetAHFloorPricePerItem(ItemPrototype const* proto)
{
    if (!proto)
        return 1;

    uint32 const baseVal = GetItemBaseValue(proto);
    if (proto->SellPrice > 0)
    {
        // Guarantee unit floor clears vendor price + 5% AH cut + 20% deposit even on 1c items (min +2c margin).
        uint32 const vendorFloor = proto->SellPrice + std::max<uint32>(2u, proto->SellPrice / 4u);
        return std::max<uint32>(vendorFloor, (baseVal * 65u) / 100u);
    }
    return std::max<uint32>(1u, (baseVal * 50u) / 100u);
}

bool ItemUsageValue::AreCurrentAHListingsTooCheap(ItemPrototype const* proto, Player* bot)
{
    if (!proto)
        return false;

    ItemMarketStats stats;
    bool const hasStats = sPlayerbotAIConfig.shouldQueryAHListingsOutsideOfAH &&
        sFactionMarketLedger.GetItemStats(bot, proto->ItemId, stats);

    if (sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        bool const isEndgameGood = sPlayerbotAIConfig.endgameEconomyAndResistance && IsEndgameHighValueTradeGood(proto->ItemId);
        bool const isRawTradeGood = ((proto->Class == ITEM_CLASS_TRADE_GOODS || isEndgameGood) && !IsItemSoldByAnyVendor(proto));
        uint32 const factionLots = hasStats ? stats.activeListingCount : 0u;
        uint32 maxLots = isRawTradeGood ? 60u : (proto->Class == ITEM_CLASS_TRADE_GOODS ? 45u : 12u);
        if (hasStats && stats.scarcityScore > 1.5f)
            maxLots = (maxLots * 5u) / 4u;
        if (factionLots >= maxLots)
            return true;

        // Guard against a single underpriced outlier triggering an undercut-to-vendor cliff:
        // compare clearing/median price first when available, only halting on true market saturation.
        uint32 const marketAnchor = hasStats
            ? (stats.ewmaClearingPrice > 0 ? stats.ewmaClearingPrice : (stats.medianUnitBuyout > 0 ? stats.medianUnitBuyout : stats.lowestUnitBuyout))
            : 0u;
        uint32 const floorPrice = GetAHFloorPricePerItem(proto);
        if (marketAnchor > 0 && marketAnchor <= floorPrice && (!isRawTradeGood || factionLots >= 25u))
            return true;

        return false;
    }

    uint32 lowestAhItemListingBuyoutPrice = hasStats ? stats.lowestUnitBuyout : GetAHListingLowestBuyoutPricePerItem(proto, bot);
    uint32 lowestAcceptapleAhBuyoutPrice = GetBotAHSellMinPrice(proto);

    //check if AH listings are already at the bottom price (with a 1% margin for possible calculation errors and is generally better)
    if (lowestAhItemListingBuyoutPrice > 0 && lowestAhItemListingBuyoutPrice <= lowestAcceptapleAhBuyoutPrice + (lowestAcceptapleAhBuyoutPrice * 0.01f))
    {
        return true;
    }

    return false;
}

bool ItemUsageValue::IsMoreProfitableToSellToAHThanToVendor(ItemPrototype const* proto, Player* bot)
{
    if (proto->Bonding == ItemBondingType::BIND_WHEN_PICKED_UP)
    {
        return false;
    }

    if (AreCurrentAHListingsTooCheap(proto, bot))
    {
        return false;
    }

    for (auto itemId : sPlayerbotAIConfig.ahOverVendorItemIds)
    {
        if (itemId == proto->ItemId)
        {
            return true;
        }
    }

    for (auto itemId : sPlayerbotAIConfig.vendorOverAHItemIds)
    {
        if (itemId == proto->ItemId)
        {
            return false;
        }
    }

    //exceptions
    //cool consumeables?
    if (proto->ItemId == 2662) //noggerfogger
        return true;

    if (proto->Class == ItemClass::ITEM_CLASS_QUEST)
    {
        return true;
    }

    if (IsItemUsedToCraftAnything(proto) && !IsItemSoldByAnyVendor(proto))
    {
        return true;
    }

    if (IsItemSoldByAnyVendorButHasLimitedMaxCount(proto) && !(proto->Class == ItemClass::ITEM_CLASS_CONSUMABLE && proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_SCROLL))
    {
        return true;
    }

    switch (proto->Quality)
    {
    case ItemQualities::ITEM_QUALITY_POOR:
    {
        //gray items usually are only worth as much as their vendor sell price
        return false;
    }
    case ItemQualities::ITEM_QUALITY_NORMAL:
    {
        if (proto->Class == ItemClass::ITEM_CLASS_WEAPON)
        {
            //white weapons is trash
            return false;
        }

        if (proto->Class == ItemClass::ITEM_CLASS_ARMOR)
        {
            //shirts are nice to AH (or other cosmetics something?), also avoid something super cheap like starter boots
            if (proto->SubClass == ItemSubclassArmor::ITEM_SUBCLASS_ARMOR_MISC && GetItemBaseValue(proto) > 10)
            {
                return !IsItemSoldByAnyVendor(proto);
            }

            //white armor is trash
            return false;
        }

        if (proto->Class == ItemClass::ITEM_CLASS_PROJECTILE)
        {
            // Crafted Engineering projectiles (e.g. Heavy/Solid/Mithril/Thorium bullets & arrows) are real AH goods when organic ammo is enabled.
            if (!sPlayerbotAIConfig.cheatFreeAmmo && !GetAllReagentItemIdsForCraftingItem(proto).empty())
                return true;

            // Plain vendor white projectiles are not worth AH listing
            return false;
        }

        if (proto->Class == ItemClass::ITEM_CLASS_REAGENT)
        {
            //most reagents are sold by vendors
            return !IsItemSoldByAnyVendor(proto);
        }

        if (proto->Class == ItemClass::ITEM_CLASS_CONSUMABLE)
        {
            if (proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_SCROLL)
            {
                //scrolls are trash
                return false;
            }

            //food, drinks, potions, bandages, etc.: allow crafted consumables (e.g. Lesser Healing/Mana Potions, Elixirs, Armor Kits)
            //even if obscure NPC vendors also stock them; otherwise only AH if not sold unlimited by vendors.
            if (sPlayerbotAIConfig.livingEconomyOverhaul && !GetAllReagentItemIdsForCraftingItem(proto).empty())
                return true;

            return !IsItemSoldByAnyVendor(proto);
        }

        // Trade goods, recipes, containers, quivers, misc, etc.: only AH if not sold unlimited by vendors
        return !IsItemSoldByAnyVendor(proto);
    }
    //UNCOMMON+ are usually all worth at least the "buy from vendor" price
    case ItemQualities::ITEM_QUALITY_UNCOMMON:
    case ItemQualities::ITEM_QUALITY_RARE:
    case ItemQualities::ITEM_QUALITY_EPIC:
    case ItemQualities::ITEM_QUALITY_LEGENDARY:
    case ItemQualities::ITEM_QUALITY_ARTIFACT:
    {
        return true;
    }
    default:
        break;
    }

    return false;
}

bool ItemUsageValue::IsWorthBuyingFromVendorToResellAtAH(ItemPrototype const* proto, bool isLimitedSupply, Player* bot)
{
    if (!proto || proto->Bonding == ItemBondingType::BIND_WHEN_PICKED_UP)
    {
        return false;
    }

    if (!isLimitedSupply)
    {
        return false;
    }

    if (AreCurrentAHListingsTooCheap(proto, bot))
    {
        return false;
    }

    for (auto itemId : sPlayerbotAIConfig.vendorOverAHItemIds)
    {
        if (itemId == proto->ItemId)
        {
            return false;
        }
    }

    //exceptions
    //cool consumeables?
    if (proto->ItemId == 2662) //noggerfogger
        return true;

    //copper rod
    if (proto->ItemId == 6217)
        return false;

    //do not buy items that require reputation to use
    if (proto->RequiredReputationFaction > 0 || proto->RequiredReputationRank > 0)
    {
        return false;
    }

    //do not buy items that require honor to use
    if (proto->RequiredHonorRank > 0)
    {
        return false;
    }

    uint32 const marketPrice = bot
        ? sFactionMarketLedger.GetFactionClearingOrMarketPrice(bot, proto->ItemId)
        : GetAHMedianBuyoutPricePerItem(proto, nullptr);
    if (marketPrice > static_cast<uint32>(proto->BuyPrice * 1.15f))
    {
        return true;
    }

    if (isLimitedSupply && !(proto->Class == ItemClass::ITEM_CLASS_CONSUMABLE && proto->SubClass == ItemSubclassConsumable::ITEM_SUBCLASS_SCROLL))
    {
        return true;
    }

    //do not buy items that require skill to use, unless limited supply or recipe (just in case)
    if (proto->RequiredSkill > 0 && !(proto->Class == ItemClass::ITEM_CLASS_RECIPE))
    {
        return false;
    }

    switch (proto->Quality)
    {
    case ItemQualities::ITEM_QUALITY_POOR:
    {
        return false;
    }
    case ItemQualities::ITEM_QUALITY_NORMAL:
    {
        //some white items may be worth it

        if (proto->Class == ItemClass::ITEM_CLASS_RECIPE)
        {
            if (proto->SubClass == ItemSubclassRecipe::ITEM_SUBCLASS_BOOK)
            {
                return true;
            }
        }

        return false;
    }
    //UNCOMMON+ are usually all worth it
    case ItemQualities::ITEM_QUALITY_UNCOMMON:
    case ItemQualities::ITEM_QUALITY_RARE:
    case ItemQualities::ITEM_QUALITY_EPIC:
    case ItemQualities::ITEM_QUALITY_LEGENDARY:
    case ItemQualities::ITEM_QUALITY_ARTIFACT:
    {
        return true;
    }
    default:
        break;
    }

    return false;
}

bool ItemUsageValue::IsWorthBuyingFromAhToResellAtAH(ItemPrototype const* proto, uint32 totalCost, uint32 itemCount, Player* bot)
{
    if (!proto || itemCount == 0)
        return false;

    uint32 const pricePerItem = totalCost / itemCount;
    if (bot)
    {
        ItemMarketStats stats;
        if (sFactionMarketLedger.GetItemStats(bot, proto->ItemId, stats))
        {
            // Never flip into an oversupplied or stale market.
            if (stats.activeListingCount >= 25u && stats.salesCount24h == 0u)
                return false;

            uint32 const fairMarket = sFactionMarketLedger.GetFactionClearingOrMarketPrice(bot, proto->ItemId);
            if (fairMarket > 0)
                return pricePerItem <= static_cast<uint32>((static_cast<uint64>(fairMarket) * 75ull) / 100ull);
        }
    }

    // Fallback when no live faction market anchor exists yet.
    return pricePerItem <= GetBotAHSellMinPrice(proto) + ((GetBotAHSellMaxPrice(proto) - GetBotAHSellMinPrice(proto)) / 2);
}

double ItemUsageValue::GetRarityPriceMultiplier(ItemPrototype const* proto)
{
    float x = sRandomItemMgr.GetItemRarity(proto->ItemId);
    if (x < 0.001) return 1.0f;
    return 0.75 + exp((140 - x) / 50) / 6;
}

double ItemUsageValue::GetLevelPriceMultiplier(ItemPrototype const* proto)
{
    float x = 0.1f + proto->ItemLevel;
    return 0.5 + exp(x / 60) / 2;
}

uint32 ItemUsageValue::GetItemBaseValue(ItemPrototype const* proto, uint8 maxReagentLevel)
{
    if (proto->Quality == ItemQualities::ITEM_QUALITY_POOR)
    {
        return proto->SellPrice;
    }

    if (IsItemSoldByAnyVendor(proto))
    {
        //if item is sold by a vendor - price can never be lower than BuyPrice, because bots may buy from vendor to resell
        return proto->BuyPrice;
    }

    //some items, which are not sold by vendors, have very low or very high vendor buy price, can't rely on it, need to adjust SellPrice
    uint32 basePrice = proto->SellPrice;
    if (sPlayerbotAIConfig.professionProgressionFixes && basePrice == 0 && proto->BuyPrice > 0)
        basePrice = proto->BuyPrice / 4;
    uint32 ownBaseValue = static_cast<uint32>(basePrice * GetRarityPriceMultiplier(proto) * GetLevelPriceMultiplier(proto) * 1.5f);
    if (sPlayerbotAIConfig.endgameEconomyAndResistance)
        ownBaseValue = std::max(ownBaseValue, GetEndgameTradeGoodMinBaseValue(proto->ItemId));

    //calculate total value of reagents if the item is craftable
    if (maxReagentLevel > 0 && GetAllReagentItemIdsForCraftingItem(proto).size() > 0)
    {
        maxReagentLevel--;
        uint32 totalReagentsValue = 0;

        for (auto idCountPair : GetAllReagentItemIdsForCraftingItem(proto))
        {
            ItemPrototype const* reagentProto = ObjectMgr::GetItemPrototype(idCountPair.first);
            totalReagentsValue += GetItemBaseValue(reagentProto, maxReagentLevel) * idCountPair.second;
        }

        if (totalReagentsValue > 0)
        {
            return sPlayerbotAIConfig.livingEconomyOverhaul ? std::max(totalReagentsValue, ownBaseValue) : totalReagentsValue;
        }
    }

    return ownBaseValue;
}

uint32 ItemUsageValue::GetBotBuyPrice(ItemPrototype const* proto, Player* bot)
{
    return static_cast<uint32>(GetItemBaseValue(proto) * sRandomPlayerbotMgr.GetBuyMultiplier(bot));
}

uint32 ItemUsageValue::GetBotSellPrice(ItemPrototype const* proto, Player* bot)
{
    //should never sell for less than sell to vendor price
    return std::max(
        static_cast<uint32>((GetItemBaseValue(proto) + 1) * sRandomPlayerbotMgr.GetSellMultiplier(bot)),
        static_cast<uint32>(proto->SellPrice * 1.1f)
    );
}

uint32 ItemUsageValue::GetBotAHSellMinPrice(ItemPrototype const* proto)
{
    return static_cast<uint32>(GetItemBaseValue(proto) * 2.00f);
}

uint32 ItemUsageValue::GetBotAHSellMaxPrice(ItemPrototype const* proto)
{
    return static_cast<uint32>(GetItemBaseValue(proto) * 2.5f);
}

uint32 ItemUsageValue::GetCraftingFee(ItemPrototype const* proto)
{
    uint32 fixedMinCraftingFee = 100;
    uint32 level = std::max(proto->ItemLevel, proto->RequiredLevel);
    return fixedMinCraftingFee * level * level / 40;
}

uint32 ItemUsageValue::DesiredPricePerItem(Player* bot, const ItemPrototype* proto, uint32 count, uint32 priceModifier)
{
    if (!proto)
        return 1;

    ItemMarketStats stats;
    bool const hasStats = sFactionMarketLedger.GetItemStats(bot, proto->ItemId, stats);

    uint32 lowestOtherUnitPrice = 0;
    std::vector<IndexedAuctionEntry> cheapestLots;
    sFactionMarketLedger.FindCheapestAuctionsForItem(bot, proto->ItemId, cheapestLots, 8u);
    uint32 const botGuidLow = bot ? bot->GetGUIDLow() : 0u;
    for (IndexedAuctionEntry const& lot : cheapestLots)
    {
        if (lot.ownerGuidLow == botGuidLow)
            continue;
        if (count > 0 && lot.itemCount == count)
        {
            lowestOtherUnitPrice = lot.unitBuyout;
            break;
        }
        if (lowestOtherUnitPrice == 0)
            lowestOtherUnitPrice = lot.unitBuyout;
    }

    uint32 const marketAnchor = hasStats
        ? (stats.ewmaClearingPrice > 0 && stats.medianUnitBuyout > 0
            ? static_cast<uint32>((static_cast<uint64>(stats.ewmaClearingPrice) * 6ull + static_cast<uint64>(stats.medianUnitBuyout) * 4ull) / 10ull)
            : (stats.ewmaClearingPrice > 0 ? stats.ewmaClearingPrice : stats.medianUnitBuyout))
        : 0u;

    uint32 maxAhPrice = GetBotAHSellMaxPrice(proto);
    uint32 minAhPrice = GetBotAHSellMinPrice(proto);

    if (!maxAhPrice)
    {
        minAhPrice = std::max<uint32>(1u, lowestOtherUnitPrice ? lowestOtherUnitPrice : marketAnchor);
        uint32 const refMedian = marketAnchor ? marketAnchor : minAhPrice;
        maxAhPrice = static_cast<uint32>(refMedian * 1.5f);
        if (!maxAhPrice)
            maxAhPrice = minAhPrice * 3u / 2u;
    }

    uint32 desiredPricePerItem = minAhPrice + static_cast<uint32>((maxAhPrice > minAhPrice ? (maxAhPrice - minAhPrice) : 0u) * priceModifier / 100u);

    // Anti-undercut-cliff pricing: ignore single-lot lowball outliers (< 70% of clearing/median) and anchor to live clearing/median.
    if (marketAnchor > 0 && (lowestOtherUnitPrice == 0 || lowestOtherUnitPrice < (marketAnchor * 70u) / 100u))
    {
        float const scarcityFactor = hasStats ? std::clamp(0.90f + 0.12f * stats.scarcityScore, 0.90f, 1.25f) : 1.0f;
        desiredPricePerItem = static_cast<uint32>(static_cast<double>(marketAnchor) * scarcityFactor);
    }
    else if (lowestOtherUnitPrice > 0)
    {
        uint32 const undercutByMoney = std::max<uint32>(1u, static_cast<uint32>(lowestOtherUnitPrice * frand(0.01f, 0.05f)));
        desiredPricePerItem = (undercutByMoney < lowestOtherUnitPrice) ? (lowestOtherUnitPrice - undercutByMoney) : std::max<uint32>(1u, lowestOtherUnitPrice - 1u);
    }

    desiredPricePerItem = std::max<uint32>(std::max<uint32>(1u, minAhPrice), desiredPricePerItem);
    return desiredPricePerItem;
}

bool ItemUsageValue::IsItemUsefulForFutureEquip(ItemPrototype const* proto)
{
    if (proto->InventoryType == INVTYPE_NON_EQUIP)
        return false;

    if (proto->Quality < ITEM_QUALITY_UNCOMMON)
        return false;

    if (proto->Bonding == BIND_WHEN_PICKED_UP)
        return false;

    if (proto->RequiredLevel <= bot->GetLevel())
        return false;

    if (proto->RequiredLevel > bot->GetLevel() + 10)
        return false;

    if (bot->CanUseItem(proto) == EQUIP_ERR_OK)
        return false; // can already use, should be handled by equip logic

    // Check class restriction
    if (proto->AllowableClass && !(proto->AllowableClass & bot->getClassMask()))
        return false;

    // Check race restriction
    if (proto->AllowableRace && !(proto->AllowableRace & bot->getRaceMask()))
        return false;

    return true;
}

static uint32 CountItemInPersonalBank(Player* bot, uint32 itemId)
{
    if (!bot)
        return 0;

    uint32 total = 0;
    for (uint8 slot = BANK_SLOT_ITEM_START; slot < BANK_SLOT_ITEM_END; ++slot)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
            if (pItem->GetEntry() == itemId)
                total += pItem->GetCount();
    }
    for (uint8 bagSlot = BANK_SLOT_BAG_START; bagSlot < BANK_SLOT_BAG_END; ++bagSlot)
    {
        if (Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bagSlot))
        {
            for (uint32 i = 0; i < pBag->GetBagSize(); ++i)
            {
                if (Item* pItem = pBag->GetItemByPos(i))
                    if (pItem->GetEntry() == itemId)
                        total += pItem->GetCount();
            }
        }
    }
    return total;
}

bool ItemUsageValue::IsItemUsefulForFutureCraft(ItemPrototype const* proto)
{
    if (sPlayerbotAIConfig.livingEconomyOverhaul && proto->Class == ITEM_CLASS_RECIPE)
    {
        if (!IsItemUsefulForSkill(proto))
            return false;

        uint32 const recipeSpell = GetRecipeSpell(proto);
        if (!recipeSpell || bot->HasSpell(recipeSpell))
            return false;

        if (bot->CanUseItem(proto) == EQUIP_ERR_OK)
            return false; // Already learnable now, handled by SKILL usage

        uint32 const inBags = ai->GetInventoryItemsCountWithId(proto->ItemId);
        uint32 const inBank = CountItemInPersonalBank(bot, proto->ItemId);
        return (inBags + inBank <= 1);
    }

    if (proto->Class != ITEM_CLASS_TRADE_GOODS && proto->Class != ITEM_CLASS_MISC && proto->Class != ITEM_CLASS_REAGENT)
        return false;

    if (proto->Quality < ITEM_QUALITY_NORMAL)
        return false;

    if (sPlayerbotAIConfig.livingEconomyOverhaul && IsUnlimitedVendorItem(proto))
        return false;

    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        proto->Class == ITEM_CLASS_TRADE_GOODS &&
        !IsItemSoldByAnyVendor(proto) &&
        (IsVanillaCloth(proto->ItemId) ||
         IsLeatherOrHide(proto->ItemId) ||
         IsEnchantingMaterial(proto->ItemId) ||
         IsSmeltedBarOrMiningStone(proto->ItemId) ||
         IsClothBolt(proto->ItemId) ||
         IsItemUsedBySkill(proto, SKILL_MINING) ||
         IsItemUsedBySkill(proto, SKILL_HERBALISM)))
        return false;

    if (IsItemNeededForUsefullCraft(proto, false))
        return false; // already needed now, handled by SKILL usage

    // Check if this is a crafting reagent for any recipe the bot's professions use
    if (!m_allReagentItemIdsForCraftingSkills.count(proto->ItemId))
        return false;

    // Cap banked future mats at 1 stack (bags + bank) so surplus stack 2+ flows to the AH.
    if (sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        uint32 const maxStack = std::max<uint32>(1u, proto->GetMaxStackSize());
        uint32 const totalOwned = ai->GetInventoryItemsCountWithId(proto->ItemId) + CountItemInPersonalBank(bot, proto->ItemId);
        if (totalOwned > maxStack)
            return false;
    }

    // Check bot has a profession that uses this reagent
    for (auto& [skillId, reagentSet] : m_reagentItemIdsForCraftingSkills)
    {
        if (sPlayerbotAIConfig.livingEconomyOverhaul)
        {
            if (skillId == SKILL_MINING || skillId == SKILL_HERBALISM ||
                skillId == SKILL_SKINNING || skillId == SKILL_FIRST_AID)
                continue;

            if (IsLeatherOrHide(proto->ItemId) && skillId != SKILL_LEATHERWORKING)
                continue;
        }

        if (!reagentSet.count(proto->ItemId))
            continue;

        if (bot->HasSkill(skillId))
            return true;
    }

    return false;
}

bool ItemUsageValue::IsAvWarChestItem(uint32 itemId)
{
    switch (itemId)
    {
        case 17422: // Armor Scraps
        case 17423: // Storm Crystal
        case 17306: // Stormpike Soldier's Blood
        case 17326: // Stormpike Soldier's Flesh
        case 17327: // Stormpike Lieutenant's Flesh
        case 17328: // Stormpike Commander's Flesh
        case 17502: // Frostwolf Soldier's Medal
        case 17503: // Frostwolf Lieutenant's Medal
        case 17504: // Frostwolf Commander's Medal
        case 17522: // Irondeep Supplies
        case 17542: // Coldtooth Supplies
        case 17642: // Alterac Ram Hide
        case 17643: // Frostwolf Hide
        // Phase 3 War-Machine Beacons, Taming Tools & Attack Orders
        case 17507: // Slidore's Beacon
        case 17506: // Vipore's Beacon
        case 17505: // Ichman's Beacon
        case 17324: // Guse's Beacon
        case 17325: // Jeztor's Beacon
        case 17323: // Mulverick's Beacon
        case 17689: // Stormpike Training Collar
        case 17626: // Frostwolf Muzzle
        case 17353: // Stormpike Assault Orders
        case 17442: // Frostwolf Assault Orders
        // Phase 4 Patch 1.5 Racial Trophies & Skull of Korrak
        case 18142: // Severed Night Elf Head
        case 18143: // Tuft of Gnome Hair
        case 18144: // Human Bone Chip
        case 18145: // Tauren Hoof
        case 18146: // Darkspear Troll Mojo
        case 18147: // Forsaken Heart
        case 18206: // Dwarf Spine
        case 18207: // Orc Tooth
        case 18148: // Skull of Korrak
            return true;
        default:
            return false;
    }
}

bool ItemUsageValue::IsAvRecallTrinket(uint32 itemId)
{
    switch (itemId)
    {
        case 17690: // Frostwolf Insignia Rank 1
        case 17691: // Stormpike Insignia Rank 1
        case 17900: // Stormpike Insignia Rank 2
        case 17901: // Stormpike Insignia Rank 3
        case 17902: // Stormpike Insignia Rank 4
        case 17903: // Stormpike Insignia Rank 5
        case 17904: // Stormpike Insignia Rank 6
        case 17905: // Frostwolf Insignia Rank 2
        case 17906: // Frostwolf Insignia Rank 3
        case 17907: // Frostwolf Insignia Rank 4
        case 17908: // Frostwolf Insignia Rank 5
        case 17909: // Frostwolf Insignia Rank 6
            return true;
        default:
            return false;
    }
}
