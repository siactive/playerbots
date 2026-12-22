#include "VendorValues.h"
#include "ItemUsageValue.h"
#include "BudgetValues.h"
#include "GuildValues.h"
#include "MountValues.h"
#include "playerbot/PlayerbotAI.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "SharedValueContext.h"
#include "Globals/Conditions.h"
#include "Server/DBCStores.h"
#include "World/World.h"
#include <cmath>

using namespace ai;

static bool IsWarriorStarterPullWeapon(Player* bot, ItemPrototype const* proto, uint32 price)
{
    if (!bot || !proto || bot->getClass() != CLASS_WARRIOR)
        return false;
    if (bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
        return false;
    if (proto->Class != ITEM_CLASS_WEAPON || proto->Quality < ITEM_QUALITY_NORMAL)
        return false;
    if (proto->SubClass == ITEM_SUBCLASS_WEAPON_THROWN)
        return true;
    return (proto->SubClass == ITEM_SUBCLASS_WEAPON_BOW ||
            proto->SubClass == ITEM_SUBCLASS_WEAPON_CROSSBOW ||
            proto->SubClass == ITEM_SUBCLASS_WEAPON_GUN) && price <= 2500;
}

VendorMap* VendorMapValue::Calculate()
{
    VendorMap* vendorpMap = new VendorMap;


    for (uint32 entry = 0; entry < sCreatureStorage.GetMaxEntry(); entry++)
    {
        CreatureInfo const* cInfo = sObjectMgr.GetCreatureTemplate(entry);

        if (!cInfo)
            continue;

        VendorItemList vendorItems;
        VendorItemData const* vItems = sObjectMgr.GetNpcVendorItemList(entry);

        if (vItems)
            for (auto vItem : vItems->m_items)
                if (!vItem->maxcount) //Ignore limited amount items.
                    vendorpMap->insert(std::make_pair(vItem->item, entry));

        uint32 vendorId = cInfo->VendorTemplateId;
        if (vendorId)
        {
            vItems = sObjectMgr.GetNpcVendorTemplateItemList(vendorId);
            if (vItems)
                for (auto vItem : vItems->m_items)
                    if (!vItem->maxcount) //Ignore limited amount items.
                        vendorpMap->insert(std::make_pair(vItem->item, entry));
        }
    }

    return vendorpMap;
}

//What items does this entry have in its loot list?
std::list<int32> ItemVendorListValue::Calculate()
{
    uint32 itemId = stoi(getQualifier());

    VendorMap* vendorMap = GAI_VALUE(VendorMap*, "vendor map");

    std::list<int32> entries;

    auto range = vendorMap->equal_range(itemId);

    for (auto itr = range.first; itr != range.second; ++itr)
        entries.push_back(itr->second);

    return entries;
}

bool VendorHasUsefulItemValue::CanBotBuyVendorItem(Player* bot, CreatureInfo const* cInfo, VendorItem const* vendorItem, ItemPrototype const* proto)
{
    if (!bot || !proto)
        return false;

#ifdef MANGOSBOT_ZERO
    if (!World::IsVendorItemUnlockedByContentPhase(proto))
        return false;
#endif

    // Class restriction (skip only for BoP items, matching Player::CanSeeVendorItem)
    if ((proto->AllowableClass & bot->getClassMask()) == 0 && proto->Bonding == BIND_WHEN_PICKED_UP)
        return false;

    // Race restriction (always skip, matching Player::CanSeeVendorItem)
    if ((proto->AllowableRace & bot->getRaceMask()) == 0)
        return false;

    // Reputation requirement (matching Player::CanSeeVendorItem + Player::BuyItemFromVendor)
    if (proto->RequiredReputationRank > 0)
    {
        uint32 reqFaction = proto->RequiredReputationFaction;
        if (!reqFaction && cInfo)
        {
            if (FactionTemplateEntry const* fte = sFactionTemplateStore.LookupEntry(cInfo->Faction))
                reqFaction = fte->faction;
        }

        if (uint32(bot->GetReputationRank(reqFaction)) < proto->RequiredReputationRank)
            return false;
    }

#ifdef MANGOSBOT_ZERO
    // Honor rank + level requirement (matching Player::BuyItemFromVendor)
    if (proto->RequiredHonorRank &&
        (bot->GetHonorHighestRankInfo().rank < static_cast<uint8>(proto->RequiredHonorRank) ||
         bot->GetLevel() < proto->RequiredLevel))
        return false;
#endif

    // Unique item cap: skip items the bot already owns at MaxCount (equipped, bags, or bank)
    if (proto->MaxCount > 0 && bot->HasItemCount(proto->ItemId, proto->MaxCount, true))
        return false;

    // Vendor condition (e.g. WSG rep 1535-1538, AV rep 3001-3008, quest/event gates)
    if (vendorItem && vendorItem->conditionId)
    {
        if (!bot->IsInWorld())
            return false;

        if (!sObjectMgr.IsConditionSatisfied(vendorItem->conditionId, bot, bot->GetMap(), nullptr, CONDITION_FROM_VENDOR))
            return false;
    }

    return true;
}

bool VendorHasUsefulItemValue::HasUsefulEquipUpgrade(PlayerbotAI* ai, uint32 vendorEntry)
{
    if (!ai || !vendorEntry)
        return false;

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld())
        return false;

    CreatureInfo const* cInfo = sObjectMgr.GetCreatureTemplate(vendorEntry);
    if (!cInfo)
        return false;

    VendorItemData const* directItems = sObjectMgr.GetNpcVendorItemList(vendorEntry);
    VendorItemData const* templateItems = cInfo->VendorTemplateId ? sObjectMgr.GetNpcVendorTemplateItemList(cInfo->VendorTemplateId) : nullptr;
    if (!directItems && !templateItems)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!context)
        return false;

    uint32 const freeGearMoney = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::gear);
    uint32 const freeMountMoney = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::mount);
    uint32 const freeAmmoMoney = (bot->getClass() == CLASS_WARRIOR && !bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
        ? AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::ammo)
        : 0u;
    FactionTemplateEntry const* vendorFaction = sFactionTemplateStore.LookupEntry(cInfo->Faction);
    float const priceDiscount = vendorFaction ? bot->GetReputationPriceDiscount(vendorFaction) : 1.0f;

    VendorItemData const* const lists[2] = { directItems, templateItems };
    for (VendorItemData const* list : lists)
    {
        if (!list)
            continue;

        for (VendorItem const* vendorItem : list->m_items)
        {
            if (!vendorItem)
                continue;

#ifndef MANGOSBOT_ZERO
            if (vendorItem->ExtendedCost)
                continue;
#endif

            ItemPrototype const* proto = sObjectMgr.GetItemPrototype(vendorItem->item);
            if (!proto)
                continue;

            bool const isMount = MountValue::GetMountSpell(proto->ItemId) != 0;
            // Only equippable items (including ammo/quivers/bags/tabards) or mounts can yield ITEM_USAGE_EQUIP.
            if (proto->InventoryType == INVTYPE_NON_EQUIP && !isMount)
                continue;

            uint32 const price = static_cast<uint32>(std::floor(proto->BuyPrice * priceDiscount));
            uint32 const budgetMoney = isMount
                ? freeMountMoney
                : (IsWarriorStarterPullWeapon(bot, proto, price) ? freeAmmoMoney : freeGearMoney);
            if (price > budgetMoney)
                continue;

            if (!CanBotBuyVendorItem(bot, cInfo, vendorItem, proto))
                continue;

            // All ITEM_USAGE_EQUIP paths in ItemUsageValue require bot->CanUseItem(proto) == EQUIP_ERR_OK.
            // Checking here skips over-level / wrong-proficiency items in O(1) without allocating cache entries.
            if (bot->CanUseItem(proto) != EQUIP_ERR_OK)
                continue;

            ItemUsage const usage = AI_VALUE2(ItemUsage, "item usage", vendorItem->item);
            if (usage == ItemUsage::ITEM_USAGE_EQUIP)
                return true;
        }
    }

    return false;
}

bool VendorHasUsefulItemValue::Calculate()
{
    uint32 entry = stoi(this->getQualifier());
    CreatureInfo const* cInfo = sObjectMgr.GetCreatureTemplate(entry);

    if (!cInfo || !bot || !bot->IsInWorld())
        return false;

    VendorItemData const* directItems = sObjectMgr.GetNpcVendorItemList(entry);
    VendorItemData const* templateItems = cInfo->VendorTemplateId ? sObjectMgr.GetNpcVendorTemplateItemList(cInfo->VendorTemplateId) : nullptr;
    if (!directItems && !templateItems)
        return false;

    std::unordered_map<ItemUsage, uint32> freeMoney;

    freeMoney[ItemUsage::ITEM_USAGE_EQUIP] = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::gear);
    freeMoney[ItemUsage::ITEM_USAGE_USE] = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::consumables);
    freeMoney[ItemUsage::ITEM_USAGE_SKILL] = freeMoney[ItemUsage::ITEM_USAGE_DISENCHANT] = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::tradeskill);
    freeMoney[ItemUsage::ITEM_USAGE_AMMO] = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::ammo);
    freeMoney[ItemUsage::ITEM_USAGE_QUEST] = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::anything);
    uint32 const freeMountMoney = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::mount);

    FactionTemplateEntry const* vendorFaction = sFactionTemplateStore.LookupEntry(cInfo->Faction);
    float const priceDiscount = vendorFaction ? bot->GetReputationPriceDiscount(vendorFaction) : 1.0f;

    std::vector<uint32> missingProfessionReagents;
    if (sPlayerbotAIConfig.professionProgressionFixes && AI_VALUE(bool, "needs profession reagents"))
        missingProfessionReagents = NeedsProfessionReagentsValue::GetMissingReagents(ai);
    uint32 const rawBotMoney = ai->HasCheat(BotCheatMask::gold) ? 10000000u : bot->GetMoney();

    VendorItemData const* const lists[2] = { directItems, templateItems };
    for (VendorItemData const* list : lists)
    {
        if (!list)
            continue;

        for (VendorItem const* vendorItem : list->m_items)
        {
            if (!vendorItem)
                continue;

#ifndef MANGOSBOT_ZERO
            if (vendorItem->ExtendedCost) //Needs to be replaced with check if bot has (free) currency for this item.
                continue;
#endif

            ItemPrototype const* proto = sObjectMgr.GetItemPrototype(vendorItem->item);
            if (!CanBotBuyVendorItem(bot, cInfo, vendorItem, proto))
                continue;

            uint32 const price = static_cast<uint32>(std::floor(proto->BuyPrice * priceDiscount));

            if (!missingProfessionReagents.empty() &&
                std::find(missingProfessionReagents.begin(), missingProfessionReagents.end(), vendorItem->item) != missingProfessionReagents.end())
            {
                uint32 const reagentBudget = NeedsProfessionReagentsValue::IsEssentialProfessionTool(vendorItem->item)
                    ? rawBotMoney
                    : freeMoney[ItemUsage::ITEM_USAGE_SKILL];
                if (price <= reagentBudget)
                    return true;
            }

            ItemUsage usage = AI_VALUE2_LAZY(ItemUsage, "item usage", vendorItem->item);

            auto moneyIt = freeMoney.find(usage);
            uint32 budgetMoney = moneyIt != freeMoney.end() ? moneyIt->second : 0;
            if (usage == ItemUsage::ITEM_USAGE_EQUIP)
            {
                if (MountValue::GetMountSpell(proto->ItemId) != 0)
                    budgetMoney = freeMountMoney;
                else if (IsWarriorStarterPullWeapon(bot, proto, price))
                    budgetMoney = freeMoney[ItemUsage::ITEM_USAGE_AMMO];
            }
            if (moneyIt == freeMoney.end() || price > budgetMoney)
                continue;

            return true;
        }
    }

    return false;
}