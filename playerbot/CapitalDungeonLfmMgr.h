#pragma once

#include "Common.h"
#include "Entities/ObjectGuid.h"
#include "Globals/SharedDefines.h"
#include "GoalLease.h"
#include "WorldPosition.h"

#include <ctime>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

class Group;
class Player;

namespace ai
{
    enum class CapitalLfmState : uint8
    {
        Recruiting = 0,
        HumanLeading = 1,
        Dispatched = 2
    };

    struct ClassicDungeonSpec
    {
        uint32 mapId;
        uint8 wingId;          // 0 = whole dungeon; 1..4 = wing on shared map (SM/Mara/BRS/DM/Strat)
        uint32 meetingStoneAreaId;
        uint8 minLevel;
        uint8 maxLevel;
        uint32 teamMask;       // 0 = both, ALLIANCE, HORDE
        uint32 preferredMapId; // overworld continent preference (0 = EK, 1 = Kalimdor, UINT32_MAX = none)
        const char* shortName;
        const char* displayName;
        uint32 hostZoneId;     // overworld AreaTable zone containing the dungeon entrance
    };

    struct CapitalLfmCampaign
    {
        uint32 id = 0;
        Team team = TEAM_NONE;
        ObjectGuid leaderGuid;      // Bot recruiter/coordinator
        ObjectGuid humanLeaderGuid; // Set once a human replies 'lfm join'
        uint32 groupId = 0;
        uint32 mapId = 0;
        uint8 wingId = 0;
        uint32 meetingStoneAreaId = 0;
        uint8 minLevel = 0;
        uint8 maxLevel = 0;
        std::string shortName;
        std::string displayName;
        CapitalLfmState state = CapitalLfmState::Recruiting;
        time_t createdAt = 0;
        time_t expiresAt = 0;
        time_t lastBroadcastAt = 0;
        time_t lastBotRecruitAt = 0;
        time_t humanHoldUntil = 0;
        uint8 channelCycle = 0;
        bool autoFillEnabled = true;
        bool enteredDungeon = false;
        time_t enteredDungeonAt = 0;
        time_t dispatchedAt = 0;
    };

    struct PendingHumanOffer
    {
        uint32 campaignId = 0;
        ObjectGuid leaderBotGuid;
        time_t expiresAt = 0;
    };

    struct CapitalDungeonOrder
    {
        uint32 mapId = 0;
        uint8 wingId = 0;
        uint32 groupId = 0;
        std::string dungeonName;
        time_t expiresAt = 0;
    };

    struct ExteriorRallyState
    {
        uint32 targetMapId = 0;
        uint32 groupId = 0;
        uint8 spotIdx = 0;
        WorldPosition rallyPos;
        time_t rallyStartedAt = 0;
        bool rallyComplete = false;
    };

    class CapitalDungeonLfmMgr
    {
    public:
        CapitalDungeonLfmMgr() = default;

        // Called periodically on the WorldThread from RandomPlayerbotMgr::UpdateAIInternal.
        void Update();

        // Thread-safe query for TravelValues / ChooseTravelTargetAction (safe from MapThreads & SenseThreads).
        bool GetActiveDungeonOrder(uint32 botGuidLow, uint32& outMapId, std::string& outDungeonName, uint8* outWingId = nullptr) const;

        // Safe exterior rally system (shared catalog + thread-safe per-group staging state).
        static WorldPosition SelectExteriorRallyPoint(uint32 targetMapId, Team team, uint32 groupId, uint8* outSpotIdx = nullptr);
        static bool GetActiveExteriorRallyState(Player const* bot, ExteriorRallyState& outState, bool& outIsRaid);
        bool GetActiveDungeonRallyState(uint32 botGuidLow, ExteriorRallyState& outState) const;
        void MarkDungeonRallyStarted(uint32 groupId, time_t now);
        void MarkDungeonRallyComplete(uint32 groupId, char const* reason = nullptr);
        void MarkDungeonRallyAborted(uint32 groupId, char const* reason = nullptr);

        // Shared multi-wing helpers for SM (189), Maraudon (349), BRS (229), Dire Maul (429), and Stratholme (329).
        static bool IsUbrsBoss(int32 entry);
        static bool IsBossInDungeonWing(uint32 mapId, uint8 wingId, int32 entry);
        static uint8 InferPhysicalDungeonWing(uint32 mapId, float x, float y);

        // Thread-safe query for BG guards & wipe-resilience checks (safe from MapThreads & WorldThread).
        // Returns true if bot or its group holds an active non-expired CapitalDungeonOrder or active LFM campaign.
        bool HasActiveDungeonCommitment(Player const* bot) const;

        // WorldThread command handlers invoked by LfmCommandAction.
        bool HandleLfmJoin(Player* bot, Player* requester);
        bool HandleLfmPass(Player* bot, Player* requester);
        bool HandleLfmStatus(Player* bot, Player* requester);
        bool HandleLfmStop(Player* bot, Player* requester);

        // Diagnostic helper for logs/status.
        uint32 GetActiveCampaignCount(Team team) const;

        // GoalLease preemption callback (registered once; safe from MapThreads and WorldThread).
        static void OnGoalLeasePreempted(Player* bot, GoalLease const& displaced, GoalKind preemptor);

    private:
        struct GroupRoleCounts
        {
            uint32 members = 1;
            bool hasTank = false;
            bool hasHealer = false;
            uint32 dpsCount = 0;
            bool hasHuman = false;
        };

        static const std::vector<ClassicDungeonSpec>& GetDungeonCatalog();
        static const ClassicDungeonSpec* FindDungeonByMapId(uint32 mapId);
        static bool IsPlayerInCapitalCity(Player const* player);
        static GroupRoleCounts InspectRoleCounts(Player* leaderOrMember, Group* group, bool allowFlexTank = false);
        static std::string FormatNeededRoles(GroupRoleCounts const& counts);
        static bool PlayerFitsNeededRole(Player* player, GroupRoleCounts const& counts, bool allowFlexTank = false);
        static void EnsureCapitalChannels(Player* bot);
        static bool SendGroupInvite(Player* inviter, Player* invitee);
        static bool BotHasIncompleteDungeonQuest(Player* bot, uint32 mapId);
        static void LeaveBattlegroundQueueIfQueued(Player* member);

        struct PendingInviteLease
        {
            uint32 campaignId = 0;
            time_t expiresAt = 0;
        };

        static void EnsureLeaseHookRegistered();
        static uint32 ComputeLeaseDurationSec(time_t now, time_t expiresAt, uint32 fallbackSec);
        static void AcquireDungeonLease(Player* bot, uint32 durationSec, uint32 mapId);
        static void ReleaseDungeonLeases(std::vector<ObjectGuid> const& guids);

        void HandleGoalLeasePreempted(Player* bot, GoalLease const& displaced, GoalKind preemptor);
        void ReconcileAndPassLeadership(time_t now);
        void SeedNewCampaigns(time_t now);
        void BroadcastPendingAds(time_t now);
        void WhisperEligibleHumansInCapitals(time_t now);
        void RecruitCapitalBots(time_t now);
        void DispatchReadySquads(time_t now);
        void DispatchPreformedCapitalSquads(time_t now);
        void RemoveOrderLocked(uint32 botGuidLow);
        void ClearGroupOrdersLocked(Group* group, ObjectGuid fallbackBotGuid);

        mutable std::mutex m_mutex;
        std::unordered_map<uint32, CapitalLfmCampaign> m_campaigns;
        std::unordered_map<uint32, PendingHumanOffer> m_pendingHumanOffers;    // humanGuidLow -> offer
        std::unordered_map<uint32, time_t> m_humanAskCooldownUntil;            // humanGuidLow -> unix ts
        std::unordered_map<uint32, time_t> m_groupDispatchCooldownUntil;       // groupId -> unix ts
        std::unordered_map<uint32, time_t> m_leaderDispatchCooldownUntil;      // leaderGuidLow -> unix ts
        std::unordered_map<uint32, CapitalDungeonOrder> m_dungeonOrders;       // botGuidLow -> order
        std::unordered_map<uint32, ExteriorRallyState> m_groupRallyStates;     // groupId -> exterior rally state
        std::unordered_map<uint32, PendingInviteLease> m_pendingInviteLeases;  // botGuidLow -> in-flight recruit lease
        std::vector<ObjectGuid> m_pendingAbortDisbandLeaders;                  // SenseThread-queued aborted leaders to disband on WorldThread if scattered
        std::vector<std::pair<uint32, ObjectGuid>> m_pendingPreemptedMembers;  // (groupId, botGuid) to remove on WorldThread
        std::vector<ObjectGuid> m_pendingLeaseReleaseGuids;                    // deferred GoalKind::DungeonLfm releases for WorldThread
        std::vector<uint32> m_pendingLeaseReleaseGroupIds;                     // deferred group lease releases for WorldThread
        std::map<Team, time_t> m_lastFactionBroadcast;
        std::map<Team, time_t> m_lastPreformedDispatch;
        time_t m_lastUpdateAt = 0;
        time_t m_lastFastReconcileAt = 0;
        uint32 m_nextCampaignId = 1;
    };
}
