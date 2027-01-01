#pragma once

#include "Common.h"
#include "Entities/ObjectGuid.h"
#include "Globals/SharedDefines.h"
#include "CapitalDungeonLfmMgr.h"

#include <ctime>
#include <map>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

class Group;
class Player;

namespace ai
{
    enum class CapitalRaidLfmState : uint8
    {
        Recruiting   = 0,
        HumanLeading = 1,
        WorldBuffing = 2,
        Dispatched   = 3
    };

    struct ClassicRaidSpec
    {
        uint32 mapId;
        uint32 targetSize;    // 20 or 40
        uint32 minZoneIn;     // 15 or 25
        uint8 minTanks;       // 2 or 3
        uint8 maxTanks;       // 2 or 4
        uint8 minHealers;     // 4 or 8
        uint8 maxHealers;     // 5 or 10
        uint32 hubZoneId;     // staging zone ID
        const char* shortName;
        const char* displayName;
        uint8 contentPhase;
    };

    struct CapitalRaidLfmCampaign
    {
        uint32 id = 0;
        Team team = TEAM_NONE;
        ObjectGuid leaderGuid;      // Bot recruiter/coordinator
        ObjectGuid humanLeaderGuid; // Set once a human replies 'lfm join'
        uint32 groupId = 0;
        uint32 mapId = 0;
        uint32 targetSize = 40;
        uint32 minZoneIn = 25;
        uint8 minTanks = 3;
        uint8 maxTanks = 4;
        uint8 minHealers = 8;
        uint8 maxHealers = 10;
        std::string shortName;
        std::string displayName;
        CapitalRaidLfmState state = CapitalRaidLfmState::Recruiting;
        time_t createdAt = 0;
        time_t expiresAt = 0;
        time_t lastBroadcastAt = 0;
        time_t lastBotRecruitAt = 0;
        time_t humanHoldUntil = 0;
        time_t worldBuffStartedAt = 0;
        time_t stagingGraceUntil = 0;
        time_t enteredRaidAt = 0;
        time_t dispatchedAt = 0;
        uint32 worldBuffPeakCount = 0;
        uint8 channelCycle = 0;
        bool autoFillEnabled = true;
        bool enteredRaid = false;
        bool worldBuffDone = false;
    };

    struct PendingRaidHumanOffer
    {
        uint32 campaignId = 0;
        ObjectGuid leaderBotGuid;
        time_t expiresAt = 0;
    };

    struct CapitalRaidOrder
    {
        uint32 mapId = 0;
        uint32 groupId = 0;
        std::string raidName;
        time_t expiresAt = 0;
        time_t stagingGraceUntil = 0;
    };

    class CapitalRaidLfmMgr
    {
    public:
        CapitalRaidLfmMgr() = default;

        // Called periodically on the WorldThread from RandomPlayerbotMgr::UpdateAIInternal.
        void Update();

        // Thread-safe queries (safe from MapThreads, SenseThreads, and WorldThread).
        bool GetActiveRaidOrder(uint32 botGuidLow, uint32& outMapId, std::string& outRaidName) const;
        bool GetActiveRaidRallyState(uint32 botGuidLow, ExteriorRallyState& outState) const;
        void MarkRaidRallyStarted(uint32 groupId, time_t now);
        void MarkRaidRallyComplete(uint32 groupId, char const* reason = nullptr);
        void MarkRaidRallyAborted(uint32 groupId, char const* reason = nullptr);
        bool HasActiveRaidCommitment(Player const* bot) const;
        bool IsWithinStagingGrace(Player const* bot) const;
        uint32 GetMinZoneInForMap(uint32 mapId) const;
        bool HasPendingHumanOffer(uint32 humanGuidLow) const;
        bool IsRaidCampaignBot(Player const* bot) const;

        // WorldThread command handlers invoked by LfmCommandAction.
        bool HandleLfmJoin(Player* bot, Player* requester);
        bool HandleLfmPass(Player* bot, Player* requester);
        bool HandleLfmStatus(Player* bot, Player* requester);
        void AppendLfmStatusLines(Player* bot, Player* requester);
        bool HandleLfmStop(Player* bot, Player* requester);

        // Diagnostic helper for logs/status.
        uint32 GetActiveCampaignCount(Team team) const;

        // GoalLease preemption callback (registered once; safe from MapThreads and WorldThread).
        static void OnGoalLeasePreempted(Player* bot, GoalLease const& displaced, GoalKind preemptor);

        static const std::vector<ClassicRaidSpec>& GetRaidCatalog();
        static const ClassicRaidSpec* FindRaidByMapId(uint32 mapId);

    private:
        struct RaidRoleCounts
        {
            uint32 members = 1;
            uint32 tanks = 0;
            uint32 healers = 0;
            uint32 dps = 0;
            bool hasHuman = false;
        };

        static bool IsPlayerInCapitalCity(Player const* player);
        static RaidRoleCounts InspectRoleCounts(Player* leaderOrMember, Group* group);
        static std::string FormatNeededRoles(RaidRoleCounts const& counts, ClassicRaidSpec const& spec);
        static bool PlayerFitsNeededRole(Player* player, RaidRoleCounts const& counts, ClassicRaidSpec const& spec);
        static void EnsureCapitalChannels(Player* bot);
        static bool SendGroupInvite(Player* inviter, Player* invitee);
        static void LeaveBattlegroundQueueIfQueued(Player* member);

        struct PendingInviteLease
        {
            uint32 campaignId = 0;
            time_t expiresAt = 0;
        };

        static void EnsureLeaseHookRegistered();
        static uint32 ComputeLeaseDurationSec(time_t now, time_t expiresAt, uint32 fallbackSec);
        static void AcquireRaidLease(Player* bot, uint32 durationSec, uint32 mapId);
        static void ReleaseRaidLeases(std::vector<ObjectGuid> const& guids);

        void HandleGoalLeasePreempted(Player* bot, GoalLease const& displaced, GoalKind preemptor);
        void ReconcileAndPassLeadership(time_t now);
        void SeedNewCampaigns(time_t now);
        void BroadcastPendingAds(time_t now);
        void WhisperEligibleHumansInCapitals(time_t now);
        void RecruitRaidBots(time_t now);
        void AdvanceWorldBuffingAndDispatch(time_t now);
        void FinalizeDispatchToRaid(CapitalRaidLfmCampaign& camp, Group* group, time_t now, bool stripWorldBuffs);
        void RemoveOrderLocked(uint32 botGuidLow);
        void ClearGroupOrdersLocked(Group* group, ObjectGuid fallbackBotGuid);

        mutable std::shared_mutex m_mutex;
        std::unordered_map<uint32, CapitalRaidLfmCampaign> m_campaigns;
        std::unordered_map<uint32, PendingRaidHumanOffer> m_pendingHumanOffers; // humanGuidLow -> offer
        std::unordered_map<uint32, time_t> m_humanAskCooldownUntil;             // humanGuidLow -> unix ts
        std::unordered_map<uint32, time_t> m_groupDispatchCooldownUntil;        // groupId -> unix ts
        std::unordered_map<uint32, time_t> m_leaderDispatchCooldownUntil;       // leaderGuidLow -> unix ts
        std::unordered_map<uint32, CapitalRaidOrder> m_raidOrders;              // botGuidLow -> order
        std::unordered_map<uint32, ExteriorRallyState> m_groupRallyStates;      // groupId -> exterior rally state
        std::unordered_map<uint32, PendingInviteLease> m_pendingInviteLeases;   // botGuidLow -> in-flight recruit lease
        std::vector<std::pair<uint32, ObjectGuid>> m_pendingPreemptedMembers;   // (groupId, botGuid) to remove on WorldThread
        std::vector<ObjectGuid> m_pendingLeaseReleaseGuids;                     // deferred GoalKind::RaidLfm releases for WorldThread
        std::vector<uint32> m_pendingLeaseReleaseGroupIds;                      // deferred group lease releases for WorldThread
        std::vector<ObjectGuid> m_pendingStripWorldBuffBots;                    // deferred -wbuff travel strips for WorldThread
        std::vector<uint32> m_pendingStripWorldBuffGroupIds;                    // deferred group -wbuff travel strips for WorldThread
        std::map<Team, time_t> m_lastFactionBroadcast;
        time_t m_lastUpdateAt = 0;
        time_t m_lastFastReconcileAt = 0;
        uint32 m_nextCampaignId = 1;
    };
}
