#include "GoalLease.h"

#include <array>
#include <atomic>
#include <mutex>

namespace ai
{
    namespace
    {
        constexpr size_t kMaxGoalLeaseCallbacks = 16;

        std::mutex s_callbackRegMutex;
        std::array<GoalLeasePreemptCallback, kMaxGoalLeaseCallbacks> s_callbacks{};
        std::atomic<size_t> s_callbackCount{ 0 };
        std::atomic<uint64> s_nextLeaseToken{ 1 };
    }

    bool RegisterGoalLeasePreemptCallback(GoalLeasePreemptCallback cb)
    {
        if (!cb)
            return false;

        std::lock_guard<std::mutex> lock(s_callbackRegMutex);
        size_t const count = s_callbackCount.load(std::memory_order_relaxed);
        for (size_t i = 0; i < count; ++i)
        {
            if (s_callbacks[i] == cb)
                return true;
        }

        if (count >= kMaxGoalLeaseCallbacks)
            return false;

        s_callbacks[count] = cb;
        s_callbackCount.store(count + 1, std::memory_order_release);
        return true;
    }

    void NotifyGoalLeasePreempted(Player* bot, const GoalLease& displaced, GoalKind preemptor)
    {
        if (!bot || displaced.IsEmpty())
            return;

        size_t const count = s_callbackCount.load(std::memory_order_acquire);
        for (size_t i = 0; i < count; ++i)
        {
            if (GoalLeasePreemptCallback cb = s_callbacks[i])
                cb(bot, displaced, preemptor);
        }
    }

    uint64 AllocateGoalLeaseToken()
    {
        uint64 token = s_nextLeaseToken.fetch_add(1, std::memory_order_relaxed);
        if (token == 0)
            token = s_nextLeaseToken.fetch_add(1, std::memory_order_relaxed);
        return token;
    }

    const char* GoalKindToString(GoalKind kind)
    {
        switch (kind)
        {
            case GoalKind::None:                return "None";
            case GoalKind::IdleWander:          return "IdleWander";
            case GoalKind::AmbientCrowd:        return "AmbientCrowd";
            case GoalKind::DuelGate:            return "DuelGate";
            case GoalKind::QuestOrGather:       return "QuestOrGather";
            case GoalKind::Grind:               return "Grind";
            case GoalKind::WorldEvent:          return "WorldEvent";
            case GoalKind::WorldPvpRaid:        return "WorldPvpRaid";
            case GoalKind::TownErrandPlan:      return "TownErrandPlan";
            case GoalKind::SkillBookOrMount:    return "SkillBookOrMount";
            case GoalKind::WorldPvpDefense:     return "WorldPvpDefense";
            case GoalKind::GuildOrderOrMeeting: return "GuildOrderOrMeeting";
            case GoalKind::WorldBuffTravel:     return "WorldBuffTravel";
            case GoalKind::DungeonLfm:          return "DungeonLfm";
            case GoalKind::RaidLfm:             return "RaidLfm";
            case GoalKind::Battleground:        return "Battleground";
            case GoalKind::UrgentRepair:        return "UrgentRepair";
            case GoalKind::HumanMaster:         return "HumanMaster";
            default:                            return "Unknown";
        }
    }

    const char* GoalTierToString(GoalTier tier)
    {
        switch (tier)
        {
            case GoalTier::IdleOrWander:       return "IdleOrWander";
            case GoalTier::AmbientCrowdOrDuel: return "AmbientCrowdOrDuel";
            case GoalTier::QuestAndGather:     return "QuestAndGather";
            case GoalTier::WorldEventOrPvp:    return "WorldEventOrPvp";
            case GoalTier::TownErrand:         return "TownErrand";
            case GoalTier::SkillBookOrMount:   return "SkillBookOrMount";
            case GoalTier::PvpDefenseOrGuild:  return "PvpDefenseOrGuild";
            case GoalTier::DungeonOrRaid:      return "DungeonOrRaid";
            case GoalTier::UrgentRepair:       return "UrgentRepair";
            case GoalTier::HumanMaster:        return "HumanMaster";
            default:                           return "Unknown";
        }
    }

    const char* TownErrandStepToString(TownErrandStep step)
    {
        switch (step)
        {
            case TownErrandStep::Repair:       return "Repair";
            case TownErrandStep::VendorSell:   return "VendorSell";
            case TownErrandStep::Mail:         return "Mail";
            case TownErrandStep::AhSell:       return "AhSell";
            case TownErrandStep::AhBuy:        return "AhBuy";
            case TownErrandStep::Bank:         return "Bank";
            case TownErrandStep::VendorBuy:    return "VendorBuy";
            case TownErrandStep::ClassTrainer: return "ClassTrainer";
            case TownErrandStep::TradeTrainer: return "TradeTrainer";
            case TownErrandStep::CraftStation: return "CraftStation";
            case TownErrandStep::None:         return "None";
            default:                           return "Unknown";
        }
    }
}
