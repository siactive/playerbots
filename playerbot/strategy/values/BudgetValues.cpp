#include "playerbot/playerbot.h"
#include "BudgetValues.h"
#include "ItemUsageValue.h"
#include "MountValues.h"
#include "playerbot/BotBudgetPlanner.h"

using namespace ai;

namespace
{
    bool MapNeedMoneyForToCategory(NeedMoneyFor need, BudgetCategory& outCat)
    {
        switch (need)
        {
            case NeedMoneyFor::repair:        outCat = BudgetCategory::Repair;        return true;
            case NeedMoneyFor::ammo:          outCat = BudgetCategory::Ammo;          return true;
            case NeedMoneyFor::spells:        outCat = BudgetCategory::ClassSpells;   return true;
            case NeedMoneyFor::travel:        outCat = BudgetCategory::Travel;        return true;
            case NeedMoneyFor::consumables:   outCat = BudgetCategory::Sustenance;    return true;
            case NeedMoneyFor::gear:          outCat = BudgetCategory::GearUpgrade;   return true;
            case NeedMoneyFor::guild:         outCat = BudgetCategory::GuildShare;    return true;
            case NeedMoneyFor::skilltraining: outCat = BudgetCategory::SkillTraining; return true;
            case NeedMoneyFor::tradeskill:    outCat = BudgetCategory::AhTradeGoods;  return true;
            case NeedMoneyFor::ah:            outCat = BudgetCategory::AhDeposit;     return true;
            case NeedMoneyFor::mount:         outCat = BudgetCategory::Mount;         return true;
            default:                          return false;
        }
    }
}

uint32 RepairCostValue::RepairCost(const Item* item, bool fullCost)
{
    uint32 maxDurability = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
    if (!maxDurability)
        return 0;

    uint32 curDurability = item->GetUInt32Value(ITEM_FIELD_DURABILITY);

    uint32 LostDurability = maxDurability;
        
    if (!fullCost)
    {
        LostDurability = LostDurability - curDurability;

        if (LostDurability == 0)
            return 0;
    }

    ItemPrototype const* ditemProto = item->GetProto();

    DurabilityCostsEntry const* dcost = sDurabilityCostsStore.LookupEntry(ditemProto->ItemLevel);
    if (!dcost)
        return 0;

    uint32 dQualitymodEntryId = (ditemProto->Quality + 1) * 2;
    DurabilityQualityEntry const* dQualitymodEntry = sDurabilityQualityStore.LookupEntry(dQualitymodEntryId);
    if (!dQualitymodEntry)
        return 0;

    uint32 dmultiplier = dcost->multiplier[ItemSubClassToDurabilityMultiplierId(ditemProto->Class, ditemProto->SubClass)];

    return uint32(LostDurability * dmultiplier * double(dQualitymodEntry->quality_mod));
}

uint32 RepairCostValue::Calculate()
{
    uint32 TotalCost = 0;
    for (int i = EQUIPMENT_SLOT_START; i < INVENTORY_SLOT_ITEM_END; ++i)
    {
        uint16 pos = ((INVENTORY_SLOT_BAG_0 << 8) | i);
        
        Item* item = bot->GetItemByPos(pos);

        if (!item)
            continue;

        TotalCost += RepairCost(item);
    }

    return TotalCost;
}

uint32 MaxGearRepairCostValue::Calculate()
{
    uint32 TotalCost = 0;
    for (int i = EQUIPMENT_SLOT_START; i < INVENTORY_SLOT_ITEM_END; ++i)
    {
        uint16 pos = ((INVENTORY_SLOT_BAG_0 << 8) | i);
        Item* item = bot->GetItemByPos(pos);

        if (!item)
            continue;

        uint32 maxDurability = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
        if (!maxDurability)
            continue;

        uint32 curDurability = item->GetUInt32Value(ITEM_FIELD_DURABILITY);

        if (i >= EQUIPMENT_SLOT_END && curDurability >= maxDurability) //Only count items equiped or already damanged.
            continue;        

        TotalCost += RepairCost(item, true);
    }

    return TotalCost;
}

uint32 MinRepairCostValue::Calculate()
{
    std::vector<uint8> importantSlots = { EQUIPMENT_SLOT_MAINHAND , EQUIPMENT_SLOT_RANGED, EQUIPMENT_SLOT_OFFHAND };
    uint32 minBrokenWeaponCost = UINT32_MAX;
    for (uint32 slot : importantSlots)
    {
        uint16 pos = ((INVENTORY_SLOT_BAG_0 << 8) | slot);
        Item* item = bot->GetItemByPos(pos);

        if (!item)
            continue;

        uint32 maxDurability = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
        if (!maxDurability)
            continue;

        uint32 curDurability = item->GetUInt32Value(ITEM_FIELD_DURABILITY);
        if (curDurability > 0)
            continue;

        uint32 cost = RepairCost(item);
        if (cost > 0 && cost < minBrokenWeaponCost)
            minBrokenWeaponCost = cost;
    }

    if (minBrokenWeaponCost != UINT32_MAX)
        return minBrokenWeaponCost; // Cheapest broken equipped weapon.

    // DurabilityRepairAll repairs affordable items slot-by-slot, so only require enough copper
    // to repair at least one broken (or damaged) equipped item rather than all 35 slots at once.
    uint32 minBrokenEquipCost = UINT32_MAX;
    uint32 minDamagedEquipCost = UINT32_MAX;
    for (int i = EQUIPMENT_SLOT_START; i < EQUIPMENT_SLOT_END; ++i)
    {
        uint16 pos = ((INVENTORY_SLOT_BAG_0 << 8) | i);
        Item* item = bot->GetItemByPos(pos);
        if (!item)
            continue;

        uint32 maxDurability = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
        if (!maxDurability)
            continue;

        uint32 curDurability = item->GetUInt32Value(ITEM_FIELD_DURABILITY);
        if (curDurability >= maxDurability)
            continue;

        uint32 cost = RepairCost(item);
        if (cost == 0)
            continue;

        if (curDurability == 0 && cost < minBrokenEquipCost)
            minBrokenEquipCost = cost;
        if (cost < minDamagedEquipCost)
            minDamagedEquipCost = cost;
    }

    if (minBrokenEquipCost != UINT32_MAX)
        return minBrokenEquipCost;
    if (minDamagedEquipCost != UINT32_MAX)
        return minDamagedEquipCost;

    uint32 minDamagedBagCost = UINT32_MAX;
    for (int i = EQUIPMENT_SLOT_END; i < INVENTORY_SLOT_ITEM_END; ++i)
    {
        uint16 pos = ((INVENTORY_SLOT_BAG_0 << 8) | i);
        Item* item = bot->GetItemByPos(pos);
        if (!item)
            continue;

        uint32 maxDurability = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
        if (!maxDurability)
            continue;

        uint32 curDurability = item->GetUInt32Value(ITEM_FIELD_DURABILITY);
        if (curDurability >= maxDurability)
            continue;

        uint32 cost = RepairCost(item);
        if (cost > 0 && cost < minDamagedBagCost)
            minDamagedBagCost = cost;
    }

    return (minDamagedBagCost != UINT32_MAX) ? minDamagedBagCost : 0;
}



uint32 MoneyNeededForValue::Calculate()
{
    if (getQualifier().empty())
        return 0;

    NeedMoneyFor const needMoneyFor = NeedMoneyFor(stoi(getQualifier()));
    if (needMoneyFor == NeedMoneyFor::none || needMoneyFor == NeedMoneyFor::anything)
        return 0;

    if (needMoneyFor == NeedMoneyFor::guild)
    {
        if (ai->HasStrategy("guild", BotState::BOT_STATE_NON_COMBAT))
        {
            if (bot->GetGuildId())
            {
                bool const canReserveTabard = sPlayerbotAIConfig.livingEconomyOverhaul
                    ? (bot->GetLevel() >= 40 && bot->GetMoney() >= 5 * GOLD)
                    : (bot->GetLevel() > 20);
                if (canReserveTabard)
                    return AI_VALUE2(uint32, "item count", chat->formatQItem(5976)) ? 0u : 10000u;
            }
            else if (bot->GetLevel() > 10)
            {
                return AI_VALUE2(uint32, "item count", chat->formatQItem(5863)) ? 0u : 1000u;
            }
        }
        return 0;
    }

    BudgetCategory cat = BudgetCategory::Repair;
    if (MapNeedMoneyForToCategory(needMoneyFor, cat))
        return BotBudgetPlanner::GetMoneyNeededFor(ai, cat);

    return 0;
}

uint32 TotalMoneyNeededForValue::Calculate()
{
    if (getQualifier().empty())
        return 0;

    NeedMoneyFor const needMoneyFor = NeedMoneyFor(stoi(getQualifier()));
    BotBudgetSnapshot const snap = BotBudgetPlanner::ComputeBudget(ai);

    auto getNeed = [&](NeedMoneyFor n) -> uint32
    {
        if (n == NeedMoneyFor::guild)
            return AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::guild);
        BudgetCategory cat = BudgetCategory::Repair;
        return MapNeedMoneyForToCategory(n, cat) ? BotBudgetPlanner::GetMoneyNeededFor(ai, cat, snap) : 0u;
    };

    uint64 total = getNeed(needMoneyFor);

    auto needPtr = std::find(saveMoneyFor.begin(), saveMoneyFor.end(), needMoneyFor);
    while (needPtr != saveMoneyFor.begin())
    {
        --needPtr;
        total += getNeed(*needPtr);
    }

    return total > UINT32_MAX ? UINT32_MAX : static_cast<uint32>(total);
}

bool HasAllMoneyForValue::Calculate()
{
    if (ai->HasCheat(BotCheatMask::gold))
        return true;

    if (getQualifier().empty())
        return true;

    NeedMoneyFor const needMoneyFor = NeedMoneyFor(stoi(getQualifier()));
    if (needMoneyFor == NeedMoneyFor::none || needMoneyFor == NeedMoneyFor::anything)
        return true;

    if (ai->HasActivePlayerMaster())
        return AI_VALUE2(uint32, "money needed for", getQualifier()) <= bot->GetMoney();

    BudgetCategory cat = BudgetCategory::Repair;
    if (needMoneyFor != NeedMoneyFor::guild && MapNeedMoneyForToCategory(needMoneyFor, cat))
        return BotBudgetPlanner::HasAllMoneyFor(ai, cat);

    return AI_VALUE2(uint32, "total money needed for", getQualifier()) <= bot->GetMoney();
}

uint32 FreeMoneyForValue::Calculate()
{
    if (ai->HasCheat(BotCheatMask::gold))
        return 10000000;

    if (ai->HasActivePlayerMaster())
        return bot->GetMoney();

    if (getQualifier().empty())
        return 0;

    NeedMoneyFor const needMoneyFor = NeedMoneyFor(stoi(getQualifier()));
    BudgetCategory cat = BudgetCategory::Repair;
    if (MapNeedMoneyForToCategory(needMoneyFor, cat))
        return BotBudgetPlanner::GetFreeMoneyFor(ai, cat);

    // NeedMoneyFor::anything / none -> pure post-reserve surplus.
    return BotBudgetPlanner::GetFreeMoneyFor(ai, BudgetCategory::GuildShare);
}