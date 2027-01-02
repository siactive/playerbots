#pragma once

#include "Common.h"

#include <cstdint>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

class Guild;

namespace ai
{
    enum class GuildIdentity : uint8
    {
        Leveling       = 0,
        DungeonFocused = 1,
        PvpWarband     = 2,
        CraftingTrade  = 3,
        Raiding        = 4,
        SocialRP       = 5
    };

    enum class GuildEventKind : uint8
    {
        None            = 0,
        GuildDungeonRun = 1,
        GuildWorldPvp   = 2,
        GuildCraftDrive = 3,
        GuildRaidNight  = 4
    };

    struct GuildCulture
    {
        uint32 guildId            = 0;
        GuildIdentity identity    = GuildIdentity::Leveling;
        uint64 motdUpdatedAt      = 0;
        uint64 nextEventAt        = 0;
        GuildEventKind activeEventKind = GuildEventKind::None;
        int32 activeEventTarget   = 0;
        std::string activeEventLabel;
        bool dirty                = false;
    };

    // Autonomous director for bot-only guilds: assigns coherent guild identity, persistent
    // guild roles (Officer/GuildCrafter/DungeonLead/RaidLead), authentic Vanilla MOTDs, and
    // periodic guild events (Dungeon Runs / World PvP / Craft Drives / Raid Nights).
    // Strictly protects ALL guilds containing any human player (online or offline).
    // Stage A (SenseThreads) safe: GetGuildCulture / HasActiveGuildDungeonEvent take shared_lock.
    class AutonomousGuildMgr
    {
    public:
        static AutonomousGuildMgr& Instance();

        // Boot initialization: ensures table exists, identifies all human-containing guilds,
        // and bulk-loads ai_playerbot_guild_culture (<10ms).
        void Init();

        // Periodic WorldThread tick (60s cadence from RandomPlayerbotMgr::UpdateAIInternal).
        // Zero synchronous SQL; flushes dirty rows asynchronously via CharacterDatabase.PExecute.
        void Update(uint32 nowSec);

        // Full asynchronous flush called on shutdown from World::CleanupsBeforeStop().
        void FlushAllToDb();

        // Stage A (SenseThreads) safe read-only queries.
        bool GetGuildCulture(uint32 guildId, GuildCulture& out) const;
        bool HasActiveGuildDungeonEvent(uint32 guildId, uint32& outMapId) const;
        bool IsHumanProtectedGuild(uint32 guildId) const;

        static const char* GuildIdentityToString(GuildIdentity id);
        static const char* GuildEventKindToString(GuildEventKind kind);

    private:
        AutonomousGuildMgr() = default;

        void FlushDirtyLocked(size_t maxGuilds);
        static std::string EscapeSqlString(std::string const& input);

        mutable std::shared_mutex m_mutex;
        std::unordered_map<uint32, GuildCulture> m_cultures;
        std::unordered_set<uint32> m_humanGuildIds;
        std::unordered_set<uint32> m_botAccountIds;
        bool m_initialized = false;
    };
}

#define sAutonomousGuildMgr ai::AutonomousGuildMgr::Instance()
