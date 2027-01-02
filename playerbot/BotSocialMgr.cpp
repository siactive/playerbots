#include "BotSocialMgr.h"

#include "Database/DatabaseEnv.h"
#include "Entities/Player.h"
#include "Globals/SharedDefines.h"
#include "Groups/Group.h"
#include "Log/Log.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <limits>
#include <sstream>

namespace ai
{
    namespace
    {
        uint64 NowUnixSec()
        {
            std::time_t const t = std::time(nullptr);
            return (t > 0) ? static_cast<uint64>(t) : 0ULL;
        }

        uint32 MixHash32(uint32 x)
        {
            x ^= x >> 16;
            x *= 0x7feb352dU;
            x ^= x >> 15;
            x *= 0x846ca68bU;
            x ^= x >> 16;
            return x;
        }

        uint32 Fnv1aLower32(std::string const& str)
        {
            uint32 h = 2166136261U;
            for (unsigned char c : str)
            {
                h ^= static_cast<uint32>(std::tolower(c));
                h *= 16777619U;
            }
            return h;
        }

        std::string TrimAndCap(std::string const& input, size_t maxLen)
        {
            size_t start = 0;
            while (start < input.size() && std::isspace(static_cast<unsigned char>(input[start])))
                ++start;
            size_t end = input.size();
            while (end > start && std::isspace(static_cast<unsigned char>(input[end - 1])))
                --end;

            std::string out;
            out.reserve(std::min(end - start, maxLen));
            for (size_t i = start; i < end && out.size() < maxLen; ++i)
            {
                unsigned char const ch = static_cast<unsigned char>(input[i]);
                if (ch == '\r' || ch == '\n' || ch == '\t')
                    out.push_back(' ');
                else if (ch >= 0x20)
                    out.push_back(static_cast<char>(ch));
            }
            return out;
        }

        std::string EscapeAndCapSql(std::string const& input, size_t maxLen)
        {
            std::string s = TrimAndCap(input, maxLen);
            CharacterDatabase.escape_string(s);
            return s;
        }

        int16 ClampAffinity(int32 val)
        {
            if (val < -100) return -100;
            if (val > 100)  return 100;
            return static_cast<int16>(val);
        }

        int8 ClampMood(int32 val)
        {
            if (val < -50) return -50;
            if (val > 50)  return 50;
            return static_cast<int8>(val);
        }

        bool BotHasMountOrRiding(Player const* bot)
        {
            if (!bot)
                return false;
            if (bot->IsMounted())
                return true;

            static SkillType const kRidingSkills[] = {
                SKILL_RIDING,
                SKILL_RIDING_HORSE,
                SKILL_RIDING_WOLF,
                SKILL_RIDING_TIGER,
                SKILL_RIDING_RAM,
                SKILL_RIDING_RAPTOR,
                SKILL_RIDING_MECHANOSTRIDER,
                SKILL_RIDING_UNDEAD_HORSE,
                SKILL_RIDING_KODO
            };
            for (SkillType sk : kRidingSkills)
            {
                if (bot->GetSkillValue(sk) >= 75)
                    return true;
            }

            // Paladin Warhorse (13819) / Charger (23214), Warlock Felsteed (5784) / Dreadsteed (23161)
            if (bot->HasSpell(13819) || bot->HasSpell(23214) || bot->HasSpell(5784) || bot->HasSpell(23161))
                return true;

            return false;
        }

        bool BotHasCraftingProfession(Player const* bot)
        {
            if (!bot)
                return false;
            static SkillType const kCraftSkills[] = {
                SKILL_ALCHEMY, SKILL_BLACKSMITHING, SKILL_ENCHANTING,
                SKILL_ENGINEERING, SKILL_LEATHERWORKING, SKILL_TAILORING
            };
            for (SkillType sk : kCraftSkills)
            {
                if (bot->HasSkill(sk))
                    return true;
            }
            return false;
        }

        bool IsGoalStaleForLevel(std::string const& goal, uint32 level, bool hasMount)
        {
            if (goal.empty())
                return true;
            if (level >= 40 && (goal.find("level 40 mount") != std::string::npos ||
                                goal.find("starter") != std::string::npos ||
                                goal.find("Deadmines") != std::string::npos ||
                                goal.find("Wailing Caverns") != std::string::npos))
                return true;
            if (hasMount && goal.find("level 40 mount") != std::string::npos)
                return true;
            if (level >= 55 && (goal.find("Scarlet Monastery") != std::string::npos ||
                                goal.find("Zul'Farrak") != std::string::npos))
                return true;
            if (level >= 60 && (goal.find("toward 60") != std::string::npos ||
                                goal.find("push to 60") != std::string::npos ||
                                goal.find("pushing to 40") != std::string::npos))
                return true;
            return false;
        }
    }

    BotSocialMgr& BotSocialMgr::Instance()
    {
        static BotSocialMgr instance;
        return instance;
    }

    void BotSocialMgr::Init()
    {
        if (m_initialized.load(std::memory_order_acquire))
            return;

        // Idempotent schema creation in classiccharacters at boot (before World update loop).
        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS `ai_playerbot_profile` ("
            "  `guid` INT UNSIGNED NOT NULL,"
            "  `archetype` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `typing_style` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `vibe` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `playstyle_flags` SMALLINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `guild_role` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `current_goal` VARCHAR(128) NOT NULL DEFAULT '',"
            "  `mood` TINYINT NOT NULL DEFAULT 0,"
            "  `dungeons_cleared` INT UNSIGNED NOT NULL DEFAULT 0,"
            "  `raids_cleared` INT UNSIGNED NOT NULL DEFAULT 0,"
            "  `pvp_kills_tracked` INT UNSIGNED NOT NULL DEFAULT 0,"
            "  `duels_won` INT UNSIGNED NOT NULL DEFAULT 0,"
            "  `trades_completed` INT UNSIGNED NOT NULL DEFAULT 0,"
            "  `updated_at` BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "  PRIMARY KEY (`guid`)"
            ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");

        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS `ai_playerbot_social` ("
            "  `bot_guid` INT UNSIGNED NOT NULL,"
            "  `other_guid` INT UNSIGNED NOT NULL,"
            "  `affinity` SMALLINT NOT NULL DEFAULT 0,"
            "  `flags` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `shared_dungeons` SMALLINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `shared_trades` SMALLINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `pvp_encounters` SMALLINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `last_interaction_at` BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `last_context` VARCHAR(96) NOT NULL DEFAULT '',"
            "  PRIMARY KEY (`bot_guid`, `other_guid`),"
            "  KEY `idx_bot_affinity` (`bot_guid`, `affinity`)"
            ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");

        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS `ai_playerbot_memory` ("
            "  `id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,"
            "  `bot_guid` INT UNSIGNED NOT NULL,"
            "  `other_guid` INT UNSIGNED NOT NULL DEFAULT 0,"
            "  `kind` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `importance` TINYINT UNSIGNED NOT NULL DEFAULT 1,"
            "  `summary` VARCHAR(180) NOT NULL DEFAULT '',"
            "  `created_at` BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "  PRIMARY KEY (`id`),"
            "  KEY `idx_bot_time` (`bot_guid`, `created_at`)"
            ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");

        CharacterDatabase.DirectExecute(
            "CREATE TABLE IF NOT EXISTS `ai_playerbot_guild_culture` ("
            "  `guild_id` INT UNSIGNED NOT NULL,"
            "  `identity` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `motd_updated_at` BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `next_event_at` BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `active_event_kind` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
            "  `active_event_target` INT NOT NULL DEFAULT 0,"
            "  `active_event_label` VARCHAR(96) NOT NULL DEFAULT '',"
            "  `updated_at` BIGINT UNSIGNED NOT NULL DEFAULT 0,"
            "  PRIMARY KEY (`guild_id`)"
            ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");

        uint32 profileCount = 0;
        uint32 edgeCount = 0;
        uint32 memoryCount = 0;

        if (auto res = CharacterDatabase.Query(
            "SELECT `guid`, `archetype`, `typing_style`, `vibe`, `playstyle_flags`, `guild_role`, "
            "`current_goal`, `mood`, `dungeons_cleared`, `raids_cleared`, `pvp_kills_tracked`, "
            "`duels_won`, `trades_completed`, `updated_at` FROM `ai_playerbot_profile`"))
        {
            do
            {
                Field* fields = res->Fetch();
                BotProfile p;
                p.guid            = fields[0].GetUInt32();
                p.archetype       = fields[1].GetUInt8();
                p.typingStyle     = fields[2].GetUInt8();
                p.vibe            = fields[3].GetUInt8();
                p.playstyleFlags  = fields[4].GetUInt16();
                p.guildRole       = static_cast<BotGuildRole>(fields[5].GetUInt8());
                p.currentGoal     = fields[6].GetCppString();
                p.mood            = ClampMood(fields[7].GetInt32());
                p.dungeonsCleared = fields[8].GetUInt32();
                p.raidsCleared    = fields[9].GetUInt32();
                p.pvpKillsTracked = fields[10].GetUInt32();
                p.duelsWon        = fields[11].GetUInt32();
                p.tradesCompleted = fields[12].GetUInt32();
                p.updatedAt       = fields[13].GetUInt64();
                p.dirty           = false;

                if (!p.guid)
                    continue;

                Shard& shard = GetShard(p.guid);
                std::unique_lock<std::shared_mutex> lock(shard.mutex);
                shard.profiles[p.guid] = std::move(p);
                ++profileCount;
            }
            while (res->NextRow());
        }

        if (auto res = CharacterDatabase.Query(
            "SELECT `bot_guid`, `other_guid`, `affinity`, `flags`, `shared_dungeons`, "
            "`shared_trades`, `pvp_encounters`, `last_interaction_at`, `last_context` "
            "FROM `ai_playerbot_social` ORDER BY `bot_guid`, `last_interaction_at` DESC"))
        {
            do
            {
                Field* fields = res->Fetch();
                SocialEdge e;
                e.botGuid           = fields[0].GetUInt32();
                e.otherGuid         = fields[1].GetUInt32();
                e.affinity          = ClampAffinity(fields[2].GetInt16());
                e.flags             = fields[3].GetUInt8();
                e.sharedDungeons    = fields[4].GetUInt16();
                e.sharedTrades      = fields[5].GetUInt16();
                e.pvpEncounters     = fields[6].GetUInt16();
                e.lastInteractionAt = fields[7].GetUInt64();
                e.lastContext       = fields[8].GetCppString();
                e.dirty             = false;

                if (!e.botGuid || !e.otherGuid || e.botGuid == e.otherGuid)
                    continue;

                Shard& shard = GetShard(e.botGuid);
                std::unique_lock<std::shared_mutex> lock(shard.mutex);
                auto& vec = shard.edges[e.botGuid];
                if (vec.size() < kMaxEdgesPerBot)
                {
                    vec.push_back(std::move(e));
                    ++edgeCount;
                }
            }
            while (res->NextRow());
        }

        if (auto res = CharacterDatabase.Query(
            "SELECT `id`, `bot_guid`, `other_guid`, `kind`, `importance`, `summary`, `created_at` "
            "FROM `ai_playerbot_memory` ORDER BY `bot_guid`, `importance` DESC, `created_at` DESC"))
        {
            do
            {
                Field* fields = res->Fetch();
                EpisodicMemory m;
                m.id         = fields[0].GetUInt64();
                m.botGuid    = fields[1].GetUInt32();
                m.otherGuid  = fields[2].GetUInt32();
                m.kind       = static_cast<MemoryKind>(fields[3].GetUInt8());
                m.importance = fields[4].GetUInt8();
                m.summary    = fields[5].GetCppString();
                m.createdAt  = fields[6].GetUInt64();

                if (!m.botGuid || m.summary.empty())
                    continue;

                Shard& shard = GetShard(m.botGuid);
                std::unique_lock<std::shared_mutex> lock(shard.mutex);
                auto& state = shard.memories[m.botGuid];
                if (state.items.size() < kMaxMemoriesPerBot)
                {
                    state.items.push_back(std::move(m));
                    ++memoryCount;
                }
            }
            while (res->NextRow());
        }

        m_initialized.store(true, std::memory_order_release);
        sLog.outString("[BotSocialMgr] Initialized: loaded %u profiles, %u social edges, %u episodic memories.",
            profileCount, edgeCount, memoryCount);
    }

    BotProfile BotSocialMgr::BuildSeededProfile(Player const* bot, uint64 nowSec)
    {
        BotProfile p;
        if (!bot)
            return p;

        uint32 const guid = bot->GetGUIDLow();
        uint32 const h1 = MixHash32(guid ^ 0xA511E9B3U);
        uint32 const h2 = MixHash32(h1 ^ (static_cast<uint32>(bot->getClass()) * 2654435761U));
        uint32 const h3 = MixHash32(h2 ^ (static_cast<uint32>(bot->getRace()) * 2246822519U));

        p.guid        = guid;
        p.archetype   = static_cast<uint8>(h1 % 10U);
        p.typingStyle = static_cast<uint8>((h1 >> 8) % 6U);
        p.vibe        = static_cast<uint8>((h2 >> 4) % 6U);

        uint32 const level = bot->GetLevel();
        uint16 flags = PLAYSTYLE_NONE;

        if (level >= 15 && (h2 % 100U) < 42U)
            flags |= PvE_DungeonRat;
        if (level >= 10 && (h3 % 100U) < 30U)
            flags |= PvP_BgJunkie;
        if (BotHasCraftingProfession(bot) || (h2 >> 12) % 100U < 22U)
            flags |= AhCrafter;
        if ((h3 >> 8) % 100U < 28U)
            flags |= Explorer;
        if ((h1 >> 16) % 100U < 22U)
            flags |= RpChatter;
        if (level >= 55 && ((h2 >> 16) % 100U) < 45U)
            flags |= Raider;

        if (flags == PLAYSTYLE_NONE)
            flags = (level >= 55) ? static_cast<uint16>(PvE_DungeonRat | Raider) : static_cast<uint16>(Explorer);

        p.playstyleFlags = flags;
        p.guildRole      = BotGuildRole::Member;
        p.currentGoal    = BuildGoalForLevel(bot, flags);
        p.mood           = static_cast<int8>(static_cast<int32>((h3 >> 16) % 17U) - 4); // slightly upbeat -4..+12
        p.updatedAt      = nowSec;
        p.dirty          = true;
        return p;
    }

    std::string BotSocialMgr::BuildGoalForLevel(Player const* bot, uint16 playstyleFlags)
    {
        if (!bot)
            return "exploring Azeroth";

        uint32 const level = bot->GetLevel();
        uint32 const guid = bot->GetGUIDLow();
        uint32 const pick = MixHash32(guid ^ (level * 37U)) % 4U;
        bool const isAlliance = (bot->GetTeam() == ALLIANCE);
        bool const hasMount = BotHasMountOrRiding(bot);
        bool const freeClassMount = (bot->getClass() == CLASS_PALADIN || bot->getClass() == CLASS_WARLOCK);

        if (level < 15)
        {
            static char const* kLowGoals[] = {
                "finishing starter zone quests and training new spells",
                "leveling up through early quests and gathering gear upgrades",
                "picking up professions and knocking out local quests",
                "clearing starter quests and heading toward the next zone"
            };
            return kLowGoals[pick];
        }

        if (level < 30)
        {
            if (playstyleFlags & PvE_DungeonRat)
                return isAlliance ? "running Deadmines and Stockades for blue upgrades"
                                  : "running Wailing Caverns and Shadowfang Keep for upgrades";
            if (playstyleFlags & PvP_BgJunkie)
                return "queuing Warsong Gulch between quest hubs";
            if (playstyleFlags & AhCrafter)
                return "leveling crafting professions and stocking mats while questing";
            return isAlliance ? "questing through Redridge, Duskwood, and Wetlands"
                              : "questing through the Barrens, Ashenvale, and Hillsbrad";
        }

        if (level < 40)
        {
            if (!hasMount && !freeClassMount)
                return (pick % 2 == 0)
                    ? "saving gold for my level 40 mount while running Scarlet Monastery"
                    : "grinding quests and AH sales for level 40 mount gold";
            if (playstyleFlags & PvE_DungeonRat)
                return "spamming Scarlet Monastery and Razorfen Kraul for dungeon loot";
            if (playstyleFlags & PvP_BgJunkie)
                return "running Warsong Gulch and Arathi Basin while pushing to 40";
            return "questing through Stranglethorn and Desolace on the way to 40";
        }

        if (level < 55)
        {
            if (playstyleFlags & PvE_DungeonRat)
                return (pick % 2 == 0)
                    ? "running Zul'Farrak and Maraudon for dungeon upgrades"
                    : "farming Maraudon and Sunken Temple on the road toward 60";
            if (playstyleFlags & PvP_BgJunkie)
                return "queuing Arathi Basin and Warsong Gulch between leveling zones";
            if (playstyleFlags & AhCrafter)
                return "leveling crafting toward 300 and flipping mats on the AH toward 60";
            return "questing through Tanaris, Feralas, and Un'Goro toward 60";
        }

        if (level < 60)
        {
            if (playstyleFlags & Raider)
                return "farming BRD, LBRS, and Stratholme for pre-BiS and raid attunements";
            if (playstyleFlags & PvP_BgJunkie)
                return "grinding Alterac Valley reputation while finishing the push to 60";
            return "running BRD, Scholomance, and Plaguelands quests on the final push to 60";
        }

        // Level 60 endgame goals
        if (playstyleFlags & Raider)
        {
            static char const* kRaidGoals[] = {
                "prepping consumables and running Molten Core and Onyxia raids",
                "gearing up for Blackwing Lair and Zul'Gurub raid nights",
                "chasing tier upgrades in endgame raids and helping guild dungeon runs",
                "farming raid flasks, potions, and endgame boss kills"
            };
            return kRaidGoals[pick];
        }
        if (playstyleFlags & PvP_BgJunkie)
            return (pick % 2 == 0)
                ? "pushing PvP rank in Alterac Valley and Arathi Basin"
                : "queuing Warsong Gulch and looking for world PvP skirmishes";
        if (playstyleFlags & AhCrafter)
            return "crafting endgame consumables and gear for the Auction House";
        if (playstyleFlags & PvE_DungeonRat)
            return "running Stratholme, Scholomance, Dire Maul, and UBRS for pre-BiS";

        return "running level 60 dungeons, farming gold, and helping guildmates";
    }

    BotProfile BotSocialMgr::GetOrCreateProfile(Player const* bot)
    {
        if (!bot)
            return BotProfile{};

        uint32 const guid = bot->GetGUIDLow();
        if (!guid)
            return BotProfile{};

        uint64 const nowSec = NowUnixSec();
        uint32 const level = bot->GetLevel();
        bool const hasMount = BotHasMountOrRiding(bot);
        Shard& shard = GetShard(guid);

        // Fast read path when profile already exists and is level/mount coherent.
        {
            std::shared_lock<std::shared_mutex> rlock(shard.mutex);
            auto it = shard.profiles.find(guid);
            if (it != shard.profiles.end() && !IsGoalStaleForLevel(it->second.currentGoal, level, hasMount))
                return it->second;
        }

        std::unique_lock<std::shared_mutex> wlock(shard.mutex);
        auto it = shard.profiles.find(guid);
        if (it == shard.profiles.end())
        {
            BotProfile seeded = BuildSeededProfile(bot, nowSec);
            shard.profiles[guid] = seeded;
            shard.dirtyBots.insert(guid);
            return seeded;
        }

        // Preserve any pre-populated guildRole / mood / counters if an earlier offline mutator created a stub.
        BotProfile& existing = it->second;
        if (existing.currentGoal.empty())
        {
            BotProfile seeded = BuildSeededProfile(bot, nowSec);
            existing.archetype      = seeded.archetype;
            existing.typingStyle    = seeded.typingStyle;
            existing.vibe           = seeded.vibe;
            existing.playstyleFlags = seeded.playstyleFlags;
            existing.currentGoal    = seeded.currentGoal;
            if (existing.mood == 0)
                existing.mood = seeded.mood;
            existing.updatedAt = nowSec;
            existing.dirty     = true;
            shard.dirtyBots.insert(guid);
        }
        else if (IsGoalStaleForLevel(existing.currentGoal, level, hasMount))
        {
            existing.currentGoal = BuildGoalForLevel(bot, existing.playstyleFlags);
            existing.updatedAt   = nowSec;
            existing.dirty       = true;
            shard.dirtyBots.insert(guid);
        }

        return existing;
    }

    bool BotSocialMgr::TryGetProfile(uint32 botGuid, BotProfile& out) const
    {
        if (!botGuid)
            return false;

        Shard const& shard = GetShard(botGuid);
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        auto it = shard.profiles.find(botGuid);
        if (it == shard.profiles.end())
            return false;
        out = it->second;
        return true;
    }

    int16 BotSocialMgr::GetAffinity(uint32 botGuid, uint32 otherGuid) const
    {
        if (!botGuid || !otherGuid || botGuid == otherGuid)
            return 0;

        Shard const& shard = GetShard(botGuid);
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        auto it = shard.edges.find(botGuid);
        if (it == shard.edges.end())
            return 0;

        for (SocialEdge const& e : it->second)
        {
            if (e.otherGuid == otherGuid)
                return e.affinity;
        }
        return 0;
    }

    uint16 BotSocialMgr::GetPlaystyleFlags(uint32 botGuid) const
    {
        if (!botGuid)
            return PLAYSTYLE_NONE;

        Shard const& shard = GetShard(botGuid);
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        auto it = shard.profiles.find(botGuid);
        if (it == shard.profiles.end())
            return PLAYSTYLE_NONE;
        return it->second.playstyleFlags;
    }

    bool BotSocialMgr::GetRelationship(uint32 botGuid, uint32 otherGuid, SocialEdge& out) const
    {
        if (!botGuid || !otherGuid || botGuid == otherGuid)
            return false;

        Shard const& shard = GetShard(botGuid);
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        auto it = shard.edges.find(botGuid);
        if (it == shard.edges.end())
            return false;

        for (SocialEdge const& e : it->second)
        {
            if (e.otherGuid == otherGuid)
            {
                out = e;
                return true;
            }
        }
        return false;
    }

    void BotSocialMgr::GetTopRelationships(uint32 botGuid, std::vector<SocialEdge>& out, size_t limit) const
    {
        out.clear();
        if (!botGuid || limit == 0)
            return;

        Shard const& shard = GetShard(botGuid);
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        auto it = shard.edges.find(botGuid);
        if (it == shard.edges.end() || it->second.empty())
            return;

        out = it->second;
        std::sort(out.begin(), out.end(), [](SocialEdge const& a, SocialEdge const& b)
        {
            int32 const sa = std::abs(static_cast<int32>(a.affinity)) + ((a.flags & HumanPlayer) ? 25 : 0);
            int32 const sb = std::abs(static_cast<int32>(b.affinity)) + ((b.flags & HumanPlayer) ? 25 : 0);
            if (sa != sb)
                return sa > sb;
            return a.lastInteractionAt > b.lastInteractionAt;
        });

        if (out.size() > limit)
            out.resize(limit);
    }

    void BotSocialMgr::GetRelevantMemories(uint32 botGuid, uint32 focusOtherGuid, std::vector<EpisodicMemory>& out, size_t limit) const
    {
        out.clear();
        if (!botGuid || limit == 0)
            return;

        Shard const& shard = GetShard(botGuid);
        std::shared_lock<std::shared_mutex> lock(shard.mutex);
        auto it = shard.memories.find(botGuid);
        if (it == shard.memories.end() || it->second.items.empty())
            return;

        uint64 const nowSec = NowUnixSec();
        auto scoreOf = [focusOtherGuid, nowSec](EpisodicMemory const& m) -> int64
        {
            int64 score = static_cast<int64>(m.importance) * 100;
            if (focusOtherGuid != 0 && m.otherGuid == focusOtherGuid)
                score += 600;
            uint64 const ageSec = (nowSec > m.createdAt) ? (nowSec - m.createdAt) : 0ULL;
            int64 const agePenalty = static_cast<int64>(std::min<uint64>(ageSec / 600ULL, 400ULL));
            return score - agePenalty;
        };

        out = it->second.items;
        std::sort(out.begin(), out.end(), [&](EpisodicMemory const& a, EpisodicMemory const& b)
        {
            int64 const sa = scoreOf(a);
            int64 const sb = scoreOf(b);
            if (sa != sb)
                return sa > sb;
            return a.createdAt > b.createdAt;
        });

        if (out.size() > limit)
            out.resize(limit);
    }

    void BotSocialMgr::SetGuildRole(uint32 botGuid, BotGuildRole role)
    {
        if (!botGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);
        BotProfile& p = shard.profiles[botGuid];
        p.guid = botGuid;
        if (p.guildRole == role && p.updatedAt != 0)
            return;
        p.guildRole = role;
        p.updatedAt = nowSec;
        p.dirty     = true;
        shard.dirtyBots.insert(botGuid);
    }

    void BotSocialMgr::UpdateCurrentGoal(uint32 botGuid, const std::string& goal)
    {
        if (!botGuid)
            return;

        std::string const clean = TrimAndCap(goal, 124);
        if (clean.empty())
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);
        BotProfile& p = shard.profiles[botGuid];
        p.guid = botGuid;
        if (p.currentGoal == clean)
            return;
        p.currentGoal = clean;
        p.updatedAt   = nowSec;
        p.dirty       = true;
        shard.dirtyBots.insert(botGuid);
    }

    void BotSocialMgr::AdjustMood(uint32 botGuid, int8 delta)
    {
        if (!botGuid || delta == 0)
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);
        BotProfile& p = shard.profiles[botGuid];
        p.guid = botGuid;
        int8 const nextMood = ClampMood(static_cast<int32>(p.mood) + static_cast<int32>(delta));
        if (nextMood == p.mood && p.updatedAt != 0)
            return;
        p.mood      = nextMood;
        p.updatedAt = nowSec;
        p.dirty     = true;
        shard.dirtyBots.insert(botGuid);
    }

    void BotSocialMgr::RecordInteractionLocked(Shard& shard, uint32 botGuid, uint32 otherGuid, int16 affinityDelta,
                                               uint8 addFlags, const std::string& context, bool isOtherHuman,
                                               uint64 nowSec, bool incDungeon, bool incTrade, bool incPvp)
    {
        if (!botGuid || !otherGuid || botGuid == otherGuid)
            return;

        std::string const cleanCtx = TrimAndCap(context, 92);
        auto& vec = shard.edges[botGuid];

        SocialEdge* found = nullptr;
        for (SocialEdge& e : vec)
        {
            if (e.otherGuid == otherGuid)
            {
                found = &e;
                break;
            }
        }

        if (!found)
        {
            // Enforce strict per-bot cap (24 edges), prioritizing HumanPlayer edges & high |affinity|.
            if (vec.size() >= kMaxEdgesPerBot)
            {
                size_t victimIdx = 0;
                int64 worstScore = std::numeric_limits<int64>::max();
                for (size_t i = 0; i < vec.size(); ++i)
                {
                    SocialEdge const& e = vec[i];
                    int64 score = static_cast<int64>(std::abs(static_cast<int32>(e.affinity))) * 10;
                    if (e.flags & HumanPlayer)
                        score += 10000;
                    score += static_cast<int64>(e.sharedDungeons) * 25 + static_cast<int64>(e.sharedTrades) * 15;
                    score += static_cast<int64>(e.lastInteractionAt / 3600ULL);
                    if (score < worstScore)
                    {
                        worstScore = score;
                        victimIdx = i;
                    }
                }
                vec[victimIdx] = SocialEdge{};
                found = &vec[victimIdx];
            }
            else
            {
                vec.emplace_back();
                found = &vec.back();
            }
            found->botGuid   = botGuid;
            found->otherGuid = otherGuid;
        }

        found->affinity = ClampAffinity(static_cast<int32>(found->affinity) + static_cast<int32>(affinityDelta));
        found->flags   |= addFlags;
        if (isOtherHuman)
            found->flags |= HumanPlayer;
        if (found->affinity >= 30)
            found->flags |= Friend;
        if (incDungeon && found->sharedDungeons < 65000)
            ++found->sharedDungeons;
        if (incTrade && found->sharedTrades < 65000)
            ++found->sharedTrades;
        if (incPvp && found->pvpEncounters < 65000)
            ++found->pvpEncounters;
        found->lastInteractionAt = nowSec;
        if (!cleanCtx.empty())
            found->lastContext = cleanCtx;
        found->dirty = true;

        shard.dirtyBots.insert(botGuid);
    }

    void BotSocialMgr::AddMemoryLocked(Shard& shard, uint32 botGuid, uint32 otherGuid, MemoryKind kind,
                                       uint8 importance, const std::string& summary, uint64 nowSec)
    {
        if (!botGuid)
            return;

        std::string const clean = TrimAndCap(summary, 175);
        if (clean.empty())
            return;

        uint8 const imp = std::clamp<uint8>(importance, 1, 10);
        auto& state = shard.memories[botGuid];

        // Deduplicate near-identical memory within 60s to prevent spam from repeated triggers.
        for (EpisodicMemory& existing : state.items)
        {
            if (existing.kind == kind && existing.summary == clean && nowSec <= existing.createdAt + 60ULL)
            {
                existing.createdAt  = nowSec;
                existing.importance = std::max(existing.importance, imp);
                state.dirty         = true;
                shard.dirtyBots.insert(botGuid);
                return;
            }
        }

        if (state.items.size() >= kMaxMemoriesPerBot)
        {
            size_t victimIdx = 0;
            int64 worstScore = std::numeric_limits<int64>::max();
            for (size_t i = 0; i < state.items.size(); ++i)
            {
                EpisodicMemory const& m = state.items[i];
                int64 const score = static_cast<int64>(m.importance) * 100000 + static_cast<int64>(m.createdAt / 60ULL);
                if (score < worstScore)
                {
                    worstScore = score;
                    victimIdx = i;
                }
            }
            state.items.erase(state.items.begin() + static_cast<std::ptrdiff_t>(victimIdx));
        }

        EpisodicMemory mem;
        mem.botGuid    = botGuid;
        mem.otherGuid  = otherGuid;
        mem.kind       = kind;
        mem.importance = imp;
        mem.summary    = clean;
        mem.createdAt  = nowSec;
        state.items.push_back(std::move(mem));
        state.dirty = true;
        shard.dirtyBots.insert(botGuid);
    }

    void BotSocialMgr::RecordInteraction(uint32 botGuid, uint32 otherGuid, int16 affinityDelta, uint8 addFlags,
                                         const std::string& context, bool isOtherHuman)
    {
        if (!botGuid || !otherGuid || botGuid == otherGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);
        RecordInteractionLocked(shard, botGuid, otherGuid, affinityDelta, addFlags, context, isOtherHuman, nowSec);
    }

    void BotSocialMgr::AddMemory(uint32 botGuid, uint32 otherGuid, MemoryKind kind, uint8 importance, const std::string& summary)
    {
        if (!botGuid || summary.empty())
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);
        AddMemoryLocked(shard, botGuid, otherGuid, kind, importance, summary, nowSec);
    }

    void BotSocialMgr::RecordBossKill(Player* bot, const std::string& bossName, const std::vector<uint32>& teammateGuids, bool isRaid)
    {
        if (!bot)
            return;
        uint32 const botGuid = bot->GetGUIDLow();
        if (!botGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);

        auto pit = shard.profiles.find(botGuid);
        if (pit == shard.profiles.end())
            pit = shard.profiles.emplace(botGuid, BuildSeededProfile(bot, nowSec)).first;

        BotProfile& p = pit->second;
        if (isRaid)
            ++p.raidsCleared;
        else
            ++p.dungeonsCleared;
        p.mood      = ClampMood(static_cast<int32>(p.mood) + (isRaid ? 8 : 5));
        p.updatedAt = nowSec;
        p.dirty     = true;
        shard.dirtyBots.insert(botGuid);

        uint32 primaryOther = 0;
        uint32 const botGuildId = bot->GetGuildId();
        Group const* grp = bot->GetGroup();
        Map* map = bot->GetMap();
        std::string const ctx = std::string(isRaid ? "killed raid boss " : "killed boss ") + TrimAndCap(bossName, 64);

        for (uint32 otherGuid : teammateGuids)
        {
            if (!otherGuid || otherGuid == botGuid)
                continue;

            bool isHuman = false;
            uint8 flags = DungeonBuddy;
            if (map)
            {
                if (Player* mate = map->GetPlayer(ObjectGuid(HIGHGUID_PLAYER, otherGuid)))
                {
                    if (mate->isRealPlayer())
                        isHuman = true;
                    if (botGuildId && mate->GetGuildId() == botGuildId)
                        flags |= GuildBuddy;
                }
            }
            if (isHuman && primaryOther == 0)
                primaryOther = otherGuid;

            RecordInteractionLocked(shard, botGuid, otherGuid, isRaid ? 10 : 6, flags, ctx, isHuman, nowSec, true, false, false);
        }

        if (primaryOther == 0 && !teammateGuids.empty())
            primaryOther = teammateGuids.front();

        std::string summary = std::string(isRaid ? "Downed raid boss " : "Defeated ") + TrimAndCap(bossName, 72);
        if (grp && grp->GetMembersCount() > 1)
            summary += isRaid ? " with the raid" : " with the party";
        AddMemoryLocked(shard, botGuid, primaryOther, MemoryKind::BossKill, isRaid ? 9 : 7, summary, nowSec);
    }

    void BotSocialMgr::RecordDungeonClear(Player* bot, const std::string& dungeonName, const std::vector<uint32>& teammateGuids)
    {
        if (!bot)
            return;
        uint32 const botGuid = bot->GetGUIDLow();
        if (!botGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);

        auto pit = shard.profiles.find(botGuid);
        if (pit == shard.profiles.end())
            pit = shard.profiles.emplace(botGuid, BuildSeededProfile(bot, nowSec)).first;

        BotProfile& p = pit->second;
        ++p.dungeonsCleared;
        p.mood      = ClampMood(static_cast<int32>(p.mood) + 6);
        p.updatedAt = nowSec;
        p.dirty     = true;
        shard.dirtyBots.insert(botGuid);

        uint32 primaryOther = 0;
        uint32 const botGuildId = bot->GetGuildId();
        Map* map = bot->GetMap();
        std::string const ctx = "cleared " + TrimAndCap(dungeonName, 64);

        for (uint32 otherGuid : teammateGuids)
        {
            if (!otherGuid || otherGuid == botGuid)
                continue;

            bool isHuman = false;
            uint8 flags = DungeonBuddy;
            if (map)
            {
                if (Player* mate = map->GetPlayer(ObjectGuid(HIGHGUID_PLAYER, otherGuid)))
                {
                    if (mate->isRealPlayer())
                        isHuman = true;
                    if (botGuildId && mate->GetGuildId() == botGuildId)
                        flags |= GuildBuddy;
                }
            }
            if (isHuman && primaryOther == 0)
                primaryOther = otherGuid;

            RecordInteractionLocked(shard, botGuid, otherGuid, 8, flags, ctx, isHuman, nowSec, true, false, false);
        }

        if (primaryOther == 0 && !teammateGuids.empty())
            primaryOther = teammateGuids.front();

        AddMemoryLocked(shard, botGuid, primaryOther, MemoryKind::BossKill, 7,
            "Cleared " + TrimAndCap(dungeonName, 80) + " with the group", nowSec);
    }

    void BotSocialMgr::RecordWipe(Player* bot, const std::string& locationName)
    {
        if (!bot)
            return;
        uint32 const botGuid = bot->GetGUIDLow();
        if (!botGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);

        auto pit = shard.profiles.find(botGuid);
        if (pit == shard.profiles.end())
            pit = shard.profiles.emplace(botGuid, BuildSeededProfile(bot, nowSec)).first;

        BotProfile& p = pit->second;
        p.mood      = ClampMood(static_cast<int32>(p.mood) - 7);
        p.updatedAt = nowSec;
        p.dirty     = true;
        shard.dirtyBots.insert(botGuid);

        AddMemoryLocked(shard, botGuid, 0, MemoryKind::Wipe, 6,
            "Had a rough wipe in " + TrimAndCap(locationName, 80), nowSec);
    }

    void BotSocialMgr::RecordLootWin(Player* bot, const std::string& itemName)
    {
        if (!bot || itemName.empty())
            return;
        uint32 const botGuid = bot->GetGUIDLow();
        if (!botGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);

        auto pit = shard.profiles.find(botGuid);
        if (pit == shard.profiles.end())
            pit = shard.profiles.emplace(botGuid, BuildSeededProfile(bot, nowSec)).first;

        BotProfile& p = pit->second;
        p.mood      = ClampMood(static_cast<int32>(p.mood) + 6);
        p.updatedAt = nowSec;
        p.dirty     = true;
        shard.dirtyBots.insert(botGuid);

        AddMemoryLocked(shard, botGuid, 0, MemoryKind::LootWin, 7,
            "Won " + TrimAndCap(itemName, 96) + " on a loot roll", nowSec);
    }

    void BotSocialMgr::RecordTrade(Player* bot, Player* other, const std::string& note)
    {
        if (!bot || !other || bot == other)
            return;
        uint32 const botGuid = bot->GetGUIDLow();
        uint32 const otherGuid = other->GetGUIDLow();
        if (!botGuid || !otherGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        bool const isHuman = other->isRealPlayer();
        uint8 flags = TrustedCrafter;
        if (bot->GetGuildId() && bot->GetGuildId() == other->GetGuildId())
            flags |= GuildBuddy;

        std::string const cleanNote = TrimAndCap(note, 72);
        std::string const ctx = cleanNote.empty() ? ("traded with " + std::string(other->GetName())) : cleanNote;

        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);

        auto pit = shard.profiles.find(botGuid);
        if (pit == shard.profiles.end())
            pit = shard.profiles.emplace(botGuid, BuildSeededProfile(bot, nowSec)).first;

        BotProfile& p = pit->second;
        ++p.tradesCompleted;
        p.mood      = ClampMood(static_cast<int32>(p.mood) + 3);
        p.updatedAt = nowSec;
        p.dirty     = true;
        shard.dirtyBots.insert(botGuid);

        RecordInteractionLocked(shard, botGuid, otherGuid, isHuman ? 8 : 5, flags, ctx, isHuman, nowSec, false, true, false);
        AddMemoryLocked(shard, botGuid, otherGuid, MemoryKind::Trade, isHuman ? 6 : 4,
            "Traded with " + std::string(other->GetName()) + (cleanNote.empty() ? "" : (": " + cleanNote)), nowSec);
    }

    void BotSocialMgr::RecordDuelResult(Player* bot, Player* opponent, bool won)
    {
        if (!bot || !opponent || bot == opponent)
            return;
        uint32 const botGuid = bot->GetGUIDLow();
        uint32 const oppGuid = opponent->GetGUIDLow();
        if (!botGuid || !oppGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        bool const isHuman = opponent->isRealPlayer();

        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);

        auto pit = shard.profiles.find(botGuid);
        if (pit == shard.profiles.end())
            pit = shard.profiles.emplace(botGuid, BuildSeededProfile(bot, nowSec)).first;

        BotProfile& p = pit->second;
        if (won)
            ++p.duelsWon;
        p.mood      = ClampMood(static_cast<int32>(p.mood) + (won ? 5 : -2));
        p.updatedAt = nowSec;
        p.dirty     = true;
        shard.dirtyBots.insert(botGuid);

        std::string const ctx = std::string(won ? "beat " : "lost duel to ") + opponent->GetName();
        RecordInteractionLocked(shard, botGuid, oppGuid, won ? 4 : 2, Friend, ctx, isHuman, nowSec, false, false, true);
        AddMemoryLocked(shard, botGuid, oppGuid, MemoryKind::Duel, isHuman ? 6 : 4,
            std::string(won ? "Won a duel against " : "Lost a close duel to ") + opponent->GetName(), nowSec);
    }

    void BotSocialMgr::RecordPvpKill(Player* bot, Player* victim)
    {
        if (!bot || !victim || bot == victim)
            return;
        uint32 const botGuid = bot->GetGUIDLow();
        uint32 const victimGuid = victim->GetGUIDLow();
        if (!botGuid || !victimGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        bool const isHuman = victim->isRealPlayer();

        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);

        auto pit = shard.profiles.find(botGuid);
        if (pit == shard.profiles.end())
            pit = shard.profiles.emplace(botGuid, BuildSeededProfile(bot, nowSec)).first;

        BotProfile& p = pit->second;
        ++p.pvpKillsTracked;
        p.mood      = ClampMood(static_cast<int32>(p.mood) + 3);
        p.updatedAt = nowSec;
        p.dirty     = true;
        shard.dirtyBots.insert(botGuid);

        RecordInteractionLocked(shard, botGuid, victimGuid, -6, PvpRival,
            std::string("PvP kill on ") + victim->GetName(), isHuman, nowSec, false, false, true);

        if (isHuman || (p.pvpKillsTracked % 5U) == 1U)
        {
            AddMemoryLocked(shard, botGuid, victimGuid, MemoryKind::PvpKill, isHuman ? 6 : 4,
                std::string("Took down ") + victim->GetName() + " in PvP", nowSec);
        }
    }

    void BotSocialMgr::RecordLevelMilestone(Player* bot, uint32 newLevel)
    {
        if (!bot)
            return;
        uint32 const botGuid = bot->GetGUIDLow();
        if (!botGuid)
            return;

        uint64 const nowSec = NowUnixSec();
        Shard& shard = GetShard(botGuid);
        std::unique_lock<std::shared_mutex> lock(shard.mutex);

        auto pit = shard.profiles.find(botGuid);
        if (pit == shard.profiles.end())
            pit = shard.profiles.emplace(botGuid, BuildSeededProfile(bot, nowSec)).first;

        BotProfile& p = pit->second;
        if (newLevel >= 55 && (MixHash32(botGuid) % 3U) == 0U)
            p.playstyleFlags |= Raider;

        p.currentGoal = BuildGoalForLevel(bot, p.playstyleFlags);
        p.mood        = ClampMood(static_cast<int32>(p.mood) + 10);
        p.updatedAt   = nowSec;
        p.dirty       = true;
        shard.dirtyBots.insert(botGuid);

        AddMemoryLocked(shard, botGuid, 0, MemoryKind::LevelMilestone, (newLevel == 60) ? 10 : 8,
            "Hit level " + std::to_string(newLevel) + "!", nowSec);
    }

    void BotSocialMgr::FlushSingleBotLockedData(uint32 botGuid,
                                                bool hasProfile, BotProfile const& profile,
                                                bool hasEdges, std::vector<SocialEdge> const& edges,
                                                bool hasMemories, std::vector<EpisodicMemory> const& memories)
    {
        if (!botGuid)
            return;

        if (hasProfile)
        {
            std::string const escGoal = EscapeAndCapSql(profile.currentGoal, 128);
            std::ostringstream sql;
            sql << "INSERT INTO `ai_playerbot_profile` "
                << "(`guid`, `archetype`, `typing_style`, `vibe`, `playstyle_flags`, `guild_role`, "
                << "`current_goal`, `mood`, `dungeons_cleared`, `raids_cleared`, `pvp_kills_tracked`, "
                << "`duels_won`, `trades_completed`, `updated_at`) VALUES ("
                << botGuid << ", "
                << static_cast<uint32>(profile.archetype) << ", "
                << static_cast<uint32>(profile.typingStyle) << ", "
                << static_cast<uint32>(profile.vibe) << ", "
                << static_cast<uint32>(profile.playstyleFlags) << ", "
                << static_cast<uint32>(profile.guildRole) << ", '"
                << escGoal << "', "
                << static_cast<int32>(profile.mood) << ", "
                << profile.dungeonsCleared << ", "
                << profile.raidsCleared << ", "
                << profile.pvpKillsTracked << ", "
                << profile.duelsWon << ", "
                << profile.tradesCompleted << ", "
                << profile.updatedAt << ") "
                << "ON DUPLICATE KEY UPDATE "
                << "`archetype`=VALUES(`archetype`), `typing_style`=VALUES(`typing_style`), "
                << "`vibe`=VALUES(`vibe`), `playstyle_flags`=VALUES(`playstyle_flags`), "
                << "`guild_role`=VALUES(`guild_role`), `current_goal`=VALUES(`current_goal`), "
                << "`mood`=VALUES(`mood`), `dungeons_cleared`=VALUES(`dungeons_cleared`), "
                << "`raids_cleared`=VALUES(`raids_cleared`), `pvp_kills_tracked`=VALUES(`pvp_kills_tracked`), "
                << "`duels_won`=VALUES(`duels_won`), `trades_completed`=VALUES(`trades_completed`), "
                << "`updated_at`=VALUES(`updated_at`)";
            CharacterDatabase.Execute(sql.str().c_str());
        }

        if (hasEdges)
        {
            CharacterDatabase.PExecute("DELETE FROM `ai_playerbot_social` WHERE `bot_guid` = %u", botGuid);
            if (!edges.empty())
            {
                std::ostringstream sql;
                sql << "INSERT INTO `ai_playerbot_social` "
                    << "(`bot_guid`, `other_guid`, `affinity`, `flags`, `shared_dungeons`, "
                    << "`shared_trades`, `pvp_encounters`, `last_interaction_at`, `last_context`) VALUES ";
                bool first = true;
                for (SocialEdge const& e : edges)
                {
                    if (!e.otherGuid || e.otherGuid == botGuid)
                        continue;
                    if (!first)
                        sql << ", ";
                    first = false;
                    std::string const escCtx = EscapeAndCapSql(e.lastContext, 96);
                    sql << "(" << botGuid << ", "
                        << e.otherGuid << ", "
                        << static_cast<int32>(e.affinity) << ", "
                        << static_cast<uint32>(e.flags) << ", "
                        << static_cast<uint32>(e.sharedDungeons) << ", "
                        << static_cast<uint32>(e.sharedTrades) << ", "
                        << static_cast<uint32>(e.pvpEncounters) << ", "
                        << e.lastInteractionAt << ", '"
                        << escCtx << "')";
                }
                if (!first)
                    CharacterDatabase.Execute(sql.str().c_str());
            }
        }

        if (hasMemories)
        {
            CharacterDatabase.PExecute("DELETE FROM `ai_playerbot_memory` WHERE `bot_guid` = %u", botGuid);
            if (!memories.empty())
            {
                std::ostringstream sql;
                sql << "INSERT INTO `ai_playerbot_memory` "
                    << "(`bot_guid`, `other_guid`, `kind`, `importance`, `summary`, `created_at`) VALUES ";
                bool first = true;
                for (EpisodicMemory const& m : memories)
                {
                    if (m.summary.empty())
                        continue;
                    if (!first)
                        sql << ", ";
                    first = false;
                    std::string const escSummary = EscapeAndCapSql(m.summary, 180);
                    sql << "(" << botGuid << ", "
                        << m.otherGuid << ", "
                        << static_cast<uint32>(m.kind) << ", "
                        << static_cast<uint32>(m.importance) << ", '"
                        << escSummary << "', "
                        << m.createdAt << ")";
                }
                if (!first)
                    CharacterDatabase.Execute(sql.str().c_str());
            }
        }
    }

    void BotSocialMgr::FlushDirtyToDb(size_t maxBotsPerTick)
    {
        if (!m_initialized.load(std::memory_order_acquire) || maxBotsPerTick == 0)
            return;

        struct FlushSnapshot
        {
            uint32 botGuid = 0;
            bool hasProfile = false;
            BotProfile profile;
            bool hasEdges = false;
            std::vector<SocialEdge> edges;
            bool hasMemories = false;
            std::vector<EpisodicMemory> memories;
        };

        std::vector<FlushSnapshot> batch;
        batch.reserve(std::min<size_t>(maxBotsPerTick, 256));

        static std::atomic<size_t> s_shardCursor{ 0 };
        size_t const startShard = s_shardCursor.fetch_add(1, std::memory_order_relaxed) % kShardCount;

        for (size_t offset = 0; offset < kShardCount && batch.size() < maxBotsPerTick; ++offset)
        {
            Shard& shard = m_shards[(startShard + offset) % kShardCount];
            std::unique_lock<std::shared_mutex> lock(shard.mutex);
            if (shard.dirtyBots.empty())
                continue;

            auto it = shard.dirtyBots.begin();
            while (it != shard.dirtyBots.end() && batch.size() < maxBotsPerTick)
            {
                uint32 const botGuid = *it;
                it = shard.dirtyBots.erase(it);

                FlushSnapshot snap;
                snap.botGuid = botGuid;

                if (auto pit = shard.profiles.find(botGuid); pit != shard.profiles.end() && pit->second.dirty)
                {
                    snap.hasProfile   = true;
                    snap.profile      = pit->second;
                    pit->second.dirty = false;
                }

                if (auto eit = shard.edges.find(botGuid); eit != shard.edges.end())
                {
                    bool anyDirty = false;
                    for (SocialEdge const& e : eit->second)
                    {
                        if (e.dirty)
                        {
                            anyDirty = true;
                            break;
                        }
                    }
                    if (anyDirty)
                    {
                        snap.hasEdges = true;
                        snap.edges    = eit->second;
                        for (SocialEdge& e : eit->second)
                            e.dirty = false;
                    }
                }

                if (auto mit = shard.memories.find(botGuid); mit != shard.memories.end() && mit->second.dirty)
                {
                    snap.hasMemories  = true;
                    snap.memories     = mit->second.items;
                    mit->second.dirty = false;
                }

                if (snap.hasProfile || snap.hasEdges || snap.hasMemories)
                    batch.push_back(std::move(snap));
            }
        }

        for (FlushSnapshot const& snap : batch)
            FlushSingleBotLockedData(snap.botGuid, snap.hasProfile, snap.profile,
                                     snap.hasEdges, snap.edges, snap.hasMemories, snap.memories);
    }

    void BotSocialMgr::FlushAllToDb()
    {
        if (!m_initialized.load(std::memory_order_acquire))
            return;

        uint32 totalFlushed = 0;
        for (size_t i = 0; i < kShardCount; ++i)
        {
            struct FlushSnapshot
            {
                uint32 botGuid = 0;
                bool hasProfile = false;
                BotProfile profile;
                bool hasEdges = false;
                std::vector<SocialEdge> edges;
                bool hasMemories = false;
                std::vector<EpisodicMemory> memories;
            };

            std::vector<FlushSnapshot> shardBatch;
            {
                Shard& shard = m_shards[i];
                std::unique_lock<std::shared_mutex> lock(shard.mutex);
                if (shard.dirtyBots.empty())
                    continue;

                shardBatch.reserve(shard.dirtyBots.size());
                for (uint32 botGuid : shard.dirtyBots)
                {
                    FlushSnapshot snap;
                    snap.botGuid = botGuid;

                    if (auto pit = shard.profiles.find(botGuid); pit != shard.profiles.end() && pit->second.dirty)
                    {
                        snap.hasProfile   = true;
                        snap.profile      = pit->second;
                        pit->second.dirty = false;
                    }
                    if (auto eit = shard.edges.find(botGuid); eit != shard.edges.end())
                    {
                        bool anyDirty = false;
                        for (SocialEdge const& e : eit->second)
                        {
                            if (e.dirty) { anyDirty = true; break; }
                        }
                        if (anyDirty)
                        {
                            snap.hasEdges = true;
                            snap.edges    = eit->second;
                            for (SocialEdge& e : eit->second)
                                e.dirty = false;
                        }
                    }
                    if (auto mit = shard.memories.find(botGuid); mit != shard.memories.end() && mit->second.dirty)
                    {
                        snap.hasMemories  = true;
                        snap.memories     = mit->second.items;
                        mit->second.dirty = false;
                    }

                    if (snap.hasProfile || snap.hasEdges || snap.hasMemories)
                        shardBatch.push_back(std::move(snap));
                }
                shard.dirtyBots.clear();
            }

            for (FlushSnapshot const& snap : shardBatch)
            {
                FlushSingleBotLockedData(snap.botGuid, snap.hasProfile, snap.profile,
                                         snap.hasEdges, snap.edges, snap.hasMemories, snap.memories);
                ++totalFlushed;
            }
        }

        sLog.outString("[BotSocialMgr] Shutdown flush queued %u dirty bot social records to DB.", totalFlushed);
    }

    uint32 BotSocialMgr::MakeChannelKey(uint32 chatMsgType, uint32 scopeId)
    {
        return MixHash32((chatMsgType << 24) ^ scopeId ^ (chatMsgType * 2654435761U));
    }

    uint32 BotSocialMgr::MakeChannelKeyForPlayer(Player const* bot, uint32 chatMsgType, std::string const& chanName, uint32 otherGuidLow)
    {
        if (!bot)
            return MakeChannelKey(chatMsgType, 0);

        uint32 normalizedType = chatMsgType;
        uint32 scopeId = 0;

        switch (chatMsgType)
        {
        case CHAT_MSG_GUILD:
        case CHAT_MSG_OFFICER:
            scopeId = bot->GetGuildId();
            break;

        case CHAT_MSG_RAID_LEADER:
            normalizedType = CHAT_MSG_RAID;
            // fallthrough
        case CHAT_MSG_PARTY:
        case CHAT_MSG_RAID:
            if (Group const* grp = bot->GetGroup())
                scopeId = grp->GetId();
            else
                scopeId = bot->GetMapId();
            break;

        case CHAT_MSG_BATTLEGROUND_LEADER:
            normalizedType = CHAT_MSG_BATTLEGROUND;
            // fallthrough
        case CHAT_MSG_BATTLEGROUND:
            if (bot->InBattleGround())
                scopeId = (bot->GetInstanceId() << 2) | static_cast<uint32>(bot->GetTeam() == HORDE ? 1U : 0U);
            else if (Group const* grp = bot->GetGroup())
                scopeId = grp->GetId();
            else
                scopeId = bot->GetMapId();
            break;

        case CHAT_MSG_YELL:
            normalizedType = CHAT_MSG_SAY;
            // fallthrough
        case CHAT_MSG_SAY:
        {
            uint32 const zoneOrArea = bot->GetZoneId() ? bot->GetZoneId() : bot->GetAreaId();
            scopeId = zoneOrArea ^ (bot->GetInstanceId() << 16);
            break;
        }

        case CHAT_MSG_WHISPER_INFORM:
            normalizedType = CHAT_MSG_WHISPER;
            // fallthrough
        case CHAT_MSG_WHISPER:
        {
            uint32 const a = bot->GetGUIDLow();
            uint32 const b = otherGuidLow;
            uint32 const lo = std::min(a, b);
            uint32 const hi = std::max(a, b);
            scopeId = lo ^ (hi * 2654435761U);
            break;
        }

        case CHAT_MSG_CHANNEL:
            scopeId = Fnv1aLower32(chanName) ^ (static_cast<uint32>(bot->GetTeam()) * 16777619U);
            break;

        default:
            scopeId = bot->GetZoneId();
            break;
        }

        return MakeChannelKey(normalizedType, scopeId);
    }

    void BotSocialMgr::RecordChannelLine(uint32 channelKey, const std::string& senderName, const std::string& text, uint32 senderGuid)
    {
        std::string const cleanText = TrimAndCap(text, 220);
        if (cleanText.empty() || cleanText.rfind("d:", 0) == 0)
            return;

        std::string const cleanSender = TrimAndCap(senderName, 48);
        uint64 const nowSec = NowUnixSec();

        std::unique_lock<std::shared_mutex> lock(m_chatMutex);
        auto it = m_channelHistory.find(channelKey);
        if (it == m_channelHistory.end())
        {
            if (m_channelHistory.size() >= kMaxTrackedChannels)
            {
                auto oldestIt = m_channelHistory.begin();
                for (auto scan = m_channelHistory.begin(); scan != m_channelHistory.end(); ++scan)
                {
                    if (scan->second.lastUpdatedSec < oldestIt->second.lastUpdatedSec)
                        oldestIt = scan;
                }
                m_channelHistory.erase(oldestIt);
            }
            it = m_channelHistory.emplace(channelKey, ChannelRing{}).first;
        }

        ChannelRing& ring = it->second;

        // Deduplicate broadcast messages delivered to dozens of bots on the same tick.
        size_t checked = 0;
        for (auto rit = ring.lines.rbegin(); rit != ring.lines.rend() && checked < 6; ++rit, ++checked)
        {
            if (rit->senderGuid == senderGuid && rit->text == cleanText && nowSec <= rit->timestampSec + 4ULL)
                return;
        }

        RecentChannelLine line;
        line.senderName   = cleanSender.empty() ? "Someone" : cleanSender;
        line.text         = cleanText;
        line.senderGuid   = senderGuid;
        line.timestampSec = nowSec;

        ring.lines.push_back(std::move(line));
        while (ring.lines.size() > kMaxLinesPerChannel)
            ring.lines.pop_front();
        ring.lastUpdatedSec = nowSec;
    }

    std::vector<RecentChannelLine> BotSocialMgr::GetRecentChannelLines(uint32 channelKey, size_t limit) const
    {
        std::vector<RecentChannelLine> out;
        if (limit == 0)
            return out;

        std::shared_lock<std::shared_mutex> lock(m_chatMutex);
        auto it = m_channelHistory.find(channelKey);
        if (it == m_channelHistory.end() || it->second.lines.empty())
            return out;

        auto const& lines = it->second.lines;
        size_t const take = std::min(limit, lines.size());
        out.reserve(take);
        for (size_t i = lines.size() - take; i < lines.size(); ++i)
            out.push_back(lines[i]);
        return out;
    }

    const char* BotSocialMgr::ArchetypeToString(uint8 archetype)
    {
        static char const* kNames[] = {
            "laid-back veteran",
            "eager dungeon crawler",
            "scrappy PvP competitor",
            "helpful craft-minded trader",
            "dry-humored pragmatist",
            "lore-curious explorer",
            "chatty guild socialite",
            "stoic no-nonsense grinder",
            "enthusiastic team player",
            "sarcastic old-school raider"
        };
        return kNames[archetype % (sizeof(kNames) / sizeof(kNames[0]))];
    }

    const char* BotSocialMgr::TypingStyleToString(uint8 style)
    {
        static char const* kNames[] = {
            "casual lowercase with MMO shorthand",
            "short punchy one-liners",
            "warm and conversational",
            "crisp and direct",
            "playful with light banter",
            "calm and matter-of-fact"
        };
        return kNames[style % (sizeof(kNames) / sizeof(kNames[0]))];
    }

    const char* BotSocialMgr::VibeToString(uint8 vibe)
    {
        static char const* kNames[] = {
            "friendly and relaxed",
            "competitive and driven",
            "witty and teasing",
            "focused and reliable",
            "curious and upbeat",
            "gritty and seasoned"
        };
        return kNames[vibe % (sizeof(kNames) / sizeof(kNames[0]))];
    }

    const char* BotSocialMgr::GuildRoleToString(BotGuildRole role)
    {
        switch (role)
        {
        case BotGuildRole::GuildCrafter: return "Guild Crafter";
        case BotGuildRole::DungeonLead:  return "Dungeon Lead";
        case BotGuildRole::RaidLead:     return "Raid Lead";
        case BotGuildRole::Officer:      return "Officer";
        case BotGuildRole::Member:
        default:                         return "Member";
        }
    }

    const char* BotSocialMgr::MoodToString(int8 mood)
    {
        if (mood >= 25)  return "hyped";
        if (mood >= 10)  return "in high spirits";
        if (mood >= -5)  return "steady";
        if (mood >= -20) return "a bit salty";
        return "tilted";
    }

    std::string BotSocialMgr::PlaystyleFlagsToString(uint16 flags)
    {
        std::vector<char const*> parts;
        if (flags & PvE_DungeonRat) parts.push_back("dungeons");
        if (flags & PvP_BgJunkie)   parts.push_back("PvP/BGs");
        if (flags & AhCrafter)      parts.push_back("crafting/AH");
        if (flags & Explorer)       parts.push_back("exploration");
        if (flags & RpChatter)      parts.push_back("social banter");
        if (flags & Raider)         parts.push_back("raiding");

        if (parts.empty())
            return "general adventuring";

        std::ostringstream oss;
        for (size_t i = 0; i < parts.size(); ++i)
        {
            if (i > 0)
                oss << ", ";
            oss << parts[i];
        }
        return oss.str();
    }
}
