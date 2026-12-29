
#include "playerbot/playerbot.h"
#include "EquipAction.h"

#include "playerbot/RandomItemMgr.h"
#include "playerbot/strategy/values/ItemCountValue.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "UnequipAction.h"
#include <unordered_map>

using namespace ai;

bool EquipAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    std::string text = event.getParam();
    if (text == "?")
    {
        ListItems(requester);
        return true;
    }

    uint8 targetSlot = NULL_SLOT;
    if (text.find("mh ") == 0)
    {
        targetSlot = EQUIPMENT_SLOT_MAINHAND;
        text = text.substr(3);
    }
    else if (text.find("oh ") == 0)
    {
        targetSlot = EQUIPMENT_SLOT_OFFHAND;
        text = text.substr(3);
    }

    ItemIds ids = chat->parseItems(text);
    if (ids.empty())
    {
        //Get items based on text.
        std::list<Item*> found = ai->InventoryParseItems(text, IterateItemsMask::ITERATE_ITEMS_IN_BAGS);

        //Sort items on itemLevel descending.
        found.sort([](Item* i, Item* j) {return i->GetProto()->ItemLevel > j->GetProto()->ItemLevel; });

        std::vector< uint16> dests;
        for (auto& item : found)
        {
            uint32 itemId = item->GetProto()->ItemId;
            if (std::find(ids.begin(), ids.end(), itemId) != ids.end())
            {
                continue;
            }

            uint16 dest;
            InventoryResult msg = bot->CanEquipItem(targetSlot, dest, item, true);

            if (msg != EQUIP_ERR_OK)
            {
                continue;
            }

            if (std::find(dests.begin(), dests.end(), dest) != dests.end())
            {
                continue;
            }

            dests.push_back(dest);
            ids.insert(itemId);
        }
    }

    if (targetSlot != NULL_SLOT)
    {
        EquipItemsToSlot(requester, ids, targetSlot);
    }
    else
    {
        EquipItems(requester, ids);
    }
    return true;
}

void EquipAction::ListItems(Player* requester)
{
    ai->TellPlayer(requester, "=== Equip ===");

    std::map<uint32, int> items;
    std::map<uint32, bool> soulbound;
    for (int i = EQUIPMENT_SLOT_START; i < EQUIPMENT_SLOT_END; ++i)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            if (pItem)
            {
                items[pItem->GetProto()->ItemId] += pItem->GetCount();
            }
        }
    }

    ai->InventoryTellItems(requester, items, soulbound);
}

bool EquipAction::IsEnchantable(Item* item, uint32 spellid)
{

#ifdef MANGOS
   SpellEntry const* spellInfo = sSpellStore.LookupEntry(spellid);
#else
   SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(spellid);
#endif
   if (!spellInfo)
      return false;

    return ((1 << item->GetProto()->SubClass) & spellInfo->EquippedItemSubClassMask) &&
      ((1 << item->GetProto()->InventoryType) & spellInfo->EquippedItemInventoryTypeMask);

}

void EquipAction::EnchantItem(Item* item)
{
    if (item)
    {
        int tab = AiFactory::GetPlayerSpecTab(bot);
        uint32 tempId = uint32((uint32)bot->getClass() * (uint32)10);
        uint8 spec = tempId += (uint32)tab;

        if (enchants.empty())
        {
            auto result = WorldDatabase.PQuery("SELECT class, spec, spellid, slotid FROM ai_playerbot_enchants");
            if (result)
            {
                do
                {
                    Field* fields = result->Fetch();

                    EnchantTemplate pEnchant;
                    pEnchant.ClassId = fields[0].GetUInt8();
                    pEnchant.SpecId = fields[1].GetUInt8();
                    pEnchant.SpellId = fields[2].GetUInt32();
                    pEnchant.SlotId = fields[3].GetUInt8();
                    enchants.push_back(pEnchant);
                } while (result->NextRow());
            }
        }

        for (const auto& enchant : enchants)
        {
            if (enchant.ClassId == bot->getClass() && enchant.SpecId == spec)
            {
                if (IsEnchantable(item, enchant.SpellId))
                    ai->EnchantItemT(enchant.SpellId, enchant.SlotId, item);
            }
        }
    }
}

void EquipAction::EquipItems(Player* requester, ItemIds ids)
{
    for (ItemIds::iterator i = ids.begin(); i != ids.end(); i++)
    {
        FindItemByIdVisitor visitor(*i);
        EquipItem(requester, &visitor);        
    }
}

void EquipAction::EquipItemsToSlot(Player* requester, ItemIds ids, uint8 targetSlot)
{
    for (ItemIds::iterator i = ids.begin(); i != ids.end(); i++)
    {
        FindItemByIdVisitor visitor(*i);
        ai->InventoryIterateItems(&visitor, IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
        std::list<Item*> items = visitor.GetResult();
        if (!items.empty())
        {
            Item* item = *items.begin();
            
            EquipItemToSlot(requester, *items.begin(), targetSlot);
        }
    }
}

void EquipAction::EquipItem(Player* requester, FindItemVisitor* visitor)
{
    ai->InventoryIterateItems(visitor, IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
    std::list<Item*> items = visitor->GetResult();
	if (!items.empty()) 
    {
        Item* item = *items.begin();

        EquipItem(ai, requester, item);
    }
}

//Return the bag slot with smallest bag
uint8 EquipAction::GetSmallestBagSlot(Player* bot)
{
    uint8 curBag = 0;
    uint32 curSlots = 0;
    for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        const Bag* const pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
        if (pBag)
        {
            const ItemPrototype* proto = pBag->GetProto();
            if (!proto || proto->Class != ITEM_CLASS_CONTAINER || proto->SubClass != ITEM_SUBCLASS_CONTAINER)
                continue;

            if (curBag > 0 && curSlots <= pBag->GetBagSize())
            {
                continue;
            }
            
            curBag = bag;
            curSlots = pBag->GetBagSize();
        }
        else
        {
            return bag;
        }
    }

    return curBag;
}

void EquipAction::EquipItemToSlot(Player* requester, Item* item, uint8 targetSlot)
{
    uint8 bagIndex = item->GetBagSlot();
    uint8 slot = item->GetSlot();
    uint32 itemId = item->GetProto()->ItemId;

    uint16 dest;
    InventoryResult msg = bot->CanEquipItem(targetSlot, dest, item, true);
    if (msg != EQUIP_ERR_OK)
    {
        bot->SendEquipError(msg, item, nullptr);
        return;
    }

    uint8 destSlot = dest & 0xFF;
    if (destSlot != targetSlot)
    {
        ai->TellPlayer(requester, "Cannot equip this item to the specified slot.");
        return;
    }

    Item* oldItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, targetSlot);
    Item* oldOffhand = nullptr;
    if (destSlot == EQUIPMENT_SLOT_MAINHAND && item->GetProto()->InventoryType == INVTYPE_2HWEAPON)
        oldOffhand = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);

    uint16 src = ((bagIndex << 8) | slot);
    uint16 dstPos = ((INVENTORY_SLOT_BAG_0 << 8) | targetSlot);

    bot->SwapItem(src, dstPos);

    RESET_AI_VALUE2(ItemUsage, "item usage", ItemQualifier(item).GetQualifier());

    if (oldItem)
        RESET_AI_VALUE2(ItemUsage, "item usage", ItemQualifier(oldItem).GetQualifier());
    if (oldOffhand)
        RESET_AI_VALUE2(ItemUsage, "item usage", ItemQualifier(oldOffhand).GetQualifier());

    sPlayerbotAIConfig.logEvent(ai, "EquipAction", item->GetProto()->Name1, std::to_string(item->GetProto()->ItemId));

    std::map<std::string, std::string> args;
    args["%item"] = chat->formatItem(item);
    ai->TellPlayer(requester, BOT_TEXT2("equip_command", args), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
}

void EquipAction::EquipItem(PlayerbotAI* ai, Player* requester, Item* item, bool silent)
{
    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();

    uint8 bagIndex = item->GetBagSlot();
    uint8 slot = item->GetSlot();
    uint32 itemId = item->GetProto()->ItemId;

    uint16 dest;
    InventoryResult result = bot->CanEquipItem(NULL_SLOT, dest, item, !item->IsBag());

    Item* oldItem = nullptr;
    Item* oldOffhand = nullptr;
    if (result == EQUIP_ERR_OK)
    {
        oldItem = bot->GetItemByPos(dest);

        if ((dest & 0xFF) == EQUIPMENT_SLOT_MAINHAND && item->GetProto()->InventoryType == INVTYPE_2HWEAPON)
            oldOffhand = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
    }

    if (item->GetProto()->InventoryType == INVTYPE_AMMO)
    {
        bot->SetAmmo(itemId);
    }
    else
    {
        bool equipedBag = false;
        if (item->GetProto()->Class == ITEM_CLASS_CONTAINER || item->GetProto()->Class == ITEM_CLASS_QUIVER)
        {
            uint8 newBagSlot = 0;
            if (item->GetProto()->Class == ITEM_CLASS_QUIVER)
            {
                std::vector<Bag*> equippedQuivers = ai->GetEquippedQuivers();
                if (!equippedQuivers.empty())
                    newBagSlot = equippedQuivers.front()->GetSlot();
                else
                    newBagSlot = GetSmallestBagSlot(bot);
            }
            else
            {
                newBagSlot = GetSmallestBagSlot(bot);
            }

            if (newBagSlot > 0)
            {
                Bag* oldBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, newBagSlot);

                // If the new bag sits inside the bag slot we are about to replace, move it out first.
                if (item->GetBagSlot() == newBagSlot)
                {
                    bool movedOut = false;
                    for (uint8 invSlot = INVENTORY_SLOT_ITEM_START; invSlot < INVENTORY_SLOT_ITEM_END; ++invSlot)
                    {
                        if (!bot->GetItemByPos(INVENTORY_SLOT_BAG_0, invSlot))
                        {
                            bot->SwapItem(item->GetPos(), ((INVENTORY_SLOT_BAG_0 << 8) | invSlot));
                            movedOut = (item->GetBagSlot() != newBagSlot);
                            break;
                        }
                    }

                    if (!movedOut)
                    {
                        for (uint8 otherBag = INVENTORY_SLOT_BAG_START; otherBag < INVENTORY_SLOT_BAG_END; ++otherBag)
                        {
                            if (otherBag == newBagSlot)
                                continue;

                            Bag* pOtherBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, otherBag);
                            if (!pOtherBag || pOtherBag->GetProto()->Class != ITEM_CLASS_CONTAINER || pOtherBag->GetProto()->SubClass != ITEM_SUBCLASS_CONTAINER)
                                continue;

                            for (uint8 s = 0; s < pOtherBag->GetBagSize(); ++s)
                            {
                                if (!pOtherBag->GetItemByPos(s))
                                {
                                    bot->SwapItem(item->GetPos(), ((otherBag << 8) | s));
                                    movedOut = (item->GetBagSlot() != newBagSlot);
                                    break;
                                }
                            }
                            if (movedOut)
                                break;
                        }
                    }

                    if (!movedOut && oldBag &&
                        item->GetProto()->Class == ITEM_CLASS_CONTAINER && item->GetProto()->SubClass == ITEM_SUBCLASS_CONTAINER &&
                        oldBag->GetProto()->Class == ITEM_CLASS_CONTAINER && oldBag->GetProto()->SubClass == ITEM_SUBCLASS_CONTAINER &&
                        oldBag->GetBagSize() <= item->GetProto()->ContainerSlots)
                    {
                        uint16 fallbackDst = ((INVENTORY_SLOT_BAG_0 << 8) | INVENTORY_SLOT_ITEM_START);
                        bot->SwapItem(item->GetPos(), fallbackDst);
                    }
                }

                // Evacuate items from oldBag before swapping if the new bag cannot directly absorb its contents.
                if (oldBag && !oldBag->IsEmpty() &&
                    (item->GetProto()->Class != oldBag->GetProto()->Class ||
                     item->GetProto()->SubClass != oldBag->GetProto()->SubClass ||
                     oldBag->GetBagSize() > item->GetProto()->ContainerSlots))
                {
                    auto tryMoveBagItem = [&](uint8 targetBag, uint8 srcSlot, Item* bagItem) -> bool {
                        ItemPosCountVec destVec;
                        uint8 dummyBagSlot = 0;
                        if (bot->CanStoreItem(targetBag, NULL_SLOT, destVec, bagItem, dummyBagSlot, false) != EQUIP_ERR_OK)
                            return false;
                        bot->RemoveItem(newBagSlot, srcSlot, true);
                        bot->StoreItem(destVec, bagItem, true);
                        return true;
                    };

                    for (uint8 s = 0; s < oldBag->GetBagSize(); ++s)
                    {
                        Item* bagItem = oldBag->GetItemByPos(s);
                        if (!bagItem)
                            continue;

                        bool stored = tryMoveBagItem(INVENTORY_SLOT_BAG_0, s, bagItem);
                        if (!stored)
                        {
                            for (uint8 otherBag = INVENTORY_SLOT_BAG_START; otherBag < INVENTORY_SLOT_BAG_END; ++otherBag)
                            {
                                if (otherBag == newBagSlot || !bot->GetItemByPos(INVENTORY_SLOT_BAG_0, otherBag))
                                    continue;

                                if (tryMoveBagItem(otherBag, s, bagItem))
                                {
                                    stored = true;
                                    break;
                                }
                            }
                        }

                        if (!stored)
                            break;
                    }
                }

                if (item->GetBagSlot() != newBagSlot)
                {
                    uint16 src = item->GetPos();
                    uint16 dst = ((INVENTORY_SLOT_BAG_0 << 8) | newBagSlot);
                    bot->SwapItem(src, dst);
                }
                equipedBag = true;
            }
        }

        if (!equipedBag) 
        {
            bool swappedDualSlot = false;
            if (result == EQUIP_ERR_OK)
            {
                ItemPrototype const* equipProto = item->GetProto();
                if (equipProto->InventoryType == INVTYPE_FINGER ||
                    equipProto->InventoryType == INVTYPE_TRINKET ||
                    (equipProto->InventoryType == INVTYPE_WEAPON && bot->CanDualWield()))
                {
                    uint8 const defaultSlot = dest & 0xFF;
                    uint8 const bestSlot = ItemUsageValue::SelectBestDualEquipSlot(bot, equipProto, defaultSlot);
                    if (bestSlot != defaultSlot)
                    {
                        uint16 targetDest = 0;
                        if (bot->CanEquipItem(bestSlot, targetDest, item, true) == EQUIP_ERR_OK)
                        {
                            oldItem = bot->GetItemByPos(targetDest);
                            bot->SwapItem(((bagIndex << 8) | slot), targetDest);
                            swappedDualSlot = true;
                        }
                    }
                }
            }

            if (!swappedDualSlot)
            {
                WorldPacket packet(CMSG_AUTOEQUIP_ITEM, 2);
                packet << bagIndex << slot;
                bot->GetSession()->HandleAutoEquipItemOpcode(packet);
            }
        }
    }

    RESET_AI_VALUE2(ItemUsage, "item usage", ItemQualifier(item).GetQualifier());

    if (oldItem)
        RESET_AI_VALUE2(ItemUsage, "item usage", ItemQualifier(oldItem).GetQualifier());
    if (oldOffhand)
        RESET_AI_VALUE2(ItemUsage, "item usage", ItemQualifier(oldOffhand).GetQualifier());

    sPlayerbotAIConfig.logEvent(ai, "EquipAction", item->GetProto()->Name1, std::to_string(item->GetProto()->ItemId));

    if (!silent)
    {
        std::map<std::string, std::string> args;
        args["%item"] = ChatHelper::formatItem(item);
        ai->TellPlayer(requester, BOT_TEXT2("equip_command", args), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
    }
}

bool EquipUpgradesAction::Execute(Event& event)
{
    if (!sPlayerbotAIConfig.autoEquipUpgradeLoot && !sRandomPlayerbotMgr.IsRandomBot(bot))
        return false;

    if (sPlayerbotAIConfig.endgameEconomyAndResistance && bot->IsInCombat() &&
        (event.getSource() == "raid resistance gear ready" ||
         event.getSource() == "raid enter" ||
         event.getSource() == "raid leave"))
        return false;

    const std::string resistOrder = AI_VALUE(std::string, "resist order");
    const size_t resistSeparator = resistOrder.find(':');
    if (resistSeparator != std::string::npos)
    {
        const ItemIds resistOutfit = ai->InventoryFindOutfitItems(resistOrder.substr(resistSeparator + 1));
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; slot++)
        {
            Item* equipped = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (equipped && resistOutfit.find(equipped->GetProto()->ItemId) != resistOutfit.end())
                return false;
        }
    }

    if (event.getSource() == "trade status")
    {
        WorldPacket p(event.getPacket());
        p.rpos(0);
        uint32 status;
        p >> status;

        if (status != TRADE_STATUS_TRADE_ACCEPT)
        {
            return false;
        }
    }
    else if (event.getSource() == "item push result")
    {
        bool valid = false;
        WorldPacket& data = event.getPacket();
        if (!data.empty())
        {
            data.rpos(0);

            ObjectGuid guid;
            data >> guid;
            if (guid != bot->GetObjectGuid())
            {
                return false;
            }

            uint32 received, created, isShowChatMessage, slotId, itemId, suffixFactor, count;
            uint32 itemRandomPropertyId;
            //uint32 invCount;
            uint8 bagSlot;

            data >> received;                               // 0=looted, 1=from npc
            data >> created;                                // 0=received, 1=created
            data >> isShowChatMessage;                                      // IsShowChatMessage
            data >> bagSlot;
            // item slot, but when added to stack: 0xFFFFFFFF
            data >> slotId;
            data >> itemId;
            data >> suffixFactor;
            data >> itemRandomPropertyId;
            data >> count;
            // data >> invCount; // [-ZERO] count of items in inventory

            ItemQualifier itemQualifier(itemId, (int32)itemRandomPropertyId);
            const ItemPrototype* itemProto = itemQualifier.GetProto();
            if (itemProto && (itemProto->Class == ItemClass::ITEM_CLASS_WEAPON || 
                              itemProto->Class == ItemClass::ITEM_CLASS_ARMOR ||
                              itemProto->Class == ItemClass::ITEM_CLASS_CONTAINER ||
                              itemProto->Class == ItemClass::ITEM_CLASS_QUIVER))
            {
                valid = true;
            }
        }

        if (!valid)
        {
            return false;
        }
    }

    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        (!bot->IsAlive() || bot->IsStunned() || bot->IsNonMeleeSpellCasted(false) ||
         bot->HasAuraType(SPELL_AURA_SPIRIT_OF_REDEMPTION) || bot->GetSession()->isLogingOut()))
        return false;

    Item* oldMainhand = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
    Item* oldOffhand = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
#ifdef MANGOSBOT_ZERO
    // Weapon equip fix: remember the old weapons by guid (UAF-safe) so we can roll back if nothing replaces them.
    const ObjectGuid oldMainhandGuid = oldMainhand ? oldMainhand->GetObjectGuid() : ObjectGuid();
    const ObjectGuid oldOffhandGuid = oldOffhand ? oldOffhand->GetObjectGuid() : ObjectGuid();
#endif
        
    if (oldMainhand)
        UnequipAction::UnequipItem(ai, bot, oldMainhand, true);
    if (oldOffhand)
        UnequipAction::UnequipItem(ai, bot, oldOffhand, true);

#ifdef MANGOSBOT_ZERO
    // Weapon equip fix: flush ALL cached item usage. Entries younger than 10s were computed against the weapons we
    // just unequipped and would otherwise make every bag weapon look useless, leaving the bot bare-handed.
    context->ClearValues("item usage");
#else
    context->ClearExpiredValues("item usage", 10); //Clear old item usage.
#endif

    std::list<Item*> items;

    FindItemUsageVisitor visitor(bot, ItemUsage::ITEM_USAGE_EQUIP);
    ai->InventoryIterateItems(&visitor, IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
    visitor.SetUsage(ItemUsage::ITEM_USAGE_BAD_EQUIP);
    ai->InventoryIterateItems(&visitor, IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
    items = visitor.GetResult();

    bool didEquip = false;

    if (sPlayerbotAIConfig.livingEconomyOverhaul)
    {
        uint32 const specId = sRandomItemMgr.GetPlayerSpecId(bot);
        bool const canDualWield = bot->CanDualWield();
        uint32 bestOhOnlyWeight = 0;
        uint32 topDw1 = 0;
        Item* topDw1Item = nullptr;
        uint32 topDw2 = 0;

        auto isBrokenItem = [](Item* item) -> uint8
        {
            return (item->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0 &&
                    item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0) ? 1u : 0u;
        };

        auto isSpecAllowedItem = [&](ItemPrototype const* proto) -> bool
        {
#ifdef MANGOSBOT_ZERO
            return sRandomItemMgr.ShouldEquipWeaponForPlayer(bot, specId, proto);
#else
            return sRandomItemMgr.ShouldEquipWeaponForSpec(bot->getClass(), specId, proto);
#endif
        };

        struct SortInfo
        {
            uint8 handGroup = 1; // 0 = MH-capable real weapon, 1 = other, 2 = OH-only
            uint8 broken = 0;
            uint8 specAllowed = 0;
            uint64 effWeight = 0;
            uint32 quality = 0;
            uint32 ilvl = 0;
            uint8 isStrictMh = 0;
        };

        std::unordered_map<Item*, SortInfo> sortMap;
        sortMap.reserve(items.size());

        for (Item* item : items)
        {
            ItemPrototype const* proto = item->GetProto();
            SortInfo info;
            info.broken = isBrokenItem(item);
            info.quality = proto->Quality;
            info.ilvl = proto->ItemLevel;
            info.isStrictMh = (proto->InventoryType == INVTYPE_WEAPONMAINHAND) ? 1u : 0u;

            uint32 w = sRandomItemMgr.ItemStatWeight(bot, item);
            if (sPlayerbotAIConfig.endgameEconomyAndResistance)
            {
                SpellSchools const activeSchool = ItemUsageValue::GetActiveRaidResistanceSchool(bot);
                if (activeSchool != SPELL_SCHOOL_NORMAL)
                {
                    ItemResistanceValues const resVals = RandomItemMgr::GetItemResistances(
                        proto, item->GetItemRandomPropertyId(), item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT));
                    uint32 const r = RandomItemMgr::GetSchoolResistance(resVals, activeSchool);
                    if (r >= 5u)
                        w += r * 25u;
                }
                if (proto->ItemId == 15138 && ItemUsageValue::IsOnyxiaCloakRequired(bot))
                    w += 100000u;
            }
            info.effWeight = w;

            bool const isOhOnly = (proto->InventoryType == INVTYPE_SHIELD ||
                                   proto->InventoryType == INVTYPE_HOLDABLE ||
                                   proto->InventoryType == INVTYPE_WEAPONOFFHAND);
            if (ItemUsageValue::IsRealCombatMainhand(proto))
            {
                info.handGroup = 0;
                info.specAllowed = isSpecAllowedItem(proto) ? 1u : 0u;
                if (canDualWield && !info.broken && info.specAllowed && proto->InventoryType == INVTYPE_WEAPON)
                {
                    if (w > topDw1)
                    {
                        topDw2 = topDw1;
                        topDw1 = w;
                        topDw1Item = item;
                    }
                    else if (w > topDw2)
                    {
                        topDw2 = w;
                    }
                }
            }
            else if (isOhOnly)
            {
                info.handGroup = 2;
                info.specAllowed = isSpecAllowedItem(proto) ? 1u : 0u;
                if (!info.broken && info.specAllowed && w > bestOhOnlyWeight)
                    bestOhOnlyWeight = w;
            }

            sortMap[item] = info;
        }

        for (Item* item : items)
        {
            ItemPrototype const* proto = item->GetProto();
            SortInfo& info = sortMap[item];
            if (info.handGroup == 0 && proto->InventoryType != INVTYPE_2HWEAPON && info.specAllowed)
            {
                uint32 const dwOh = (item == topDw1Item) ? topDw2 : topDw1;
                uint32 const bestOhForThis1H = std::max(bestOhOnlyWeight, dwOh);
                info.effWeight += bestOhForThis1H;
            }
        }

        items.sort([&sortMap](Item* i, Item* j)
        {
            SortInfo const& a = sortMap[i];
            SortInfo const& b = sortMap[j];
            if (a.handGroup != b.handGroup)
                return a.handGroup < b.handGroup;
            if (a.broken != b.broken)
                return a.broken < b.broken;
            if (a.handGroup == 0 && a.specAllowed != b.specAllowed)
                return a.specAllowed > b.specAllowed;
            if (a.effWeight != b.effWeight)
                return a.effWeight > b.effWeight;
            if (a.quality != b.quality)
                return a.quality > b.quality;
            if (a.ilvl != b.ilvl)
                return a.ilvl > b.ilvl;
            if (a.handGroup == 0 && a.isStrictMh != b.isStrictMh)
                return a.isStrictMh > b.isStrictMh;
            return false;
        });
    }
    else
    {
        items.sort([plr = bot](Item* i, Item* j) {
            bool iMain = i->GetProto()->InventoryType == INVTYPE_WEAPONMAINHAND;
            bool jMain = j->GetProto()->InventoryType == INVTYPE_WEAPONMAINHAND;

            if (iMain != jMain)
                return iMain; // mainhand comes first

            return sRandomItemMgr.ItemStatWeight(plr, i) > sRandomItemMgr.ItemStatWeight(plr, j); });
    }

    for (auto& item : items)
    {
#ifdef MANGOSBOT_TWO
        if (item->GetProto()->Class == ITEM_CLASS_GLYPH)
            continue;
#endif

        ItemUsage usage = AI_VALUE2(ItemUsage, "item usage", ItemQualifier(item).GetQualifier());
        if (usage == ItemUsage::ITEM_USAGE_EQUIP || usage == ItemUsage::ITEM_USAGE_BAD_EQUIP)
        {
            sLog.outDetail("Bot #%d <%s> auto equips item %d (%s)", bot->GetGUIDLow(), bot->GetName(), item->GetProto()->ItemId, usage == ItemUsage::ITEM_USAGE_EQUIP ? "better than current" : usage == ItemUsage::ITEM_USAGE_BAD_EQUIP ? "wrong item but empty slot" : "");
            ai->TellDebug(ai->GetMaster(), "Equipping: " + chat->formatItem(item) + " - " + ItemUsageValue::ReasonForNeed(usage, item, 1, bot), "debug equip");

            EquipItem(ai, GetMaster(), item, item == oldMainhand || item == oldOffhand);  
            didEquip = true;

            // auto enchant if cheat is turned on
            if (sPlayerbotAIConfig.autoEnchantUpgradeLoot && !item->GetEnchantmentId(EnchantmentSlot(0)))
                EnchantItem(item); 
        }
    }

#ifdef MANGOSBOT_ZERO
    // Weapon equip fix: safety rollback - never walk away bare-handed if no replacement was equipped.
    // Fishing poles are never restored into a combat slot (FishAction equips them on demand).
    if (!bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND) && !oldMainhandGuid.IsEmpty())
    {
        Item* restoreMh = bot->GetItemByGuid(oldMainhandGuid);
        if (restoreMh && !restoreMh->IsEquipped() &&
            !(restoreMh->GetProto()->Class == ITEM_CLASS_WEAPON && restoreMh->GetProto()->SubClass == ITEM_SUBCLASS_WEAPON_FISHING_POLE) &&
            !(sPlayerbotAIConfig.livingEconomyOverhaul &&
              restoreMh->GetProto()->Class == ITEM_CLASS_WEAPON &&
              restoreMh->GetProto()->SubClass == ITEM_SUBCLASS_WEAPON_MISC &&
              !ItemUsageValue::MustEquipForQuest(restoreMh->GetProto(), bot)))
        {
            EquipItem(ai, GetMaster(), restoreMh, true);
            sLog.outDetail("Bot #%d <%s> restored previous main hand %d (no replacement found)", bot->GetGUIDLow(), bot->GetName(), restoreMh->GetProto()->ItemId);
        }
    }

    Item* curMh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
    if (!bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND) && !oldOffhandGuid.IsEmpty() &&
        !(curMh && curMh->GetProto()->InventoryType == INVTYPE_2HWEAPON))
    {
        Item* restoreOh = bot->GetItemByGuid(oldOffhandGuid);
        if (restoreOh && !restoreOh->IsEquipped() &&
            !(sPlayerbotAIConfig.livingEconomyOverhaul &&
              ItemUsageValue::IsZeroStatNoveltyHoldable(restoreOh->GetProto(), restoreOh->GetItemRandomPropertyId()) &&
              !ItemUsageValue::MustEquipForQuest(restoreOh->GetProto(), bot)))
            EquipItem(ai, GetMaster(), restoreOh, true);
    }
#endif

    // Check if main-hand has higher top-end damage than off-hand
    if (didEquip && bot->CanDualWield())
    {
        Item* mh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
        Item* oh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);

        if (mh && oh
            && mh->GetProto()->Class == ITEM_CLASS_WEAPON
            && oh->GetProto()->Class == ITEM_CLASS_WEAPON
            && mh->GetProto()->InventoryType != INVTYPE_2HWEAPON)
        {
            float mhMaxDmg = mh->GetProto()->Damage[0].DamageMax;
            float ohMaxDmg = oh->GetProto()->Damage[0].DamageMax;

            if (ohMaxDmg > mhMaxDmg)
            {
                uint16 srcPos = ((INVENTORY_SLOT_BAG_0 << 8) | EQUIPMENT_SLOT_MAINHAND);
                uint16 dstPos = ((INVENTORY_SLOT_BAG_0 << 8) | EQUIPMENT_SLOT_OFFHAND);
                bot->SwapItem(srcPos, dstPos);

                sLog.outDetail("Bot #%d <%s> swapped MH/OH weapons to put higher top-end damage (%.1f) in main hand",
                    bot->GetGUIDLow(), bot->GetName(), ohMaxDmg);
            }
        }
    }

    return didEquip;
}


