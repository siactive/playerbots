
#include "playerbot/playerbot.h"
#include "Maps/BotSenseState.h"
#include "GuildValues.h"
#include "playerbot/strategy/values/BudgetValues.h"
#include "playerbot/strategy/values/CraftValues.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "playerbot/strategy/values/SharedValueContext.h"
#include "playerbot/strategy/values/VendorValues.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/ServerFacade.h"
#include "Guilds/GuildMgr.h"
#include <mutex>
#include <shared_mutex>

using namespace ai;

#ifndef MANGOSBOT_ZERO
Item* GuildAccess::GetGuildItem(uint8 TabId, uint8 SlotId)
{
    if (TabId >= GetPurchasedTabs() || SlotId >= GUILD_BANK_MAX_SLOTS)
        return nullptr;
    return m_TabList[TabId].Slots[SlotId];
}
#endif

std::string GuildOrderValue::TrimWhitespace(const std::string& str)
{
    std::string result = str;
    result.erase(result.begin(), std::find_if(result.begin(), result.end(), [](unsigned char ch) { return !std::isspace(ch); }));
    result.erase(std::find_if(result.rbegin(), result.rend(), [](unsigned char ch) { return !std::isspace(ch); }).base(), result.end());
    return result;
}

bool GuildOrderValue::ParseOrderPrefix(const std::string& note, const std::string& prefix, std::string& outBody)
{
    auto pos = note.find(prefix);
    if (pos == std::string::npos)
        return false;

    std::string body = TrimWhitespace(note.substr(pos + prefix.size()));
    if (body.empty())
        return false;

    outBody = body;
    return true;
}

char* strstri(const char* haystack, const char* needle);

uint32 GuildOrderValue::FindItemByName(const std::string& name)
{
    static std::unordered_map<std::string, uint32> s_cache;
    static std::shared_mutex s_cacheMutex;

    std::string lowerName = name;
    std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(), [](unsigned char c) { return std::tolower(c); });

    {
        std::shared_lock<std::shared_mutex> lock(s_cacheMutex);
        auto it = s_cache.find(lowerName);
        if (it != s_cache.end())
            return it->second;
    }

    uint32 substringMatch = 0;

    for (uint32 itemId = 0; itemId < sItemStorage.GetMaxEntry(); ++itemId)
    {
        ItemPrototype const* proto = sItemStorage.LookupEntry<ItemPrototype>(itemId);
        if (!proto)
            continue;

        if (proto->Class == ITEM_CLASS_RECIPE ||
            proto->Class == ITEM_CLASS_WEAPON ||
            proto->Class == ITEM_CLASS_ARMOR)
            continue;

        if (name.size() == strlen(proto->Name1) && strstri(proto->Name1, name.c_str()))
        {
            substringMatch = itemId;
            break;
        }

        if (!substringMatch && strstri(proto->Name1, name.c_str()))
            substringMatch = itemId;
    }

    std::unique_lock<std::shared_mutex> lock(s_cacheMutex);
    return s_cache.emplace(lowerName, substringMatch).first->second;
}

std::vector<std::pair<uint32, int8>> ai::FindRepeatableQuestsRewardingItem(uint32 itemId)
{
    static std::unordered_map<uint32, std::vector<std::pair<uint32, int8>>> s_cache;
    static std::shared_mutex s_cacheMutex;

    {
        std::shared_lock<std::shared_mutex> lock(s_cacheMutex);
        auto cacheIt = s_cache.find(itemId);
        if (cacheIt != s_cache.end())
            return cacheIt->second;
    }

    std::vector<std::pair<uint32, int8>> result;

    ObjectMgr::QuestMap const& questMap = sObjectMgr.GetQuestTemplates();
    for (auto& [questId, questPtr] : questMap)
    {
        Quest* quest = questPtr.get();
        if (!quest || !quest->IsActive())
            continue;

        if (!quest->IsRepeatable())
            continue;

        for (uint8 i = 0; i < quest->GetRewChoiceItemsCount(); ++i)
        {
            if (quest->RewChoiceItemId[i] == itemId)
            {
                result.push_back({ questId, (int8)i });
                break;
            }
        }

        for (uint8 i = 0; i < quest->GetRewItemsCount(); ++i)
        {
            if (quest->RewItemId[i] == itemId)
            {
                result.push_back({ questId, -1 });
                break;
            }
        }
    }

    std::unique_lock<std::shared_mutex> lock(s_cacheMutex);
    return s_cache.emplace(itemId, std::move(result)).first->second;
}

uint32 ai::CountGuildFinishedItemDeficit(Player* bot, uint32 itemId, const std::vector<GuildShareItemEntry>& shareList)
{
    if (!bot->GetGuildId())
        return 0;

    if (ai::IsInParallelBotSense())
        throw ai::SenseDeferredException{};

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
    if (!guild)
        return 0;

    struct CountOnlineMembers
    {
        uint32 itemId;
        const std::vector<GuildShareItemEntry>& shareList;
        uint32 deficit;

        CountOnlineMembers(uint32 id, const std::vector<GuildShareItemEntry>& list)
            : itemId(id), shareList(list), deficit(0) {
        }

        void operator()(Player* player)
        {
            if (!player)
                return;

            for (const auto& entry : shareList)
            {
                if (entry.itemId != itemId)
                    continue;

                if (!entry.MatchesPlayer(player))
                    continue;

                uint32 has = 0;
                if (PlayerbotAI* memberAi = player->GetPlayerbotAI())
                    has = memberAi->GetInventoryItemsCountWithId(itemId);
                else
                    has = player->GetItemCount(itemId, true);

                if (has < entry.amount)
                    deficit += entry.amount - has;

                break;
            }
        }
    };

    CountOnlineMembers worker(itemId, shareList);
    guild->BroadcastWorker(worker);

    return worker.deficit;
}

static std::unordered_map<uint32, uint32> CountGuildFinishedItemDeficits(
    Player* bot,
    const std::set<uint32>& itemIds,
    const std::vector<GuildShareItemEntry>& shareList)
{
    std::unordered_map<uint32, uint32> deficits;

    if (!bot->GetGuildId())
        return deficits;

    if (ai::IsInParallelBotSense())
        throw ai::SenseDeferredException{};

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
    if (!guild)
        return deficits;

    struct CountAllDeficits
    {
        const std::set<uint32>& itemIds;
        const std::vector<GuildShareItemEntry>& shareList;
        std::unordered_map<uint32, uint32>& deficits;

        CountAllDeficits(const std::set<uint32>& ids, const std::vector<GuildShareItemEntry>& list,
            std::unordered_map<uint32, uint32>& out)
            : itemIds(ids), shareList(list), deficits(out) {
        }

        void operator()(Player* player)
        {
            if (!player)
                return;

            for (const auto& entry : shareList)
            {
                if (itemIds.find(entry.itemId) == itemIds.end())
                    continue;

                if (!entry.MatchesPlayer(player))
                    continue;

                uint32 has = 0;
                PlayerbotAI* memberAi = player->GetPlayerbotAI();
                if (memberAi)
                    has = memberAi->GetInventoryItemsCountWithId(entry.itemId);
                else
                    has = player->GetItemCount(entry.itemId, true);

                if (has < entry.amount)
                    deficits[entry.itemId] += entry.amount - has;
            }
        }
    };

    CountAllDeficits worker(itemIds, shareList, deficits);
    guild->BroadcastWorker(worker);

    return deficits;
}

static std::unordered_map<uint32, uint32> BuildCraftSpellMap(Player* bot, const std::set<uint32>& itemIds)
{
    std::unordered_map<uint32, uint32> craftMap;
    std::set<uint32> remaining = itemIds;

    for (auto& [spellId, spellState] : bot->GetSpellMap())
    {
        if (remaining.empty())
            break;

        if (spellState.state == PLAYERSPELL_REMOVED || spellState.disabled || IsPassiveSpell(spellId))
            continue;

        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            continue;

        for (int i = 0; i < 3; ++i)
        {
            if (pSpellInfo->Effect[i] == SPELL_EFFECT_CREATE_ITEM)
            {
                uint32 createdItem = pSpellInfo->EffectItemType[i];
                if (remaining.count(createdItem))
                {
                    craftMap[createdItem] = spellId;
                    remaining.erase(createdItem);
                }
            }
        }
    }

    return craftMap;
}

static std::unordered_map<uint32, uint32> ComputeRemainingNeeds(
    PlayerbotAI* ai,
    const std::set<uint32>& itemIds,
    const std::unordered_map<uint32, uint32>& deficits)
{
    std::unordered_map<uint32, uint32> remaining;
    for (uint32 itemId : itemIds)
    {
        auto deficitIt = deficits.find(itemId);
        uint32 guildDeficit = (deficitIt != deficits.end()) ? deficitIt->second : 0;
        if (guildDeficit == 0)
            continue;

        uint32 currentCount = ai->GetInventoryItemsCountWithId(itemId);
        if (currentCount >= guildDeficit)
            continue;

        remaining[itemId] = guildDeficit - currentCount;
    }
    return remaining;
}

static bool HasSkipOrderNote(Player* bot)
{
    if (!bot->GetGuildId())
        return false;

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
    if (!guild)
        return false;

    MemberSlot* member = guild->GetMemberSlot(bot->GetObjectGuid());
    if (!member)
        return false;

    std::string note = member->OFFnote;
    if (note.empty())
        return false;

    std::string lower = note;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });

    lower.erase(lower.begin(), std::find_if(lower.begin(), lower.end(), [](unsigned char ch) { return !std::isspace(ch); }));
    lower.erase(std::find_if(lower.rbegin(), lower.rend(), [](unsigned char ch) { return !std::isspace(ch); }).base(), lower.end());

    return lower == "skip order";
}

GuildOrder GuildOrderValue::Calculate()
{
    GuildOrder order;

    if (!bot->GetGuildId())
        return order;

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
    if (!guild)
        return order;

    MemberSlot* member = guild->GetMemberSlot(bot->GetObjectGuid());
    if (!member)
        return order;

    std::string note = member->OFFnote;

    if (!note.empty())
    {
        std::string lower = note;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
        std::string trimmed = TrimWhitespace(lower);
        if (trimmed == "skip order")
            return order;
    }

    if (note.empty())
    {
        GuildOrder craftOrder = AI_VALUE(GuildOrder, "guild share craft order");
        if (craftOrder.IsValid())
            return craftOrder;

        GuildOrder questRewardOrder = AI_VALUE(GuildOrder, "guild share quest reward order");
        if (questRewardOrder.IsValid())
            return questRewardOrder;

        return AI_VALUE(GuildOrder, "guild share farm order");
    }

    std::string body;

    if (ParseOrderPrefix(note, "Craft:", body))
    {
        order.type = GuildOrderType::Craft;

        // Parse optional amount for craft orders:
        // Craft: <item> <amount>
        auto lastSpace = body.rfind(' ');
        if (lastSpace != std::string::npos)
        {
            std::string lastToken = body.substr(lastSpace + 1);
            bool isNumber = !lastToken.empty() && std::all_of(lastToken.begin(), lastToken.end(), ::isdigit);

            if (isNumber)
            {
                order.amount = std::stoul(lastToken);
                order.target = TrimWhitespace(body.substr(0, lastSpace));
                return order;
            }
        }

        order.target = body;
        order.amount = 1;
    }
    else if (ParseOrderPrefix(note, "Farm:", body))
    {
        order.type = GuildOrderType::Farm;

        // Parse optional amount for farm orders:
        // Farm: <item> <amount>
        auto lastSpace = body.rfind(' ');
        if (lastSpace != std::string::npos)
        {
            std::string lastToken = body.substr(lastSpace + 1);
            bool isNumber = !lastToken.empty() && std::all_of(lastToken.begin(), lastToken.end(), ::isdigit);

            if (isNumber)
            {
                order.amount = std::stoul(lastToken);
                order.target = TrimWhitespace(body.substr(0, lastSpace));
                return order;
            }
        }

        order.target = body;
    }
    else if (ParseOrderPrefix(note, "Kill:", body))
    {
        order.type = GuildOrderType::Kill;
        order.target = body;
    }
    else if (ParseOrderPrefix(note, "Explore:", body))
    {
        order.type = GuildOrderType::Explore;
        order.target = body;
    }

    if (!order.IsValid())
    {
        GuildOrder craftOrder = AI_VALUE(GuildOrder, "guild share craft order");
        if (craftOrder.IsValid())
            return craftOrder;

        GuildOrder questRewardOrder = AI_VALUE(GuildOrder, "guild share quest reward order");
        if (questRewardOrder.IsValid())
            return questRewardOrder;

        return AI_VALUE(GuildOrder, "guild share farm order");
    }

    return order;
}

static std::string TrimWS(const std::string& str)
{
    std::string result = str;
    result.erase(result.begin(), std::find_if(result.begin(), result.end(), [](unsigned char ch) { return !std::isspace(ch); }));
    result.erase(std::find_if(result.rbegin(), result.rend(), [](unsigned char ch) { return !std::isspace(ch); }).base(), result.end());
    return result;
}

uint8 GuildShareListValue::ParseClassName(const std::string& name)
{
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });

    if (lower == "warrior")  return CLASS_WARRIOR;
    if (lower == "paladin")  return CLASS_PALADIN;
    if (lower == "hunter")   return CLASS_HUNTER;
    if (lower == "rogue")    return CLASS_ROGUE;
    if (lower == "priest")   return CLASS_PRIEST;
    if (lower == "shaman")   return CLASS_SHAMAN;
    if (lower == "mage")     return CLASS_MAGE;
    if (lower == "warlock")  return CLASS_WARLOCK;
    if (lower == "druid")    return CLASS_DRUID;
#ifdef CLASS_DEATH_KNIGHT
    if (lower == "deathknight" || lower == "death knight" || lower == "dk") return CLASS_DEATH_KNIGHT;
#endif
    return 0;
}

GuildShareFilter GuildShareListValue::ParseRoleFilter(const std::string& name)
{
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });

    if (lower == "all")    return GuildShareFilter::FILTER_ALL;
    if (lower == "melee")  return GuildShareFilter::FILTER_MELEE;
    if (lower == "ranged") return GuildShareFilter::FILTER_RANGED;
    if (lower == "tank")   return GuildShareFilter::FILTER_TANK;
    if (lower == "dps")    return GuildShareFilter::FILTER_DPS;
    if (lower == "heal")   return GuildShareFilter::FILTER_HEAL;

    return GuildShareFilter::FILTER_CLASS;
}

bool GuildShareItemEntry::MatchesPlayer(Player* player) const
{
    if (!player)
        return false;

    switch (filter)
    {
    case GuildShareFilter::FILTER_CLASS:
        return player->getClass() == playerClass;

    case GuildShareFilter::FILTER_ALL:
        return true;

    case GuildShareFilter::FILTER_MELEE:
    {
        PlayerbotAI* ai = player->GetPlayerbotAI();
        if (!ai)
            return true;
        return !ai->IsRanged(player, false);
    }

    case GuildShareFilter::FILTER_RANGED:
    {
        PlayerbotAI* ai = player->GetPlayerbotAI();
        if (!ai)
            return true;
        return ai->IsRanged(player, false);
    }

    case GuildShareFilter::FILTER_TANK:
    {
        PlayerbotAI* ai = player->GetPlayerbotAI();
        if (!ai)
            return true;
        return ai->IsTank(player, false);
    }

    case GuildShareFilter::FILTER_DPS:
    {
        PlayerbotAI* ai = player->GetPlayerbotAI();
        if (!ai)
            return true;
        return !ai->IsTank(player, false) && !ai->IsHeal(player, false);
    }

    case GuildShareFilter::FILTER_HEAL:
    {
        PlayerbotAI* ai = player->GetPlayerbotAI();
        if (!ai)
            return true;
        return ai->IsHeal(player, false);
    }

    default:
        return false;
    }
}

// Parse the guild info tab "Share: <class/role> <item1> <amount>, <item2> <amount>, ..."
std::vector<GuildShareItemEntry> GuildShareListValue::Calculate()
{
    std::vector<GuildShareItemEntry> result;

    if (!bot->GetGuildId())
        return result;

    if (HasSkipOrderNote(bot))
        return result;

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
    if (!guild)
        return result;

    std::string ginfo = guild->GetGINFO();
    if (ginfo.empty())
        return result;

    auto sharePos = ginfo.find("Share:");
    if (sharePos == std::string::npos)
        return result;

    std::string shareSection = ginfo.substr(sharePos + 6);

    std::istringstream stream(shareSection);
    std::string line;

    while (std::getline(stream, line))
    {
        line = TrimWS(line);
        if (line.empty())
            continue;

        auto firstSpace = line.find(' ');
        if (firstSpace == std::string::npos)
            continue;

        std::string filterName = TrimWS(line.substr(0, firstSpace));

        if (!filterName.empty() && filterName.back() == ':')
            filterName.pop_back();

        // Try role filter first (All, Melee, Ranged, Tank, DPS, Heal)
        GuildShareFilter roleFilter = ParseRoleFilter(filterName);
        uint8 playerClass = 0;

        if (roleFilter == GuildShareFilter::FILTER_CLASS)
        {
            playerClass = ParseClassName(filterName);
            if (!playerClass)
                break;
        }

        std::string itemsSection = TrimWS(line.substr(firstSpace + 1));
        if (itemsSection.empty())
            continue;

        std::istringstream itemStream(itemsSection);
        std::string itemEntry;

        while (std::getline(itemStream, itemEntry, ','))
        {
            itemEntry = TrimWS(itemEntry);
            if (itemEntry.empty())
                continue;

            auto lastSpace = itemEntry.rfind(' ');
            if (lastSpace == std::string::npos)
                continue;

            std::string amountStr = TrimWS(itemEntry.substr(lastSpace + 1));
            bool isNumber = !amountStr.empty() && std::all_of(amountStr.begin(), amountStr.end(), ::isdigit);
            if (!isNumber)
                continue;

            uint32 amount = std::stoul(amountStr);
            std::string itemName = TrimWS(itemEntry.substr(0, lastSpace));
            if (itemName.empty() || !amount)
                continue;

            uint32 itemId = GuildOrderValue::FindItemByName(itemName);
            if (!itemId)
            {
                sLog.outDetail("GuildShareList: item not found: '%s'", itemName.c_str());
                continue;
            }

            GuildShareItemEntry entry;
            entry.filter = roleFilter;
            entry.playerClass = playerClass;
            entry.itemId = itemId;
            entry.amount = amount;
            result.push_back(entry);
        }
    }

    return result;
}

GuildOrder GuildShareCraftOrderValue::Calculate()
{
    GuildOrder order;

    if (!bot->GetGuildId())
        return order;

    std::vector<GuildShareItemEntry> shareList = AI_VALUE(std::vector<GuildShareItemEntry>, "guild share list");
    if (shareList.empty())
        return order;

    std::set<uint32> finishedItemIds;
    for (const auto& entry : shareList)
        finishedItemIds.insert(entry.itemId);

    std::unordered_map<uint32, uint32> craftSpells = BuildCraftSpellMap(bot, finishedItemIds);
    if (craftSpells.empty())
        return order;

    std::set<uint32> craftableIds;
    for (const auto& [itemId, spellId] : craftSpells)
        craftableIds.insert(itemId);

    std::unordered_map<uint32, uint32> deficits = CountGuildFinishedItemDeficits(bot, craftableIds, shareList);
    std::unordered_map<uint32, uint32> remaining = ComputeRemainingNeeds(ai, craftableIds, deficits);

    struct CraftCandidate
    {
        uint32 itemId;
        uint32 needed;
        std::string name;
    };

    std::vector<CraftCandidate> candidates;

    for (const auto& [itemId, needed] : remaining)
    {
        auto craftIt = craftSpells.find(itemId);
        if (craftIt == craftSpells.end())
            continue;

        uint32 craftSpellId = craftIt->second;

        if (!ai->HasFreeCraftingCheat() && !AI_VALUE2(bool, "can craft spell", craftSpellId))
            continue;

        ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);
        if (!proto)
            continue;

        candidates.push_back({ itemId, needed, proto->Name1 });
    }

    if (candidates.empty())
        return order;

    const CraftCandidate& chosen = candidates[urand(0, candidates.size() - 1)];

    order.type = GuildOrderType::Craft;
    order.target = chosen.name;
    order.amount = chosen.needed;
    return order;
}

GuildOrder GuildShareFarmOrderValue::Calculate()
{
    GuildOrder order;

    if (!bot->GetGuildId())
        return order;

    std::vector<GuildShareItemEntry> shareList = AI_VALUE(std::vector<GuildShareItemEntry>, "guild share list");
    if (shareList.empty())
        return order;

    bool hasHerbalism = ai->HasSkill(SKILL_HERBALISM);
    bool hasMining = ai->HasSkill(SKILL_MINING);
    bool hasSkinning = ai->HasSkill(SKILL_SKINNING);
    bool hasAlchemy = ai->HasSkill(SKILL_ALCHEMY);
    bool hasBlacksmithing = ai->HasSkill(SKILL_BLACKSMITHING);
    bool hasEngineering = ai->HasSkill(SKILL_ENGINEERING);
    bool hasLeatherworking = ai->HasSkill(SKILL_LEATHERWORKING);
    bool hasTailoring = ai->HasSkill(SKILL_TAILORING);
    bool hasEnchanting = ai->HasSkill(SKILL_ENCHANTING);
    bool hasCooking = ai->HasSkill(SKILL_COOKING);
    bool hasFirstAid = ai->HasSkill(SKILL_FIRST_AID);
    bool hasAnyGathering = hasHerbalism || hasMining || hasSkinning;

    bool hasAnyGatherOrCraft = hasAnyGathering ||
        hasAlchemy || hasBlacksmithing || hasEngineering || hasLeatherworking ||
        hasTailoring || hasEnchanting || hasCooking || hasFirstAid;

    if (!hasAnyGatherOrCraft)
        return order;

    std::set<uint32> finishedItemIds;
    for (const auto& entry : shareList)
        finishedItemIds.insert(entry.itemId);

    std::unordered_map<uint32, uint32> deficits = CountGuildFinishedItemDeficits(bot, finishedItemIds, shareList);
    std::unordered_map<uint32, uint32> itemRemaining = ComputeRemainingNeeds(ai, finishedItemIds, deficits);

#ifdef MANGOSBOT_ZERO
    // In Classic (MANGOSBOT_ZERO), Guild Banks do not exist and GuildShareItemAction only shares finished
    // share-list items (never raw reagents). Only farm reagents for share items this bot can actually craft.
    std::unordered_map<uint32, uint32> craftSpells = BuildCraftSpellMap(bot, finishedItemIds);
#endif

    std::map<uint32, uint32> reagentNeeds;

    for (const auto& [itemId, remaining] : itemRemaining)
    {
        ItemPrototype const* shareProto = sObjectMgr.GetItemPrototype(itemId);
        if (!shareProto)
            continue;

        std::vector<std::pair<uint32, uint32>> reagents = ItemUsageValue::GetAllReagentItemIdsForCraftingItem(shareProto);

        if (reagents.empty())
        {
            reagentNeeds[itemId] += remaining;
            continue;
        }

#ifdef MANGOSBOT_ZERO
        if (craftSpells.find(itemId) == craftSpells.end())
            continue;
#endif

        for (const auto& [reagentId, reagentCount] : reagents)
        {
            reagentNeeds[reagentId] += reagentCount * remaining;
        }
    }

    if (reagentNeeds.empty())
        return order;

    // 20% chance to move to auctioneer instead of farming
    if (urand(1, 100) <= 20 && bot->GetMoney() >= 100)
    {
        std::vector<uint32> neededItemIds;
        for (const auto& [reagentId, totalNeeded] : reagentNeeds)
        {
            uint32 currentCount = ai->GetInventoryItemsCountWithId(reagentId);
            if (currentCount < totalNeeded)
                neededItemIds.push_back(reagentId);
        }

        if (!neededItemIds.empty())
        {
            uint32 chosenId = neededItemIds[urand(0, neededItemIds.size() - 1)];
            ItemPrototype const* chosenProto = sObjectMgr.GetItemPrototype(chosenId);
            if (chosenProto)
            {
                order.type = GuildOrderType::AuctionHouse;
                order.target = chosenProto->Name1;
                order.amount = reagentNeeds[chosenId] - ai->GetInventoryItemsCountWithId(chosenId);
                return order;
            }
        }
    }

    struct FarmCandidate
    {
        uint32 itemId;
        uint32 needed;
        uint32 priority;
    };

    std::vector<FarmCandidate> candidates;
    uint32 bestPriority = 4;

    for (const auto& [reagentId, totalNeeded] : reagentNeeds)
    {
        ItemPrototype const* reagentProto = sObjectMgr.GetItemPrototype(reagentId);
        if (!reagentProto)
            continue;

        uint32 currentCount = ai->GetInventoryItemsCountWithId(reagentId);
        if (currentCount >= totalNeeded)
            continue;

        uint32 remaining = totalNeeded - currentCount;

        std::list<int32> dropEntries = GAI_VALUE2(std::list<int32>, "item drop list", reagentId);

        bool dropsFromGatherNode = false;
        bool dropsFromMob = false;
        for (int32 entry : dropEntries)
        {
            if (entry < 0)
                dropsFromGatherNode = true;
            else
                dropsFromMob = true;

            if (dropsFromGatherNode && dropsFromMob)
                break;
        }

        uint32 priority = 4;

        if (dropsFromGatherNode && hasAnyGathering)
        {
            priority = 0;
        }
        else if (dropsFromMob)
        {
            bool hasRelevantCraftSkill = false;
            if (hasAlchemy && ItemUsageValue::IsItemUsedBySkill(reagentProto, SKILL_ALCHEMY))
                hasRelevantCraftSkill = true;
            else if (hasBlacksmithing && ItemUsageValue::IsItemUsedBySkill(reagentProto, SKILL_BLACKSMITHING))
                hasRelevantCraftSkill = true;
            else if (hasEngineering && ItemUsageValue::IsItemUsedBySkill(reagentProto, SKILL_ENGINEERING))
                hasRelevantCraftSkill = true;
            else if (hasLeatherworking && ItemUsageValue::IsItemUsedBySkill(reagentProto, SKILL_LEATHERWORKING))
                hasRelevantCraftSkill = true;
            else if (hasTailoring && ItemUsageValue::IsItemUsedBySkill(reagentProto, SKILL_TAILORING))
                hasRelevantCraftSkill = true;
            else if (hasEnchanting && ItemUsageValue::IsItemUsedBySkill(reagentProto, SKILL_ENCHANTING))
                hasRelevantCraftSkill = true;
            else if (hasCooking && ItemUsageValue::IsItemUsedBySkill(reagentProto, SKILL_COOKING))
                hasRelevantCraftSkill = true;
            else if (hasFirstAid && ItemUsageValue::IsItemUsedBySkill(reagentProto, SKILL_FIRST_AID))
                hasRelevantCraftSkill = true;

            if (dropsFromGatherNode)
            {
                priority = hasRelevantCraftSkill ? 1 : 2;
            }
            else
            {
                priority = hasRelevantCraftSkill ? 2 : 3;
            }
        }
        else if (dropsFromGatherNode && !hasAnyGathering)
        {
            priority = 3;
        }

        if (priority > 3)
            continue;

        if (priority < bestPriority)
            bestPriority = priority;

        candidates.push_back({ reagentId, remaining, priority });
    }

    if (candidates.empty())
        return order;

    std::vector<FarmCandidate> bestCandidates;
    for (const auto& c : candidates)
    {
        if (c.priority == bestPriority)
            bestCandidates.push_back(c);
    }

    const FarmCandidate& chosen = bestCandidates[urand(0, bestCandidates.size() - 1)];
    ItemPrototype const* bestProto = sObjectMgr.GetItemPrototype(chosen.itemId);
    if (!bestProto)
        return order;

    order.type = GuildOrderType::Farm;
    order.target = bestProto->Name1;
    order.amount = chosen.needed;

    return order;
}

GuildOrder GuildShareQuestRewardOrderValue::Calculate()
{
    GuildOrder order;

    if (!bot->GetGuildId())
        return order;

    std::vector<GuildShareItemEntry> shareList = AI_VALUE(std::vector<GuildShareItemEntry>, "guild share list");
    if (shareList.empty())
        return order;

    struct QuestRewardCandidate
    {
        uint32 itemId;
        uint32 questId;
        int8 rewardChoiceIndex;
        uint32 needed;
        std::string questTitle;
    };

    std::vector<QuestRewardCandidate> candidates;

    for (const auto& entry : shareList)
    {
        if (!entry.MatchesPlayer(bot))
            continue;

        uint32 currentCount = ai->GetInventoryItemsCountWithId(entry.itemId);
        if (currentCount >= entry.amount)
            continue;

        uint32 needed = entry.amount - currentCount;

        auto questRewards = FindRepeatableQuestsRewardingItem(entry.itemId);
        if (questRewards.empty())
            continue;

        std::list<int32> dropEntries = GAI_VALUE2(std::list<int32>, "item drop list", entry.itemId);
        if (!dropEntries.empty())
            continue;

        std::set<uint32> singleItemSet = { entry.itemId };
        std::unordered_map<uint32, uint32> craftSpells = BuildCraftSpellMap(bot, singleItemSet);
        if (!craftSpells.empty())
            continue;

        for (const auto& [questId, rewardIdx] : questRewards)
        {
            Quest const* quest = sObjectMgr.GetQuestTemplate(questId);
            if (!quest)
                continue;

            if (!bot->CanTakeQuest(quest, false) &&
                bot->GetQuestStatus(questId) != QUEST_STATUS_INCOMPLETE &&
                bot->GetQuestStatus(questId) != QUEST_STATUS_COMPLETE)
                continue;

            candidates.push_back({ entry.itemId, questId, rewardIdx, needed, quest->GetTitle() });
        }
    }

    if (candidates.empty())
        return order;

    const QuestRewardCandidate& chosen = candidates[urand(0, candidates.size() - 1)];

    order.type = GuildOrderType::QuestReward;
    order.target = chosen.questTitle;
    order.amount = chosen.needed;
    order.questId = chosen.questId;
    order.rewardItemId = chosen.itemId;

    return order;
}

uint32 GuildShareQuestRewardItemValue::Calculate()
{
    if (!bot->GetGuildId())
        return 0;

    std::vector<GuildShareItemEntry> shareList = AI_VALUE(std::vector<GuildShareItemEntry>, "guild share list");
    if (shareList.empty())
        return 0;

    std::unordered_map<uint32, uint32> neededItems;
    for (const auto& entry : shareList)
    {
        if (!entry.MatchesPlayer(bot))
            continue;

        uint32 currentCount = ai->GetInventoryItemsCountWithId(entry.itemId);
        if (currentCount < entry.amount)
            neededItems[entry.itemId] = entry.amount - currentCount;
    }

    if (neededItems.empty())
        return 0;

    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
            continue;

        QuestStatus status = bot->GetQuestStatus(questId);
        if (status != QUEST_STATUS_COMPLETE)
            continue;

        Quest const* quest = sObjectMgr.GetQuestTemplate(questId);
        if (!quest)
            continue;

        for (uint8 i = 0; i < quest->GetRewChoiceItemsCount(); ++i)
        {
            uint32 rewItemId = quest->RewChoiceItemId[i];
            if (neededItems.find(rewItemId) != neededItems.end())
                return rewItemId;
        }

        for (uint8 i = 0; i < quest->GetRewItemsCount(); ++i)
        {
            uint32 rewItemId = quest->RewItemId[i];
            if (neededItems.find(rewItemId) != neededItems.end())
                return rewItemId;
        }
    }

    return 0;
}

GuildShareTarget GuildShareTargetValue::Calculate()
{
    GuildShareTarget result;

    if (!bot->GetGuildId())
        return result;

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
    if (!guild)
        return result;

    std::vector<GuildShareItemEntry> shareList = AI_VALUE(std::vector<GuildShareItemEntry>, "guild share list");
    if (shareList.empty())
        return result;

    std::unordered_set<uint32> shareItemIds;
    for (const auto& entry : shareList)
        shareItemIds.insert(entry.itemId);

    bool hasAnyShareItem = false;
    for (uint32 itemId : shareItemIds)
    {
        if (ai->GetInventoryItemsCountWithId(itemId) > 0)
        {
            hasAnyShareItem = true;
            break;
        }
    }

    if (!hasAnyShareItem)
        return result;

    std::list<ObjectGuid> nearGuids = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("nearest friendly players")->Get();

    for (auto& guid : nearGuids)
    {
        Player* player = sObjectMgr.GetPlayer(guid);
        if (!player || player == bot || !ai->IsSafe(player))
            continue;

        if (player->GetGuildId() != bot->GetGuildId())
            continue;

        PlayerbotAI* targetAi = player->GetPlayerbotAI();
        if (!targetAi)
            continue;

        if (sServerFacade.GetDistance2d(bot, player) > INTERACTION_DISTANCE)
            continue;

        for (const auto& entry : shareList)
        {
            if (!entry.MatchesPlayer(player))
                continue;

            uint32 botCount = ai->GetInventoryItemsCountWithId(entry.itemId);
            if (botCount == 0)
                continue;

            uint32 targetCount = targetAi->GetInventoryItemsCountWithId(entry.itemId);
            if (targetCount >= entry.amount)
                continue;

            bool botMatchesEntry = entry.MatchesPlayer(bot);
            if (botMatchesEntry)
            {
                if (botCount <= targetCount + 1)
                    continue;
            }

            uint32 needed = entry.amount - targetCount;

            if (botMatchesEntry)
            {
                uint32 evenShare = (botCount + targetCount) / 2;
                uint32 canGive = (botCount > evenShare) ? botCount - evenShare : 0;

                if (canGive == 0)
                    continue;

                if (needed > canGive)
                    needed = canGive;
            }

            result.receiver = player;
            result.itemId = entry.itemId;
            result.amount = needed;
            return result;
        }
    }

    return result;
}

bool NeedsProfessionReagentsValue::IsEssentialProfessionTool(uint32 itemId)
{
    switch (itemId)
    {
        case 2901:  // Mining Pick
        case 7005:  // Skinning Knife
        case 5956:  // Blacksmith Hammer
        case 6256:  // Fishing Pole
        case 6219:  // Arclight Spanner
        case 6218:  // Runed Copper Rod
        case 6339:  // Runed Silver Rod
        case 11130: // Runed Golden Rod
        case 11145: // Runed Truesilver Rod
        case 16207: // Runed Arcanite Rod
        case 4470:  // Simple Wood
        case 4471:  // Flint and Tinder
            return true;
        case 6217:  // Copper Rod (to craft Runed Copper Rod)
        case 3371:  // Empty Vial (Alchemy starter catalyst)
        case 2880:  // Weak Flux (Blacksmithing starter catalyst)
        case 2320:  // Coarse Thread (Tailoring/LW starter catalyst)
            return sPlayerbotAIConfig.professionProgressionFixes;
        default:
            return false;
    }
}

bool NeedsProfessionReagentsValue::IsSecondarySkillBook(uint32 itemId)
{
#ifdef MANGOSBOT_ZERO
    if (!sPlayerbotAIConfig.livingEconomyOverhaul)
        return false;

    switch (itemId)
    {
        case 16083: // Expert Fishing - The Bass and You
        case 16072: // Expert Cookbook
        case 16084: // Expert First Aid - Under Wraps
        case 16112: // Manual: Heavy Silk Bandage
        case 16113: // Manual: Mageweave Bandage
            return true;
        default:
            return false;
    }
#else
    (void)itemId;
    return false;
#endif
}

uint32 NeedsProfessionReagentsValue::GetSecondarySkillBookBudget(PlayerbotAI* ai)
{
    if (!ai)
        return 0u;

    if (ai->HasCheat(BotCheatMask::gold))
        return 10000000u;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context)
        return 0u;

    uint32 const rawMoney = bot->GetMoney();
    uint32 const repairAndAmmo =
        AI_VALUE(uint32, "repair cost") +
        AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::ammo);
    uint32 const spellNeed = AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::spells);
    bool hasEligibleSecondaryBookSkill = false;
#ifdef MANGOSBOT_ZERO
    static constexpr SkillType kBookSkills[] = { SKILL_FISHING, SKILL_COOKING, SKILL_FIRST_AID };
    for (SkillType sk : kBookSkills)
    {
        if (!bot->HasSkill(sk))
            continue;
        uint16 const cur = bot->GetSkillValuePure(sk);
        uint16 const mx = bot->GetSkillMaxPure(sk);
        if ((mx == 150 && cur >= 140) ||
            (sk == SKILL_FIRST_AID && ((cur >= 180 && !bot->HasSpell(7929)) || (cur >= 210 && !bot->HasSpell(10840)))))
        {
            hasEligibleSecondaryBookSkill = true;
            break;
        }
    }
#endif
    // Reserve actual current repair bill + ammo, and drop spell/mount starvation once eligible (140+/150 or bandage manuals)
    // so 22s-1g permanent secondary rank unlocks are not blocked by 19-slot hypothetical wipe costs or 70g-100g mount targets.
    uint32 reserve = repairAndAmmo + (hasEligibleSecondaryBookSkill ? 0u : std::min<uint32>(spellNeed, rawMoney / 2u));
#ifdef MANGOSBOT_ZERO
    if (bot->GetLevel() >= 36 && rawMoney < repairAndAmmo + 3 * GOLD)
        reserve += AI_VALUE2(uint32, "money needed for", (uint32)NeedMoneyFor::mount);
#endif
    return rawMoney > reserve ? (rawMoney - reserve) : 0u;
}

std::vector<uint32> NeedsProfessionReagentsValue::GetNeededSecondarySkillBooks(PlayerbotAI* ai, bool checkCooldown)
{
    std::vector<uint32> result;
#ifdef MANGOSBOT_ZERO
    if (!sPlayerbotAIConfig.livingEconomyOverhaul || !ai)
        return result;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context || !bot->IsInWorld() || bot->InBattleGround())
        return result;

    bool const canRunBookTrip = !bot->GetGroup() ||
        (ai->IsGroupLeader() && !ai->HasRealPlayerMaster() &&
         !sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot) &&
         !sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot));
    if (!canRunBookTrip)
        return result;

    if (!WorldPosition(bot).isOverworld() || !ai->AllowActivity(TRAVEL_ACTIVITY))
        return result;

    if (!AI_VALUE(bool, "can buy") || AI_VALUE(uint8, "bag space") >= 90)
        return result;

    if (checkCooldown)
    {
        bool alreadyHeading = false;
        if (TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target"))
        {
            if (travelTarget->IsActive() && travelTarget->GetStatus() != TravelStatus::TRAVEL_STATUS_COOLDOWN)
            {
                for (std::string const& cond : travelTarget->GetConditions())
                {
                    if (cond == "should travel named::skill book vendor")
                    {
                        alreadyHeading = true;
                        break;
                    }
                }
            }
        }

        if (!alreadyHeading)
        {
            time_t const lastTrip = AI_VALUE2_EXISTS(time_t, "manual time", "last skill book vendor trip", 0);
            if (lastTrip && (time(nullptr) - lastTrip) < 1800)
                return result;
        }
    }

    uint32 const budget = GetSecondarySkillBookBudget(ai);
    if (!budget)
        return result;

    struct SecondaryBookEntry
    {
        uint32 itemId;
        uint16 skillId;
        uint32 taughtSpellId;
        uint16 minSkill;
        bool requireMax150;
        uint8 minLevel;
    };

    uint8 const cookingMinLevel = (bot->GetTeam() == ALLIANCE) ? 25u : 30u;
    // Alliance's Deneb Walker stands inside lvl 37-40 Elite Stromgarde Keep; Horde's Balai Lok'Wein is in friendly Brackenwall Village.
    uint8 const firstAidBookMinLevel = (bot->GetTeam() == ALLIANCE) ? 34u : 26u;
    uint8 const heavySilkMinLevel = (bot->GetTeam() == ALLIANCE) ? 34u : 28u;
    const SecondaryBookEntry books[] = {
        { 16083, SKILL_FISHING,   7732,  140, true,  23 },
        { 16072, SKILL_COOKING,   3413,  140, true,  cookingMinLevel },
        { 16084, SKILL_FIRST_AID, 7924,  140, true,  firstAidBookMinLevel },
        { 16112, SKILL_FIRST_AID, 7929,  180, false, heavySilkMinLevel },
        { 16113, SKILL_FIRST_AID, 10840, 210, false, 34 },
    };

    for (SecondaryBookEntry const& b : books)
    {
        if (bot->GetLevel() < b.minLevel || !bot->HasSkill(b.skillId))
            continue;

        uint16 const cur = bot->GetSkillValuePure(b.skillId);
        uint16 const mx = bot->GetSkillMaxPure(b.skillId);
        if (cur < b.minSkill)
            continue;
        if (b.requireMax150 && mx != 150)
            continue;
        if (bot->HasSpell(b.taughtSpellId) || bot->HasItemCount(b.itemId, 1, true))
            continue;

        ItemPrototype const* proto = sObjectMgr.GetItemPrototype(b.itemId);
        if (!proto || proto->BuyPrice > budget || bot->CanUseItem(proto) != EQUIP_ERR_OK)
            continue;

        if (GAI_VALUE2(std::list<int32>, "item vendor list", b.itemId).empty())
            continue;

        result.push_back(b.itemId);
    }
#else
    (void)ai;
    (void)checkCooldown;
#endif
    return result;
}

std::vector<uint32> NeedsProfessionReagentsValue::GetMissingProfessionTools(PlayerbotAI* ai)
{
    std::vector<uint32> missingTools;
    if (!ai)
        return missingTools;

    AiObjectContext* context = ai->GetAiObjectContext();
    Player* bot = ai->GetBot();
    if (!context || !bot)
        return missingTools;

    if (!AI_VALUE(bool, "can buy"))
        return missingTools;

    // Essential starter tools (18c-82c) unlock gathering/crafting and must not be starved by free money for::tradeskill == 0 at low levels.
    uint32 availableMoney = ai->HasCheat(BotCheatMask::gold) ? 10000000 : bot->GetMoney();

    struct RequiredTool
    {
        uint32 itemId;
        SkillType primarySkill;
        SkillType secondarySkill;
        uint32 minSkillValue;
    };

    static const RequiredTool requiredTools[] =
    {
        { 2901,  SKILL_MINING,        SKILL_NONE,        0   }, // Mining Pick
        { 7005,  SKILL_SKINNING,      SKILL_NONE,        0   }, // Skinning Knife
        { 5956,  SKILL_BLACKSMITHING, SKILL_ENGINEERING, 0   }, // Blacksmith Hammer
        { 6256,  SKILL_FISHING,       SKILL_NONE,        0   }, // Fishing Pole
        { 6219,  SKILL_ENGINEERING,   SKILL_NONE,        50  }, // Arclight Spanner
        { 6218,  SKILL_ENCHANTING,    SKILL_NONE,        1   }, // Runed Copper Rod
        { 6339,  SKILL_ENCHANTING,    SKILL_NONE,        100 }, // Runed Silver Rod
        { 11130, SKILL_ENCHANTING,    SKILL_NONE,        150 }, // Runed Golden Rod
        { 11145, SKILL_ENCHANTING,    SKILL_NONE,        200 }, // Runed Truesilver Rod
        { 16207, SKILL_ENCHANTING,    SKILL_NONE,        290 }, // Runed Arcanite Rod
        { 4470,  SKILL_COOKING,       SKILL_NONE,        1   }, // Simple Wood (Basic Campfire)
        { 4471,  SKILL_COOKING,       SKILL_NONE,        1   }, // Flint and Tinder (Basic Campfire)
    };

    for (const auto& tool : requiredTools)
    {
        if (sPlayerbotAIConfig.livingEconomyOverhaul && ai->HasCheat(BotCheatMask::item) &&
            (tool.itemId == 4470 || tool.itemId == 4471))
            continue;

        bool needsTool = (ai->HasSkill(tool.primarySkill) && bot->GetSkillValue(tool.primarySkill) >= tool.minSkillValue)
            || (tool.secondarySkill != SKILL_NONE && ai->HasSkill(tool.secondarySkill) && bot->GetSkillValue(tool.secondarySkill) >= tool.minSkillValue);
        if (!needsTool)
            continue;

        // Check both equipped+bags (HasItemCount) and bag/keyring inventory count to never double-buy equipped tools.
        if (bot->HasItemCount(tool.itemId, 1) || ai->GetInventoryItemsCountWithId(tool.itemId) > 0)
            continue;

        ItemPrototype const* toolProto = sObjectMgr.GetItemPrototype(tool.itemId);
        if (!toolProto)
            continue;

        if (GAI_VALUE2(std::list<int32>, "item vendor list", tool.itemId).empty())
            continue;

        if (toolProto->BuyPrice > availableMoney)
            continue;

        missingTools.push_back(tool.itemId);
    }

    if (sPlayerbotAIConfig.professionProgressionFixes)
    {
        auto maybeAddCatalyst = [&](uint32 itemId, uint32 minMoney)
        {
            if (bot->HasItemCount(itemId, 1) || ai->GetInventoryItemsCountWithId(itemId) > 0)
                return;

            ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);
            if (!proto || proto->BuyPrice > availableMoney || availableMoney < minMoney)
                return;

            if (GAI_VALUE2(std::list<int32>, "item vendor list", itemId).empty())
                return;

            missingTools.push_back(itemId);
        };

        // Copper Rod (6217) is vendor-sold and required to craft Runed Copper Rod (6218).
        if (ai->HasSkill(SKILL_ENCHANTING) && !bot->HasItemCount(6218, 1))
            maybeAddCatalyst(6217, 0);

        // Starter vendor catalysts so multi-reagent professions are not starved when tradeskill surplus budget is 0.
        if (ai->HasSkill(SKILL_ALCHEMY))
            maybeAddCatalyst(3371, 100); // Empty Vial (20c each; require >= 1s)

        if ((ai->HasSkill(SKILL_BLACKSMITHING) && bot->GetSkillValue(SKILL_BLACKSMITHING) >= 25) ||
            (ai->HasSkill(SKILL_ENGINEERING) && bot->GetSkillValue(SKILL_ENGINEERING) >= 50))
            maybeAddCatalyst(2880, 200); // Weak Flux (1s each; require >= 2s)

        if (ai->HasSkill(SKILL_TAILORING) || ai->HasSkill(SKILL_LEATHERWORKING))
            maybeAddCatalyst(2320, 100); // Coarse Thread (10c each; require >= 1s)
    }

    // Dynamic mid/late-tier vendor catalyst sourcing (1-300): for solo overworld bots with
    // all non-vendor partner reagents already in bags for a known primary-profession skill-up
    // craft, surface the missing unlimited-vendor catalyst (Fine Thread, Wooden Stock, Dyes,
    // Bleach, Leaded/Crystal Vial, Strong Flux, Silken/Rune Thread, etc.) when affordable.
    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        !bot->GetGroup() && !bot->InBattleGround() && bot->IsInWorld() &&
        WorldPosition(bot).isOverworld() &&
        AI_VALUE(uint8, "bag space") < 90)
    {
        bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
        time_t const lastDynTrip = AI_VALUE2_EXISTS(time_t, "manual time", "last dynamic reagent vendor trip", 0);
        if (inCapital || !lastDynTrip || (time(nullptr) - lastDynTrip) >= 900)
        {
            uint32 const freeSkillMoney = AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::tradeskill);
            std::unordered_set<uint32> seen(missingTools.begin(), missingTools.end());
            std::vector<uint32> const craftSpells = AI_VALUE(std::vector<uint32>, "craft spells");

            for (uint32 spellId : craftSpells)
            {
                SpellEntry const* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
                if (!pSpellInfo)
                    continue;

                bool isPrimaryCraft = false;
                SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(spellId);
                for (auto itr = bounds.first; itr != bounds.second; ++itr)
                {
                    if (!itr->second)
                        continue;
                    switch (itr->second->skillId)
                    {
                        case SKILL_ALCHEMY:
                        case SKILL_BLACKSMITHING:
                        case SKILL_ENCHANTING:
                        case SKILL_ENGINEERING:
                        case SKILL_LEATHERWORKING:
                        case SKILL_TAILORING:
                            isPrimaryCraft = true;
                            break;
                        default:
                            break;
                    }
                    if (isPrimaryCraft)
                        break;
                }
                if (!isPrimaryCraft)
                    continue;

                if (!ShouldCraftSpellValue::SpellGivesSkillUp(spellId, bot))
                    continue;

                bool hasTotems = true;
                for (uint8 t = 0; t < MAX_SPELL_TOTEMS; ++t)
                {
                    if (pSpellInfo->Totem[t] && !bot->HasItemCount(pSpellInfo->Totem[t], 1))
                    {
                        hasTotems = false;
                        break;
                    }
                }
                if (!hasTotems)
                    continue;

                bool hasAllNonVendorReagents = true;
                std::vector<std::pair<uint32, uint32>> missingVendorReags;
                for (uint8 r = 0; r < MAX_SPELL_REAGENTS; ++r)
                {
                    if (pSpellInfo->Reagent[r] <= 0 || !pSpellInfo->ReagentCount[r])
                        continue;

                    uint32 const rId = static_cast<uint32>(pSpellInfo->Reagent[r]);
                    uint32 const reqCnt = pSpellInfo->ReagentCount[r];
                    ItemPrototype const* rProto = sObjectMgr.GetItemPrototype(rId);
                    if (!rProto)
                    {
                        hasAllNonVendorReagents = false;
                        break;
                    }

                    bool const isUnlimitedVendor =
                        ItemUsageValue::IsItemSoldByAnyVendor(rProto) &&
                        !ItemUsageValue::IsItemSoldByAnyVendorButHasLimitedMaxCount(rProto);

                    uint32 const held = ai->GetInventoryItemsCountWithId(rId);
                    if (!isUnlimitedVendor)
                    {
                        if (held < reqCnt)
                        {
                            hasAllNonVendorReagents = false;
                            break;
                        }
                    }
                    else if (held < reqCnt)
                    {
                        missingVendorReags.push_back({ rId, reqCnt - held });
                    }
                }

                if (!hasAllNonVendorReagents || missingVendorReags.empty())
                    continue;

                for (auto const& [rId, deficit] : missingVendorReags)
                {
                    if (seen.count(rId))
                        continue;

                    ItemPrototype const* rProto = sObjectMgr.GetItemPrototype(rId);
                    if (!rProto)
                        continue;

                    if (GAI_VALUE2(std::list<int32>, "item vendor list", rId).empty())
                        continue;

                    uint32 const buyStep = std::max<uint32>(1u, rProto->BuyCount);
                    uint32 const batches = (deficit + buyStep - 1u) / buyStep;
                    uint32 const neededCost = batches * rProto->BuyPrice;
                    uint32 const budget = VendorHasUsefulItemValue::GetSpecialTradeskillVendorBudget(ai, rProto, rProto->BuyPrice, freeSkillMoney);
                    if (budget < neededCost || budget < rProto->BuyPrice)
                        continue;

                    seen.insert(rId);
                    missingTools.push_back(rId);
                }
            }
        }
    }

    return missingTools;
}

std::vector<uint32> NeedsProfessionReagentsValue::GetMissingReagents(PlayerbotAI* ai)
{
    std::vector<uint32> missing = GetMissingProfessionTools(ai);
    if (!ai)
        return missing;

    AiObjectContext* context = ai->GetAiObjectContext();
    Player* bot = ai->GetBot();
    if (!context || !bot)
        return missing;

    bool hasAnyCraftingSkill =
        ai->HasSkill(SKILL_ALCHEMY) || ai->HasSkill(SKILL_BLACKSMITHING) ||
        ai->HasSkill(SKILL_ENGINEERING) || ai->HasSkill(SKILL_LEATHERWORKING) ||
        ai->HasSkill(SKILL_TAILORING) || ai->HasSkill(SKILL_ENCHANTING) ||
        ai->HasSkill(SKILL_COOKING) || ai->HasSkill(SKILL_FIRST_AID);

    if (!hasAnyCraftingSkill)
        return missing;

    GuildOrder order = AI_VALUE(GuildOrder, "guild order");
    if (!order.IsValid())
        return missing;

    std::vector<GuildShareItemEntry> shareList = AI_VALUE(std::vector<GuildShareItemEntry>, "guild share list");
    if (shareList.empty())
        return missing;

    std::set<uint32> finishedItemIds;
    for (const auto& entry : shareList)
        finishedItemIds.insert(entry.itemId);

    std::unordered_map<uint32, uint32> craftSpells = BuildCraftSpellMap(bot, finishedItemIds);
    if (craftSpells.empty())
        return missing;

    std::set<uint32> craftableItemIds;
    for (const auto& [itemId, spellId] : craftSpells)
        craftableItemIds.insert(itemId);

    if (craftableItemIds.empty())
        return missing;

    std::unordered_map<uint32, uint32> deficits = CountGuildFinishedItemDeficits(bot, craftableItemIds, shareList);
    std::unordered_map<uint32, uint32> remainingMap = ComputeRemainingNeeds(ai, craftableItemIds, deficits);

    if (remainingMap.empty())
        return missing;

    std::set<uint32> itemsToCheck;

    if (order.IsValid())
    {
        uint32 orderItemId = GuildOrderValue::FindItemByName(order.target);

        if (order.IsCraftOrder())
        {
            if (orderItemId && remainingMap.count(orderItemId) && craftSpells.count(orderItemId))
                itemsToCheck.insert(orderItemId);
        }
        else if (order.IsTravelOrder())
        {
            if (orderItemId)
            {
                for (const auto& [itemId, needed] : remainingMap)
                {
                    auto craftIt = craftSpells.find(itemId);
                    if (craftIt == craftSpells.end())
                        continue;

                    const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(craftIt->second);
                    if (!pSpellInfo)
                        continue;

                    bool usesFarmedItem = false;
                    for (uint8 i = 0; i < MAX_SPELL_REAGENTS; i++)
                    {
                        if (pSpellInfo->Reagent[i] == static_cast<int32>(orderItemId))
                        {
                            usesFarmedItem = true;
                            break;
                        }
                    }

                    if (!usesFarmedItem)
                    {
                        ItemPrototype const* craftProto = sObjectMgr.GetItemPrototype(itemId);
                        if (craftProto)
                        {
                            auto reagents = ItemUsageValue::GetAllReagentItemIdsForCraftingItem(craftProto);
                            for (const auto& [reagentId, count] : reagents)
                            {
                                if (reagentId == orderItemId)
                                {
                                    usesFarmedItem = true;
                                    break;
                                }
                            }
                        }
                    }

                    if (usesFarmedItem)
                        itemsToCheck.insert(itemId);
                }
            }
        }
    }

    if (itemsToCheck.empty())
    {
        for (const auto& [itemId, needed] : remainingMap)
        {
            if (craftSpells.count(itemId))
                itemsToCheck.insert(itemId);
        }
    }

    std::unordered_set<uint32> seen(missing.begin(), missing.end());
    for (uint32 itemId : itemsToCheck)
    {
        auto craftIt = craftSpells.find(itemId);
        if (craftIt == craftSpells.end())
            continue;

        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(craftIt->second);
        if (!pSpellInfo)
            continue;

        for (uint8 i = 0; i < MAX_SPELL_REAGENTS; i++)
        {
            if (!pSpellInfo->ReagentCount[i] || !pSpellInfo->Reagent[i])
                continue;

            uint32 reagentId = pSpellInfo->Reagent[i];

            if (!seen.insert(reagentId).second)
                continue;

            const ItemPrototype* reagentProto = sObjectMgr.GetItemPrototype(reagentId);
            if (!reagentProto)
                continue;

            if (!ItemUsageValue::IsItemSoldByAnyVendor(reagentProto))
                continue;

            if (ItemUsageValue::IsItemSoldByAnyVendorButHasLimitedMaxCount(reagentProto))
                continue;

            uint32 currentCount = ai->GetInventoryItemsCountWithId(reagentId);
            if (currentCount > 0)
                continue;

            missing.push_back(reagentId);
        }
    }

    return missing;
}

bool NeedsProfessionReagentsValue::Calculate()
{
    return !GetMissingReagents(ai).empty();
}

uint8 PetitionSignsValue::Calculate()
{
    if (bot->GetGuildId())
        return 0;

    std::list<Item*> petitions = AI_VALUE2(std::list<Item*>, "inventory items", chat->formatQItem(5863));

    if (petitions.empty())
        return 0;

    if (ai::IsInParallelBotSense())
        throw ai::SenseDeferredException{};

    auto result = CharacterDatabase.PQuery("SELECT playerguid FROM petition_sign WHERE petitionguid = '%u'", petitions.front()->GetObjectGuid().GetCounter());

    return result ? (uint8)result->GetRowCount() : 0;
};

bool CanBuyTabard::Calculate()
{
	if (!bot->GetGuildId())
		return false;

	if (AI_VALUE(TravelTarget*,"travel target")->GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL)
		return false;

	bool inCity = false;
	AreaTableEntry const* areaEntry = GetAreaEntryByAreaID(sServerFacade.GetAreaId(bot));
	if (areaEntry)
	{
		if (areaEntry->zone)
			areaEntry = GetAreaEntryByAreaID(areaEntry->zone);

		if (areaEntry && areaEntry->flags & AREA_FLAG_CAPITAL)
			inCity = true;
	}

	if (!inCity)
		return false;

	if (AI_VALUE2(uint32, "item count", chat->formatQItem(5976)))
		return false;

	if (AI_VALUE2(uint32, "free money for", uint32(NeedMoneyFor::guild)) < 10000)
		return false;

	return true;
}
