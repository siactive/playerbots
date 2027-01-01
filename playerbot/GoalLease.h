#pragma once

#include "Common.h"
#include "Entities/ObjectGuid.h"

#include <cstdint>
#include <ctime>
#include <vector>

class Player;

namespace ai
{
    enum class GoalKind : uint8
    {
        None = 0,
        IdleWander,
        AmbientCrowd,
        DuelGate,
        QuestOrGather,
        Grind,
        WorldEvent,
        WorldPvpRaid,
        TownErrandPlan,
        SkillBookOrMount,
        WorldPvpDefense,
        GuildOrderOrMeeting,
        WorldBuffTravel,
        DungeonLfm,
        RaidLfm,
        Battleground,
        UrgentRepair,
        HumanMaster
    };

    enum class GoalTier : uint8
    {
        IdleOrWander        = 0,
        AmbientCrowdOrDuel  = 1,
        QuestAndGather      = 2,
        WorldEventOrPvp     = 3,
        TownErrand          = 4,
        SkillBookOrMount    = 5,
        PvpDefenseOrGuild   = 6,
        DungeonOrRaid       = 7,
        UrgentRepair        = 8,
        HumanMaster         = 9
    };

    inline uint32 NowGoalLeaseSec()
    {
        return static_cast<uint32>(std::time(nullptr));
    }

    struct GoalLease
    {
        GoalKind kind          = GoalKind::None;
        GoalTier tier          = GoalTier::IdleOrWander;
        uint64   token         = 0;
        uint32   acquiredAtSec = 0;
        uint32   expiresAtSec  = 0; // 0 = no automatic expiry (explicit release or preemption)
        uint32   mapId         = 0;
        int32    targetEntry   = 0;
        uint32   areaId        = 0;

        bool IsEmpty() const
        {
            return kind == GoalKind::None || token == 0;
        }

        bool IsExpired(uint32 nowSec = NowGoalLeaseSec()) const
        {
            return !IsEmpty() && expiresAtSec != 0 && nowSec >= expiresAtSec;
        }

        bool IsActive(uint32 nowSec = NowGoalLeaseSec()) const
        {
            return !IsEmpty() && (expiresAtSec == 0 || nowSec < expiresAtSec);
        }

        GoalTier GetTier(uint32 nowSec = NowGoalLeaseSec()) const
        {
            return IsActive(nowSec) ? tier : GoalTier::IdleOrWander;
        }

        void Clear()
        {
            kind          = GoalKind::None;
            tier          = GoalTier::IdleOrWander;
            token         = 0;
            acquiredAtSec = 0;
            expiresAtSec  = 0;
            mapId         = 0;
            targetEntry   = 0;
            areaId        = 0;
        }
    };

    enum class TownErrandStep : uint8
    {
        Repair = 0,
        VendorSell,
        Mail,
        AhSell,
        AhBuy,
        Bank,
        VendorBuy,
        ClassTrainer,
        TradeTrainer,
        CraftStation,
        None = 255
    };

    struct TownErrandPlan
    {
        std::vector<TownErrandStep> steps;
        size_t     currentIndex     = 0;
        uint32     hubAreaId        = 0;
        uint32     mapId            = 0;
        ObjectGuid currentTargetGuid;
        uint32     startedAtSec     = 0;
        uint32     stepStartedAtSec = 0;
        uint32     expiresAtSec     = 0;

        bool IsEmpty() const
        {
            return steps.empty();
        }

        bool IsExpired(uint32 nowSec = NowGoalLeaseSec()) const
        {
            return expiresAtSec != 0 && nowSec >= expiresAtSec;
        }

        bool IsActive(uint32 nowSec = NowGoalLeaseSec()) const
        {
            return !steps.empty() && currentIndex < steps.size() && !IsExpired(nowSec);
        }

        TownErrandStep CurrentStep() const
        {
            return currentIndex < steps.size() ? steps[currentIndex] : TownErrandStep::None;
        }

        bool AdvanceStep(uint32 nowSec = NowGoalLeaseSec())
        {
            if (currentIndex < steps.size())
                ++currentIndex;
            currentTargetGuid.Clear();
            stepStartedAtSec = nowSec;
            return currentIndex < steps.size();
        }

        bool SkipStep(uint32 nowSec = NowGoalLeaseSec())
        {
            return AdvanceStep(nowSec);
        }

        void Clear()
        {
            steps.clear();
            currentIndex     = 0;
            hubAreaId        = 0;
            mapId            = 0;
            currentTargetGuid.Clear();
            startedAtSec     = 0;
            stepStartedAtSec = 0;
            expiresAtSec     = 0;
        }

        bool HasStep(TownErrandStep step) const
        {
            for (size_t i = currentIndex; i < steps.size(); ++i)
            {
                if (steps[i] == step)
                    return true;
            }
            return false;
        }
    };

    // Fired synchronously outside Stage A whenever an existing lease is displaced by a new owner
    // or torn down on bot logout (preemptor == GoalKind::None). Callbacks MUST null-check
    // bot->GetPlayerbotAI(), which may be nullptr during ~PlayerbotAI() teardown.
    using GoalLeasePreemptCallback = void(*)(Player* bot, const GoalLease& displaced, GoalKind preemptor);

    bool RegisterGoalLeasePreemptCallback(GoalLeasePreemptCallback cb);
    void NotifyGoalLeasePreempted(Player* bot, const GoalLease& displaced, GoalKind preemptor);
    uint64 AllocateGoalLeaseToken();

    const char* GoalKindToString(GoalKind kind);
    const char* GoalTierToString(GoalTier tier);
    const char* TownErrandStepToString(TownErrandStep step);
}
