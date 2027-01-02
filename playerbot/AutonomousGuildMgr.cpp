#include "playerbot/AutonomousGuildMgr.h"

#include "Database/DatabaseEnv.h"
#include "Entities/Player.h"
#include "Guilds/Guild.h"
#include "Guilds/GuildMgr.h"
#include "Log/Log.h"
#include "Util/Util.h"
#include "playerbot/BotSocialMgr.h"
#include "playerbot/PlayerbotAI.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/RandomPlayerbotMgr.h"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <sstream>
#include <vector>

namespace ai
{
    namespace
    {
        struct GuildDungeonOption
        {
            uint32 mapId;
            uint8 minLvl;
            uint8 maxLvl;
            uint32 teamMask; // 0 = both, ALLIANCE, HORDE
            char const* label;
        };

        constexpr GuildDungeonOption kGuildDungeons[] = {
            { 389, 13, 19, HORDE,    "Ragefire Chasm Run" },
            {  36, 16, 24, ALLIANCE, "Deadmines Guild Run" },
            {  43, 16, 24, 0,        "Wailing Caverns Run" },
            {  33, 20, 28, 0,        "Shadowfang Keep Run" },
            {  34, 22, 30, ALLIANCE, "Stockade Guild Clear" },
            {  48, 22, 30, 0,        "Blackfathom Deeps Run" },
            {  90, 26, 35, 0,        "Gnomeregan Guild Run" },
            {  47, 28, 36, 0,        "Razorfen Kraul Run" },
            { 189, 32, 42, 0,        "Scarlet Monastery Run" },
            { 129, 36, 44, 0,        "Razorfen Downs Run" },
            {  70, 40, 48, 0,        "Uldaman Guild Run" },
            { 209, 44, 52, 0,        "Zul'Farrak Guild Run" },
            { 349, 46, 54, 0,        "Maraudon Guild Run" },
            { 109, 50, 56, 0,        "Sunken Temple Run" },
            { 230, 52, 60, 0,        "Blackrock Depths Run" },
            { 329, 56, 60, 0,        "Stratholme Guild Run" },
            { 289, 56, 60, 0,        "Scholomance Guild Run" },
            { 429, 56, 60, 0,        "Dire Maul Guild Run" }
        };

        struct GuildPvpOption
        {
            int32 zoneId;
            uint8 minLvl;
            uint8 maxLvl;
            char const* label;
        };

        constexpr GuildPvpOption kGuildPvpEvents[] = {
            { 331, 18, 32, "Ashenvale Border Skirmish" },
            { 267, 22, 40, "Hillsbrad Tarren Mill Raid" },
            {  33, 30, 48, "Stranglethorn Vale Warband" },
            {  45, 32, 46, "Arathi Highlands Patrol" },
            { 139, 52, 60, "Eastern Plaguelands Warband" }
        };

        GuildIdentity PickInitialIdentity(uint32 guildId, uint32 avgLevel)
        {
            if (avgLevel >= 55)
            {
                switch (guildId % 5u)
                {
                    case 0: return GuildIdentity::Raiding;
                    case 1: return GuildIdentity::DungeonFocused;
                    case 2: return GuildIdentity::PvpWarband;
                    case 3: return GuildIdentity::CraftingTrade;
                    default: return GuildIdentity::Raiding;
                }
            }

            switch (guildId % 6u)
            {
                case 0: return GuildIdentity::Leveling;
                case 1: return GuildIdentity::DungeonFocused;
                case 2: return GuildIdentity::CraftingTrade;
                case 3: return GuildIdentity::PvpWarband;
                case 4: return GuildIdentity::DungeonFocused;
                default: return GuildIdentity::SocialRP;
            }
        }

        uint32 GetTopCraftingSkill(Player const* bot)
        {
            if (!bot)
                return 0;

            static constexpr uint32 kCraftSkills[] = {
                SKILL_ALCHEMY,
                SKILL_BLACKSMITHING,
                SKILL_ENGINEERING,
                SKILL_LEATHERWORKING,
                SKILL_TAILORING,
                SKILL_ENCHANTING,
                SKILL_COOKING
            };

            uint32 best = 0;
            for (uint32 sk : kCraftSkills)
            {
                uint32 const val = bot->GetSkillValue(sk);
                if (val > best)
                    best = val;
            }
            return best;
        }

        std::string BuildVanillaMotd(Guild const* guild, GuildCulture const& culture, uint32 avgLevel)
        {
            std::string const& gName = guild->GetName();
            bool const hasEvent = (culture.activeEventKind != GuildEventKind::None && !culture.activeEventLabel.empty());

            std::ostringstream oss;
            switch (culture.identity)
            {
                case GuildIdentity::DungeonFocused:
                    if (hasEvent)
                        oss << gName << " | Next up: " << culture.activeEventLabel << ". Stock food, water & ammo before pull!";
                    else
                        oss << gName << " | Dungeon runs daily (avg lvl " << avgLevel << "). Speak up in gchat for tank/heals!";
                    break;
                case GuildIdentity::PvpWarband:
                    if (hasEvent)
                        oss << gName << " | Warband call: " << culture.activeEventLabel << ". Rally up and watch gchat!";
                    else
                        oss << gName << " | Battlegrounds & world PvP active. Group up before queueing and guard your healers.";
                    break;
                case GuildIdentity::CraftingTrade:
                    if (hasEvent)
                        oss << gName << " | " << culture.activeEventLabel << "! Share spare mats with guild crafters before vendoring.";
                    else
                        oss << gName << " | Crafters online - check gchat for potions, bags, ammo & enchants before hitting AH.";
                    break;
                case GuildIdentity::Raiding:
                    if (hasEvent)
                        oss << gName << " | " << culture.activeEventLabel << ". Repair up, bring resist pots & consumables!";
                    else
                        oss << gName << " | Endgame prep (avg lvl " << avgLevel << "): finish attunements and stock raid consumes.";
                    break;
                case GuildIdentity::SocialRP:
                    if (hasEvent)
                        oss << "Safe travels, " << gName << "! Join us for " << culture.activeEventLabel << " whenever you're free.";
                    else
                        oss << "Welcome to " << gName << "! Lend a hand to guildmates on the road and enjoy Azeroth.";
                    break;
                case GuildIdentity::Leveling:
                default:
                    if (hasEvent)
                        oss << gName << " | Forming " << culture.activeEventLabel << " - whisper officers or speak up in gchat!";
                    else
                        oss << "Welcome to " << gName << "! Help guildies with tough quests and call out dungeon runs in gchat.";
                    break;
            }

            std::string motd = oss.str();
            if (motd.size() > 120u)
                motd.resize(120u);
            return motd;
        }
    }

    AutonomousGuildMgr& AutonomousGuildMgr::Instance()
    {
        static AutonomousGuildMgr s_instance;
        return s_instance;
    }

    const char* AutonomousGuildMgr::GuildIdentityToString(GuildIdentity id)
    {
        switch (id)
        {
            case GuildIdentity::Leveling:       return "Leveling";
            case GuildIdentity::DungeonFocused: return "Dungeon-Focused";
            case GuildIdentity::PvpWarband:     return "PvP Warband";
            case GuildIdentity::CraftingTrade:  return "Crafting & Trade";
            case GuildIdentity::Raiding:        return "Raiding";
            case GuildIdentity::SocialRP:       return "Social & Adventure";
            default:                            return "Leveling";
        }
    }

    const char* AutonomousGuildMgr::GuildEventKindToString(GuildEventKind kind)
    {
        switch (kind)
        {
            case GuildEventKind::GuildDungeonRun: return "Guild Dungeon Run";
            case GuildEventKind::GuildWorldPvp:   return "Guild World PvP";
            case GuildEventKind::GuildCraftDrive: return "Guild Crafting Drive";
            case GuildEventKind::GuildRaidNight:  return "Guild Raid Night";
            case GuildEventKind::None:
            default:                              return "None";
        }
    }

    std::string AutonomousGuildMgr::EscapeSqlString(std::string const& input)
    {
        std::string escaped = input;
        CharacterDatabase.escape_string(escaped);
        return escaped;
    }

    void AutonomousGuildMgr::Init()
    {
        std::unique_lock<std::shared_mutex> lock(m_mutex);
        if (m_initialized)
            return;

        // Idempotent table creation (matches sql/custom/m2a_bot_social_memory.sql).
        CharacterDatabase.DirectPExecute(
            "CREATE TABLE IF NOT EXISTS ai_playerbot_guild_culture ("
            "  guild_id INT UNSIGNED NOT NULL PRIMARY KEY,"
            "  identity TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  motd_updated_at BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "  next_event_at BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "  active_event_kind TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  active_event_target INT NOT NULL DEFAULT 0,"
            "  active_event_label VARCHAR(96) NOT NULL DEFAULT '',"
            "  updated_at BIGINT UNSIGNED NOT NULL DEFAULT 0"
            ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4"
        );

        // 1. Collect all random-bot account IDs from config + LoginDatabase RNDBOT% prefix.
        m_botAccountIds.clear();
        for (uint32 accId : sPlayerbotAIConfig.randomBotAccounts)
        {
            if (accId != 0)
                m_botAccountIds.insert(accId);
        }

        std::string prefix = sPlayerbotAIConfig.randomBotAccountPrefix;
        if (prefix.empty())
            prefix = "RNDBOT";
        for (char& ch : prefix)
            ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        LoginDatabase.escape_string(prefix);

        if (auto accRes = LoginDatabase.PQuery("SELECT id FROM account WHERE UPPER(username) LIKE '%s%%'", prefix.c_str()))
        {
            do
            {
                uint32 const accId = accRes->Fetch()[0].GetUInt32();
                if (accId != 0)
                    m_botAccountIds.insert(accId);
            }
            while (accRes->NextRow());
        }

        // 2. Identify every guild that has ANY human-account member or leader (online or offline).
        //    These guilds are permanently protected from autonomous MOTD, rank, role, or event changes.
        m_humanGuildIds.clear();
        if (auto gmRes = CharacterDatabase.Query(
            "SELECT gm.guildid, c.account FROM guild_member gm "
            "INNER JOIN characters c ON c.guid = gm.guid"))
        {
            do
            {
                Field* f = gmRes->Fetch();
                uint32 const guildId = f[0].GetUInt32();
                uint32 const accountId = f[1].GetUInt32();
                if (guildId != 0 && (m_botAccountIds.empty() || m_botAccountIds.find(accountId) == m_botAccountIds.end()))
                    m_humanGuildIds.insert(guildId);
            }
            while (gmRes->NextRow());
        }

        if (auto leaderRes = CharacterDatabase.Query(
            "SELECT g.guildid, c.account FROM guild g "
            "INNER JOIN characters c ON c.guid = g.leaderguid"))
        {
            do
            {
                Field* f = leaderRes->Fetch();
                uint32 const guildId = f[0].GetUInt32();
                uint32 const accountId = f[1].GetUInt32();
                if (guildId != 0 && (m_botAccountIds.empty() || m_botAccountIds.find(accountId) == m_botAccountIds.end()))
                    m_humanGuildIds.insert(guildId);
            }
            while (leaderRes->NextRow());
        }

        // 3. Bulk-load persisted bot-guild cultures (strictly skipping any human-protected guilds).
        m_cultures.clear();
        if (auto res = CharacterDatabase.Query(
            "SELECT guild_id, identity, motd_updated_at, next_event_at, active_event_kind, active_event_target, active_event_label "
            "FROM ai_playerbot_guild_culture"))
        {
            do
            {
                Field* f = res->Fetch();
                uint32 const guildId = f[0].GetUInt32();
                if (guildId == 0 || m_humanGuildIds.count(guildId))
                    continue;

                GuildCulture c;
                c.guildId = guildId;
                uint8 const rawIdentity = f[1].GetUInt8();
                c.identity = (rawIdentity <= static_cast<uint8>(GuildIdentity::SocialRP))
                    ? static_cast<GuildIdentity>(rawIdentity)
                    : GuildIdentity::Leveling;
                c.motdUpdatedAt = f[2].GetUInt64();
                c.nextEventAt = f[3].GetUInt64();
                uint8 const rawEvent = f[4].GetUInt8();
                c.activeEventKind = (rawEvent <= static_cast<uint8>(GuildEventKind::GuildRaidNight))
                    ? static_cast<GuildEventKind>(rawEvent)
                    : GuildEventKind::None;
                c.activeEventTarget = f[5].GetInt32();
                c.activeEventLabel = f[6].GetCppString();
                c.dirty = false;
                m_cultures[guildId] = std::move(c);
            }
            while (res->NextRow());
        }

        m_initialized = true;
        sLog.outString("AutonomousGuildMgr: Loaded %zu bot guild cultures (%zu bot accounts, %zu human-protected guilds).",
            m_cultures.size(), m_botAccountIds.size(), m_humanGuildIds.size());
    }

    bool AutonomousGuildMgr::GetGuildCulture(uint32 guildId, GuildCulture& out) const
    {
        if (guildId == 0)
            return false;

        std::shared_lock<std::shared_mutex> lock(m_mutex);
        if (m_humanGuildIds.count(guildId))
            return false;

        auto it = m_cultures.find(guildId);
        if (it == m_cultures.end())
            return false;

        out = it->second;
        return true;
    }

    bool AutonomousGuildMgr::HasActiveGuildDungeonEvent(uint32 guildId, uint32& outMapId) const
    {
        if (guildId == 0)
            return false;

        std::shared_lock<std::shared_mutex> lock(m_mutex);
        if (m_humanGuildIds.count(guildId))
            return false;

        auto it = m_cultures.find(guildId);
        if (it == m_cultures.end())
            return false;

        if (it->second.activeEventKind == GuildEventKind::GuildDungeonRun && it->second.activeEventTarget > 0)
        {
            outMapId = static_cast<uint32>(it->second.activeEventTarget);
            return true;
        }
        return false;
    }

    bool AutonomousGuildMgr::IsHumanProtectedGuild(uint32 guildId) const
    {
        if (guildId == 0)
            return false;

        std::shared_lock<std::shared_mutex> lock(m_mutex);
        return m_humanGuildIds.count(guildId) != 0;
    }

    void AutonomousGuildMgr::Update(uint32 nowSec)
    {
        if (!m_initialized || nowSec == 0)
            return;

        // Snapshot bot account IDs & currently known human-protected guilds without holding lock during player iteration.
        std::unordered_set<uint32> botAccountsSnapshot;
        std::unordered_set<uint32> knownHumanGuilds;
        {
            std::shared_lock<std::shared_mutex> lock(m_mutex);
            if (m_botAccountIds.empty())
                return; // Fail closed: never mutate guilds if bot accounts are unknown.
            botAccountsSnapshot = m_botAccountIds;
            knownHumanGuilds = m_humanGuildIds;
        }

        // 1. Live human protection: immediately protect any guild with an online real human player.
        std::unordered_set<uint32> newlyDetectedHumanGuilds;
        for (auto const& [hGuidLow, human] : sRandomPlayerbotMgr.GetPlayers())
        {
            if (!human)
                continue;
            uint32 const gId = human->GetGuildId();
            if (gId != 0 && !knownHumanGuilds.count(gId))
            {
                knownHumanGuilds.insert(gId);
                newlyDetectedHumanGuilds.insert(gId);
            }
        }

        // 2. Group online random bots by guildId.
        struct GuildOnlineGroup
        {
            std::vector<Player*> bots;
            uint32 levelSum = 0;
            uint32 maxLevel = 0;
            bool hasNonBot = false;
        };
        std::unordered_map<uint32, GuildOnlineGroup> onlineGuilds;

        sRandomPlayerbotMgr.ForEachPlayerbot([&](Player* bot)
        {
            if (!bot || !bot->IsInWorld())
                return;

            uint32 const gId = bot->GetGuildId();
            if (gId == 0 || knownHumanGuilds.count(gId))
                return;

            GuildOnlineGroup& grp = onlineGuilds[gId];
            if (bot->isRealPlayer() || !bot->GetSession() || !botAccountsSnapshot.count(bot->GetSession()->GetAccountId()))
            {
                grp.hasNonBot = true;
                return;
            }

            grp.bots.push_back(bot);
            uint32 const lvl = bot->GetLevel();
            grp.levelSum += lvl;
            if (lvl > grp.maxLevel)
                grp.maxLevel = lvl;
        });

        struct GuildWorkItem
        {
            uint32 guildId = 0;
            Guild* guild = nullptr;
            Team team = TEAM_NONE;
            uint32 avgLevel = 1;
            std::vector<Player*> bots;
        };
        std::vector<GuildWorkItem> botOnlyGuilds;
        botOnlyGuilds.reserve(onlineGuilds.size());

        // 3. Airtight verification: leader account AND every online member must be in botAccountsSnapshot.
        for (auto& [guildId, grp] : onlineGuilds)
        {
            if (grp.hasNonBot)
            {
                knownHumanGuilds.insert(guildId);
                newlyDetectedHumanGuilds.insert(guildId);
                continue;
            }

            if (grp.bots.empty())
                continue;

            Guild* guild = sGuildMgr.GetGuildById(guildId);
            if (!guild)
                continue;

            MemberSlot* leaderSlot = guild->GetMemberSlot(guild->GetLeaderGuid());
            if (!leaderSlot || !botAccountsSnapshot.count(leaderSlot->accountId))
            {
                knownHumanGuilds.insert(guildId);
                newlyDetectedHumanGuilds.insert(guildId);
                continue;
            }

            bool foundHumanOnline = false;
            auto memberCheck = [&](Player* member)
            {
                if (!member)
                    return;
                if (member->isRealPlayer() || !member->GetSession() || !botAccountsSnapshot.count(member->GetSession()->GetAccountId()))
                    foundHumanOnline = true;
            };
            guild->BroadcastWorker(memberCheck);

            if (foundHumanOnline)
            {
                knownHumanGuilds.insert(guildId);
                newlyDetectedHumanGuilds.insert(guildId);
                continue;
            }

            GuildWorkItem item;
            item.guildId = guildId;
            item.guild = guild;
            item.team = grp.bots.front()->GetTeam();
            item.avgLevel = std::max<uint32>(1u, grp.levelSum / static_cast<uint32>(grp.bots.size()));
            item.bots = std::move(grp.bots);
            botOnlyGuilds.push_back(std::move(item));
        }

        // Persist any newly discovered human guilds in memory and evict if they somehow existed in m_cultures.
        if (!newlyDetectedHumanGuilds.empty())
        {
            std::unique_lock<std::shared_mutex> lock(m_mutex);
            for (uint32 gId : newlyDetectedHumanGuilds)
            {
                m_humanGuildIds.insert(gId);
                if (m_cultures.erase(gId) > 0)
                    CharacterDatabase.PExecute("DELETE FROM ai_playerbot_guild_culture WHERE guild_id = %u", gId);
            }
        }

        // 4. Advance autonomous bot-guild directors (identity, roles, events, MOTD).
        struct MotdUpdate
        {
            Guild* guild = nullptr;
            std::string motd;
        };
        struct EventMemoryNote
        {
            uint32 botGuid = 0;
            std::string summary;
        };

        std::vector<MotdUpdate> motdUpdates;
        std::vector<EventMemoryNote> eventMemories;

        {
            std::unique_lock<std::shared_mutex> lock(m_mutex);

            for (GuildWorkItem const& item : botOnlyGuilds)
            {
                if (m_humanGuildIds.count(item.guildId))
                    continue;

                auto it = m_cultures.find(item.guildId);
                bool const isNew = (it == m_cultures.end());
                GuildCulture& culture = m_cultures[item.guildId];
                if (isNew)
                {
                    culture.guildId = item.guildId;
                    culture.identity = PickInitialIdentity(item.guildId, item.avgLevel);
                    culture.motdUpdatedAt = 0;
                    // Stagger initial guild events within 2-10 minutes of boot so guilds come alive organically.
                    culture.nextEventAt = static_cast<uint64>(nowSec) + urand(120u, 600u);
                    culture.activeEventKind = GuildEventKind::None;
                    culture.activeEventTarget = 0;
                    culture.dirty = true;
                }

                // Schedule/rotate periodic guild events every 45-90 minutes.
                bool eventJustChanged = false;
                if (static_cast<uint64>(nowSec) >= culture.nextEventAt)
                {
                    GuildEventKind nextKind = GuildEventKind::GuildCraftDrive;
                    int32 nextTarget = 0;
                    std::string nextLabel = "Guild Crafting & Supplies Drive";

                    if (item.avgLevel >= 58 && (culture.identity == GuildIdentity::Raiding || !urand(0, 2)))
                    {
                        nextKind = GuildEventKind::GuildRaidNight;
                        switch (urand(0, 2))
                        {
                            case 0: nextTarget = 409; nextLabel = "Molten Core Raid Night"; break;
                            case 1: nextTarget = 249; nextLabel = "Onyxia's Lair Raid"; break;
                            default: nextTarget = 309; nextLabel = "Zul'Gurub Guild Raid"; break;
                        }
                    }
                    else if (item.avgLevel >= 14 && (culture.identity == GuildIdentity::DungeonFocused ||
                                                     culture.identity == GuildIdentity::Leveling ||
                                                     culture.identity == GuildIdentity::SocialRP ||
                                                     !urand(0, 1)))
                    {
                        std::vector<GuildDungeonOption const*> matching;
                        for (auto const& opt : kGuildDungeons)
                        {
                            if (opt.teamMask != 0 && opt.teamMask != static_cast<uint32>(item.team))
                                continue;
                            if (item.avgLevel + 3u >= opt.minLvl && item.avgLevel <= opt.maxLvl + 3u)
                                matching.push_back(&opt);
                        }
                        if (!matching.empty())
                        {
                            GuildDungeonOption const* pick = matching[urand(0u, static_cast<uint32>(matching.size() - 1u))];
                            nextKind = GuildEventKind::GuildDungeonRun;
                            nextTarget = static_cast<int32>(pick->mapId);
                            nextLabel = pick->label;
                        }
                    }
                    else if (culture.identity == GuildIdentity::PvpWarband && item.avgLevel >= 18)
                    {
                        std::vector<GuildPvpOption const*> matching;
                        for (auto const& opt : kGuildPvpEvents)
                        {
                            if (item.avgLevel + 4u >= opt.minLvl && item.avgLevel <= opt.maxLvl + 4u)
                                matching.push_back(&opt);
                        }
                        if (!matching.empty())
                        {
                            GuildPvpOption const* pick = matching[urand(0u, static_cast<uint32>(matching.size() - 1u))];
                            nextKind = GuildEventKind::GuildWorldPvp;
                            nextTarget = pick->zoneId;
                            nextLabel = pick->label;
                        }
                    }

                    culture.activeEventKind = nextKind;
                    culture.activeEventTarget = nextTarget;
                    culture.activeEventLabel = nextLabel;
                    culture.nextEventAt = static_cast<uint64>(nowSec) + urand(2700u, 5400u);
                    culture.dirty = true;
                    eventJustChanged = true;

                    // Record a concise guild event memory on up to 3 online guild members.
                    size_t const notifyCap = std::min<size_t>(item.bots.size(), 3u);
                    for (size_t i = 0; i < notifyCap; ++i)
                        eventMemories.push_back({ item.bots[i]->GetGUIDLow(), "Guild organized: " + nextLabel });
                }

                // Refresh authentic Vanilla MOTD initially, on major event rotation (>=30m since last MOTD),
                // or periodically every 4-12 hours.
                uint64 const motdAge = (culture.motdUpdatedAt > 0 && nowSec >= culture.motdUpdatedAt)
                    ? (static_cast<uint64>(nowSec) - culture.motdUpdatedAt)
                    : 0ull;
                uint64 const motdCooldown = static_cast<uint64>(4u + (item.guildId % 9u)) * 3600ull; // 4-12h per guild
                bool const needMotd = (culture.motdUpdatedAt == 0) ||
                    (motdAge >= motdCooldown) ||
                    (eventJustChanged && motdAge >= 1800ull);

                if (needMotd)
                {
                    std::string newMotd = BuildVanillaMotd(item.guild, culture, item.avgLevel);
                    if (!newMotd.empty() && newMotd != item.guild->GetMOTD())
                        motdUpdates.push_back({ item.guild, std::move(newMotd) });
                    culture.motdUpdatedAt = static_cast<uint64>(nowSec);
                    culture.dirty = true;
                }
            }

            // Batched async DB flush (max 16 dirty guild rows per 60s tick).
            FlushDirtyLocked(16u);
        }

        // 5. Apply MOTDs, guild roles, and guild event memories cleanly outside m_mutex.
        for (MotdUpdate const& upd : motdUpdates)
        {
            if (upd.guild)
                upd.guild->SetMOTD(upd.motd);
        }

        for (EventMemoryNote const& note : eventMemories)
            sBotSocialMgr.AddMemory(note.botGuid, 0u, MemoryKind::GuildEvent, 4u, note.summary);

        // Assign coherent persistent BotGuildRoles in BotSocialMgr (only mutating when role changes).
        for (GuildWorkItem const& item : botOnlyGuilds)
        {
            Player* bestOfficer = nullptr;
            Player* bestDungeonLead = nullptr;
            std::vector<std::pair<uint32, Player*>> crafters;

            for (Player* b : item.bots)
            {
                if (!b || !b->IsInWorld())
                    continue;

                if (item.guild->GetLeaderGuid() == b->GetObjectGuid() || b->GetRank() <= 1)
                {
                    if (!bestOfficer || b->GetRank() < bestOfficer->GetRank() || b->GetLevel() > bestOfficer->GetLevel())
                        bestOfficer = b;
                }

                if (b->GetLevel() >= 14 && (PlayerbotAI::IsTank(b, false) || b->GetLevel() >= 40))
                {
                    if (!bestDungeonLead ||
                        (PlayerbotAI::IsTank(b, false) && !PlayerbotAI::IsTank(bestDungeonLead, false)) ||
                        b->GetLevel() > bestDungeonLead->GetLevel())
                    {
                        bestDungeonLead = b;
                    }
                }

                uint32 const topCraft = GetTopCraftingSkill(b);
                if (topCraft >= 75u)
                    crafters.emplace_back(topCraft, b);
            }

            std::sort(crafters.begin(), crafters.end(),
                [](auto const& a, auto const& b) { return a.first > b.first; });

            auto assignRoleIfNeeded = [](Player* b, BotGuildRole role)
            {
                if (!b)
                    return;
                BotProfile prof = sBotSocialMgr.GetOrCreateProfile(b);
                if (prof.guildRole != role)
                    sBotSocialMgr.SetGuildRole(b->GetGUIDLow(), role);
            };

            if (bestOfficer)
                assignRoleIfNeeded(bestOfficer, BotGuildRole::Officer);

            if (bestDungeonLead && bestDungeonLead != bestOfficer)
            {
                BotGuildRole const leadRole = (bestDungeonLead->GetLevel() >= 58)
                    ? BotGuildRole::RaidLead
                    : BotGuildRole::DungeonLead;
                assignRoleIfNeeded(bestDungeonLead, leadRole);
            }

            size_t assignedCrafters = 0;
            for (auto const& [skillVal, craftBot] : crafters)
            {
                if (craftBot == bestOfficer || craftBot == bestDungeonLead)
                    continue;
                assignRoleIfNeeded(craftBot, BotGuildRole::GuildCrafter);
                if (++assignedCrafters >= 2u)
                    break;
            }
        }
    }

    void AutonomousGuildMgr::FlushDirtyLocked(size_t maxGuilds)
    {
        if (maxGuilds == 0)
            return;

        uint64 const nowSec = static_cast<uint64>(std::time(nullptr));
        size_t flushed = 0;
        for (auto& [guildId, c] : m_cultures)
        {
            if (!c.dirty || m_humanGuildIds.count(guildId))
                continue;

            std::string const labelEsc = EscapeSqlString(c.activeEventLabel);
            CharacterDatabase.PExecute(
                "REPLACE INTO ai_playerbot_guild_culture "
                "(guild_id, identity, motd_updated_at, next_event_at, active_event_kind, active_event_target, active_event_label, updated_at) "
                "VALUES (%u, %u, " UI64FMTD ", " UI64FMTD ", %u, %d, '%s', " UI64FMTD ")",
                c.guildId,
                static_cast<uint32>(c.identity),
                c.motdUpdatedAt,
                c.nextEventAt,
                static_cast<uint32>(c.activeEventKind),
                c.activeEventTarget,
                labelEsc.c_str(),
                nowSec
            );
            c.dirty = false;
            if (++flushed >= maxGuilds)
                break;
        }
    }

    void AutonomousGuildMgr::FlushAllToDb()
    {
        std::unique_lock<std::shared_mutex> lock(m_mutex);
        if (!m_initialized)
            return;

        FlushDirtyLocked(m_cultures.size());
    }
}
