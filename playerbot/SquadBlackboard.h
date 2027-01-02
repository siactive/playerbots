#pragma once

#include "Common.h"
#include "Entities/ObjectGuid.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <shared_mutex>
#include <unordered_map>

class Group;
class Map;
class Player;
struct SpellEntry;

namespace ai
{
    uint64 NowSquadMs();

    enum class SquadHealerRole : uint8
    {
        Any        = 0,
        TankHealer = 1,
        RaidHealer = 2
    };

    enum class InterruptPriority : uint8
    {
        None         = 0,
        Filler       = 1,
        HighDamage   = 2,
        HealOrCc     = 3,
        CriticalBoss = 4
    };

    enum class SquadPullState : uint8
    {
        Idle       = 0,
        Staging    = 1,
        Pulling    = 2,
        Engaged    = 3,
        Recovering = 4
    };

    struct IncomingHealSlot
    {
        ObjectGuid targetGuid;
        ObjectGuid casterGuid;
        uint32     amount      = 0;
        uint64     expiresAtMs = 0;
    };

    struct InterruptClaim
    {
        ObjectGuid        mobGuid;
        ObjectGuid        claimerGuid;
        uint32            spellId     = 0;
        InterruptPriority priority    = InterruptPriority::None;
        uint64            expiresAtMs = 0;
    };

    struct StickyTaskSlot
    {
        uint32     taskTag     = 0;
        uint32     subKey      = 0;
        ObjectGuid assigneeGuid;
        ObjectGuid targetGuid;
        uint64     expiresAtMs = 0;
    };

    struct BreadcrumbPoint
    {
        uint32 mapId        = 0;
        float  x            = 0.0f;
        float  y            = 0.0f;
        float  z            = 0.0f;
        uint64 recordedAtMs = 0;
    };

    struct CcClaim
    {
        ObjectGuid mobGuid;
        ObjectGuid casterGuid;
        uint32     spellId     = 0;
        uint64     expiresAtMs = 0;
    };

    struct SquadBoardKey
    {
        uint32 groupKey   = 0;
        uint32 mapId      = 0;
        uint32 instanceId = 0;

        bool IsValid() const { return groupKey != 0; }
        bool operator==(SquadBoardKey const& other) const
        {
            return groupKey == other.groupKey && mapId == other.mapId && instanceId == other.instanceId;
        }
        bool operator!=(SquadBoardKey const& other) const { return !(*this == other); }
    };

    struct SquadBoardKeyHash
    {
        size_t operator()(SquadBoardKey const& k) const noexcept
        {
            size_t h = static_cast<size_t>(k.groupKey);
            h ^= static_cast<size_t>(k.mapId) + 0x9e3779b9u + (h << 6) + (h >> 2);
            h ^= static_cast<size_t>(k.instanceId) + 0x9e3779b9u + (h << 6) + (h >> 2);
            return h;
        }
    };

    // Per-group, per-(mapId, instanceId) shared coordination state.
    // All getters take std::shared_lock and are 100% const / Stage A (SenseThreads) safe.
    // All mutators early-return if ai::IsInParallelBotSense() is true.
    class SquadBlackboard
    {
    public:
        static constexpr size_t kMaxIncomingHeals   = 40;
        static constexpr size_t kMaxInterruptClaims = 16;
        static constexpr size_t kMaxTankSlots       = 8;
        static constexpr size_t kMaxHealerSlots     = 16;
        static constexpr size_t kMaxSideAssigns     = 40;
        static constexpr size_t kMaxStickyTasks     = 24;
        static constexpr size_t kMaxBreadcrumbs     = 4;
        static constexpr size_t kMaxCcClaims        = 16;
        static constexpr uint64 kPullHoldDurationMs = 4000;

        explicit SquadBlackboard(SquadBoardKey key = {}) : m_key(key), m_lastActiveMs(NowSquadMs()) {}
        explicit SquadBlackboard(uint32 groupKey) : m_key{ groupKey, 0, 0 }, m_lastActiveMs(NowSquadMs()) {}

        uint32 GetGroupKey() const { return m_key.groupKey; }
        SquadBoardKey GetBoardKey() const { return m_key; }
        uint64 GetLastActiveMs() const { return m_lastActiveMs.load(std::memory_order_relaxed); }
        void TouchActive(uint64 nowMs = NowSquadMs()) { m_lastActiveMs.store(nowMs, std::memory_order_relaxed); }

        // --- Pillar 1: Healer Role Split & Incoming-Heal Reservations ---
        SquadHealerRole GetHealerRole(ObjectGuid botGuid) const;
        uint32 GetIncomingHealAmount(ObjectGuid targetGuid, ObjectGuid excludeCasterGuid = ObjectGuid()) const;
        uint8 GetIncomingHealerCount(ObjectGuid targetGuid, ObjectGuid excludeCasterGuid = ObjectGuid()) const;
        void RegisterIncomingHeal(ObjectGuid casterGuid, ObjectGuid targetGuid, uint32 amount, uint32 castTimeMs);
        void ClearIncomingHealFrom(ObjectGuid casterGuid);

        // --- Pillar 2: Interrupt Rotation & Claim Registry ---
        static InterruptPriority ClassifyInterruptSpell(SpellEntry const* spellInfo);
        bool IsInterruptAlreadyClaimed(ObjectGuid mobGuid, uint32 spellId, ObjectGuid selfGuid) const;
        bool TryClaimInterrupt(ObjectGuid mobGuid, uint32 spellId, ObjectGuid claimerGuid, InterruptPriority prio, uint32 castRemainingMs);
        void ClearInterruptClaimsForMob(ObjectGuid mobGuid);
        void ClearAllInterruptClaims();

        // --- Pillar 3: Sticky Encounter Role Roster ---
        void RefreshRosterIfNeeded(Group* group, Map* map, bool force = false);
        int8 GetTankSlotIndex(ObjectGuid botGuid) const;
        ObjectGuid GetPrimaryTankGuid() const;
        bool IsPrimaryTank(ObjectGuid botGuid) const;
        uint8 GetAssignedTankCount() const;
        int8 GetStickySide(ObjectGuid botGuid) const;
        ObjectGuid GetStickyTaskAssignee(uint32 taskTag, uint32 subKey) const;
        ObjectGuid GetStickyTaskTarget(uint32 taskTag, uint32 subKey) const;
        ObjectGuid GetOrClaimStickyTask(uint32 taskTag, uint32 subKey, ObjectGuid candidateGuid, ObjectGuid targetGuid, uint32 ttlMs = 15000);
        void ReleaseStickyTask(uint32 taskTag, uint32 subKey);
        void ClearStickyTasksForAssignee(ObjectGuid assigneeGuid);
        void ClearStickyTasksByTag(uint32 taskTag);

        // --- Pillar 4: Pull State Machine & Cleared Breadcrumb Trail ---
        SquadPullState GetPullState() const;
        ObjectGuid GetPullerGuid() const;
        ObjectGuid GetPullTargetGuid() const;
        bool GetPullAnchor(uint32& mapId, float& x, float& y, float& z) const;
        bool IsPullHoldActive() const;
        void BeginPull(ObjectGuid pullerGuid, ObjectGuid targetGuid, uint32 mapId, float anchorX, float anchorY, float anchorZ);
        void SetPullState(SquadPullState state);
        void RecordClearedBreadcrumb(uint32 mapId, float x, float y, float z);
        bool GetNearestClearedBreadcrumb(uint32 mapId, float fromX, float fromY, float fromZ, float& outX, float& outY, float& outZ) const;

        // --- Pillar 5: Shared CC & Focus-Target Registry ---
        bool IsMobCcClaimedByOther(ObjectGuid mobGuid, ObjectGuid selfGuid) const;
        bool IsMobCcClaimed(ObjectGuid mobGuid) const;
        bool TryClaimCc(ObjectGuid mobGuid, ObjectGuid casterGuid, uint32 spellId, uint32 ttlMs = 8000);
        void ClearCcClaim(ObjectGuid mobGuid);
        void ClearAllCcClaims();
        ObjectGuid GetFocusTarget() const;
        void SetFocusTarget(ObjectGuid targetGuid, uint32 ttlMs = 4000);
        void ClearFocusTarget();

        // Combat-lifecycle transition helper (clears transient pull/interrupt/CC claims cleanly).
        void OnGroupCombatEnded();

    private:
        SquadBoardKey m_key{};
        std::atomic<uint64> m_lastActiveMs{ 0 };
        mutable std::shared_mutex m_mutex;

        // Pillar 1
        std::array<IncomingHealSlot, kMaxIncomingHeals> m_incomingHeals{};

        // Pillar 2
        std::array<InterruptClaim, kMaxInterruptClaims> m_interruptClaims{};

        // Pillar 3
        uint64 m_lastRosterRefreshMs   = 0;
        uint32 m_lastRosterMemberCount = 0;
        std::array<ObjectGuid, kMaxTankSlots>      m_tankSlots{};
        std::array<ObjectGuid, kMaxHealerSlots>    m_healerSlots{};
        std::array<SquadHealerRole, kMaxHealerSlots> m_healerRoles{};
        std::array<ObjectGuid, kMaxSideAssigns>    m_sideAssignGuids{};
        std::array<uint8, kMaxSideAssigns>         m_sideAssignValue{};
        std::array<StickyTaskSlot, kMaxStickyTasks> m_stickyTasks{};

        // Pillar 4
        SquadPullState m_pullState       = SquadPullState::Idle;
        ObjectGuid     m_pullerGuid;
        ObjectGuid     m_pullTargetGuid;
        uint32         m_pullAnchorMapId = 0;
        float          m_pullAnchorX     = 0.0f;
        float          m_pullAnchorY     = 0.0f;
        float          m_pullAnchorZ     = 0.0f;
        uint64         m_pullStartedAtMs = 0;

        std::array<BreadcrumbPoint, kMaxBreadcrumbs> m_breadcrumbs{};
        uint8  m_breadcrumbWriteIdx = 0;
        uint8  m_breadcrumbCount    = 0;
        uint32 m_breadcrumbMapId    = 0;

        // Pillar 5
        std::array<CcClaim, kMaxCcClaims> m_ccClaims{};
        ObjectGuid m_focusTargetGuid;
        uint64     m_focusExpiresAtMs = 0;
    };

    class SquadBlackboardMgr
    {
    public:
        static SquadBlackboardMgr& Instance();

        // Computes a unique non-zero key for normal/raid groups (Group::GetId())
        // and BG raid groups (high bit set + instanceId + team bit). Returns 0 if ungrouped/uncreated.
        static uint32 ComputeGroupKey(Group const* group, Player const* bot);

        // Computes composite (groupKey, mapId, instanceId) board key. Returns invalid key (groupKey == 0)
        // when ungrouped, uncreated, or !bot->IsInWorld().
        static SquadBoardKey ComputeBoardKey(Group const* group, Player const* bot);

        std::shared_ptr<SquadBlackboard> GetOrCreate(SquadBoardKey key);
        std::shared_ptr<SquadBlackboard> GetOrCreate(uint32 groupId, uint32 mapId = 0, uint32 instanceId = 0)
        {
            return GetOrCreate(SquadBoardKey{ groupId, mapId, instanceId });
        }
        std::shared_ptr<SquadBlackboard> Find(SquadBoardKey key) const;
        std::shared_ptr<SquadBlackboard> Find(uint32 groupId, uint32 mapId = 0, uint32 instanceId = 0) const
        {
            return Find(SquadBoardKey{ groupId, mapId, instanceId });
        }
        void Remove(uint32 groupId);
        void PruneStaleGroups();

    private:
        mutable std::shared_mutex m_mutex;
        std::unordered_map<SquadBoardKey, std::shared_ptr<SquadBlackboard>, SquadBoardKeyHash> m_boards;
    };
}

#define sSquadBlackboardMgr ai::SquadBlackboardMgr::Instance()
