
#include "MaintenanceValues.h"
#include "Mails/Mail.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/RandomPlayerbotMgr.h"
#include "playerbot/strategy/values/CraftValues.h"
#include "playerbot/strategy/values/GuildValues.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "playerbot/strategy/values/QuestValues.h"

using namespace ai;

bool CanRepairValue::HasBrokenEquippedWeapon(Player const* bot)
{
    if (!bot)
        return false;

    static constexpr uint8 kWeaponSlots[] = { EQUIPMENT_SLOT_MAINHAND, EQUIPMENT_SLOT_RANGED, EQUIPMENT_SLOT_OFFHAND };
    for (uint8 slot : kWeaponSlots)
    {
        Item* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        if (!item)
            continue;

        uint32 const maxDur = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
        if (maxDur > 0 && item->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0)
            return true;
    }

    return false;
}

bool CanRepairValue::Calculate()
{
    if (!ai->HasStrategy("rpg maintenance", BotState::BOT_STATE_NON_COMBAT))
        return false;

    if (AI_VALUE(uint8, "durability") >= 100 &&
        AI_VALUE(uint8, "durability inventory") >= 100 &&
        AI_VALUE(uint8, "lowest durability") >= 100)
        return false;

    uint32 const minCost = AI_VALUE(uint32, "min repair cost");
    uint32 const freeMoney = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::repair);
    if (minCost > 0 && minCost <= freeMoney)
        return true;

    // Emergency poverty escape: if an autonomous random bot has a 0-durability equipped weapon,
    // nothing left to vendor, and no claimable mail gold, let it visit a Repair NPC so RepairAllAction
    // can drain its remaining copper and restore the broken weapon rather than bricking at 0 DPS.
    if (!ai->HasRealPlayerMaster() &&
        HasBrokenEquippedWeapon(bot) &&
        !AI_VALUE(bool, "can sell") &&
        !(AI_VALUE(bool, "can get mail") && AI_VALUE(bool, "should get mail")))
    {
        return true;
    }

    return false;
}

bool ShouldAHSellValue::Calculate() 
{
    bool const bagsFull = ShouldSellValue::Calculate();

    if (!sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        if (bagsFull) //We need space so we want to try to AH items anyway.
            return true;
    }

    std::list<Item*> items = AI_VALUE2(std::list<Item*>, "inventory items", "inventory");

    if (sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        uint8 const bagSpace = AI_VALUE(uint8, "bag space");

        if (!ai->HasRealPlayerMaster())
        {
            time_t const lastEmpty = AI_VALUE2_EXISTS(time_t, "manual time", "last ah sell empty", 0);
            if (lastEmpty && (time(nullptr) - lastEmpty) < 1200 && bagSpace < 90)
                return false;
        }

        bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
        if (inCapital && bagsFull)
            return true;

        if (inCapital || bagsFull)
        {
            bool const levelingCapitalCalm = inCapital && bot->GetLevel() < DEFAULT_MAX_LEVEL && bagSpace < 75;
            uint32 const minStackCount = !inCapital ? 6u : (levelingCapitalCalm ? 5u : 2u);
            uint32 const minAhItems = !inCapital ? 4u : (levelingCapitalCalm ? 4u : 2u);
            bool const allowLowSupplySingle = inCapital && (!levelingCapitalCalm || !NeedQuestObjectiveValue::HasIncompleteObjective(ai));
            uint32 ahItemCount = 0;

            for (auto& item : items)
            {
                if (!item)
                    continue;

                ItemUsage usage = AI_VALUE2(ItemUsage, "item usage", ItemQualifier(item).GetQualifier());
                if (usage != ItemUsage::ITEM_USAGE_AH)
                    continue;

                ++ahItemCount;
                ItemPrototype const* proto = item->GetProto();
                if (proto && (
                    proto->Quality >= ITEM_QUALITY_UNCOMMON ||
                    proto->Class == ITEM_CLASS_RECIPE ||
                    CraftSpellsValue::IsMarketFinishedGood(proto) ||
                    (proto->Class == ITEM_CLASS_TRADE_GOODS &&
                        (item->GetCount() >= minStackCount ||
                         (allowLowSupplySingle && !ItemUsageValue::IsItemSoldByAnyVendor(proto) &&
                          ItemUsageValue::GetFactionAHListingCount(proto, bot) < 15u)))))
                    return true;

                if (ahItemCount >= minAhItems)
                    return true;
            }

            // Emergency bag-relief valve: if an open-world bot is critically full (>=95%)
            // with zero local vendorable items, allow an AH trip to free space.
            if (!inCapital && bagsFull && ahItemCount >= 1 &&
                !AI_VALUE(bool, "can sell") && bagSpace >= 95)
                return true;
        }

        bool const canGroupAhTrip = !bot->GetGroup() ||
            (ai->IsGroupLeader() && !ai->HasRealPlayerMaster() &&
             !sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot) &&
             !sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot));

        if (!inCapital && !bagsFull && canGroupAhTrip)
        {
            time_t const lastRawTrip = AI_VALUE2_EXISTS(time_t, "manual time", "last openworld rawmat ah trip", 0);
            time_t const elapsed = lastRawTrip ? (time(nullptr) - lastRawTrip) : 2700;
            if (!lastRawTrip || elapsed >= 1800)
            {
                bool const allowNormal = (!lastRawTrip || elapsed >= 2700);
                uint32 rawMatTotal = 0;
                uint32 scarceRawMatTotal = 0;
                for (auto& item : items)
                {
                    if (!item)
                        continue;

                    ItemPrototype const* proto = item->GetProto();
                    if (!proto || proto->Class != ITEM_CLASS_TRADE_GOODS || ItemUsageValue::IsItemSoldByAnyVendor(proto))
                        continue;

                    ItemUsage usage = AI_VALUE2(ItemUsage, "item usage", ItemQualifier(item).GetQualifier());
                    if (usage != ItemUsage::ITEM_USAGE_AH)
                        continue;

                    uint32 const cnt = item->GetCount();
                    rawMatTotal += cnt;
                    uint32 const factionLots = ItemUsageValue::GetFactionAHListingCount(proto, bot);
                    if (factionLots < 5u)
                    {
                        scarceRawMatTotal += cnt;
                        if (cnt >= 3u || scarceRawMatTotal >= 6u)
                            return true;
                    }
                    if (allowNormal && (rawMatTotal >= 12u || (cnt >= 8u && factionLots < 15u)))
                        return true;
                }
            }
        }
    }

    for (auto& item : items)
    {
        if (!item->GetUInt32Value(ITEM_FIELD_DURABILITY)) //Does the item need to be repaired?
            continue;

        uint32 maxDurability = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);

        ItemPrototype const* ditemProto = item->GetProto();

        DurabilityCostsEntry const* dcost = sDurabilityCostsStore.LookupEntry(ditemProto->ItemLevel);
        if (!dcost)
            continue;

        uint32 dQualitymodEntryId = (ditemProto->Quality + 1) * 2;
        DurabilityQualityEntry const* dQualitymodEntry = sDurabilityQualityStore.LookupEntry(dQualitymodEntryId);
        if (!dQualitymodEntry)
            continue;

        uint32 dmultiplier = dcost->multiplier[ItemSubClassToDurabilityMultiplierId(ditemProto->Class, ditemProto->SubClass)];
        uint32 costs = uint32(maxDurability * dmultiplier * double(dQualitymodEntry->quality_mod));

        if (bot->GetMoney() && (costs * 100) / bot->GetMoney() <= 1) //Would repairing this item use more than 1% of our current gold?
            continue;

        if (!WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL)) //We are not in a city so not easy to repair now.

        if (bot->GetMoney() && (costs * 100) / bot->GetMoney() <= 10) //Would repairing this item use more than 10% of our current gold?
                continue;

        ItemUsage usage = AI_VALUE2(ItemUsage, "item usage", ItemQualifier(item).GetQualifier());

        if (usage != ItemUsage::ITEM_USAGE_AH && usage != ItemUsage::ITEM_USAGE_BROKEN_AH) //Do we want to AH this item?
            continue;

        return true; //We have an item that can be damaged (and gives significant repair cost) that we want to auction. We should auction it now!
    }

    return false;
}


bool CanGetMailValue::HasLootableMailItem(Player* bot, Mail const* mail, std::unordered_map<uint32, uint32> const* pendingCounts)
{
    if (!bot || !mail || mail->items.empty())
        return false;

    for (MailItemInfo const& info : mail->items)
    {
        Item* mItem = bot->GetMItem(info.item_guid);
        ItemPrototype const* proto = mItem ? mItem->GetProto() : sObjectMgr.GetItemPrototype(info.item_template);
        if (!proto)
            continue;

        uint32 const addCnt = mItem ? mItem->GetCount() : 1u;
        uint32 pending = 0u;
        if (pendingCounts)
        {
            auto it = pendingCounts->find(proto->ItemId);
            if (it != pendingCounts->end())
                pending = it->second;
        }

        if (proto->MaxCount == 0 ||
            bot->GetItemCount(proto->ItemId, true) + pending + addCnt <= static_cast<uint32>(proto->MaxCount))
            return true;
    }

    return false;
}

bool CanGetMailValue::Calculate() {
    if (!ai->HasStrategy("rpg vendor", BotState::BOT_STATE_NON_COMBAT))
        return false;

    bool const bagsFull = AI_VALUE(bool, "should sell");
    if (bagsFull && !sPlayerbotAIConfig.livingEconomyOverhaul)
        return false;

    time_t cur_time = time(0);

    for (PlayerMails::iterator itr = bot->GetMailBegin(); itr != bot->GetMailEnd(); ++itr)
    {
        if ((*itr)->state == MAIL_STATE_DELETED || cur_time < (*itr)->deliver_time)
            continue;

        bool const hasAnyItem = !(*itr)->items.empty();
        if (bagsFull)
        {
            if (!hasAnyItem && (*itr)->money > 0)
                return true;
            continue;
        }

        if (CanGetMailValue::HasLootableMailItem(bot, *itr) || (*itr)->money > 0)
        {
            return true;
        }
    }

    return false;
}

bool ShouldGetMailValue::Calculate() {
    time_t cur_time = time(0);

    bool hasGuildShareList = !AI_VALUE(std::vector<GuildShareItemEntry>, "guild share list").empty();

    if (sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
        uint32 unclaimedAhGold = 0;
        time_t oldestAhGoldWait = 0;

        for (PlayerMails::iterator itr = bot->GetMailBegin(); itr != bot->GetMailEnd(); ++itr)
        {
            if ((*itr)->state == MAIL_STATE_DELETED || cur_time < (*itr)->deliver_time)
                continue;

            time_t const waitingInBoxTime = cur_time - (*itr)->deliver_time;
            bool const hasRealItems = CanGetMailValue::HasLootableMailItem(bot, *itr);

            if ((*itr)->stationery == MAIL_STATIONERY_AUCTION)
            {
                if (hasRealItems && waitingInBoxTime > MINUTE * 3)
                    return true;

                if ((*itr)->money > 0)
                {
                    unclaimedAhGold += (*itr)->money;
                    if (waitingInBoxTime > oldestAhGoldWait)
                        oldestAhGoldWait = waitingInBoxTime;

                    if (inCapital && waitingInBoxTime > MINUTE * 10)
                        return true;

                    if (!inCapital && waitingInBoxTime > MINUTE * 30 && ((*itr)->money >= 100 || unclaimedAhGold >= 200))
                        return true;
                }
            }
            else
            {
                if (hasRealItems && waitingInBoxTime > (inCapital ? (MINUTE * 15) : HOUR))
                    return true;

                if (inCapital && (*itr)->money >= 50 && waitingInBoxTime > MINUTE * 10)
                    return true;
            }
        }

        if (!inCapital && oldestAhGoldWait > MINUTE * 30 && unclaimedAhGold >= 200)
            return true;
    }

    for (PlayerMails::iterator itr = bot->GetMailBegin(); itr != bot->GetMailEnd(); ++itr)
    {
        if ((*itr)->state == MAIL_STATE_DELETED || cur_time < (*itr)->deliver_time)
            continue;

        int32 waitingInBoxTime = cur_time - (*itr)->deliver_time;

        if (!hasGuildShareList && waitingInBoxTime < HOUR) //Let mail sit in the inbox for atleast 1 hour
        {
            continue;
        }

        bool const hasRealItems = CanGetMailValue::HasLootableMailItem(bot, *itr);

        if (hasRealItems && waitingInBoxTime > HOUR * 4) //Items are allowed to sit in the mail for max 4 hours.
        {
            return true;
        }

        if (hasGuildShareList && hasRealItems && (*itr)->stationery == MAIL_STATIONERY_AUCTION && waitingInBoxTime > MINUTE) //If bot has guild share list and mail is from AH, take mail immediately.
        {
            return true;
        }

        if ((*itr)->money && AI_VALUE(bool, "should get money")) //We need money so we should get it.
        {
            return true;
        }
    }

    return false;
}

bool NeedsMainhandWeaponValue::Calculate()
{
    if (!sPlayerbotAIConfig.livingEconomyOverhaul)
        return false;

    if (!bot->IsAlive() || bot->IsStunned() || bot->IsNonMeleeSpellCasted(false) ||
        bot->HasAuraType(SPELL_AURA_SPIRIT_OF_REDEMPTION))
        return false;

    Item* mh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
    if (mh && mh->GetProto()->Class == ITEM_CLASS_WEAPON &&
        mh->GetProto()->SubClass == ITEM_SUBCLASS_WEAPON_FISHING_POLE)
        return false;

    if (!mh || !ItemUsageValue::IsRealCombatMainhand(mh->GetProto()))
    {
        std::list<Item*> items = AI_VALUE2(std::list<Item*>, "inventory items", "inventory");
        for (Item* item : items)
        {
            if (item && ItemUsageValue::IsRealCombatMainhand(item->GetProto()) &&
                bot->CanUseItem(item->GetProto()) == EQUIP_ERR_OK)
                return true;
        }
        return false;
    }

    // Active Warrior/Paladin tanks without an equipped shield swap into their reserve 1H + shield automatically
    // (covers flex-tank promotion via LFM, newly looted/bought/mailed shields, etc.).
    if ((bot->getClass() == CLASS_WARRIOR || bot->getClass() == CLASS_PALADIN) &&
        PlayerbotAI::IsTank(bot) && bot->HasSkill(SKILL_SHIELD))
    {
        Item* oh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
        bool const hasEquippedShield = oh &&
            ItemUsageValue::IsUsableTankShieldProto(bot, oh->GetProto()) &&
            !(oh->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0 && oh->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0);
        if (!hasEquippedShield &&
            ItemUsageValue::FindBestReserveTankShield(bot, false, true) != nullptr &&
            ItemUsageValue::FindBestReserveTankOneHand(bot, true, true) != nullptr)
        {
            bool const wearing2H = (mh->GetProto()->InventoryType == INVTYPE_2HWEAPON);
            if (!wearing2H || AI_VALUE(uint8, "bag space") < 100)
                return true;
        }
    }

    return false;
}