#include "TravelNode.h"
#include "BotAsyncTaskPool.h"
#include "playerbot/TravelMgr.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <mutex>
#include <regex>
#include <unordered_map>

#include "Globals/ObjectMgr.h"
#include "PlayerbotAI.h"
#include "MotionGenerators/MoveMapSharedDefines.h"
#include "MotionGenerators/PathFinder.h"
#include "Entities/Transports.h"
#include "strategy/values/BudgetValues.h"
#include "strategy/values/LastMovementValue.h"
#include "playerbot/ServerFacade.h"
#include "MotionGenerators/MoveMap.h"
#include "strategy/values/HazardsValue.h"
#include "playerbot/RandomPlayerbotMgr.h"
#include "Chat/Channel.h"
#include "World/World.h"

using namespace ai;
using namespace MaNGOS;

namespace
{
    struct TravelPathDiagStats
    {
        std::atomic<uint64_t> totalCalls{ 0 };
        std::atomic<uint64_t> directHit{ 0 };
        std::atomic<uint64_t> nodeWalk{ 0 };
        std::atomic<uint64_t> nodeRide{ 0 };
        std::atomic<uint64_t> crossMap{ 0 };
        std::atomic<uint64_t> fallbackHit{ 0 };
        std::atomic<uint64_t> fallbackFail{ 0 };
        std::atomic<uint64_t> nodeEmpty{ 0 };
        std::atomic<uint64_t> negCacheHit{ 0 };
        std::atomic<uint64_t> longDetour{ 0 };
        std::atomic<uint64_t> totalUs{ 0 };
        std::atomic<uint64_t> maxUs{ 0 };
        std::atomic<uint64_t> detailInWindow{ 0 };
        std::mutex logMutex;
        time_t lastSummaryTime = 0;

        void RecordDuration(uint64_t us)
        {
            totalCalls.fetch_add(1, std::memory_order_relaxed);
            totalUs.fetch_add(us, std::memory_order_relaxed);

            uint64_t prevMax = maxUs.load(std::memory_order_relaxed);
            while (us > prevMax && !maxUs.compare_exchange_weak(prevMax, us, std::memory_order_relaxed))
            {
            }
        }

        bool TryClaimDetailSlot()
        {
            return detailInWindow.fetch_add(1, std::memory_order_relaxed) < 10;
        }
    };

    TravelPathDiagStats g_travelPathDiag;

    struct FailedPathKey
    {
        uint32 unitGuid;
        uint32 mapId;
        int32 sx, sy, sz;
        int32 ex, ey, ez;

        bool operator==(const FailedPathKey& o) const noexcept
        {
            return unitGuid == o.unitGuid && mapId == o.mapId &&
                sx == o.sx && sy == o.sy && sz == o.sz &&
                ex == o.ex && ey == o.ey && ez == o.ez;
        }
    };

    struct FailedPathKeyHash
    {
        size_t operator()(const FailedPathKey& k) const noexcept
        {
            uint64_t h = static_cast<uint64_t>(k.unitGuid) * 0x9e3779b97f4a7c15ULL;
            h ^= static_cast<uint64_t>(k.mapId) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= static_cast<uint64_t>(static_cast<uint32>(k.sx)) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= static_cast<uint64_t>(static_cast<uint32>(k.sy)) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= static_cast<uint64_t>(static_cast<uint32>(k.sz)) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= static_cast<uint64_t>(static_cast<uint32>(k.ex)) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= static_cast<uint64_t>(static_cast<uint32>(k.ey)) + 0x9e3779b9 + (h << 6) + (h >> 2);
            h ^= static_cast<uint64_t>(static_cast<uint32>(k.ez)) + 0x9e3779b9 + (h << 6) + (h >> 2);
            return static_cast<size_t>(h);
        }
    };

    struct FailedPathCache
    {
        static constexpr int64_t kTtlMs = 60000;
        static constexpr size_t kMaxEntries = 8192;

        std::mutex mtx;
        std::unordered_map<FailedPathKey, int64_t, FailedPathKeyHash> entries;

        static int64_t NowMs()
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        }

        static FailedPathKey MakeKey(const WorldPosition& startPos, const WorldPosition& endPos, uint32 unitGuid)
        {
            return FailedPathKey{
                unitGuid,
                startPos.getMapId(),
                static_cast<int32>(std::floor(startPos.getX() * 0.25f)),
                static_cast<int32>(std::floor(startPos.getY() * 0.25f)),
                static_cast<int32>(std::floor(startPos.getZ() / 8.0f)),
                static_cast<int32>(std::floor(endPos.getX() * 0.25f)),
                static_cast<int32>(std::floor(endPos.getY() * 0.25f)),
                static_cast<int32>(std::floor(endPos.getZ() / 8.0f))
            };
        }

        static FailedPathKey MakeKey(const WorldPosition& startPos, const WorldPosition& endPos, const Unit* unit)
        {
            return MakeKey(startPos, endPos, unit ? unit->GetObjectGuid().GetCounter() : 0u);
        }

        bool IsCachedFailure(const FailedPathKey& key)
        {
            const int64_t now = NowMs();
            std::lock_guard<std::mutex> lock(mtx);
            auto it = entries.find(key);
            if (it == entries.end())
                return false;
            if (now < it->second)
                return true;
            entries.erase(it);
            return false;
        }

        void RecordFailure(const FailedPathKey& key)
        {
            const int64_t now = NowMs();
            std::lock_guard<std::mutex> lock(mtx);
            if (entries.size() >= kMaxEntries)
            {
                for (auto it = entries.begin(); it != entries.end(); )
                {
                    if (now >= it->second)
                        it = entries.erase(it);
                    else
                        ++it;
                }
                if (entries.size() >= kMaxEntries)
                    entries.clear();
            }
            entries[key] = now + kTtlMs;
        }
    };

    FailedPathCache g_failedPathCache;
}

void TravelNodeMap::LogPathDiagSummary(bool force)
{
    if (sPlayerbotAIConfig.travelPathDiagInterval == 0)
        return;

    std::lock_guard<std::mutex> guard(g_travelPathDiag.logMutex);
    const time_t now = std::time(nullptr);

    if (g_travelPathDiag.lastSummaryTime == 0)
    {
        g_travelPathDiag.lastSummaryTime = now;
        if (!force)
            return;
    }
    else if (!force && (now - g_travelPathDiag.lastSummaryTime) < static_cast<time_t>(sPlayerbotAIConfig.travelPathDiagInterval))
    {
        return;
    }

    const uint64_t calls = g_travelPathDiag.totalCalls.load(std::memory_order_relaxed);
    if (calls == 0 && !force)
    {
        g_travelPathDiag.lastSummaryTime = now;
        return;
    }

    const uint64_t us = g_travelPathDiag.totalUs.load(std::memory_order_relaxed);
    const uint64_t maxUs = g_travelPathDiag.maxUs.load(std::memory_order_relaxed);
    const double avgMs = calls ? (static_cast<double>(us) / static_cast<double>(calls) / 1000.0) : 0.0;
    const double maxMs = static_cast<double>(maxUs) / 1000.0;

    const std::string asyncSummary = sBotAsyncPool.IsRunning() ? sBotAsyncPool.FormatDiagSummary() : std::string();
    sLog.outString(
        "[TravelPath] summary: calls=%llu avg=%.2fms max=%.2fms | direct=%llu nodeWalk=%llu nodeRide=%llu crossMap=%llu | fallbackHit=%llu fallbackFail=%llu nodeEmpty=%llu negCache=%llu longDetour=%llu%s%s",
        static_cast<unsigned long long>(calls),
        avgMs,
        maxMs,
        static_cast<unsigned long long>(g_travelPathDiag.directHit.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_travelPathDiag.nodeWalk.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_travelPathDiag.nodeRide.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_travelPathDiag.crossMap.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_travelPathDiag.fallbackHit.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_travelPathDiag.fallbackFail.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_travelPathDiag.nodeEmpty.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_travelPathDiag.negCacheHit.load(std::memory_order_relaxed)),
        static_cast<unsigned long long>(g_travelPathDiag.longDetour.load(std::memory_order_relaxed)),
        asyncSummary.empty() ? "" : " | ",
        asyncSummary.c_str());

    if (!force || (now - g_travelPathDiag.lastSummaryTime) >= static_cast<time_t>(sPlayerbotAIConfig.travelPathDiagInterval))
    {
        g_travelPathDiag.lastSummaryTime = now;
        g_travelPathDiag.detailInWindow.store(0, std::memory_order_relaxed);
    }
}

uint32 ai::TransportMode(PlayerbotAI* ai)
{
    if (ai)
    {
        Player* bot = ai->GetBot();

        if (bot)
        {
            uint32 stored = sRandomPlayerbotMgr.GetValue(bot, "transport_mode");

            if (stored)
                return stored - 1;
        }
    }

    return sPlayerbotAIConfig.transportTeleportType;
}

//TravelNodePath(float distance = 0.1f, float extraCost = 0, TravelNodePathType pathType = TravelNodePathType::walk, uint64 pathObject = 0, bool calculated = false, std::vector<uint8> maxLevelCreature = { 0,0,0 }, float swimDistance = 0)
std::string TravelNodePath::print()
{
    std::ostringstream out;
    out << std::fixed << std::setprecision(1);
    out << distance << "f,";
    out << extraCost << "f,";
    out << std::to_string(uint8(pathType)) << ",";
    out << pathObject << ",";
    out << (calculated ? "true" : "false") << ",";
    out << std::to_string(maxLevelCreature[0]) << "," << std::to_string(maxLevelCreature[1]) << "," << std::to_string(maxLevelCreature[2]) << ",";
    out << swimDistance << "f";

    return out.str().c_str();
}

//Gets the extra information needed to properly calculate the cost.
void TravelNodePath::calculateCost(bool distanceOnly)
{
    std::unordered_map<FactionTemplateEntry const*, bool> aReact, hReact;

    bool aFriend, hFriend;

    if (calculated)
        return;

    try
    {

        distance = 0.1f;
        maxLevelCreature = { 0,0,0 };
        swimDistance = 0;

        WorldPosition lastPoint = WorldPosition();
        for (auto& point : path)
        {
            if (!distanceOnly)
                for (auto& creaturePair : point.getCreaturesNear(50)) //Agro radius + 5
                {
                    CreatureData const cData = creaturePair->second;
                    CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(cData.id);

                    if (cInfo)
                    {
                        FactionTemplateEntry const* factionEntry = sFactionTemplateStore.LookupEntry(cInfo->Faction);

                        if (aReact.find(factionEntry) == aReact.end())
                            aReact.insert(std::make_pair(factionEntry, PlayerbotAI::friendToAlliance(factionEntry)));
                        aFriend = aReact.find(factionEntry)->second;

                        if (hReact.find(factionEntry) == hReact.end())
                            hReact.insert(std::make_pair(factionEntry, PlayerbotAI::friendToHorde(factionEntry)));
                        hFriend = hReact.find(factionEntry)->second;

                        if (maxLevelCreature[0] < cInfo->MaxLevel && !aFriend && !hFriend)
                            maxLevelCreature[0] = cInfo->MaxLevel;
                        if (maxLevelCreature[1] < cInfo->MaxLevel && aFriend && !hFriend)
                            maxLevelCreature[1] = cInfo->MaxLevel;
                        if (maxLevelCreature[2] < cInfo->MaxLevel && !aFriend && hFriend)
                            maxLevelCreature[2] = cInfo->MaxLevel;
                    }
                }

            if (lastPoint && point.getMapId() == lastPoint.getMapId())
            {
                if (!distanceOnly && (point.isVmapLoaded() && point.isInWater()) || (lastPoint.isVmapLoaded() && lastPoint.isInWater()))
                    swimDistance += point.distance(lastPoint);

                distance += point.distance(lastPoint);
            }

            lastPoint = point;
        }

        if (!distanceOnly)
            calculated = true;
    }
    catch (...)
    {
    }
}

//The cost to travel this path. 
float TravelNodePath::getCost(Unit* unit, uint32 cGold)
{
    float modifier = 1.0f; //Global modifier
    float timeCost = 0.1f;
    float runDistance = distance - swimDistance;
    float speed = 8.0f; //default run speed
    float swimSpeed = 4.0f; //default swim speed.

    Player* bot = dynamic_cast<Player*>(unit);
    if (bot)
    {
        if (path.size() && path.back().getMapId() == 530 && bot->GetLevel() < 58) //Outland
            return -1;

        if (path.size() && path.back().getMapId() == 571 && bot->GetLevel() < 68) //Northrend
            return -1;

        //Check if we can use this area trigger.
        if (getPathType() == TravelNodePathType::areaTrigger && pathObject)
        {
            if (sPlayerbotAIConfig.classicRaidMechanics && (pathObject == 1468 || pathObject == 3726))
            {
                if (Group const* grp = bot->GetGroup(); grp && grp->GetMembersCount() > 10)
                    return -1;
            }
#ifdef MANGOSBOT_ZERO
            if (pathObject == 2532 && (bot->GetTeam() != ALLIANCE || bot->GetHonorRankInfo().visualRank < ENTER_HALL_RANK))
                return -1;
            if (pathObject == 2527 && (bot->GetTeam() != HORDE || bot->GetHonorRankInfo().visualRank < ENTER_HALL_RANK))
                return -1;
#endif
            uint32 triggerId = getPathObject();
            AreaTriggerEntry const* atEntry = sAreaTriggerStore.LookupEntry(pathObject);
            AreaTrigger const* at = sObjectMgr.GetAreaTrigger(pathObject);
            if (atEntry && at && atEntry->mapid == bot->GetMapId())
            {
                Map* map = WorldPosition(atEntry->mapid, atEntry->box_x, atEntry->box_y, atEntry->box_z).getMap(bot->GetInstanceId());
                if (map)
                    if (at && at->conditionId && !sObjectMgr.IsConditionSatisfied(at->conditionId, bot, map, nullptr, CONDITION_FROM_AREATRIGGER_TELEPORT))
                        return -1;
            }
        }

        if (getPathType() == TravelNodePathType::staticPortal && pathObject)
        {
            uint32 goEntry = getPathObject();

            if (goEntry == 179879)
            {
                bool const hasOrbAccess = bot->GetQuestRewardStatus(7761) ||
                    (!bot->isRealPlayer() && sPlayerbotAIConfig.classicRaidMechanics && World::IsMapUnlockedByContentPhase(469));
                if (!hasOrbAccess)
                    return -1;
            }

            if (goEntry >= 181575 && goEntry <= 181578 &&
                bot->IsInWorld() && bot->GetMapId() == 533 && bot->GetMap())
            {
                if (InstanceData const* inst = bot->GetMap()->GetInstanceData())
                {
                    uint32 reqEnc = 0;
                    switch (goEntry)
                    {
                        case 181575: reqEnc = 2;  break; // TYPE_MAEXXNA
                        case 181576: reqEnc = 12; break; // TYPE_THADDIUS
                        case 181577: reqEnc = 5;  break; // TYPE_LOATHEB
                        case 181578: reqEnc = 8;  break; // TYPE_FOUR_HORSEMEN
                        default: break;
                    }
                    if (inst->GetData(reqEnc) != 3 /*DONE*/)
                        return -1;
                }
            }

            auto data = sGOStorage.LookupEntry<GameObjectInfo>(goEntry);

            if (!data)
                return -1;

            FactionTemplateEntry const* factionEntry = sFactionTemplateStore.LookupEntry(data->faction);

            if(factionEntry)
                if (PlayerbotAI::GetFactionReaction(factionEntry, bot->GetFactionTemplateEntry()) < REP_NEUTRAL)
                    return -1;
        }

        if (getPathType() == TravelNodePathType::flightPath && pathObject)
        {
            if (!bot->IsAlive())
                return -1;

            if (!path.empty())
            {
                if (path.front().getMapId() != path.back().getMapId())
                    return -1;

                MapEntry const* pathDestMap = sMapStore.LookupEntry(path.back().getMapId());
                if (!pathDestMap || pathDestMap->Instanceable())
                    return -1;
            }

            TaxiPathEntry const* taxiPath = sTaxiPathStore.LookupEntry(pathObject);
            bool const allowBootyBayBookFlight = sPlayerbotAIConfig.livingEconomyOverhaul &&
                taxiPath && (taxiPath->to == 18 || taxiPath->to == 19 || taxiPath->to == 80) && bot->GetLevel() >= 23;

            if (sPlayerbotAIConfig.safeTravelAndGraduation &&
                !allowBootyBayBookFlight &&
                bot->GetLevel() < DEFAULT_MAX_LEVEL)
            {
                int32 const maxFlightDelta = (bot->GetLevel() >= 35) ? 10 : 5;
                if (endAreaLevel > static_cast<int32>(bot->GetLevel()) + maxFlightDelta)
                    return -1;
            }

            if (taxiPath)
            {

                if (!bot->isTaxiCheater() && taxiPath->price > cGold)
                    return -1;

                if (!bot->isTaxiCheater() && !bot->m_taxi.IsTaximaskNodeKnown(taxiPath->to))
                    return -1;

                TaxiNodesEntry const* startTaxiNode = sTaxiNodesStore.LookupEntry(taxiPath->from);
                TaxiNodesEntry const* endTaxiNode = sTaxiNodesStore.LookupEntry(taxiPath->to);

                if (!startTaxiNode || !endTaxiNode || !startTaxiNode->MountCreatureID[bot->GetTeam() == ALLIANCE ? 1 : 0] || !endTaxiNode->MountCreatureID[bot->GetTeam() == ALLIANCE ? 1 : 0])
                    return -1;

                if (startTaxiNode->map_id != endTaxiNode->map_id)
                    return -1;

                MapEntry const* destMap = sMapStore.LookupEntry(endTaxiNode->map_id);
                if (!destMap || destMap->Instanceable())
                    return -1;
            }
            else
            {
                if (!PlayerbotAI::CanSpellClick(bot, pathObject)) //Click Spell flightpath.
                    return -1;
            }
        }

        speed = bot->GetSpeed(MOVE_RUN);
        swimSpeed = bot->GetSpeed(MOVE_SWIM);

        if (bot->HasSpell(1066))
            swimSpeed *= 1.5;

        uint32 level = bot->GetLevel();
        bool isAlliance = PlayerbotAI::friendToAlliance(bot->GetFactionTemplateEntry());

        int factionAnnoyance = 0;

        if (maxLevelCreature.size() > 0)
        {
            int effectiveMaxMob = static_cast<int>(maxLevelCreature[0]);
            if (sPlayerbotAIConfig.safeTravelAndGraduation && getPathType() == TravelNodePathType::walk)
            {
                uint8 const ownAreaTeam = isAlliance ? AREATEAM_ALLY : AREATEAM_HORDE;
                if (startAreaLevel > 0 && endAreaLevel > 0 &&
                    startAreaTeam == ownAreaTeam && endAreaTeam == ownAreaTeam)
                {
                    effectiveMaxMob = std::min<int>(effectiveMaxMob, std::max<int>(startAreaLevel, endAreaLevel) + 5);
                }
            }

            int mobAnnoyance = (effectiveMaxMob - static_cast<int>(level)) - 10; //Mobs 10 levels below do not bother us.

            if (maxLevelCreature.size() >= 3)
            {
                if (isAlliance)
                    factionAnnoyance = (static_cast<int>(maxLevelCreature[2]) - static_cast<int>(level)) - 10; //Opposite faction below 10 do not bother us.
                else
                    factionAnnoyance = (static_cast<int>(maxLevelCreature[1]) - static_cast<int>(level)) - 10;
            }

            if (mobAnnoyance > 0)
                modifier += 0.1f * mobAnnoyance;     //For each level the whole path takes 10% longer.
            if (factionAnnoyance > 0)
                modifier += 0.3f * factionAnnoyance; //For each level the whole path takes 30% longer.
        }

        if (sPlayerbotAIConfig.safeTravelAndGraduation &&
            getPathType() == TravelNodePathType::walk &&
            level < DEFAULT_MAX_LEVEL &&
            endAreaLevel > static_cast<int32>(level) + 10)
        {
            modifier += 0.5f * static_cast<float>(endAreaLevel - static_cast<int32>(level) - 10);
        }

        uint8 const enemyAreaTeam = isAlliance ? AREATEAM_HORDE : AREATEAM_ALLY;
        if (sPlayerbotAIConfig.avoidOppositeFactionHomeZones &&
            getPathType() == TravelNodePathType::walk &&
            level < 45 &&
            (startAreaTeam == enemyAreaTeam || endAreaTeam == enemyAreaTeam))
        {
            modifier += 8.0f;
        }
    }
    else if (getPathType() == TravelNodePathType::flightPath)
        return -1;


    if (getPathType() != TravelNodePathType::walk)
        timeCost = extraCost * modifier;
    else
        timeCost = (runDistance / speed + swimDistance / swimSpeed) * modifier;

    return timeCost;
}

TravelPathRequest TravelPathRequest::FromPlayer(Player* bot, const WorldPosition& start, const WorldPosition& end)
{
    TravelPathRequest req;
    req.startPos = start;
    req.endPos = end;
    if (!bot)
        return req;

    req.botGuidLow = bot->GetObjectGuid().GetCounter();
    req.botLevel = bot->GetLevel();
    req.groupSize = bot->GetGroup() ? bot->GetGroup()->GetMembersCount() : 1;
#ifdef MANGOSBOT_ZERO
    req.honorVisualRank = bot->GetHonorRankInfo().visualRank;
#endif
    req.hasBwlOrbAccess = bot->GetQuestRewardStatus(7761) ||
        (!bot->isRealPlayer() && sPlayerbotAIConfig.classicRaidMechanics && World::IsMapUnlockedByContentPhase(469));
    if (bot->IsInWorld() && bot->GetMapId() == 533 && bot->GetMap())
    {
        if (InstanceData const* inst = bot->GetMap()->GetInstanceData())
        {
            if (inst->GetData(2 /*TYPE_MAEXXNA*/) == 3 /*DONE*/)        req.naxxWingPortalsDoneMask |= (1u << 0);
            if (inst->GetData(12 /*TYPE_THADDIUS*/) == 3 /*DONE*/)      req.naxxWingPortalsDoneMask |= (1u << 1);
            if (inst->GetData(5 /*TYPE_LOATHEB*/) == 3 /*DONE*/)        req.naxxWingPortalsDoneMask |= (1u << 2);
            if (inst->GetData(8 /*TYPE_FOUR_HORSEMEN*/) == 3 /*DONE*/)  req.naxxWingPortalsDoneMask |= (1u << 3);
        }
    }
    req.factionTemplate = bot->GetFactionTemplateEntry();
    req.team = bot->GetTeam();
    req.isTaxiCheater = bot->isTaxiCheater();
    req.isAlive = bot->IsAlive();
    req.isInCombat = bot->IsInCombat();
    req.isAlliance = req.factionTemplate ? PlayerbotAI::friendToAlliance(req.factionTemplate) : true;
    req.runSpeed = bot->GetSpeed(MOVE_RUN);
    req.swimSpeed = bot->GetSpeed(MOVE_SWIM) * (bot->HasSpell(1066) ? 1.5f : 1.0f);
    req.taxi = bot->m_taxi;

    if (PlayerbotAI* ai = bot->GetPlayerbotAI())
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        if (ai->HasCheat(BotCheatMask::gold))
            req.currentGold = 10000000;
        else
        {
            req.currentGold = 9999999;
            for (ObjectGuid guid : AI_VALUE(std::list<ObjectGuid>, "group members"))
            {
                Player* player = sObjectMgr.GetPlayer(guid);
                if (!player)
                    continue;
                if (!ai->IsGroupLeader() && player != bot)
                    continue;
                if (!ai->IsSafe(player))
                {
                    req.currentGold = 0;
                    continue;
                }
                if (!player->GetPlayerbotAI())
                    continue;
                req.currentGold = std::min(req.currentGold, PAI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::travel));
            }
        }

        if (req.isAlive && AI_VALUE2(bool, "action useful", "hearthstone"))
        {
            req.canHearthstone = true;
            req.homeBind = AI_VALUE(WorldPosition, "home bind");
            req.deathCount = AI_VALUE(uint32, "death count");
        }

        if (req.isAlive && !req.isInCombat)
        {
            static const uint32 teleSpells[] = { 3561, 3562, 3563, 3565, 3566, 3567, 18960 };
            for (uint32 spellId : teleSpells)
            {
                if (!bot->HasSpell(spellId))
                    continue;
                if (!sServerFacade.IsSpellReady(bot, spellId))
                    continue;
                if (!sSpellMgr.GetSpellTargetPosition(spellId))
                    continue;
                if (AI_VALUE2(uint32, "has reagents for", spellId) == 0)
                    continue;
                req.readyTeleSpells.push_back(spellId);
            }
        }
    }
    else
    {
        req.currentGold = bot->GetMoney();
    }

    return req;
}

float TravelNodePath::getCostSnapshot(const TravelPathRequest& req, uint32 cGold) const
{
    float modifier = 1.0f;
    float timeCost = 0.1f;
    float runDistance = distance - swimDistance;
    float speed = req.runSpeed > 0.0f ? req.runSpeed : 8.0f;
    float swimSpeed = req.swimSpeed > 0.0f ? req.swimSpeed : 4.0f;

    if (req.botGuidLow)
    {
        if (!path.empty() && path.back().getMapId() == 530 && req.botLevel < 58)
            return -1;

        if (!path.empty() && path.back().getMapId() == 571 && req.botLevel < 68)
            return -1;

        if (pathType == TravelNodePathType::areaTrigger && pathObject)
        {
            if (sPlayerbotAIConfig.classicRaidMechanics && req.groupSize > 10 &&
                (pathObject == 1468 || pathObject == 3726))
                return -1;
#ifdef MANGOSBOT_ZERO
            if (pathObject == 2532 && (req.team != ALLIANCE || req.honorVisualRank < ENTER_HALL_RANK))
                return -1;
            if (pathObject == 2527 && (req.team != HORDE || req.honorVisualRank < ENTER_HALL_RANK))
                return -1;
#endif
            AreaTriggerEntry const* atEntry = sAreaTriggerStore.LookupEntry(pathObject);
            AreaTrigger const* at = sObjectMgr.GetAreaTrigger(pathObject);
            if (atEntry && at && atEntry->mapid == req.startPos.getMapId())
            {
                if (at->conditionId != 0)
                    return -1;
            }
        }

        if (pathType == TravelNodePathType::staticPortal && pathObject)
        {
            if (pathObject == 179879 && !req.hasBwlOrbAccess)
                return -1;

            if (pathObject >= 181575 && pathObject <= 181578 && req.startPos.getMapId() == 533)
            {
                uint8 const bit = static_cast<uint8>(1u << (pathObject - 181575));
                if ((req.naxxWingPortalsDoneMask & bit) == 0)
                    return -1;
            }

            auto data = sGOStorage.LookupEntry<GameObjectInfo>(pathObject);
            if (!data)
                return -1;

            FactionTemplateEntry const* factionEntry = sFactionTemplateStore.LookupEntry(data->faction);
            if (factionEntry && req.factionTemplate)
                if (PlayerbotAI::GetFactionReaction(factionEntry, req.factionTemplate) < REP_NEUTRAL)
                    return -1;
        }

        if (pathType == TravelNodePathType::flightPath && pathObject)
        {
            if (!req.isAlive)
                return -1;

            if (!path.empty())
            {
                if (path.front().getMapId() != path.back().getMapId())
                    return -1;

                MapEntry const* pathDestMap = sMapStore.LookupEntry(path.back().getMapId());
                if (!pathDestMap || pathDestMap->Instanceable())
                    return -1;
            }

            TaxiPathEntry const* taxiPath = sTaxiPathStore.LookupEntry(pathObject);
            if (!taxiPath)
                return -1;

            bool const allowBootyBayBookFlight = sPlayerbotAIConfig.livingEconomyOverhaul &&
                (taxiPath->to == 18 || taxiPath->to == 19 || taxiPath->to == 80) && req.botLevel >= 23;

            if (sPlayerbotAIConfig.safeTravelAndGraduation &&
                !allowBootyBayBookFlight &&
                req.botLevel < DEFAULT_MAX_LEVEL)
            {
                int32 const maxFlightDelta = (req.botLevel >= 35) ? 10 : 5;
                if (endAreaLevel > static_cast<int32>(req.botLevel) + maxFlightDelta)
                    return -1;
            }

            if (!req.isTaxiCheater && taxiPath->price > cGold)
                return -1;

            if (!req.isTaxiCheater && !req.taxi.IsTaximaskNodeKnown(taxiPath->to))
                return -1;

            TaxiNodesEntry const* startTaxiNode = sTaxiNodesStore.LookupEntry(taxiPath->from);
            TaxiNodesEntry const* endTaxiNode = sTaxiNodesStore.LookupEntry(taxiPath->to);
            uint32 mountIdx = (req.team == ALLIANCE) ? 1u : 0u;
            if (!startTaxiNode || !endTaxiNode || !startTaxiNode->MountCreatureID[mountIdx] || !endTaxiNode->MountCreatureID[mountIdx])
                return -1;

            if (startTaxiNode->map_id != endTaxiNode->map_id)
                return -1;

            MapEntry const* destMap = sMapStore.LookupEntry(endTaxiNode->map_id);
            if (!destMap || destMap->Instanceable())
                return -1;
        }

        if (!maxLevelCreature.empty())
        {
            int effectiveMaxMob = static_cast<int>(maxLevelCreature[0]);
            if (sPlayerbotAIConfig.safeTravelAndGraduation && pathType == TravelNodePathType::walk)
            {
                uint8 const ownAreaTeam = req.isAlliance ? AREATEAM_ALLY : AREATEAM_HORDE;
                if (startAreaLevel > 0 && endAreaLevel > 0 &&
                    startAreaTeam == ownAreaTeam && endAreaTeam == ownAreaTeam)
                {
                    effectiveMaxMob = std::min<int>(effectiveMaxMob, std::max<int>(startAreaLevel, endAreaLevel) + 5);
                }
            }

            int mobAnnoyance = (effectiveMaxMob - int(req.botLevel)) - 10;
            int factionAnnoyance = 0;
            if (maxLevelCreature.size() >= 3)
            {
                factionAnnoyance = req.isAlliance
                    ? (int(maxLevelCreature[2]) - int(req.botLevel)) - 10
                    : (int(maxLevelCreature[1]) - int(req.botLevel)) - 10;
            }

            if (mobAnnoyance > 0)
                modifier += 0.1f * mobAnnoyance;
            if (factionAnnoyance > 0)
                modifier += 0.3f * factionAnnoyance;
        }

        if (sPlayerbotAIConfig.safeTravelAndGraduation &&
            pathType == TravelNodePathType::walk &&
            req.botLevel < DEFAULT_MAX_LEVEL &&
            endAreaLevel > static_cast<int32>(req.botLevel) + 10)
        {
            modifier += 0.5f * static_cast<float>(endAreaLevel - static_cast<int32>(req.botLevel) - 10);
        }

        uint8 const enemyAreaTeam = req.isAlliance ? AREATEAM_HORDE : AREATEAM_ALLY;
        if (sPlayerbotAIConfig.avoidOppositeFactionHomeZones &&
            pathType == TravelNodePathType::walk &&
            req.botLevel < 45 &&
            (startAreaTeam == enemyAreaTeam || endAreaTeam == enemyAreaTeam))
        {
            modifier += 8.0f;
        }
    }
    else if (pathType == TravelNodePathType::flightPath)
    {
        return -1;
    }

    if (pathType != TravelNodePathType::walk)
        timeCost = extraCost * modifier;
    else
        timeCost = (runDistance / speed + swimDistance / swimSpeed) * modifier;

    return timeCost;
}

uint32 TravelNodePath::getPrice()
{
    if (getPathType() != TravelNodePathType::flightPath)
        return 0;

    if (!pathObject)
        return 0;

    TaxiPathEntry const* taxiPath = sTaxiPathStore.LookupEntry(pathObject);

    if (!taxiPath)
        return 0;

    return taxiPath->price;
}


uint32 TravelNode::getAreaTriggerId()
{
    for (auto link : *getLinks())
    {
        if (link.second->getPathType() != TravelNodePathType::areaTrigger)
            continue;

        AreaTriggerEntry const* atEntry = sAreaTriggerStore.LookupEntry(link.second->getPathObject());
        if (!atEntry)
            continue;

        WorldPosition inPos = WorldPosition(atEntry->mapid, atEntry->x, atEntry->y, atEntry->z - 4.0f, 0);

        if (*getPosition() == inPos)
            return link.second->getPathObject();
    }

    return 0;
}

bool TravelNode::isAreaTriggerTarget(uint32 areaTriggerId)
{
    for (uint32 i = 0; i < sAreaTriggerStore.GetNumRows(); i++)
    {
        if (areaTriggerId && areaTriggerId != i)
            continue;

        AreaTriggerEntry const* atEntry = sAreaTriggerStore.LookupEntry(i);
        if (!atEntry)
            continue;

        AreaTrigger const* at = sObjectMgr.GetAreaTrigger(i);
        if (!at)
            continue;

        WorldPosition outPos = WorldPosition(at->target_mapId, at->target_X, at->target_Y, at->target_Z, at->target_Orientation);

        if (*getPosition() == outPos)
            return true;
    }

    return false;
}

//Creates or appends the path from one node to another. Returns if the path.
TravelNodePath* TravelNode::buildPath(TravelNode* endNode, Unit* bot, bool postProcess)
{
    if (getMapId() != endNode->getMapId())
        return nullptr;

    TravelNodePath* returnNodePath;

    returnNodePath = getPathTo(endNode);                    

    if (returnNodePath->getComplete())                      
        return returnNodePath;

    std::vector<WorldPosition> path = returnNodePath->getPath();

    WorldPosition startPos = *getPosition();     
    WorldPosition endPos = *endNode->getPosition();

    if (path.empty())
        path = { startPos };                      

    path = endPos.getPathFromPath(path, bot);     
    bool canPath = endPos.isPathTo(path);         

    //Cheat a little for walk -> portal/transport.
    if (!canPath && !isTransport() && !getAreaTriggerId() && (endNode->getAreaTriggerId() || endNode->isTransport()))
    {
        if (endPos.isPathTo(path, 20.0f))
        {
            if(path.back().distance(endPos) > 1.0f)
                path.push_back((endPos+path.back())*0.5f);
            path.push_back(endPos);
            canPath = true;
        }
    }

    if (canPath && path.size() == 2 && this->getDistance(endNode) > 5.0f) //Very small path probably bad pathfinder or flying. Stop using it.
        canPath = false;

    if (canPath && path.size() > 2) //Do not allow the path to slope too much at the end (pathfinder cheating)
    {
        WorldPosition firstPos = path.front();
        WorldPosition secondPos = path[1];

        float vDist = fabs(firstPos.getZ() - secondPos.getZ());
        float hDist = firstPos.fDist(secondPos);

        if (vDist > 10 && (hDist == 0 || vDist / hDist > 2))
            canPath = false;
        else
        {
            WorldPosition firstPos = path.back();
            WorldPosition secondPos = path[path.size() - 2];

            float vDist = fabs(firstPos.getZ() - secondPos.getZ());
            float hDist = firstPos.fDist(secondPos);

            if (vDist > 10 && (hDist == 0 || vDist / hDist > 2))
                canPath = false;
        }
    }

    returnNodePath->setPath(path);
    returnNodePath->setComplete(canPath);

    TravelNodePath* backNodePath; //Get/Build the reverse path.

    if (!endNode->hasPathTo(this))
        backNodePath = endNode->buildPath(this, bot, postProcess);
    else
        backNodePath = endNode->getPathTo(this);

    if (!canPath)
    {
        std::vector<WorldPosition> backPath = backNodePath->getPath();

        if (backPath.size())
        {
            if (backNodePath->getComplete()) //Reverse works so use that.
            {
                //MANGOS_ASSERT(startPos.isPathTo(backPath));
                std::reverse(backPath.begin(), backPath.end());
                path = backPath;
                canPath = backNodePath->getComplete();
            }
            else  if (path.back().distance(backPath.back()) < 5.0f) //Both paths are nearly touching. Make a jump.
            {
                std::reverse(backPath.begin(), backPath.end());
                path.insert(path.end(), backPath.begin(), backPath.end());
                canPath = true;
            }
        }
    }
   
    returnNodePath->setPath(path);
    returnNodePath->setComplete(canPath);

    if (canPath && !hasLinkTo(endNode))
        setLinkTo(endNode);

    if (!returnNodePath->getCalculated())
    {
        returnNodePath->calculateCost(!postProcess);
    }

    return returnNodePath;
}


//Generic routine to remove references to nodes. 
void TravelNode::removeLinkTo(TravelNode* node, bool removePaths) {

    if (node) //Unlink this specific node
    {
        if (removePaths)
            paths.erase(node);

        links.erase(node);
        routes.erase(node);
    }
    else { //Remove all references to this node.        
        for (auto& node : sTravelNodeMap.getNodes())
        {
            if (node->hasPathTo(this))
                node->removeLinkTo(this, removePaths);
        }
        links.clear();
        paths.clear();
        routes.clear();
    }
}

std::vector<TravelNode*> TravelNode::getNodeMap(bool importantOnly, std::vector<TravelNode*> ignoreNodes, bool mapOnly)
{
    std::vector<TravelNode*> openList;
    std::vector<TravelNode*> closeList;

    openList.push_back(this);

    uint32 i = 0;

    while (i < openList.size())
    {
        TravelNode* currentNode = openList[i];

        i++;

        if (!importantOnly || currentNode->isImportant())
            closeList.push_back(currentNode);

        for (auto& nextPath : *currentNode->getLinks())
        {
            TravelNode* nextNode = nextPath.first;

            if (mapOnly && nextNode->getMapId() != getMapId())
                continue;

            if (std::find(openList.begin(), openList.end(), nextNode) != openList.end())
                continue;

            if (!ignoreNodes.empty() && std::find(ignoreNodes.begin(), ignoreNodes.end(), nextNode) != ignoreNodes.end())
                continue;

            openList.push_back(nextNode);
        }
    }

    return closeList;
}

bool TravelNode::isUselessLink(TravelNode* farNode)
{
    if (getPathTo(farNode)->getPathType() != TravelNodePathType::walk)
        return false;

    float farLength;
    TravelNodePath* farPath = nullptr;
    if (hasLinkTo(farNode))
    {
        farPath = getPathTo(farNode);
        farLength = farPath->getDistance();

        if (uint32 areaTriggerId = getAreaTriggerId()) //If area triggers are linked to a nearby exit remove all other links.
        {
            bool farIsTarget = farNode->isAreaTriggerTarget();

            for (auto& link : *getLinks())
            {
                TravelNode* nearNode = link.first;

                if (farNode == nearNode)
                    continue;

                if (farNode->getMapId() != nearNode->getMapId())
                    continue;

                WorldPosition nearPos = *nearNode->getPosition();
                float nearLength = link.second->getDistance();

                if (!farIsTarget && nearNode->isAreaTriggerTarget() && nearLength < 20.0f)
                    return true;
            }
        }
    }
    else
        farLength = getDistance(farNode);

    for (auto& link : *getLinks())
    {
        TravelNode* nearNode = link.first;
        WorldPosition nearPos = *nearNode->getPosition();
        float nearLength = link.second->getDistance();

        if (farNode == nearNode)
            continue;

        if (farNode->hasLinkTo(this) && !nearNode->hasLinkTo(this))
            continue;

        if (nearNode->getAreaTriggerId()) //This node might get removed later, can not use it as a faster route.
            continue;

        if (nearNode->hasLinkTo(farNode))
        {
            //Is it quicker to go past second node to reach first node instead of going directly?
            if (nearLength + nearNode->linkDistanceTo(farNode) < farLength * 1.1)
                return true;

            //Does the path come across the nearby node.
            if (farPath)
                if (nearPos.closestSq(farPath->getPath()).distance(nearPos) < INTERACTION_DISTANCE)
                    return true;
        }
        else
        {
            if (!nearNode->hasRouteTo(farNode, true))
                continue;

            if (nearNode->getAreaTriggerId()) //This node might get removed later, can not use it as a faster route.
                continue;

            TravelNodeRoute route = sTravelNodeMap.getRoute(nearNode, farNode, nullptr);

            if (route.isEmpty())
                continue;

            if (route.hasNode(this))
                continue;

            //Is it quicker to go past second (and multiple) nodes to reach the first node instead of going directly?
            if (nearLength + route.getTotalDistance() < farLength * 1.1)
                return true;
        }
    }

    return false;
}

bool TravelNode::cropUselessLinks()
{
    bool hasRemoved = false;

    for (auto& firstLink : *getPaths())
    {
        TravelNode* farNode = firstLink.first;
        if (this->hasLinkTo(farNode) && this->isUselessLink(farNode))
        {
            this->removeLinkTo(farNode, false);
            farNode->removeLinkTo(this, false);
            hasRemoved = true;

            if (sPlayerbotAIConfig.hasLog("crop.csv"))
            {
                std::ostringstream out;
                out << getName() << ",";
                out << farNode->getName() << ",";
                WorldPosition().printWKT({ *getPosition(),*farNode->getPosition() },out,1);
                out << std::fixed;

                sPlayerbotAIConfig.logRaw("crop.csv", out.str());
            }
        }
        if (farNode->hasLinkTo(this) && farNode->isUselessLink(this))
        {
            farNode->removeLinkTo(this, false);
            this->removeLinkTo(farNode, false);
            hasRemoved = true;

            if (sPlayerbotAIConfig.hasLog("crop.csv"))
            {
                std::ostringstream out;
                out << getName() << ",";
                out << farNode->getName() << ",";
                WorldPosition().printWKT({ *getPosition(),*farNode->getPosition() }, out,1);
                out << std::fixed;

                sPlayerbotAIConfig.logRaw("crop.csv", out.str());
            }
        }
    }

    return hasRemoved;

    /*

    //vector<std::pair<TravelNode*, TravelNode*>> toRemove;
    for (auto& firstLink : getLinks())
    {


        TravelNode* firstNode = firstLink.first;
        float firstLength = firstLink.second.getDistance();
        for (auto& secondLink : getLinks())
        {
            TravelNode* secondNode = secondLink.first;
            float secondLength = secondLink.second.getDistance();

            if (firstNode == secondNode)
                continue;

            if (std::find(toRemove.begin(), toRemove.end(), [firstNode, secondNode](std::pair<TravelNode*, TravelNode*> pair) {return pair.first == firstNode || pair.first == secondNode;}) != toRemove.end())
                continue;

            if (firstNode->hasLinkTo(secondNode))
            {
                //Is it quicker to go past first node to reach second node instead of going directly?
                if (firstLength + firstNode->linkLengthTo(secondNode) < secondLength * 1.1)
                {
                    if (secondNode->hasLinkTo(this) && !firstNode->hasLinkTo(this))
                        continue;

                    toRemove.push_back(make_pair(this, secondNode));
                }
            }
            else
            {
                TravelNodeRoute route = sTravelNodeMap.getRoute(firstNode, secondNode, false);

                if (route.isEmpty())
                    continue;

                if (route.hasNode(this))
                    continue;

                //Is it quicker to go past first (and multiple) nodes to reach the second node instead of going directly?
                if (firstLength + route.getLength() < secondLength * 1.1)
                {
                    if (secondNode->hasLinkTo(this) && !firstNode->hasLinkTo(this))
                        continue;

                    toRemove.push_back(make_pair(this, secondNode));
                }
            }
        }

        //Reverse cleanup. This is needed when we add a node in an existing map.
        if (firstNode->hasLinkTo(this))
        {
            firstLength = firstNode->getPathTo(this)->getDistance();

            for (auto& secondLink : firstNode->getLinks())
            {
                TravelNode* secondNode = secondLink.first;
                float secondLength = secondLink.second.getDistance();

                if (this == secondNode)
                    continue;

                if (std::find(toRemove.begin(), toRemove.end(), [firstNode, secondNode](std::pair<TravelNode*, TravelNode*> pair) {return pair.first == firstNode || pair.first == secondNode; }) != toRemove.end())
                    continue;

                if (firstNode->hasLinkTo(secondNode))
                {
                    //Is it quicker to go past first node to reach second node instead of going directly?
                    if (firstLength + firstNode->linkLengthTo(secondNode) < secondLength * 1.1)
                    {
                        if (secondNode->hasLinkTo(this) && !firstNode->hasLinkTo(this))
                            continue;

                        toRemove.push_back(make_pair(this, secondNode));
                    }
                }
                else
                {
                    TravelNodeRoute route = sTravelNodeMap.getRoute(firstNode, secondNode, false);

                    if (route.isEmpty())
                        continue;

                    if (route.hasNode(this))
                        continue;

                    //Is it quicker to go past first (and multiple) nodes to reach the second node instead of going directly?
                    if (firstLength + route.getLength() < secondLength * 1.1)
                    {
                        if (secondNode->hasLinkTo(this) && !firstNode->hasLinkTo(this))
                            continue;

                        toRemove.push_back(make_pair(this, secondNode));
                    }
                }
            }
        }

    }

    for (auto& nodePair : toRemove)
        nodePair.first->unlinkNode(nodePair.second, false);
        */
}

bool TravelNode::isEqual(TravelNode* compareNode)
{
    if (!hasLinkTo(compareNode))
        return false;

    if (!compareNode->hasLinkTo(this))
        return false;

    for (auto& node : sTravelNodeMap.getNodes())
    {
        if (node == this || node == compareNode)
            continue;

        if (node->hasLinkTo(this) != node->hasLinkTo(compareNode))
            return false;

        if (hasLinkTo(node) != compareNode->hasLinkTo(node))
            return false;
    }

    return true;
}

void TravelNode::print(bool printFailed)
{
    WorldPosition* startPosition = getPosition();

    uint32 mapSize = getNodeMap(true).size();

    std::ostringstream out;
    std::string name = getName();
    name.erase(remove(name.begin(), name.end(), '\"'), name.end());
    out << name.c_str() << ",";
    out << std::fixed << std::setprecision(2);
    point.printWKT(out);
    out << getZ() << ",";
    out << getO() << ",";
    out << (isImportant() ? 1 : 0) << ",";
    out << mapSize;

    sPlayerbotAIConfig.logRaw("travelNodes.csv", out.str());

    std::vector<WorldPosition> ppath;

    for (auto& endNode : sTravelNodeMap.getNodes())
    {
        if (endNode == this)
            continue;

        if (!hasPathTo(endNode))
            continue;

        TravelNodePath* path = getPathTo(endNode);

        if (!hasLinkTo(endNode) && urand(0, 20) && !printFailed)
            continue;

        ppath = path->getPath();

        if (ppath.size() < 2 && hasLinkTo(endNode))
        {
            ppath.push_back(point);
            ppath.push_back(*endNode->getPosition());
        }

        if (ppath.size() > 1)
        {
            std::ostringstream out;

            uint32 pathType = 1;
            if (!hasLinkTo(endNode) && !path->getComplete())
                pathType = 0;
            else if (path->getPathType() == TravelNodePathType::transport)
                pathType = 2;
            else if (path->getPathType() == TravelNodePathType::areaTrigger && getMapId() == endNode->getMapId())
                pathType = 3;
            else if (path->getPathType() == TravelNodePathType::areaTrigger)
                pathType = 4;
            else if (path->getPathType() == TravelNodePathType::flightPath)
                pathType = 5;
            else if (!hasLinkTo(endNode))
                pathType = 6;
            else if (path->getPathType() == TravelNodePathType::staticPortal)
                pathType = 7;

            out << pathType << ",";
            out << std::fixed << std::setprecision(2);
            point.printWKT(ppath, out, 1);
            out << path->getPathObject() << ",";
            out << path->getDistance() << ",";
            out << path->getCost() << ",";
            out << (path->getComplete() ? 0 : 1) << ",";
            out << std::to_string(path->getMaxLevelCreature()[0])<< ",";
            out << std::to_string(path->getMaxLevelCreature()[1]) << ",";
            out << std::to_string(path->getMaxLevelCreature()[2]) << ",";

            name = getName();
            name.erase(remove(name.begin(), name.end(), '\"'), name.end());
            out << name.c_str() << ",";

            name = endNode->getName();
            name.erase(remove(name.begin(), name.end(), '\"'), name.end());
            out << name.c_str();

            sPlayerbotAIConfig.logRaw("travelPaths.csv", out.str());
        }
    }
}

bool TravelPath::cutTo(size_t index, bool including)
{
    if (index >= fullPath.size())
        return false;

    size_t cutIndex = including ? index + 1 : index;
    if (cutIndex > fullPath.size())
        cutIndex = fullPath.size();

    auto cutIt = fullPath.begin() + cutIndex;

    if (cutIt != fullPath.begin() && cutIt != fullPath.end())
        if (std::prev(cutIt)->type == PathNodeType::NODE_FLIGHTPATH)
            MANGOS_ASSERT(cutIt->type != PathNodeType::NODE_FLIGHTPATH || cutIt->entry != std::prev(cutIt)->entry);

    fullPath.erase(fullPath.begin(), cutIt);
    return true;
}

bool TravelPath::cutTo(PathNodePoint point, bool including)
{
    auto it = std::find(fullPath.begin(), fullPath.end(), point);

    if (it == fullPath.end())
        return false;

    return cutTo(it - fullPath.begin(), including);
}

bool TravelPath::findRideNode(size_t from, size_t& index, bool leadingTransportOnly)
{
    for (size_t i = from; i < fullPath.size(); i++)
    {
        if (leadingTransportOnly && fullPath[i].type != PathNodeType::NODE_TRANSPORT)
            return false;

        if (fullPath[i].type == PathNodeType::NODE_TRANSPORT && fullPath[i].entry)
        {
            index = i;
            return true;
        }
    }

    return false;
}

namespace
{
    size_t RideLimit(std::vector<PathNodePoint>& path, const WorldPosition& startPos)
    {
        size_t board = path.size();

        for (size_t i = 0; i < path.size(); i++)
        {
            if (path[i].type == PathNodeType::NODE_TRANSPORT && path[i].entry)
            {
                board = i;
                break;
            }
        }

        if (board == path.size())
            return path.size();

        size_t exit = board;

        while (exit + 1 < path.size() && path[exit + 1].type == PathNodeType::NODE_TRANSPORT)
            exit++;

        const WorldPosition& boardStop = path[board].point;
        const WorldPosition& exitStop = path[exit].point;

        if (boardStop.getMapId() != startPos.getMapId())
            return path.size();

        if (exitStop.getMapId() == startPos.getMapId() && exitStop.distance(startPos) < boardStop.distance(startPos))
            return path.size();

        return board + 1;
    }
}

//Attempts to move ahead of the path.
void TravelPath::makeShortCut(WorldPosition startPos, float maxDist, Unit* bot)
{
    if (getPath().empty())
        return;

    float maxDistSq = maxDist * maxDist;
    float minDist = -1;
    float totalDist = fullPath.begin()->point.sqDistance(startPos);
    std::vector<PathNodePoint> newPath;
    WorldPosition firstNode;
    const size_t rideLimit = RideLimit(fullPath, startPos);
    size_t index = 0;

    for (auto& p : fullPath) //cycle over the full path
    {
        if (index++ >= rideLimit)
        {
            newPath.push_back(p);
            continue;
        }

        //if (p.point.getMapId() != startPos.getMapId())
        //    continue;

        if (p.point.getMapId() == startPos.getMapId() && p.isWalkable())
        {
            float const dz = std::fabs(p.point.getZ() - startPos.getZ());
            float curDist = p.point.sqDistance(startPos);

            if (&p != &fullPath.front())
                totalDist += p.point.sqDistance(std::prev(&p)->point);

            if (dz <= 6.0f && curDist < sPlayerbotAIConfig.tooCloseDistance * sPlayerbotAIConfig.tooCloseDistance) //We are on the path. This is a good starting point
            {
                minDist = curDist;
                totalDist = curDist;
                newPath.clear();
            }

            if (p.type != PathNodeType::NODE_PREPATH && dz <= 6.0f) //Only look at the part after the first node, in the same map, and on the same vertical floor/tier.
            {
                if (!firstNode)
                    firstNode = p.point;

                if (minDist == -1 || curDist < minDist || (curDist < maxDistSq && curDist < totalDist / 2)) //Start building from the last closest point or a point that is close but far on the path.
                {
                    minDist = curDist;
                    totalDist = curDist;
                    newPath.clear();
                }
            }
        }

        newPath.push_back(p);
    }

    if (newPath.empty() || minDist > maxDistSq || newPath.front().point.getMapId() != startPos.getMapId()) //New path doesn't work. Just use full path.
    {
        return;
    }

    WorldPosition beginPos = newPath.begin()->point;

    //The old path seems to be the best.
    if (newPath.front() == fullPath.front() || beginPos.distance(firstNode) < sPlayerbotAIConfig.tooCloseDistance)
        return;

    //We are (nearly) on the new path. Just follow the rest.
    if (beginPos.distance(startPos) < sPlayerbotAIConfig.tooCloseDistance)
    {
        fullPath = newPath;
        return;
    }

    std::vector<WorldPosition> toPath = startPos.getPathTo(beginPos, bot);

    //We can not reach the new begin position. Follow the complete path.
    if (!beginPos.isPathTo(toPath))
        return;

    //Move to the new path and continue.
    fullPath.clear();
    addPath(toPath);
    addPath(newPath);

    return;
}

bool TravelPath::shouldMoveToNextPoint(WorldPosition startPos, std::vector<PathNodePoint>::iterator beg, std::vector<PathNodePoint>::iterator ed, std::vector<PathNodePoint>::iterator p, float& moveDist, float maxDist)
{
    if (p == ed) //We are the end. Stop now.
        return false;

    auto nextP = std::next(p);

    // Fix assertion fail due to nextP to be invalidate
    if (nextP == ed) //We are the end. Stop now.
        return false;

    //We are moving to a area trigger node and want to move to the next teleport node.
    if (p->type == PathNodeType::NODE_AREA_TRIGGER && nextP->type == PathNodeType::NODE_AREA_TRIGGER && p->entry == nextP->entry)
    {
        return false; //Move to teleport and activate area trigger.
    }

    //We are moving to a area trigger node and want to move to the next teleport node.
    if (p->type == PathNodeType::NODE_STATIC_PORTAL && nextP->type == PathNodeType::NODE_STATIC_PORTAL && p->entry == nextP->entry)
    {
        return false; //Move to teleport and activate area trigger.
    }

    //We are using a hearthstone.
    if (p->type == PathNodeType::NODE_TELEPORT && nextP->type == PathNodeType::NODE_TELEPORT && p->entry == nextP->entry)
    {
        return false; //Use the teleport
    }

    //We are almost at a transport node. Move to the node before this.   
    if (nextP->type == PathNodeType::NODE_TRANSPORT && nextP->entry)
    {
        return false;
    }
    
    //We are moving to a transport node.
    if (p->type == PathNodeType::NODE_TRANSPORT && p->entry)
    {
        if (nextP->type != PathNodeType::NODE_TRANSPORT && nextP->point.getMapId() == startPos.getMapId() && p != beg && std::prev(p)->type != PathNodeType::NODE_TRANSPORT) //We are not using the transport. Skip it.
            return true;

        return false; //Teleport to exit of transport.
    }

    //We are moving to a flightpath and want to fly.
    if (p->type == PathNodeType::NODE_FLIGHTPATH && nextP->type == PathNodeType::NODE_FLIGHTPATH)
    {
        return false;
    }

    if (p->point.getMapId() != startPos.getMapId() || nextP->point.getMapId() != startPos.getMapId())
    {
        return false;
    }

    float nextMove = p->point.distance(nextP->point);

    if ((moveDist + nextMove > maxDist || startPos.distance(nextP->point) > maxDist) && moveDist > 0)
    {
        return false;
    }

    moveDist += nextMove;

    return true;
}

//Next position to move to
std::vector<PathNodePoint>::iterator TravelPath::getNextPoint(WorldPosition startPos, float maxDist, bool onTransport)
{
    float minDist = FLT_MAX;
    auto startP = fullPath.begin();
    bool foundOnMap = false;

    if (!onTransport)
    {
        auto limitP = fullPath.begin() + RideLimit(fullPath, startPos);

        //Get the closest point on the path to start from.
        for (auto p = startP; p != limitP; p++)
        {
            if (p->point.getMapId() != startPos.getMapId())
                continue;

            float const dz = std::fabs(p->point.getZ() - startPos.getZ());
            float curDist = p->point.distance(startPos) + (dz > 6.0f ? dz * 4.0f : 0.0f);

            if (!p->isWalkable() && !(p == fullPath.begin() && p->type == PathNodeType::NODE_TRANSPORT && curDist < INTERACTION_DISTANCE * 3))
                continue;

            if (curDist < minDist)
            {
                minDist = curDist;
                startP = p;
                foundOnMap = true;
            }
        }
    }

    if (startP == fullPath.end() || (!onTransport && !foundOnMap && startP->type != PathNodeType::NODE_TELEPORT && startP->point.getMapId() != startPos.getMapId()))
        return fullPath.end();

    float moveDist = startP->point.distance(startPos);

    //Move as far as we are allowed
    for (auto p = startP; p != fullPath.end(); p++)
    {
        if (shouldMoveToNextPoint(startPos, fullPath.begin(), fullPath.end(), p, moveDist, maxDist))
            continue;

        startP = p;

        break;
    }

    if (startP == fullPath.end() || !startP->isWalkable())
        return startP;

    auto nextP = std::next(startP);

    if (nextP == fullPath.end())
        return startP;

    //If startPos is between startP and nextP we want to move to NextP instead.
    float project = startPos.projectOnSegment(startP->point, nextP->point);
    if (project > 0.0f && project < 1.0f)
        return nextP;

    return startP;
}

bool TravelPath::UpcommingSpecialMovement(WorldPosition startPos, float maxDist, bool onTransport, PlayerbotAI* ai)
{
    if (getPath().empty())
        return false;

    auto startP = getNextPoint(startPos, maxDist, onTransport);
    if (startP == fullPath.end())
        return false;

    auto prevP = startP, nextP = startP;
    if (startP != fullPath.begin())
        prevP = std::prev(prevP);
    if (std::next(nextP) != fullPath.end())
        nextP = std::next(nextP);

    //We are moving towards a teleport. Move to portal an activate area trigger
    if (startP->type == PathNodeType::NODE_AREA_TRIGGER)
    {
        if (startP->entry) //For area triggers we need to be close enough to trigger it's activation.
        {
            AreaTriggerEntry const* atEntry = sAreaTriggerStore.LookupEntry(startP->entry);
            if (!atEntry)
                return false;

            AreaTrigger const* at = sObjectMgr.GetAreaTrigger(startP->entry);
            if (!at)
                return false;

            if(!IsPointInAreaTriggerZone(atEntry, startPos.getMapId(), startPos.getX(), startPos.getY(), startPos.getZ(), 0.5f))
                return false;
        }

        cutTo(*startP, false);

        return true;
    }

    //We are moving towards a static portal. Move to portal and use it.
    if (startP->type == PathNodeType::NODE_STATIC_PORTAL && startPos.distance(startP->point) < INTERACTION_DISTANCE)
    {
        cutTo(*startP, false);

        return true;
    }

    //We are using a hearthstone
    if (nextP->type == PathNodeType::NODE_TELEPORT)
    {
        cutTo(*nextP, false);
        return true;
    }

    //We are moving towards a flight path. Move to flight master and activate flight path.
    if (startP->type == PathNodeType::NODE_FLIGHTPATH && startPos.distance(startP->point) < INTERACTION_DISTANCE)
    {
        cutTo(*startP, false);
        return true;
    }

    //Walk on / teleport to transport.
    if (TransportMode(ai) < 2 && startP->type == PathNodeType::NODE_TRANSPORT)
    {
        const size_t startIndex = startP - fullPath.begin();
        const size_t prevIndex = prevP - fullPath.begin();

        uint32 entry = startP->entry;
        if (!entry) //Started on a dock connector: the ride is the first node with a real entry.
        {
            size_t rideIndex = 0;
            if (findRideNode(startIndex, rideIndex, true))
                entry = fullPath[rideIndex].entry;
        }

        if (!onTransport) 
        {
            cutTo(prevIndex, false); //Previous point = dock, startP = where transport will stop.
            return true;
        }

        size_t lastRideIndex = startIndex;

        for (size_t i = startIndex; i < fullPath.size(); i++) //Move along the transport path to the end of the boat ride.
        {
            if (i != startIndex && fullPath[i].type == PathNodeType::NODE_TRANSPORT && !fullPath[i].entry)
            {
                // makeDockNode's connector starts at the boat stop and ends on shore.
                cutTo(i, false);
                return true;
            }
            if (fullPath[i].type != PathNodeType::NODE_TRANSPORT || (fullPath[i].entry && fullPath[i].entry != entry))
            {
                cutTo(lastRideIndex, false); //Keep the last transport stop followed by the destination dock.
                return true;
            }

            lastRideIndex = i; //Last node of the ride seen so far; the cut above keeps it.
        }
    }
        
    //Teleport to end of transport.
    if (TransportMode(ai) == 2 && (startP->type == PathNodeType::NODE_TRANSPORT || nextP->type == PathNodeType::NODE_TRANSPORT))
    {
        size_t firstTransportIdx = (startP->type == PathNodeType::NODE_TRANSPORT)
            ? static_cast<size_t>(startP - fullPath.begin())
            : static_cast<size_t>(nextP - fullPath.begin());

        // Walk back across leading entry-0 dock connectors (e.g., Undervatorentryentry -> Undervatorentry -> Undervator)
        // so boarding arrival matches where ClipPath stops (!isWalkable()).
        while (firstTransportIdx > 0 && fullPath[firstTransportIdx - 1].type == PathNodeType::NODE_TRANSPORT)
            --firstTransportIdx;

        const size_t boardAnchorIdx = firstTransportIdx > 0 ? firstTransportIdx - 1 : 0;

        // First ride point (entry != 0) within this contiguous transport block.
        size_t rideStartIdx = firstTransportIdx;
        while (rideStartIdx + 1 < fullPath.size() &&
               fullPath[rideStartIdx].type == PathNodeType::NODE_TRANSPORT &&
               !fullPath[rideStartIdx].entry &&
               fullPath[rideStartIdx + 1].type == PathNodeType::NODE_TRANSPORT)
        {
            ++rideStartIdx;
        }

        // Require 3D proximity to the entry anchor or leading dock-connector lobby (never triggers from wrong floor).
        const float maxBoardDistSq = INTERACTION_DISTANCE * INTERACTION_DISTANCE;
        bool atBoardZone = false;
        for (size_t i = boardAnchorIdx; i <= rideStartIdx && i < fullPath.size(); ++i)
        {
            if (fullPath[i].point.getMapId() == startPos.getMapId() &&
                fullPath[i].point.sqDistance(startPos) <= maxBoardDistSq)
            {
                atBoardZone = true;
                break;
            }
        }

        if (!atBoardZone)
            return false; // Walk to boardAnchorIdx / firstTransportIdx first.

        // Advance past the entire contiguous NODE_TRANSPORT run (including trailing entry-0 exit connectors).
        size_t exitIdx = firstTransportIdx + 1;
        while (exitIdx < fullPath.size() && fullPath[exitIdx].type == PathNodeType::NODE_TRANSPORT)
            ++exitIdx;

        if (exitIdx < fullPath.size())
        {
            cutTo(exitIdx - 1, false); // front() = last NODE_TRANSPORT, [1] = first post-transport walkable point
            return true;
        }

        if (fullPath.size() >= 2)
        {
            cutTo(fullPath.size() - 2, false); // Destination is at the far transport dock
            return true;
        }
    }    

    return false;
}

void TravelPath::ClipPath(PlayerbotAI* ai, Unit* mover, bool ignoreEnemyTargets)
{
    auto startP = getNextPoint(mover, 0.0f, false);

    if (startP == fullPath.end())
    {
        fullPath.clear();
        return;
    }

    cutTo(*startP, false);

    if (fullPath.empty() || fullPath.begin()->point.getMapId() != mover->GetMapId())
    {
        fullPath.clear();
        return;
    }

    AiObjectContext* context = ai->GetAiObjectContext();
    bool const inDungeon = mover && mover->GetMap() && mover->GetMap()->IsDungeon();
    std::list<ObjectGuid> targets;
    if (!ai->IsStateActive(BotState::BOT_STATE_COMBAT) && !ai->GetBot()->IsDead() && !ignoreEnemyTargets)
        targets = AI_VALUE_LAZY(std::list<ObjectGuid>, inDungeon ? "possible targets" : "possible attack targets");

    std::list<HazardPosition> hazards = AI_VALUE(std::list<HazardPosition>, "hazards");

    bool approachesPortal = false;
    if (!inDungeon)
    {
        size_t scanned = 0;
        for (auto it = fullPath.begin(); it != fullPath.end() && scanned < 160; ++it, ++scanned)
        {
            if (it->point.getMapId() != mover->GetMapId())
                break;
            if (it->type == PathNodeType::NODE_AREA_TRIGGER || it->type == PathNodeType::NODE_STATIC_PORTAL)
            {
                approachesPortal = true;
                break;
            }
        }
    }

    float const maxLegDist = inDungeon
        ? std::min(sPlayerbotAIConfig.reactDistance, 25.0f)
        : (approachesPortal ? std::min(sPlayerbotAIConfig.reactDistance, 30.0f) : sPlayerbotAIConfig.reactDistance);
    WorldPosition const legStart = fullPath.begin()->point;
    float cumPathDist = 0.0f;

    auto endP = fullPath.end();
    auto prevP = fullPath.begin();

    for (auto p = fullPath.begin(); p != fullPath.end(); p++)
    {
        if (p->point.getMapId() != mover->GetMapId())
        {
            endP = prevP;
            break;
        }

        bool const isVerticalDrop =
            prevP->point.sqDistance2d(p->point) <= 400.0f &&
            prevP->point.getZ() > p->point.getZ() &&
            (prevP->point.getZ() - p->point.getZ()) <= 55.0f;
        if (!isVerticalDrop && p->point.sqDistance(prevP->point) > 900.0f)
        {
            endP = prevP;
            break;
        }

        if (p != fullPath.begin())
            cumPathDist += prevP->point.distance(p->point);

        for (auto& targetGuid : targets)
        {
            if (!targetGuid.IsCreature())
                continue;

            Unit* unit = ai->GetUnit(targetGuid);
            if (!unit || unit->IsDead())
                continue;

            if (unit->GetLevel() > mover->GetLevel() + 5)
                continue;

            float const maxMobDeltaZ = inDungeon ? 8.0f : 10.0f;
            if (fabs(unit->GetPositionZ() - p->point.getZ()) >= maxMobDeltaZ)
                continue;

            float range = unit->GetAttackDistance(mover);
            if (inDungeon)
                range = std::max(range + 6.0f, 18.0f);

            if (WorldPosition(unit).sqDistance(p->point) > range * range)
                continue;

            if (!unit->CanAttackOnSight(mover) || !unit->IsWithinLOSInMap(mover))
                continue;

            endP = inDungeon ? prevP : p;
            break;
        }

        if (endP != fullPath.end())
            break;

        for (const HazardPosition& hazard : hazards)
        {
            const WorldPosition& hazardPosition = hazard.first;
            const float hazardRange = hazard.second;
            const float distance = p->point.sqDistance(hazardPosition);
            if (distance <= hazardRange * hazardRange)
            {

                endP = p;
                break;
            }
        }

        if (endP != fullPath.end())
            break;

        if (!p->isWalkable())
        {
            endP = p;
        }
        else if (cumPathDist > maxLegDist)
        {
            endP = (prevP != fullPath.begin()) ? prevP : p;
        }
        else if (cumPathDist > (inDungeon ? 8.0f : 12.0f) &&
            std::fabs(p->point.getZ() - legStart.getZ()) > (inDungeon ? 6.5f : (approachesPortal ? 9.0f : 10.0f)))
        {
            endP = (prevP != fullPath.begin()) ? prevP : p;
        }
        else if (cumPathDist > (inDungeon ? 10.0f : 18.0f) &&
            legStart.distance(p->point) < cumPathDist * 0.78f)
        {
            endP = (prevP != fullPath.begin()) ? prevP : p;
        }


        if (endP != fullPath.end())
            break;



        prevP = p;
    }

    if (endP == fullPath.end())
        return;

    fullPath.erase(std::next(endP), fullPath.end());
}

std::ostringstream TravelPath::print()
{
    std::ostringstream out;

    out << sPlayerbotAIConfig.GetTimestampStr();
    out << "+00," << "1,";
    out << std::fixed;

    WorldPosition().printWKT(getPointPath(), out, 1);

    return out;
}

float TravelNodeRoute::getTotalDistance()
{
    if (nodes.size() < 2)
        return 0.0f;

    float totalLength = 0;
    for (size_t i = 0; i + 1 < nodes.size(); i++)
    {
        if (nodes[i]->hasPathTo(nodes[i + 1]))
            totalLength += nodes[i]->linkDistanceTo(nodes[i + 1]);
    }

    return totalLength;
}

float TravelNodeRoute::getTotalCost(Unit* unit, uint32 cGold)
{
    if (nodes.size() < 2)
        return 0.0f;

    float totalCost = 0.0f;

    for (size_t i = 0; i + 1 < nodes.size(); i++)
    {
        if (!nodes[i]->hasPathTo(nodes[i + 1]))
            return -1.0f;

        float linkCost = nodes[i]->getPathTo(nodes[i + 1])->getCost(unit, cGold);

        if (linkCost < 0.0f)
            return -1.0f;

        cGold -= nodes[i]->getPathTo(nodes[i + 1])->getPrice();
        totalCost += linkCost;
    }

    return totalCost;
}

float TravelNodeRoute::getTotalCostSnapshot(const TravelPathRequest& req, uint32 cGold) const
{
    if (nodes.size() < 2)
        return 0.0f;

    float totalCost = 0.0f;
    for (size_t i = 0; i + 1 < nodes.size(); i++)
    {
        if (!nodes[i]->hasPathTo(nodes[i + 1]))
            return -1.0f;

        TravelNodePath* link = nodes[i]->getPathTo(nodes[i + 1]);
        float linkCost = link->getCostSnapshot(req, cGold);
        if (linkCost < 0.0f)
            return -1.0f;

        cGold -= link->getPrice();
        totalCost += linkCost;
    }

    return totalCost;
}

TravelPath TravelNodeRoute::buildPathSnapshot(std::vector<WorldPosition> pathToStart, std::vector<WorldPosition> pathToEnd) const
{
    TravelPath travelPath;

    if (!pathToStart.empty())
        travelPath.addPath(pathToStart, PathNodeType::NODE_PREPATH);

    TravelNode* prevNode = nullptr;
    for (TravelNode* node : nodes)
    {
        if (prevNode)
        {
            TravelNodePath* nodePath = prevNode->hasPathTo(node) ? prevNode->getPathTo(node) : nullptr;
            std::vector<WorldPosition> fallbackWalk;
            bool hasFallbackWalk = false;

            if (!nodePath || !nodePath->getComplete())
            {
                if (!prevNode->isTransport() && prevNode->getMapId() == node->getMapId())
                {
                    fallbackWalk = node->getPosition()->getPathFromPath({ *prevNode->getPosition() }, nullptr);
                    hasFallbackWalk = node->getPosition()->isPathTo(fallbackWalk);
                }
            }

            if (hasFallbackWalk)
            {
                if (fallbackWalk.size() > 1 && node != nodes.back())
                    fallbackWalk.pop_back();
                travelPath.addPath(fallbackWalk, PathNodeType::NODE_PATH);
            }
            else if (!nodePath || !nodePath->getComplete())
            {
                travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_NODE);
            }
            else if (nodePath->getPathType() == TravelNodePathType::areaTrigger)
            {
                travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_AREA_TRIGGER, nodePath->getPathObject());
                travelPath.addPoint(*node->getPosition(), PathNodeType::NODE_AREA_TRIGGER, nodePath->getPathObject());
            }
            else if (nodePath->getPathType() == TravelNodePathType::staticPortal)
            {
                travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_STATIC_PORTAL, nodePath->getPathObject());
                travelPath.addPoint(*node->getPosition(), PathNodeType::NODE_STATIC_PORTAL, nodePath->getPathObject());
            }
            else if (nodePath->getPathType() == TravelNodePathType::transport)
            {
                std::vector<WorldPosition> transPath = nodePath->getPath();
                if (transPath.size() >= 2)
                    travelPath.addPath(transPath, PathNodeType::NODE_TRANSPORT, nodePath->getPathObject());
                else
                {
                    travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_TRANSPORT, nodePath->getPathObject());
                    travelPath.addPoint(*node->getPosition(), PathNodeType::NODE_TRANSPORT, nodePath->getPathObject());
                }
            }
            else if (nodePath->getPathType() == TravelNodePathType::flightPath)
            {
                travelPath.addPath(nodePath->getPath(), PathNodeType::NODE_FLIGHTPATH, nodePath->getPathObject());
            }
            else if (nodePath->getPathType() == TravelNodePathType::teleportSpell)
            {
                travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_TELEPORT, nodePath->getPathObject());
                travelPath.addPoint(*node->getPosition(), PathNodeType::NODE_TELEPORT, nodePath->getPathObject());
            }
            else
            {
                std::vector<WorldPosition> path = nodePath->getPath();

                if (path.size() > 1 && node != nodes.back())
                    path.pop_back();

                if (path.size() > 1 && prevNode->isPortal() && nodePath->getPathType() != TravelNodePathType::areaTrigger)
                    path.erase(path.begin());

                if (path.size() > 1 && prevNode->isTransport() && nodePath->getPathType() != TravelNodePathType::transport)
                    path.erase(path.begin());

                travelPath.addPath(path, PathNodeType::NODE_PATH);
            }
        }
        prevNode = node;
    }

    if (!pathToEnd.empty())
        travelPath.addPath(pathToEnd, PathNodeType::NODE_PATH);

    return travelPath;
}

TravelPath TravelNodeRoute::buildPath(std::vector<WorldPosition> pathToStart, std::vector<WorldPosition> pathToEnd, Unit* bot)
{
    TravelPath travelPath;

    Unit* botForPath = bot;

    if (!pathToStart.empty()) //From start position to start of path.
    {
        travelPath.addPath(pathToStart, PathNodeType::NODE_PREPATH);
    }

    TravelNode* prevNode = nullptr;
    for (auto& node : nodes)
    {
        if (prevNode)
        {
            TravelNodePath* nodePath = nullptr;
            if (prevNode->hasPathTo(node))  //Get the path to the next node if it exists.
                nodePath = prevNode->getPathTo(node);

            if (!nodePath || !nodePath->getComplete()) //Build the path to the next node if it doesn't exist.
            {
                if (!prevNode->isTransport())
                    nodePath = prevNode->buildPath(node, botForPath);
                else //For transports we have no proper path since the node is in air/water. Instead we build a reverse path and follow that.
                {
                    node->buildPath(prevNode, botForPath); //Reverse build to get proper path.
                    nodePath = prevNode->getPathTo(node);
                }
            }

            TravelNodePath returnNodePath;

            if (!nodePath || !nodePath->getComplete()) //It looks like we can't properly path to our node. Make a temporary reverse path and see if that works instead.
            {
                returnNodePath = *node->buildPath(prevNode, botForPath); //Build reverse path and save it to a temporary variable.
                std::vector<WorldPosition> path = returnNodePath.getPath();
                reverse(path.begin(), path.end()); //Reverse the path 
                returnNodePath.setPath(path);
                nodePath = &returnNodePath;
            }

            if (!nodePath || !nodePath->getComplete()) //If we can not build a path just try to move to the node.
            {
                travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_NODE);
            }
            else if (nodePath->getPathType() == TravelNodePathType::areaTrigger) //Teleport to next node.
            {
                travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_AREA_TRIGGER, nodePath->getPathObject()); //Entry point
                travelPath.addPoint(*node->getPosition(), PathNodeType::NODE_AREA_TRIGGER, nodePath->getPathObject());     //Exit point
            }
            else if (nodePath->getPathType() == TravelNodePathType::staticPortal) //Teleport to next node.
            {
                travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_STATIC_PORTAL, nodePath->getPathObject()); //Entry point
                travelPath.addPoint(*node->getPosition(), PathNodeType::NODE_STATIC_PORTAL, nodePath->getPathObject());     //Exit point
            }
            else if (nodePath->getPathType() == TravelNodePathType::transport) //Move onto transport
            {
                std::vector<WorldPosition> transPath = nodePath->getPath();
                if (transPath.size() >= 2)
                    travelPath.addPath(transPath, PathNodeType::NODE_TRANSPORT, nodePath->getPathObject());
                else
                {
                    travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_TRANSPORT, nodePath->getPathObject());
                    travelPath.addPoint(*node->getPosition(), PathNodeType::NODE_TRANSPORT, nodePath->getPathObject());
                }
            }
            else if (nodePath->getPathType() == TravelNodePathType::flightPath) //Use the flightpath
            {
                travelPath.addPath(nodePath->getPath(), PathNodeType::NODE_FLIGHTPATH, nodePath->getPathObject());
                //travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_FLIGHTPATH, nodePath->getPathObject()); //Departure point
                //travelPath.addPoint(*node->getPosition(), PathNodeType::NODE_FLIGHTPATH, nodePath->getPathObject());     //Arrival point        
            }
            else if (nodePath->getPathType() == TravelNodePathType::teleportSpell)
            {
                travelPath.addPoint(*prevNode->getPosition(), PathNodeType::NODE_TELEPORT, nodePath->getPathObject());
                travelPath.addPoint(*node->getPosition(), PathNodeType::NODE_TELEPORT, nodePath->getPathObject());
            }
            else
            {
                std::vector<WorldPosition> path = nodePath->getPath();

                if (path.size() > 1 && node != nodes.back()) //Remove the last point since that will also be the start of the next path.
                    path.pop_back();

                if (path.size() > 1 && prevNode->isPortal() && nodePath->getPathType() != TravelNodePathType::areaTrigger) //Do not move to the area trigger if we don't plan to take the portal.
                    path.erase(path.begin());

                if (path.size() > 1 && prevNode->isTransport() && nodePath->getPathType() != TravelNodePathType::transport) //Do not move to the transport if we aren't going to take it.
                    path.erase(path.begin());

                travelPath.addPath(path, PathNodeType::NODE_PATH);
            }
        }
        prevNode = node;
    }

    if (!pathToEnd.empty())
    {
        travelPath.addPath(pathToEnd, PathNodeType::NODE_PATH);
    }

    return travelPath;
}

std::ostringstream TravelNodeRoute::print()
{
    std::ostringstream out;

    out << sPlayerbotAIConfig.GetTimestampStr();
    out << "+00" << ",0," << "\"LINESTRING(";

    for (auto& node : nodes)
    {
        out << std::fixed << node->getPosition()->getDisplayX() << " " << node->getPosition()->getDisplayY() << ",";
    }

    out << ")\"";

    return out;
}

TravelNodeMap::TravelNodeMap(TravelNodeMap* baseMap)
{
    TravelNode* newNode;

    baseMap->m_nMapMtx.lock_shared();

    for (auto& node : baseMap->getNodes())
    {
        addNode(*node->getPosition(), node->getName(), node->isImportant(), true, node->isTransport(), node->getTransportId());
    }

    for (auto& node : baseMap->getNodes())
    {
        newNode = getNode(node);

        for (auto& path : *node->getPaths())
        {
            TravelNode* endNode = getNode(path.first);

            newNode->setPathTo(endNode, path.second);
        }
    }

    baseMap->m_nMapMtx.unlock_shared();
}

TravelNode* TravelNodeMap::addNode(WorldPosition pos, std::string preferedName, bool isImportant, bool checkDuplicate, bool transport, uint32 transportId)
{
    TravelNode* newNode;

    if (checkDuplicate)
    {
        newNode = getNode(pos, nullptr, 5.0f);
        if (newNode)
            return newNode;
    }

    std::string finalName = preferedName;

    if (!isImportant)
    {
        std::regex last_num("[[:digit:]]+$");
        finalName = std::regex_replace(finalName, last_num, "");
        uint32 nameCount = 1;

        for (auto& node : getNodes(pos))
        {
            if (node->getName().find(preferedName + std::to_string(nameCount)) != std::string::npos)
                nameCount++;
        }

        if(nameCount)
            finalName += std::to_string(nameCount);
    }

    newNode = new TravelNode(pos, finalName, isImportant);

    m_nodes.push_back(newNode);
    m_map_nodes[pos.getMapId()].push_back(newNode);

    return newNode;
}

void TravelNodeMap::removeNode(TravelNode* node)
{
    node->removeLinkTo(NULL, true);

    uint32 mapId = node->getMapId();

    for (auto& tnode : m_map_nodes[mapId])
    {
        if (tnode == node)
        {
            delete tnode;
            tnode = nullptr;
        }
    }

    for (auto& tnode : m_nodes)
    {
        if (tnode == node)
        {
            tnode = nullptr;
        }
    }

    m_nodes.erase(std::remove(m_nodes.begin(), m_nodes.end(), nullptr), m_nodes.end());
    m_map_nodes[mapId].erase(std::remove(m_map_nodes[mapId].begin(), m_map_nodes[mapId].end(), nullptr), m_map_nodes[mapId].end());
}

void TravelNodeMap::fullLinkNode(TravelNode* startNode, Unit* bot)
{
    WorldPosition* startPosition = startNode->getPosition();
    std::vector<TravelNode*> linkNodes = getNodes(*startPosition);

    for (auto& endNode : linkNodes)
    {
        if (endNode == startNode)
            continue;

        if (startNode->hasLinkTo(endNode))
            continue;

        startNode->buildPath(endNode, bot);
        endNode->buildPath(startNode, bot);
    }

    startNode->setLinked(true);
}

std::vector<TravelNode*> TravelNodeMap::getNodes(WorldPosition pos, float range, uint32 transportEntry)
{
    std::vector<TravelNode*> retVec;
    auto mapNodes = m_map_nodes.find(pos.getMapId());
    if (mapNodes == m_map_nodes.end())
        return retVec;

    for (auto& node : mapNodes->second)
    {
        if (range >= 0 && node->getDistance(pos) > range)
            continue;

        if (transportEntry && node->getTransportId() != transportEntry)
            continue;

        retVec.push_back(node);
    }

    std::sort(retVec.begin(), retVec.end(), [pos](TravelNode* i, TravelNode* j) { return i->getPosition()->distance(pos) < j->getPosition()->distance(pos); });

    return retVec;
}

TravelNode* TravelNodeMap::getNode(WorldPosition pos, std::vector<WorldPosition>& ppath, Unit* bot, float range)
{
    if (bot && !bot->IsInWorld())
        return NULL;

    uint32 c = 0;

    std::vector<TravelNode*> nodes = sTravelNodeMap.getNodes(pos, range);
    for (auto& node : nodes)
    {
        if (!bot || pos.canPathTo(*node->getPosition(), bot))
            return node;

        c++;

        if (c > 5) //Max 5 attempts
            break;
    }

    return NULL;
}

TravelNodeRoute TravelNodeMap::getRoute(TravelNode* start, TravelNode* goal, Unit* unit)
{
    float unitSpeed = unit ? unit->GetSpeed(MOVE_RUN) : 7.0f;

    if (start == goal)
        return TravelNodeRoute();

    if (!start->hasRouteTo(goal) && start->getName() != "Bot Pos")
        return TravelNodeRoute();

    //Basic A* algoritm
    std::unordered_map<TravelNode*, TravelNodeStub> m_stubs;

    TravelNodeStub* startStub = &m_stubs.insert(std::make_pair(start, TravelNodeStub(start))).first->second;

    TravelNodeStub* currentNode, * childNode;

    float f, g, h;

    using OpenQueue = std::priority_queue<
        std::pair<float, TravelNodeStub*>,
        std::vector<std::pair<float, TravelNodeStub*>>,
        std::greater<std::pair<float, TravelNodeStub*>>>;
    OpenQueue open;

    std::vector<TravelNode*> portNodes;

    Player* bot = dynamic_cast<Player*>(unit);
    if (bot)
    {
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (ai)
        {
            AiObjectContext* context = ai->GetAiObjectContext();

            if (ai->HasCheat(BotCheatMask::gold))
                startStub->currentGold = 10000000;
            else {
                startStub->currentGold = 9999999;
                for (ObjectGuid guid : AI_VALUE(std::list<ObjectGuid>, "group members"))
                {
                    Player* player = sObjectMgr.GetPlayer(guid);

                    if (!player)
                        continue;

                    if (!ai->IsGroupLeader() && player != bot)
                        continue;

                    if (!ai->IsSafe(player))
                    {
                        startStub->currentGold = 0;
                        continue;
                    }

                    if (!player->GetPlayerbotAI())
                        continue;

                    startStub->currentGold = std::min(startStub->currentGold, PAI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::travel));
                }
            }

            if (AI_VALUE2(bool, "action useful", "hearthstone") && bot->IsAlive())
            {
                TravelNode* homeNode = sTravelNodeMap.getNode(AI_VALUE(WorldPosition, "home bind"), nullptr, 50.0f);
                if (homeNode)
                {
                    float const homeDist = homeNode->fDist(goal);
                    if (homeDist != FLT_MAX)
                    {
                        PortalNode* portNode = new PortalNode(start);
                        portNode->SetPortal(start, homeNode, 8690);

                        childNode = &m_stubs.insert(std::make_pair(portNode, TravelNodeStub(portNode))).first->second;
                        childNode->currentGold = startStub->currentGold;

                        uint32 const deathCount = AI_VALUE(uint32, "death count");
                        uint32 const hsMinutes = (deathCount < 10u) ? (10u - deathCount) : 0u;
                        childNode->m_g = static_cast<float>(std::max<uint32>(2u, hsMinutes * MINUTE)); //If we can walk there in 10 minutes, walk instead.
                        childNode->m_h = homeDist / unitSpeed;
                        childNode->m_f = childNode->m_g + childNode->m_h;

                        open.emplace(childNode->m_f, childNode);
                        childNode->open = true;
                        portNodes.push_back(portNode);
                    }
                }
            }
        }
        else
            startStub->currentGold = bot->GetMoney();       

        std::vector<uint32> teleSpells = { 3561,3562,3563,3565,3566,3567,18960 };

        for (auto spellId : teleSpells)
        {
            if (!bot->IsAlive())
                continue;

            if (bot->IsInCombat())
                continue;

            if (!bot->HasSpell(spellId))
                continue;

            if (!sServerFacade.IsSpellReady(bot, spellId))
                continue;

            if (!sSpellMgr.GetSpellTargetPosition(spellId))
                continue;

            if (ai)
            {
                AiObjectContext* context = ai->GetAiObjectContext();
                if (AI_VALUE2(uint32, "has reagents for", spellId) == 0)
                    continue;
            }

            WorldPosition telePos(sSpellMgr.GetSpellTargetPosition(spellId));

            TravelNode* homeNode = sTravelNodeMap.getNode(telePos, nullptr, 10.0f);

            if (!homeNode)
                continue;

            float const teleDist = homeNode->fDist(goal);
            if (teleDist == FLT_MAX)
                continue;

            PortalNode* portNode = new PortalNode(start);
            portNode->SetPortal(start, homeNode, spellId);

            childNode = &m_stubs.insert(std::make_pair(portNode, TravelNodeStub(portNode))).first->second;
            childNode->currentGold = startStub->currentGold;

            childNode->m_g = MINUTE; //If we can walk there in a minute. Walk instead.
            childNode->m_h = teleDist / unitSpeed;
            childNode->m_f = childNode->m_g + childNode->m_h;

            open.emplace(childNode->m_f, childNode);
            childNode->open = true;
            portNodes.push_back(portNode);
        }
    }

    if (open.empty() && !start->hasRouteTo(goal))
    {
        for (auto node : portNodes) delete node;
        return TravelNodeRoute();
    }

    open.emplace(startStub->m_f, startStub);
    startStub->open = true;

    while (!open.empty())
    {
        auto [poppedF, poppedNode] = open.top();
        open.pop();
        currentNode = poppedNode;

        if (currentNode->close || poppedF > currentNode->m_f + 1e-4f)
            continue;

        currentNode->open = false;
        currentNode->close = true;

        if (currentNode->dataNode == goal)
        {
            TravelNodeStub* parent = currentNode->parent;

            std::vector<TravelNode*> path;

            path.push_back(currentNode->dataNode);

            while (parent != nullptr)
            {
                path.push_back(parent->dataNode);
                parent = parent->parent;
            }

            std::reverse(path.begin(), path.end());

            return TravelNodeRoute(path, portNodes);
        }

        for (const auto& link : *currentNode->dataNode->getLinks())// for each successor n' of n
        {
            TravelNode* linkNode = link.first;

            float linkCost = link.second->getCost(unit, currentNode->currentGold);

            if (linkCost <= 0)
                continue;

            childNode = &m_stubs.insert(std::make_pair(linkNode, TravelNodeStub(linkNode))).first->second;

            g = currentNode->m_g + linkCost; // stance from start + distance between the two nodes
            if ((childNode->open || childNode->close) && childNode->m_g <= g) // n' is already in opend or closed with a lower cost g(n')
                continue; // consider next successor
            float distance = childNode->dataNode->fDist(goal);

            if (distance == FLT_MAX)
                continue;

            h = distance / unitSpeed;
            f = g + h; // compute f(n')
            childNode->m_f = f;
            childNode->m_g = g;
            childNode->m_h = h;
            childNode->parent = currentNode;

            if (bot && !bot->isTaxiCheater())
                childNode->currentGold = currentNode->currentGold - link.second->getPrice();

            childNode->close = false;
            open.emplace(childNode->m_f, childNode);
            childNode->open = true;
        }
    }

    for (auto node : portNodes) delete node;

    return TravelNodeRoute();
}

TravelNodeRoute TravelNodeMap::getRoute(WorldPosition startPos, WorldPosition endPos, std::vector<WorldPosition>& startPath, std::vector<WorldPosition>& endPath, Unit* unit)
{
    if (m_nodes.empty())
        return TravelNodeRoute();

    uint32 transportEntry = 0;

    if (unit && unit->GetTransport())
        transportEntry = unit->GetTransport()->GetEntry();

    std::vector<WorldPosition> newStartPath;
    std::vector<TravelNode*> startNodes = getNodes(startPos, -1, transportEntry), endNodes = getNodes(endPos);

    if (startNodes.empty() || endNodes.empty())
        return TravelNodeRoute();    

    uint32 startNr = std::min(5, (int)startNodes.size());
    uint32 endNr = std::min(5, (int)endNodes.size());

    //Partial sort to get the closest 5 nodes at the begin of the array.        
    std::partial_sort(startNodes.begin(), startNodes.begin() + startNr, startNodes.end(), [startPos](TravelNode* i, TravelNode* j) {return i->getPosition()->sqDistance(startPos) < j->getPosition()->sqDistance(startPos); });
    startNodes.resize(startNr);
    std::partial_sort(endNodes.begin(), endNodes.begin() + endNr, endNodes.end(), [endPos](TravelNode* i, TravelNode* j) {return i->getPosition()->sqDistance(endPos) < j->getPosition()->sqDistance(endPos); });
    endNodes.resize(endNr);

    uint64 uid = urand(0, UINT32_MAX) * urand(0, UINT32_MAX);

    std::vector<TravelNode*> badStartNodes, badEndNodes;

    //Cycle over the combinations of these 5 nodes.
    float const unitSpeed = (unit && unit->GetSpeed(MOVE_RUN) > 1.0f) ? unit->GetSpeed(MOVE_RUN) : 8.0f;
    Player* botForCost = dynamic_cast<Player*>(unit);
    uint32 const botGold = botForCost ? botForCost->GetMoney() : 0u;

    for (auto& endNode : endNodes)
    {
        endPath.clear();
        TravelNodeRoute bestRoute;
        std::vector<WorldPosition> bestStartPath;
        float bestTotalScore = FLT_MAX;
        WorldPosition endNodePosition = *endNode->getPosition();

        for (auto& startNode : startNodes)
        {
            if (std::find(badStartNodes.begin(), badStartNodes.end(), startNode) != badStartNodes.end())
                continue;

            WorldPosition startNodePosition = *startNode->getPosition();

            float maxStartDistance = startNode->isTransport() ? 20.0f : 1.0f;

            TravelNodeRoute route = getRoute(startNode, endNode, unit);

            if (transportEntry)
                return route;

            if (route.isEmpty())
                continue;

            float routeCostSec = 0.0f;
            if (sPlayerbotAIConfig.intentLeaseAndMacroRoute)
            {
                routeCostSec = route.getTotalCost(unit, botGold);
                if (routeCostSec < 0.0f)
                    routeCostSec = route.getTotalDistance() / unitSpeed;

                float const dzLower = std::fabs(startNodePosition.getZ() - startPos.getZ());
                float const vertLowerSec = (dzLower > 8.0f) ? ((dzLower * 2.0f) / unitSpeed) : 0.0f;
                float const lowerBoundSec = (startPos.distance(startNodePosition) / unitSpeed) + vertLowerSec + routeCostSec;
                if (!bestRoute.isEmpty() && lowerBoundSec >= bestTotalScore)
                    continue;
            }

            if (endPath.empty())
            {
                if (endPos.mapid == startPos.mapid)
                {
                    float const endPathTol = endPos.isDungeon() ? 1.0f : 3.0f;
                    float const endPathZ = endPos.isDungeon() ? 2.0f : 4.0f;
                    endPath = endNodePosition.getPathTo(endPos, unit);

                    bool hasPath = endPos.isPathTo(endPath, endPathTol, endPathZ);

                    if (!hasPath)
                    {
                        WorldPosition surfaceNode = endNodePosition;
                        WorldPosition surfaceEnd = endPos;
                        if (surfaceNode.setAtWaterSurface() || surfaceEnd.setAtWaterSurface())
                        {
                            endPath = surfaceNode.getPathTo(surfaceEnd, unit);
                            hasPath = surfaceEnd.isPathTo(endPath, endPathTol, endPathZ);
                        }
                    }

                    if (!hasPath)
                    {
                        endPath.clear();
                        badEndNodes.push_back(endNode);
                        break;
                    }
                }
                else
                    endPath = {*endNode->getPosition(), endPos};
            }

            //Check if the bot can actually walk to this start position.
            newStartPath = startPath;

            bool hasPath = (startNodePosition.cropPathTo(newStartPath, maxStartDistance));

            if (!hasPath)
            {
                newStartPath = startPos.getPathTo(startNodePosition, unit);
                hasPath = startNodePosition.isPathTo(newStartPath, maxStartDistance);
            }

            if (!hasPath)
            {
                WorldPosition surfaceStart = startPos;
                WorldPosition surfaceNode = startNodePosition;
                if (surfaceStart.setAtWaterSurface() || surfaceNode.setAtWaterSurface())
                {
                    newStartPath = surfaceStart.getPathTo(surfaceNode, unit);
                    hasPath = surfaceNode.isPathTo(newStartPath, maxStartDistance);
                }
            }

            if (hasPath)
            {
                if (!sPlayerbotAIConfig.intentLeaseAndMacroRoute)
                {
                    startPath = newStartPath;

                    if (sPlayerbotAIConfig.hasLog("deadzone.csv"))
                    {
                        PathFindResult fromResult = testPathToLoop(startPos, startNodePosition, unit, uid, {startPos, startNodePosition}, "start");

                        PathFindResult toResult = testPathToLoop(endNodePosition, endPos, unit, uid, {endNodePosition, endPos}, "end");                

                        std::vector<WorldPosition> routePoints;
                        for (auto& p : route.getNodes())
                            routePoints.push_back(*p->getPosition());
                        testPathToLoop(startPos, endPos, unit, uid, routePoints, "route");
                    }

                    return route;
                }

                float const walkStartLen = (newStartPath.size() >= 2)
                    ? startPos.getPathLength(newStartPath)
                    : startPos.distance(startNodePosition);
                float const dz = std::fabs(startNodePosition.getZ() - startPos.getZ());
                float const vertPenaltySec = (dz > 8.0f) ? ((dz * 2.0f) / unitSpeed) : 0.0f;
                float const totalScoreSec = (walkStartLen / unitSpeed) + vertPenaltySec + routeCostSec;
                if (bestRoute.isEmpty() || totalScoreSec < bestTotalScore)
                {
                    bestTotalScore = totalScoreSec;
                    bestStartPath = newStartPath;
                    bestRoute = std::move(route);
                }
                continue;
            }           

            badStartNodes.push_back(startNode);
        }

        if (!bestRoute.isEmpty())
        {
            startPath = std::move(bestStartPath);

            if (sPlayerbotAIConfig.hasLog("deadzone.csv"))
            {
                WorldPosition const bestStartPos = *bestRoute.getNodes().front()->getPosition();
                PathFindResult fromResult = testPathToLoop(startPos, bestStartPos, unit, uid, {startPos, bestStartPos}, "start");
                PathFindResult toResult = testPathToLoop(endNodePosition, endPos, unit, uid, {endNodePosition, endPos}, "end");
                std::vector<WorldPosition> routePoints;
                for (auto& p : bestRoute.getNodes())
                    routePoints.push_back(*p->getPosition());
                testPathToLoop(startPos, endPos, unit, uid, routePoints, "route");
            }

            return bestRoute;
        }
    }

    
    if (sPlayerbotAIConfig.hasLog("deadzone.csv"))
    {
        for (auto& startNode : badStartNodes)
        {
            PathFindResult result = testPathToLoop(startPos ,* startNode->getPosition(), unit, uid, {}, "start");
        }
        for (auto& endNode : badEndNodes)
        {
            PathFindResult result = testPathToLoop(*endNode->getPosition() , endPos, unit, uid, {}, "end");
        }
    }

    Player* bot = dynamic_cast<Player*>(unit);
    if (bot)
    {
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        AiObjectContext* context = ai ? ai->GetAiObjectContext() : nullptr;
        if (context && AI_VALUE2(bool, "action useful", "hearthstone"))
        {
            startPath.clear();
            TravelNode* botNode = new TravelNode(startPos, "Bot Pos", false);
            botNode->setPoint(startPos);
            
            for (auto& endNode : endNodes)
            {
                TravelNodeRoute route = getRoute(botNode, endNode, bot);

                if (!route.isEmpty())
                {
                    route.addTempNodes({ botNode });
                    if (sPlayerbotAIConfig.hasLog("deadzone.csv"))
                    {
                        std::vector<WorldPosition> routePoints;
                        for (auto& p : route.getNodes())
                            routePoints.push_back(*p->getPosition());
                        testPathToLoop(startPos, endPos, unit, uid, routePoints, "route");
                    }
                    return route;
                }
            }
            delete botNode;
        }
    }

    return TravelNodeRoute();
}

TravelPath TravelNodeMap::getFullPath(WorldPosition startPos, WorldPosition endPos, Unit* unit)
{
    const bool diagEnabled = sPlayerbotAIConfig.travelPathDiagInterval > 0;
    struct ScopedDiag
    {
        bool enabled;
        std::chrono::steady_clock::time_point startTime;
        explicit ScopedDiag(bool on)
            : enabled(on), startTime(on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{})
        {
        }
        ~ScopedDiag()
        {
            if (!enabled)
                return;
            const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - startTime).count();
            g_travelPathDiag.RecordDuration(us > 0 ? static_cast<uint64_t>(us) : 0);
            TravelNodeMap::LogPathDiagSummary(false);
        }
    } scopedDiag(diagEnabled);

    TravelPath movePath;
    std::vector<WorldPosition> beginPath, endPath;

    const bool sameMap = (startPos.getMapId() == endPos.getMapId());
    const bool useNegCache = (sameMap && !sTravelNodeMap.gethasToGen() && !(unit && unit->GetTransport()));
    const FailedPathKey negCacheKey = useNegCache ? FailedPathCache::MakeKey(startPos, endPos, unit) : FailedPathKey{};
    if (useNegCache && g_failedPathCache.IsCachedFailure(negCacheKey))
    {
        if (diagEnabled)
            g_travelPathDiag.negCacheHit.fetch_add(1, std::memory_order_relaxed);
        return movePath;
    }

    const float straightDist = sameMap ? startPos.distance(endPos) : 0.0f;
    const uint8 directAttempts = static_cast<uint8>(std::clamp<uint32>(sPlayerbotAIConfig.travelDirectPathMaxAttempts, 1u, 40u));
    const float directMaxDist = sPlayerbotAIConfig.travelDirectPathMaxDist;
    const bool skippedDirectByDist = (sameMap && directMaxDist > 0.0f && straightDist > directMaxDist);
    const bool directWasRestricted = (sameMap && (skippedDirectByDist || directAttempts < 40));

    if (sameMap && !skippedDirectByDist)
    {
        beginPath = endPos.getPathFromPath({ startPos }, unit, directAttempts);

        if (endPos.isPathTo(beginPath, sPlayerbotAIConfig.spellDistance)) //If we can get within spell distance a longer route won't help.
        {
            if (diagEnabled)
                g_travelPathDiag.directHit.fetch_add(1, std::memory_order_relaxed);
            return TravelPath(beginPath);
        }
    }

    std::vector<WorldPosition> walkPath = beginPath;

    //[[Node pathfinding system]]
                //We try to find nodes near the bot and near the end position that have a route between them.
                //Then bot has to move towards/along the route.
    // Failed routes and exceptions must release the map lock too.
    std::shared_lock<std::shared_timed_mutex> routeLock(sTravelNodeMap.m_nMapMtx);

    //Find the route of nodes starting at a node closest to the start position and ending at a node closest to the endposition.
    //Also returns longPath: The path from the start position to the first node in the route.
    TravelNodeRoute route = sTravelNodeMap.getRoute(startPos, endPos, beginPath, endPath, unit);

    if (route.isEmpty())
    {
        route.cleanTempNodes();
        const bool isInstanceMap = !startPos.isOverworld();
        if (directWasRestricted && sameMap && (isInstanceMap || !skippedDirectByDist))
        {
            routeLock.unlock();
            std::vector<WorldPosition> fallbackStart = beginPath.empty() ? std::vector<WorldPosition>{ startPos } : beginPath;
            const uint8 usedDirectAttempts = skippedDirectByDist ? 0 : directAttempts;
            const uint8 remainingAttempts = isInstanceMap ? static_cast<uint8>(40 - usedDirectAttempts) : std::min<uint8>(static_cast<uint8>(40 - directAttempts), 5);
            std::vector<WorldPosition> fallbackPath = endPos.getPathFromPath(fallbackStart, unit, remainingAttempts);

            if (endPos.isPathTo(fallbackPath, sPlayerbotAIConfig.spellDistance))
            {
                if (diagEnabled)
                {
                    g_travelPathDiag.fallbackHit.fetch_add(1, std::memory_order_relaxed);
                    if (g_travelPathDiag.TryClaimDetailSlot())
                    {
                        sLog.outString(
                            "[TravelPath] fallback_hit: map=%u dist=%.0fy pts=%zu from=(%.1f,%.1f,%.1f) to=(%.1f,%.1f,%.1f)",
                            startPos.getMapId(), straightDist, fallbackPath.size(),
                            startPos.getX(), startPos.getY(), startPos.getZ(),
                            endPos.getX(), endPos.getY(), endPos.getZ());
                    }
                }
                return TravelPath(fallbackPath);
            }

            if (diagEnabled)
            {
                g_travelPathDiag.fallbackFail.fetch_add(1, std::memory_order_relaxed);
                if (g_travelPathDiag.TryClaimDetailSlot())
                {
                    sLog.outString(
                        "[TravelPath] fallback_fail: map=%u dist=%.0fy from=(%.1f,%.1f,%.1f) to=(%.1f,%.1f,%.1f)",
                        startPos.getMapId(), straightDist,
                        startPos.getX(), startPos.getY(), startPos.getZ(),
                        endPos.getX(), endPos.getY(), endPos.getZ());
                }
            }
        }
        else if (diagEnabled)
        {
            g_travelPathDiag.nodeEmpty.fetch_add(1, std::memory_order_relaxed);
        }
        if (useNegCache)
            g_failedPathCache.RecordFailure(negCacheKey);
        return movePath;
    }

    if (sameMap && walkPath.size() > 1 && !(unit && unit->GetTransport()) && endPos.isPathTo(walkPath, 40.0f))
    {
        std::vector<TravelNode*> routeNodes = route.getNodes();
        bool hasRide = false, dangerousWalk = false;
        Player* bot = dynamic_cast<Player*>(unit);
        uint32 botLevel = bot ? bot->GetLevel() : 0;

        for (size_t i = 0; i + 1 < routeNodes.size(); i++)
        {
            if (!routeNodes[i]->hasPathTo(routeNodes[i + 1]))
                continue;

            TravelNodePath* link = routeNodes[i]->getPathTo(routeNodes[i + 1]);

            if (link->getPathType() != TravelNodePathType::walk)
                hasRide = true;
            else
                for (auto& maxLevel : link->getMaxLevelCreature())
                    if (botLevel && maxLevel > botLevel + 10)
                        dangerousWalk = true;
        }

        float runSpeed = unit ? unit->GetSpeed(MOVE_RUN) : 8.0f;
        uint32 cGold = bot ? (bot->isTaxiCheater() ? 10000000 : bot->GetMoney()) : 0;

        float routeCost = (hasRide && !dangerousWalk && runSpeed > 0.0f) ? route.getTotalCost(unit, cGold) : -1.0f;

        if (routeCost >= 0.0f)
        {
            float walkCost = startPos.getPathLength(walkPath) / runSpeed;

            routeCost += startPos.getPathLength(beginPath) / runSpeed;
            routeCost += startPos.getPathLength(endPath) / runSpeed;

            bool swimming = false;

            for (size_t i = 0; i < walkPath.size() && !swimming; i += 8)
                swimming = walkPath[i].isInWater();

            if (!swimming && walkCost <= routeCost)
            {
                route.cleanTempNodes();
                if (diagEnabled)
                    g_travelPathDiag.directHit.fetch_add(1, std::memory_order_relaxed);
                return TravelPath(walkPath);
            }
        }
    }

    movePath = route.buildPath(beginPath, endPath);

    route.cleanTempNodes();

    if (diagEnabled)
    {
        if (!sameMap)
        {
            g_travelPathDiag.crossMap.fetch_add(1, std::memory_order_relaxed);
        }
        else
        {
            bool walkOnly = true;
            float pathLen = 0.0f;
            const auto& pts = movePath.getPath();
            for (size_t i = 0; i < pts.size(); ++i)
            {
                if (!pts[i].isWalkable())
                {
                    walkOnly = false;
                    break;
                }
                if (i > 0 && pts[i].point.getMapId() == pts[i - 1].point.getMapId())
                    pathLen += pts[i - 1].point.distance(pts[i].point);
            }

            if (!walkOnly)
            {
                g_travelPathDiag.nodeRide.fetch_add(1, std::memory_order_relaxed);
            }
            else
            {
                g_travelPathDiag.nodeWalk.fetch_add(1, std::memory_order_relaxed);
                if (straightDist >= 100.0f && straightDist <= 1500.0f && pathLen > straightDist * 2.5f)
                {
                    g_travelPathDiag.longDetour.fetch_add(1, std::memory_order_relaxed);
                    if (g_travelPathDiag.TryClaimDetailSlot())
                    {
                        sLog.outString(
                            "[TravelPath] long_detour: map=%u straight=%.0fy path=%.0fy (%.1fx) from=(%.1f,%.1f,%.1f) to=(%.1f,%.1f,%.1f)",
                            startPos.getMapId(), straightDist, pathLen, pathLen / straightDist,
                            startPos.getX(), startPos.getY(), startPos.getZ(),
                            endPos.getX(), endPos.getY(), endPos.getZ());
                    }
                }
            }
        }
    }

    return movePath;
}

bool TravelNodeMap::IsCachedFailure(const WorldPosition& startPos, const WorldPosition& endPos, const Unit* unit)
{
    if (startPos.getMapId() != endPos.getMapId() || sTravelNodeMap.gethasToGen() || (unit && unit->GetTransport()))
        return false;

    return g_failedPathCache.IsCachedFailure(FailedPathCache::MakeKey(startPos, endPos, unit));
}

TravelNodeRoute TravelNodeMap::getRouteSnapshot(TravelNode* start, TravelNode* goal, const TravelPathRequest& req)
{
    float unitSpeed = req.runSpeed > 0.0f ? req.runSpeed : 7.0f;

    if (start == goal)
        return TravelNodeRoute();

    if (!start->hasRouteTo(goal) && start->getName() != "Bot Pos")
        return TravelNodeRoute();

    std::unordered_map<TravelNode*, TravelNodeStub> m_stubs;
    TravelNodeStub* startStub = &m_stubs.insert(std::make_pair(start, TravelNodeStub(start))).first->second;
    TravelNodeStub* currentNode = nullptr;
    TravelNodeStub* childNode = nullptr;

    float f, g, h;
    using OpenQueue = std::priority_queue<
        std::pair<float, TravelNodeStub*>,
        std::vector<std::pair<float, TravelNodeStub*>>,
        std::greater<std::pair<float, TravelNodeStub*>>>;
    OpenQueue open;
    std::vector<TravelNode*> portNodes;

    startStub->currentGold = req.currentGold;

    if (req.canHearthstone)
    {
        TravelNode* homeNode = sTravelNodeMap.getNode(req.homeBind, nullptr, 50.0f);
        if (homeNode)
        {
            float const homeDist = homeNode->fDist(goal);
            if (homeDist != FLT_MAX)
            {
                PortalNode* portNode = new PortalNode(start);
                portNode->SetPortal(start, homeNode, 8690);

                childNode = &m_stubs.insert(std::make_pair(portNode, TravelNodeStub(portNode))).first->second;
                childNode->currentGold = startStub->currentGold;
                uint32 const hsMinutes = (req.deathCount < 10u) ? (10u - req.deathCount) : 0u;
                childNode->m_g = static_cast<float>(std::max<uint32>(2u, hsMinutes * MINUTE));
                childNode->m_h = homeDist / unitSpeed;
                childNode->m_f = childNode->m_g + childNode->m_h;

                open.emplace(childNode->m_f, childNode);
                childNode->open = true;
                portNodes.push_back(portNode);
            }
        }
    }

    for (uint32 spellId : req.readyTeleSpells)
    {
        if (!sSpellMgr.GetSpellTargetPosition(spellId))
            continue;

        WorldPosition telePos(sSpellMgr.GetSpellTargetPosition(spellId));
        TravelNode* homeNode = sTravelNodeMap.getNode(telePos, nullptr, 10.0f);
        if (!homeNode)
            continue;

        float const teleDist = homeNode->fDist(goal);
        if (teleDist == FLT_MAX)
            continue;

        PortalNode* portNode = new PortalNode(start);
        portNode->SetPortal(start, homeNode, spellId);

        childNode = &m_stubs.insert(std::make_pair(portNode, TravelNodeStub(portNode))).first->second;
        childNode->currentGold = startStub->currentGold;
        childNode->m_g = MINUTE;
        childNode->m_h = teleDist / unitSpeed;
        childNode->m_f = childNode->m_g + childNode->m_h;

        open.emplace(childNode->m_f, childNode);
        childNode->open = true;
        portNodes.push_back(portNode);
    }

    if (open.empty() && !start->hasRouteTo(goal))
    {
        for (auto node : portNodes) delete node;
        return TravelNodeRoute();
    }

    open.emplace(startStub->m_f, startStub);
    startStub->open = true;

    while (!open.empty())
    {
        auto [poppedF, poppedNode] = open.top();
        open.pop();
        currentNode = poppedNode;

        if (currentNode->close || poppedF > currentNode->m_f + 1e-4f)
            continue;

        currentNode->open = false;
        currentNode->close = true;

        if (currentNode->dataNode == goal)
        {
            TravelNodeStub* parent = currentNode->parent;
            std::vector<TravelNode*> path;
            path.push_back(currentNode->dataNode);
            while (parent != nullptr)
            {
                path.push_back(parent->dataNode);
                parent = parent->parent;
            }
            std::reverse(path.begin(), path.end());
            return TravelNodeRoute(path, portNodes);
        }

        for (const auto& link : *currentNode->dataNode->getLinks())
        {
            TravelNode* linkNode = link.first;
            float linkCost = link.second->getCostSnapshot(req, currentNode->currentGold);
            if (linkCost <= 0)
                continue;

            childNode = &m_stubs.insert(std::make_pair(linkNode, TravelNodeStub(linkNode))).first->second;

            g = currentNode->m_g + linkCost;
            if ((childNode->open || childNode->close) && childNode->m_g <= g)
                continue;

            float distance = childNode->dataNode->fDist(goal);
            if (distance == FLT_MAX)
                continue;

            h = distance / unitSpeed;
            f = g + h;
            childNode->m_f = f;
            childNode->m_g = g;
            childNode->m_h = h;
            childNode->parent = currentNode;

            if (!req.isTaxiCheater)
                childNode->currentGold = currentNode->currentGold - link.second->getPrice();

            childNode->close = false;
            open.emplace(childNode->m_f, childNode);
            childNode->open = true;
        }
    }

    for (auto node : portNodes) delete node;
    return TravelNodeRoute();
}

TravelNodeRoute TravelNodeMap::getRouteSnapshot(const TravelPathRequest& req, std::vector<WorldPosition>& startPath, std::vector<WorldPosition>& endPath)
{
    if (m_nodes.empty())
        return TravelNodeRoute();

    const WorldPosition& startPos = req.startPos;
    const WorldPosition& endPos = req.endPos;

    std::vector<WorldPosition> newStartPath;
    std::vector<TravelNode*> startNodes = getNodes(startPos, -1, 0), endNodes = getNodes(endPos);

    if (startNodes.empty() || endNodes.empty())
        return TravelNodeRoute();

    uint32 startNr = std::min(5, (int)startNodes.size());
    uint32 endNr = std::min(5, (int)endNodes.size());

    std::partial_sort(startNodes.begin(), startNodes.begin() + startNr, startNodes.end(), [startPos](TravelNode* i, TravelNode* j) { return i->getPosition()->sqDistance(startPos) < j->getPosition()->sqDistance(startPos); });
    startNodes.resize(startNr);
    std::partial_sort(endNodes.begin(), endNodes.begin() + endNr, endNodes.end(), [endPos](TravelNode* i, TravelNode* j) { return i->getPosition()->sqDistance(endPos) < j->getPosition()->sqDistance(endPos); });
    endNodes.resize(endNr);

    std::vector<TravelNode*> badStartNodes, badEndNodes;

    float const snapSpeed = (req.runSpeed > 1.0f) ? req.runSpeed : 8.0f;

    for (auto& endNode : endNodes)
    {
        endPath.clear();
        TravelNodeRoute bestRoute;
        std::vector<WorldPosition> bestStartPath;
        float bestTotalScore = FLT_MAX;
        WorldPosition endNodePosition = *endNode->getPosition();

        for (auto& startNode : startNodes)
        {
            if (std::find(badStartNodes.begin(), badStartNodes.end(), startNode) != badStartNodes.end())
                continue;

            WorldPosition startNodePosition = *startNode->getPosition();
            float maxStartDistance = startNode->isTransport() ? 20.0f : 1.0f;

            TravelNodeRoute route = getRouteSnapshot(startNode, endNode, req);
            if (route.isEmpty())
                continue;

            float routeCostSec = 0.0f;
            if (sPlayerbotAIConfig.intentLeaseAndMacroRoute)
            {
                routeCostSec = route.getTotalCostSnapshot(req, req.currentGold);
                if (routeCostSec < 0.0f)
                    routeCostSec = route.getTotalDistance() / snapSpeed;

                float const dzLower = std::fabs(startNodePosition.getZ() - startPos.getZ());
                float const vertLowerSec = (dzLower > 8.0f) ? ((dzLower * 2.0f) / snapSpeed) : 0.0f;
                float const lowerBoundSec = (startPos.distance(startNodePosition) / snapSpeed) + vertLowerSec + routeCostSec;
                if (!bestRoute.isEmpty() && lowerBoundSec >= bestTotalScore)
                    continue;
            }

            if (endPath.empty())
            {
                if (endPos.mapid == startPos.mapid)
                {
                    MapEntry const* endMapEntry = sMapStore.LookupEntry(endPos.mapid);
                    bool const endIsDungeon = (endMapEntry && endMapEntry->IsDungeon());
                    float const endPathTol = endIsDungeon ? 1.0f : 3.0f;
                    float const endPathZ = endIsDungeon ? 2.0f : 4.0f;
                    endPath = endNodePosition.getPathTo(endPos, nullptr);
                    bool hasPath = endPos.isPathTo(endPath, endPathTol, endPathZ);

                    if (!hasPath)
                    {
                        WorldPosition surfaceNode = endNodePosition;
                        WorldPosition surfaceEnd = endPos;
                        if (surfaceNode.setAtWaterSurface() || surfaceEnd.setAtWaterSurface())
                        {
                            endPath = surfaceNode.getPathTo(surfaceEnd, nullptr);
                            hasPath = surfaceEnd.isPathTo(endPath, endPathTol, endPathZ);
                        }
                    }

                    if (!hasPath)
                    {
                        endPath.clear();
                        badEndNodes.push_back(endNode);
                        break;
                    }
                }
                else
                {
                    endPath = { *endNode->getPosition(), endPos };
                }
            }

            newStartPath = startPath;
            bool hasPath = (startNodePosition.cropPathTo(newStartPath, maxStartDistance));

            if (!hasPath)
            {
                newStartPath = startPos.getPathTo(startNodePosition, nullptr);
                hasPath = startNodePosition.isPathTo(newStartPath, maxStartDistance);
            }

            if (!hasPath)
            {
                WorldPosition surfaceStart = startPos;
                WorldPosition surfaceNode = startNodePosition;
                if (surfaceStart.setAtWaterSurface() || surfaceNode.setAtWaterSurface())
                {
                    newStartPath = surfaceStart.getPathTo(surfaceNode, nullptr);
                    hasPath = surfaceNode.isPathTo(newStartPath, maxStartDistance);
                }
            }

            if (hasPath)
            {
                if (!sPlayerbotAIConfig.intentLeaseAndMacroRoute)
                {
                    startPath = newStartPath;
                    return route;
                }

                float const walkStartLen = (newStartPath.size() >= 2)
                    ? startPos.getPathLength(newStartPath)
                    : startPos.distance(startNodePosition);
                float const dz = std::fabs(startNodePosition.getZ() - startPos.getZ());
                float const vertPenaltySec = (dz > 8.0f) ? ((dz * 2.0f) / snapSpeed) : 0.0f;
                float const totalScoreSec = (walkStartLen / snapSpeed) + vertPenaltySec + routeCostSec;
                if (bestRoute.isEmpty() || totalScoreSec < bestTotalScore)
                {
                    bestTotalScore = totalScoreSec;
                    bestStartPath = newStartPath;
                    bestRoute = std::move(route);
                }
                continue;
            }

            badStartNodes.push_back(startNode);
        }

        if (!bestRoute.isEmpty())
        {
            startPath = std::move(bestStartPath);
            return bestRoute;
        }
    }

    if (req.canHearthstone)
    {
        startPath.clear();
        TravelNode* botNode = new TravelNode(startPos, "Bot Pos", false);
        botNode->setPoint(startPos);

        for (auto& endNode : endNodes)
        {
            TravelNodeRoute route = getRouteSnapshot(botNode, endNode, req);
            if (!route.isEmpty())
            {
                route.addTempNodes({ botNode });
                return route;
            }
        }
        delete botNode;
    }

    return TravelNodeRoute();
}

TravelPath TravelNodeMap::getFullPathSnapshot(const TravelPathRequest& req)
{
    const bool diagEnabled = sPlayerbotAIConfig.travelPathDiagInterval > 0;
    struct ScopedDiag
    {
        bool enabled;
        std::chrono::steady_clock::time_point startTime;
        explicit ScopedDiag(bool on)
            : enabled(on), startTime(on ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{})
        {
        }
        ~ScopedDiag()
        {
            if (!enabled)
                return;
            const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - startTime).count();
            g_travelPathDiag.RecordDuration(us > 0 ? static_cast<uint64_t>(us) : 0);
            TravelNodeMap::LogPathDiagSummary(false);
        }
    } scopedDiag(diagEnabled);

    TravelPath movePath;
    std::vector<WorldPosition> beginPath, endPath;
    const WorldPosition& startPos = req.startPos;
    const WorldPosition& endPos = req.endPos;

    const bool sameMap = (startPos.getMapId() == endPos.getMapId());
    const bool useNegCache = (sameMap && !sTravelNodeMap.gethasToGen());
    const FailedPathKey negCacheKey = useNegCache
        ? FailedPathCache::MakeKey(startPos, endPos, req.botGuidLow)
        : FailedPathKey{};

    if (useNegCache && g_failedPathCache.IsCachedFailure(negCacheKey))
    {
        if (diagEnabled)
            g_travelPathDiag.negCacheHit.fetch_add(1, std::memory_order_relaxed);
        return movePath;
    }

    const float straightDist = sameMap ? startPos.distance(endPos) : 0.0f;
    const uint8 directAttempts = static_cast<uint8>(std::clamp<uint32>(sPlayerbotAIConfig.travelDirectPathMaxAttempts, 1u, 40u));
    const float directMaxDist = sPlayerbotAIConfig.travelDirectPathMaxDist;
    const bool skippedDirectByDist = (sameMap && directMaxDist > 0.0f && straightDist > directMaxDist);
    const bool directWasRestricted = (sameMap && (skippedDirectByDist || directAttempts < 40));

    if (sameMap && !skippedDirectByDist)
    {
        beginPath = endPos.getPathFromPath({ startPos }, nullptr, directAttempts);
        if (endPos.isPathTo(beginPath, sPlayerbotAIConfig.spellDistance))
        {
            if (diagEnabled)
                g_travelPathDiag.directHit.fetch_add(1, std::memory_order_relaxed);
            return TravelPath(beginPath);
        }
    }

    std::vector<WorldPosition> walkPath = beginPath;

    std::shared_lock<std::shared_timed_mutex> routeLock(sTravelNodeMap.m_nMapMtx);
    TravelNodeRoute route = sTravelNodeMap.getRouteSnapshot(req, beginPath, endPath);

    if (route.isEmpty())
    {
        route.cleanTempNodes();
        const bool isInstanceMap = !startPos.isOverworld();
        if (directWasRestricted && sameMap && (isInstanceMap || !skippedDirectByDist))
        {
            routeLock.unlock();
            std::vector<WorldPosition> fallbackStart = beginPath.empty() ? std::vector<WorldPosition>{ startPos } : beginPath;
            const uint8 usedDirectAttempts = skippedDirectByDist ? 0 : directAttempts;
            const uint8 remainingAttempts = isInstanceMap ? static_cast<uint8>(40 - usedDirectAttempts) : std::min<uint8>(static_cast<uint8>(40 - directAttempts), 5);
            std::vector<WorldPosition> fallbackPath = endPos.getPathFromPath(fallbackStart, nullptr, remainingAttempts);

            if (endPos.isPathTo(fallbackPath, sPlayerbotAIConfig.spellDistance))
            {
                if (diagEnabled)
                    g_travelPathDiag.fallbackHit.fetch_add(1, std::memory_order_relaxed);
                return TravelPath(fallbackPath);
            }

            if (diagEnabled)
                g_travelPathDiag.fallbackFail.fetch_add(1, std::memory_order_relaxed);
        }
        else if (diagEnabled)
        {
            g_travelPathDiag.nodeEmpty.fetch_add(1, std::memory_order_relaxed);
        }
        if (useNegCache)
            g_failedPathCache.RecordFailure(negCacheKey);
        return movePath;
    }

    if (sameMap && walkPath.size() > 1 && endPos.isPathTo(walkPath, 40.0f))
    {
        std::vector<TravelNode*> routeNodes = route.getNodes();
        bool hasRide = false, dangerousWalk = false;

        for (size_t i = 0; i + 1 < routeNodes.size(); i++)
        {
            if (!routeNodes[i]->hasPathTo(routeNodes[i + 1]))
                continue;

            TravelNodePath* link = routeNodes[i]->getPathTo(routeNodes[i + 1]);
            if (link->getPathType() != TravelNodePathType::walk)
                hasRide = true;
            else
                for (auto& maxLevel : link->getMaxLevelCreature())
                    if (req.botLevel && maxLevel > req.botLevel + 10)
                        dangerousWalk = true;
        }

        float runSpeed = req.runSpeed > 0.0f ? req.runSpeed : 8.0f;
        float routeCost = (hasRide && !dangerousWalk && runSpeed > 0.0f) ? route.getTotalCostSnapshot(req, req.currentGold) : -1.0f;

        if (routeCost >= 0.0f)
        {
            float walkCost = startPos.getPathLength(walkPath) / runSpeed;
            routeCost += startPos.getPathLength(beginPath) / runSpeed;
            routeCost += startPos.getPathLength(endPath) / runSpeed;

            bool swimming = false;
            for (size_t i = 0; i < walkPath.size() && !swimming; i += 8)
                swimming = walkPath[i].isInWater();

            if (!swimming && walkCost <= routeCost)
            {
                route.cleanTempNodes();
                if (diagEnabled)
                    g_travelPathDiag.directHit.fetch_add(1, std::memory_order_relaxed);
                return TravelPath(walkPath);
            }
        }
    }

    movePath = route.buildPathSnapshot(beginPath, endPath);
    route.cleanTempNodes();

    if (diagEnabled)
    {
        if (!sameMap)
        {
            g_travelPathDiag.crossMap.fetch_add(1, std::memory_order_relaxed);
        }
        else
        {
            bool walkOnly = true;
            float pathLen = 0.0f;
            const auto& pts = movePath.getPath();
            for (size_t i = 0; i < pts.size(); ++i)
            {
                if (!pts[i].isWalkable())
                {
                    walkOnly = false;
                    break;
                }
                if (i > 0 && pts[i].point.getMapId() == pts[i - 1].point.getMapId())
                    pathLen += pts[i - 1].point.distance(pts[i].point);
            }

            if (!walkOnly)
                g_travelPathDiag.nodeRide.fetch_add(1, std::memory_order_relaxed);
            else
            {
                g_travelPathDiag.nodeWalk.fetch_add(1, std::memory_order_relaxed);
                if (straightDist >= 100.0f && straightDist <= 1500.0f && pathLen > straightDist * 2.5f)
                    g_travelPathDiag.longDetour.fetch_add(1, std::memory_order_relaxed);
            }
        }
    }

    return movePath;
}

bool TravelNodeMap::cropUselessNode(TravelNode* startNode)
{
    if (!startNode->isLinked() || startNode->isImportant() || startNode->isPortal())
        return false;

    std::vector<TravelNode*> ignore = { startNode };

    for (auto& node : getNodes(*startNode->getPosition(), 5000))
    {
        if (startNode == node)
            continue;

        if (node->getNodeMap(true).size() > node->getNodeMap(true, ignore).size())
            return false;
    }

    removeNode(startNode);

    return true;
}

TravelNode* TravelNodeMap::addZoneLinkNode(TravelNode* startNode)
{
    for (auto& path : *startNode->getPaths())
    {


        TravelNode* endNode = path.first;

        std::string zoneName = startNode->getPosition()->getAreaName(true, true);
        for (auto& pos : path.second.getPath())
        {
            std::string newZoneName = pos.getAreaName(true, true);
            if (zoneName != newZoneName)
            {
                if (!getNode(pos, NULL, 100.0f))
                {
                    std::string nodeName = zoneName + " to " + newZoneName;
                    return sTravelNodeMap.addNode(pos, nodeName, false, true);
                }
                zoneName = newZoneName;
            }

        }
    }

    return NULL;
}

TravelNode* TravelNodeMap::addRandomExtNode(TravelNode* startNode)
{
    std::unordered_map<TravelNode*, TravelNodePath> paths = *startNode->getPaths();

    if (paths.empty())
        return NULL;

    for (uint32 i = 0; i < 20; i++)
    {
        auto random_it = std::next(std::begin(paths), urand(0, paths.size() - 1));

        TravelNode* endNode = random_it->first;
        std::vector<WorldPosition> path = random_it->second.getPath();

        if (path.empty())
            continue;

        //Prefer to skip complete links
        if (endNode->hasLinkTo(startNode) && startNode->hasLinkTo(endNode) && !urand(0, 20))
            continue;

        //Prefer to skip no links
        if (!startNode->hasLinkTo(endNode) && !urand(0, 20))
            continue;

        WorldPosition point = path[urand(0, path.size() - 1)];

        if (!getNode(point, NULL, 100.0f))
            return sTravelNodeMap.addNode(point, startNode->getName(), false, true);
    }

    return NULL;
}

void TravelNodeMap::manageNodes(Unit* bot, bool mapFull)
{
    bool rePrint = false;

    if (!bot->IsInWorld())
        return;

    if (m_nMapMtx.try_lock())
    {

        TravelNode* startNode;
        TravelNode* newNode;

        for (auto startNode : m_nodes)
        {
            cropUselessNode(startNode);
        }

        //Pick random Node
        for (uint32 i = 0; i < (mapFull ? (uint32)20 : (uint32)1); i++)
        {
            std::vector<TravelNode*> rnodes = getNodes(WorldPosition(bot));

            if (!rnodes.empty())
            {
                uint32 j = urand(0, rnodes.size() - 1);

                startNode = rnodes[j];
                newNode = NULL;

                bool nodeDone = false;

                if (!nodeDone)
                    nodeDone = cropUselessNode(startNode);

                if (!nodeDone && !urand(0, 20))
                    newNode = addZoneLinkNode(startNode);

                if (!nodeDone && !newNode && !urand(0, 20))
                    newNode = addRandomExtNode(startNode);

                rePrint = nodeDone || rePrint || newNode;
            }

        }

        calculateCoverage();

        if (rePrint && (mapFull || !urand(0, 20)))
            printMap();

        m_nMapMtx.unlock();
    }

    sTravelNodeMap.m_nMapMtx.lock_shared();

    if (!rePrint && mapFull)
        printMap();

    m_nMapMtx.unlock_shared();
}

void TravelNodeMap::LoadMaps()
{
    sLog.outError("Trying to load all maps and tiles for node generation. Please ignore any maps that could not be loaded.");
    for (uint32 i = 0; i < sMapStore.GetNumRows(); ++i)
    {
        if (!sMapStore.LookupEntry(i))
            continue;

        uint32 mapId = sMapStore.LookupEntry(i)->MapID;
        if (mapId == 0 || mapId == 1 || mapId == 530 || mapId == 571)
        {
#ifndef MANGOSBOT_TWO
            MMAP::MMapFactory::createOrGetMMapManager()->loadAllMapTiles(sWorld.GetDataPath(), mapId);
#else
            MMAP::MMapFactory::createOrGetMMapManager()->loadAllMapTiles(sWorld.GetDataPath(), mapId, 0);
#endif
        }
        else
        {
            MMAP::MMapFactory::createOrGetMMapManager()->loadMapInstance(sWorld.GetDataPath(), mapId, 0);
        }
    }

#ifndef MANGOSBOT_TWO
    for (uint32 i = 0; i < sMapStore.GetNumRows(); ++i)
    {
        if (!sMapStore.LookupEntry(i))
            continue;

        uint32 mapId = sMapStore.LookupEntry(i)->MapID;

        for (const auto& entry : boost::filesystem::directory_iterator(sWorld.GetDataPath() + "mmaps"))
        {
            if (entry.path().extension() == ".mmtile")
            {
                auto filename = entry.path().filename();
                auto fileNameString = filename.c_str();
                // trying to avoid string copy
                uint32 fileMapId = (fileNameString[0] - '0') * 100 + (fileNameString[1] - '0') * 10 + (fileNameString[2] - '0');
                if (fileMapId != mapId)
                    continue;

                uint32 x = (fileNameString[3] - '0') * 10 + (fileNameString[4] - '0');
                uint32 y = (fileNameString[5] - '0') * 10 + (fileNameString[6] - '0');

                if (!MMAP::MMapFactory::createOrGetMMapManager()->IsMMapIsLoaded(mapId, x, y))
                    MMAP::MMapFactory::createOrGetMMapManager()->loadMap(sWorld.GetDataPath(), mapId, x, y);
            }
        }
    }
#endif
}

void TravelNodeMap::generateNpcNodes()
{
    std::unordered_map<uint32, GuidPosition> bossMap;

    for (auto& creaturePair : WorldPosition().getCreaturesNear())
    {
        GuidPosition guidP(creaturePair);
        CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(guidP.GetEntry());

        if (!cInfo)
            continue;

        uint32 flagMask = UNIT_NPC_FLAG_INNKEEPER | UNIT_NPC_FLAG_FLIGHTMASTER | UNIT_NPC_FLAG_SPIRITHEALER | UNIT_NPC_FLAG_SPIRITGUIDE;

        if (cInfo->NpcFlags & flagMask)
        {
            std::string nodeName = guidP.getAreaName(false);

            if (cInfo->NpcFlags & UNIT_NPC_FLAG_INNKEEPER)
                nodeName += " innkeeper";
            else if (cInfo->NpcFlags & UNIT_NPC_FLAG_FLIGHTMASTER)
                nodeName += " flightMaster";
            else if (cInfo->NpcFlags & UNIT_NPC_FLAG_SPIRITHEALER)
                nodeName += " spirithealer";
            else if (cInfo->NpcFlags & UNIT_NPC_FLAG_SPIRITGUIDE)
                nodeName += " spiritguide";

            TravelNode* node = sTravelNodeMap.addNode(guidP, nodeName, true, true);
        }
        else if (cInfo->Rank == 3)
        {
            std::string nodeName = cInfo->Name;

            sTravelNodeMap.addNode(guidP, nodeName, true, true);
        }
        else if (cInfo->Rank == 1 && !guidP.isOverworld())
        {
            if (bossMap.find(cInfo->Entry) == bossMap.end())
                bossMap[cInfo->Entry] = guidP;
            else if (bossMap[cInfo->Entry])
                bossMap[cInfo->Entry] = GuidPosition();
        }
    }

    for (auto boss : bossMap)
    {
        GuidPosition guidP = boss.second;

        if (!guidP)
            continue;

        CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(guidP.GetEntry());

        if (!cInfo)
            continue;

        std::string nodeName = cInfo->Name;

        sTravelNodeMap.addNode(guidP, nodeName, true, true);
    }
}

void TravelNodeMap::generateStartNodes()
{
    std::map<uint8, std::string> startNames;
    startNames[RACE_HUMAN] = "Human";
    startNames[RACE_ORC] = "Orc and Troll";
    startNames[RACE_DWARF] = "Dwarf and Gnome";
    startNames[RACE_NIGHTELF] = "Night Elf";
    startNames[RACE_UNDEAD] = "Undead";
    startNames[RACE_TAUREN] = "Tauren";
    startNames[RACE_GNOME] = "Dwarf and Gnome";
    startNames[RACE_TROLL] = "Orc and Troll";
    startNames[RACE_GOBLIN] = "Goblin";
#ifndef MANGOSBOT_ZERO
    startNames[RACE_BLOODELF] = "Blood elf";
    startNames[RACE_DRAENEI] = "Draenei";
#endif

    for (uint32 i = 0; i < MAX_RACES; i++)
    {
        for (uint32 j = 0; j < MAX_CLASSES; j++)
        {
            PlayerInfo const* info = sObjectMgr.GetPlayerInfo(i, j);

            if (!info)
                continue;

             WorldPosition pos(info->mapId, info->positionX, info->positionY, info->positionZ, info->orientation);

            std::string nodeName = startNames[i] + " start";

            sTravelNodeMap.addNode(pos, nodeName, true, true);

            break;
        }
    }
}

void TravelNodeMap::generateAreaTriggerNodes()
{
    //Entrance nodes

    for (uint32 i = 0; i < sAreaTriggerStore.GetNumRows(); i++)
    {
        AreaTriggerEntry const* atEntry = sAreaTriggerStore.LookupEntry(i);
        if (!atEntry)
            continue;

        AreaTrigger const* at = sObjectMgr.GetAreaTrigger(i);
        if (!at)
            continue;

        WorldPosition inPos = WorldPosition(atEntry->mapid, atEntry->x, atEntry->y, atEntry->z - 4.0f, 0);

        WorldPosition outPos = WorldPosition(at->target_mapId, at->target_X, at->target_Y, at->target_Z, at->target_Orientation);

        std::string nodeName;

        if (!outPos.isOverworld())
            nodeName = outPos.getAreaName(false) + " entrance";
        else if (!inPos.isOverworld())
            nodeName = inPos.getAreaName(false) + " exit";
        else
            nodeName = inPos.getAreaName(false) + " portal";

        sTravelNodeMap.addNode(inPos, nodeName, true, true);
    }

    //Exit nodes

    for (uint32 i = 0; i < sAreaTriggerStore.GetNumRows(); i++)
    {
        AreaTriggerEntry const* atEntry = sAreaTriggerStore.LookupEntry(i);
        if (!atEntry)
            continue;

        AreaTrigger const* at = sObjectMgr.GetAreaTrigger(i);
        if (!at)
            continue;

        WorldPosition inPos = WorldPosition(atEntry->mapid, atEntry->x, atEntry->y, atEntry->z - 4.0f, 0);

        WorldPosition outPos = WorldPosition(at->target_mapId, at->target_X, at->target_Y, at->target_Z, at->target_Orientation);

        std::string nodeName;

        if (!outPos.isOverworld())
            nodeName = outPos.getAreaName(false) + " entrance";
        else if (!inPos.isOverworld())
            nodeName = inPos.getAreaName(false) + " exit";
        else
            nodeName = inPos.getAreaName(false) + " portal";

        TravelNode* outNode = sTravelNodeMap.addNode(outPos, nodeName, true, true); //Exit side, portal exit.

        TravelNode* inNode = sTravelNodeMap.getNode(inPos, nullptr, 5.0f); //Entry side, portal center.

        //Portal link from area trigger to area trigger destination.
        if (outNode && inNode)
        {
            TravelNodePath travelPath(0.1f, 3.0f, (uint8)TravelNodePathType::areaTrigger, i, true);
            travelPath.setPath({ *inNode->getPosition(), *outNode->getPosition() });
            inNode->setPathTo(outNode, travelPath);
        }
    }
}

void TravelNodeMap::generatePortalNodes()
{
    //Static portals.
    for (auto goData : WorldPosition().getGameObjectsNear(0, 0))
    {
        GuidPosition go(goData);

        auto data = sGOStorage.LookupEntry<GameObjectInfo>(go.GetEntry());

        if (!data)
            continue;

        if (data->type != GAMEOBJECT_TYPE_SPELLCASTER)
            continue;

        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(data->spellcaster.spellId);

        if(pSpellInfo->EffectTriggerSpell[0])
            pSpellInfo = sServerFacade.LookupSpellInfo(pSpellInfo->EffectTriggerSpell[0]);

        if (pSpellInfo->Effect[0] != SPELL_EFFECT_TELEPORT_UNITS && pSpellInfo->Effect[1] != SPELL_EFFECT_TELEPORT_UNITS && pSpellInfo->Effect[2] != SPELL_EFFECT_TELEPORT_UNITS)
            continue;

        SpellTargetPosition const* pos = sSpellMgr.GetSpellTargetPosition(pSpellInfo->Id);

        if (!pos)
            continue;

        WorldPosition inPos(go);
        WorldPosition outPos(pos);

        TravelNode* inNode = sTravelNodeMap.addNode(inPos, data->name, true, true);
        TravelNode* outNode = sTravelNodeMap.addNode(outPos, data->name, true, true);

        TravelNodePath travelPath(0.1f, 3.0f, (uint8)TravelNodePathType::staticPortal, go.GetEntry(), true);
        travelPath.setPath({ *inNode->getPosition(), *outNode->getPosition() });
        inNode->setPathTo(outNode, travelPath); 
    }

    //Portal spell destinations.
    for (uint32 i = 0; i < GetSpellStore()->GetMaxEntry(); ++i)
    {
        const SpellEntry* pSpellInfo = GetSpellStore()->LookupEntry<SpellEntry>(i);

        if (!pSpellInfo)
            continue;

        if (pSpellInfo->EffectTriggerSpell[0])
            pSpellInfo = sServerFacade.LookupSpellInfo(pSpellInfo->EffectTriggerSpell[0]);

        if (!pSpellInfo)
            continue;

        if (pSpellInfo->Effect[0] != SPELL_EFFECT_TELEPORT_UNITS && pSpellInfo->Effect[1] != SPELL_EFFECT_TELEPORT_UNITS && pSpellInfo->Effect[2] != SPELL_EFFECT_TELEPORT_UNITS)
            continue;

        SpellTargetPosition const* pos = sSpellMgr.GetSpellTargetPosition(pSpellInfo->Id);

        if (!pos)
            continue;

        WorldPosition outPos(pos);

        if (outPos.isOverworld() && outPos.currentHeight() > 0.5f && outPos.currentHeight() < 50.0f)
        {
            sLog.outError("%s adjusting height down from %f", pSpellInfo->SpellName[0], outPos.currentHeight());
            outPos.setZ(outPos.getZ() - outPos.currentHeight() + 0.5f);
        }

        TravelNode* destNode = sTravelNodeMap.addNode(outPos, pSpellInfo->SpellName[0], true, true);
    }
}

void TravelNodeMap::makeDockNode(TravelNode* node, WorldPosition pos, std::string dockName)
{
    pos.loadMapAndVMap(0);
    WorldPosition exitPos = pos;

    if (exitPos.ClosestCorrectPoint(20.0f, 1.0f, 0))
    {
        TravelNode* exitNode = getNode(exitPos, nullptr, 1.0f);

        if (!exitNode) //Only add paths if we are adding a new node or 
        {
            exitNode = sTravelNodeMap.addNode(exitPos, node->getName() + dockName, true, false);

            TravelNodePath travelPath(exitPos.distance(pos), 0.1f, (uint8)TravelNodePathType::transport, 0, true); //The path is part of the transport.
            travelPath.setComplete(true);
            travelPath.setPath({ exitPos, pos });
            exitNode->setPathTo(node, travelPath, true);
            travelPath.setPath({ pos, exitPos });
            node->setPathTo(exitNode, travelPath, true);
            node->setLinked(true);
        }
    }
}

static const float TaxiFlightSpeed = 4.5f * 8.0f;

static float PathLengthSameMap(const std::vector<WorldPosition>& path)
{
    float length = 0.0f;
    WorldPosition lastPoint;

    for (auto& point : path)
    {
        if (lastPoint && point.getMapId() == lastPoint.getMapId())
            length += point.distance(lastPoint);

        lastPoint = point;
    }

    return length;
}

static float TransportRideTime(float distance, float speed, float accel)
{
    if (distance <= 0.0f || speed <= 0.0f)
        return 0.0f;

    if (accel <= 0.0f)
        return distance / speed;

    if (distance < speed * speed / accel)
        return 2.0f * std::sqrt(distance / accel);

    return distance / speed + speed / accel;
}

void TravelNodeMap::generateTransportNodes()
{
    for (uint32 entry = 1; entry <= sGOStorage.GetMaxEntry(); ++entry)
    {        
        auto data = sGOStorage.LookupEntry<GameObjectInfo>(entry);

        if (data && (data->type == GAMEOBJECT_TYPE_TRANSPORT || data->type == GAMEOBJECT_TYPE_MO_TRANSPORT))
        {
            if (data->displayId == 808) //Remove plunger
                continue;

            TransportAnimation const* animation = sTransportMgr.GetTransportAnimInfo(entry);

            uint32 pathId = data->moTransport.taxiPathId;
            float moveSpeed = data->moTransport.moveSpeed;

            if (moveSpeed <= 0.0f)
                moveSpeed = 30.0f;
            if (pathId >= sTaxiPathNodesByPath.size())
                continue;

            TaxiPathNodeList const& path = sTaxiPathNodesByPath[pathId];

            std::vector<WorldPosition> ppath;
            TravelNode* prevNode = nullptr;

            //Elevators/Trams
            if (path.empty())
            {
                if (animation)
                {
                    TransportPathContainer aPath = animation->Path;
                    float timeStart;

                    for (auto& transport : WorldPosition().getGameObjectsNear(0, entry))
                    {
                        GuidPosition guidP(transport);
                        prevNode = nullptr;
                        WorldPosition basePos(guidP);
                        WorldPosition lPos = WorldPosition();

                        for (auto& p : aPath)
                        {
#ifndef MANGOSBOT_TWO
                            float dx = cos(basePos.getO()) * p.second->X - sin(basePos.getO()) * p.second->Y;
                            float dy = sin(basePos.getO()) * p.second->X + cos(basePos.getO()) * p.second->Y;
#else
                            float dx = -1 * p.second->X;
                            float dy = -1 * p.second->Y;
#endif

                            WorldPosition pos = WorldPosition(basePos.getMapId(), basePos.getX() + dx, basePos.getY() + dy, basePos.getZ() + p.second->Z, basePos.getO());

                            if (prevNode)
                            {
                                ppath.push_back(pos);
                            }

                            if (pos.distance(lPos) == 0)
                            {
                                TravelNode* node = sTravelNodeMap.addNode(pos, data->name, true, true, true, entry);

                                WorldPosition exitPos = pos;

                                if (data->displayId == 3831) //Subway
                                    exitPos.setZ(exitPos.getZ() - 10.0f);
                                if (data->displayId == 807) //Vator
                                    exitPos.setZ(exitPos.getZ() - 1.25f);
                                if (data->displayId == 455) //Undervator
                                    exitPos.setZ(exitPos.getZ() - 0.46f);

                                makeDockNode(node, exitPos, "entry");

                                if (!prevNode)
                                {
                                    ppath.push_back(pos);
                                    timeStart = p.second->TimeSeg;
                                }
                                else
                                {
                                    float totalTime = (p.second->TimeSeg - timeStart) / 1000.0f;

                                    TravelNodePath travelPath(0.1f, totalTime, (uint8)TravelNodePathType::transport, entry, true);
                                    travelPath.setPath({ *prevNode->getPosition(), *node->getPosition() });
                                    prevNode->setPathTo(node, travelPath);
                                    ppath.clear();
                                    ppath.push_back(pos);
                                    timeStart = p.second->TimeSeg;
                                }

                                prevNode = node;
                            }

                            lPos = pos;
                        }

                        if (prevNode)
                        {
                            for (auto& p : aPath)
                            {
#ifndef MANGOSBOT_TWO
                                float dx = cos(basePos.getO()) * p.second->X - sin(basePos.getO()) * p.second->Y;
                                float dy = sin(basePos.getO()) * p.second->X + cos(basePos.getO()) * p.second->Y;
#else
                                float dx = -1 * p.second->X;
                                float dy = -1 * p.second->Y;
#endif
                                WorldPosition pos = WorldPosition(basePos.getMapId(), basePos.getX() + dx, basePos.getY() + dy, basePos.getZ() + p.second->Z, basePos.getO());

                                ppath.push_back(pos);

                                if (pos.distance(lPos) == 0)
                                {
                                    TravelNode* node = sTravelNodeMap.addNode(pos, data->name, true, true, true, entry);

                                    WorldPosition exitPos = pos;

                                    if (data->displayId == 3831) //Subway
                                        exitPos.setZ(exitPos.getZ() - 10.0f);
                                    if (data->displayId == 807) //Vator
                                        exitPos.setZ(exitPos.getZ() - 1.24f);
                                    if (data->displayId == 455) //Undervator
                                        exitPos.setZ(exitPos.getZ() - 0.46f);

                                    makeDockNode(node, exitPos, "entry");

                                    if (node != prevNode) {
                                        if (p.second->TimeSeg < timeStart)
                                            timeStart = 0;

                                        float totalTime = (p.second->TimeSeg - timeStart) / 1000.0f;

                                        TravelNodePath travelPath(0.1f, totalTime, (uint8)TravelNodePathType::transport, entry, true);
                                        travelPath.setPath({ *prevNode->getPosition(), *node->getPosition() });
                                        prevNode->setPathTo(node, travelPath);
                                        ppath.clear();
                                        ppath.push_back(pos);
                                        timeStart = p.second->TimeSeg;
                                    }
                                }

                                lPos = pos;
                            }
                        }

                        ppath.clear();
                    }
                }
            }
            else //Boats/Zepelins
            {
                //Loop over the path and connect stop locations.
                for (auto& p : path)
                {
                    WorldPosition pos = WorldPosition(p->mapid, p->x, p->y, p->z, 0);

                    if (prevNode)
                    {
                        ppath.push_back(pos);
                    }

                    if (p->delay > 0)
                    {
                        TravelNode* node = sTravelNodeMap.addNode(pos, data->name, true, true, true, entry);

                        WorldPosition exitPos = pos;

                        if (data->displayId == 3015)  //Boat
                            exitPos.setZ(exitPos.getZ() + 6.0f);
                        else if (data->displayId == 3031) //Zepelin
                            exitPos.setZ(exitPos.getZ() - 17.0f);
                        else if (data->displayId == 7087) //Moonspray
                            exitPos.setZ(exitPos.getZ() + 4.88f);

                        makeDockNode(node, exitPos, "dock");

                        if (!prevNode)
                        {
                            ppath.push_back(pos);
                        }
                        else
                        {
                            float rideDistance = PathLengthSameMap(ppath);
                            TravelNodePath travelPath(rideDistance, TransportRideTime(rideDistance, moveSpeed, data->moTransport.accelRate), (uint8)TravelNodePathType::transport, entry, true);
                            travelPath.setPath(ppath);
                            prevNode->setPathTo(node, travelPath);
                            ppath.clear();
                            ppath.push_back(pos);
                        }

                        prevNode = node;
                    }
                }

                if (prevNode)
                {
                    //Continue from start until first stop and connect to end.
                    for (auto& p : path)
                    {
                        WorldPosition pos = WorldPosition(p->mapid, p->x, p->y, p->z, 0);

                        //if (data->displayId == 3015)
                        //    pos.setZ(pos.getZ() + 6.0f);
                        //else if (data->displayId == 3031)
                        //    pos.setZ(pos.getZ() - 17.0f);

                        ppath.push_back(pos);

                        if (p->delay > 0)
                        {
                            TravelNode* node = sTravelNodeMap.getNode(pos, NULL, 5.0f);

                            if (node != prevNode) {
                                float rideDistance = PathLengthSameMap(ppath);
                                TravelNodePath travelPath(rideDistance, TransportRideTime(rideDistance, moveSpeed, data->moTransport.accelRate), (uint8)TravelNodePathType::transport, entry, true);
                                travelPath.setPath(ppath);

                                prevNode->setPathTo(node, travelPath);
                            }
                        }
                    }
                }
                ppath.clear();
            }
        }
    }
}

void TravelNodeMap::generateZoneMeanNodes()
{
    //Zone means   
    for (auto& [entry, dests] :sTravelMgr.GetExploreLocs())
    {
        std::vector<WorldPosition*> points;
        for (auto& dest : dests)
        {
            for (auto p : dest->GetPoints())
                if (!p->isUnderWater())
                    points.push_back(p);

            if (points.empty())
                points = dest->GetPoints();
        }

        WorldPosition  pos = WorldPosition(points, WP_MEAN_CENTROID);

        TravelNode* node = sTravelNodeMap.addNode(pos, pos.getAreaName(), true, true, false);
    }
}

void TravelNodeMap::addManualNodes()
{
    TravelNode* node;
    node = sTravelNodeMap.addNode(WorldPosition(0, -10416.45f, -3832.53f, -36.92f), "c1-Sunken Temple", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(0, -10408.70f, -3834.29f, -44.69f), "c2-Sunken Temple", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(0, -10325.23f, -3865.86f, -44.45f), "c3-Sunken Temple", true, false);
    //otherNode = sTravelNodeMap.addNode(WorldPosition(0, -10319.19f, -3868.16f, -40.90f), "c4-Sunken temple", true, false);

    node = sTravelNodeMap.addNode(WorldPosition(0, -11367.45f, 1617.10f, 71.22f), "c1-Deadmine exit", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(0, -11367.12f, 1610.48f, 76.63f), "c2-Deadmine exit", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(0, -11381.49f, 1584.11f, 82.10f), "c3-Deadmine exit", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(0, -11379.64f, 1578.79f, 87.84f), "c4-Deadmine exit", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(0, -11340.23f, 1571.61f, 94.44f), "c5-Deadmine exit", true, false);

    node = sTravelNodeMap.addNode(WorldPosition(1, -3034.70f, 144.04f, 70.87f), "c-Tauren start", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(1, -1424.04f, 2945.01f, 134.54f), "c-Maraudon", true, false);

    node = sTravelNodeMap.addNode(WorldPosition(1, 4158.01f, 877.60f, -20.68f), "c1-Blackfathom Deeps", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(1, 4156.60f, 909.89f, -20.97f), "c2-Blackfathom Deeps", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(1, 4157.46f, 916.44f, -17.40f), "c3-Blackfathom Deeps", true, false);

    node = sTravelNodeMap.addNode(WorldPosition(1, -3626.39f, 917.37f, 150.13f), "c1-Dire Maul", true, false);
    TravelNode* otherNode;
    otherNode = sTravelNodeMap.addNode(WorldPosition(1, -3628.08f, 919.55f, 137.84f), "c2-Dire Maul", true, false);
    node->setPathTo(otherNode);

    node = sTravelNodeMap.addNode(WorldPosition(1, -588.53f, -2037.69f, 57.60f), "c1-Wailing Caverns", true, false);

    node = sTravelNodeMap.addNode(WorldPosition(1, 7016.75f, -2153.84f, 595.09f), "c1-Timbermaw Hold", true, false);

#ifndef MANGOSBOT_ZERO
    node = sTravelNodeMap.addNode(WorldPosition(530, 571.10f, 6938.97f, -16.81f), "c1-Coilfang", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(530, 571.10f, 6938.97f, -15.20f), "c2-Coilfang", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(530, 651.07f, 6865.37f, -82.34f), "c3-Coilfang", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(530, 607.17f, 6908.68f, -49.20f), "c4-Coilfang", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(530, 574.68f, 6942.93f, -37.72f), "c5-Coilfang", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(530, 723.74f, 6865.78f, -74.10f), "c6-Coilfang", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(530, 731.57f, 6866.01f, -70.47f), "c7-Coilfang", true, false);
#endif

#ifdef MANGOSBOT_TWO
    //Teleport doodah
    node = sTravelNodeMap.addNode(WorldPosition(0, -7502.20f, -1152.98f, 269.55f), "c1-Blackrock Mountain", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(0, -7591.31f, -1114.44f, 249.91f), "c2-Blackrock Mountain", true, false);

    node = sTravelNodeMap.addNode(WorldPosition(609, 2390.02f, -5640.91f, 377.09f), "c1-Ebon Hold", true, false);
    otherNode = sTravelNodeMap.addNode(WorldPosition(609, 2383.65f, -5645.20f, 420.77f), "c2-Ebon Hold", true, false);

    TravelNodePath travelPath(0.1f, 3.0f, (uint8)TravelNodePathType::areaTrigger, 0, true);
    travelPath.setPath({*node->getPosition(), *otherNode->getPosition()});
    node->setPathTo(otherNode, travelPath);
    travelPath.setPath({*otherNode->getPosition(), *node->getPosition()});
    otherNode->setPathTo(node, travelPath);

    //Scourge gryphons.
    //These use HandleSpellClick
    node = sTravelNodeMap.addNode(WorldPosition(609, 2325.03f, -5659.60f, 382.24f), "c3-Ebon Hold", true, false, false, 29488);
    otherNode = sTravelNodeMap.addNode(WorldPosition(609, 2409.09f, -5722.37f, 154.00f), "c3-Scarlet Enclave", true, false, false, 29501);

    travelPath = TravelNodePath(0.1f, 3.0f, (uint8)TravelNodePathType::flightPath, 29488, true);
    travelPath.setPath({*node->getPosition(), *otherNode->getPosition()});
    node->setPathTo(otherNode, travelPath);
    travelPath = TravelNodePath(0.1f, 3.0f, (uint8)TravelNodePathType::flightPath, 29501, true);
    travelPath.setPath({*otherNode->getPosition(), *node->getPosition()});
    otherNode->setPathTo(node, travelPath);

    node = sTravelNodeMap.addNode(WorldPosition(609, 2348.58f, -5695.35f, 382.24f), "c4-Ebon Hold", true, false, false, 29488);
    otherNode = sTravelNodeMap.addNode(WorldPosition(609, 2402.86f, -5727.03f, 154.00f), "c4-Scarlet Enclave", true, false, false, 29501);

    travelPath = TravelNodePath(0.1f, 3.0f, (uint8)TravelNodePathType::flightPath, 29488, true);
    travelPath.setPath({*node->getPosition(), *otherNode->getPosition()});
    node->setPathTo(otherNode, travelPath);
    travelPath = TravelNodePath(0.1f, 3.0f, (uint8)TravelNodePathType::flightPath, 29501, true);
    travelPath.setPath({*otherNode->getPosition(), *node->getPosition()});
    otherNode->setPathTo(node, travelPath);

    node = sTravelNodeMap.addNode(WorldPosition(609, 2528.22f, -5580.44f, 162.02f), "c1-The Noxious Pass", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(609, 2538.35f, -5573.05f, 162.46f), "c2-The Noxious Pass", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(609, 2546.61f, -5563.89f, 162.88f), "c3-The Noxious Pass", true, false);
    node = sTravelNodeMap.addNode(WorldPosition(609, 2563.52f, -5547.79f, 163.27f), "c4-The Noxious Pass", true, false);
#endif
}

void TravelNodeMap::generateNodes()
{
    sLog.outString("-Generating Start nodes");
    generateStartNodes();
    sLog.outString("-Generating npc nodes");
    generateNpcNodes();
    sLog.outString("-Generating area trigger nodes");
    generateAreaTriggerNodes();
    sLog.outString("-Generating transport nodes");
    generateTransportNodes();
    sLog.outString("-Generating zone mean nodes");
    generateZoneMeanNodes();
    sLog.outString("-Generating static portal nodes");
    generatePortalNodes();
    sLog.outString("-Adding manually defined nodes");
    addManualNodes();
}

void TravelNodeMap::generateWalkPathMap(uint32 mapId, BarGoLink* bar)
{
    for (auto& startNode : sTravelNodeMap.getNodes(WorldPosition(mapId, 1, 1)))
    {
        if (bar)
        {
            m_nMapMtx.lock();
            bar->step();
            m_nMapMtx.unlock();
        }

        if (startNode->isLinked())
            continue;
        
        for (auto& endNode : sTravelNodeMap.getNodes(*startNode->getPosition(), 2000.0f))
        {
            if (endNode->isTransport() && endNode->isLinked())
                continue;

            if (startNode == endNode)
                continue;

            if (startNode->hasCompletePathTo(endNode))
                continue;

            if (startNode->getMapId() != endNode->getMapId())
                continue;

            startNode->buildPath(endNode, nullptr, false);
        }

        startNode->setLinked(true);
    }
}

void TravelNodeMap::generateWalkPaths()
{
    //Pathfinder
    std::vector<WorldPosition> ppath;

    std::map<uint32, bool> nodeMaps;

    uint32 nodes = 0;

    for (auto& startNode : sTravelNodeMap.getNodes())
    {
        nodes++;
        nodeMaps[startNode->getMapId()] = true;
    }

    BarGoLink bar(nodes);

    std::vector<std::future<void>> calculations;

    for (auto& map : nodeMaps)
    {
        uint32 mapId = map.first;
        calculations.push_back(std::async([this,mapId, &bar] { generateWalkPathMap(mapId, &bar); }));
    }

    for (uint32 i = 0; i < calculations.size(); i++)
    {
        calculations[i].wait();
    }

    sLog.outString(">> Generated paths for " SIZEFMTD " nodes.", sTravelNodeMap.getNodes().size());
}

void TravelNodeMap::generateHelperNodes(uint32 mapId, BarGoLink* bar)
{
    std::vector<TravelNode*> startNodes = getNodes(WorldPosition(mapId, 1, 1));

    std::vector<std::pair<WorldPosition, std::string>> places_to_reach;

    //Find all places we might want to reach.
    for (auto& node : startNodes)
    {
        if (node->isTransport())
            continue;

        if (node->getAreaTriggerId())
            continue;

        if (node->getRouteSize() > 1000)
            continue;

        places_to_reach.push_back(make_pair(GuidPosition(0, *node->getPosition()), node->getName()));
    }

    if (places_to_reach.empty() || startNodes.empty())
        return;

    for (auto& pos : places_to_reach)
    {
        std::vector<TravelNode*> startNodes = getNodes(WorldPosition(mapId, 1, 1));
        //Find closest 5 nodes.
        std::partial_sort(startNodes.begin(), startNodes.begin() + std::min(int(startNodes.size()), 5), startNodes.end(), [pos](TravelNode* i, TravelNode* j) {return i->fDist(pos.first) < j->fDist(pos.first); });

        bool found = false;

        for (uint8 i = 0; i < std::min(int(startNodes.size()), 5); i++)
        {
            TravelNode* node = startNodes[i];

            if (node->isTransport())
                continue;

            if (node->getAreaTriggerId())
                continue;

            if (node->getPosition()->canPathTo(pos.first, nullptr))
                continue;

            TravelNode* otherNode = getNode(pos.first, nullptr, 1.0f);

            if (otherNode && node->hasLinkTo(otherNode))
                continue;

            for (auto& path : *node->getPaths())
            {
                WorldPosition prevPoint;
                for (auto& ppoint : path.second.getPath())
                {
                    if (prevPoint && ppoint.sqDistance2d(prevPoint) < 100.0f)
                        continue;

                    prevPoint = ppoint;

                    if (!ppoint.canPathTo(pos.first, nullptr))
                        continue;

                    std::string name = node->getName() + " to " + pos.second;
                    sTravelNodeMap.addNode(ppoint, name, false, true);
                    found = true;

                    break;
                }

                if (found)
                    break;
            }

            if (found)
            {
                sTravelNodeMap.generateWalkPathMap(mapId, nullptr);
                break;
            }
        }

        if (!found) {
            std::string name = pos.second;
            sTravelNodeMap.addNode(pos.first, name, false, true);
        }

        m_nMapMtx.lock();
        bar->step();
        m_nMapMtx.unlock();
    }

    for (auto& node : startNodes)
    {
        if (!node->isTransport())
            node->setLinked(false);
    }

    sTravelNodeMap.generateWalkPathMap(mapId, nullptr);
}

void TravelNodeMap::generateHelperNodes()
{
    //Pathfinder
    std::vector<WorldPosition> ppath;

    std::map<uint32, bool> nodeMaps;

    uint32 old = sTravelNodeMap.getNodes().size();

    {
        BarGoLink bar(old);

        for (auto& startNode : sTravelNodeMap.getNodes())
        {
            bar.step();
            nodeMaps[startNode->getMapId()] = true;
        }
    }


    if (sTravelNodeMap.getNodes().size() > old)
    {
        sLog.outString("-Calculating walkable paths for %d new nodes.", uint32(sTravelNodeMap.getNodes().size() - old));
        generateWalkPaths();
    }

    uint32 places_to_reach = 0;

    for (auto& map : nodeMaps)
    {
        std::vector<TravelNode*> startNodes = getNodes(WorldPosition(map.first, 1, 1));
        //Find all places we might want to reach.
        for (auto& node : startNodes)
        {
            if (node->isTransport())
                continue;

            if (node->getAreaTriggerId())
                continue;

            if (node->getRouteSize() > 1000)
                continue;

            places_to_reach++;
        }
    }

    sLog.outString("-Finding new nodes to reach %d nodes that can currently not be properly reached.", places_to_reach);

    BarGoLink bar(places_to_reach);

    std::vector<std::future<void>> calculations;

    for (auto& map : nodeMaps)
    {
        uint32 mapId = map.first;
        calculations.push_back(std::async([this, mapId, &bar] { generateHelperNodes(mapId, &bar); }));
    }

    for (uint32 i = 0; i < calculations.size(); i++)
    {
        calculations[i].wait();
    }

    sLog.outString(">> Generated " SIZEFMTD " helpdernodes.", sTravelNodeMap.getNodes().size()-old);
}

void TravelNodeMap::generateTaxiPaths()
{
    for (uint32 i = 0; i < sTaxiPathStore.GetNumRows(); ++i)
    {
        TaxiPathEntry const* taxiPath = sTaxiPathStore.LookupEntry(i);

        if (!taxiPath)
            continue;

        TaxiNodesEntry const* startTaxiNode = sTaxiNodesStore.LookupEntry(taxiPath->from);

        if (!startTaxiNode)
            continue;

        TaxiNodesEntry const* endTaxiNode = sTaxiNodesStore.LookupEntry(taxiPath->to);

        if (!endTaxiNode)
            continue;

        if (startTaxiNode->map_id != endTaxiNode->map_id)
            continue;

        MapEntry const* mapEntry = sMapStore.LookupEntry(endTaxiNode->map_id);
        if (!mapEntry || mapEntry->Instanceable())
            continue;

        TaxiPathNodeList const& nodes = sTaxiPathNodesByPath[taxiPath->ID];

        if (nodes.empty())
            continue;

        bool invalidWaypointMap = false;
        for (auto& n : nodes)
        {
            if (n->mapid != startTaxiNode->map_id)
            {
                invalidWaypointMap = true;
                break;
            }
        }
        if (invalidWaypointMap)
            continue;

        WorldPosition startPos(startTaxiNode->map_id, startTaxiNode->x, startTaxiNode->y, startTaxiNode->z);
        WorldPosition endPos(endTaxiNode->map_id, endTaxiNode->x, endTaxiNode->y, endTaxiNode->z);

        TravelNode* startNode = sTravelNodeMap.getNode(startPos, nullptr, 15.0f);
        TravelNode* endNode = sTravelNodeMap.getNode(endPos, nullptr, 15.0f);

        if (!startNode || !endNode)
            continue;

        std::vector<WorldPosition> ppath;

        if (startNode->fDist(WorldPosition(nodes.front()->mapid, nodes.front()->x, nodes.front()->y, nodes.front()->z, 0.0)) > 0.1f)
            ppath.push_back(*startNode->getPosition());

        for (auto& n : nodes)
            ppath.push_back(WorldPosition(n->mapid, n->x, n->y, n->z, 0.0));

        if (endNode->fDist(ppath.back()) > 0.1f)
            ppath.push_back(*endNode->getPosition());

        float totalTime = startPos.getPathLength(ppath) / TaxiFlightSpeed;

        TravelNodePath travelPath(PathLengthSameMap(ppath), totalTime, (uint8)TravelNodePathType::flightPath, i, true);
        travelPath.setPath(ppath);

        startNode->setPathTo(endNode, travelPath);
    }
}

void TravelNodeMap::removeLowNodes()
{
    std::vector<TravelNode*> goodNodes;
    std::vector<TravelNode*> remNodes;
    for (auto& node : sTravelNodeMap.getNodes())
    {
        if (!node->getPosition()->isOverworld())
            continue;

        if (std::find(goodNodes.begin(), goodNodes.end(), node) != goodNodes.end())
            continue;

        if (std::find(remNodes.begin(), remNodes.end(), node) != remNodes.end())
            continue;

        std::vector<TravelNode*> nodes = node->getNodeMap(true);

        if (nodes.size() < 5)
            remNodes.insert(remNodes.end(), nodes.begin(), nodes.end());
        else
            goodNodes.insert(goodNodes.end(), nodes.begin(), nodes.end());
    }

    for (auto& node : remNodes)
        sTravelNodeMap.removeNode(node);

    sLog.outString("-Removed %d nodes had below 5 connections to other nodes.", (uint32)remNodes.size());
}

void TravelNodeMap::removeUselessPathMap(uint32 mapId)
{
    //Clean up node links
    for (auto& startNode : sTravelNodeMap.getNodes(WorldPosition(mapId, 1, 1)))
    {
        for (auto& path : *startNode->getPaths())
            if (path.second.getComplete() && startNode->hasLinkTo(path.first))
                MANGOS_ASSERT(true);
    }
    uint32 it = 0, rem = 0;
    while (true)
    {
        uint32 rem = 0;
        //Clean up node links
        for (auto& startNode : sTravelNodeMap.getNodes(WorldPosition(mapId, 1, 1)))
        {
            if (startNode->cropUselessLinks())
                rem++;
        }

        for (auto& startNode : sTravelNodeMap.getNodes(WorldPosition(mapId, 1, 1)))
        {
            startNode->clearRoutes();
        }

        if (!rem)
            break;

        hasToSave = true;

        it++;

        sLog.outDetail("MapId %d Iteration %d, removed %d", mapId, it, rem);
    }
}

void TravelNodeMap::removeUselessPaths()
{
    //Pathfinder
    std::vector<WorldPosition> ppath;

    std::map<uint32, bool> nodeMaps;

    for (auto& startNode : sTravelNodeMap.getNodes())
    {
        nodeMaps[startNode->getMapId()] = true;
    }

    std::vector<std::future<void>> calculations;

    BarGoLink bar(nodeMaps.size());
    for (auto& map : nodeMaps)
    {
        uint32 mapId = map.first;
        calculations.push_back(std::async([this, mapId] { removeUselessPathMap(mapId); }));
        bar.step();
    }

    BarGoLink bar2(calculations.size());
    for (uint32 i = 0; i < calculations.size(); i++)
    {
        calculations[i].wait();
        bar2.step();
    }
}

void TravelNodeMap::calculatePathCosts()
{   
    BarGoLink bar(sTravelNodeMap.getNodes().size());

    std::vector<std::future<void>> calculations;

    for (auto& startNode : sTravelNodeMap.getNodes())
    {
        bar.step();

        for (auto& path : *startNode->getLinks())
        {
            TravelNodePath* nodePath = path.second;

            if (path.second->getPathType() != TravelNodePathType::walk)
                continue;

            if (nodePath->getCalculated())
                continue;

            calculations.push_back(std::async([nodePath] {nodePath->calculateCost(); }));
        }
    }

    BarGoLink bar2(calculations.size());
    for (uint32 i = 0; i < calculations.size(); i++)
    {
        bar2.step();
        calculations[i].wait();
    }

    sLog.outString(">> Calculated cost for " SIZEFMTD " paths.", calculations.size());

    if (calculations.size()) //Repeat until we have all paths calculated.
        calculatePathCosts();
}

void TravelNodeMap::generatePaths(bool helpers)
{
    sTravelMgr.SetMobAvoidArea();

    sLog.outString("-Calculating walkable paths");
    generateWalkPaths();

    if (helpers)
    {
        sLog.outString("-Generating helper nodes");
        generateHelperNodes();
    }

    sLog.outString("-Removing useless nodes");
    removeLowNodes();
    sLog.outString("-Removing useless paths");
    removeUselessPaths();

    printMap();

    sLog.outString("-Calculating path costs");
    calculatePathCosts();
    sLog.outString("-Generating taxi paths");
    generateTaxiPaths();
}

void TravelNodeMap::generateAll()
{
    if (hasToGen || hasToFullGen)
        LoadMaps();

    if (hasToFullGen)
        generateNodes();

    sLog.outString("-Calculating mapoffset");
    calcMapOffset();

    sLog.outString("-Generating maptransfers");
    sTravelMgr.LoadMapTransfers();

    if (hasToGen || hasToFullGen)
    {
        generatePaths(false);
        hasToGen = false;
        hasToFullGen = false;
        hasToSave = true;
    }

    sLog.outString("-Calculating coverage"); //This prevents crashes when bots from multiple maps try to calculate this on the fly.
    calculateCoverage();
}

void TravelNodeMap::calculateCoverage()
{
    for (auto& node : m_nodes)
        node->hasRouteTo(node);
}

void TravelNodeMap::printMap()
{
    if (!sPlayerbotAIConfig.hasLog("travelNodes.csv") && !sPlayerbotAIConfig.hasLog("travelPaths.csv"))
        return;

    printf("\r [Qgis] \r\x3D");
    fflush(stdout);

    sPlayerbotAIConfig.openLog("travelNodes.csv", "w");
    sPlayerbotAIConfig.openLog("travelPaths.csv", "w");

    std::vector<TravelNode*> anodes = getNodes();

    uint32 nr = 0;

    for (auto& node : anodes)
    {
        node->print(hasToSave);
    }
}

void TravelNodeMap::printNodeStore()
{
    std::string nodeStore = "TravelNodeStore.h";

    if (!sPlayerbotAIConfig.hasLog(nodeStore))
        return;

    printf("\r [Map] \r\x3D");
    fflush(stdout);

    sPlayerbotAIConfig.openLog(nodeStore, "w");

    std::unordered_map<TravelNode*, uint32> saveNodes;

    std::vector<TravelNode*> anodes = getNodes();

    sPlayerbotAIConfig.log(nodeStore, "#pragma once");
    sPlayerbotAIConfig.log(nodeStore, "#include \"TravelMgr.h\"");
    sPlayerbotAIConfig.log(nodeStore, "namespace ai");
    sPlayerbotAIConfig.log(nodeStore, "    {");
    sPlayerbotAIConfig.log(nodeStore, "    class TravelNodeStore");
    sPlayerbotAIConfig.log(nodeStore, "    {");
    sPlayerbotAIConfig.log(nodeStore, "    public:");
    sPlayerbotAIConfig.log(nodeStore, "    static void loadNodes()");
    sPlayerbotAIConfig.log(nodeStore, "    {");
    sPlayerbotAIConfig.log(nodeStore, "        TravelNode** nodes = new TravelNode*[%d];", (uint32)anodes.size());

    for (uint32 i = 0; i < anodes.size(); i++)
    {
        TravelNode* node = anodes[i];

        std::ostringstream out;

        std::string name = node->getName();
        name.erase(remove(name.begin(), name.end(), '\"'), name.end());

        //        struct addNode {uint32 node; WorldPosition point; std::string name; bool isPortal; bool isTransport; uint32 transportId; };
        out << std::fixed << std::setprecision(2) << "        addNodes.push_back(addNode{" << i << ",";
        out << "WorldPosition(" << node->getMapId() << ", " << node->getX() << "f, " << node->getY() << "f, " << node->getZ() << "f, " << node->getO() << "f),";
        out << "\"" << name << "\"";
        if (node->isTransport())
            out << "," << (node->isTransport() ? "true" : "false") << "," << node->getTransportId();
        out << "});";

        /*
                out << std::fixed << std::setprecision(2) << "        nodes[" << i << "] = sTravelNodeMap.addNode(&WorldPosition(" << node->getMapId() << "," << node->getX() << "f," << node->getY() << "f," << node->getZ() << "f,"<< node->getO() <<"f), \""
                    << name << "\", " << (node->isImportant() ? "true" : "false") << ", true";
                if (node->isTransport())
                    out << "," << (node->isTransport() ? "true" : "false") << "," << node->getTransportId();

                out << ");";
                */
        sPlayerbotAIConfig.logRaw(nodeStore, out.str());

        saveNodes.insert(std::make_pair(node, i));
    }

    for (uint32 i = 0; i < anodes.size(); i++)
    {
        TravelNode* node = anodes[i];

        for (auto& Link : *node->getLinks())
        {
            std::ostringstream out;

            //        struct linkNode { uint32 node1; uint32 node2; float distance; float extraCost; bool isPortal; bool isTransport; uint32 maxLevelMob; uint32 maxLevelAlliance; uint32 maxLevelHorde; float swimDistance; };

            out << std::fixed << std::setprecision(2) << "        linkNodes3.push_back(linkNode3{" << i << "," << saveNodes.find(Link.first)->second << ",";
            out << Link.second->print() << "});";

            //out << std::fixed << std::setprecision(1) << "        nodes[" << i << "]->setPathTo(nodes[" << saveNodes.find(Link.first)->second << "],TravelNodePath(";
            //out << Link.second->print() << "), true);";
            sPlayerbotAIConfig.logRaw(nodeStore, out.str());
        }
    }

    sPlayerbotAIConfig.log(nodeStore, "	}");
    sPlayerbotAIConfig.log(nodeStore, "};");
    sPlayerbotAIConfig.log(nodeStore, "}");

    printf("\r [Done] \r\x3D");
    fflush(stdout);
}

void TravelNodeMap::saveNodeStore(bool force)
{
    if (!hasToSave && !force)
        return;

    hasToSave = false;

    WorldDatabase.BeginTransaction();

    WorldDatabase.PExecute("DELETE FROM ai_playerbot_travelnode");
    WorldDatabase.PExecute("DELETE FROM ai_playerbot_travelnode_link");
    WorldDatabase.PExecute("DELETE FROM ai_playerbot_travelnode_path");

    WorldDatabase.CommitTransaction();

    std::unordered_map<TravelNode*, uint32> saveNodes;
    std::vector<TravelNode*> anodes = sTravelNodeMap.getNodes();

    std::sort(anodes.begin(), anodes.end(), [](TravelNode* i, TravelNode* j) {return i->getName() + std::to_string(i->getMapId()) + std::to_string(i->getX()) < j->getName() + std::to_string(j->getMapId()) + std::to_string(j->getX()); });

    WorldDatabase.BeginTransaction();

    BarGoLink bar(anodes.size());
    for (uint32 i = 0; i < anodes.size(); i++)
    {
        TravelNode* node = anodes[i];

        std::string name = node->getName();
        name.erase(remove(name.begin(), name.end(), '\''), name.end());

        WorldDatabase.PExecute("INSERT INTO `ai_playerbot_travelnode` (`id`, `name`, `map_id`, `x`, `y`, `z`, `linked`) VALUES ('%u', '%s', '%d', '%f', '%f', '%f', '%d')"
            , i, name.c_str(), node->getMapId(), node->getX(), node->getY(), node->getZ(), (node->isLinked() ? 1 : 0));

        saveNodes.insert(std::make_pair(node, i));

        bar.step();
    }

    WorldDatabase.CommitTransaction();

    sLog.outString(">> Saved " SIZEFMTD " travelNodes.", anodes.size());

    {
        uint32 paths = 0, points = 0;
        BarGoLink bar(anodes.size());

        WorldDatabase.BeginTransaction();

        for (uint32 i = 0; i < anodes.size(); i++)
        {
            TravelNode* node = anodes[i];

            std::vector<std::pair<TravelNode*, TravelNodePath*>> links;

            for (auto& link : *node->getLinks())
                links.push_back(std::make_pair(link.first, link.second));

            std::sort(links.begin(), links.end(), [](std::pair<TravelNode*, TravelNodePath*> i, std::pair<TravelNode*, TravelNodePath*> j) {return i.first->getName() + std::to_string(i.first->getMapId()) + std::to_string(i.first->getX()) < j.first->getName() + std::to_string(j.first->getMapId()) + std::to_string(j.first->getX()); });

            for (auto& link : links)
            {
                TravelNodePath* path = link.second;

                WorldDatabase.PExecute("INSERT INTO `ai_playerbot_travelnode_link` (`node_id`, `to_node_id`,`type`,`object`,`distance`,`swim_distance`, `extra_cost`,`calculated`, `max_creature_0`,`max_creature_1`,`max_creature_2`) VALUES ('%d','%d', '%d', '%lu', '%f', '%f', '%f', '%d', '%d', '%d', '%d')"
                    , i
                    , saveNodes.find(link.first)->second
                    , uint8(path->getPathType())
                    , path->getPathObject()
                    , path->getDistance()
                    , path->getSwimDistance()
                    , path->getExtraCost()
                    , (path->getCalculated() ? 1 : 0)
                    , path->getMaxLevelCreature()[0]
                    , path->getMaxLevelCreature()[1]
                    , path->getMaxLevelCreature()[2]);

                paths++;

                std::vector<WorldPosition> ppath = path->getPath();

                for (uint32 j = 0; j < ppath.size(); j++)
                {
                    WorldPosition point = ppath[j];
                    WorldDatabase.PExecute("INSERT INTO `ai_playerbot_travelnode_path` (`node_id`, `to_node_id`, `nr`, `map_id`, `x`, `y`, `z`) VALUES ('%d', '%d', '%d','%d', '%f', '%f', '%f')"
                        , i
                        , saveNodes.find(link.first)->second
                        , j
                        , point.getMapId()
                        , point.getX()
                        , point.getY()
                        , point.getZ());

                    points++;
                }
            }

            bar.step();
        }

        WorldDatabase.CommitTransaction();

        sLog.outString(">> Saved %d travelNode Paths, %d points.", paths,points);
    }
}

void TravelNodeMap::loadNodeStore()
{    
    std::string query = "SELECT id, name, map_id, x, y, z, linked FROM ai_playerbot_travelnode";

    std::unordered_map<uint32, TravelNode*> saveNodes;   

    {
        auto result = WorldDatabase.PQuery("%s", query.c_str());

        if (result)
        {
            BarGoLink bar(result->GetRowCount());
            do
            {
                Field* fields = result->Fetch();
                bar.step();

                TravelNode* node = addNode(WorldPosition(fields[2].GetUInt32(), fields[3].GetFloat(), fields[4].GetFloat(), fields[5].GetFloat()), fields[1].GetCppString(), true);

                if (fields[6].GetBool())
                    node->setLinked(true);
                else
                    hasToGen = true;

                saveNodes.insert(std::make_pair(fields[0].GetUInt32(), node));

            } while (result->NextRow());

            sLog.outString(">> Loaded " SIZEFMTD " travelNodes.", saveNodes.size());
        }
        else
        {
            hasToFullGen = true;
            sLog.outString();
            sLog.outErrorDb(">> Error loading travelNodes.");
            return;
        }
    }

    {
        //                     0        1          2    3      4         5              6          7          8               9             10 
        std::string query = "SELECT node_id, to_node_id,type,object,distance,swim_distance, extra_cost,calculated, max_creature_0,max_creature_1,max_creature_2 FROM ai_playerbot_travelnode_link";

        auto result = WorldDatabase.PQuery("%s", query.c_str());

        if (result)
        {
            BarGoLink bar(result->GetRowCount());
            do
            {
                Field* fields = result->Fetch();
                bar.step();

                TravelNode* startNode = saveNodes.find(fields[0].GetUInt32())->second;
                TravelNode* endNode = saveNodes.find(fields[1].GetUInt32())->second;

                if (!startNode || !endNode)
                    continue;

                uint8 const linkType = fields[2].GetUInt8();
                if (TravelNodePathType(linkType) == TravelNodePathType::flightPath)
                {
                    MapEntry const* destMap = sMapStore.LookupEntry(endNode->getMapId());
                    if (startNode->getMapId() != endNode->getMapId() || !destMap || destMap->Instanceable())
                        continue;
                }

                startNode->setPathTo(endNode, TravelNodePath(fields[4].GetFloat(), fields[6].GetFloat(), linkType, fields[3].GetUInt64(), fields[7].GetBool(), { fields[8].GetUInt8(),fields[9].GetUInt8(),fields[10].GetUInt8() }, fields[5].GetFloat()), true);

                if (!fields[7].GetBool())
                    hasToGen = true;

            } while (result->NextRow());

            sLog.outString(">> Loaded " SIZEFMTD " travelNode paths.", result->GetRowCount());
        }
        else
        {
            sLog.outString();
            sLog.outErrorDb(">> Error loading travelNode links.");
        }
    }

    {
        //                     0        1           2   3      4   5  6
        std::string query = "SELECT node_id, to_node_id, nr, map_id, x, y, z FROM ai_playerbot_travelnode_path order by node_id, to_node_id, nr";

        auto result = WorldDatabase.PQuery("%s", query.c_str());

        if (result)
        {
            BarGoLink bar(result->GetRowCount());
            do
            {
                Field* fields = result->Fetch();
                bar.step();

                TravelNode* startNode = saveNodes.find(fields[0].GetUInt32())->second;
                TravelNode* endNode = saveNodes.find(fields[1].GetUInt32())->second;

                if (!startNode || !endNode || !startNode->hasPathTo(endNode))
                    continue;

                TravelNodePath* path = startNode->getPathTo(endNode);

                std::vector<WorldPosition> ppath = path->getPath();
                ppath.push_back(WorldPosition(fields[3].GetUInt32(), fields[4].GetFloat(), fields[5].GetFloat(), fields[6].GetFloat()));

                path->setPath(ppath);

                if (path->getCalculated())
                    path->setComplete(true);

            } while (result->NextRow());

            sLog.outString(">> Loaded " SIZEFMTD " travelNode paths points.", result->GetRowCount());
        }
        else
        {
            sLog.outString();
            sLog.outErrorDb(">> Error loading travelNode paths.");
        }

        //Hotfix inverses transport paths. No longer needed if using db data after (todo date when refreshing next nodes)

        for (auto& node : getNodes())
        {
            for (auto& [endNode, path] : *node->getPaths())
            {
                if (path.getPathType() != TravelNodePathType::transport)
                    continue;

                if (path.getPath().empty())
                    continue;

                if (path.getPath().front() == *node->getPosition() || path.getPath().back() == *endNode->getPosition())
                    continue;

                if (path.getPath().front() != *endNode->getPosition() || path.getPath().back() != *node->getPosition())
                    continue;
                
                std::vector<WorldPosition> newPath = path.getPath();
                std::reverse(newPath.begin(), newPath.end());
                path.setPath(newPath);
            }
        }

        // Normalize empty and corrupt-endpoint GAMEOBJECT_TYPE_TRANSPORT (type 11: elevators, lifts, doors, trams)
        // links in-memory so one-way missing/corrupt DB rows (e.g., Undervator 1626->1625, 1627->1628, 1629->1630,
        // Thunder Bluff Mesa Elevators, Deeprun Tram returns) never vanish during route construction.
        // Leaves GAMEOBJECT_TYPE_MO_TRANSPORT (boats/zeppelins) and entry-0 dock connectors untouched.
        uint32 normalizedTransports = 0;
        for (auto& node : getNodes())
        {
            for (auto& [endNode, path] : *node->getPaths())
            {
                if (path.getPathType() != TravelNodePathType::transport || !path.getPathObject())
                    continue;

                if (node->getMapId() != endNode->getMapId())
                    continue;

                GameObjectInfo const* goInfo = sGOStorage.LookupEntry<GameObjectInfo>((uint32)path.getPathObject());
                if (!goInfo || goInfo->type != GAMEOBJECT_TYPE_TRANSPORT)
                    continue;

                const std::vector<WorldPosition> curPath = path.getPath();
                const WorldPosition startPt = *node->getPosition();
                const WorldPosition endPt = *endNode->getPosition();

                if (curPath.size() < 2)
                {
                    std::vector<WorldPosition> fixedPath;
                    if (endNode->hasPathTo(node))
                    {
                        TravelNodePath* revPath = endNode->getPathTo(node);
                        if (revPath && revPath->getPathType() == TravelNodePathType::transport &&
                            revPath->getPathObject() == path.getPathObject())
                        {
                            const std::vector<WorldPosition> revPts = revPath->getPath();
                            if (revPts.size() >= 2 &&
                                revPts.front().getMapId() == endPt.getMapId() &&
                                revPts.back().getMapId() == startPt.getMapId() &&
                                revPts.front().distance(endPt) <= 10.0f &&
                                revPts.back().distance(startPt) <= 10.0f)
                            {
                                fixedPath = revPts;
                                std::reverse(fixedPath.begin(), fixedPath.end());
                            }
                        }
                    }

                    if (fixedPath.size() < 2)
                        fixedPath = { startPt, endPt };

                    path.setPath(fixedPath);
                    path.setComplete(true);
                    ++normalizedTransports;
                }
                else if (curPath.front().getMapId() != startPt.getMapId() ||
                         curPath.back().getMapId() != endPt.getMapId() ||
                         curPath.front().distance(startPt) > 5.0f ||
                         curPath.back().distance(endPt) > 5.0f)
                {
                    path.setPath({ startPt, endPt });
                    path.setComplete(true);
                    ++normalizedTransports;
                }
            }
        }

        if (normalizedTransports)
            sLog.outString(">> Normalized %u empty/corrupt elevator/transport travel paths.", normalizedTransports);

        //Hotfix taxipaths not starting at nodes. No longer needed if using db data after (todo date when refreshing next nodes)
        for (auto& node : getNodes())
        {
            for (auto& [endNode, path] : *node->getPaths())
            {
                if (path.getPathType() != TravelNodePathType::flightPath)
                    continue;

                if (path.getPath().empty())
                    continue;

                if (path.getPath().front() == *node->getPosition() || path.getPath().back() == *endNode->getPosition())
                    continue;

                std::vector<WorldPosition> oldPath = path.getPath();
                std::vector<WorldPosition> newPath;
                
                newPath.push_back(*node->getPosition());
                    
                newPath.insert(newPath.end(), oldPath.begin(), oldPath.end());

                newPath.push_back(*endNode->getPosition());
                
                path.setPath(newPath);
            }
        }

        uint32 repaired = 0, keptAsStored = 0;
        std::ostringstream keptDetail;

        for (auto& node : getNodes())
        {
            for (auto& [endNode, path] : *node->getPaths())
            {
                if (path.getPath().size() < 2)
                    continue;

                TravelNodePathType pathType = path.getPathType();

                if (pathType != TravelNodePathType::transport && pathType != TravelNodePathType::flightPath)
                    continue;

                float length = PathLengthSameMap(path.getPath());

                if (!std::isfinite(length) || length <= 0.0f || length > 100000.0f)
                {
                    keptAsStored++;
                    continue;
                }

                if (pathType == TravelNodePathType::flightPath)
                {
                    if (!sTaxiPathStore.LookupEntry((uint32)path.getPathObject()))
                    {
                        keptAsStored++;
                        continue;
                    }

                    float flightCost = length / TaxiFlightSpeed;

                    if (std::fabs(path.getDistance() - length) < 0.5f && std::fabs(path.getExtraCost() - flightCost) < 0.5f)
                        continue;

                    path.setDistance(length);
                    path.setExtraCost(flightCost);
                    repaired++;
                    continue;
                }

                bool unmeasured = path.getDistance() <= 0.2f && path.getExtraCost() <= 0.05f;
                bool broken = !std::isfinite(path.getExtraCost()) || path.getExtraCost() > 86400.0f;

                if (!unmeasured && !broken)
                    continue;

                GameObjectInfo const* goInfo = sGOStorage.LookupEntry<GameObjectInfo>((uint32)path.getPathObject());

                if (!goInfo || goInfo->moTransport.moveSpeed == 0)
                {
                    keptDetail << "   " << node->getName() << " -> " << endNode->getName() << " type=" << (uint32)pathType << " object=" << path.getPathObject() << " distance=" << path.getDistance() << " cost=" << path.getExtraCost() << " points=" << path.getPath().size() << "\n";
                    keptAsStored++;
                    continue;
                }

                path.setDistance(length);
                path.setExtraCost(TransportRideTime(length, goInfo->moTransport.moveSpeed, goInfo->moTransport.accelRate));
                repaired++;
            }
        }

        if (keptAsStored)
            sLog.outString(">> %u travel links left as stored (no transport speed):%s", keptAsStored, keptDetail.str().c_str());

        if (repaired)
        {
            hasToSave = true;
            sLog.outString(">> Repaired %u travel link costs.", repaired);
        }
    }

    // Surgical, idempotent Classic dungeon & corpse-run travelnode graph repairs.
    // Runs on-demand Recast/Detour buildPath ONLY for missing edges (never triggers full-world generateAll/removeLowNodes)
    // and persists once via hasToSave so subsequent boots are a 0 ms no-op.
    {
        uint32 addedDungeonNodes = 0;
        uint32 addedDungeonLinks = 0;
        uint32 removedHazardLinks = 0;

        auto findNodeNear = [this](uint32 mapId, float x, float y, float z, float maxDist) -> TravelNode*
        {
            auto mapIt = m_map_nodes.find(mapId);
            if (mapIt == m_map_nodes.end())
                return nullptr;

            WorldPosition target(mapId, x, y, z);
            TravelNode* best = nullptr;
            float bestDist = maxDist;
            for (TravelNode* n : mapIt->second)
            {
                if (!n)
                    continue;
                float const d = n->getPosition()->distance(target);
                if (d < bestDist)
                {
                    bestDist = d;
                    best = n;
                }
            }
            return best;
        };

        auto ensureNode = [&](uint32 mapId, std::string const& name, float x, float y, float z, float matchDist = 12.0f) -> TravelNode*
        {
            if (TravelNode* existing = findNodeNear(mapId, x, y, z, matchDist))
                return existing;

            TravelNode* created = addNode(WorldPosition(mapId, x, y, z), name, true);
            if (created)
            {
                created->setLinked(true);
                ++addedDungeonNodes;
            }
            return created;
        };

        auto hasUpwardCliffJump = [&](TravelNodePath* path, uint32 mapId) -> bool
        {
            if (!path || mapId == 0 || mapId == 1)
                return false;

            std::vector<WorldPosition> const& pts = path->getPath();
            for (size_t i = 1; i < pts.size(); ++i)
            {
                if (pts[i - 1].getMapId() != mapId || pts[i].getMapId() != mapId)
                    continue;
                float const dz = pts[i].getZ() - pts[i - 1].getZ();
                if (dz > 15.0f && pts[i - 1].sqDistance2d(pts[i]) <= 400.0f)
                    return true;
            }
            return false;
        };

        auto ensureBidirLink = [&](TravelNode* a, TravelNode* b) -> bool
        {
            if (!a || !b || a == b)
                return false;

            uint32 const mapId = a->getMapId();
            bool const haveAB = a->hasLinkTo(b) && a->hasCompletePathTo(b) && a->getPathTo(b)->getPath().size() >= 2 &&
                !hasUpwardCliffJump(a->getPathTo(b), mapId);
            bool const haveBA = b->hasLinkTo(a) && b->hasCompletePathTo(a) && b->getPathTo(a)->getPath().size() >= 2 &&
                !hasUpwardCliffJump(b->getPathTo(a), mapId);
            if (haveAB && haveBA)
                return true;

            if (!haveAB && a->hasPathTo(b))
                a->removeLinkTo(b, true);
            if (!haveBA && b->hasPathTo(a))
                b->removeLinkTo(a, true);

            if (!haveAB)
                a->buildPath(b, nullptr, true);
            if (!b->hasLinkTo(a) || !b->hasCompletePathTo(a))
                b->buildPath(a, nullptr, true);

            bool const okAB = a->hasLinkTo(b) && a->hasCompletePathTo(b) && a->getPathTo(b)->getPath().size() >= 2 &&
                !hasUpwardCliffJump(a->getPathTo(b), mapId);
            bool const okBA = b->hasLinkTo(a) && b->hasCompletePathTo(a) && b->getPathTo(a)->getPath().size() >= 2 &&
                !hasUpwardCliffJump(b->getPathTo(a), mapId);

            if (!okAB && a->hasPathTo(b))
                a->removeLinkTo(b, true);
            if (!okBA && b->hasPathTo(a))
                b->removeLinkTo(a, true);

            if (okAB)
            {
                a->getPathTo(b)->setCalculated(true);
                if (!haveAB)
                    ++addedDungeonLinks;
            }
            if (okBA)
            {
                b->getPathTo(a)->setCalculated(true);
                if (!haveBA)
                    ++addedDungeonLinks;
            }

            if (!okAB || !okBA)
            {
                sLog.outString(">> Dungeon travelnode link incomplete: %s (map %u) <-> %s (okAB=%u, okBA=%u)",
                    a->getName().c_str(), a->getMapId(), b->getName().c_str(), okAB ? 1u : 0u, okBA ? 1u : 0u);
            }
            return okAB && okBA;
        };

        // 1. Silverpine Forest (map 0): connect Sepulcher GY to SFK exit via the Silverpine road
        //    (Olsens Farthing / Silverpine Forest road / Pyrewood Village) instead of crossing the mountain ridge,
        //    and keep Berens Peril <-> SFK exit symmetric.
        TravelNode* sepulcherGy    = findNodeNear(0,  476.2f, 1595.9f, 126.7f, 15.0f);
        TravelNode* silverpineRoad = findNodeNear(0,  363.0f, 1275.4f,  80.0f, 15.0f);
        TravelNode* olsensFarthing = findNodeNear(0,  149.1f, 1489.5f, 114.5f, 15.0f);
        TravelNode* pyrewood       = findNodeNear(0, -397.5f, 1543.6f,  17.2f, 15.0f);
        TravelNode* sfkExit        = findNodeNear(0, -233.0f, 1567.5f,  76.9f, 15.0f);
        TravelNode* berensPeril    = findNodeNear(0, -457.8f,  879.7f,  99.1f, 15.0f);
        if (sepulcherGy && silverpineRoad)
            ensureBidirLink(sepulcherGy, silverpineRoad);
        if (sepulcherGy && olsensFarthing)
            ensureBidirLink(sepulcherGy, olsensFarthing);
        if (silverpineRoad && olsensFarthing)
            ensureBidirLink(silverpineRoad, olsensFarthing);
        if (sfkExit)
        {
            if (olsensFarthing)
            {
                // Olsens Farthing -> SFK exit is 390y across a steep ridge (>296y single-query Detour limit);
                // bots already route cleanly along Silverpine Road -> Pyrewood Village -> SFK exit.
                if (olsensFarthing->hasPathTo(sfkExit) && !olsensFarthing->hasCompletePathTo(sfkExit))
                    olsensFarthing->removeLinkTo(sfkExit, true);
                if (sfkExit->hasPathTo(olsensFarthing) && !sfkExit->hasCompletePathTo(olsensFarthing))
                    sfkExit->removeLinkTo(olsensFarthing, true);
            }
            if (pyrewood)
                ensureBidirLink(pyrewood, sfkExit);
            if (berensPeril)
                ensureBidirLink(berensPeril, sfkExit);
        }

        // 2. Wailing Caverns (map 43): add South Fork, Pythas Hall, Anacondra S/N, West Ridge, and Upper Bridge;
        //    replace the 1,360y pit detour and 42y cliff-drop links once clean upper links verify.
        TravelNode* wcEntrance  = findNodeNear(43, -158.4f,  131.6f,  -74.3f, 15.0f);
        TravelNode* wcKresh     = findNodeNear(43,  -64.4f,  319.1f, -106.7f, 15.0f);
        TravelNode* wcCobrahn   = findNodeNear(43, -151.1f,  414.4f,  -72.6f, 15.0f);
        TravelNode* wcPythas    = findNodeNear(43,   36.8f, -241.1f,  -79.5f, 15.0f);
        TravelNode* wcSkum      = findNodeNear(43, -283.6f, -310.9f,  -69.2f, 15.0f);
        TravelNode* wcSerpentis = findNodeNear(43, -118.8f,  -25.1f,  -28.5f, 15.0f);
        if (wcEntrance && wcKresh && wcPythas && wcSkum && wcSerpentis)
        {
            TravelNode* wcSouthFork   = ensureNode(43, "WC South Fork",        -159.7f,   77.7f, -75.3f);
            TravelNode* wcPythasHall  = ensureNode(43, "WC Pythas Hall",       -107.7f,  -75.8f, -69.7f);
            TravelNode* wcAnaSouth    = ensureNode(43, "Lady Anacondra South",  -70.8f,  120.1f, -89.7f);
            TravelNode* wcAnaNorth    = ensureNode(43, "Lady Anacondra North",  -55.3f,  274.7f, -92.8f);
            TravelNode* wcWestRidge   = ensureNode(43, "WC West Ridge",        -307.3f, -159.9f, -60.1f);
            TravelNode* wcUpperBridge = ensureNode(43, "WC Upper Bridge",      -242.5f,   56.8f, -50.6f);

            bool const pythasCorridorOk =
                ensureBidirLink(wcEntrance, wcSouthFork) &&
                ensureBidirLink(wcSouthFork, wcPythasHall) &&
                ensureBidirLink(wcPythasHall, wcPythas);

            ensureBidirLink(wcEntrance, wcAnaSouth);
            ensureBidirLink(wcAnaSouth, wcAnaNorth);
            ensureBidirLink(wcAnaNorth, wcKresh);
            if (wcCobrahn)
                ensureBidirLink(wcAnaNorth, wcCobrahn);

            // Mirror the existing pit-free upper-ramp Skum -> Serpentis (674.9y, min_z=-69.2) path in reverse
            // so Serpentis -> Skum stays on the upper cavern ledge without ever descending into the -105 pit.
            if (wcSkum->hasCompletePathTo(wcSerpentis) && !wcSerpentis->hasCompletePathTo(wcSkum))
            {
                TravelNodePath* skumToSerp = wcSkum->getPathTo(wcSerpentis);
                std::vector<WorldPosition> revPts = skumToSerp->getPath();
                if (revPts.size() >= 2)
                {
                    std::reverse(revPts.begin(), revPts.end());
                    TravelNodePath revPath(*skumToSerp);
                    revPath.setPath(revPts);
                    revPath.setComplete(true);
                    revPath.setCalculated(true);
                    wcSerpentis->setPathTo(wcSkum, revPath, true);
                    ++addedDungeonLinks;
                }
            }

            ensureBidirLink(wcSkum, wcWestRidge);
            ensureBidirLink(wcUpperBridge, wcSerpentis);

            // Prune broken/redundant WC cliff & pit links:
            // - wcSouthFork <-> wcUpperBridge (1671<->1672): +41.4y impossible upward cliff climb & -41.4y pit drop.
            // - wcWestRidge <-> wcUpperBridge (1673<->1672): 1,258y pit detour replaced by clean 675y Skum <-> Serpentis.
            // - wcSkum <-> wcUpperBridge: any 800y+ pit detour.
            auto prunePair = [&](TravelNode* x, TravelNode* y, float minDist = 0.0f)
            {
                if (!x || !y)
                    return;
                if (x->hasLinkTo(y) && (minDist <= 0.0f || x->getPathTo(y)->getDistance() > minDist))
                {
                    x->removeLinkTo(y, true);
                    ++removedHazardLinks;
                }
                if (y->hasLinkTo(x) && (minDist <= 0.0f || y->getPathTo(x)->getDistance() > minDist))
                {
                    y->removeLinkTo(x, true);
                    ++removedHazardLinks;
                }
            };

            bool const upperReturnOk = wcSerpentis->hasCompletePathTo(wcSkum);
            if (upperReturnOk)
            {
                prunePair(wcSouthFork, wcUpperBridge);
                prunePair(wcWestRidge, wcUpperBridge);
                prunePair(wcSkum, wcUpperBridge, 800.0f);
            }

            // Connect Kresh directly across the Pit of Mists to South Fork so squads do not backtrack 1,239y via Entrance.
            TravelNode* wcPitCrossing = ensureNode(43, "WC Pit Crossing", -141.3f, 60.0f, -104.8f);
            ensureBidirLink(wcKresh, wcPitCrossing);
            ensureBidirLink(wcPitCrossing, wcSouthFork);

            // Remove the lethal 42y cliff-drop links (Serpentis -> Kresh / Entrance) once the clean upper return is verified.
            if (upperReturnOk)
            {
                if (wcSerpentis->hasLinkTo(wcKresh))
                {
                    wcSerpentis->removeLinkTo(wcKresh, true);
                    ++removedHazardLinks;
                }
                if (wcSerpentis->hasLinkTo(wcEntrance))
                {
                    wcSerpentis->removeLinkTo(wcEntrance, true);
                    ++removedHazardLinks;
                }
            }

            // Remove the 1,360y water-pit detour (Kresh <-> Pythas) once Entrance <-> South Fork <-> Pythas is verified.
            if (pythasCorridorOk)
            {
                if (wcKresh->hasLinkTo(wcPythas))
                {
                    wcKresh->removeLinkTo(wcPythas, true);
                    ++removedHazardLinks;
                }
                if (wcPythas->hasLinkTo(wcKresh))
                {
                    wcPythas->removeLinkTo(wcKresh, true);
                    ++removedHazardLinks;
                }
            }
        }

        // 3. The Stockade (map 34): add north-wing boss nodes (Targorr the Dread & Dextren Ward).
        if (TravelNode* stockCenter = findNodeNear(34, 131.1f, 3.3f, -25.5f, 15.0f))
        {
            TravelNode* targorr = ensureNode(34, "Targorr the Dread", 118.4f, 71.5f, -34.9f);
            TravelNode* dextren = ensureNode(34, "Dextren Ward",      115.4f, 95.4f, -33.9f);
            ensureBidirLink(stockCenter, targorr);
            ensureBidirLink(targorr, dextren);
        }

        // 4. The Deadmines (map 36): add Defias Gunpowder cannon room & Edwin VanCleef ship-deck nodes.
        TravelNode* dmFoundry   = findNodeNear(36, -153.0f, -590.7f, 19.1f, 15.0f);
        TravelNode* dmSmite     = findNodeNear(36,  -22.8f, -797.3f, 20.4f, 15.0f);
        TravelNode* dmGreenskin = findNodeNear(36,  -64.1f, -832.9f, 41.2f, 15.0f);
        if (dmFoundry && dmSmite)
        {
            TravelNode* dmPowder = ensureNode(36, "Defias Gunpowder", -106.4f, -617.3f, 13.8f);
            ensureBidirLink(dmFoundry, dmPowder);
            ensureBidirLink(dmPowder, dmSmite);
        }
        if (dmGreenskin)
        {
            TravelNode* dmVanCleef = ensureNode(36, "Edwin VanCleef", -87.4f, -819.9f, 39.3f);
            ensureBidirLink(dmGreenskin, dmVanCleef);
        }

        auto densifyWalkPath = [](std::vector<WorldPosition> const& ctrlPts, float maxStep = 8.0f) -> std::vector<WorldPosition>
        {
            std::vector<WorldPosition> out;
            if (ctrlPts.empty())
                return out;

            out.push_back(ctrlPts.front());
            for (size_t i = 1; i < ctrlPts.size(); ++i)
            {
                WorldPosition const& prev = ctrlPts[i - 1];
                WorldPosition const& next = ctrlPts[i];
                float const segDist = prev.distance(next);
                uint32 const steps = (segDist > maxStep) ? static_cast<uint32>(std::ceil(segDist / maxStep)) : 1u;
                for (uint32 s = 1; s <= steps; ++s)
                {
                    if (s == steps)
                    {
                        out.push_back(next);
                    }
                    else
                    {
                        float const t = static_cast<float>(s) / static_cast<float>(steps);
                        out.emplace_back(
                            next.getMapId(),
                            prev.getX() + (next.getX() - prev.getX()) * t,
                            prev.getY() + (next.getY() - prev.getY()) * t,
                            prev.getZ() + (next.getZ() - prev.getZ()) * t);
                    }
                }
            }
            return out;
        };

        auto pathHasLargeGap = [](TravelNodePath* path, float maxSeg = 20.0f) -> bool
        {
            if (!path)
                return true;
            std::vector<WorldPosition> const& pts = path->getPath();
            if (pts.size() < 2)
                return true;
            float const maxSegSq = maxSeg * maxSeg;
            for (size_t i = 1; i < pts.size(); ++i)
            {
                if (pts[i - 1].sqDistance(pts[i]) > maxSegSq)
                    return true;
            }
            return false;
        };

        auto ensureExplicitBidirWalk = [&](TravelNode* a, TravelNode* b, std::vector<WorldPosition> const& midPoints)
        {
            if (!a || !b || a == b)
                return;

            bool const haveAB = a->hasLinkTo(b) && a->hasCompletePathTo(b) && !pathHasLargeGap(a->getPathTo(b), 20.0f);
            bool const haveBA = b->hasLinkTo(a) && b->hasCompletePathTo(a) && !pathHasLargeGap(b->getPathTo(a), 20.0f);
            if (!haveAB)
            {
                std::vector<WorldPosition> rawAB;
                rawAB.reserve(midPoints.size() + 2);
                rawAB.push_back(*a->getPosition());
                rawAB.insert(rawAB.end(), midPoints.begin(), midPoints.end());
                rawAB.push_back(*b->getPosition());
                std::vector<WorldPosition> ptsAB = densifyWalkPath(rawAB, 8.0f);

                if (a->hasLinkTo(b))
                    a->removeLinkTo(b, true);

                TravelNodePath p;
                p.setPath(ptsAB);
                p.calculateCost(true);
                p.setComplete(true);
                p.setCalculated(true);
                a->setPathTo(b, p, true);
                ++addedDungeonLinks;
            }
            else if (!a->getPathTo(b)->getCalculated())
            {
                a->getPathTo(b)->setCalculated(true);
                ++addedDungeonLinks;
            }

            if (!haveBA)
            {
                std::vector<WorldPosition> rawBA;
                rawBA.reserve(midPoints.size() + 2);
                rawBA.push_back(*b->getPosition());
                for (auto it = midPoints.rbegin(); it != midPoints.rend(); ++it)
                    rawBA.push_back(*it);
                rawBA.push_back(*a->getPosition());
                std::vector<WorldPosition> ptsBA = densifyWalkPath(rawBA, 8.0f);

                if (b->hasLinkTo(a))
                    b->removeLinkTo(a, true);

                TravelNodePath p;
                p.setPath(ptsBA);
                p.calculateCost(true);
                p.setComplete(true);
                p.setCalculated(true);
                b->setPathTo(a, p, true);
                ++addedDungeonLinks;
            }
            else if (!b->getPathTo(a)->getCalculated())
            {
                b->getPathTo(a)->setCalculated(true);
                ++addedDungeonLinks;
            }
        };

        // 5. Blackfathom Deeps (map 48 & map 1 approach):
        //    (a) Connect underwater/water-separated Lady Sarevess & Old Serra'kis nodes with <=8y steps.
        //    (b) Prune one-way Darkshore solid-roof plunging links (z = +10.5 -> -21.0) into underground c2-Blackfathom Deeps.
        TravelNode* bfdGhamoora = findNodeNear(48, -442.4f,  211.8f, -52.6f, 15.0f);
        TravelNode* bfdSarevess = findNodeNear(48, -299.9f,  413.8f, -57.1f, 15.0f);
        TravelNode* bfdSerrakis = findNodeNear(48, -746.7f, -169.4f, -50.6f, 15.0f);
        TravelNode* bfdKelris   = findNodeNear(48, -818.8f, -155.6f, -25.8f, 15.0f);
        if (bfdGhamoora && bfdSarevess)
        {
            ensureExplicitBidirWalk(bfdGhamoora, bfdSarevess, {
                WorldPosition(48, -416.5f, 233.6f, -53.8f),
                WorldPosition(48, -377.0f, 251.5f, -53.8f),
                WorldPosition(48, -342.6f, 354.0f, -53.9f),
                WorldPosition(48, -327.7f, 399.9f, -55.8f)
            });
        }
        if (bfdSerrakis && bfdKelris)
        {
            TravelNode* bfdMoonshrine = ensureNode(48, "BFD Moonshrine Pool", -758.56f, -56.57f, -29.41f);
            if (bfdMoonshrine && ensureBidirLink(bfdMoonshrine, bfdKelris))
            {
                ensureExplicitBidirWalk(bfdMoonshrine, bfdSerrakis, {
                    WorldPosition(48, -753.1f, -87.3f, -40.9f),
                    WorldPosition(48, -736.5f, -128.0f, -44.5f)
                });
            }
        }
        if (TravelNode* bfdCaveC2 = findNodeNear(1, 4156.6f, 909.9f, -21.0f, 10.0f))
        {
            if (auto kalIt = m_map_nodes.find(1); kalIt != m_map_nodes.end())
            {
                for (TravelNode* srcNode : kalIt->second)
                {
                    if (!srcNode || srcNode == bfdCaveC2 || !srcNode->hasLinkTo(bfdCaveC2))
                        continue;
                    TravelNodePath* linkPath = srcNode->getPathTo(bfdCaveC2);
                    if (!linkPath)
                        continue;
                    bool hasRoofPlunge = false;
                    std::vector<WorldPosition> const& pts = linkPath->getPath();
                    for (size_t i = 1; i < pts.size(); ++i)
                    {
                        if (std::fabs(pts[i].getZ() - pts[i - 1].getZ()) > 20.0f)
                        {
                            hasRoofPlunge = true;
                            break;
                        }
                    }
                    if (hasRoofPlunge)
                    {
                        srcNode->removeLinkTo(bfdCaveC2, true);
                        ++removedHazardLinks;
                    }
                }
            }
        }

        // 6. Zul'Farrak (map 209): connect caged Oro Eyegouge (8.6y across flat pyramid top) & prune stray 129.6y Mesa Elevator vertical links.
        TravelNode* zfOro    = findNodeNear(209, 1889.6f, 1298.0f, 48.3f, 15.0f);
        TravelNode* zfWeegli = findNodeNear(209, 1881.1f, 1297.4f, 48.4f, 15.0f);
        TravelNode* zfExec   = findNodeNear(209, 1886.8f, 1289.9f, 46.0f, 15.0f);
        if (zfOro)
        {
            if (zfWeegli)
                ensureExplicitBidirWalk(zfOro, zfWeegli, {});
            if (zfExec)
                ensureExplicitBidirWalk(zfOro, zfExec, {});
        }
        if (auto zfMapIt = m_map_nodes.find(209); zfMapIt != m_map_nodes.end())
        {
            std::vector<TravelNode*> strayElevators;
            for (TravelNode* n : zfMapIt->second)
            {
                if (n && n->getName() == "Mesa Elevator")
                    strayElevators.push_back(n);
            }
            for (TravelNode* elev : strayElevators)
            {
                for (TravelNode* other : zfMapIt->second)
                {
                    if (!other || other == elev)
                        continue;
                    if (elev->hasLinkTo(other))
                    {
                        elev->removeLinkTo(other, true);
                        ++removedHazardLinks;
                    }
                    if (other->hasLinkTo(elev))
                    {
                        other->removeLinkTo(elev, true);
                        ++removedHazardLinks;
                    }
                }
            }
        }

        // 7. Sunken Temple (map 109): add 3 upper-balcony (z = -67) ring nodes for the 6 Atal'ai Defenders.
        TravelNode* stEntrance = findNodeNear(109, -315.9f, 100.2f, -131.8f, 15.0f);
        TravelNode* stHub      = findNodeNear(109, -455.4f,  76.5f,  -93.4f, 15.0f);
        if (stHub)
        {
            TravelNode* stBalcEast  = ensureNode(109, "ST Balcony East",  -406.2f, 131.4f, -67.2f);
            TravelNode* stBalcNorth = ensureNode(109, "ST Balcony North", -467.2f, 166.6f, -67.0f);
            TravelNode* stBalcWest  = ensureNode(109, "ST Balcony West",  -526.2f, 129.1f, -67.0f);
            ensureBidirLink(stBalcEast, stBalcNorth);
            ensureBidirLink(stBalcNorth, stBalcWest);
            ensureBidirLink(stHub, stBalcEast);
            ensureBidirLink(stHub, stBalcWest);
            if (stEntrance)
                ensureBidirLink(stEntrance, stBalcEast);
        }

        // 8. Scholomance (map 289): connect isolated Jandice Barov and add Gandling Hall node.
        TravelNode* scholoHub       = findNodeNear(289, 191.3f,  83.5f, 104.3f, 15.0f);
        TravelNode* scholoBlackwood = findNodeNear(289, 200.2f, 150.8f, 109.9f, 15.0f);
        TravelNode* scholoJandice   = findNodeNear(289, 268.2f,  73.6f,  95.9f, 15.0f);
        TravelNode* scholoRavenian  = findNodeNear(289, 103.3f,  -1.7f,  75.2f, 15.0f);
        TravelNode* scholoIllucia   = findNodeNear(289, 266.0f,   0.9f,  75.3f, 15.0f);
        TravelNode* scholoAlexei    = findNodeNear(289, 178.7f, -91.0f,  70.9f, 15.0f);
        if (scholoJandice)
        {
            if (scholoHub)
                ensureBidirLink(scholoJandice, scholoHub);
            if (scholoBlackwood)
                ensureBidirLink(scholoJandice, scholoBlackwood);
        }
        if (scholoRavenian || scholoIllucia || scholoAlexei)
        {
            TravelNode* scholoGandling = ensureNode(289, "Gandling Hall", 180.7f, -5.4f, 75.5f);
            if (scholoRavenian)
                ensureBidirLink(scholoGandling, scholoRavenian);
            if (scholoIllucia)
                ensureBidirLink(scholoGandling, scholoIllucia);
            if (scholoAlexei)
                ensureBidirLink(scholoGandling, scholoAlexei);
        }

        // 9. Stratholme (map 329): add Stratholme Front Exit node bridging the two Front Entrance nodes.
        TravelNode* stratFront1 = findNodeNear(329, 3392.8f, -3364.4f, 143.0f, 10.0f);
        TravelNode* stratFront2 = findNodeNear(329, 3392.9f, -3395.0f, 143.1f, 10.0f);
        if (stratFront1 || stratFront2)
        {
            TravelNode* stratFrontExit = ensureNode(329, "Stratholme Front Exit", 3392.9f, -3379.0f, 143.1f, 8.0f);
            if (stratFront1)
                ensureBidirLink(stratFrontExit, stratFront1);
            if (stratFront2)
                ensureBidirLink(stratFrontExit, stratFront2);
        }

        // 10. Shadowfang Keep (map 33):
        //     (a) Connect Entrance & Inner Exit directly to Rethilgore (prison room) so squads turn left
        //         down the prison stairs instead of routing Entrance -> Arugal (Courtyard) -> Rethilgore
        //         through the closed GO_COURTYARD_DOOR (18895).
        //     (b) Connect Odo directly forward to Fenrus via Battlements & Tower Base
        //         instead of backtracking 897y through Springvale.
        TravelNode* sfkEntrance   = findNodeNear(33, -228.2f, 2111.4f,  76.9f,  5.0f);
        TravelNode* sfkInnerExit  = findNodeNear(33, -231.0f, 2105.1f,  75.8f,  5.0f);
        TravelNode* sfkRethilgore = findNodeNear(33, -252.1f, 2123.1f,  81.2f, 15.0f);
        if (sfkRethilgore)
        {
            if (sfkEntrance)
                ensureBidirLink(sfkEntrance, sfkRethilgore);
            if (sfkInnerExit)
                ensureBidirLink(sfkInnerExit, sfkRethilgore);
        }

        TravelNode* sfkOdo    = findNodeNear(33, -236.7f, 2146.1f, 100.1f, 15.0f);
        TravelNode* sfkFenrus = findNodeNear(33, -135.6f, 2168.7f, 128.8f, 15.0f);
        if (sfkOdo && sfkFenrus)
        {
            TravelNode* sfkBattlements = ensureNode(33, "SFK Battlements", -208.7f, 2102.2f, 98.2f);
            TravelNode* sfkTowerBase   = ensureNode(33, "SFK Tower Base",  -177.0f, 2183.0f, 97.7f);
            ensureBidirLink(sfkOdo, sfkBattlements);
            ensureBidirLink(sfkBattlements, sfkTowerBase);
            ensureBidirLink(sfkTowerBase, sfkFenrus);
        }

        // 11. Pre-instance overworld multi-story cave & tunnel slicing across 8 Classic dungeons:
        //     Split 60-321 waypoint monolith cave edges into floor-anchored 20-40 waypoint short hops
        //     so post-combat bots inside multi-level approaches always have a same-floor tunnel node nearby.
        {
            auto sliceCaveWalkLink = [&](TravelNode* nodeA, TravelNode* nodeB, std::initializer_list<const char*> anchorNames) -> bool
            {
                if (!nodeA || !nodeB || nodeA == nodeB || nodeA->getMapId() != nodeB->getMapId() || anchorNames.size() == 0)
                    return false;

                std::vector<WorldPosition> ptsAB;
                std::vector<uint8> maxMobs = { 0, 0, 0 };
                if (nodeA->hasCompletePathTo(nodeB) && nodeA->getPathTo(nodeB)->getPathType() == TravelNodePathType::walk)
                {
                    ptsAB = nodeA->getPathTo(nodeB)->getPath();
                    maxMobs = nodeA->getPathTo(nodeB)->getMaxLevelCreature();
                }
                else if (nodeB->hasCompletePathTo(nodeA) && nodeB->getPathTo(nodeA)->getPathType() == TravelNodePathType::walk)
                {
                    ptsAB = nodeB->getPathTo(nodeA)->getPath();
                    std::reverse(ptsAB.begin(), ptsAB.end());
                    maxMobs = nodeB->getPathTo(nodeA)->getMaxLevelCreature();
                }

                size_t const numSegments = anchorNames.size() + 1;
                if (ptsAB.size() < numSegments * 8)
                    return false;

                std::vector<TravelNode*> chain;
                std::vector<size_t> splitIdx;
                chain.reserve(numSegments + 1);
                splitIdx.reserve(numSegments + 1);
                chain.push_back(nodeA);
                splitIdx.push_back(0);

                size_t anchorIdx = 0;
                for (const char* anchorName : anchorNames)
                {
                    ++anchorIdx;
                    size_t const idx = ((ptsAB.size() - 1) * anchorIdx) / numSegments;
                    WorldPosition const& wp = ptsAB[idx];
                    TravelNode* mid = ensureNode(nodeA->getMapId(), anchorName, wp.getX(), wp.getY(), wp.getZ(), 10.0f);
                    if (!mid)
                        return false;
                    if (mid == chain.back() || mid == nodeB)
                        continue;
                    chain.push_back(mid);
                    splitIdx.push_back(idx);
                }

                chain.push_back(nodeB);
                splitIdx.push_back(ptsAB.size() - 1);
                if (chain.size() < 3)
                    return false;

                for (size_t s = 0; s + 1 < chain.size(); ++s)
                {
                    TravelNode* u = chain[s];
                    TravelNode* v = chain[s + 1];
                    std::vector<WorldPosition> segFwd(ptsAB.begin() + splitIdx[s], ptsAB.begin() + splitIdx[s + 1] + 1);
                    if (segFwd.size() < 2)
                        segFwd = { *u->getPosition(), *v->getPosition() };
                    else
                    {
                        segFwd.front() = *u->getPosition();
                        segFwd.back() = *v->getPosition();
                    }

                    if (!u->hasLinkTo(v) || !u->hasCompletePathTo(v))
                    {
                        TravelNodePath fwdPath(0.1f, 0.0f, (uint8)TravelNodePathType::walk, 0, true, maxMobs, 0.0f);
                        fwdPath.setPath(segFwd);
                        fwdPath.calculateCost(true);
                        fwdPath.setComplete(true);
                        fwdPath.setCalculated(true);
                        u->setPathTo(v, fwdPath, true);
                        ++addedDungeonLinks;
                    }
                    else
                    {
                        u->getPathTo(v)->setCalculated(true);
                    }

                    if (!v->hasLinkTo(u) || !v->hasCompletePathTo(u))
                    {
                        std::vector<WorldPosition> segRev(segFwd.rbegin(), segFwd.rend());
                        TravelNodePath revPath(0.1f, 0.0f, (uint8)TravelNodePathType::walk, 0, true, maxMobs, 0.0f);
                        revPath.setPath(segRev);
                        revPath.calculateCost(true);
                        revPath.setComplete(true);
                        revPath.setCalculated(true);
                        v->setPathTo(u, revPath, true);
                        ++addedDungeonLinks;
                    }
                    else
                    {
                        v->getPathTo(u)->setCalculated(true);
                    }
                }

                if (nodeA->hasLinkTo(nodeB))
                {
                    nodeA->removeLinkTo(nodeB, true);
                    ++removedHazardLinks;
                }
                if (nodeB->hasLinkTo(nodeA))
                {
                    nodeB->removeLinkTo(nodeA, true);
                    ++removedHazardLinks;
                }
                return true;
            };

            // 11a. Deadmines (map 0): Moonbrook Barn loft & multi-story mine spiral (1716 <-> 372, 130 pts, z = 50.7 -> 20.8).
            TravelNode* dmMoonbrook = findNodeNear(0, -11052.1f, 1495.5f, 44.4f, 15.0f);
            TravelNode* dmOuterExit = findNodeNear(0, -11208.7f, 1675.9f, 24.6f, 15.0f);
            sliceCaveWalkLink(dmMoonbrook, dmOuterExit, { "Deadmines Barn Drop", "Deadmines Upper Mine", "Deadmines Lower Spiral" });

            // 11b. Wailing Caverns (map 1): Lushwater Oasis ridge & Skull Cave descent (1502 <-> 1823, 111 pts; 1823 <-> 1687, 40 pts).
            TravelNode* wcLushwater = findNodeNear(1, -1011.4f, -2158.2f, 85.3f, 15.0f);
            TravelNode* wcC1        = findNodeNear(1,  -588.5f, -2037.7f, 57.6f, 15.0f);
            TravelNode* wcOuterExit = findNodeNear(1,  -738.5f, -2217.8f, 16.9f, 15.0f);
            sliceCaveWalkLink(wcLushwater, wcC1, { "WC Lushwater Ridge", "WC Skull Rim" });
            sliceCaveWalkLink(wcC1, wcOuterExit, { "WC Skull Cave Mid" });

            // 11c. Blackfathom Deeps (map 1): Zoram Strand submerged temple & stairwell (151 <-> 1818, 59 pts; 1828 <-> 225, 60 pts).
            TravelNode* bfdZoram    = findNodeNear(1, 3911.1f, 916.2f,   0.8f, 15.0f);
            TravelNode* bfdC1       = findNodeNear(1, 4158.0f, 877.6f, -20.7f, 15.0f);
            TravelNode* bfdC3       = findNodeNear(1, 4157.5f, 916.4f, -17.4f, 15.0f);
            TravelNode* bfdOuterExt = findNodeNear(1, 4246.7f, 743.4f, -24.9f, 15.0f);
            sliceCaveWalkLink(bfdZoram, bfdC1, { "BFD Zoram Ruin Dive" });
            sliceCaveWalkLink(bfdC3, bfdOuterExt, { "BFD Underwater Stairwell" });

            // 11d. Gnomeregan (map 0): Train Depot & Workshop clockwork tunnels (710/714 <-> 715, 76-81 pts).
            TravelNode* gnomFrontEnt  = findNodeNear(0, -4858.3f, 785.0f, 237.1f, 15.0f);
            TravelNode* gnomFrontExit = findNodeNear(0, -4859.0f, 770.2f, 241.8f, 15.0f);
            TravelNode* gnomBackExit  = findNodeNear(0, -5162.6f, 927.8f, 257.2f, 15.0f);
            sliceCaveWalkLink(gnomFrontEnt, gnomBackExit, { "Gnomeregan Train Depot", "Gnomeregan Workshop Tunnel" });
            sliceCaveWalkLink(gnomFrontExit, gnomBackExit, { "Gnomeregan Train Depot", "Gnomeregan Workshop Tunnel" });

            // 11e. Uldaman (map 0): Khaz'goroth north digsite cavern (206/860 <-> 1628, 98/321 pts) & back cave (192 <-> 1629, 136 pts).
            TravelNode* uldFrontExit = findNodeNear(0, -6066.2f, -2954.6f, 209.8f, 15.0f);
            if (uldFrontExit)
            {
                TravelNode* uldMakers = nullptr;
                TravelNode* uldLoch   = nullptr;
                for (auto const& [nbr, linkPath] : *uldFrontExit->getLinks())
                {
                    if (!nbr || !linkPath || linkPath->getPathType() != TravelNodePathType::walk)
                        continue;
                    if (nbr->getName() == "Badlands The Makers Terrace")
                        uldMakers = nbr;
                    else if (nbr->getName() == "Loch Modan The Loch")
                        uldLoch = nbr;
                }
                sliceCaveWalkLink(uldMakers, uldFrontExit, { "Uldaman North Digsite Upper", "Uldaman North Digsite Lower" });
                sliceCaveWalkLink(uldLoch, uldFrontExit, { "Uldaman Loch Pass North", "Uldaman Loch Pass Mid", "Uldaman Digsite Mouth" });
            }
            TravelNode* uldAgmonds  = findNodeNear(0, -7047.1f, -3311.2f, 240.6f, 15.0f);
            TravelNode* uldBackExit = findNodeNear(0, -6620.0f, -3765.7f, 266.3f, 15.0f);
            sliceCaveWalkLink(uldAgmonds, uldBackExit, { "Uldaman South Canyon", "Uldaman Back Approach", "Uldaman Back Cave" });

            // 11f. Sunken Temple (map 0): Pool of Tears underwater hall & multi-tier spiral (1830/1559 <-> 1394, 118-135 pts).
            TravelNode* stC3        = findNodeNear(0, -10325.2f, -3865.9f,  -44.5f, 15.0f);
            TravelNode* stAtal      = findNodeNear(0, -10359.8f, -3911.1f,  -99.3f, 15.0f);
            TravelNode* stOuterExit = findNodeNear(0, -10176.6f, -3995.4f, -112.2f, 15.0f);
            sliceCaveWalkLink(stC3, stOuterExit, { "ST Spiral Upper", "ST Spiral Mid", "ST Spiral Lower" });
            sliceCaveWalkLink(stAtal, stOuterExit, { "ST Submerged Hall", "ST Portal Corridor" });

            // 11g. Maraudon (map 1): Wicked Grotto Orange & Purple tunnels (1816 <-> 896/897, 95-121 pts; 892/896 <-> 897, 152-154 pts).
            TravelNode* maraSurface    = findNodeNear(1, -1424.0f, 2945.0f, 134.5f, 15.0f);
            TravelNode* maraOrangeEnt  = findNodeNear(1, -1182.0f, 2861.9f,  81.3f, 10.0f);
            TravelNode* maraOrangeExit = findNodeNear(1, -1182.8f, 2877.4f,  85.9f, 10.0f);
            TravelNode* maraPurpleExit = findNodeNear(1, -1468.2f, 2614.2f,  76.4f, 10.0f);
            sliceCaveWalkLink(maraSurface, maraOrangeExit, { "Maraudon Grotto Fork", "Maraudon Orange Cavern" });
            sliceCaveWalkLink(maraSurface, maraPurpleExit, { "Maraudon Grotto Fork", "Maraudon Purple Upper", "Maraudon Purple Lower" });
            sliceCaveWalkLink(maraOrangeExit, maraPurpleExit, { "Maraudon Cross-Tunnel East", "Maraudon Cross-Tunnel Mid", "Maraudon Cross-Tunnel West" });
            sliceCaveWalkLink(maraOrangeEnt, maraPurpleExit, { "Maraudon Cross-Tunnel East", "Maraudon Cross-Tunnel Mid", "Maraudon Cross-Tunnel West" });

            // 11h. Blackrock Mountain (map 0): Lower BRS balcony to MC/BRD chain floor (238 <-> 943, 108-119 pts).
            TravelNode* brmLowerBrsExit = findNodeNear(0, -7558.4f, -1309.4f, 248.5f, 15.0f);
            TravelNode* brmMcExit       = findNodeNear(0, -7508.3f, -1039.7f, 180.9f, 15.0f);
            sliceCaveWalkLink(brmLowerBrsExit, brmMcExit, { "BRM Upper Chain", "BRM Central Buttress" });
        }

        if (addedDungeonNodes || addedDungeonLinks || removedHazardLinks)
        {
            hasToSave = true;
            sLog.outString(">> Classic dungeon travelnode repair: +%u nodes, +%u links, -%u cliff/pit links.",
                addedDungeonNodes, addedDungeonLinks, removedHazardLinks);
        }

        // 8. Classic raid travelnode graph repairs (Part 6 Phase 1: BWL Map 0->469 Orb of Command & ZG Map 309).
        uint32 addedRaidNodes = 0;
        uint32 addedRaidLinks = 0;

        auto ensureRaidNode = [&](uint32 mapId, std::string const& name, float x, float y, float z, float matchDist = 12.0f) -> TravelNode*
        {
            if (TravelNode* existing = findNodeNear(mapId, x, y, z, matchDist))
                return existing;

            TravelNode* created = addNode(WorldPosition(mapId, x, y, z), name, true);
            if (created)
            {
                created->setLinked(true);
                ++addedRaidNodes;
            }
            return created;
        };

        auto ensureDirectBidirFallback = [&](TravelNode* a, TravelNode* b)
        {
            if (!a || !b || a == b)
                return;
            uint32 const beforeLinks = addedDungeonLinks;
            bool const ok = ensureBidirLink(a, b);
            addedRaidLinks += (addedDungeonLinks - beforeLinks);
            addedDungeonLinks = beforeLinks;
            if (!ok)
            {
                if (!a->hasLinkTo(b) || !a->hasCompletePathTo(b))
                {
                    TravelNodePath p;
                    p.setPath({ *a->getPosition(), *b->getPosition() });
                    p.calculateCost(true);
                    p.setComplete(true);
                    p.setCalculated(true);
                    a->setPathTo(b, p);
                    ++addedRaidLinks;
                }
                else if (!a->getPathTo(b)->getCalculated())
                {
                    a->getPathTo(b)->setCalculated(true);
                    ++addedRaidLinks;
                }
                if (!b->hasLinkTo(a) || !b->hasCompletePathTo(a))
                {
                    TravelNodePath p;
                    p.setPath({ *b->getPosition(), *a->getPosition() });
                    p.calculateCost(true);
                    p.setComplete(true);
                    p.setCalculated(true);
                    b->setPathTo(a, p);
                    ++addedRaidLinks;
                }
                else if (!b->getPathTo(a)->getCalculated())
                {
                    b->getPathTo(a)->setCalculated(true);
                    ++addedRaidLinks;
                }
            }
            else
            {
                if (a->hasPathTo(b) && !a->getPathTo(b)->getCalculated())
                {
                    a->getPathTo(b)->setCalculated(true);
                    ++addedRaidLinks;
                }
                if (b->hasPathTo(a) && !b->getPathTo(a)->getCalculated())
                {
                    b->getPathTo(a)->setCalculated(true);
                    ++addedRaidLinks;
                }
            }
        };

        // 8a. BWL (Map 0 -> Map 469): Orb of Command (GO 179879 at -7662.91, -1218.73, 287.79) -> Blackwing Lair exit (243).
        TravelNode* brmBalconyExit = findNodeNear(0, -7524.7f, -1228.4f, 287.2f, 15.0f);
        TravelNode* bwlExitNode    = findNodeNear(469, -7676.1f, -1109.7f, 395.1f, 15.0f);
        if (brmBalconyExit && bwlExitNode)
        {
            TravelNode* orbNode = ensureRaidNode(0, "Orb of Command", -7662.91f, -1218.73f, 287.79f, 10.0f);
            if (orbNode)
            {
                uint32 const beforeLinks = addedDungeonLinks;
                ensureBidirLink(brmBalconyExit, orbNode);
                addedRaidLinks += (addedDungeonLinks - beforeLinks);
                addedDungeonLinks = beforeLinks;

                TravelNodePath* existingOrbLink = orbNode->hasLinkTo(bwlExitNode) ? orbNode->getPathTo(bwlExitNode) : nullptr;
                if (!existingOrbLink || existingOrbLink->getPathType() != TravelNodePathType::staticPortal || existingOrbLink->getPathObject() != 179879)
                {
                    TravelNodePath orbPortalPath(0.1f, 3.0f, (uint8)TravelNodePathType::staticPortal, 179879, true);
                    orbPortalPath.setPath({ *orbNode->getPosition(), *bwlExitNode->getPosition() });
                    orbPortalPath.setComplete(true);
                    orbPortalPath.setCalculated(true);
                    orbNode->setPathTo(bwlExitNode, orbPortalPath);
                    ++addedRaidLinks;
                }
                else if (!existingOrbLink->getCalculated())
                {
                    existingOrbLink->setCalculated(true);
                    ++addedRaidLinks;
                }
            }
        }

        // 8b. Zul'Gurub (Map 309): connect Jeklik (755) <-> 1798, and Temple of Bethekk (GO 180526) <-> 1789.
        TravelNode* zgJeklik = findNodeNear(309, -12291.9f, -1380.1f, 144.9f, 15.0f);
        TravelNode* zg1798   = findNodeNear(309, -12209.7f, -1459.7f, 131.1f, 15.0f);
        if (zgJeklik && zg1798)
            ensureDirectBidirFallback(zgJeklik, zg1798);

        TravelNode* zg1789 = findNodeNear(309, -11522.6f, -1636.7f, 49.5f, 15.0f);
        if (zg1789)
        {
            TravelNode* templeBethekk = ensureRaidNode(309, "Temple of Bethekk", -11569.2f, -1627.9f, 41.3f, 12.0f);
            if (templeBethekk)
            {
                uint32 const beforeLinks = addedDungeonLinks;
                ensureBidirLink(templeBethekk, zg1789);
                addedRaidLinks += (addedDungeonLinks - beforeLinks);
                addedDungeonLinks = beforeLinks;
            }
        }

        // 8c. AQ40 (Map 531): ensure Ouro Chamber (-9173.6, 2103.9, -64.8) linked bidirectionally with Twin Emps TP (1462) / Final Chamber TP (1461).
        TravelNode* aq40TwinEmpsTp     = findNodeNear(531, -8971.81f, 1321.47f, -104.249f, 15.0f);
        TravelNode* aq40FinalChamberTp = findNodeNear(531, -8632.84f, 2055.87f, 108.86f, 15.0f);
        if (aq40TwinEmpsTp || aq40FinalChamberTp)
        {
            TravelNode* ouroChamber = ensureRaidNode(531, "Ouro Chamber", -9173.6f, 2103.9f, -64.8f, 12.0f);
            if (ouroChamber)
            {
                uint32 const beforeLinks = addedDungeonLinks;
                if (aq40TwinEmpsTp)
                    ensureBidirLink(ouroChamber, aq40TwinEmpsTp);
                if (aq40FinalChamberTp)
                    ensureBidirLink(ouroChamber, aq40FinalChamberTp);
                addedRaidLinks += (addedDungeonLinks - beforeLinks);
                addedDungeonLinks = beforeLinks;
            }
        }

        // 8d. Naxxramas (Map 533):
        //     - 725 Faerlina <-> 881 Maexxna (bidirectional)
        //     - One-way pipe drop 734 Grobbulus -> 708 Gluth (NOT reverse)
        //     - 723 Gothik <-> 1455 Teleport Left (bidirectional)
        //     - Sapphiron (3522.6, -5236.8, 137.6) linked bidirectionally between 987 & 814 Kel'Thuzad
        //     - Wing return portals 181575..181578 -> 986 Naxxramas entrance center (one-way staticPortal)
        //       and reachable from wing end-bosses (881 Maexxna, 849 Loatheb, 759/1252/1480 Horsemen, 1478 Thaddius)
        //     - 995 Noth <-> 1466 Teleport (prevent isolated Plague node)
        {
            auto ensureStaticPortalLink = [&](TravelNode* portalNode, TravelNode* destNode, uint32 goEntry)
            {
                if (!portalNode || !destNode)
                    return;
                TravelNodePath* existing = portalNode->hasLinkTo(destNode) ? portalNode->getPathTo(destNode) : nullptr;
                if (!existing || existing->getPathType() != TravelNodePathType::staticPortal || existing->getPathObject() != goEntry)
                {
                    TravelNodePath portalPath(0.1f, 3.0f, (uint8)TravelNodePathType::staticPortal, goEntry, true);
                    portalPath.setPath({ *portalNode->getPosition(), *destNode->getPosition() });
                    portalPath.setComplete(true);
                    portalPath.setCalculated(true);
                    portalNode->setPathTo(destNode, portalPath);
                    ++addedRaidLinks;
                }
                else if (!existing->getCalculated())
                {
                    existing->setCalculated(true);
                    ++addedRaidLinks;
                }
            };

            TravelNode* naxxFaerlina     = findNodeNear(533, 3353.25f, -3620.10f, 261.08f, 15.0f);
            TravelNode* naxxMaexxna      = findNodeNear(533, 3503.04f, -3919.22f, 297.60f, 15.0f);
            TravelNode* naxxGrobbulus    = findNodeNear(533, 3253.28f, -3310.71f, 292.68f, 15.0f);
            TravelNode* naxxGluth        = findNodeNear(533, 3283.09f, -3156.96f, 297.79f, 15.0f);
            TravelNode* naxxGothik       = findNodeNear(533, 2642.20f, -3388.39f, 285.60f, 15.0f);
            TravelNode* naxxTeleportLeft = findNodeNear(533, 2692.00f, -3399.27f, 267.69f, 15.0f);
            TravelNode* naxxFrostLobby   = findNodeNear(533, 3498.28f, -5349.90f, 144.97f, 15.0f);
            TravelNode* naxxKelThuzad    = findNodeNear(533, 3746.41f, -5113.35f, 142.03f, 15.0f);
            TravelNode* naxxCenterEntr   = findNodeNear(533, 3006.09f, -3434.17f, 302.20f, 5.0f);
            TravelNode* naxxLoatheb      = findNodeNear(533, 2909.43f, -3999.46f, 274.28f, 15.0f);
            TravelNode* naxxThaddius     = findNodeNear(533, 3508.02f, -2931.33f, 303.02f, 15.0f);
            TravelNode* naxxMograine     = findNodeNear(533, 2524.32f, -2951.28f, 245.63f, 5.0f);
            TravelNode* naxxZeliek       = findNodeNear(533, 2528.79f, -2948.58f, 245.63f, 5.0f);
            TravelNode* naxxKorthazz     = findNodeNear(533, 2520.50f, -2955.38f, 245.63f, 5.0f);
            TravelNode* naxxNoth         = findNodeNear(533, 2677.99f, -3485.05f, 261.29f, 15.0f);
            TravelNode* naxxPlagueTp     = findNodeNear(533, 2633.49f, -3529.56f, 274.11f, 10.0f);

            if (naxxFaerlina && naxxMaexxna)
                ensureDirectBidirFallback(naxxFaerlina, naxxMaexxna);

            if (naxxGrobbulus && naxxGluth)
            {
                bool const haveDrop = naxxGrobbulus->hasLinkTo(naxxGluth) &&
                    naxxGrobbulus->hasCompletePathTo(naxxGluth) &&
                    naxxGrobbulus->getPathTo(naxxGluth)->getPath().size() >= 2;
                if (!haveDrop)
                {
                    if (naxxGrobbulus->hasPathTo(naxxGluth))
                        naxxGrobbulus->removeLinkTo(naxxGluth, true);
                    naxxGrobbulus->buildPath(naxxGluth, nullptr, true);
                    bool const okDrop = naxxGrobbulus->hasLinkTo(naxxGluth) &&
                        naxxGrobbulus->hasCompletePathTo(naxxGluth) &&
                        naxxGrobbulus->getPathTo(naxxGluth)->getPath().size() >= 2;
                    if (!okDrop)
                    {
                        if (naxxGrobbulus->hasPathTo(naxxGluth))
                            naxxGrobbulus->removeLinkTo(naxxGluth, true);
                        TravelNodePath pipeDropPath;
                        pipeDropPath.setPath({ *naxxGrobbulus->getPosition(), *naxxGluth->getPosition() });
                        pipeDropPath.calculateCost(true);
                        pipeDropPath.setComplete(true);
                        pipeDropPath.setCalculated(true);
                        naxxGrobbulus->setPathTo(naxxGluth, pipeDropPath);
                    }
                    else if (!naxxGrobbulus->getPathTo(naxxGluth)->getCalculated())
                    {
                        naxxGrobbulus->getPathTo(naxxGluth)->setCalculated(true);
                    }
                    ++addedRaidLinks;
                }
                else if (!naxxGrobbulus->getPathTo(naxxGluth)->getCalculated())
                {
                    naxxGrobbulus->getPathTo(naxxGluth)->setCalculated(true);
                    ++addedRaidLinks;
                }
                if (naxxGluth->hasPathTo(naxxGrobbulus))
                {
                    naxxGluth->removeLinkTo(naxxGrobbulus, true);
                    ++addedRaidLinks;
                }
            }

            if (naxxGothik && naxxTeleportLeft)
                ensureDirectBidirFallback(naxxGothik, naxxTeleportLeft);

            if (naxxNoth && naxxPlagueTp)
                ensureDirectBidirFallback(naxxNoth, naxxPlagueTp);

            if (naxxFrostLobby || naxxKelThuzad)
            {
                TravelNode* naxxSapphiron = ensureRaidNode(533, "Sapphiron", 3522.6f, -5236.8f, 137.6f, 12.0f);
                if (naxxSapphiron)
                {
                    if (naxxFrostLobby)
                        ensureDirectBidirFallback(naxxSapphiron, naxxFrostLobby);
                    if (naxxKelThuzad)
                        ensureDirectBidirFallback(naxxSapphiron, naxxKelThuzad);
                }
            }

            if (naxxCenterEntr)
            {
                if (naxxMaexxna)
                {
                    if (TravelNode* p181575 = ensureRaidNode(533, "Naxxramas Arachnid Portal", 3465.2f, -3940.4f, 308.8f, 10.0f))
                    {
                        ensureDirectBidirFallback(naxxMaexxna, p181575);
                        ensureStaticPortalLink(p181575, naxxCenterEntr, 181575);
                    }
                }
                if (naxxThaddius)
                {
                    if (TravelNode* p181576 = ensureRaidNode(533, "Naxxramas Construct Portal", 3539.0f, -2936.8f, 302.5f, 10.0f))
                    {
                        ensureDirectBidirFallback(naxxThaddius, p181576);
                        ensureStaticPortalLink(p181576, naxxCenterEntr, 181576);
                    }
                }
                if (naxxLoatheb)
                {
                    if (TravelNode* p181577 = ensureRaidNode(533, "Naxxramas Plague Portal", 2909.0f, -4025.0f, 273.5f, 10.0f))
                    {
                        ensureDirectBidirFallback(naxxLoatheb, p181577);
                        ensureStaticPortalLink(p181577, naxxCenterEntr, 181577);
                    }
                }
                if (naxxMograine || naxxZeliek || naxxKorthazz)
                {
                    if (TravelNode* p181578 = ensureRaidNode(533, "Naxxramas Military Portal", 2493.0f, -2921.8f, 241.2f, 10.0f))
                    {
                        if (naxxMograine)
                            ensureDirectBidirFallback(naxxMograine, p181578);
                        if (naxxZeliek)
                            ensureDirectBidirFallback(naxxZeliek, p181578);
                        if (naxxKorthazz)
                            ensureDirectBidirFallback(naxxKorthazz, p181578);
                        ensureStaticPortalLink(p181578, naxxCenterEntr, 181578);
                    }
                }
            }
        }

        if (addedRaidNodes || addedRaidLinks)
        {
            hasToSave = true;
            sLog.outString(">> Classic raid travelnode repair (M1/M2/M3): +%u nodes, +%u links.",
                addedRaidNodes, addedRaidLinks);
        }

        // If surgical repairs resolved all uncalculated DB links and no unlinked nodes remain,
        // clear hasToGen so generateAll() does not trigger full-graph generatePaths()/removeUselessPaths().
        if (hasToGen && !hasToFullGen)
        {
            bool anyUncalculated = false;
            for (TravelNode* node : m_nodes)
            {
                if (!node)
                    continue;
                if (!node->isLinked())
                {
                    anyUncalculated = true;
                    break;
                }
                for (auto const& [endNode, linkPath] : *node->getLinks())
                {
                    if (linkPath && !linkPath->getCalculated())
                    {
                        anyUncalculated = true;
                        break;
                    }
                }
                if (anyUncalculated)
                    break;
            }
            if (!anyUncalculated)
                hasToGen = false;
        }
    }

    // Precompute endpoint area level & faction territory metadata once single-threaded at boot
    // so getCost()/getCostSnapshot() (the latter on BotAsyncTaskPool threads) never call VMap/TerrainMgr.
    {
        struct NodeAreaMeta
        {
            int16 areaLevel = 0;
            uint8 areaTeam = 0;
        };

        std::unordered_map<TravelNode*, NodeAreaMeta> nodeMeta;
        nodeMeta.reserve(m_nodes.size());

        for (TravelNode* node : m_nodes)
        {
            NodeAreaMeta meta;
            WorldPosition const* pos = node ? node->getPosition() : nullptr;
            if (pos && pos->isValid() && (pos->getMapId() == 0 || pos->getMapId() == 1))
            {
                uint16 const areaFlag = sTerrainMgr.GetAreaFlag(pos->getMapId(), pos->getX(), pos->getY(), pos->getZ());
                if (AreaTableEntry const* area = GetAreaEntryByAreaFlagAndMap(areaFlag, pos->getMapId()))
                {
                    int32 resolvedLevel = sTravelMgr.GetAreaLevel(area->ID);
                    if (resolvedLevel <= 0 && area->zone)
                        resolvedLevel = sTravelMgr.GetAreaLevel(area->zone);
                    if (resolvedLevel > 0)
                        meta.areaLevel = static_cast<int16>(resolvedLevel);

                    AreaTableEntry const* teamArea = area;
                    if (teamArea->team == AREATEAM_NONE && teamArea->zone)
                    {
                        if (AreaTableEntry const* zoneArea = GetAreaEntryByAreaID(teamArea->zone))
                            teamArea = zoneArea;
                    }
                    meta.areaTeam = static_cast<uint8>(teamArea->team);
                }
            }
            nodeMeta[node] = meta;
        }

        uint32 cachedPaths = 0;
        for (TravelNode* node : m_nodes)
        {
            if (!node)
                continue;

            NodeAreaMeta const& startMeta = nodeMeta[node];
            for (auto& [endNode, path] : *node->getPaths())
            {
                auto it = nodeMeta.find(endNode);
                NodeAreaMeta const endMeta = (it != nodeMeta.end()) ? it->second : NodeAreaMeta{};
                path.setAreaMetadata(startMeta.areaLevel, endMeta.areaLevel, startMeta.areaTeam, endMeta.areaTeam);
                if (startMeta.areaLevel > 0 || endMeta.areaLevel > 0)
                    ++cachedPaths;
            }
        }

        sLog.outString(">> Cached overworld area metadata for %u travelNode paths.", cachedPaths);
    }
}

void TravelNodeMap::calcMapOffset()
{
    mapOffsets.push_back(std::make_pair(0, WorldPosition(0, 0, 0, 0, 0)));
    mapOffsets.push_back(std::make_pair(1, WorldPosition(1, -3680.0, 13670.0, 0, 0)));
    mapOffsets.push_back(std::make_pair(530, WorldPosition(530, 15000.0, -20000.0, 0, 0)));
    mapOffsets.push_back(std::make_pair(571, WorldPosition(571, 10000.0, 5000.0, 0, 0)));

    std::vector<uint32> mapIds;

    for (auto& node : m_nodes)
    {
        if (!node->getPosition()->isOverworld())
            if (std::find(mapIds.begin(), mapIds.end(), node->getMapId()) == mapIds.end())
                mapIds.push_back(node->getMapId());
    }

    std::sort(mapIds.begin(), mapIds.end());

    std::vector<WorldPosition> min, max;

    for (auto& mapId : mapIds)
    {
        bool doPush = true;
        for (auto& node : m_nodes)
        {
            if (node->getMapId() != mapId)
                continue;

            if (doPush)
            {
                min.push_back(*node->getPosition());
                max.push_back(*node->getPosition());
                doPush = false;
            }
            else
            {
                min.back().setX(std::min(min.back().getX(), node->getX()));
                min.back().setY(std::min(min.back().getY(), node->getY()));
                max.back().setX(std::max(max.back().getX(), node->getX()));
                max.back().setY(std::max(max.back().getY(), node->getY()));
            }
        }
    }

    WorldPosition curPos = WorldPosition(0, -13000, -13000, 0, 0);
    WorldPosition endPos = WorldPosition(0, 3000, -13000, 0, 0);

    uint32 i = 0;
    float maxY = 0;
    //+X -> -Y
    for (auto& mapId : mapIds)
    {
        mapOffsets.push_back(std::make_pair(mapId, WorldPosition(mapId, curPos.getX() - min[i].getX(), curPos.getY() - max[i].getY(), 0, 0)));

        maxY = std::max(maxY, (max[i].getY() - min[i].getY() + 500));
        curPos.setX(curPos.getX() + (max[i].getX() - min[i].getX() + 500));

        if (curPos.getX() > endPos.getX())
        {
            curPos.setY(curPos.getY() - maxY);
            curPos.setX(-13000);
        }
    }
}

#define PRINT_PATH(link, path)                                                                                                                                                                                                  \
    if (sPlayerbotAIConfig.hasLog("deadzone.csv"))                                                                                                                                                                              \
    {                                                                                                                                                                                                                           \
        std::ostringstream out;                                                                                                                                                                                                 \
        out << sPlayerbotAIConfig.GetTimestampStr() << "+00," << bot->GetName() << "," << type << "," << uid << "," << reason << "," << prevReason << "," << status << "," << startPos.print() << "," << endPos.print() << ","; \
        WorldPosition().printWKT(link, out, 1);                                                                                                                                                                                 \
        WorldPosition().printWKT(path, out, 1);                                                                                                                                                                                 \
        out << "type=0 points=" << route.size() << " reach=" << std::fixed << std::setprecision(1) << targetDist << " target=" << targetDist << " remain=" << endPos.distance(path.back()) << "," << path.back();               \
        sPlayerbotAIConfig.logRaw("deadzone.csv", out.str());                                                                                                                                                                   \
    }

TravelNodeMap::PathFindResult TravelNodeMap::testPathToLoop(const WorldPosition& startPos, const WorldPosition& endPos, const Unit* bot, uint64 uid, std::vector<WorldPosition> route, std::string type) const
{
    PathFindResult result = {PATHFIND_BLANK, {}};   
    std::vector<WorldPosition> link = {startPos, endPos};

    if (!bot)
        return result;

    std::string reason = "none", prevReason = "none";

    Player* player = (Player*)bot;
    if (player->GetPlayerbotAI())
    {
        if (!player->GetPlayerbotAI()->GetLastEvent().getSource().empty())
            reason = player->GetPlayerbotAI()->GetLastEvent().getSource();

        AiObjectContext* context = player->GetPlayerbotAI()->GetAiObjectContext();
        if (context)
        {
            LastMovement& lastMove = context->GetValue<LastMovement&>("last movement")->Get();
            if (!(!lastMove.moveEvent) && !lastMove.moveEvent.getSource().empty())
            {
                prevReason = lastMove.moveEvent.getSource();
            }
        }
    }

    

    if (uid == 0)
        uid = urand(0, UINT32_MAX) * urand(0, UINT32_MAX);

    float targetDist = startPos.distance(endPos);
    std::string status = "ok";

    if (!route.empty())
    {
        if (type == "route")
            status = "route";

        PRINT_PATH(link, route)

        result.type = PATHFIND_NORMAL;
        result.path = route;

        return result;
    }

    std::vector<WorldPosition> fullPath = startPos.getPathTo(endPos, bot);

    if (endPos.isPathTo(fullPath, 1.0f))
    {
        result.type = PATHFIND_NORMAL;
        result.path = fullPath;
        status = "ok";

        PRINT_PATH(link, fullPath)

        return result;
    }

    std::unique_ptr<PathFinder> pathfinder = std::make_unique<PathFinder>(bot);

    pathfinder->setAreaCost(NAV_AREA_WATER, 10.0f);
    pathfinder->setAreaCost(12, 5.0f);
    pathfinder->setAreaCost(13, 20.0f);

    PointsArray points;
    PathType pathType;
    WorldPosition currentPos = startPos;
    fullPath = {currentPos};

    for (uint8 i = 0; i < 40; i++)
    {
        pathfinder->calculate(currentPos.getVector3(), endPos.getVector3(), false);

        pathType = pathfinder->getPathType();
        points = pathfinder->getPath();

        std::vector<WorldPosition> subPath = currentPos.fromPointsArray(points);

        if (!(pathType & PathType::PATHFIND_INCOMPLETE) && !(pathType & PathType::PATHFIND_NORMAL))
            break;

        if (subPath.empty() || currentPos.distance(subPath.back()) < sPlayerbotAIConfig.targetPosRecalcDistance)
            break;

        fullPath.insert(fullPath.end(), std::next(subPath.begin(), 1), subPath.end());

        currentPos = subPath.back();

        if (endPos.isPathTo(subPath))
            break;
    }

    result.type = pathType;
    result.path = fullPath;

    if (fullPath.size() < 2) //No path at all. 
    {
        status = "no path";
        PRINT_PATH(link, fullPath)
        return result;
    }

    if (fullPath.size() == 2 && fullPath.front().distance(fullPath.back()) > 5.0f)
    {
        status = "no path jump";
        PRINT_PATH(link, fullPath)
        return result;
    }

    if (endPos.isPathTo(fullPath)) //We reached the end correctly but only after it failed before?
    {
        status = "ok on debug";
        PRINT_PATH(link, fullPath)
        return result;
    }

    float distRemaining = fullPath.back().distance(endPos);
    float distRatio = distRemaining / targetDist;

    if (distRatio > 0.9f)
        status = "stuck at start";
    else if (distRemaining < 5.0f)     // tune this — close in absolute terms
        status = "near miss 5y";
    else if (distRemaining < 10.0f) // tune this — close in absolute terms
        status = "near miss 10y";
    if (distRatio <= 0.1f)
        status = "near miss 10%";
    if (distRatio <= 0.2f)
        status = "near miss 20%";
    else
        status = "partial";
        
    PRINT_PATH(link, fullPath)

    return result;
}

WorldPosition TravelNodeMap::getMapOffset(uint32 mapId)
{
    for (auto& offset : mapOffsets)
    {
        if (offset.first == mapId)
            return offset.second;
    }

    return WorldPosition(mapId, 0, 0, 0, 0);
}
