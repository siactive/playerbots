#pragma once

#include "Common.h"
#include "Entities/ObjectGuid.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Player;

namespace ai
{
    enum PlaystyleFlag : uint16
    {
        PLAYSTYLE_NONE           = 0,
        PvE_DungeonRat           = 1 << 0,
        PvP_BgJunkie             = 1 << 1,
        AhCrafter                = 1 << 2,
        Explorer                 = 1 << 3,
        RpChatter                = 1 << 4,
        Raider                   = 1 << 5
    };

    enum class BotGuildRole : uint8
    {
        Member       = 0,
        GuildCrafter = 1,
        DungeonLead  = 2,
        RaidLead     = 3,
        Officer      = 4
    };

    enum SocialEdgeFlag : uint8
    {
        SOCIAL_FLAG_NONE = 0,
        Friend           = 1 << 0,
        DungeonBuddy     = 1 << 1,
        GuildBuddy       = 1 << 2,
        PvpRival         = 1 << 3,
        TrustedCrafter   = 1 << 4,
        HumanPlayer      = 1 << 5
    };

    enum class MemoryKind : uint8
    {
        None           = 0,
        BossKill       = 1,
        Wipe           = 2,
        LootWin        = 3,
        Trade          = 4,
        Duel           = 5,
        PvpKill        = 6,
        ChatNote       = 7,
        GuildEvent     = 8,
        LevelMilestone = 9
    };

    struct BotProfile
    {
        uint32       guid            = 0;
        uint8        archetype       = 0;
        uint8        typingStyle     = 0;
        uint8        vibe            = 0;
        uint16       playstyleFlags  = 0;
        BotGuildRole guildRole       = BotGuildRole::Member;
        std::string  currentGoal;
        int8         mood            = 0; // -50..+50
        uint32       dungeonsCleared = 0;
        uint32       raidsCleared    = 0;
        uint32       pvpKillsTracked = 0;
        uint32       duelsWon        = 0;
        uint32       tradesCompleted = 0;
        uint64       updatedAt       = 0;
        bool         dirty           = false;
    };

    struct SocialEdge
    {
        uint32      botGuid           = 0;
        uint32      otherGuid         = 0;
        int16       affinity          = 0; // -100..+100
        uint8       flags             = 0; // SocialEdgeFlag bitmask
        uint16      sharedDungeons    = 0;
        uint16      sharedTrades      = 0;
        uint16      pvpEncounters     = 0;
        uint64      lastInteractionAt = 0;
        std::string lastContext;
        bool        dirty             = false;
    };

    struct EpisodicMemory
    {
        uint64      id         = 0;
        uint32      botGuid    = 0;
        uint32      otherGuid  = 0;
        MemoryKind  kind       = MemoryKind::None;
        uint8       importance = 1; // 1..10
        std::string summary;
        uint64      createdAt  = 0;
    };

    struct RecentChannelLine
    {
        std::string senderName;
        std::string text;
        uint32      senderGuid   = 0;
        uint64      timestampSec = 0;
    };

    struct LlmIntentRequest
    {
        enum class Type : uint8
        {
            InviteSpeaker = 0,
            OfferService  = 1,
            MemoryNote    = 2,
            AffinityNudge = 3
        };

        Type        type = Type::MemoryNote;
        ObjectGuid  speakerGuid;
        std::string arg;
        int8        delta = 0;
    };

    // Sharded (16 shards by botGuid % 16) persistent profile, social graph, episodic memory,
    // and shared recent-chat context store.
    // ZERO synchronous SQL on Map/World hot paths: bulk boot load + batched async flush + shutdown flush.
    // All getters take std::shared_lock and are 100% Stage A (SenseThreads) safe.
    class BotSocialMgr
    {
    public:
        static constexpr size_t kShardCount        = 16;
        static constexpr size_t kMaxEdgesPerBot    = 24;
        static constexpr size_t kMaxMemoriesPerBot = 8;
        static constexpr size_t kMaxLinesPerChannel = 16;
        static constexpr size_t kMaxTrackedChannels = 256;

        static BotSocialMgr& Instance();

        // Boot & persistence lifecycle (World thread / shutdown only).
        void Init();
        bool IsInitialized() const { return m_initialized.load(std::memory_order_acquire); }
        void FlushDirtyToDb(size_t maxBotsPerTick = 64);
        void FlushAllToDb();

        // Coherent profile creation / lookup (seeds archetype, typingStyle, vibe, playstyleFlags,
        // currentGoal from race, class, level, mounted state, and GUID).
        BotProfile GetOrCreateProfile(Player const* bot);

        // Read-only Stage A safe getters.
        bool TryGetProfile(uint32 botGuid, BotProfile& out) const;
        int16 GetAffinity(uint32 botGuid, uint32 otherGuid) const;
        uint16 GetPlaystyleFlags(uint32 botGuid) const;
        bool GetRelationship(uint32 botGuid, uint32 otherGuid, SocialEdge& out) const;
        void GetTopRelationships(uint32 botGuid, std::vector<SocialEdge>& out, size_t limit = 5) const;
        void GetRelevantMemories(uint32 botGuid, uint32 focusOtherGuid, std::vector<EpisodicMemory>& out, size_t limit = 3) const;

        // Profile mutators (sharded unique_lock).
        void SetGuildRole(uint32 botGuid, BotGuildRole role);
        void UpdateCurrentGoal(uint32 botGuid, const std::string& goal);
        void AdjustMood(uint32 botGuid, int8 delta);

        // Social & episodic memory event recorders (bounded 24 edges / 8 memories per bot).
        void RecordInteraction(uint32 botGuid, uint32 otherGuid, int16 affinityDelta, uint8 addFlags,
                               const std::string& context, bool isOtherHuman = false);
        void AddMemory(uint32 botGuid, uint32 otherGuid, MemoryKind kind, uint8 importance, const std::string& summary);

        void RecordBossKill(Player* bot, const std::string& bossName, const std::vector<uint32>& teammateGuids, bool isRaid);
        void RecordDungeonClear(Player* bot, const std::string& dungeonName, const std::vector<uint32>& teammateGuids);
        void RecordWipe(Player* bot, const std::string& locationName);
        void RecordLootWin(Player* bot, const std::string& itemName);
        void RecordTrade(Player* bot, Player* other, const std::string& note);
        void RecordDuelResult(Player* bot, Player* opponent, bool won);
        void RecordPvpKill(Player* bot, Player* victim);
        void RecordLevelMilestone(Player* bot, uint32 newLevel);

        // Shared recent-chat ring buffer across channels (guild, party/raid, zone, trade, LFG, whisper).
        static uint32 MakeChannelKey(uint32 chatMsgType, uint32 scopeId);
        static uint32 MakeChannelKeyForPlayer(Player const* bot, uint32 chatMsgType, std::string const& chanName = "", uint32 otherGuidLow = 0);
        void RecordChannelLine(uint32 channelKey, const std::string& senderName, const std::string& text, uint32 senderGuid = 0);
        std::vector<RecentChannelLine> GetRecentChannelLines(uint32 channelKey, size_t limit = 8) const;

        // Human-readable prompt helpers.
        static const char* ArchetypeToString(uint8 archetype);
        static const char* TypingStyleToString(uint8 style);
        static const char* VibeToString(uint8 vibe);
        static const char* GuildRoleToString(BotGuildRole role);
        static const char* MoodToString(int8 mood);
        static std::string PlaystyleFlagsToString(uint16 flags);

    private:
        BotSocialMgr() = default;

        struct BotMemoryState
        {
            std::vector<EpisodicMemory> items;
            bool dirty = false;
        };

        struct Shard
        {
            mutable std::shared_mutex mutex;
            std::unordered_map<uint32, BotProfile> profiles;
            std::unordered_map<uint32, std::vector<SocialEdge>> edges;
            std::unordered_map<uint32, BotMemoryState> memories;
            std::unordered_set<uint32> dirtyBots;
        };

        Shard& GetShard(uint32 botGuid) { return m_shards[botGuid % kShardCount]; }
        Shard const& GetShard(uint32 botGuid) const { return m_shards[botGuid % kShardCount]; }

        static BotProfile BuildSeededProfile(Player const* bot, uint64 nowSec);
        static std::string BuildGoalForLevel(Player const* bot, uint16 playstyleFlags);
        void FlushSingleBotLockedData(uint32 botGuid,
                                      bool hasProfile, BotProfile const& profile,
                                      bool hasEdges, std::vector<SocialEdge> const& edges,
                                      bool hasMemories, std::vector<EpisodicMemory> const& memories);
        void AddMemoryLocked(Shard& shard, uint32 botGuid, uint32 otherGuid, MemoryKind kind,
                             uint8 importance, const std::string& summary, uint64 nowSec);
        void RecordInteractionLocked(Shard& shard, uint32 botGuid, uint32 otherGuid, int16 affinityDelta,
                                     uint8 addFlags, const std::string& context, bool isOtherHuman,
                                     uint64 nowSec, bool incDungeon = false, bool incTrade = false, bool incPvp = false);

        std::atomic<bool> m_initialized{ false };
        std::array<Shard, kShardCount> m_shards;

        struct ChannelRing
        {
            std::deque<RecentChannelLine> lines;
            uint64 lastUpdatedSec = 0;
        };
        mutable std::shared_mutex m_chatMutex;
        std::unordered_map<uint32, ChannelRing> m_channelHistory;
    };
}

#define sBotSocialMgr ai::BotSocialMgr::Instance()
