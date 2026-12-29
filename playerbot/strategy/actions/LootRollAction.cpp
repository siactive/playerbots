
#include "playerbot/playerbot.h"
#include "LootRollAction.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "playerbot/strategy/values/LootValues.h"
#include "playerbot/RandomItemMgr.h"

using namespace ai;

bool LootStartRollAction::Execute(Event& event)
{
    WorldPacket p(event.getPacket()); //WorldPacket packet for CMSG_LOOT_ROLL, (8+4+1)
    ObjectGuid creatureGuid;
    uint32 itemSlot;
    uint32 itemId;
    uint32 randomSuffix;
    int32 randomPropertyId;
#ifdef MANGOSBOT_TWO
    uint32 mapId;
    uint32 count;
#endif 
    uint32 timeout;

    p.rpos(0); //reset packet pointer
    p >> creatureGuid; //creature guid what we're looting
#ifdef MANGOSBOT_TWO
    p >> mapId; /// 3.3.3 mapid
#endif 
    p >> itemSlot; // the itemEntryId for the item that shall be rolled for
    p >> itemId; // the itemEntryId for the item that shall be rolled for
    p >> randomSuffix; // randomSuffix
    p >> randomPropertyId; // item random property ID
#ifdef MANGOSBOT_TWO
    p >> count; // items in stack
#endif 
    p >> timeout;  // the countdown time to choose "need" or "greed"

    LootRollMap lootRolls = AI_VALUE(LootRollMap, "active rolls");

    if (lootRolls.find(creatureGuid) != lootRolls.end())
        return false;

    Loot* loot = sLootMgr.GetLoot(bot, creatureGuid);
    if (!loot)
        return false;

    
#ifdef MANGOSBOT_TWO
    for (uint8 i = 0; i < MAX_LOOT_ITEMS; i++)
#else
    for (uint8 i = 0; i < MAX_NR_LOOT_ITEMS; i++)        
#endif
        if(loot->GetRollForSlot(i))
            lootRolls.insert({ creatureGuid, i });
        
    ActiveRolls::CleanUp(bot,lootRolls);

    SET_AI_VALUE(LootRollMap, "active rolls", lootRolls);

    return false;
}

bool RollAction::Execute(Event& event)
{      
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    std::string text = event.getParam();

    if (text.empty())
    {
        ai->TellPlayerNoFacing(requester, "Please give a roll type or item. See " + ChatHelper::formatValue("help", "action:roll", "roll help") + " for more information.");
        return false;
    }

    ItemIds ids = ChatHelper::parseItems(text);

    std::string type = "auto";
    if (ids.empty())
        type = text;
    else
        type = text.substr(0, text.find(" "));

    if (type == "emote")
    {
        std::vector<std::string> args = ChatHelper::splitString(text, " ");

        if (args.size() == 2)
            args = { args[0], "1", args[1] };
        if (args.size() == 1)
            args = { args[0], "1", "100" };

        for (char& d : args[1]) //Check if itemId contains only numbers
            if (!isdigit(d))
                return false;

        for (char& d : args[2]) //Check if itemId contains only numbers
            if (!isdigit(d))
                return false;

        WorldPacket data(MSG_RANDOM_ROLL);
        data << stoi(args[1]);
        data << stoi(args[2]);
        bot->GetSession()->HandleRandomRollOpcode(data);

        return true;
    }

    bool rollFeedback = AI_VALUE2(bool, "manual bool", "roll feedback");

    if (type == "feedback")
    {
        rollFeedback = !rollFeedback;

        if (!rollFeedback)
            ai->TellPlayerNoFacing(requester, "Roll feedback disabled.");
        else
            ai->TellPlayerNoFacing(requester, "Roll feedback enalbed.");

        SET_AI_VALUE2(bool, "manual bool", "roll feedback", rollFeedback);

        return true;
    }

    if (!bot->GetGroup())
        return false;

    if (AI_VALUE(LootRollMap, "active rolls").empty())
        return false;

    if (AI_VALUE(uint8, "bag space") >= 100 && type != "pass" && type != "auto")
        return false;

    if (type != "need" && type != "greed" && type != "pass" && type != "auto")
    {
        ai->TellPlayerNoFacing(requester, "Please give a correct roll type. need, greed, pass or auto. See " + ChatHelper::formatValue("help", "action:roll", "roll help") + " for more information.");
        return false;
    }

    RollVote vote = ROLL_NOT_VALID;

    if (type.find("need") == 0)
        vote = ROLL_NEED;
    else if (type.find("greed") == 0)
        vote = ROLL_GREED;
    else if (type.find("pass") == 0)
        vote = ROLL_PASS;

    uint32 rolledItems = 0;

    LootRollMap lootRolls = AI_VALUE(LootRollMap, "active rolls");

    for (auto roll : lootRolls)
    {
        ItemQualifier itemQualifier = GetRollItem(roll.first, roll.second);

        if (!itemQualifier.GetId())
            continue;

        if (!ids.empty() && ids.find(itemQualifier.GetId()) == ids.end())
            continue;

        RollVote doVote = vote;
        if (doVote == ROLL_NOT_VALID) //Auto
            doVote = CalculateRollVote(itemQualifier);

        rolledItems += RollOnItemInSlot(doVote, roll.first, roll.second);     
    }

    return rolledItems;
}

ItemQualifier RollAction::GetRollItem(ObjectGuid lootGuid, uint32 slot)
{
    Loot* loot = sLootMgr.GetLoot(bot, lootGuid);
    if (!loot)
        return ItemQualifier();

    LootItem* item = loot->GetLootItemInSlot(slot);

    if (!item)
        return ItemQualifier();

    return ItemQualifier(item);
}

RollVote RollAction::CalculateRollVote(ItemQualifier& itemQualifier)
{
    if (AI_VALUE(uint8, "bag space") >= 100)
    {
        ItemPosCountVec dest;
        if (bot->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, itemQualifier.GetId(), 1) != EQUIP_ERR_OK)
            return ROLL_PASS;
    }

    ItemUsage usage = AI_VALUE2(ItemUsage, "item usage", itemQualifier.GetQualifier());

    RollVote needVote = ROLL_PASS;
    switch (usage)
    {
    case ItemUsage::ITEM_USAGE_EQUIP:
    case ItemUsage::ITEM_USAGE_GUILD_TASK:
    case ItemUsage::ITEM_USAGE_FORCE_NEED:
    case ItemUsage::ITEM_USAGE_QUEST:
        needVote = ROLL_NEED;
        break;
    case ItemUsage::ITEM_USAGE_KEEP:
    {
        ItemPrototype const* keepProto = itemQualifier.GetProto();
        if (keepProto && (keepProto->Class == ITEM_CLASS_QUEST || keepProto->Class == ITEM_CLASS_KEY || keepProto->StartQuest))
            needVote = ROLL_NEED;
        else
            needVote = ROLL_GREED;
        break;
    }
    case ItemUsage::ITEM_USAGE_SKILL:
    case ItemUsage::ITEM_USAGE_USE:
    case ItemUsage::ITEM_USAGE_AH:
    case ItemUsage::ITEM_USAGE_BROKEN_AH:
    case ItemUsage::ITEM_USAGE_VENDOR:
    case ItemUsage::ITEM_USAGE_FORCE_GREED:
        needVote = ROLL_GREED;
        break;
    case ItemUsage::ITEM_USAGE_DISENCHANT:
#ifndef MANGOSBOT_TWO
        needVote = ROLL_GREED;
#else
        needVote = ROLL_DISENCHANT;
#endif
        break;
    }

    // special case for bad equip
    if (usage == ItemUsage::ITEM_USAGE_BAD_EQUIP)
    {
        bool shouldEquipBadItems = sPlayerbotAIConfig.rollBadItemsWithPlayer;
        if (shouldEquipBadItems)
            needVote = ROLL_NEED;
        else
            needVote = ROLL_GREED;
    }

    ItemPrototype const* proto = itemQualifier.GetProto();
    if (proto && needVote == ROLL_NEED && sPlayerbotAIConfig.fairHumanGroupLoot && ItemUsageValue::HasRealPlayerInGroup(bot))
    {
        if (usage != ItemUsage::ITEM_USAGE_QUEST && proto->Bonding == BIND_WHEN_EQUIPPED &&
            (proto->Quality >= ITEM_QUALITY_RARE ||
             (proto->Class == ITEM_CLASS_CONTAINER && proto->ContainerSlots >= 12 && proto->ContainerSlots <= 16)))
        {
            needVote = ROLL_GREED;
        }
        else if (Group* group = bot->GetGroup())
        {
            bool hasGroupedHunter = false;
            bool hasGroupedMeleeForWeapon = false;
            bool hasGroupedHumanLeatherMail = false;
            bool hasGroupedHumanPhysicalDps = false;
            uint32 const botSpec = sRandomItemMgr.GetPlayerSpecId(bot);

            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || member == bot || !member->IsInWorld())
                    continue;

                uint8 const mClass = member->getClass();
                if (mClass == CLASS_HUNTER)
                    hasGroupedHunter = true;

                if ((mClass == CLASS_WARRIOR || mClass == CLASS_ROGUE) &&
                    proto->Class == ITEM_CLASS_WEAPON && !proto->IsRangedWeapon() &&
                    member->CanUseItem(proto) == EQUIP_ERR_OK)
                    hasGroupedMeleeForWeapon = true;

                if (!member->GetPlayerbotAI() &&
                    (mClass == CLASS_ROGUE || mClass == CLASS_HUNTER || mClass == CLASS_SHAMAN))
                {
                    if ((proto->SubClass == ITEM_SUBCLASS_ARMOR_LEATHER) ||
                        (proto->SubClass == ITEM_SUBCLASS_ARMOR_MAIL && (mClass == CLASS_HUNTER || mClass == CLASS_SHAMAN)))
                        hasGroupedHumanLeatherMail = true;
                }

                if (!member->GetPlayerbotAI())
                {
                    uint32 const mSpec = sRandomItemMgr.GetPlayerSpecId(member);
                    if (mClass == CLASS_ROGUE || mClass == CLASS_HUNTER ||
                        (mClass == CLASS_WARRIOR && mSpec != 3) ||
                        (mClass == CLASS_PALADIN && mSpec == 6) ||
                        (mClass == CLASS_SHAMAN && mSpec == 21) ||
                        (mClass == CLASS_DRUID && mSpec == 32))
                        hasGroupedHumanPhysicalDps = true;
                }
            }

            if ((bot->getClass() == CLASS_WARRIOR || bot->getClass() == CLASS_ROGUE) &&
                hasGroupedHunter &&
                proto->Class == ITEM_CLASS_WEAPON &&
                (proto->SubClass == ITEM_SUBCLASS_WEAPON_BOW ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_CROSSBOW ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_GUN))
            {
                needVote = ROLL_GREED;
            }
            else if (bot->getClass() == CLASS_HUNTER &&
                hasGroupedMeleeForWeapon &&
                proto->Class == ITEM_CLASS_WEAPON &&
                (proto->SubClass == ITEM_SUBCLASS_WEAPON_AXE ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_AXE2 ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_MACE ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_MACE2 ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_SWORD ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_SWORD2 ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_POLEARM ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_FIST ||
                 proto->SubClass == ITEM_SUBCLASS_WEAPON_DAGGER))
            {
                needVote = ROLL_GREED;
            }
            else if (bot->getClass() == CLASS_WARRIOR && (botSpec == 1 || botSpec == 2) &&
                bot->GetLevel() >= 40 && hasGroupedHumanLeatherMail &&
                proto->Class == ITEM_CLASS_ARMOR &&
                (proto->SubClass == ITEM_SUBCLASS_ARMOR_LEATHER || proto->SubClass == ITEM_SUBCLASS_ARMOR_MAIL))
            {
                needVote = ROLL_GREED;
            }
            else if (usage != ItemUsage::ITEM_USAGE_QUEST &&
                (botSpec == 3 || botSpec == 5) && hasGroupedHumanPhysicalDps &&
                proto->ItemLevel < 55 && proto->RequiredLevel < 55 &&
                !proto->IsWeapon() && proto->SubClass != ITEM_SUBCLASS_ARMOR_SHIELD)
            {
                ItemSpecType itSpec = ITEM_SPEC_NONE;
                sRandomItemMgr.CalculateStatWeight(bot->getClass(), static_cast<uint8>(botSpec), proto, itSpec);
                if ((itSpec & ITEM_SPEC_ATTACK) && !(itSpec & ITEM_SPEC_TANK))
                    needVote = ROLL_GREED;
            }
        }
    }

    bool canLoot = StoreLootAction::IsLootAllowed(itemQualifier, bot->GetPlayerbotAI());

    if (AI_VALUE2(bool, "manual bool", "roll feedback"))
    {
        std::string reason = "because it can not be looted.";
        std::string vote = "Passing";
        if(canLoot)
            reason = ItemUsageValue::ReasonForNeed(usage, itemQualifier, 1, bot);

        if (needVote == ROLL_GREED)
            vote = "Rolling greed";
        else if (needVote == ROLL_NEED)
            vote = "Rolling need";
        else if (needVote == ROLL_DISENCHANT)
            vote = "Rolling disenchant";

         ai->TellPlayerNoFacing(ai->GetMaster(), vote + " on " + ChatHelper::formatItem(itemQualifier) + " " + reason);
    }

    return canLoot ? needVote : ROLL_PASS;
}

bool RollAction::RollOnItemInSlot(RollVote vote, ObjectGuid lootGuid, uint32 slot)
{
    Loot* loot = sLootMgr.GetLoot(bot, lootGuid);
    if (!loot)
        return false;

    LootItem* item = loot->GetLootItemInSlot(slot);
    if (!item)
        return false;

    ItemPrototype const* proto = sItemStorage.LookupEntry<ItemPrototype>(item->itemId);
    if (!proto)
        return false;

    GroupLootRoll* lootRoll = loot->GetRollForSlot(slot);
    if (!lootRoll)
        return false;

    bool didRoll = lootRoll->PlayerVote(bot, vote);

    if (didRoll)
    {
        LootRollMap lootRolls = AI_VALUE(LootRollMap, "active rolls");

        ActiveRolls::CleanUp(bot, lootRolls, lootGuid, static_cast<int32>(slot));

        SET_AI_VALUE(LootRollMap, "active rolls", lootRolls);
    }

    return didRoll;
}

bool LootRollAction::Execute(Event& event)
{
    Player* bot = QueryItemUsageAction::ai->GetBot();

    WorldPacket p(event.getPacket()); //WorldPacket packet for CMSG_LOOT_ROLL, (8+4+1)
    ObjectGuid guid;
    uint32 slot;
    uint8 rollType;
    p.rpos(0); //reset packet pointer
    p >> guid; //guid of the item rolled
    p >> slot; //number of players invited to roll
    p >> rollType; //need,greed or pass on roll

    ItemQualifier itemQualifier = GetRollItem(guid, slot);

    if (!itemQualifier.GetId())
        return false;

    RollVote vote = CalculateRollVote(itemQualifier);

    if (sPlayerbotAIConfig.fairHumanGroupLoot && ItemUsageValue::HasRealPlayerInGroup(bot) && rollType == ROLL_NEED)
    {
        ItemPrototype const* proto = itemQualifier.GetProto();
        ItemUsage const usage = AI_VALUE2(ItemUsage, "item usage", itemQualifier.GetQualifier());
        if (vote == ROLL_GREED || vote == ROLL_DISENCHANT ||
            usage == ItemUsage::ITEM_USAGE_BAD_EQUIP ||
            (proto && proto->Bonding == BIND_WHEN_EQUIPPED && vote == ROLL_NEED && usage != ItemUsage::ITEM_USAGE_QUEST))
        {
            vote = ROLL_PASS;
        }
    }

    return RollOnItemInSlot(vote, guid, slot);
}

bool AutoLootRollAction::Execute(Event& event)
{
    LootRollMap lootRolls = AI_VALUE(LootRollMap, "active rolls");

    auto currentRoll = lootRolls.begin();

    currentRoll = std::next(currentRoll, urand(0, lootRolls.size() - 1));

    ItemQualifier itemQualifier = GetRollItem(currentRoll->first, currentRoll->second);

    if (!itemQualifier.GetId())
        return false;

    RollVote vote = CalculateRollVote(itemQualifier);

    return RollOnItemInSlot(vote, currentRoll->first, currentRoll->second);
}

bool AutoLootRollAction::isPossible()
{
    return bot->GetGroup() && !AI_VALUE(LootRollMap, "active rolls").empty();
}