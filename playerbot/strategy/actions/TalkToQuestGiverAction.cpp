#include "Config/Config.h"

#include "playerbot/playerbot.h"
#include "TalkToQuestGiverAction.h"
#include "playerbot/RandomItemMgr.h"
#include "playerbot/RandomPlayerbotMgr.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "playerbot/strategy/values/QuestValues.h"
#include "playerbot/strategy/values/GuildValues.h"

using namespace ai;

bool TalkToQuestGiverAction::ProcessQuest(Player* requester, Quest const* quest, WorldObject* questGiver)
{
    bool isCompleted = false;

    std::string outputMessage;
    std::map<std::string, std::string> args;
    args["%quest"] = chat->formatQuest(quest);

    QuestStatus status = bot->GetQuestStatus(quest->GetQuestId());
    if (sPlayerbotAIConfig.syncQuestForPlayer)
    {
        if (requester && (!requester->GetPlayerbotAI() || requester->GetPlayerbotAI()->IsRealPlayer()))
        {
            QuestStatus masterStatus = requester->GetQuestStatus(quest->GetQuestId());
            if (masterStatus == QUEST_STATUS_INCOMPLETE || masterStatus == QUEST_STATUS_FAILED)
            {
                isCompleted |= CompleteQuest(requester, quest->GetQuestId());
            }
        }
    }

    if (sPlayerbotAIConfig.syncQuestWithPlayer)
    {        
        if (requester && requester->GetQuestStatus(quest->GetQuestId()) == QUEST_STATUS_COMPLETE && (status == QUEST_STATUS_INCOMPLETE || status == QUEST_STATUS_FAILED))
        {
            isCompleted |= CompleteQuest(bot, quest->GetQuestId());
            status = bot->GetQuestStatus(quest->GetQuestId());
        }
    }    

    switch (status)
    {
        case QUEST_STATUS_COMPLETE:
        {
            isCompleted |= TurnInQuest(requester, quest, questGiver, outputMessage);
            break;
        }
        case QUEST_STATUS_INCOMPLETE:
        {
            outputMessage = BOT_TEXT2("quest_status_incomplete", args);
            break;
        }
        case QUEST_STATUS_AVAILABLE:
        case QUEST_STATUS_NONE:
        {
            if (quest->IsAutoComplete() && bot->CanTakeQuest(quest, false) && bot->CanRewardQuest(quest, false))
            {
                if (quest->IsRepeatable() && quest->GetReqItemsCount() > 0 && quest->ReqItemId[0] != 0)
                {
                    uint32 const reqItemId = quest->ReqItemId[0];
                    for (uint32 iter = 0; iter < 7; ++iter)
                    {
                        if (!bot->CanTakeQuest(quest, false) || !bot->CanRewardQuest(quest, false))
                            break;
                        uint32 const beforeCnt = bot->GetItemCount(reqItemId, false);
                        bool const turned = TurnInQuest(requester, quest, questGiver, outputMessage);
                        isCompleted |= turned;
                        if (!turned || bot->GetItemCount(reqItemId, false) >= beforeCnt)
                            break;
                    }
                }
                else
                {
                    isCompleted |= TurnInQuest(requester, quest, questGiver, outputMessage);
                }
            }
            else
                outputMessage = BOT_TEXT2("quest_status_available", args);
            break;
        }
        case QUEST_STATUS_FAILED:
        {
            outputMessage = BOT_TEXT2("quest_status_failed", args);
            break;
        }
    }

    ai->TellPlayer(requester, outputMessage, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);

    return isCompleted;
}

bool TalkToQuestGiverAction::TurnInQuest(Player* requester, Quest const* quest, WorldObject* questGiver, std::string& out)
{
    uint32 questID = quest->GetQuestId();
    if (bot->GetQuestRewardStatus(questID) && !quest->IsRepeatable())
    {
        return false;
    }
    
    if (sPlayerbotAIConfig.globalSoundEffects)
    {
        bot->PlayDistanceSound(621);
    }

    sPlayerbotAIConfig.logEvent(ai, "TalkToQuestGiverAction", quest->GetTitle(), std::to_string(quest->GetQuestId()));

    if (quest->GetRewChoiceItemsCount() == 0)
    {
        RewardNoItem(quest, questGiver, out);
    }
    else if (quest->GetRewChoiceItemsCount() == 1)
    {
        RewardSingleItem(quest, questGiver, out);
    }
    else 
    {
        RewardMultipleItem(requester, quest, questGiver, out);
    }

    if(quest->GetRewChoiceItemsCount() || quest->GetRewItemsCount())
        ai->DoSpecificAction("equip upgrades");

    return true;
}

void TalkToQuestGiverAction::RewardNoItem(Quest const* quest, WorldObject* questGiver, std::string& out) 
{
    std::map<std::string, std::string> args;
    args["%quest"] = chat->formatQuest(quest);

    if (bot->CanRewardQuest(quest, false))
    {
        bot->RewardQuest(quest, 0, questGiver, false);
        out = BOT_TEXT2("quest_status_completed", args);

        BroadcastHelper::BroadcastQuestTurnedIn(ai, bot, quest);
    }
    else
    {
        out = BOT_TEXT2("quest_status_unable_to_complete", args);
    }
}

void TalkToQuestGiverAction::RewardSingleItem(Quest const* quest, WorldObject* questGiver, std::string& out)
{
    int index = 0;
    ItemPrototype const *item = sObjectMgr.GetItemPrototype(quest->RewChoiceItemId[index]);

    std::map<std::string, std::string> args;
    args["%quest"] = chat->formatQuest(quest);
    args["%item"] = chat->formatItem(item);

    if (bot->CanRewardQuest(quest, index, false))
    {
        bot->RewardQuest(quest, index, questGiver, true);
        out = BOT_TEXT2("quest_status_complete_single_reward", args);

        BroadcastHelper::BroadcastQuestTurnedIn(ai, bot, quest);
    }
    else
    {
        out = BOT_TEXT2("quest_status_unable_to_complete", args);
    }
}

ItemIds TalkToQuestGiverAction::BestRewards(Quest const* quest)
{
    ItemIds returnIds;
    ItemUsage bestUsage = ItemUsage::ITEM_USAGE_NONE;
    if (quest->GetRewChoiceItemsCount() == 0)
    {
        return returnIds;
    }
    else if (quest->GetRewChoiceItemsCount() == 1)
    {
        return { 0 };
    }
    else
    {
        uint32 guildShareRewardItemId = AI_VALUE(uint32, "guild share quest reward item");
        if (guildShareRewardItemId)
        {
            for (uint8 i = 0; i < quest->GetRewChoiceItemsCount(); ++i)
            {
                if (quest->RewChoiceItemId[i] == guildShareRewardItemId)
                {
                    return { i };
                }
            }
        }

        if (sPlayerbotAIConfig.smartQuestMilestones)
        {
            auto usageTier = [](ItemUsage u) -> uint8
            {
                switch (u)
                {
                case ItemUsage::ITEM_USAGE_EQUIP:     return 3;
                case ItemUsage::ITEM_USAGE_BAD_EQUIP: return 2;
                case ItemUsage::ITEM_USAGE_USE:
                case ItemUsage::ITEM_USAGE_SKILL:
                case ItemUsage::ITEM_USAGE_QUEST:
                case ItemUsage::ITEM_USAGE_AMMO:      return 1;
                default:                              return 0;
                }
            };

            uint8 topTier = 0;
            std::vector<uint8> tierCandidates;
            for (uint8 i = 0; i < quest->GetRewChoiceItemsCount(); ++i)
            {
                ItemUsage const u = AI_VALUE2(ItemUsage, "item usage", quest->RewChoiceItemId[i]);
                uint8 const t = usageTier(u);
                if (t > topTier)
                {
                    topTier = t;
                    tierCandidates.clear();
                    tierCandidates.push_back(i);
                }
                else if (t == topTier)
                {
                    tierCandidates.push_back(i);
                }
            }

            if (tierCandidates.size() == 1)
                return { tierCandidates.front() };

            uint8 bestIdx = tierCandidates.empty() ? 0 : tierCandidates.front();
            if (topTier >= 2)
            {
                // Pick the equip choice with the largest stat-weight upgrade delta (using dual-slot selection).
                struct EquipRank
                {
                    uint32 gain = 0;
                    uint8 isKeySlot = 0;
                    uint32 quality = 0;
                    uint32 ilvl = 0;
                    uint32 newWeight = 0;
                    bool betterThan(EquipRank const& o) const
                    {
                        if (gain != o.gain) return gain > o.gain;
                        if (isKeySlot != o.isKeySlot) return isKeySlot > o.isKeySlot;
                        if (quality != o.quality) return quality > o.quality;
                        if (ilvl != o.ilvl) return ilvl > o.ilvl;
                        return newWeight > o.newWeight;
                    }
                };

                bool hasBest = false;
                EquipRank bestRank;
                for (uint8 idx : tierCandidates)
                {
                    uint32 const itemId = quest->RewChoiceItemId[idx];
                    ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);
                    if (!proto)
                        continue;

                    ItemQualifier q(itemId);
                    uint32 const newW = sRandomItemMgr.ItemStatWeight(bot, q);
                    uint32 oldW = 0;
                    uint16 dest = 0;
                    if (RandomPlayerbotMgr::CanEquipUnseenItem(bot, NULL_SLOT, dest, itemId) == EQUIP_ERR_OK)
                    {
                        uint8 const defaultSlot = dest & 0xFF;
                        uint8 const bestSlot = ItemUsageValue::SelectBestDualEquipSlot(bot, proto, defaultSlot);
                        if (Item* oldItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bestSlot))
                            oldW = sRandomItemMgr.ItemStatWeight(bot, oldItem);
                        if (proto->InventoryType == INVTYPE_2HWEAPON && bestSlot == EQUIPMENT_SLOT_MAINHAND)
                        {
                            if (Item* curOh = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND))
                                if (!ItemUsageValue::IsZeroStatNoveltyHoldable(curOh->GetProto(), curOh->GetItemRandomPropertyId()))
                                    oldW += sRandomItemMgr.ItemStatWeight(bot, curOh);
                        }
                    }

                    EquipRank r;
                    r.gain = (newW > oldW) ? (newW - oldW) : 0;
                    r.isKeySlot = (proto->Class == ITEM_CLASS_WEAPON || proto->InventoryType == INVTYPE_TRINKET) ? 1 : 0;
                    r.quality = proto->Quality;
                    r.ilvl = proto->ItemLevel;
                    r.newWeight = newW;

                    if (!hasBest || r.betterThan(bestRank))
                    {
                        hasBest = true;
                        bestRank = r;
                        bestIdx = idx;
                    }
                }
            }
            else
            {
                // No equip upgrade: pick the choice with the highest vendor/AH gold value.
                uint32 bestValue = 0;
                uint32 bestQual = 0;
                uint32 bestIlvl = 0;
                bool hasBest = false;
                for (uint8 idx : tierCandidates)
                {
                    ItemPrototype const* proto = sObjectMgr.GetItemPrototype(quest->RewChoiceItemId[idx]);
                    if (!proto)
                        continue;

                    uint32 const count = std::max<uint32>(1u, quest->RewChoiceItemCount[idx]);
                    uint32 const unitVal = std::max(ItemUsageValue::GetBotSellPrice(proto, bot), proto->SellPrice);
                    uint32 const totalVal = unitVal * count;
                    if (!hasBest || totalVal > bestValue ||
                        (totalVal == bestValue && proto->Quality > bestQual) ||
                        (totalVal == bestValue && proto->Quality == bestQual && proto->ItemLevel > bestIlvl))
                    {
                        hasBest = true;
                        bestValue = totalVal;
                        bestQual = proto->Quality;
                        bestIlvl = proto->ItemLevel;
                        bestIdx = idx;
                    }
                }
            }

            return { bestIdx };
        }

        for (uint8 i = 0; i < quest->GetRewChoiceItemsCount(); ++i)
        {
            ItemUsage usage = AI_VALUE2(ItemUsage, "item usage", quest->RewChoiceItemId[i]);
            if (usage == ItemUsage::ITEM_USAGE_EQUIP)
            {
                bestUsage = ItemUsage::ITEM_USAGE_EQUIP;
            }
            else if (usage == ItemUsage::ITEM_USAGE_BAD_EQUIP && bestUsage != ItemUsage::ITEM_USAGE_EQUIP)
            {
                bestUsage = usage;
            }
            else if (usage != ItemUsage::ITEM_USAGE_NONE && bestUsage == ItemUsage::ITEM_USAGE_NONE)
            {
                bestUsage = usage;
            }
        }
        for (uint8 i = 0; i < quest->GetRewChoiceItemsCount(); ++i)
        {
            ItemUsage usage = AI_VALUE2(ItemUsage, "item usage", quest->RewChoiceItemId[i]);
            if (usage == bestUsage)
            {
                returnIds.insert(i);
            }
        }
        return returnIds;
    }
}

void TalkToQuestGiverAction::RewardMultipleItem(Player* requester, Quest const* quest, WorldObject* questGiver, std::string& out)
{
    std::map<std::string, std::string> args;
    args["%quest"] = chat->formatQuest(quest);

    std::set<uint32> bestIds;
    std::ostringstream outid;
    auto questRewardOption = static_cast<QuestRewardOptionType>(AI_VALUE(uint8, "quest reward"));
    if (!ai->IsAlt() ||
        (questRewardOption == QuestRewardOptionType::QUEST_REWARD_CONFIG_DRIVEN && sPlayerbotAIConfig.autoPickReward == "yes") ||
        questRewardOption == QuestRewardOptionType::QUEST_REWARD_OPTION_AUTO
    ) {
        //Pick the first item of the best rewards.
        bestIds = BestRewards(quest);
        // BestRewards() returns an empty set when the quest has no reward choices, so this cannot
        // dereference begin() unconditionally - that was an access violation here. Fall back to
        // index 0 exactly like the branch below already does.
        uint32 rewardIndex = bestIds.empty() ? 0 : *bestIds.begin();
        ItemPrototype const* proto = sObjectMgr.GetItemPrototype(quest->RewChoiceItemId[rewardIndex]);
        if(proto)
        {
            args["%item"] = chat->formatItem(proto);
            out = BOT_TEXT2("quest_status_complete_single_reward", args);

            BroadcastHelper::BroadcastQuestTurnedIn(ai, bot, quest);
        }

        bot->RewardQuest(quest, rewardIndex, questGiver, true);
    }
    else if ((questRewardOption == QuestRewardOptionType::QUEST_REWARD_CONFIG_DRIVEN && sPlayerbotAIConfig.autoPickReward == "no") ||
             questRewardOption == QuestRewardOptionType::QUEST_REWARD_OPTION_LIST
    ) {
        // Old functionality, list rewards.
        AskToSelectReward(requester, quest, out, false);
    }
    else
    {
        // Try to pick the usable item. If multiple, list usable rewards.
        bestIds = BestRewards(quest);
        if (bestIds.size() > 1)
        {
            AskToSelectReward(requester, quest, out, true);
        }
        else
        {
            uint32 rewardIndex = bestIds.empty() ? 0 : *bestIds.begin();
            ItemPrototype const* proto = sObjectMgr.GetItemPrototype(quest->RewChoiceItemId[rewardIndex]);
            if (proto)
            {
                args["%item"] = chat->formatItem(proto);
                out = BOT_TEXT2("quest_status_complete_single_reward", args);

                BroadcastHelper::BroadcastQuestTurnedIn(ai, bot, quest);
            }

            bot->RewardQuest(quest, rewardIndex, questGiver, true);
        }
    }
}

void TalkToQuestGiverAction::AskToSelectReward(Player* requester, Quest const* quest, std::string& out, bool forEquip)
{
    std::ostringstream msg;
    for (uint8 i = 0; i < quest->GetRewChoiceItemsCount(); ++i)
    {
        ItemPrototype const* item = sObjectMgr.GetItemPrototype(quest->RewChoiceItemId[i]);
        ItemUsage usage = AI_VALUE2(ItemUsage, "item usage", quest->RewChoiceItemId[i]);

        if (!forEquip || BestRewards(quest).count(i) > 0)
        {
            msg << "\n" << chat->formatItem(item);
        }
    }

    std::map<std::string, std::string> args;
    args["%quest"] = chat->formatQuest(quest);
    args["%rewards"] = msg.str();

    out = BOT_TEXT2("quest_status_complete_pick_reward", args);
}