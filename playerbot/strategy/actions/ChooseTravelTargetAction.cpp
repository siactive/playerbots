
#include "playerbot/playerbot.h"
#include "playerbot/LootObjectStack.h"
#include "ChooseTravelTargetAction.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/values/TravelValues.h"
#include "playerbot/strategy/values/SharedValueContext.h"
#include "playerbot/strategy/values/GuildValues.h"
#include "playerbot/strategy/values/QuestValues.h"
#include "playerbot/strategy/values/FreeMoveValues.h"
#include "playerbot/strategy/values/CraftValues.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "playerbot/strategy/values/LootValues.h"
#include "playerbot/strategy/actions/ChooseRpgTargetAction.h"
#include "playerbot/FactionMarketLedger.h"
#ifdef GenerateBotTests
#include "playerbot/strategy/tests/TravelProbe.h"
#endif
#include "Guilds/GuildMgr.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <shared_mutex>
#include <unordered_set>

using namespace ai;

namespace
{
    bool IsDemandGuidedGatherPurpose(TravelDestinationPurpose purpose)
    {
        return purpose == TravelDestinationPurpose::GatherHerbalism ||
            purpose == TravelDestinationPurpose::GatherMining ||
            purpose == TravelDestinationPurpose::GatherSkinning;
    }

    // Thread-safe cached extraction of direct loot item IDs for herb/vein GOs and skinnable creatures.
    // Stage A / multi-thread safe; zero per-call DB or loot-table scans after first visit per entry.
    std::vector<uint32> GetGatherDestinationLootItems(int32 entry, TravelDestinationPurpose purpose)
    {
        if (entry == 0 || !IsDemandGuidedGatherPurpose(purpose))
            return {};

        int64 const cacheKey = (static_cast<int64>(static_cast<uint32>(purpose)) << 33) ^
            static_cast<int64>(static_cast<uint32>(entry));

        static std::shared_mutex s_gatherLootMutex;
        static std::unordered_map<int64, std::vector<uint32>> s_gatherLootCache;

        {
            std::shared_lock<std::shared_mutex> readLock(s_gatherLootMutex);
            auto it = s_gatherLootCache.find(cacheKey);
            if (it != s_gatherLootCache.end())
                return it->second;
        }

        std::vector<uint32> items;
        LootTemplateAccess const* lTemplate = nullptr;
        if (purpose == TravelDestinationPurpose::GatherSkinning && entry > 0)
        {
            lTemplate = DropMapValue::GetLootTemplate(
                ObjectGuid(HIGHGUID_UNIT, static_cast<uint32>(entry), uint32(1)), LOOT_SKINNING);
        }
        else if (entry < 0)
        {
            lTemplate = DropMapValue::GetLootTemplate(
                ObjectGuid(HIGHGUID_GAMEOBJECT, static_cast<uint32>(-entry), uint32(1)), LOOT_CORPSE);
        }

        if (lTemplate)
        {
            auto addEntry = [&](LootStoreItem const& lItem)
            {
                if (lItem.mincountOrRef > 0 && lItem.itemid > 0 &&
                    std::find(items.begin(), items.end(), lItem.itemid) == items.end())
                {
                    items.push_back(lItem.itemid);
                }
            };

            for (LootStoreItem const& lItem : lTemplate->Entries)
                addEntry(lItem);

            for (LootLootGroupAccess const& group : lTemplate->Groups)
            {
                for (LootStoreItem const& lItem : group.ExplicitlyChanced)
                    addEntry(lItem);
                for (LootStoreItem const& lItem : group.EqualChanced)
                    addEntry(lItem);
            }
        }

        std::unique_lock<std::shared_mutex> writeLock(s_gatherLootMutex);
        auto [it, inserted] = s_gatherLootCache.emplace(cacheKey, std::move(items));
        return it->second;
    }

    // Resolve level/class-appropriate vendor entries for organic restock (arrows/bullets/thrown, poisons, food/water)
    // so overworld restock trips head straight to an actual Bowyer/Gunsmith/Poison/Food vendor.
    void CollectOrganicRestockVendorEntries(PlayerbotAI* ai, Player* bot, AiObjectContext* context, std::vector<int32>& outEntries)
    {
        outEntries.clear();
        if (!ai || !bot || !context)
            return;

        uint8 const level = bot->GetLevel();
        std::vector<uint32> probeItemIds;

        bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
        uint32 const ammoThreshold = (bot->getClass() == CLASS_HUNTER && inCapital) ? 400u : 150u;

        bool checkAmmo = ChooseRpgTargetAction::NeedsAffordableAmmoRestock(ai, ammoThreshold);
        Player* ammoBot = checkAmmo ? bot : nullptr;
        if (!checkAmmo && !sPlayerbotAIConfig.cheatFreeAmmo && bot->GetGroup() && ai->IsGroupLeader())
        {
            for (Group::MemberSlot const& slot : bot->GetGroup()->GetMemberSlots())
            {
                if (slot.guid == bot->GetObjectGuid())
                    continue;
                Player* member = sObjectMgr.GetPlayer(slot.guid);
                if (!member || !member->IsInWorld() || member->getClass() != CLASS_HUNTER ||
                    member->GetMap() != bot->GetMap() ||
                    !member->IsWithinDistInMap(bot, sPlayerbotAIConfig.sightDistance))
                    continue;
                PlayerbotAI* mAi = member->GetPlayerbotAI();
                if (mAi && !mAi->HasRealPlayerMaster() &&
                    ChooseRpgTargetAction::NeedsAffordableAmmoRestock(mAi, 100u))
                {
                    checkAmmo = true;
                    ammoBot = member;
                    break;
                }
            }
        }

        if (checkAmmo && ammoBot)
        {
            uint8 const ammoLvl = ammoBot->GetLevel();
            Item const* ranged = ammoBot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
            uint32 const sub = (ranged && ranged->GetProto()) ? ranged->GetProto()->SubClass : 0u;
            if (sub == ITEM_SUBCLASS_WEAPON_GUN)
            {
                if (ammoLvl >= 40)      probeItemIds = { 11284u, 3033u };
                else if (ammoLvl >= 25) probeItemIds = { 3033u, 2519u };
                else if (ammoLvl >= 10) probeItemIds = { 2519u, 2516u };
                else                    probeItemIds = { 2516u };
            }
            else if (sub == ITEM_SUBCLASS_WEAPON_THROWN)
            {
                static constexpr uint32 kThrownIds[] = { 15327u, 15326u, 3137u, 3135u, 3108u, 3107u, 2946u, 2947u };
                for (uint32 id : kThrownIds)
                {
                    ItemPrototype const* p = sObjectMgr.GetItemPrototype(id);
                    if (p && p->RequiredLevel <= ammoLvl)
                    {
                        probeItemIds.push_back(id);
                        if (probeItemIds.size() >= 2u)
                            break;
                    }
                }
            }
            else
            {
                if (ammoLvl >= 40)      probeItemIds = { 11285u, 3030u };
                else if (ammoLvl >= 25) probeItemIds = { 3030u, 2515u };
                else if (ammoLvl >= 10) probeItemIds = { 2515u, 2512u };
                else                    probeItemIds = { 2512u };
            }
        }
        else if (ChooseRpgTargetAction::NeedsAffordablePoisonRestock(ai))
        {
            probeItemIds = { 5140u, 8923u, 8924u, 5173u };
        }
        else if (ChooseRpgTargetAction::NeedsAffordableSustenanceRestock(ai))
        {
            bool const usesMana = (bot->GetPowerType() == POWER_MANA);
            if (usesMana)
            {
                static constexpr uint32 kWaterIds[] = { 8766u, 1645u, 1708u, 1205u, 1179u, 159u };
                for (uint32 id : kWaterIds)
                {
                    ItemPrototype const* p = sObjectMgr.GetItemPrototype(id);
                    if (p && p->RequiredLevel <= level)
                    {
                        probeItemIds.push_back(id);
                        if (probeItemIds.size() >= 2u)
                            break;
                    }
                }
            }
            static constexpr uint32 kFoodIds[] = { 8952u, 4599u, 3771u, 3770u, 2287u, 117u };
            for (uint32 id : kFoodIds)
            {
                ItemPrototype const* p = sObjectMgr.GetItemPrototype(id);
                if (p && p->RequiredLevel <= level)
                {
                    probeItemIds.push_back(id);
                    if (probeItemIds.size() >= (usesMana ? 4u : 2u))
                        break;
                }
            }
        }

        if (probeItemIds.empty())
            return;

        std::unordered_set<int32> seen;
        for (uint32 itemId : probeItemIds)
        {
            std::list<int32> vendorEntries = GAI_VALUE2(std::list<int32>, "item vendor list", itemId);
            for (int32 entry : vendorEntries)
            {
                if (seen.insert(entry).second)
                    outEntries.push_back(entry);
            }
        }
    }
}

static bool IsSoloPureNodeGatherer(PlayerbotAI* ai, Player* bot)
{
    if (!ai || !bot || bot->GetGroup())
        return false;
    return ItemUsageValue::IsPureMiner(ai) ||
        (ai->HasSkill(SKILL_HERBALISM) && !ai->HasSkill(SKILL_ALCHEMY));
}

static bool IsEligibleSmallFishingGroupLeader(PlayerbotAI* ai, Player* bot)
{
    if (!ai || !bot || !bot->IsInWorld() || !bot->GetMap() || bot->GetMap()->IsDungeon() || bot->InBattleGround())
        return false;

    if (ai->HasRealPlayerMaster() || !ai->IsGroupLeader())
        return false;

    Group* group = bot->GetGroup();
    if (!group || group->IsRaidGroup() || group->GetMembersCount() > 3)
        return false;

    if (bot->GetSkillMax(SKILL_FISHING) <= 150)
        return false;

    if (sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot) ||
        sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || member->isRealPlayer() || !ai->IsSafe(member) || !member->GetPlayerbotAI() || member->GetPlayerbotAI()->HasRealPlayerMaster())
            return false;
    }

    return true;
}

inline std::string GetTravelPurposeName(std::string purpose)
{
    if (Qualified::isValidNumberString(purpose) && TravelDestinationPurposeName.find(TravelDestinationPurpose(stoi(purpose))) != TravelDestinationPurposeName.end())
        return TravelDestinationPurposeName.at(TravelDestinationPurpose(stoi(purpose)));

    if (purpose.empty())
        return "quest";

    return purpose;
}

bool ChooseTravelTargetAction::GetWorldPvpTarget(Player* bot, uint32& areaId, std::string& areaName)
{
    // Symmetric town pairs by bot level, gated by the higher area_level of each pair (AreaTable ids).
    // Each faction raids the other faction's town.
    struct WorldPvpPair { uint32 minLevel; uint32 maxLevel; uint32 hordeTargetArea; uint32 allianceTargetArea; };
    static const WorldPvpPair pairs[] =
    {
        { 28, 60, 271, 272 }, // Hillsbrad Foothills: Southshore (lvl 55 guards) / Tarren Mill (lvl 55 guards)
        { 28, 34, 415, 431 }, // Ashenvale: Astranaar (lvl 55 guards) / Splintertree Post (lvl 40 guards)
        { 30, 39, 320, 321 }, // Arathi Highlands: Refuge Pointe (30) / Hammerfall (30)
        { 35, 39,  99, 117 }, // Stranglethorn Vale: Rebel Camp (30) / Grom'gol Base Camp (35)
        { 40, 60,  42, 380 }, // Iconic raids: Darkshire (25) / The Crossroads (15)
    };

    const uint32 level = bot->GetLevel();
    const bool isHorde = bot->GetTeam() == HORDE;

    std::vector<WorldPvpPair const*> eligible;
    for (auto const& pair : pairs)
    {
        if (level < pair.minLevel || level > pair.maxLevel)
            continue;

        eligible.push_back(&pair);
    }

    if (eligible.empty())
        return false;

    // Monotonic 200-minute slot across all bots so eligible pairs split evenly and survive restarts.
    const uint32 rotationSlot = static_cast<uint32>(time(nullptr) / (200 * 60));
    WorldPvpPair const* chosen = eligible[rotationSlot % eligible.size()];

    AreaTableEntry const* area = GetAreaEntryByAreaID(isHorde ? chosen->hordeTargetArea : chosen->allianceTargetArea);
    if (!area)
        return false;

    areaId = area->ID;
    areaName = area->area_name[0];
    return true;
}

bool ChooseTravelTargetAction::Execute(Event& event)
{
    TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");

    if(travelTarget->GetStatus() != TravelStatus::TRAVEL_STATUS_PREPARE)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : (GetMaster() ? GetMaster() : bot);
    FutureDestinations* futureDestinations = AI_VALUE(FutureDestinations*, "future travel destinations");
    std::string futureTravelPurpose = AI_VALUE2(std::string, "manual string", "future travel purpose");
    std::string futureTravelPurposeName = GetTravelPurposeName(futureTravelPurpose);
    uint32 targetRelevance = AI_VALUE2(int, "manual int", "future travel relevance");

    if (!futureDestinations->valid())
    {
        travelTarget->SetStatus(TravelStatus::TRAVEL_STATUS_NONE);
        context->ClearValues("no active travel destinations");        
        return false;
    }

    if (futureDestinations->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return false;

    PartitionedTravelList destinationList;
    try
    {
        destinationList = futureDestinations->get();
    }
    catch (const std::exception& error)
    {
        sLog.outError("Playerbot travel search failed: %s", error.what());
        travelTarget->SetStatus(TravelStatus::TRAVEL_STATUS_NONE);
        context->ClearValues("no active travel destinations");
        return false;
    }
    catch (...)
    {
        sLog.outError("Playerbot travel search failed: unknown exception");
        travelTarget->SetStatus(TravelStatus::TRAVEL_STATUS_NONE);
        context->ClearValues("no active travel destinations");
        return false;
    }

    travelTarget->SetStatus(TravelStatus::TRAVEL_STATUS_NONE);

    ai->TellDebug(ai->GetMaster(), "Got " + std::to_string(destinationList.size()) + " new destination ranges for " + futureTravelPurposeName, "debug travel");

    TravelTarget newTarget = TravelTarget(ai);

    if (futureTravelPurpose == "pvp" || futureTravelPurpose == "pvp defense")
        newTarget.SetForced(true);

    if (AI_VALUE2(std::string, "manual string", "future travel condition") == "should travel named::pvp defense")
    {
        newTarget.SetRelevance(std::max<uint32>(targetRelevance, 199u));
    }
    else if (AI_VALUE2(std::string, "manual string", "future travel condition") == "should travel named::guild meeting")
    {
        newTarget.SetForced(true);
        newTarget.SetRelevance(std::max<uint32>(targetRelevance, 199u));
    }
    else if (AI_VALUE2(std::string, "manual string", "future travel condition") == "should travel named::guild order")
    {
        newTarget.SetForced(true);
        newTarget.SetRelevance(std::max<uint32>(targetRelevance, 198u));
    }
    else if (AI_VALUE2(std::string, "manual string", "future travel condition") == "should travel named::dungeon lfm")
    {
        newTarget.SetForced(true);
        newTarget.SetRelevance(std::max<uint32>(targetRelevance, 198u));
    }
    else if (AI_VALUE2(std::string, "manual string", "future travel condition") == "should travel named::raid lfm")
    {
        newTarget.SetForced(true);
        newTarget.SetRelevance(std::max<uint32>(targetRelevance, 198u));
    }
    else
    {
        newTarget.SetRelevance(targetRelevance);
    }

    if (!SetBestTarget(requester, &newTarget, destinationList))
    {
        if (sPlayerbotAIConfig.livingEconomyOverhaul && futureTravelPurpose == "skill book vendor")
            SET_AI_VALUE2(time_t, "manual time", "last skill book vendor trip", time(nullptr) - 1500);
        if (AI_VALUE2(std::string, "manual string", "future travel detail") == "organic restock")
        {
            SET_AI_VALUE2(time_t, "manual time", "last organic restock trip", time(nullptr));
            SET_AI_VALUE2(std::string, "manual string", "future travel detail", std::string());
        }
        SET_AI_VALUE2(bool, "no active travel destinations", futureTravelPurpose, true);
        ai->TellDebug(ai->GetMaster(), "No target set", "debug travel");
        return false;
    }

    if (AI_VALUE2(std::string, "manual string", "future travel detail") == "organic restock")
    {
        SET_AI_VALUE2(time_t, "manual time", "last organic restock trip", time(nullptr));
        SET_AI_VALUE2(std::string, "manual string", "future travel detail", std::string());
    }

    if (futureTravelPurpose == "craft station")
        SET_AI_VALUE2(time_t, "manual time", "last craft station visit", time(nullptr));
    else if (futureTravelPurpose == "trainer trade" && !WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL))
        SET_AI_VALUE2(time_t, "manual time", "last openworld trade recipe trip", time(nullptr));
    else if (futureTravelPurpose == "reagent vendor" && !WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL))
        SET_AI_VALUE2(time_t, "manual time", "last dynamic reagent vendor trip", time(nullptr));
    else if (futureTravelPurpose == "skill book vendor")
        SET_AI_VALUE2(time_t, "manual time", "last skill book vendor trip", sPlayerbotAIConfig.livingEconomyOverhaul ? (time(nullptr) - 1500) : time(nullptr));
    else if (futureTravelPurpose == "bg mark turnin" && !WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL))
        SET_AI_VALUE2(time_t, "manual time", "last bg mark turnin trip", time(nullptr));

    setNewTarget(requester, &newTarget, travelTarget);
    
    return true;
}

bool ChooseTravelTargetAction::isUseful()
{
    if (!ai->AllowActivity(TRAVEL_ACTIVITY))
        return false;

    if (!AI_VALUE(bool, "can move around"))
        return false;

    if (AI_VALUE(bool, "travel target active"))
        return false;

    return true;
}

void ChooseTravelTargetAction::setNewTarget(Player* requester, TravelTarget* newTarget, TravelTarget* oldTarget)
{
    if (CanFreeMoveValue::CanFreeMoveTo(ai, newTarget->GetPosStr()))
        ReportTravelTarget(bot, requester, newTarget, oldTarget);

    //If we are heading to a creature/npc clear it from the ignore list. 
    if (oldTarget && oldTarget == newTarget && newTarget->GetEntry())
    {
        std::set<ObjectGuid>& ignoreList = context->GetValue<std::set<ObjectGuid>&>("ignore rpg target")->Get();

        for (auto it = ignoreList.begin(); it != ignoreList.end(); )
        {
            const int32 ignoredEntry = it->IsGameObject() ? -static_cast<int32>(it->GetEntry()) : static_cast<int32>(it->GetEntry());
            if (ignoredEntry == newTarget->GetEntry())
                it = ignoreList.erase(it);
            else
                ++it;
        }

        context->GetValue<std::set<ObjectGuid>&>("ignore rpg target")->Set(ignoreList);
    }

    // Record completed/replaced capital Repair/Vendor/AH stops for solo bots and group leaders so
    // NeedTravelPurposeValue does not immediately ping-pong across multi-NPC capital rings (e.g. SW/UC Auctioneers).
    if (sPlayerbotAIConfig.safeTravelAndGraduation &&
        !ai->HasRealPlayerMaster() &&
        (!bot->GetGroup() || ai->IsGroupLeader()) &&
        oldTarget && oldTarget != newTarget &&
        oldTarget->GetDestination() &&
        oldTarget->GetPosition() &&
        oldTarget->GetPosition()->HasAreaFlag(AREA_FLAG_CAPITAL))
    {
        switch (oldTarget->GetDestination()->GetPurpose())
        {
            case TravelDestinationPurpose::AH:
                SET_AI_VALUE2(time_t, "manual time", "last group capital ah", time(nullptr));
                break;
            case TravelDestinationPurpose::Vendor:
                SET_AI_VALUE2(time_t, "manual time", "last group capital vendor", time(nullptr));
                break;
            case TravelDestinationPurpose::Repair:
                SET_AI_VALUE2(time_t, "manual time", "last group capital repair", time(nullptr));
                break;
            default:
                break;
        }
    }

    // Record completed/replaced capital trainer and Bank visits only when replacing an existing target
    // (never when starting a new trip) so bots do not ping-pong inside capital hubs.
    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        oldTarget && oldTarget != newTarget &&
        oldTarget->GetPosition() &&
        oldTarget->GetPosition()->HasAreaFlag(AREA_FLAG_CAPITAL))
    {
        if (!ai->HasRealPlayerMaster() &&
            (!bot->GetGroup() || ai->IsGroupLeader()) &&
            oldTarget->GetDestination() &&
            oldTarget->GetDestination()->GetPurpose() == TravelDestinationPurpose::Bank)
        {
            SET_AI_VALUE2(time_t, "manual time", "last group capital bank", time(nullptr));
        }

        for (std::string const& cond : oldTarget->GetConditions())
        {
            if (cond == "should travel named::trainer class")
                SET_AI_VALUE2(time_t, "manual time", "last capital class trainer", time(nullptr));
            else if (cond == "should travel named::trainer trade")
                SET_AI_VALUE2(time_t, "manual time", "last capital trade trainer", time(nullptr));
        }
    }

    std::string const futureCond = AI_VALUE2(std::string, "manual string", "future travel condition");
    TravelDestination* newDest = newTarget->GetDestination();
    bool const isNullDest = !newDest || typeid(*newDest) == typeid(NullTravelDestination);

    if (!ai->HasRealPlayerMaster())
    {
        if (isNullDest)
        {
            GoalLease const& curLease = ai->GetGoalLease();
            if (!curLease.IsEmpty() && TravelMgr::IsTravelOwnedGoalKind(curLease.kind) &&
                !ai->GetTownErrandPlan().IsActive())
            {
                ai->ReleaseGoalLeaseByKind(curLease.kind);
            }
        }
        else if (!newTarget->IsGroupCopy())
        {
            GoalKind newKind = GoalKind::IdleWander;
            GoalTier newTier = GoalTier::IdleOrWander;
            if (!futureCond.empty())
                TravelMgr::ClassifyTravelConditionGoal(futureCond, newKind, newTier);
            if (newKind == GoalKind::None || newKind == GoalKind::IdleWander)
                TravelMgr::ClassifyTravelTargetGoal(ai, newTarget, newKind, newTier);

            // Replacing one travel-owned target with another (e.g. Grind -> Quest, or expired Repair -> Quest)
            // releases the previous travel-owned lease so the new target can acquire cleanly.
            GoalLease const& curLease = ai->GetGoalLease();
            if (!curLease.IsEmpty() && TravelMgr::IsTravelOwnedGoalKind(curLease.kind) &&
                curLease.kind != newKind && newTier <= curLease.tier)
            {
                ai->ReleaseGoalLeaseByKind(curLease.kind);
            }

            bool const keepExistingExternalLease = !TravelMgr::IsTravelOwnedGoalKind(newKind) && ai->HasGoalLease(newKind);
            if (!keepExistingExternalLease)
            {
                uint32 const destMapId = newTarget->GetPosition() ? newTarget->GetPosition()->getMapId() : bot->GetMapId();
                uint32 const leaseDurationSec = (newKind == GoalKind::WorldPvpDefense)
                    ? sPlayerbotAIConfig.worldPvpDefenseDuration
                    : (newKind == GoalKind::UrgentRepair ? 1800u : 3600u);

                if (ai->TryAcquireGoalLease(newKind, newTier, leaseDurationSec, destMapId, newTarget->GetEntry(), 0) == 0)
                {
                    // A higher-tier goal (e.g. WorldPvpDefense, DungeonLfm, WorldBuffTravel, BG) preempted
                    // while this async travel lookup was in flight; abort cleanly without overwriting travel target.
                    RESET_AI_VALUE(bool, "travel target active");
                    SET_AI_VALUE2(std::string, "manual string", "future travel detail", std::string());
                    return;
                }
            }

            if (newKind != GoalKind::TownErrandPlan && newKind != GoalKind::UrgentRepair && !ai->GetTownErrandPlan().IsEmpty())
                ai->GetTownErrandPlan().Clear();
        }
    }

    //Actually apply the new target to the travel target used by the bot.
    oldTarget->CopyTarget(newTarget);

    if (oldTarget->IsForced()) //Make sure travel goes into cooldown after getting to the destination.
        oldTarget->SetExpireIn(HOUR * IN_MILLISECONDS);

    if (!futureCond.empty())
        AI_VALUE(TravelTarget*, "travel target")->SetConditions({ futureCond });

    if (QuestObjectiveTravelDestination* dest = dynamic_cast<QuestObjectiveTravelDestination*>(oldTarget->GetDestination()))
    {
        std::string condition = "group or::{following party,need quest objective::{" + std::to_string(dest->GetQuestId()) + "," + std::to_string((uint8)dest->GetObjective()) + "}}";
        oldTarget->AddCondition(condition);
    }
    else if (QuestRelationTravelDestination* dest = dynamic_cast<QuestRelationTravelDestination*>(oldTarget->GetDestination()))
    {
        std::string condition, qualifier = std::to_string(dest->GetEntry());
        if (dest->GetPurpose() == TravelDestinationPurpose::QuestGiver)

            condition = "group or::{following party,or::{can accept quest npc::" + qualifier + ",can accept quest low level npc::" + qualifier + "}}";
        else
            condition = "group or::{following party,can turn in quest npc::" + qualifier + "}";

        oldTarget->AddCondition(condition);
    }

    oldTarget->SetStatus(TravelStatus::TRAVEL_STATUS_READY);

    //Clear rpg and attack/grind target. We want to travel, not hang around some more.
    RESET_AI_VALUE(GuidPosition,"rpg target");
    RESET_AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target");
    RESET_AI_VALUE(ObjectGuid,"attack target");
    RESET_AI_VALUE(bool, "travel target active");
    context->ClearValues("no active travel destinations");
    SET_AI_VALUE2(std::string, "manual string", "future travel detail", std::string());
};

//Tell the master what travel target we are moving towards.
//This should at some point be rewritten to be denser or perhaps logic moved to ->getTitle()
void ChooseTravelTargetAction::ReportTravelTarget(Player* bot, Player* requester, TravelTarget* newTarget, TravelTarget* oldTarget)
{
#ifdef GenerateBotTests
    TravelProbe::ReportFlip(bot, newTarget, oldTarget);
#endif

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    AiObjectContext* context = ai->GetAiObjectContext();

    TravelDestination* destination = newTarget->GetDestination();

    TravelDestination* oldDestination = nullptr;

    if (oldTarget)
        oldDestination = oldTarget->GetDestination();

    std::ostringstream out;

    if (newTarget->IsForced())
        out << "(Forced) ";
        
    std::string futureTravelPurpose = AI_VALUE2(std::string, "manual string", "future travel purpose");
    std::string futureTravelPurposeName = GetTravelPurposeName(futureTravelPurpose);

    std::string futureTravelCondition = AI_VALUE2(std::string, "manual string", "future travel condition");
    bool isGuildMeeting = futureTravelCondition == "should travel named::guild meeting";

    std::string futureTravelDetail = AI_VALUE2(std::string, "manual string", "future travel detail");

    std::string shortName = destination->GetShortName();    

    if (typeid(*destination) == typeid(NullTravelDestination))
    {
        out.clear();
        if (!oldDestination || typeid(*oldDestination) != typeid(NullTravelDestination))
            out << "Nowhere to travel. Idling a bit.";
    }
    else
    {
        if (newTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK)
        {
            out << "Currently";

            if (newTarget->GetPosition() && !newTarget->GetPosition()->getAreaName().empty())
            {
                if (destination->DistanceTo(bot) < 100.0f)
                    out << " in ";
                else
                    out << " near ";

                out << newTarget->GetPosition()->getAreaName();
            }
            else
                out << " traveling";
        }
        else
        {
            if (bot->GetGroup() && !ai->IsGroupLeader() && (ai->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("stay", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("guard", BotState::BOT_STATE_NON_COMBAT)))
                out << "I want to travel";
            else if (newTarget->IsGroupCopy() && newTarget->GetGroupmember().GetPlayer())
                out << "Taking " << newTarget->GetGroupmember().GetPlayer()->GetName();
            else if (oldDestination && oldDestination == destination)
                out << "Continuing";
            else
                out << "Traveling";

            if (newTarget->GetPosition())
            {
                out << " " << round(newTarget->Distance(bot)) << "y";
                if (!newTarget->GetPosition()->getAreaName().empty())
                    out << " to " << newTarget->GetPosition()->getAreaName();
            }
        }

        if (shortName.find("quest") == 0)
        {
            QuestTravelDestination* QuestDestination = (QuestTravelDestination*)destination;
            out << " for " << QuestDestination->QuestTravelDestination::GetTitle();
            out << " to " << QuestDestination->GetTitle();
        }
        else if (shortName == "rpg")
        {
            out << " to " << destination->GetTitle();

            if (futureTravelPurpose == "city")
                out << " to hang around in the city";
            else if (futureTravelPurpose == "tabard")
                out << " to buy a tabard";
            else if (futureTravelPurpose == "petition")
                out << " to hand in a petition";
            else if (futureTravelPurpose == "craft station")
                out << " to craft at a station";
            else
                out << " to roleplay";
        }
        else if (futureTravelPurpose == "pvp vendor" && destination->GetEntry())
        {
            out << " to buy PvP gear from " << ChatHelper::formatWorldEntry(destination->GetEntry());
        }
        else
        {
            out << " to " << destination->GetTitle();
        }
    }

    if (newTarget->GetRetryCount(false))
        out << " (retry " << newTarget->GetRetryCount(false) << "/5)";
    if (out.str().empty())
        return;

    if (!isGuildMeeting)
        ai->TellPlayerNoFacing(requester, out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_TALK, false);

    if (!futureTravelDetail.empty())
        ai->TellDebug(requester, "Farming item: " + futureTravelDetail + " from " + destination->GetTitle(), "debug travel");

    std::string message = out.str().c_str();

    if (sPlayerbotAIConfig.hasLog("travel_map.csv"))
    {
        WorldPosition botPos(bot);
        WorldPosition destPos = *newTarget->GetPosition();

        std::ostringstream out;
        out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
        out << bot->GetName() << ",";
        out << std::fixed << std::setprecision(2);

        out << std::to_string(bot->getRace()) << ",";
        out << std::to_string(bot->getClass()) << ",";
        float subLevel = ai->GetLevelFloat();

        out << subLevel << ",";

        if (!destPos)
            destPos = botPos;

        botPos.printWKT({ botPos,destPos }, out, 1);

        if (typeid(*destination) == typeid(NullTravelDestination))
            out << "0,";
        else
            out << round(newTarget->GetDestination()->DistanceTo(botPos)) << ",";

        out << "new," << "\"" << destination->GetTitle() << "\",\"" << message << "\"";

        out << "," << futureTravelPurposeName;

        sPlayerbotAIConfig.logRaw("travel_map.csv", out.str());
    }
}

inline std::string PrintPartion(uint32 sqPartition)
{
    uint32 prevPartition = 0;
    for (auto& partition : travelPartitions)
    {
        if (sqrt(sqPartition) == partition)
            return std::to_string(prevPartition) + "-" + std::to_string(partition);

        prevPartition = partition;
    }

    return "> " + std::to_string(prevPartition);
}

//Sets the target to the best destination.
bool ChooseTravelTargetAction::SetBestTarget(Player* requester, TravelTarget* target, PartitionedTravelList& partitionedList, bool onlyActive)
{
    TravelPoint picked = PickBestTarget(bot, requester, ai, target->IsForced(), PlayerTravelInfo(bot), partitionedList);

    if (!std::get<0>(picked))
        return false;

    target->SetTarget(std::get<0>(picked), std::get<1>(picked));

    ai->TellDebug(requester, "Point at " + std::to_string(uint32(target->Distance(bot))) + "y selected.", "debug travel");

    return true;
}

TravelPoint ChooseTravelTargetAction::PickBestTarget(Player* bot, Player* requester, PlayerbotAI* botAi, bool forced, const PlayerTravelInfo& info, PartitionedTravelList& partitionedList)
{
    bool distanceCheck = true;
    std::unordered_map<TravelDestination*, bool> isActive;

    bool const urgentNearestRepair = sPlayerbotAIConfig.livingEconomyOverhaul &&
        !forced &&
        !info.GetBoolValue("can fight equal");
    bool const urgentNearestAmmo = !forced && bot && bot->getClass() == CLASS_HUNTER &&
        ChooseRpgTargetAction::NeedsAffordableAmmoRestock(botAi, 150u);

    std::shared_ptr<const MarketSnapshot> marketSnap;
    MarketFaction const botMarketFaction = bot ? GetMarketFactionForBot(bot) : MarketFaction::Neutral;

    for (auto& [partition, travelPointList] : partitionedList)
    {
        botAi->TellDebug(requester, "Found " + std::to_string(travelPointList.size()) + " points at range " + PrintPartion(partition), "debug travel");

        bool sortedUrgent = false;
        if ((urgentNearestRepair || urgentNearestAmmo) && travelPointList.size() > 1)
        {
            bool hasUrgentPoint = false;
            for (auto const& pt : travelPointList)
            {
                if (!std::get<0>(pt))
                    continue;
                TravelDestinationPurpose const ptPurpose = std::get<0>(pt)->GetPurpose();
                if ((urgentNearestRepair && ptPurpose == TravelDestinationPurpose::Repair) ||
                    (urgentNearestAmmo && ptPurpose == TravelDestinationPurpose::Vendor))
                {
                    hasUrgentPoint = true;
                    break;
                }
            }
            if (hasUrgentPoint)
            {
                std::sort(travelPointList.begin(), travelPointList.end(), [](const TravelPoint& a, const TravelPoint& b)
                    {
                        return std::get<2>(a) < std::get<2>(b);
                    });
                sortedUrgent = true;
            }
        }
        if (!sortedUrgent && sPlayerbotAIConfig.livingEconomyOverhaul && !forced && bot && travelPointList.size() > 1)
        {
            // Demand-guided gathering: softly weight herb/vein/skin destinations within the partition by
            // FactionMarketLedger scarcityScore (bounded 1.0x..1.5x) via weighted random permutation.
            bool hasGatherPoint = false;
            for (auto const& pt : travelPointList)
            {
                if (std::get<0>(pt) && IsDemandGuidedGatherPurpose(std::get<0>(pt)->GetPurpose()))
                {
                    hasGatherPoint = true;
                    break;
                }
            }

            if (hasGatherPoint)
            {
                if (!marketSnap)
                    marketSnap = sFactionMarketLedger.GetSnapshot();

                if (marketSnap)
                {
                    FactionMarketData const& factionData = marketSnap->GetFaction(botMarketFaction);
                    std::vector<std::pair<float, TravelPoint>> weightedPoints;
                    weightedPoints.reserve(travelPointList.size());

                    for (auto const& pt : travelPointList)
                    {
                        float demandWeight = 1.0f;
                        TravelDestination* dest = std::get<0>(pt);
                        if (dest && IsDemandGuidedGatherPurpose(dest->GetPurpose()))
                        {
                            std::vector<uint32> const lootItems = GetGatherDestinationLootItems(dest->GetEntry(), dest->GetPurpose());
                            float maxScarcity = 1.0f;
                            bool matchedAny = false;
                            for (uint32 itemId : lootItems)
                            {
                                auto it = factionData.items.find(itemId);
                                if (it != factionData.items.end())
                                {
                                    float const sc = std::clamp(it->second.scarcityScore, 0.0f, 3.0f);
                                    if (!matchedAny || sc > maxScarcity)
                                    {
                                        maxScarcity = sc;
                                        matchedAny = true;
                                    }
                                }
                            }
                            if (matchedAny)
                                demandWeight = 1.0f + maxScarcity * (0.5f / 3.0f);
                        }

                        // Efraimidis-Spirakis weighted random key: P(first) strictly proportional to demandWeight (1.0..1.5).
                        float const u = std::max(0.001f, frand(0.001f, 1.0f));
                        float const randKey = std::pow(u, 1.0f / demandWeight);
                        weightedPoints.emplace_back(randKey, pt);
                    }

                    std::sort(weightedPoints.begin(), weightedPoints.end(),
                        [](std::pair<float, TravelPoint> const& a, std::pair<float, TravelPoint> const& b)
                        {
                            return a.first > b.first;
                        });

                    for (size_t i = 0; i < weightedPoints.size(); ++i)
                        travelPointList[i] = weightedPoints[i].second;
                }
            }
        }

        for (auto& [destination, position, distance] : travelPointList)
        {
            if (!forced && isActive.find(destination) != isActive.end() && !isActive[destination])
                continue;

            if (distanceCheck) //Check if we have moved significantly after getting the destinations.
            {
                WorldPosition center(requester ? requester : bot);
                if (position->distance(center) > distance * 2 && position->distance(center) > 100)
                {
                    botAi->TellDebug(requester, "We had some destinations but we moved too far since. Trying to get a new list.", "debug travel");
                    return {};
                }

                distanceCheck = false;
            }

            if (forced || (isActive[destination] = destination->IsActive(bot, info)))
            {
                constexpr uint32 kNoSkipServicePurposes =
                    static_cast<uint32>(TravelDestinationPurpose::Repair) |
                    static_cast<uint32>(TravelDestinationPurpose::Vendor) |
                    static_cast<uint32>(TravelDestinationPurpose::AH) |
                    static_cast<uint32>(TravelDestinationPurpose::Mail) |
                    static_cast<uint32>(TravelDestinationPurpose::Bank) |
                    static_cast<uint32>(TravelDestinationPurpose::Trainer);
                bool const isServiceErrand = destination &&
                    ((static_cast<uint32>(destination->GetPurpose()) & kNoSkipServicePurposes) != 0);
                bool const inSameDungeon = bot && bot->GetMap() && bot->GetMap()->IsDungeon() &&
                    position && position->getMapId() == bot->GetMapId();
                if (!inSameDungeon && !isServiceErrand && partition != std::prev(partitionedList.end())->first && !urand(0, 10)) //10% chance to skip to a longer partition.
                {
                    botAi->TellDebug(requester, "Skipping range " + PrintPartion(partition), "debug travel");
                    break;
                }


                if (auto* bossDest = dynamic_cast<BossTravelDestination*>(destination))
                {
                    if (bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMap()->IsDungeon())
                    {
                        WorldPosition* resolvedPos = bossDest->ResolveInstancePoint(bot, position);
                        if (!resolvedPos)
                            continue;

                        if (resolvedPos != position)
                        {
                            position = resolvedPos;
                            distance = position->distance(WorldPosition(requester ? requester : bot));
                        }
                    }
                }

                return { destination, position, distance };
            }
            else
            {
                botAi->TellDebug(requester, "Not active: " + destination->GetTitle() + " " + std::to_string((uint32)round(destination->DistanceTo(bot))) + "y", "debug travel");
            }

        }
    }

    return {};
}

std::vector<std::string> split(const std::string& s, char delim);
char* strstri(const char* haystack, const char* needle);

//Find a destination based on (part of) it's name. Includes zones, ncps and mobs. Picks the closest one that matches.
DestinationList ChooseTravelTargetAction::FindDestination(PlayerTravelInfo info, std::string name, bool zones, bool npcs, bool quests, bool mobs, bool bosses, bool gather)
{
    DestinationList dests;

    //Quests
    if (quests)
    {
        for (auto& d : sTravelMgr.GetDestinations(info, (uint32)TravelDestinationPurpose::QuestGiver, {}, false, 1000000.0f))
        {
            if (strstri(d->GetTitle().c_str(), name.c_str()))
                dests.push_back(d);
        }
    }

    //Zones
    if (zones)
    {
        for (auto& d : sTravelMgr.GetDestinations(info, (uint32)TravelDestinationPurpose::Explore, {}, false, 1000000.0f))
        {
            if (strstri(d->GetTitle().c_str(), name.c_str()))
                dests.push_back(d);
        }
    }

    //Npcs
    if (npcs)
    {
        for (auto& d : sTravelMgr.GetDestinations(info, (uint32)TravelDestinationPurpose::GenericRpg, {}, false, 1000000.0f))
        {
            if (strstri(d->GetTitle().c_str(), name.c_str()))
                dests.push_back(d);
        }
    }

    //Mobs
    if (mobs)
    {
        for (auto& d : sTravelMgr.GetDestinations(info, (uint32)TravelDestinationPurpose::Grind, {}, false, 1000000.0f))
        {
            if (strstri(d->GetTitle().c_str(), name.c_str()))
                dests.push_back(d);
        }
    }

    //Bosses
    if (bosses)
    {
        for (auto& d : sTravelMgr.GetDestinations(info, (uint32)TravelDestinationPurpose::Boss, {}, false, 1000000.0f))
        {
            if (strstri(d->GetTitle().c_str(), name.c_str()))
                dests.push_back(d);
        }
    }

    //Gather
    if (gather)
    {
        for (auto& d : sTravelMgr.GetDestinations(info, (uint32)TravelDestinationPurpose::GatherSkinning, {}, false, 1000000.0f))
        {
            if (strstri(d->GetTitle().c_str(), name.c_str()))
                dests.push_back(d);
        }

        for (auto& d : sTravelMgr.GetDestinations(info, (uint32)TravelDestinationPurpose::GatherMining, {}, false, 1000000.0f))
        {
            if (strstri(d->GetTitle().c_str(), name.c_str()))
                dests.push_back(d);
        }

        for (auto& d : sTravelMgr.GetDestinations(info, (uint32)TravelDestinationPurpose::GatherHerbalism, {}, false, 1000000.0f))
        {
            if (strstri(d->GetTitle().c_str(), name.c_str()))
                dests.push_back(d);
        }
    }

    if (dests.empty())
        return {};

    return dests;
};

bool ChooseGroupTravelTargetAction::Execute(Event& event)
{
    std::vector<ObjectGuid> groupPlayers;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        if (ref->getSource() != bot)
        {
            groupPlayers.push_back(ref->getSource()->GetObjectGuid());
        }
    }

    std::shuffle(groupPlayers.begin(), groupPlayers.end(), *GetRandomGenerator());

    PlayerTravelInfo info(bot);

    std::vector<TravelTarget*> groupTargets;

    PartitionedTravelList travelList;

    std::unordered_map<TravelDestination*, std::vector<std::string>> conditions;
    std::unordered_map<TravelDestination*, Player*> playerDesitnations;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();

    //Find targets of the group.
    for (auto& member : groupPlayers)
    {
        Player* player = sObjectMgr.GetPlayer(member);

        if (!player)
            continue;

        if (!ai->IsSafe(player))
            continue;

        if (!player->GetPlayerbotAI())
            continue;

        if (!player->GetPlayerbotAI()->GetAiObjectContext())
            continue;

        if (sPlayerbotAIConfig.safeTravelAndGraduation &&
            sServerFacade.GetDistance2d(bot, player) > sPlayerbotAIConfig.reactDistance * 2.0f)
            continue;

        TravelTarget* groupTarget = PAI_VALUE(TravelTarget*, "travel target");

        if (!groupTarget || !groupTarget->GetDestination())
            continue;

        if (groupTarget->IsGroupCopy())
            continue;

        if (!groupTarget->IsActive())
            continue;

        if (groupTarget->IsForced())
            continue;

        if (sPlayerbotAIConfig.safeTravelAndGraduation)
        {
            TravelDestination* dest = groupTarget->GetDestination();
            WorldPosition* pos = groupTarget->GetPosition();
            if (pos && pos->HasAreaFlag(AREA_FLAG_CAPITAL))
            {
                bool skipPersonalCapitalErrand = false;
                if (dest)
                {
                    switch (dest->GetPurpose())
                    {
                    case TravelDestinationPurpose::AH:
                    case TravelDestinationPurpose::Vendor:
                    case TravelDestinationPurpose::Repair:
                    case TravelDestinationPurpose::Mail:
                    case TravelDestinationPurpose::Bank:
                    case TravelDestinationPurpose::Trainer:
                    case TravelDestinationPurpose::GenericRpg:
                    case TravelDestinationPurpose::None:
                        skipPersonalCapitalErrand = true;
                        break;
                    default:
                        break;
                    }
                }

                if (!skipPersonalCapitalErrand)
                {
                    for (std::string const& cond : groupTarget->GetConditions())
                    {
                        if (cond == "should travel named::city" ||
                            cond.rfind("should travel named::trainer", 0) == 0 ||
                            cond == "should travel named::craft station" ||
                            cond == "should travel named::reagent vendor" ||
                            cond == "should travel named::skill book vendor" ||
                            cond == "should travel named::bg mark turnin" ||
                            cond == "should travel named::mount")
                        {
                            skipPersonalCapitalErrand = true;
                            break;
                        }
                    }
                }

                if (skipPersonalCapitalErrand)
                    continue;
            }
        }

        if (!groupTarget->GetDestination()->IsActive(player, PlayerTravelInfo(player)) || !groupTarget->IsConditionsActive())
        {
            player->GetPlayerbotAI()->TellDebug(requester,"Target is cooling down because a group member found it to be inactive.", "debug travel");
            groupTarget->SetStatus(TravelStatus::TRAVEL_STATUS_COOLDOWN);
            continue;
        }

        groupTargets.push_back(groupTarget);        
        playerDesitnations[groupTarget->GetDestination()] = player;
        conditions[groupTarget->GetDestination()] = groupTarget->GetConditions();
    }

    std::sort(groupTargets.begin(), groupTargets.end(), [](TravelTarget* i, TravelTarget* j) {return i->GetRelevance() > j->GetRelevance(); });

    ai->TellDebug(requester, std::to_string(groupTargets.size()) + " group targets found.", "debug travel");

    for (auto& groupTarget : groupTargets)
    {
        travelList[0].push_back(TravelPoint(groupTarget->GetDestination(), groupTarget->GetPosition(), groupTarget->GetPosition()->distance(bot)));

        ai->TellDebug(requester, playerDesitnations[groupTarget->GetDestination()]->GetName() + std::string(": ") + groupTarget->GetDestination()->GetShortName() + std::string(" (") + std::to_string(groupTarget->GetRelevance()) + std::string(")"), "debug travel");
    }

    if (travelList[0].empty())
        return false;

    TravelTarget* oldTarget = AI_VALUE(TravelTarget*, "travel target");

    TravelTarget newTarget = TravelTarget(ai);

    if (!SetBestTarget(requester, &newTarget, travelList))
        return false;
    
    newTarget.SetGroupCopy(playerDesitnations[newTarget.GetDestination()]);

    setNewTarget(requester, &newTarget, oldTarget);

    oldTarget->SetConditions(conditions[newTarget.GetDestination()]);

    return true;
}

bool ChooseGroupTravelTargetAction::isUseful()
{
    if (bot->InBattleGround())
        return false;

    if (!bot->GetGroup())
        return false;

    if (!ChooseTravelTargetAction::isUseful())
        return false;

    if (AI_VALUE(TravelTarget*, "travel target")->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
        return false;

    if (urand(0, 100) < 50)
        return false;

    return true;
}

bool RefreshTravelTargetAction::Execute(Event& event)
{
    TravelTarget* target = AI_VALUE(TravelTarget*, "travel target");

    TravelDestination* oldDestination = target->GetDestination();

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();

    if (target->IsMaxRetry(false))
    {
        ai->TellDebug(requester, "Old destination was tried too many times.", "debug travel");
        return false;
    }

    if (!oldDestination) //Does this target have a destination?
        return false;

    if (sPlayerbotAIConfig.safeTravelAndGraduation &&
        WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) &&
        (dynamic_cast<RpgTravelDestination*>(oldDestination) != nullptr ||
         dynamic_cast<QuestRelationTravelDestination*>(oldDestination) != nullptr))
    {
        ai->TellDebug(requester, "Skipping capital service/quest travel refresh.", "debug travel");
        return false;
    }

    if (!target->IsDestinationActive()) //Is the destination still valid?
    {
        ai->TellDebug(requester, "Old destination was no longer valid.", "debug travel");
        return false;
    }

    PlayerTravelInfo info(bot);
    
    WorldPosition* newPosition;

    for (uint8 i = 0; i < 5; i++)
    {
        std::list<uint8> chancesToGoFar = { 10,20,90 }; //Closest map, grid, cell.
        newPosition = oldDestination->GetNextPoint(*target->GetPosition(), chancesToGoFar);
        if (newPosition &&
            !(sPlayerbotAIConfig.safeTravelAndGraduation && bot->GetLevel() >= 10 && !ai->HasRealPlayerMaster() && TravelMgr::IsStarterNurseryLocation(*newPosition)) &&
            sTravelMgr.IsLocationLevelValid(*newPosition, info))
            break;        
    }

    if (!newPosition)
    {
        ai->TellDebug(requester, "No new locations found for old destination.", "debug travel");
        return false;
    }

    SET_AI_VALUE2(bool, "manual bool", "is travel refresh", true);
    bool conditionsStillActive = AI_VALUE(TravelTarget*, "travel target")->IsConditionsActive(true);
    RESET_AI_VALUE2(bool, "manual bool", "is travel refresh");

    if (!conditionsStillActive)
        return false;

    target->SetTarget(oldDestination, newPosition);

    target->SetStatus(TravelStatus::TRAVEL_STATUS_READY);
    target->IncRetry(false);

    RESET_AI_VALUE(bool, "travel target active");    
    context->ClearValues("no active travel destinations");
    SET_AI_VALUE2(std::string, "manual string", "future travel detail", std::string());

    ai->TellDebug(requester, "Refreshed travel target", "debug travel");
    ReportTravelTarget(bot, requester, target, target);

    return false;
}

bool RefreshTravelTargetAction::isUseful()
{
    if (bot->InBattleGround())
        return false;

    if (!ChooseTravelTargetAction::isUseful())
        return false;

    if (AI_VALUE(TravelTarget*, "travel target")->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
        return false;

    if (!WorldPosition(bot).isOverworld())
        return false;

    if (urand(1, 100) <= 10)
        return false;

    if (sPlayerbotAIConfig.safeTravelAndGraduation)
    {
        TravelTarget* target = AI_VALUE(TravelTarget*, "travel target");
        TravelDestination* dest = target ? target->GetDestination() : nullptr;
        if (dest)
        {
            TravelDestinationPurpose const purpose = dest->GetPurpose();
            uint32 const maxGatherRetries = (sPlayerbotAIConfig.livingEconomyOverhaul &&
                (purpose == TravelDestinationPurpose::GatherMining || purpose == TravelDestinationPurpose::GatherHerbalism) &&
                IsSoloPureNodeGatherer(ai, bot)) ? 5u : 3u;
            if ((purpose == TravelDestinationPurpose::GatherMining ||
                 purpose == TravelDestinationPurpose::GatherHerbalism ||
                 purpose == TravelDestinationPurpose::GatherSkinning ||
                 purpose == TravelDestinationPurpose::GatherFishing) &&
                target->GetRetryCount(false) >= maxGatherRetries)
                return false;
        }
    }

    if (!AI_VALUE(TravelTarget*, "travel target")->GetDestination()->IsActive(bot, PlayerTravelInfo(bot)))
        return false;

    return true;
}

bool ResetTargetAction::Execute(Event& event)
{
    TravelTarget* oldTarget = AI_VALUE(TravelTarget*, "travel target");

    context->ClearValues("no active travel destinations");

    TravelTarget newTarget = TravelTarget(ai);
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    setNewTarget(requester, &newTarget, oldTarget);

    oldTarget->SetStatus(TravelStatus::TRAVEL_STATUS_COOLDOWN);
    oldTarget->SetExpireIn(60000); //1 minute;

    ai->TellDebug(requester, "Cleared travel target fetches", "debug travel");

    return true;
}

bool ResetTargetAction::isUseful()
{
    if (bot->InBattleGround())
        return false;

    if (!ChooseTravelTargetAction::isUseful())
        return false;

    if (AI_VALUE(TravelTarget*, "travel target")->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
        return false;

    return true;
}

bool RequestTravelTargetAction::Execute(Event& event)
{
    TravelDestinationPurpose actionPurpose = TravelDestinationPurpose(stoi(getQualifier()));

    WorldPosition center = event.getOwner() ? event.getOwner() : (GetMaster() ? GetMaster() : bot);

    ai->TellDebug(ai->GetMaster(), "Getting new destination ranges for " + TravelDestinationPurposeName.at(actionPurpose), "debug travel");

    bool isOrganicRestockTrip = false;
    std::vector<int32> restockVendorEntries;
    if (actionPurpose == TravelDestinationPurpose::Vendor &&
        !ai->HasRealPlayerMaster() &&
        !AI_VALUE(bool, "should sell"))
    {
        CollectOrganicRestockVendorEntries(ai, bot, context, restockVendorEntries);
        if (!restockVendorEntries.empty() ||
            ChooseRpgTargetAction::HasAffordableOrganicRestockNeed(ai, WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) ? 400u : 150u))
            isOrganicRestockTrip = true;
    }

    if (!restockVendorEntries.empty())
    {
        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async,
            [partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center, entries = std::move(restockVendorEntries)]()
            {
                PartitionedTravelList list = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::Vendor, entries, false);
                if (list.empty())
                    list = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::Vendor);
                return list;
            });
    }
    else
    {
        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center, purpose = actionPurpose]() { return sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)purpose); });
    }

    AI_VALUE(TravelTarget*, "travel target")->SetStatus(TravelStatus::TRAVEL_STATUS_PREPARE);
    SET_AI_VALUE2(std::string, "manual string", "future travel purpose", getQualifier());
    SET_AI_VALUE2(std::string, "manual string", "future travel condition", event.getSource());
    SET_AI_VALUE2(int, "manual int", "future travel relevance", relevance * 100);
    SET_AI_VALUE2(std::string, "manual string", "future travel detail", isOrganicRestockTrip ? std::string("organic restock") : std::string());

    return true;
}

bool RequestTravelTargetAction::isUseful() {
    if (bot->InBattleGround())
        return false;

    if (!ai->AllowActivity(TRAVEL_ACTIVITY))
        return false;

    TravelTarget* curTarget = AI_VALUE(TravelTarget*, "travel target");
    if (curTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
        return false;

    bool allowUrgentRepairPreempt = false;
    if (Qualified::isValidNumberString(getQualifier()) &&
        static_cast<TravelDestinationPurpose>(stoi(getQualifier())) == TravelDestinationPurpose::Repair &&
        !ai->HasRealPlayerMaster() &&
        TravelMgr::IsUrgentRepairNeeded(ai) &&
        ai->CanAcquireGoalLease(GoalTier::UrgentRepair, GoalKind::UrgentRepair))
    {
        bool const alreadyRepair = curTarget->IsActive() && curTarget->GetDestination() &&
            curTarget->GetDestination()->GetPurpose() == TravelDestinationPurpose::Repair;
        if (!alreadyRepair)
            allowUrgentRepairPreempt = true;
    }

    if (AI_VALUE(bool, "travel target active") && !allowUrgentRepairPreempt)
        return false;

    if (!ai->HasRealPlayerMaster() && !allowUrgentRepairPreempt)
    {
        GoalKind candKind = GoalKind::None;
        GoalTier candTier = GoalTier::IdleOrWander;
        TravelMgr::ClassifyTravelRequestGoal(ai, getName(), getQualifier(), candKind, candTier);
        if (!ai->CanAcquireGoalLease(candTier, candKind))
            return false;
    }

    if (AI_VALUE2(bool, "no active travel destinations", (getQualifier().empty() ? "quest" : getQualifier())))
        return false;

    if (!AI_VALUE(bool, "can move around"))
        return false;

    if (!isAllowed())
    {
        ai->TellDebug(ai->GetMaster(), "Skipped " + GetTravelPurposeName(qualifier) + " because of skip chance", "debug travel");
        return false;
    }

    if (Qualified::isValidNumberString(getQualifier()))
    {
        TravelDestinationPurpose purposeHint = TravelDestinationPurpose(stoi(getQualifier()));

        if (purposeHint == TravelDestinationPurpose::Repair || purposeHint == TravelDestinationPurpose::Vendor ||
            purposeHint == TravelDestinationPurpose::AH || purposeHint == TravelDestinationPurpose::Mail ||
            (sPlayerbotAIConfig.livingEconomyOverhaul && purposeHint == TravelDestinationPurpose::Bank))
        {
            bool const urgentHunterAmmo = (purposeHint == TravelDestinationPurpose::Vendor &&
                bot->getClass() == CLASS_HUNTER &&
                ChooseRpgTargetAction::NeedsAffordableAmmoRestock(ai, 150u));
            bool urgent = (purposeHint == TravelDestinationPurpose::Repair && AI_VALUE(bool, "should repair")) ||
                urgentHunterAmmo ||
                ((purposeHint == TravelDestinationPurpose::Vendor || purposeHint == TravelDestinationPurpose::AH) && AI_VALUE(uint8, "bag space") > 90);

            if (!urgent && NeedQuestObjectiveValue::HasIncompleteObjective(ai) &&
                sTravelMgr.GetDestinations(PlayerTravelInfo(bot), (uint32)purposeHint, {}, true, sPlayerbotAIConfig.choreTravelBudget).empty())
            {
                ai->TellDebug(ai->GetMaster(), "Skipped " + GetTravelPurposeName(qualifier) + " (nearest destination is beyond the chore travel budget)", "debug travel");
                return false;
            }
        }
    }

    return true;
}

bool RequestTravelTargetAction::isAllowed() const
{
    TravelDestinationPurpose actionPurpose = TravelDestinationPurpose(stoi(getQualifier()));

    switch (actionPurpose)
    {
    case TravelDestinationPurpose::Repair:
        return AI_VALUE(bool, "should repair") ? true : (urand(1, 100) < 90);
    case TravelDestinationPurpose::Vendor:
        if (bot->getClass() == CLASS_HUNTER &&
            ChooseRpgTargetAction::NeedsAffordableAmmoRestock(ai, WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) ? 400u : 150u))
            return true;
        return urand(1, 100) < 90;
    case TravelDestinationPurpose::AH:
        return urand(1, 100) < 90;
    case TravelDestinationPurpose::Mail:
        if (AI_VALUE(bool, "should get money"))
            return true;
        if (sPlayerbotAIConfig.livingEconomyOverhaul && AI_VALUE(bool, "should get mail"))
            return urand(1, 100) <= 85;
        return urand(1, 100) < 30;
    case TravelDestinationPurpose::GatherSkinning:
    case TravelDestinationPurpose::GatherMining:
    case TravelDestinationPurpose::GatherHerbalism:
    case TravelDestinationPurpose::GatherFishing:
    {
        SkillType gatherSkill = SKILL_NONE;
        switch (actionPurpose)
        {
        case TravelDestinationPurpose::GatherSkinning:  gatherSkill = SKILL_SKINNING; break;
        case TravelDestinationPurpose::GatherMining:    gatherSkill = SKILL_MINING; break;
        case TravelDestinationPurpose::GatherHerbalism: gatherSkill = SKILL_HERBALISM; break;
        case TravelDestinationPurpose::GatherFishing:   gatherSkill = SKILL_FISHING; break;
        default: break;
        }

        if (gatherSkill != SKILL_NONE && bot->GetSkillValue(gatherSkill) >= 300)
            return urand(1, 100) < 30;

        if (sPlayerbotAIConfig.livingEconomyOverhaul && gatherSkill == SKILL_FISHING)
        {
            if (bot->GetSkillMax(SKILL_FISHING) > 150 &&
                bot->GetSkillValue(SKILL_FISHING) < bot->GetSkillMax(SKILL_FISHING))
            {
                if (!bot->GetGroup())
                    return urand(1, 100) <= 45;

                if (IsEligibleSmallFishingGroupLeader(ai, bot) &&
                    !NeedQuestObjectiveValue::HasIncompleteObjective(ai))
                    return urand(1, 100) <= 15;

                return false;
            }

            if (!bot->GetGroup() && bot->GetSkillValue(SKILL_FISHING) >= bot->GetSkillMaxForLevel(bot))
                return urand(1, 100) <= 20;
        }

        // Above level*5 (past catch-up band), moderate solo primary gather trips (30%) so bots
        // still spend 70% of travel cycles questing/leveling while advancing unlocked skill caps.
        if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            !bot->GetGroup() &&
            gatherSkill != SKILL_NONE &&
            gatherSkill != SKILL_FISHING &&
            bot->GetSkillValue(gatherSkill) >= bot->GetSkillMaxForLevel(bot))
            return urand(1, 100) < 30;

        if (sPlayerbotAIConfig.safeTravelAndGraduation)
        {
            if (bot->GetGroup())
            {
                if (actionPurpose == TravelDestinationPurpose::GatherMining ||
                    actionPurpose == TravelDestinationPurpose::GatherHerbalism ||
                    actionPurpose == TravelDestinationPurpose::GatherFishing)
                    return false;
                if (actionPurpose == TravelDestinationPurpose::GatherSkinning)
                    return urand(1, 100) <= 20;
            }
            else if (actionPurpose == TravelDestinationPurpose::GatherFishing)
            {
                return urand(1, 100) <= 20;
            }
        }

        if (bot->GetGroup())
            return urand(1, 100) < 50;
        else if (sPlayerbotAIConfig.livingEconomyOverhaul &&
            sPlayerbotAIConfig.safeTravelAndGraduation &&
            (actionPurpose == TravelDestinationPurpose::GatherMining ||
             actionPurpose == TravelDestinationPurpose::GatherHerbalism) &&
            bot->GetSkillValue(gatherSkill) < std::min(bot->GetSkillMax(gatherSkill), bot->GetSkillMaxForLevel(bot)))
            return urand(1, 100) <= 40;
        else
            return urand(1, 100) < 90;
    }
    case TravelDestinationPurpose::Boss:
        return AI_VALUE(bool, "in dungeon") ? true : (urand(1, 100) < 80);
    case TravelDestinationPurpose::Explore:
        return urand(1, 100) < 10;
    case TravelDestinationPurpose::GenericRpg:
        return urand(1, 100) < 50;
    case TravelDestinationPurpose::Grind:
        return true;
    default:
        return true;
    }
}

bool RequestNamedTravelTargetAction::Execute(Event& event)
{
    std::string travelName = getQualifier();

    WorldPosition center = event.getOwner() ? event.getOwner() : (GetMaster() ? GetMaster() : bot);

    ai->TellDebug(ai->GetMaster(), "Getting new destination ranges for travel " + getQualifier(), "debug travel");

    if (travelName == "pvp" || travelName == "pvp defense")
    {
        uint32 worldPvpAreaId = 0;
        std::string worldPvpLocation;
        uint32 defenseMapId = 0;
        float defenseX = 0.0f, defenseY = 0.0f, defenseZ = 0.0f;
        bool defenseIsCapital = false;

        if (travelName == "pvp defense")
        {
            if (!sRandomPlayerbotMgr.GetWorldPvpDefenseOrder(bot->GetObjectGuid().GetCounter(), worldPvpAreaId, worldPvpLocation, &defenseMapId, &defenseX, &defenseY, &defenseZ, &defenseIsCapital))
                return false;
        }
        else if (!ChooseTravelTargetAction::GetWorldPvpTarget(bot, worldPvpAreaId, worldPvpLocation))
        {
            ai->TellDebug(ai->GetMaster(), "No world pvp target for this level and faction", "debug travel");
            return false;
        }

        ai->TellDebug(ai->GetMaster(), "World pvp " + travelName + " target: " + worldPvpLocation, "debug travel");

        if (travelName == "pvp defense" && defenseIsCapital && (defenseX != 0.0f || defenseY != 0.0f))
        {
            TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
            if (travelTarget)
            {
                if (!ai->HasGoalLease(GoalKind::WorldPvpDefense) &&
                    ai->TryAcquireGoalLease(GoalKind::WorldPvpDefense, GoalTier::PvpDefenseOrGuild, sPlayerbotAIConfig.worldPvpDefenseDuration, defenseMapId, 0, worldPvpAreaId) == 0)
                    return false;

                auto tempDest = TemporaryTravelDestination::Create(WorldPosition(defenseMapId, defenseX, defenseY, defenseZ, 0.0f), 0);
                travelTarget->SetTarget(tempDest);
                travelTarget->SetConditions({ "should travel named::pvp defense" });
                travelTarget->SetStatus(TravelStatus::TRAVEL_STATUS_TRAVEL);
                travelTarget->SetExpireIn(sPlayerbotAIConfig.worldPvpDefenseDuration * IN_MILLISECONDS);
                travelTarget->SetForced(true);
                RESET_AI_VALUE(bool, "travel target active");
                return true;
            }
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [travelInfo = PlayerTravelInfo(bot), center, worldPvpAreaId]()
            {
                PartitionedTravelList list;
                for (auto& destination : sTravelMgr.GetDestinations(travelInfo, (uint32)TravelDestinationPurpose::Explore, { (int32)worldPvpAreaId }, false, 1000000.0f))
                {
                    std::list<uint8> chancesToGoFar = { 10,50,90 }; //Closest map, grid, cell.
                    WorldPosition* point = destination->GetNextPoint(center, chancesToGoFar);

                    if (!point)
                        continue;

                    list[0].push_back(TravelPoint(destination, point, point->distance(center)));
                }

                return list;
            }
        );
    }
    else if (travelName == "dungeon lfm")
    {
        uint32 dungeonMapId = 0;
        uint8 dungeonWingId = 0;
        std::string dungeonName;
        if (!sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().GetActiveDungeonOrder(bot->GetGUIDLow(), dungeonMapId, dungeonName, &dungeonWingId))
            return false;

        ai->TellDebug(ai->GetMaster(), "Capital Dungeon LFM target: " + dungeonName + " (map " + std::to_string(dungeonMapId) +
            (dungeonWingId ? (" wing " + std::to_string(dungeonWingId)) : "") + ")", "debug travel");

        PlayerTravelInfo travelInfo(bot);
        if (bot->GetGroup() && bot->GetGroup()->GetMembersCount() >= 4 &&
            AI_VALUE2(bool, "group and", "can fight equal") &&
            AI_VALUE2(bool, "group and", "following party"))
        {
            travelInfo.AllowDungeonLfmBoss();
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [travelInfo = std::move(travelInfo), center, dungeonMapId, dungeonWingId]()
            {
                PartitionedTravelList list;
                for (auto& destination : sTravelMgr.GetDestinations(travelInfo, (uint32)TravelDestinationPurpose::Boss, {}, false, 1000000.0f))
                {
                    if (!destination || destination->ClosestMapId(center) != dungeonMapId)
                        continue;

                    if (dungeonWingId != 0 && !CapitalDungeonLfmMgr::IsBossInDungeonWing(dungeonMapId, dungeonWingId, destination->GetEntry()))
                        continue;

                    std::list<uint8> chancesToGoFar = { 10, 50, 90 };
                    WorldPosition* point = destination->GetNextPoint(center, chancesToGoFar);
                    if (!point)
                        continue;

                    list[0].push_back(TravelPoint(destination, point, point->distance(center)));
                }

                return list;
            }
        );
    }
    else if (travelName == "raid lfm")
    {
        uint32 raidMapId = 0;
        std::string raidName;
        if (!sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().GetActiveRaidOrder(bot->GetGUIDLow(), raidMapId, raidName))
            return false;

        ai->TellDebug(ai->GetMaster(), "Capital Raid LFM target: " + raidName + " (map " + std::to_string(raidMapId) + ")", "debug travel");

        PlayerTravelInfo travelInfo(bot);
        uint32 const minZoneIn = sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().GetMinZoneInForMap(raidMapId);
        if (bot->GetGroup() && bot->GetGroup()->IsRaidGroup() &&
            bot->GetGroup()->GetMembersCount() >= minZoneIn &&
            AI_VALUE(bool, "can fight equal"))
        {
            travelInfo.AllowRaidLfmBoss();
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [travelInfo = std::move(travelInfo), center, raidMapId]()
            {
                PartitionedTravelList list;
                for (auto& destination : sTravelMgr.GetDestinations(travelInfo, (uint32)TravelDestinationPurpose::Boss, {}, false, 1000000.0f))
                {
                    if (!destination || destination->ClosestMapId(center) != raidMapId)
                        continue;

                    std::list<uint8> chancesToGoFar = { 10, 50, 90 };
                    WorldPosition* point = destination->GetNextPoint(center, chancesToGoFar);
                    if (!point)
                        continue;

                    list[0].push_back(TravelPoint(destination, point, point->distance(center)));
                }

                return list;
            }
        );
    }
    else if (travelName == "guild meeting")
    {
        // Parse guild MOTD for the meeting time.
        // Meeting: <location> <start time> <end time>
        std::string meetingLocation;
        if (bot->GetGuildId())
        {
            Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
            if (guild)
            {
                std::string motd = guild->GetMOTD();
                auto pos = motd.find("Meeting:");
                if (pos != std::string::npos)
                {
                    std::string body = motd.substr(pos + 8);
                    body.erase(body.begin(), std::find_if(body.begin(), body.end(), [](unsigned char ch) { return !std::isspace(ch); }));
                    std::vector<std::string> tokens;
                    { std::istringstream iss(body); std::string t; while (iss >> t) tokens.push_back(t); }
                    if (tokens.size() >= 3)
                    {
                        tokens.pop_back(); // end time
                        tokens.pop_back(); // start time
                        std::ostringstream loc;
                        for (size_t i = 0; i < tokens.size(); ++i) { if (i) loc << " "; loc << tokens[i]; }
                        meetingLocation = loc.str();
                    }
                }
            }
        }

        if (meetingLocation.empty())
        {
            ai->TellDebug(ai->GetMaster(), "No meeting location found in guild MOTD", "debug travel");
            return false;
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [travelInfo = PlayerTravelInfo(bot), center, meetingLocation]()
            {
                PartitionedTravelList list;
                for (auto& destination : ChooseTravelTargetAction::FindDestination(travelInfo, meetingLocation, true, false, false, false, false, false))
                {
                    std::list<uint8> chancesToGoFar = { 10,50,90 };
                    WorldPosition* point = destination->GetNextPoint(center, chancesToGoFar);

                    if (!point)
                        continue;

                    list[0].push_back(TravelPoint(destination, point, point->distance(center)));
                }

                return list;
            }
        );
    }
    else if (travelName == "guild order")
    {
        GuildOrder order = AI_VALUE(GuildOrder, "guild order");

        if (!order.IsTravelOrder())
        {
            ai->TellDebug(ai->GetMaster(), "No valid guild travel order found", "debug travel");
            return false;
        }

        std::string orderTarget = order.target;

        ai->TellDebug(ai->GetMaster(), "Guild order: " + order.GetTypeName() + " " + orderTarget, "debug travel");

        if (order.type == GuildOrderType::QuestReward)
        {
            uint32 questId = order.questId;
            if (!questId)
            {
                ai->TellDebug(ai->GetMaster(), "QuestReward order has no questId", "debug travel");
                return false;
            }

            QuestStatus questStatus = bot->GetQuestStatus(questId);
            bool questComplete = false;
            bool questInProgress = false;

            if (questStatus == QUEST_STATUS_COMPLETE)
                questComplete = true;
            else if (questStatus == QUEST_STATUS_INCOMPLETE)
                questInProgress = true;

            if (!questComplete && questStatus == QUEST_STATUS_INCOMPLETE)
            {
                Quest const* quest = sObjectMgr.GetQuestTemplate(questId);
                if (quest && bot->CanRewardQuest(quest, false))
                    questComplete = true;
            }

            std::vector<int32> objectiveEntries;
            std::vector<int32> questGiverEntries;
            std::vector<int32> questTakerEntries;

            if (questInProgress && !questComplete)
            {
                Quest const* quest = sObjectMgr.GetQuestTemplate(questId);
                if (quest)
                {
                    for (uint32 objective = 0; objective < QUEST_OBJECTIVES_COUNT; objective++)
                    {
                        std::vector<std::string> qualifier = { std::to_string(questId), std::to_string(objective) };
                        if (!AI_VALUE2(bool, "need quest objective", Qualified::MultiQualify(qualifier, ",")))
                            continue;

                        if (quest->ReqCreatureOrGOId[objective])
                            objectiveEntries.push_back(quest->ReqCreatureOrGOId[objective]);

                        if (quest->ReqItemId[objective])
                        {
                            std::list<int32> dropList = GAI_VALUE2(std::list<int32>, "item drop list", quest->ReqItemId[objective]);
                            for (int32 entry : dropList)
                                objectiveEntries.push_back(entry);

                            std::list<int32> vendorList = GAI_VALUE2(std::list<int32>, "item vendor list", quest->ReqItemId[objective]);
                            for (int32 entry : vendorList)
                                objectiveEntries.push_back(entry);
                        }
                    }
                }
            }

            *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async,
                [partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center, questId,
                questComplete, questInProgress, objectiveEntries]()
                {
                    PartitionedTravelList list;

                    Quest const* quest = sObjectMgr.GetQuestTemplate(questId);
                    if (!quest)
                        return list;

                    if (questComplete)
                    {
                        PartitionedTravelList subList = sTravelMgr.GetPartitions(center, partitions, travelInfo,
                            (uint32)TravelDestinationPurpose::QuestTaker, {}, false, 1000000.0f);
                        for (auto& [partition, points] : subList)
                        {
                            for (auto& point : points)
                            {
                                QuestTravelDestination* questDest = dynamic_cast<QuestTravelDestination*>(std::get<TravelDestination*>(point));
                                if (questDest && questDest->GetQuestId() == questId)
                                    list[partition].push_back(point);
                            }
                        }
                    }
                    else if (questInProgress && !objectiveEntries.empty())
                    {
                        uint32 allObjectiveFlags = (uint32)TravelDestinationPurpose::QuestAllObjective;
                        PartitionedTravelList subList = sTravelMgr.GetPartitions(center, partitions, travelInfo,
                            allObjectiveFlags, objectiveEntries, false, 1000000.0f);
                        for (auto& [partition, points] : subList)
                            list[partition].insert(list[partition].end(), points.begin(), points.end());

                        if (list.empty())
                        {
                            subList = sTravelMgr.GetPartitions(center, partitions, travelInfo,
                                (uint32)TravelDestinationPurpose::Grind, objectiveEntries, false, 1000000.0f);
                            for (auto& [partition, points] : subList)
                                list[partition].insert(list[partition].end(), points.begin(), points.end());
                        }
                    }
                    else
                    {
                        PartitionedTravelList subList = sTravelMgr.GetPartitions(center, partitions, travelInfo,
                            (uint32)TravelDestinationPurpose::QuestGiver, {}, false, 1000000.0f);
                        for (auto& [partition, points] : subList)
                        {
                            for (auto& point : points)
                            {
                                QuestTravelDestination* questDest = dynamic_cast<QuestTravelDestination*>(std::get<TravelDestination*>(point));
                                if (questDest && questDest->GetQuestId() == questId)
                                    list[partition].push_back(point);
                            }
                        }
                    }

                    return list;
                }
            );

            SET_AI_VALUE2(std::string, "manual string", "future travel detail", orderTarget);
        }
        else if (order.type == GuildOrderType::Farm || order.type == GuildOrderType::Kill)
        {
            *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [travelInfo = PlayerTravelInfo(bot), center, orderTarget, partitions = travelPartitions]()
                {
                    PartitionedTravelList list;

                    uint32 foundItemId = GuildOrderValue::FindItemByName(orderTarget);

                    if (foundItemId)
                    {
                        std::list<int32> dropEntries = GAI_VALUE2(std::list<int32>, "item drop list", foundItemId);

                        if (!dropEntries.empty())
                        {
                            std::vector<int32> gatherEntries, mobEntries;
                            for (int32 entry : dropEntries)
                            {
                                if (entry < 0)
                                    gatherEntries.push_back(entry);
                                else
                                    mobEntries.push_back(entry);
                            }

                            // Check which gathering skills the bot actually has.
                            bool hasHerbalism = travelInfo.GetCurrentSkill(SKILL_HERBALISM) > 0;
                            bool hasMining = travelInfo.GetCurrentSkill(SKILL_MINING) > 0;
                            bool hasSkinning = travelInfo.GetCurrentSkill(SKILL_SKINNING) > 0;
                            bool hasAnyGathering = hasHerbalism || hasMining || hasSkinning;

                            // Bot has a gathering skill: prioritize gather nodes.
                            if (!gatherEntries.empty() && hasAnyGathering)
                            {
                                // Only query gather purposes the bot can actually use.
                                if (hasHerbalism)
                                {
                                    PartitionedTravelList gatherList = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GatherHerbalism, gatherEntries, true);
                                    for (auto& [partition, points] : gatherList)
                                        list[partition].insert(list[partition].end(), points.begin(), points.end());
                                }
                                if (hasMining)
                                {
                                    PartitionedTravelList gatherList = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GatherMining, gatherEntries, true);
                                    for (auto& [partition, points] : gatherList)
                                        list[partition].insert(list[partition].end(), points.begin(), points.end());
                                }
                                if (hasSkinning)
                                {
                                    PartitionedTravelList gatherList = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GatherSkinning, gatherEntries, true);
                                    for (auto& [partition, points] : gatherList)
                                        list[partition].insert(list[partition].end(), points.begin(), points.end());
                                }
                            }

                            // If entry-based gather lookup failed, try unfiltered gather by purpose
                            // (the travel manager may index nodes by their own entry, not drop-source entry).
                            if (list.empty() && hasAnyGathering && !gatherEntries.empty())
                            {
                                if (hasHerbalism)
                                {
                                    PartitionedTravelList gatherList = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GatherHerbalism);
                                    for (auto& [partition, points] : gatherList)
                                        list[partition].insert(list[partition].end(), points.begin(), points.end());
                                }
                                if (list.empty() && hasMining)
                                {
                                    PartitionedTravelList gatherList = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GatherMining);
                                    for (auto& [partition, points] : gatherList)
                                        list[partition].insert(list[partition].end(), points.begin(), points.end());
                                }
                                if (list.empty() && hasSkinning)
                                {
                                    PartitionedTravelList gatherList = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GatherSkinning);
                                    for (auto& [partition, points] : gatherList)
                                        list[partition].insert(list[partition].end(), points.begin(), points.end());
                                }
                            }

                            // Fall back to mob drops only if no gather nodes were found or bot has no gathering skill.
                            if (list.empty() && !mobEntries.empty() && !hasAnyGathering)
                            {
                                uint32 mobPurpose = (uint32)TravelDestinationPurpose::Grind;

                                list = sTravelMgr.GetPartitions(center, partitions, travelInfo, mobPurpose, mobEntries, false);
                            }
                        }
                    }

                    // Fall back by name: if bot has gathering skills, try gather-only first.
                    if (list.empty())
                    {
                        bool hasHerbalism = travelInfo.GetCurrentSkill(SKILL_HERBALISM) > 0;
                        bool hasMining = travelInfo.GetCurrentSkill(SKILL_MINING) > 0;
                        bool hasSkinning = travelInfo.GetCurrentSkill(SKILL_SKINNING) > 0;
                        bool hasAnyGathering = hasHerbalism || hasMining || hasSkinning;

                        // Try gather nodes by name first if bot can gather.
                        if (hasAnyGathering)
                        {
                            for (auto& destination : ChooseTravelTargetAction::FindDestination(travelInfo, orderTarget, false, false, false, false, false, true))
                            {
                                std::list<uint8> chancesToGoFar = { 10,50,90 };
                                WorldPosition* point = destination->GetNextPoint(center, chancesToGoFar);
                                if (!point) continue;
                                list[0].push_back(TravelPoint(destination, point, point->distance(center)));
                            }
                        }

                        // If still empty, fall back to mobs, bosses and gather nodes.
                        if (list.empty())
                        {
                            bool includeMobs = !hasAnyGathering;
                            for (auto& destination : ChooseTravelTargetAction::FindDestination(travelInfo, orderTarget, false, includeMobs, false, includeMobs, includeMobs, true))
                            {
                                std::list<uint8> chancesToGoFar = { 10,50,90 };
                                WorldPosition* point = destination->GetNextPoint(center, chancesToGoFar);
                                if (!point) continue;
                                list[0].push_back(TravelPoint(destination, point, point->distance(center)));
                            }
                        }
                    }

                    return list;
                }
            );
        }
        else if (order.type == GuildOrderType::Explore)
        {
            *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [travelInfo = PlayerTravelInfo(bot), center, orderTarget]()
                {
                    PartitionedTravelList list;
                    for (auto& destination : ChooseTravelTargetAction::FindDestination(travelInfo, orderTarget, true, false, false, false, false, false))
                    {
                        std::list<uint8> chancesToGoFar = { 10,50,90 };
                        WorldPosition* point = destination->GetNextPoint(center, chancesToGoFar);
                        if (!point) continue;
                        list[0].push_back(TravelPoint(destination, point, point->distance(center)));
                    }

                    return list;
                }
            );
        }
        else if (order.type == GuildOrderType::AuctionHouse)
        {
            const uint32 teamMask = bot->GetTeam() == ALLIANCE ? FACTION_GROUP_MASK_ALLIANCE : FACTION_GROUP_MASK_HORDE;
            const bool allowTwoSideAh = sWorld.getConfig(CONFIG_BOOL_ALLOW_TWO_SIDE_INTERACTION_AUCTION);
            *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center, teamMask, allowTwoSideAh]()
                {
                    PartitionedTravelList list = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GenericRpg);

                    for (auto& [partition, travelPoints] : list)
                    {
                        travelPoints.erase(std::remove_if(travelPoints.begin(), travelPoints.end(), [teamMask, allowTwoSideAh](TravelPoint point)
                            {
                                EntryTravelDestination* dest = (EntryTravelDestination*)std::get<TravelDestination*>(point);
                                if (!dest->GetCreatureInfo())
                                    return true;

                                if (dest->GetCreatureInfo()->NpcFlags & UNIT_NPC_FLAG_AUCTIONEER)
                                {
                                    if (!allowTwoSideAh)
                                    {
                                        FactionTemplateEntry const* fte = sFactionTemplateStore.LookupEntry(dest->GetCreatureInfo()->Faction);
                                        if (!fte || !(fte->factionGroupMask & teamMask))
                                            return true;
                                    }
                                    return false;
                                }

                                return true;
                            }), travelPoints.end());
                    }
                    return list;
                });
        }
        else
        {
            return false;
        }

        SET_AI_VALUE2(std::string, "manual string", "future travel detail", orderTarget);
    }
    else if (travelName.find("trainer") == 0)
    {
        TrainerType type = TRAINER_TYPE_CLASS;

        if (travelName == "trainer mount")
            type = TRAINER_TYPE_MOUNTS;
        if (travelName == "trainer trade")
            type = TRAINER_TYPE_TRADESKILLS;
        if (travelName == "trainer pet")
            type = TRAINER_TYPE_PETS;

        std::vector<int32> trainerEntries = AI_VALUE2(std::vector <int32>, "available trainers", type);

        if (trainerEntries.empty())
        {
            ai->TellDebug(ai->GetMaster(), "No trainer entries found for " + getQualifier(), "debug travel");
            return false;
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [entries = trainerEntries, partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center]()
            {
                return sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::Trainer, entries, false);
            });
    }
    else if (travelName == "mount")
    {
        std::vector<int32> mountVendorEntries = AI_VALUE(std::vector <int32>, "available mount vendors");

        if (mountVendorEntries.empty())
        {
            ai->TellDebug(ai->GetMaster(), "No vendor entries found for " + getQualifier(), "debug travel");
            return false;
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [entries = mountVendorEntries, partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center]()
            {
                return sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::Vendor, entries, false);
            });
    }
    else if (travelName == "reagent vendor")
    {
        std::set<int32> reagentVendorEntrySet;
        std::vector<uint32> missingReagents = NeedsProfessionReagentsValue::GetMissingReagents(ai);
        for (uint32 reagentId : missingReagents)
        {
            std::list<int32> vendorEntries = GAI_VALUE2(std::list<int32>, "item vendor list", reagentId);
            for (int32 entry : vendorEntries)
                reagentVendorEntrySet.insert(entry);
        }

        std::vector<int32> reagentVendorEntries(reagentVendorEntrySet.begin(), reagentVendorEntrySet.end());

        if (reagentVendorEntries.empty())
        {
            ai->TellDebug(ai->GetMaster(), "No reagent vendor entries found", "debug travel");
            return false;
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [entries = reagentVendorEntries, partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center]()
            {
                return sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::Vendor, entries, false);
            });
    }
    else if (travelName == "skill book vendor")
    {
        uint32 const teamMask = bot->GetTeam() == ALLIANCE ? FACTION_GROUP_MASK_ALLIANCE : FACTION_GROUP_MASK_HORDE;
        std::set<int32> bookVendorEntrySet;
        std::vector<uint32> neededBooks = NeedsProfessionReagentsValue::GetNeededSecondarySkillBooks(ai, false);
        for (uint32 bookId : neededBooks)
        {
            std::list<int32> vendorEntries = GAI_VALUE2(std::list<int32>, "item vendor list", bookId);
            for (int32 entry : vendorEntries)
            {
                CreatureInfo const* cInfo = sObjectMgr.GetCreatureTemplate(entry);
                if (!cInfo)
                    continue;
                FactionTemplateEntry const* fte = sFactionTemplateStore.LookupEntry(cInfo->Faction);
                if (!fte)
                    continue;
                bool const isFriendlyOrNeutral = !fte->enemyGroupMask ||
                    (fte->factionGroupMask & teamMask) ||
                    !(fte->enemyGroupMask & teamMask);
                if (!isFriendlyOrNeutral)
                    continue;
                bookVendorEntrySet.insert(entry);
            }
        }

        std::vector<int32> bookVendorEntries(bookVendorEntrySet.begin(), bookVendorEntrySet.end());
        if (bookVendorEntries.empty())
        {
            ai->TellDebug(ai->GetMaster(), "No skill book vendor entries found", "debug travel");
            RESET_AI_VALUE2(bool, "should travel named", "skill book vendor");
            SET_AI_VALUE2(bool, "no active travel destinations", travelName, true);
            return false;
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [entries = bookVendorEntries, partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center]()
            {
                return sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::Vendor, entries, false, 1000000.0f);
            });
    }
    else if (travelName == "bg mark turnin")
    {
        std::vector<int32> entries = { static_cast<int32>((bot->GetTeam() == ALLIANCE) ? 15351 : 15350) };
        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [entries, partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center]()
            {
                return sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GenericRpg, entries, false, 1000000.0f);
            });
    }
    else if (travelName == "pvp vendor")
    {
        std::vector<int32> pvpVendorEntries = ShouldTravelNamedValue::GetEligiblePvpVendorEntries(ai, false);

        if (pvpVendorEntries.empty())
        {
            ai->TellDebug(ai->GetMaster(), "No pvp vendor entries found", "debug travel");
            RESET_AI_VALUE2(bool, "should travel named", "pvp vendor");
            SET_AI_VALUE2(bool, "no active travel destinations", travelName, true);
            return false;
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [entries = pvpVendorEntries, partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center]()
            {
                return sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::Vendor, entries, false);
            });
    }
    else if (travelName == "craft station")
    {
        if (!sPlayerbotAIConfig.livingEconomyOverhaul && !sPlayerbotAIConfig.endgameEconomyAndResistance)
            return false;

        if (!ai->AllowActivity(TRAVEL_ACTIVITY))
            return false;

        bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
        uint32 const neededFocus = CraftSpellsValue::GetNeededSpellFocus(ai, inCapital);
        if (!neededFocus)
        {
            ai->TellDebug(ai->GetMaster(), "No craft station spell focus needed", "debug travel");
            RESET_AI_VALUE2(bool, "should travel named", "craft station");
            SET_AI_VALUE2(bool, "no active travel destinations", travelName, true);
            return false;
        }

        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [neededFocus, partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center]()
            {
                PartitionedTravelList list = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GenericRpg);

                for (auto it = list.begin(); it != list.end(); )
                {
                    auto& travelPoints = it->second;
                    travelPoints.erase(std::remove_if(travelPoints.begin(), travelPoints.end(), [neededFocus, center](TravelPoint point)
                        {
                            WorldPosition* pos = std::get<WorldPosition*>(point);
                            if (!pos || (!pos->isOverworld() && pos->getMapId() != center.getMapId()))
                                return true;

                            EntryTravelDestination* dest = dynamic_cast<EntryTravelDestination*>(std::get<TravelDestination*>(point));
                            if (!dest || !dest->GetGoInfo())
                                return true;

                            GameObjectInfo const* goInfo = dest->GetGoInfo();
                            if (goInfo->type == GAMEOBJECT_TYPE_SPELL_FOCUS && goInfo->spellFocus.focusId == neededFocus)
                                return false;

                            return true;
                        }), travelPoints.end());

                    if (travelPoints.empty())
                        it = list.erase(it);
                    else
                        ++it;
                }
                return list;
            });
    }
    else
    {
        uint32 useFlags;

        if (travelName == "city")
            useFlags = NPCFlags::UNIT_NPC_FLAG_BANKER | NPCFlags::UNIT_NPC_FLAG_BATTLEMASTER | NPCFlags::UNIT_NPC_FLAG_AUCTIONEER;
        else if (travelName == "tabard")
            useFlags = NPCFlags::UNIT_NPC_FLAG_TABARDDESIGNER;
        else if (travelName == "petition")
            useFlags = NPCFlags::UNIT_NPC_FLAG_PETITIONER;


        *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [cityFlags = useFlags, partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center]()
            {
                PartitionedTravelList list = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::GenericRpg);

                for (auto& [partition, travelPoints] : list)
                {
                    travelPoints.erase(std::remove_if(travelPoints.begin(), travelPoints.end(), [cityFlags](TravelPoint point)
                        {
                            EntryTravelDestination* dest = (EntryTravelDestination*)std::get<TravelDestination*>(point);
                            if (!dest->GetCreatureInfo())
                                return true;

                            if (dest->GetCreatureInfo()->NpcFlags & cityFlags)
                                return false;

                            return true;
                        }), travelPoints.end());
                }
                return list;
            });
    }

    AI_VALUE(TravelTarget*, "travel target")->SetStatus(TravelStatus::TRAVEL_STATUS_PREPARE);
    RESET_AI_VALUE(bool, "travel target active");
    SET_AI_VALUE2(std::string, "manual string", "future travel purpose", getQualifier());
    SET_AI_VALUE2(std::string, "manual string", "future travel condition",
        travelName == "pvp" ? "should travel named::pvp" :
        travelName == "pvp defense" ? "should travel named::pvp defense" :
        travelName == "guild meeting" ? "should travel named::guild meeting" :
        travelName == "guild order" ? "should travel named::guild order" :
        travelName == "dungeon lfm" ? "should travel named::dungeon lfm" :
        travelName == "raid lfm" ? "should travel named::raid lfm" :
        travelName == "pvp vendor" ? "should travel named::pvp vendor" :
        travelName == "skill book vendor" ? "should travel named::skill book vendor" :
        travelName == "bg mark turnin" ? "should travel named::bg mark turnin" :
        travelName == "craft station" ? "should travel named::craft station" :
        travelName == "trainer class" ? "should travel named::trainer class" :
        travelName == "trainer trade" ? "should travel named::trainer trade" :
        event.getSource());
    SET_AI_VALUE2(int, "manual int", "future travel relevance", relevance * 100);

    return true;
}

bool RequestNamedTravelTargetAction::isUseful()
{
	std::string travelName = getQualifier();

	// Defense orders may interrupt lower-tier travel targets, but never group, battleground, instance, or Dungeon/Raid/UrgentRepair leases.
	if (travelName == "pvp defense")
	{
		if (bot->InBattleGround() || bot->GetGroup() || !WorldPosition(bot).isOverworld())
			return false;

		if (!ai->AllowActivity(TRAVEL_ACTIVITY))
			return false;

		if (!ai->CanAcquireGoalLease(GoalTier::PvpDefenseOrGuild, GoalKind::WorldPvpDefense))
			return false;

		TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
		if (travelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
			return false;

		if (travelTarget->IsActive())
			for (auto& cond : travelTarget->GetConditions())
				if (cond == "should travel named::pvp defense")
					return false; // Already responding.

		if (AI_VALUE2(bool, "no active travel destinations", travelName))
			return false;

		if (!AI_VALUE(bool, "can move around"))
			return false;

		return true;
	}

	if (travelName == "guild meeting" || travelName == "guild order")
	{
		if (bot->InBattleGround())
			return false;

		if (!ai->AllowActivity(TRAVEL_ACTIVITY))
			return false;

		if (!ai->HasRealPlayerMaster() &&
			!ai->CanAcquireGoalLease(GoalTier::PvpDefenseOrGuild, GoalKind::GuildOrderOrMeeting))
			return false;

		TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
		if (travelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
			return false;

		std::string const expectedCond = "should travel named::" + travelName;
		if (travelTarget->IsActive())
		{
			if (ai->HasRealPlayerMaster())
				return false;
			for (auto& cond : travelTarget->GetConditions())
				if (cond == expectedCond)
					return false;
		}

		if (AI_VALUE2(bool, "no active travel destinations", travelName))
			return false;

		if (!AI_VALUE(bool, "can move around"))
			return false;

		return true;
	}

	if (travelName == "reagent vendor" || travelName == "skill book vendor" ||
		travelName == "mount" || travelName == "trainer mount")
	{
		if (bot->InBattleGround())
			return false;

		if (!ai->AllowActivity(TRAVEL_ACTIVITY))
			return false;

		if (!ai->HasRealPlayerMaster() &&
			!ai->CanAcquireGoalLease(GoalTier::SkillBookOrMount, GoalKind::SkillBookOrMount))
			return false;

		TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
		if (travelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
			return false;

		std::string const expectedCond = "should travel named::" + travelName;
		if (travelTarget->IsActive())
		{
			if (ai->HasRealPlayerMaster() || ai->GetActiveGoalTier() >= GoalTier::SkillBookOrMount)
				return false;
			for (auto& cond : travelTarget->GetConditions())
				if (cond == expectedCond)
					return false;
		}

		if (AI_VALUE2(bool, "no active travel destinations", travelName))
			return false;

		if (!AI_VALUE(bool, "can move around"))
			return false;

		if (travelName == "mount" || travelName == "trainer mount")
		{
			if (NeedQuestObjectiveValue::HasIncompleteObjective(ai) &&
				sTravelMgr.GetDestinations(PlayerTravelInfo(bot), (uint32)TravelDestinationPurpose::GenericRpg, {}, true, sPlayerbotAIConfig.choreTravelBudget).empty())
			{
				ai->TellDebug(ai->GetMaster(), "Skipped " + GetTravelPurposeName(qualifier) + " (no trainer or mount vendor within the chore travel budget)", "debug travel");
				return false;
			}
		}

		return true;
	}

	if (travelName == "dungeon lfm")
	{
		if (bot->InBattleGround() || !bot->GetGroup() || AI_VALUE(bool, "in dungeon") || ai->HasRealPlayerMaster())
			return false;

		if (!ai->AllowActivity(TRAVEL_ACTIVITY))
			return false;

		if (!ai->CanAcquireGoalLease(GoalTier::DungeonOrRaid, GoalKind::DungeonLfm))
			return false;

		TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
		if (travelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
			return false;

		if (travelTarget->IsActive())
			for (auto& cond : travelTarget->GetConditions())
				if (cond == "should travel named::dungeon lfm")
					return false; // Already traveling to the recruited dungeon.

		if (AI_VALUE2(bool, "no active travel destinations", travelName))
			return false;

		if (!AI_VALUE(bool, "can move around"))
			return false;

		return true;
	}

	if (travelName == "raid lfm")
	{
		if (bot->InBattleGround() || !bot->GetGroup() || !bot->GetGroup()->IsRaidGroup() ||
			(bot->GetMap() && bot->GetMap()->IsRaid()) || ai->HasRealPlayerMaster())
			return false;

		if (!ai->AllowActivity(TRAVEL_ACTIVITY))
			return false;

		if (!ai->CanAcquireGoalLease(GoalTier::DungeonOrRaid, GoalKind::RaidLfm))
			return false;

		TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
		if (travelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
			return false;

		if (travelTarget->IsActive())
			for (auto& cond : travelTarget->GetConditions())
				if (cond == "should travel named::raid lfm")
					return false;

		if (AI_VALUE2(bool, "no active travel destinations", travelName))
			return false;

		if (!AI_VALUE(bool, "can move around"))
			return false;

		return true;
	}

	if (!RequestTravelTargetAction::isUseful())
		return false;

	if ((travelName == "pvp" || travelName == "pvp vendor" || travelName == "craft station") && bot->GetGroup())
		return false;

	bool objectivePending = NeedQuestObjectiveValue::HasIncompleteObjective(ai);

	if (objectivePending && (travelName == "city" || (travelName == "pvp" && !sPlayerbotAIConfig.worldPvpIgnoreQuestObjectives)))
	{
		ai->TellDebug(ai->GetMaster(), "Skipped " + GetTravelPurposeName(qualifier) + " (a quest objective still needs work)", "debug travel");
		return false;
	}

	if (objectivePending && (travelName.find("trainer") == 0 || travelName == "mount"))
	{
		if (sTravelMgr.GetDestinations(PlayerTravelInfo(bot), (uint32)TravelDestinationPurpose::GenericRpg, {}, true, sPlayerbotAIConfig.choreTravelBudget).empty())
		{
			ai->TellDebug(ai->GetMaster(), "Skipped " + GetTravelPurposeName(qualifier) + " (no trainer or mount vendor within the chore travel budget)", "debug travel");
			return false;
		}
	}

	return true;
}

bool RequestNamedTravelTargetAction::isAllowed() const
{
    std::string name = getQualifier();
    if (name == "city")
    {
        if (urand(1, 100) > 10)
            return false;
        return true;
    }
    else if (name == "pvp")
    {
        if (urand(1, 100) > sPlayerbotAIConfig.worldPvpRollChance)
            return false;
        return true;
    }
    else if (name == "pvp defense")
        return true;
    else if (name == "guild meeting")
        return true;
    else if (name == "reagent vendor")
        return true;
    else if (name == "skill book vendor")
        return true;
    else if (name == "bg mark turnin")
        return true;
    else if (name == "pvp vendor")
        return true;
    else if (name == "craft station")
        return true;
    else if (name == "guild order")
        return true;
    else if (name == "dungeon lfm")
        return true;
    else if (name == "raid lfm")
        return true;
    else if (name == "mount")
    {
        if (urand(1, 100) > 100)
            return false;
        return true;
    }
    else if (name.find("trainer") == 0)
    {
        if (urand(1, 100) > 100)
            return false;
        return true;
    }
    else if (name == "tabard")
        return true;
    else if (name == "petition")
        return true;

    return false;
}

bool RequestQuestTravelTargetAction::Execute(Event& event)
{
    WorldPosition center = event.getOwner() ? event.getOwner() : (GetMaster() ? GetMaster() : bot);

    ai->TellDebug(ai->GetMaster(), "Getting new destination ranges for travel quest", "debug travel");

    struct QuestFetchSpec
    {
        uint32 purpose;
        int32 questId;
        float range;
        uint8 bucketMode;     // 0 = normal, 1 = turn-in bucket 0u, 2 = Pre-BiS/attunement/timeless bucket 1u
        uint8 partitionShift; // 0..2 distance partitions closer for leveling milestones (< 55)
    };

    bool const safeGrad = sPlayerbotAIConfig.safeTravelAndGraduation;
    bool const smartMilestones = sPlayerbotAIConfig.smartQuestMilestones;
    bool hasNearLevelObjective = false;
    int32 const nearLevelFloor = static_cast<int32>(bot->GetLevel()) - 2;

    std::vector<QuestFetchSpec> destinationFetches = { { (uint32)TravelDestinationPurpose::QuestGiver, 0, 400.0f + bot->GetLevel() * 10.0f, 0, 0 } };

    for (ObjectGuid guid : AI_VALUE(std::list<ObjectGuid>, "group members"))
    {
        Player* player = sObjectMgr.GetPlayer(guid);

        if (!player)
            continue;

        if (player->GetMapId() != bot->GetMapId())
            continue;

        if (!player->GetPlayerbotAI())
            continue;

        QuestStatusMap& questMap = player->getQuestStatusMap();

        bool onlyClassQuest = !safeGrad && bot == player && !urand(0, 10);

        //Find destinations related to the active quests.
        for (auto& [questId, questStatus] : questMap)
        {
            uint32 flag = 0;
            if (questStatus.m_rewarded)
                continue;

            Quest const* questTemplate = sObjectMgr.GetQuestTemplate(questId);

            if (!questTemplate)
                continue;

            bool const isNearLevelQuest = static_cast<int32>(questTemplate->GetQuestLevel()) >= nearLevelFloor;
            uint8 bucketMode = 0;
            uint8 partitionShift = 0;
            float fetchRange = 1000.0f + (bot->GetLevel() * bot->GetLevel()) * 75.0f;

            if (player->CanRewardQuest(questTemplate, false))
            {
                flag = (uint32)TravelDestinationPurpose::QuestTaker;
                if (safeGrad && static_cast<int32>(questTemplate->GetQuestLevel()) >= static_cast<int32>(bot->GetLevel()) - 6)
                    bucketMode = 1;
            }
            else
            {
                if (safeGrad && NeedQuestRewardValue::ShouldAutonomousBotSkipQuest(player, questTemplate))
                    continue;

                for (uint32 objective = 0; objective < 4; objective++)
                {
                    TravelDestinationPurpose purposeFlag = (TravelDestinationPurpose)(1 << (objective + 1));

                    std::vector<std::string> qualifier = { std::to_string(questId), std::to_string(objective) };

                    if (AI_VALUE2(bool, "group or", "following party,need quest objective::" + Qualified::MultiQualify(qualifier, ","))) //Noone needs the quest objective.
                        flag = flag | (uint32)purposeFlag;
                }

                if (flag && isNearLevelQuest)
                    hasNearLevelObjective = true;

                if (flag && safeGrad && player == bot && questTemplate->GetRequiredClasses() &&
                    isNearLevelQuest && static_cast<int32>(questTemplate->GetQuestLevel()) <= static_cast<int32>(bot->GetLevel()) + 1)
                {
                    partitionShift = std::max<uint8>(partitionShift, 1u);
                }

                if (flag && smartMilestones && player == bot)
                {
                    QuestMilestoneEval const eval = NeedQuestRewardValue::EvaluateQuestMilestone(bot, questTemplate);
                    if (eval.isGlobalPriority)
                    {
                        bucketMode = 2;
                        fetchRange = std::max(fetchRange, 3500.0f);
                    }
                    else if (eval.isMilestone && eval.partitionShift > 0)
                    {
                        partitionShift = eval.partitionShift;
                    }
                }
            }

            if (!flag)
                continue;

            destinationFetches.push_back({ flag, static_cast<int32>(questId), fetchRange, bucketMode, partitionShift });

            if (onlyClassQuest && destinationFetches.size() > 1) //Only do class quests if we have any.
            {
                Quest const* firstQuest = sObjectMgr.GetQuestTemplate(destinationFetches[1].questId);

                if (firstQuest->GetRequiredClasses() && !questTemplate->GetRequiredClasses())
                    continue;

                if (!firstQuest->GetRequiredClasses() && questTemplate->GetRequiredClasses())
                    destinationFetches = { destinationFetches.front() };
            }
        }
    }

    if (safeGrad &&
        bot->GetLevel() >= 10 &&
        AI_VALUE(uint8, "free quest log slots") >= 4 &&
        !hasNearLevelObjective)
    {
        destinationFetches[0].range = std::max(destinationFetches[0].range, bot->GetLevel() >= 25 ? 4500.0f : 3000.0f);
    }
    else if (safeGrad &&
        bot->GetGroup() &&
        WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) &&
        hasNearLevelObjective &&
        destinationFetches.size() > 1)
    {
        destinationFetches.erase(destinationFetches.begin());
    }

    *AI_VALUE(FutureDestinations*, "future travel destinations") = std::async(std::launch::async, [partitions = travelPartitions, travelInfo = PlayerTravelInfo(bot), center, destinationFetches]()
        {
            PartitionedTravelList list;
            for (QuestFetchSpec const& fetch : destinationFetches)
            {
                PartitionedTravelList subList = sTravelMgr.GetPartitions(center, partitions, travelInfo, fetch.purpose, { fetch.questId }, true, fetch.range);

                for (auto& [partition, points] : subList)
                {
                    uint32 targetPartition = partition;
                    if (fetch.bucketMode == 1)
                    {
                        targetPartition = 0u;
                    }
                    else if (fetch.bucketMode == 2)
                    {
                        targetPartition = 1u;
                    }
                    else if (fetch.partitionShift > 0)
                    {
                        // Soft regional promotion: shift distance partition 1-2 buckets closer without cross-continent pulls.
                        for (size_t idx = 0; idx < partitions.size(); ++idx)
                        {
                            uint32 const sq = partitions[idx] * partitions[idx];
                            if (sq == partition)
                            {
                                size_t const shifted = (idx > fetch.partitionShift) ? (idx - fetch.partitionShift) : 0u;
                                targetPartition = partitions[shifted] * partitions[shifted];
                                break;
                            }
                        }
                    }

                    list[targetPartition].insert(list[targetPartition].end(), points.begin(), points.end());
                }
            }

            for (uint32 priorityBucket : { 0u, 1u })
            {
                auto priorityIt = list.find(priorityBucket);
                if (priorityIt != list.end() && priorityIt->second.size() > 1)
                {
                    std::sort(priorityIt->second.begin(), priorityIt->second.end(), [](const TravelPoint& a, const TravelPoint& b)
                        {
                            return std::get<2>(a) < std::get<2>(b);
                        });
                }
            }

            if (list.empty())
                list = sTravelMgr.GetPartitions(center, partitions, travelInfo, (uint32)TravelDestinationPurpose::QuestGiver);

            return list;
        }
    );

    AI_VALUE(TravelTarget*, "travel target")->SetStatus(TravelStatus::TRAVEL_STATUS_PREPARE);
    SET_AI_VALUE2(std::string, "manual string", "future travel purpose", "quest");
    SET_AI_VALUE2(std::string, "manual string", "future travel condition", event.getSource());
    SET_AI_VALUE2(int, "manual int", "future travel relevance", relevance * 100);

    return true;
}

bool RequestQuestTravelTargetAction::isAllowed() const
{
#ifdef GenerateBotTests
    if (AI_VALUE2(bool, "manual bool", "is running test"))
        return true;
#endif
    if (AI_VALUE(bool, "has focus travel target"))
        return true;

    if (sPlayerbotAIConfig.safeTravelAndGraduation)
    {
        for (auto const& [questId, questStatus] : bot->getQuestStatusMap())
        {
            if (questStatus.m_rewarded)
                continue;
            Quest const* questTemplate = sObjectMgr.GetQuestTemplate(questId);
            if (questTemplate && bot->CanRewardQuest(questTemplate, false))
                return true;
        }

        if (!bot->GetGroup() && AI_VALUE(uint8, "bag space") < 80)
        {
            if (sPlayerbotAIConfig.livingEconomyOverhaul && IsSoloPureNodeGatherer(ai, bot))
            {
                SkillType const nodeSkills[] = { SKILL_MINING, SKILL_HERBALISM };
                for (SkillType sk : nodeSkills)
                {
                    uint16 const val = bot->GetSkillValue(sk);
                    if (val > 0 && val < bot->GetSkillMax(sk))
                        return urand(1, 100) <= 60;
                }
            }

            SkillType const gatherSkills[] = { SKILL_MINING, SKILL_HERBALISM, SKILL_SKINNING };
            uint16 const skillMax = bot->GetSkillMaxForLevel(bot);
            for (SkillType sk : gatherSkills)
            {
                uint16 const val = bot->GetSkillValue(sk);
                if (val > 0 && val < skillMax)
                    return urand(1, 100) <= 75;
            }
        }
    }

    if (AI_VALUE(bool, "should get money"))
        return urand(1, 100) < 90;
    else
        return urand(1, 100) < 95;

    return false;
}

bool FocusTravelTargetAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    std::string text = event.getParam();

    if (text == "?")
    {
        std::set<uint32> questIds = AI_VALUE(focusQuestTravelList, "focus travel target");
        std::ostringstream out;
        if (questIds.empty())
            out << "No quests selected.";
        else
        {
            out << "I will try to only do the following " << questIds.size() << " quests:";

            for (auto questId : questIds)
            {
                const Quest* quest = sObjectMgr.GetQuestTemplate(questId);

                if (quest)
                    out << ChatHelper::formatQuest(quest);
            }

        }
        ai->TellPlayerNoFacing(requester, out.str(), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
        return true;
    }

    std::set<uint32> questIds = ChatHelper::ExtractAllQuestIds(text);

    if (questIds.empty() && !text.empty())
    {
        if (Qualified::isValidNumberString(text))
            questIds.insert(stoi(text));
        else
        {
            std::vector<std::string> qualifiers = Qualified::getMultiQualifiers(text, ",");

            for (auto& qualifier : qualifiers)
                if (Qualified::isValidNumberString(qualifier))
                    questIds.insert(stoi(qualifier));
        }
    }

    SET_AI_VALUE(focusQuestTravelList, "focus travel target", questIds);

    if (!ai->HasStrategy("travel", BotState::BOT_STATE_NON_COMBAT))
        ai->TellError(requester, "travel strategy disabled bot needs this to actually do the quest.");

    if (!ai->HasStrategy("rpg quest", BotState::BOT_STATE_NON_COMBAT))
        ai->TellError(requester, "rpg quest strategy disabled bot needs this to actually do the quest.");

    std::ostringstream out;
    if (questIds.empty())
        out << "I will now do all quests.";
    else
    {
        out << "I will now only try to do the following " << questIds.size() << " quests:";

        for (auto questId : questIds)
        {
            const Quest* quest = sObjectMgr.GetQuestTemplate(questId);

            if (quest)
                out << ChatHelper::formatQuest(quest);
        }

    }
    ai->TellPlayerNoFacing(requester, out.str(), PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);

    TravelTarget* oldTarget = AI_VALUE(TravelTarget*, "travel target");

    oldTarget->SetExpireIn(1000);
    
    return true;
}