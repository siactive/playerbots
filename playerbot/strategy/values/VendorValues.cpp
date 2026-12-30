#include "VendorValues.h"
#include "ItemUsageValue.h"
#include "BudgetValues.h"
#include "GuildValues.h"
#include "MountValues.h"
#include "playerbot/PlayerbotAI.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/RandomItemMgr.h"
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

static float CalcItemProtoDps(ItemPrototype const* proto)
{
    if (!proto || proto->Delay == 0)
        return 0.0f;

    float totalDps = 0.0f;
    for (int i = 0; i < MAX_ITEM_PROTO_DAMAGES; ++i)
    {
        if (proto->Damage[i].DamageMax == 0)
            break;

        totalDps += (proto->Damage[i].DamageMin + proto->Damage[i].DamageMax) / (proto->Delay / 1000.0f) / 2.0f;
    }
    return totalDps;
}

uint32 VendorHasUsefulItemValue::GetSpecialEquipVendorBudget(PlayerbotAI* ai, ItemPrototype const* proto, uint32 price, uint32 freeGearMoney, uint32 freeMountMoney, uint32 freeAmmoMoney)
{
    if (!ai || !proto)
        return freeGearMoney;

    if (MountValue::GetMountSpell(proto->ItemId) != 0)
        return freeMountMoney;

    Player* bot = ai->GetBot();
    if (!bot)
        return freeGearMoney;

    if (IsWarriorStarterPullWeapon(bot, proto, price))
        return freeAmmoMoney;

    uint32 budget = freeGearMoney;

    bool const isHunterRanged = (bot->getClass() == CLASS_HUNTER &&
        (proto->SubClass == ITEM_SUBCLASS_WEAPON_BOW ||
         proto->SubClass == ITEM_SUBCLASS_WEAPON_GUN ||
         proto->SubClass == ITEM_SUBCLASS_WEAPON_CROSSBOW));
    bool const isCasterWand = ((bot->getClass() == CLASS_PRIEST ||
        bot->getClass() == CLASS_MAGE ||
        bot->getClass() == CLASS_WARLOCK) &&
        proto->SubClass == ITEM_SUBCLASS_WEAPON_WAND);

    Item* curMh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
    bool const isBareHanded = !curMh || !ItemUsageValue::IsRealCombatMainhand(curMh->GetProto());
    bool const isBareHandedMhWeapon = isBareHanded &&
        ItemUsageValue::IsRealCombatMainhand(proto) &&
        proto->Quality >= ITEM_QUALITY_NORMAL &&
        proto->RequiredLevel <= bot->GetLevel() &&
        bot->CanUseItem(proto) == EQUIP_ERR_OK &&
        sRandomItemMgr.ShouldEquipWeaponForPlayer(bot, sRandomItemMgr.GetPlayerSpecId(bot), proto);
    bool const isReserveTankShield =
        proto->Class == ITEM_CLASS_ARMOR &&
        proto->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD &&
        ItemUsageValue::NeedsReserveTankShield(bot, proto);

    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        !ai->HasCheat(BotCheatMask::gold) &&
        isReserveTankShield)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        uint32 const lvl = bot->GetLevel();
        bool const activeTank = PlayerbotAI::IsTank(bot);
        bool const mountGuardOk = activeTank || lvl < 32 ||
            (context && AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount) == 0);
        if (mountGuardOk && context)
        {
            uint32 const rawMoney = bot->GetMoney();
            uint32 const repairNeed = AI_VALUE(uint32, "max repair cost");
            uint32 const ammoNeed = AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ammo);
            uint32 const spellNeed = AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::spells);
            uint32 const reserve = repairNeed + ammoNeed + std::min<uint32>(spellNeed, rawMoney / 3u);
            if (rawMoney > reserve)
            {
                uint32 const spare = rawMoney - reserve;
                uint32 const slice = (spare * 50u) / 100u;
                uint32 const cap = lvl < 16 ? 1500u : (lvl < 25 ? 5000u : (lvl < 38 ? 17000u : 45000u));
                budget = std::max<uint32>(budget, std::min<uint32>(slice, cap));
            }
        }
    }

    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        !ai->HasCheat(BotCheatMask::gold) &&
        (isHunterRanged || isCasterWand || isBareHandedMhWeapon) &&
        proto->Class == ITEM_CLASS_WEAPON &&
        proto->Quality >= ITEM_QUALITY_NORMAL &&
        proto->RequiredLevel <= bot->GetLevel() &&
        bot->CanUseItem(proto) == EQUIP_ERR_OK)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        Item* eqItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
        ItemPrototype const* eqProto = eqItem ? eqItem->GetProto() : nullptr;

        float const newDps = CalcItemProtoDps(proto);
        float const oldDps = CalcItemProtoDps(eqProto);
        bool const majorUpgrade = isBareHandedMhWeapon ||
            !eqProto ||
            eqProto->Quality == ITEM_QUALITY_POOR ||
            (proto->ItemLevel >= eqProto->ItemLevel + 4 && newDps >= oldDps * 1.25f);

        if (majorUpgrade && context)
        {
            uint32 const lvl = bot->GetLevel();
            bool const mountGuardOk = (isBareHandedMhWeapon ||
                lvl < 38 ||
                AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount) == 0 ||
                !eqProto ||
                eqProto->Quality == ITEM_QUALITY_POOR ||
                proto->ItemLevel >= eqProto->ItemLevel + 10);

            if (mountGuardOk)
            {
                uint32 const rawMoney = bot->GetMoney();
                uint32 const repairNeed = AI_VALUE(uint32, "max repair cost");
                uint32 const ammoNeed = AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ammo);
                uint32 const spellNeed = AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::spells);
                uint32 const reserve = repairNeed + ammoNeed + std::min<uint32>(spellNeed, rawMoney / 3u);
                if (rawMoney > reserve)
                {
                    uint32 const spare = rawMoney - reserve;
                    uint32 const slice = (spare * 60u) / 100u;
                    uint32 const cap = lvl < 16 ? 2000u : (lvl < 20 ? 4500u : (lvl < 29 ? 8500u : (lvl < 38 ? 20000u : 30000u)));
                    budget = std::max<uint32>(budget, std::min<uint32>(slice, cap));
                }
            }
        }
    }

    return budget;
}

uint32 VendorHasUsefulItemValue::GetSpecialTradeskillVendorBudget(PlayerbotAI* ai, ItemPrototype const* proto, uint32 price, uint32 freeTradeskillMoney, uint32* outMaxHeld)
{
    uint32 const protoMaxStack = proto ? std::max<uint32>(1u, proto->GetMaxStackSize()) : 1u;
    if (outMaxHeld)
        *outMaxHeld = protoMaxStack;

    if (!ai || !proto)
        return freeTradeskillMoney;

    if (ai->HasCheat(BotCheatMask::gold))
        return 10000000u;

    if (freeTradeskillMoney >= price)
        return freeTradeskillMoney;

    if (!sPlayerbotAIConfig.livingEconomyOverhaul)
        return freeTradeskillMoney;

    if (NeedsProfessionReagentsValue::IsSecondarySkillBook(proto->ItemId))
    {
        if (outMaxHeld)
            *outMaxHeld = 1u;

        Player* bot = ai->GetBot();
        if (!bot)
            return 0u;

        uint32 const taughtSpell = ItemUsageValue::GetRecipeSpell(proto);
        if ((taughtSpell && bot->HasSpell(taughtSpell)) || bot->HasItemCount(proto->ItemId, 1, true))
            return 0u;

        return std::max<uint32>(freeTradeskillMoney, NeedsProfessionReagentsValue::GetSecondarySkillBookBudget(ai));
    }

    if (proto->Class != ITEM_CLASS_TRADE_GOODS &&
        proto->Class != ITEM_CLASS_REAGENT &&
        proto->Class != ITEM_CLASS_MISC)
        return freeTradeskillMoney;

    if (!ItemUsageValue::IsItemSoldByAnyVendor(proto) ||
        ItemUsageValue::IsItemSoldByAnyVendorButHasLimitedMaxCount(proto))
        return freeTradeskillMoney;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context)
        return freeTradeskillMoney;

    uint32 const buyStep = std::max<uint32>(1u, proto->BuyCount);
    uint32 const sliceTarget = (price <= 50u) ? 10u : ((price <= 200u) ? 5u : 3u);
    uint32 const maxHeld = std::min<uint32>(protoMaxStack, std::max<uint32>(buyStep, sliceTarget));
    if (outMaxHeld)
        *outMaxHeld = maxHeld;

    uint32 const heldCount = ai->GetInventoryItemsCountWithId(proto->ItemId);
    if (heldCount + buyStep > maxHeld)
        return 0u;

    uint32 const rawMoney = bot->GetMoney();
    uint32 const lvl = bot->GetLevel();
    uint32 const baseReserve = AI_VALUE(uint32, "max repair cost") +
        AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ammo);
    uint32 reserve = baseReserve;
#ifdef MANGOSBOT_ZERO
    if (lvl >= 30u)
    {
        uint32 const mountNeed = AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount);
        if (mountNeed > 0)
        {
            if (lvl < 40u && rawMoney <= baseReserve + mountNeed)
            {
                // 85% Protected Mount Vault at lvl 30-39: keep 85%+ of liquid gold locked for Apprentice Riding + Mount
                // while allowing up to 15s for vendor crafting threads, vials, coal, and spices so professions don't freeze.
                if (rawMoney <= baseReserve + 1 * GOLD)
                    return freeTradeskillMoney;
                uint32 const protectedVault = std::max<uint32>(baseReserve, static_cast<uint32>((static_cast<uint64>(rawMoney) * 85ull) / 100ull));
                uint32 const workingSpare = rawMoney > protectedVault ? (rawMoney - protectedVault) : 0u;
                return std::max<uint32>(freeTradeskillMoney, std::min<uint32>(workingSpare, 1500u));
            }
            reserve += mountNeed;
        }
    }
#endif
    if (rawMoney <= reserve)
        return freeTradeskillMoney;

    uint32 const spare = rawMoney - reserve;
    uint32 const levelCap = (lvl < 20u) ? 500u : ((lvl < 40u) ? 2500u : 10000u);
    return std::max<uint32>(freeTradeskillMoney, std::min<uint32>(spare / 3u, levelCap));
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
            uint32 const budgetMoney = GetSpecialEquipVendorBudget(ai, proto, price, freeGearMoney, freeMountMoney, freeAmmoMoney);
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

            if (sPlayerbotAIConfig.livingEconomyOverhaul &&
                proto->Class == ITEM_CLASS_ARMOR &&
                proto->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD &&
                ItemUsageValue::NeedsReserveTankShield(bot, proto))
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
                    : GetSpecialTradeskillVendorBudget(ai, proto, price, freeMoney[ItemUsage::ITEM_USAGE_SKILL]);
                if (price <= reagentBudget)
                    return true;
            }

            ItemUsage usage = AI_VALUE2_LAZY(ItemUsage, "item usage", vendorItem->item);
            bool const isReserveShield = sPlayerbotAIConfig.livingEconomyOverhaul &&
                proto->Class == ITEM_CLASS_ARMOR &&
                proto->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD &&
                ItemUsageValue::NeedsReserveTankShield(bot, proto);

            auto moneyIt = freeMoney.find(isReserveShield ? ItemUsage::ITEM_USAGE_EQUIP : usage);
            uint32 budgetMoney = moneyIt != freeMoney.end() ? moneyIt->second : 0;
            if (usage == ItemUsage::ITEM_USAGE_EQUIP || isReserveShield)
                budgetMoney = GetSpecialEquipVendorBudget(ai, proto, price, freeMoney[ItemUsage::ITEM_USAGE_EQUIP], freeMountMoney, freeMoney[ItemUsage::ITEM_USAGE_AMMO]);
            else if (usage == ItemUsage::ITEM_USAGE_SKILL)
                budgetMoney = GetSpecialTradeskillVendorBudget(ai, proto, price, freeMoney[ItemUsage::ITEM_USAGE_SKILL]);
            if (moneyIt == freeMoney.end() || price > budgetMoney)
                continue;

            return true;
        }
    }

    return false;
}