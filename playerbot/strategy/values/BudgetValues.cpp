#include "playerbot/playerbot.h"
#include "BudgetValues.h"
#include "ItemUsageValue.h"
#include "MountValues.h"

using namespace ai;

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
    NeedMoneyFor needMoneyFor = NeedMoneyFor(stoi(getQualifier()));

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    uint32 moneyWanted = 0;

    uint32 level = bot->GetLevel();

    switch (needMoneyFor)
    {
    case NeedMoneyFor::none:
        moneyWanted = 0;
        break;
    case NeedMoneyFor::repair:
        moneyWanted = AI_VALUE(uint32, "max repair cost");
        break;
    case NeedMoneyFor::ammo:
        if (bot->getClass() == CLASS_HUNTER)
            moneyWanted = (level * level * level) / 10; //Or level^3 (1s @ lvl10, 30s @ lvl30, 2g @ lvl60, 5g @ lvl80): Todo replace (should be best ammo buyable x 8 stacks cost)
        else if (bot->getClass() == CLASS_WARRIOR)
            moneyWanted = (level * level * level) / 40; // Small reserve for pulling thrown weapons / arrows / bullets (~25c @ lvl10, ~6.75s @ lvl30, ~54s @ lvl60)
        else
            moneyWanted = 0;
        break;
    case NeedMoneyFor::spells:
        moneyWanted = AI_VALUE2(uint32, "train cost", TRAINER_TYPE_CLASS);
        break;
    case NeedMoneyFor::travel:
        moneyWanted = bot->isTaxiCheater() ? 0 : 1500; //15s for traveling half a continent. Todo: Add better calculation (Should be ???)
        break;
    case NeedMoneyFor::gear:
        moneyWanted = level * level * level; //Or level^3 (10s @ lvl10, 3g @ lvl30, 20g @ lvl60, 50g @ lvl80): Todo replace (Should be ~total cost of all >green gear equiped)
        break;
    case NeedMoneyFor::consumables:
        moneyWanted = (level * level * level) / 10; //Or level^3 (1s @ lvl10, 30s @ lvl30, 2g @ lvl60, 5g @ lvl80): Todo replace (Should be best food/drink x 2 stacks cost)
        break;
    case NeedMoneyFor::guild:
        if (ai->HasStrategy("guild", BotState::BOT_STATE_NON_COMBAT))
        {
            if (bot->GetGuildId())
            {
                bool const canReserveTabard = sPlayerbotAIConfig.livingEconomyOverhaul
                    ? (bot->GetLevel() >= 40 && bot->GetMoney() >= 5 * GOLD)
                    : (bot->GetLevel() > 20);
                if (canReserveTabard)
                    moneyWanted = AI_VALUE2(uint32, "item count", chat->formatQItem(5976)) ? 0 : 10000; //1g (tabard)
            }
            else if (bot->GetLevel() > 10)
                moneyWanted = AI_VALUE2(uint32, "item count", chat->formatQItem(5863)) ? 0 : 1000; //10s (guild charter)
        }
        break;
    case NeedMoneyFor::skilltraining:
        moneyWanted = AI_VALUE2(uint32, "train cost", TRAINER_TYPE_TRADESKILLS);
        break;
    case NeedMoneyFor::tradeskill:
        moneyWanted = (level * level * level); //Or level^3 (10s @ lvl10, 3g @ lvl30, 20g @ lvl60, 50g @ lvl80): Todo replace (Should be buyable reagents that combined allow crafting of usefull items)
        break;
    case NeedMoneyFor::ah:
    {
        //Save deposit needed for all items the bot wants to AH.
        uint32 time;
#ifdef MANGOSBOT_ZERO
        time = 8 * HOUR;
#else
        time = 12 * HOUR;
#endif
        float totalDeposit = 0;
        for (auto item : AI_VALUE2(std::list<Item*>, "inventory items", "usage " + std::to_string((uint8)ItemUsage::ITEM_USAGE_AH)))
        {
            float deposit = float(item->GetProto()->SellPrice * item->GetCount() * (time / MIN_AUCTION_TIME));

#ifdef MANGOSBOT_ZERO
            if (sPlayerbotAIConfig.professionProgressionFixes)
                deposit = deposit * 5.0f / 100.0f;
            else
                deposit = deposit * 15 * 3.0f / 100.0f;
#else
            deposit = deposit * 15 * 3.0f / 100.0f;
#endif

            float min_deposit = float(sWorld.getConfig(CONFIG_UINT32_AUCTION_DEPOSIT_MIN));

            if (deposit < min_deposit)
                deposit = min_deposit;

            deposit *= sWorld.getConfig(CONFIG_FLOAT_RATE_AUCTION_DEPOSIT);

            totalDeposit += deposit;
        }

        for (auto item : AI_VALUE2(std::list<Item*>, "inventory items", "usage " + std::to_string((uint8)ItemUsage::ITEM_USAGE_BROKEN_AH)))
        {
            float deposit = float(item->GetProto()->SellPrice * item->GetCount() * (time / MIN_AUCTION_TIME));

#ifdef MANGOSBOT_ZERO
            if (sPlayerbotAIConfig.professionProgressionFixes)
                deposit = deposit * 5.0f / 100.0f;
            else
                deposit = deposit * 15 * 3.0f / 100.0f;
#else
            deposit = deposit * 15 * 3.0f / 100.0f;
#endif

            float min_deposit = float(sWorld.getConfig(CONFIG_UINT32_AUCTION_DEPOSIT_MIN));

            if (deposit < min_deposit)
                deposit = min_deposit;

            deposit *= sWorld.getConfig(CONFIG_FLOAT_RATE_AUCTION_DEPOSIT);

            totalDeposit += deposit;

            uint32 maxDurability = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
            if (!maxDurability)
                continue;

            uint32 curDurability = item->GetUInt32Value(ITEM_FIELD_DURABILITY);

            uint32 LostDurability = maxDurability - curDurability;

            if (LostDurability == 0)
                continue;

            ItemPrototype const* ditemProto = item->GetProto();

            DurabilityCostsEntry const* dcost = sDurabilityCostsStore.LookupEntry(ditemProto->ItemLevel);
            if (!dcost)
                continue;

            uint32 dQualitymodEntryId = (ditemProto->Quality + 1) * 2;
            DurabilityQualityEntry const* dQualitymodEntry = sDurabilityQualityStore.LookupEntry(dQualitymodEntryId);
            if (!dQualitymodEntry)
                continue;

            uint32 dmultiplier = dcost->multiplier[ItemSubClassToDurabilityMultiplierId(ditemProto->Class, ditemProto->SubClass)];
            uint32 costs = uint32(LostDurability * dmultiplier * double(dQualitymodEntry->quality_mod));

            totalDeposit += costs;
        }

        return totalDeposit;
        break;
    }
    case NeedMoneyFor::mount:
    {
        uint32 maxMountSpeed = 0;
        uint32 maxFlyMountSpeed = 0;

        for (auto& mount : AI_VALUE(std::vector<MountValue>, "mount list"))
        {
            if (mount.GetSpeed(false) > maxMountSpeed)
            {
                maxMountSpeed = mount.GetSpeed(false);
                maxFlyMountSpeed = mount.GetSpeed(true);
            }
        }

#ifdef MANGOSBOT_ZERO
        const uint8 basicRidingLevel = 40;
        const uint8 epicRidingLevel = 60;
        const uint8 basicFlyingRidingLevel = 0;
        const uint8 EpicFlyingRidingLevel = 0;
        // Patch 1.12.1 ClassicDB riding prices: Apprentice Riding (33389) = 90g + 60% mount = 10g (100g total);
        // Journeyman Riding (33392) = 900g + 100% mount = 100g (1000g total).
        const uint32 basicMountCost = 10 * GOLD;
        const uint32 epicMountCost = 100 * GOLD;
        const uint32 flyingMountCost = 0;
        const uint32 epicFlyingMountCost = 0;

        bool const classHasFreeMount = sPlayerbotAIConfig.autoLearnQuestSpells &&
            (bot->getClass() == CLASS_PALADIN || bot->getClass() == CLASS_WARLOCK);
        if (classHasFreeMount)
            return 0;

        moneyWanted = AI_VALUE2(uint32, "train cost", TRAINER_TYPE_MOUNTS);

        if (sPlayerbotAIConfig.livingEconomyOverhaul && maxMountSpeed < 59 &&
            level >= 30 && level < basicRidingLevel)
        {
            // Progressive savings ramp toward 100g total (90g Apprentice Riding + 10g mount): 10g @30 -> 100g @39
            moneyWanted += ((level - 29u) * (100u * GOLD)) / 10u;
        }
        if (sPlayerbotAIConfig.livingEconomyOverhaul && sPlayerbotAIConfig.smartQuestMilestones &&
            maxMountSpeed >= 59 && maxMountSpeed < 99 &&
            level >= 55 && level < epicRidingLevel)
        {
            // Progressive savings ramp toward 1000g total (900g Journeyman Riding + 100g mount): 150g @55 -> 750g @59
            moneyWanted += (level - 54u) * (150u * GOLD);
        }
#else
        moneyWanted = AI_VALUE2(uint32, "train cost", TRAINER_TYPE_MOUNTS);
#endif
#ifdef MANGOSBOT_ONE
        const uint8 basicRidingLevel = 30;
        const uint8 epicRidingLevel = 60;
        const uint8 basicFlyingRidingLevel = 70;
        const uint8 EpicFlyingRidingLevel = 70;
        const uint32 basicMountCost = 950 * SILVER;
        const uint32 epicMountCost = 40 * GOLD;
        const uint32 flyingMountCost = 100 * GOLD;
        const uint32 epicFlyingMountCost = 200 * GOLD;
#endif
#ifdef MANGOSBOT_TWO
        const uint8 basicRidingLevel = 20;
        const uint8 epicRidingLevel = 40;
        const uint8 basicFlyingRidingLevel = 60;
        const uint8 EpicFlyingRidingLevel = 70;
        const uint32 basicMountCost = 90 * SILVER;
        const uint32 epicMountCost = 9 * GOLD;
        const uint32 flyingMountCost = 40 * GOLD;
        const uint32 epicFlyingMountCost = 80 * GOLD;
#endif

        if (level >= basicRidingLevel && maxMountSpeed < 59)
                moneyWanted += basicMountCost;
        if (level >= epicRidingLevel && maxMountSpeed < 99)
                moneyWanted += epicMountCost;
        if (basicFlyingRidingLevel > 0 && level >= basicFlyingRidingLevel && maxFlyMountSpeed < 99)
                moneyWanted += flyingMountCost;
        if (EpicFlyingRidingLevel > 0 && level >= EpicFlyingRidingLevel && maxFlyMountSpeed < 279)
                moneyWanted += epicFlyingMountCost;
        //todo Wotlk frozen weather flying.
        break;
    }
    }

    return moneyWanted;
};

uint32 TotalMoneyNeededForValue::Calculate()
{
    NeedMoneyFor needMoneyFor = NeedMoneyFor(stoi(getQualifier()));

    uint32 moneyWanted = AI_VALUE2(uint32, "money needed for", (uint32)needMoneyFor);

    auto needPtr = std::find(saveMoneyFor.begin(), saveMoneyFor.end(), needMoneyFor);

    while (needPtr != saveMoneyFor.begin())
    {
        needPtr--;

        NeedMoneyFor alsoNeed = *needPtr;

        moneyWanted = moneyWanted + AI_VALUE2(uint32, "money needed for", (uint32)alsoNeed);
    }

    return moneyWanted;
}

bool HasAllMoneyForValue::Calculate()
{
    uint32 money = bot->GetMoney();

    if (ai->HasCheat(BotCheatMask::gold))
        return true;

    uint32 needMoney;

    if (ai->HasActivePlayerMaster())
        needMoney = AI_VALUE2(uint32, "money needed for", getQualifier());
    else if (sPlayerbotAIConfig.livingEconomyOverhaul && !getQualifier().empty() && NeedMoneyFor(stoi(getQualifier())) == NeedMoneyFor::mount)
    {
        // Never let a 36-47g backlog of untrained class spells block buying Riding or a Mount once 100g/1000g is saved.
        needMoney =
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::repair) +
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ammo) +
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ah) +
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount);
    }
    else
        needMoney = AI_VALUE2(uint32, "total money needed for", getQualifier());

    if (needMoney <= money)
        return true;

    return false;
}


static bool HasCappedTrainableSkill(Player* bot)
{
    if (!bot)
        return false;

    static constexpr uint32 kTrainableSkills[] = {
        SKILL_FIRST_AID, SKILL_BLACKSMITHING, SKILL_LEATHERWORKING,
        SKILL_ALCHEMY, SKILL_HERBALISM, SKILL_COOKING, SKILL_MINING,
        SKILL_TAILORING, SKILL_ENGINEERING, SKILL_ENCHANTING,
        SKILL_FISHING, SKILL_SKINNING
    };

    for (uint32 sk : kTrainableSkills)
    {
        uint32 const cur = bot->GetSkillValue(sk);
        uint32 const mx = bot->GetSkillMax(sk);
        if (cur > 0 && cur >= mx && mx < 300)
            return true;
    }

    return false;
}

uint32 FreeMoneyForValue::Calculate() 
{
    uint32 money = bot->GetMoney();

    if (ai->HasCheat(BotCheatMask::gold))
        return 10000000;

    if (ai->HasActivePlayerMaster())
        return money;

    if (sPlayerbotAIConfig.livingEconomyOverhaul && !getQualifier().empty() && NeedMoneyFor(stoi(getQualifier())) == NeedMoneyFor::mount)
    {
        uint32 const essentialReserve =
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::repair) +
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ammo) +
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ah);
        return money > essentialReserve ? (money - essentialReserve) : 0u;
    }

    if (sPlayerbotAIConfig.livingEconomyOverhaul && !getQualifier().empty() && NeedMoneyFor(stoi(getQualifier())) == NeedMoneyFor::skilltraining)
    {
        uint32 const repairAndAmmo =
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::repair) +
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ammo);

        // When any profession is hard-capped (75/75, 150/150, 225/225), never let a cumulative
        // class-spell or mount backlog starve the Journeyman/Expert/Artisan rank-up.
        if (HasCappedTrainableSkill(bot))
            return money > repairAndAmmo ? (money - repairAndAmmo) : 0;

        uint32 const spellsReserve = std::min<uint32>(
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::spells),
            money / 2u);
        uint32 essentialReserve = repairAndAmmo + spellsReserve;
#ifdef MANGOSBOT_ZERO
        if (bot->GetLevel() >= 32)
            essentialReserve += AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount);
#endif
        return money > essentialReserve ? (money - essentialReserve) : 0;
    }

    if (sPlayerbotAIConfig.endgameEconomyAndResistance && !getQualifier().empty() &&
        NeedMoneyFor(stoi(getQualifier())) == NeedMoneyFor::tradeskill &&
        bot->GetLevel() >= 40)
    {
        uint32 const repairAndAmmoAndAh =
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::repair) +
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ammo) +
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ah);
        uint32 const spellsReserve = std::min<uint32>(
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::spells),
            money / 2u);
        uint32 essentialReserve = repairAndAmmoAndAh + spellsReserve +
            AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount);
        return money > essentialReserve ? (money - essentialReserve) : 0u;
    }

    uint32 savedMoney = AI_VALUE2(uint32, "total money needed for", getQualifier()) - AI_VALUE2(uint32, "money needed for", getQualifier());

    if (savedMoney > money)
    {
        if (sPlayerbotAIConfig.livingEconomyOverhaul && !getQualifier().empty() &&
            NeedMoneyFor(stoi(getQualifier())) == NeedMoneyFor::consumables &&
            bot->GetLevel() >= 20)
        {
            // Keep a <= 40s sustenance micro-slice for vendor water, food, potions, and poison reagents during the lvl 30-39 mount ramp.
            uint32 const essentialRepairAmmo =
                AI_VALUE(uint32, "repair cost") +
                AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ammo);
            if (money > essentialRepairAmmo + 1 * GOLD)
            {
                uint32 const sustenanceSlice = (money - essentialRepairAmmo) / 10u;
                return std::min<uint32>(sustenanceSlice, 40 * SILVER);
            }
        }
        return 0;
    }

    return money - savedMoney;
};