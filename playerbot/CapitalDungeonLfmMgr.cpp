#include "playerbot/playerbot.h"
#include "CapitalDungeonLfmMgr.h"

#include "BattleGround/BattleGround.h"
#include "BattleGround/BattleGroundMgr.h"
#include "Chat/Channel.h"
#include "Chat/ChannelMgr.h"
#include "Globals/ObjectMgr.h"
#include "Groups/Group.h"
#include "Server/DBCStores.h"
#include "World/World.h"
#include "playerbot/AutonomousGuildMgr.h"
#include "playerbot/BotSocialMgr.h"
#include "playerbot/BroadcastHelper.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/RandomPlayerbotMgr.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/strategy/values/LastMovementValue.h"
#include "playerbot/strategy/values/MaintenanceValues.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <sstream>
#include <tuple>
#include <unordered_set>

using namespace ai;

namespace
{
    bool HasGoodDurability(Player const* player)
    {
        if (!player)
            return false;

        if (sPlayerbotAIConfig.livingEconomyOverhaul && CanRepairValue::HasBrokenEquippedWeapon(player))
            return false;

        uint32 totalMax = 0;
        uint32 totalCur = 0;
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            Item const* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!item)
                continue;

            uint32 maxDur = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
            if (!maxDur)
                continue;

            totalMax += maxDur;
            totalCur += item->GetUInt32Value(ITEM_FIELD_DURABILITY);
        }

        if (!totalMax)
            return true;

        return (totalCur * 100u / totalMax) > 20u;
    }

    // Same-continent overworld LFM eligibility (capital cities AND leveling zones on Eastern Kingdoms / Kalimdor).
    bool IsEligibleOverworldLfmBotBase(Player* bot)
    {
        if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsDead())
            return false;

        if (bot->IsBeingTeleported() || bot->InBattleGround())
            return false;

        if (bot->IsTaxiFlying() || bot->IsInCombat())
            return false;

        if (bot->HasAura(SPELL_ID_PASSIVE_RESURRECTION_SICKNESS))
            return false;

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai || !sRandomPlayerbotMgr.IsRandomBot(bot) || ai->HasRealPlayerMaster())
            return false;

        if (!ai->AllowActivity(TRAVEL_ACTIVITY))
            return false;

        Map const* map = bot->GetMap();
        if (!map || map->IsDungeon() || map->IsBattleGround())
            return false;

        if (bot->GetMapId() != 0 && bot->GetMapId() != 1) // Eastern Kingdoms / Kalimdor only
            return false;

        if (!HasGoodDurability(bot))
            return false;

        if (!ai->IsAmmoReadyForGroup(400u))
            return false;

        return true;
    }

    // Capital-only variant (kept for capital-specific callers; overworld recruiting uses IsEligibleOverworldLfmBotBase).
    [[maybe_unused]] bool IsEligibleCapitalBotBase(Player* bot)
    {
        return IsEligibleOverworldLfmBotBase(bot) && bot->GetPlayerbotAI()->IsInCapitalCity();
    }

    // Recruiting radii (yards, same continent) for proximity-aware LFM recruiting.
    constexpr float LFM_NEAR_RADIUS = 3200.0f; // Stormwind <-> Elwynn <-> Westfall, Orgrimmar <-> Durotar <-> N. Barrens
    constexpr float LFM_WIDE_RADIUS = 5500.0f; // + Loch Modan / Ironforge / S. Barrens / Silverpine

    // Prevent shipping low-level squads into opposite-faction starter heartlands regardless of continent
    // (e.g. Alliance -> Barrens Wailing Caverns, EK Alliance -> <32 RFK, or Horde -> Westfall Deadmines / Dun Morogh Gnomeregan).
    bool IsCrossContinentLowLevelMismatch(Team team, uint32 leaderMap, ClassicDungeonSpec const& spec)
    {
        if (team == ALLIANCE)
        {
            if (spec.mapId == 43 /*Wailing Caverns*/)
                return true;
            if (leaderMap == 0 && spec.mapId == 47 /*Razorfen Kraul*/ && spec.minLevel < 32)
                return true;
        }
        else if (team == HORDE)
        {
            if (spec.mapId == 36 /*Deadmines*/ || spec.mapId == 90 /*Gnomeregan*/)
                return true;
        }

        if (spec.preferredMapId == UINT32_MAX || leaderMap == spec.preferredMapId)
            return false;

        return false;
    }

    std::string FormatClassRoleHint(Player* player)
    {
        if (PlayerbotAI::IsTank(player, false))
            return "a Tank";
        if (PlayerbotAI::IsHeal(player, false))
            return "a Healer";
        return "DPS";
    }

    // In Vanilla WoW 1.12.1, leveling dungeons (< 50, RFC through Maraudon) are routinely tanked
    // by any Warrior (Defensive Stance/Taunt/Sunder), Bear Form Druid (5487), or Righteous Fury Paladin (25780).
    // Level 50+ endgame dungeons still require a dedicated tank spec.
    bool CanActAsDungeonTank(Player* player, bool allowFlexTank)
    {
        if (!player)
            return false;
        if (PlayerbotAI::IsTank(player, false))
            return true;
        if (!allowFlexTank)
            return false;
        if (player->getClass() == CLASS_WARRIOR)
            return true;
        if (player->getClass() == CLASS_DRUID && player->HasSpell(5487) && !PlayerbotAI::IsHeal(player, false))
            return true;
        if (player->getClass() == CLASS_PALADIN && player->HasSpell(25780) && !PlayerbotAI::IsHeal(player, false))
            return true;
        return false;
    }

    void EnableDungeonTankStrategies(Player* tank)
    {
        if (!tank || tank->isRealPlayer())
            return;

        PlayerbotAI* ai = tank->GetPlayerbotAI();
        if (!ai || ai->HasRealPlayerMaster())
            return;
        if (ai->ContainsStrategy(STRATEGY_TYPE_TANK))
            return;

        switch (tank->getClass())
        {
        case CLASS_WARRIOR:
            ai->ChangeStrategy("-arms,-fury,-dps assist,-behind,+protection,+tank assist,+pull,+pull back,+close", BotState::BOT_STATE_COMBAT);
            ai->ChangeStrategy("-arms,-fury,+protection", BotState::BOT_STATE_REACTION);
            break;
        case CLASS_DRUID:
            ai->ChangeStrategy("-dps feral,-balance,-dps assist,-behind,-flee,-ranged,-offheal,+tank feral,+tank assist,+pull,+pull back,+close", BotState::BOT_STATE_COMBAT);
            ai->ChangeStrategy("-dps feral,-balance,+tank feral", BotState::BOT_STATE_REACTION);
            break;
        case CLASS_PALADIN:
            ai->ChangeStrategy("-retribution,-holy,-dps assist,-flee,-ranged,-offheal,+protection,+tank assist,+pull,+pull back,+close", BotState::BOT_STATE_COMBAT);
            ai->ChangeStrategy("-retribution,-holy,+protection", BotState::BOT_STATE_REACTION);
            break;
        default:
            break;
        }
    }

    // WorldThread-only helper (must be called OUTSIDE m_mutex).
    // Promotes a Tank to party leader for autonomous bot-only dungeon squads so the Tank
    // leads corridors and pulls packs instead of a cloth caster or healer face-pulling.
    // For leveling dungeons (< 50), falls back to a Warrior / Bear Druid / RF Paladin flex-tank
    // and activates tank combat strategies when no dedicated Prot Tank is present.
    Player* PromoteTankLeaderIfBotOnly(Group* group, Player* currentLeader, uint8 minRequiredLevel = 0)
    {
        if (!group || !currentLeader || !currentLeader->IsInWorld())
            return currentLeader;

        // Never alter leadership of any group containing a real player or real-player-owned bot.
        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m)
                continue;
            if (m->isRealPlayer())
                return currentLeader;
            if (PlayerbotAI* mAi = m->GetPlayerbotAI())
                if (mAi->HasRealPlayerMaster())
                    return currentLeader;
        }

        if (PlayerbotAI::IsTank(currentLeader, false))
            return currentLeader;

        bool const allowFlexTank = (minRequiredLevel < 50);

        auto tankScore = [minRequiredLevel](Player const* p) -> uint32
        {
            uint32 score = p->GetLevel();
            if (PlayerbotAI::IsTank(const_cast<Player*>(p), false))
                score += 5000;
            if (p->getClass() == CLASS_WARRIOR)
                score += 300;
            else if (p->getClass() == CLASS_DRUID)
                score += 200;
            else if (p->getClass() == CLASS_PALADIN)
                score += 100;
            if (p->GetLevel() >= minRequiredLevel)
                score += 1000;
            return score;
        };

        Player* bestTank = CanActAsDungeonTank(currentLeader, allowFlexTank) ? currentLeader : nullptr;
        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m || m == currentLeader || !m->IsInWorld() || !m->IsAlive() || m->IsDead())
                continue;
            if (m->IsBeingTeleported() || m->InBattleGround() || m->IsTaxiFlying())
                continue;
            if (m->GetMapId() != currentLeader->GetMapId())
                continue;
            if (minRequiredLevel > 1 && m->GetLevel() + 1 < minRequiredLevel)
                continue;

            PlayerbotAI* mAi = m->GetPlayerbotAI();
            if (!mAi || !mAi->AllowActivity(TRAVEL_ACTIVITY))
                continue;
            if (!CanActAsDungeonTank(m, allowFlexTank))
                continue;

            if (!bestTank || tankScore(m) > tankScore(bestTank))
                bestTank = m;
        }

        if (!bestTank)
            return currentLeader;

        if (bestTank == currentLeader)
        {
            EnableDungeonTankStrategies(currentLeader);
            return currentLeader;
        }

        group->ChangeLeader(bestTank->GetObjectGuid());

        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m || !m->IsInWorld())
                continue;

            PlayerbotAI* mAi = m->GetPlayerbotAI();
            if (!mAi)
                continue;

            mAi->SetMaster(bestTank);
            mAi->ResetStrategies();
            if (m == bestTank)
            {
                mAi->ChangeStrategy("-follow,-wander,-lfg,-bg", BotState::BOT_STATE_NON_COMBAT);
                EnableDungeonTankStrategies(bestTank);
                if (AiObjectContext* ctx = mAi->GetAiObjectContext())
                {
                    if (TravelTarget* tt = ctx->GetValue<TravelTarget*>("travel target")->Get())
                        sTravelMgr.SetNullTravelTarget(tt);
                }
            }
            else
            {
                if (sRandomPlayerbotMgr.IsFreeBot(m))
                {
                    std::string moveStrat = mAi->GetDefaultMovementStrategy();
                    mAi->ChangeStrategy("+" + moveStrat, BotState::BOT_STATE_NON_COMBAT);
                }
                mAi->ChangeStrategy("-lfg,-bg", BotState::BOT_STATE_NON_COMBAT);
            }
            mAi->Reset();
        }

        return bestTank;
    }

    bool CanActAsDungeonHealer(Player* player, bool allowFlexHealer)
    {
        if (!player)
            return false;
        if (PlayerbotAI::IsHeal(player, false))
            return true;
        if (!allowFlexHealer || PlayerbotAI::IsTank(player, false))
            return false;
        uint8 const cls = player->getClass();
        return cls == CLASS_PRIEST || cls == CLASS_PALADIN || cls == CLASS_SHAMAN || cls == CLASS_DRUID;
    }

    void EnableDungeonHealerStrategies(Player* healer)
    {
        if (!healer || healer->isRealPlayer())
            return;

        PlayerbotAI* ai = healer->GetPlayerbotAI();
        if (!ai || ai->HasRealPlayerMaster())
            return;
        if (ai->ContainsStrategy(STRATEGY_TYPE_HEAL))
            return;

        switch (healer->getClass())
        {
        case CLASS_PRIEST:
            ai->ChangeStrategy("-shadow,-discipline,-offheal,+holy,+flee,+ranged", BotState::BOT_STATE_COMBAT);
            ai->ChangeStrategy("-shadow,-discipline,+holy", BotState::BOT_STATE_REACTION);
            break;
        case CLASS_PALADIN:
            ai->ChangeStrategy("-retribution,-protection,-tank assist,-pull,-pull back,-close,-offheal,+holy,+dps assist,+flee,+ranged", BotState::BOT_STATE_COMBAT);
            ai->ChangeStrategy("-retribution,-protection,+holy", BotState::BOT_STATE_REACTION);
            break;
        case CLASS_SHAMAN:
            ai->ChangeStrategy("-elemental,-enhancement,-close,-offheal,+restoration,+flee,+ranged", BotState::BOT_STATE_COMBAT);
            ai->ChangeStrategy("-elemental,-enhancement,+restoration", BotState::BOT_STATE_REACTION);
            break;
        case CLASS_DRUID:
            ai->ChangeStrategy("-dps feral,-tank feral,-balance,-tank assist,-pull,-pull back,-close,-behind,-offheal,+restoration,+dps assist,+flee,+ranged", BotState::BOT_STATE_COMBAT);
            ai->ChangeStrategy("-dps feral,-balance,-tank feral,+restoration", BotState::BOT_STATE_REACTION);
            break;
        default:
            return;
        }

        if (sPlayerbotAIConfig.smartHealerDownranking)
            ai->ChangeStrategy("+heal interrupt", BotState::BOT_STATE_REACTION);
    }

    // WorldThread-only helper (must be called OUTSIDE m_mutex and AFTER PromoteTankLeaderIfBotOnly).
    // Ensures an autonomous bot-only leveling dungeon (< 50) squad has a healer on heal strategies
    // without picking the squad's Tank or touching real-player groups.
    Player* EnsureDungeonHealerIfBotOnly(Group* group, Player* tankLeader, uint8 minRequiredLevel = 0)
    {
        if (!group || minRequiredLevel >= 50)
            return nullptr;

        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m)
                continue;
            if (m->isRealPlayer())
                return nullptr;
            if (PlayerbotAI* mAi = m->GetPlayerbotAI())
                if (mAi->HasRealPlayerMaster())
                    return nullptr;
        }

        // First check if a non-tankLeader member is already a dedicated healer.
        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m || m == tankLeader || !m->IsInWorld())
                continue;
            if (PlayerbotAI::IsHeal(m, false))
                return m;
        }

        auto healScore = [minRequiredLevel](Player const* p) -> uint32
        {
            uint32 score = p->GetLevel();
            switch (p->getClass())
            {
            case CLASS_PRIEST:  score += 300; break;
            case CLASS_SHAMAN:  score += 200; break;
            case CLASS_PALADIN: score += 150; break;
            case CLASS_DRUID:   score += 100; break;
            default: break;
            }
            if (p->GetLevel() >= minRequiredLevel)
                score += 1000;
            return score;
        };

        Player* bestHealer = nullptr;
        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m || m == tankLeader || !m->IsInWorld() || !m->IsAlive() || m->IsDead())
                continue;
            if (m->IsBeingTeleported() || m->InBattleGround() || m->IsTaxiFlying())
                continue;
            if (tankLeader && m->GetMapId() != tankLeader->GetMapId())
                continue;
            if (PlayerbotAI::IsTank(m, false))
                continue;
            if (!CanActAsDungeonHealer(m, true))
                continue;

            if (!bestHealer || healScore(m) > healScore(bestHealer))
                bestHealer = m;
        }

        if (bestHealer)
            EnableDungeonHealerStrategies(bestHealer);

        return bestHealer;
    }

    // WorldThread-only helper (must be called OUTSIDE m_mutex).
    // Ensures every bot in an autonomous bot-only dungeon squad has clean movement strategies
    // (clearing stale +stay/+guard saved from earlier sessions) even when the leader was already
    // a tank and PromoteTankLeaderIfBotOnly returned early.
    void NormalizeDungeonSquadFollowers(Group* group, Player* leader)
    {
        if (!group || !leader || !leader->IsInWorld())
            return;

        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m)
                continue;
            if (m->isRealPlayer())
                return;
            if (PlayerbotAI* mAi = m->GetPlayerbotAI())
                if (mAi->HasRealPlayerMaster())
                    return;
        }

        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m || !m->IsInWorld())
                continue;

            PlayerbotAI* mAi = m->GetPlayerbotAI();
            if (!mAi)
                continue;

            if (m == leader)
            {
                mAi->ChangeStrategy("-stay,-guard,-follow,-wander,-lfg,-bg", BotState::BOT_STATE_NON_COMBAT);
            }
            else
            {
                mAi->SetMaster(leader);
                mAi->ChangeStrategy("-stay,-guard,-lfg,-bg", BotState::BOT_STATE_NON_COMBAT);
                if (!mAi->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) &&
                    !mAi->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT))
                {
                    std::string moveStrat = mAi->GetDefaultMovementStrategy();
                    if (moveStrat != "follow" && moveStrat != "wander")
                        moveStrat = "follow";
                    mAi->ChangeStrategy("+" + moveStrat, BotState::BOT_STATE_NON_COMBAT);
                }

                // Clear stale pre-dispatch RPG/travel/path state (preserving any active TransportRide).
                if (AiObjectContext* ctx = mAi->GetAiObjectContext())
                {
                    ctx->GetValue<GuidPosition>("rpg target")->Reset();
                    if (TravelTarget* tt = ctx->GetValue<TravelTarget*>("travel target")->Get())
                    {
                        tt->SetForced(false);
                        sTravelMgr.SetNullTravelTarget(tt);
                    }
                    LastMovement& lastMove = ctx->GetValue<LastMovement&>("last movement")->Get();
                    lastMove.lastPath.clear();
                    lastMove.clearMacroPath();
                    lastMove.pendingPath.clear();
                }
            }
        }
    }
}

const std::vector<ClassicDungeonSpec>& CapitalDungeonLfmMgr::GetDungeonCatalog()
{
    static const std::vector<ClassicDungeonSpec> catalog =
    {
        { 389, 0, 2437, 15, 20, HORDE,    1, "RFC",        "Ragefire Chasm",                 1637 }, // Orgrimmar
        {  36, 0, 1581, 19, 25, 0,        0, "DM",         "Deadmines",                        40 }, // Westfall
        {  43, 0,  718, 19, 26, 0,        1, "WC",         "Wailing Caverns",                  17 }, // The Barrens
        {  33, 0,  209, 23, 29, 0,        0, "SFK",        "Shadowfang Keep",                 130 }, // Silverpine Forest
        {  34, 0,  717, 24, 30, ALLIANCE, 0, "Stockade",   "The Stockade",                   1519 }, // Stormwind City
        {  48, 0,  719, 24, 30, 0,        1, "BFD",        "Blackfathom Deeps",               331 }, // Ashenvale
        {  90, 0,  133, 29, 36, 0,        0, "Gnomer",     "Gnomeregan",                        1 }, // Dun Morogh
        {  47, 0,  491, 30, 36, 0,        1, "RFK",        "Razorfen Kraul",                   17 }, // The Barrens
        { 189, 1,  796, 30, 36, 0,        0, "SM GY",      "Scarlet Monastery (Graveyard)",    85 }, // Tirisfal Glades
        { 189, 2,  796, 33, 39, 0,        0, "SM Lib",     "Scarlet Monastery (Library)",      85 }, // Tirisfal Glades
        { 189, 3,  796, 36, 42, 0,        0, "SM Arm",     "Scarlet Monastery (Armory)",       85 }, // Tirisfal Glades
        { 189, 4,  796, 38, 44, 0,        0, "SM Cath",    "Scarlet Monastery (Cathedral)",    85 }, // Tirisfal Glades
        { 129, 0,  722, 38, 45, 0,        1, "RFD",        "Razorfen Downs",                   17 }, // The Barrens
        {  70, 0, 1337, 41, 48, 0,        0, "Uldaman",    "Uldaman",                           3 }, // Badlands
        { 209, 0,  976, 45, 52, 0,        1, "ZF",         "Zul'Farrak",                      440 }, // Tanaris
        { 349, 1, 2100, 46, 52, 0,        1, "Mara Outer", "Maraudon (Outer)",                405 }, // Desolace
        { 349, 2, 2100, 48, 55, 0,        1, "Mara Inner", "Maraudon (Inner)",                405 }, // Desolace
        { 109, 0, 1417, 51, 58, 0,        0, "ST",         "Sunken Temple",                     8 }, // Swamp of Sorrows
        { 230, 0, 1584, 54, 60, 0,        0, "BRD",        "Blackrock Depths",                 46 }, // Burning Steppes
        { 229, 1, 1583, 55, 60, 0,        0, "LBRS",       "Lower Blackrock Spire",            46 }, // Burning Steppes (UBRS wing 2 is 10-man raid only)
        { 429, 1, 2557, 55, 60, 0,        1, "DM East",    "Dire Maul (East)",                357 }, // Feralas
        { 429, 2, 2557, 57, 60, 0,        1, "DM West",    "Dire Maul (West)",                357 }, // Feralas
        { 429, 3, 2557, 57, 60, 0,        1, "DM North",   "Dire Maul (North)",               357 }, // Feralas
        { 289, 0, 2057, 58, 60, 0,        0, "Scholo",     "Scholomance",                      28 }, // Western Plaguelands
        { 329, 1, 2017, 57, 60, 0,        0, "Strat Live", "Stratholme (Live)",               139 }, // Eastern Plaguelands
        { 329, 2, 2017, 57, 60, 0,        0, "Strat UD",   "Stratholme (Undead)",             139 }, // Eastern Plaguelands
    };
    return catalog;
}

bool CapitalDungeonLfmMgr::IsUbrsBoss(int32 entry)
{
    switch (entry)
    {
        case 9816:  // Pyroguard Emberseer
        case 10264: // Solakar Flamewreath
        case 10899: // Goraluk Anvilcrack
        case 10509: // Jed Runewatcher
        case 10339: // Gyth
        case 10429: // Warchief Rend Blackhand
        case 10430: // The Beast
        case 10363: // General Drakkisath
        case 16042: // Lord Valthalak
            return true;
        default:
            return false;
    }
}

bool CapitalDungeonLfmMgr::IsBossInDungeonWing(uint32 mapId, uint8 wingId, int32 entry)
{
    if (wingId == 0)
        return true;

    switch (mapId)
    {
        case 189: // Scarlet Monastery
            switch (wingId)
            {
                case 1: // Graveyard
                    return entry == 3983 || entry == 4543 || entry == 3980 || entry == 6488 || entry == 6489 || entry == 6490;
                case 2: // Library
                    return entry == 3974 || entry == 6487;
                case 3: // Armory
                    return entry == 3975;
                case 4: // Cathedral
                    return entry == 4542 || entry == 3976 || entry == 3977;
                default:
                    return true;
            }
        case 349: // Maraudon
            switch (wingId)
            {
                case 1: // Outer (Orange / Purple)
                    return entry == 13282 || entry == 12258 || entry == 12236 || entry == 12225 || entry == 12237;
                case 2: // Inner (Princess / Falls)
                    return entry == 12203 || entry == 13601 || entry == 13596 || entry == 12201;
                default:
                    return true;
            }
        case 229: // Blackrock Spire
            if (wingId == 1) // LBRS
                return !IsUbrsBoss(entry);
            if (wingId == 2) // UBRS
                return IsUbrsBoss(entry);
            return true;
        case 429: // Dire Maul
            switch (wingId)
            {
                case 1: // East
                    return entry == 14354 || entry == 13280 || entry == 11490 || entry == 11491 ||
                           entry == 14241 || entry == 11492 || entry == 14327 || entry == 14349 || entry == 16097;
                case 2: // West
                    return entry == 11489 || entry == 11488 || entry == 11487 || entry == 11467 ||
                           entry == 11496 || entry == 11486 || entry == 14506;
                case 3: // North
                    return entry == 14326 || entry == 14322 || entry == 14321 || entry == 14323 ||
                           entry == 14325 || entry == 14324 || entry == 11501;
                default:
                    return true;
            }
        case 329: // Stratholme
            switch (wingId)
            {
                case 1: // Live (Scarlet)
                    return entry == 10558 || entry == 10516 || entry == 11143 || entry == 10808 ||
                           entry == 11032 || entry == 10997 || entry == 10811 || entry == 10812 ||
                           entry == 10813 || entry == 10809 || entry == 10393 || entry == 16101 || entry == 16102;
                case 2: // Undead (Baron)
                    return entry == 10435 || entry == 10436 || entry == 10437 || entry == 10438 ||
                           entry == 10439 || entry == 10440 || entry == 10809 || entry == 10393;
                default:
                    return true;
            }
        default:
            return true;
    }
}

uint8 CapitalDungeonLfmMgr::InferPhysicalDungeonWing(uint32 mapId, float x, float y)
{
    if (mapId == 189) // Scarlet Monastery: 4 physically disconnected wings
    {
        if (x < 400.0f)
            return 2; // Library
        if (x > 1400.0f && y < 0.0f)
            return 3; // Armory
        if (x > 1500.0f && y > 900.0f)
            return 1; // Graveyard
        if (x >= 750.0f && x <= 1450.0f && y > 900.0f)
            return 4; // Cathedral
        return 0;
    }
    if (mapId == 429) // Dire Maul: East (y < -100) isolated; West (x < 220) vs North (x >= 220)
    {
        if (y < -100.0f)
            return 1; // East
        return (x < 220.0f) ? 2 : 3; // West vs North
    }
    return 0;
}

const ClassicDungeonSpec* CapitalDungeonLfmMgr::FindDungeonByMapId(uint32 mapId)
{
    for (auto const& spec : GetDungeonCatalog())
    {
        if (spec.mapId == mapId)
            return &spec;
    }
    return nullptr;
}

bool CapitalDungeonLfmMgr::IsPlayerInCapitalCity(Player const* player)
{
    if (!player || !player->IsInWorld())
        return false;

    AreaTableEntry const* area = GetAreaEntryByAreaID(player->GetAreaId());
    if (!area)
        return false;

    if (area->flags & AREA_FLAG_CAPITAL)
        return true;

    if (area->zone)
    {
        AreaTableEntry const* zoneArea = GetAreaEntryByAreaID(area->zone);
        if (zoneArea && (zoneArea->flags & AREA_FLAG_CAPITAL))
            return true;
    }

    return false;
}

CapitalDungeonLfmMgr::GroupRoleCounts CapitalDungeonLfmMgr::InspectRoleCounts(Player* leaderOrMember, Group* group, bool allowFlexTank)
{
    GroupRoleCounts counts;
    counts.members = 0;

    if (!group)
    {
        if (!leaderOrMember)
            return counts;

        counts.members = 1;
        counts.hasHuman = leaderOrMember->isRealPlayer();
        if (PlayerbotAI::IsTank(leaderOrMember, false))
            counts.hasTank = true;
        else if (PlayerbotAI::IsHeal(leaderOrMember, false))
            counts.hasHealer = true;
        else if (allowFlexTank && CanActAsDungeonTank(leaderOrMember, true))
            counts.hasTank = true;
        else if (allowFlexTank && CanActAsDungeonHealer(leaderOrMember, true))
            counts.hasHealer = true;
        else
            counts.dpsCount = 1;
        return counts;
    }

    Group::MemberSlotList const& slots = group->GetMemberSlots();
    counts.members = static_cast<uint32>(slots.size());
    uint32 flexTankOnly = 0;
    uint32 flexHealOnly = 0;
    uint32 flexBoth = 0;
    for (auto const& slot : slots)
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member)
            continue;

        if (member->isRealPlayer())
            counts.hasHuman = true;

        if (PlayerbotAI::IsTank(member, false) && !counts.hasTank)
            counts.hasTank = true;
        else if (PlayerbotAI::IsHeal(member, false) && !counts.hasHealer)
            counts.hasHealer = true;
        else
        {
            if (allowFlexTank)
            {
                bool const canFT = CanActAsDungeonTank(member, true);
                bool const canFH = CanActAsDungeonHealer(member, true);
                if (canFT && canFH)
                    ++flexBoth;
                else if (canFT)
                    ++flexTankOnly;
                else if (canFH)
                    ++flexHealOnly;
            }
            ++counts.dpsCount;
        }
    }

    if (!counts.hasTank)
    {
        if (flexTankOnly > 0)
        {
            --flexTankOnly;
            counts.hasTank = true;
            if (counts.dpsCount > 0)
                --counts.dpsCount;
        }
        else if (flexBoth > 0)
        {
            --flexBoth;
            counts.hasTank = true;
            if (counts.dpsCount > 0)
                --counts.dpsCount;
        }
    }

    if (!counts.hasHealer)
    {
        if (flexHealOnly > 0)
        {
            --flexHealOnly;
            counts.hasHealer = true;
            if (counts.dpsCount > 0)
                --counts.dpsCount;
        }
        else if (flexBoth > 0)
        {
            --flexBoth;
            counts.hasHealer = true;
            if (counts.dpsCount > 0)
                --counts.dpsCount;
        }
    }

    return counts;
}

std::string CapitalDungeonLfmMgr::FormatNeededRoles(GroupRoleCounts const& counts)
{
    uint32 slotsLeft = (counts.members < 5) ? (5 - counts.members) : 0;
    if (slotsLeft == 0)
        return "full";

    std::vector<std::string> parts;
    uint32 reserved = 0;
    if (!counts.hasTank && reserved < slotsLeft)
    {
        parts.push_back("Tank");
        ++reserved;
    }
    if (!counts.hasHealer && reserved < slotsLeft)
    {
        parts.push_back("Healer");
        ++reserved;
    }
    uint32 dpsNeeded = slotsLeft - reserved;
    if (dpsNeeded > 0)
    {
        if (dpsNeeded == 1 && !parts.empty())
            parts.push_back("1 DPS");
        else if (dpsNeeded == 1)
            parts.push_back("DPS");
        else
            parts.push_back(std::to_string(dpsNeeded) + " DPS");
    }

    std::ostringstream oss;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0)
            oss << ", ";
        oss << parts[i];
    }
    return oss.str();
}

bool CapitalDungeonLfmMgr::PlayerFitsNeededRole(Player* player, GroupRoleCounts const& counts, bool allowFlexTank)
{
    if (!player || counts.members >= 5)
        return false;

    uint32 slotsLeft = 5 - counts.members;
    uint32 criticalMissing = (counts.hasTank ? 0u : 1u) + (counts.hasHealer ? 0u : 1u);

    bool isTank = CanActAsDungeonTank(player, allowFlexTank);
    bool isHeal = CanActAsDungeonHealer(player, allowFlexTank);

    if (isTank && !counts.hasTank)
        return true;
    if (isHeal && !counts.hasHealer)
        return true;

    // Allow DPS (or hybrid off-role) whenever we aren't down to strictly reserved Tank/Healer slots.
    if (slotsLeft > criticalMissing)
        return true;

    return false;
}

void CapitalDungeonLfmMgr::EnsureCapitalChannels(Player* bot)
{
    if (!bot || !bot->IsInWorld())
        return;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return;

    ChannelMgr* cMgr = channelMgr(bot->GetTeam());
    if (!cMgr)
        return;

    uint8 locale = BroadcastHelper::GetLocale();
    AreaTableEntry const* currentZone = ai->GetCurrentZone();
    std::string zoneName = currentZone ? ai->GetLocalizedAreaName(currentZone) : "";
    AreaTableEntry const* cityArea = GetAreaEntryByAreaID(ImportantAreaId::CITY);
    std::string cityName = cityArea ? ai->GetLocalizedAreaName(cityArea) : "City";

    for (uint32 i = 0; i < sChatChannelsStore.GetNumRows(); ++i)
    {
        ChatChannelsEntry const* entry = sChatChannelsStore.LookupEntry(i);
        if (!entry)
            continue;

        Channel* ch = nullptr;
        char buf[128];
        switch (entry->ChannelID)
        {
            case ChatChannelId::GENERAL:
                if (zoneName.empty())
                    continue;
                std::snprintf(buf, sizeof(buf), entry->pattern[locale], zoneName.c_str());
                ch = cMgr->GetJoinChannel(buf);
                break;

            case ChatChannelId::TRADE:
                // Trade is a capital-only channel; overworld recruiters use LFG + zone General instead.
                if (!IsPlayerInCapitalCity(bot))
                    continue;
                std::snprintf(buf, sizeof(buf), entry->pattern[locale], cityName.c_str());
                ch = cMgr->GetJoinChannel(buf);
                break;

            case ChatChannelId::LOOKING_FOR_GROUP:
                ch = cMgr->GetJoinChannel(entry->pattern[locale]);
                break;

            default:
                continue;
        }

        if (ch)
            ch->Join(bot, "");
    }
}

bool CapitalDungeonLfmMgr::SendGroupInvite(Player* inviter, Player* invitee)
{
    if (!inviter || !invitee || inviter == invitee)
        return false;

    if (!inviter->IsInWorld() || !invitee->IsInWorld() || !inviter->GetSession())
        return false;

    if (invitee->GetGroup() || invitee->GetGroupInvite())
        return false;

    if (Group* group = inviter->GetGroup())
    {
        if (group->IsFull() || group->IsRaidGroup() || !group->IsLeader(inviter->GetObjectGuid()))
            return false;
    }

    WorldPacket p;
    uint32 rolesMask = 0;
    p << std::string(invitee->GetName());
    p << rolesMask;
    inviter->GetSession()->HandleGroupInviteOpcode(p);
    return true;
}

bool CapitalDungeonLfmMgr::BotHasIncompleteDungeonQuest(Player* bot, uint32 mapId)
{
    ClassicDungeonSpec const* spec = FindDungeonByMapId(mapId);
    if (!bot || !spec || !spec->meetingStoneAreaId)
        return false;

    uint32 altZoneOrSort = 0;
    if (mapId == 47)      // Razorfen Kraul quests use ZoneOrSort 1717 (AreaTable sub-zone)
        altZoneOrSort = 1717;
    else if (mapId == 70) // Uldaman quests use ZoneOrSort 1517
        altZoneOrSort = 1517;
    else if (mapId == 209) // Zul'Farrak quests use ZoneOrSort 978
        altZoneOrSort = 978;

    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
            continue;

        if (bot->GetQuestStatus(questId) != QUEST_STATUS_INCOMPLETE)
            continue;

        Quest const* qInfo = sObjectMgr.GetQuestTemplate(questId);
        if (!qInfo)
            continue;

        int32 zoneOrSort = qInfo->GetZoneOrSort();
        if (zoneOrSort > 0)
        {
            uint32 const uZone = static_cast<uint32>(zoneOrSort);
            if (uZone == spec->meetingStoneAreaId || (altZoneOrSort != 0 && uZone == altZoneOrSort))
                return true;
        }
    }

    return false;
}

void CapitalDungeonLfmMgr::LeaveBattlegroundQueueIfQueued(Player* member)
{
    if (!member || !member->IsInWorld() || member->InBattleGround() || !member->InBattleGroundQueue())
        return;

    if (!member->GetSession() || member->isRealPlayer())
        return;

    for (uint32 i = 0; i < PLAYER_MAX_BATTLEGROUND_QUEUES; ++i)
    {
        BattleGroundQueueTypeId queueTypeId = member->GetBattleGroundQueueTypeId(i);
        if (queueTypeId == BATTLEGROUND_QUEUE_NONE)
            continue;

        BattleGroundTypeId bgTypeId = sServerFacade.BgTemplateId(queueTypeId);
        WorldPacket packet(CMSG_BATTLEFIELD_PORT, 20);
        uint32 bgMapId = GetBattleGrounMapIdByTypeId(bgTypeId);
        packet << bgMapId << uint8(0);
        member->GetSession()->HandleBattlefieldPortOpcode(packet);
    }

    if (PlayerbotAI* memberAi = member->GetPlayerbotAI())
    {
        if (AiObjectContext* ctx = memberAi->GetAiObjectContext())
        {
            ctx->GetValue<uint32>("bg type")->Set(0);
            ctx->GetValue<uint32>("bg role")->Set(0);
            ctx->GetValue<uint32>("arena type")->Set(0);
        }
    }
}

void CapitalDungeonLfmMgr::RemoveOrderLocked(uint32 botGuidLow)
{
    m_dungeonOrders.erase(botGuidLow);
}

void CapitalDungeonLfmMgr::ClearGroupOrdersLocked(Group* group, ObjectGuid fallbackBotGuid)
{
    uint32 groupId = group ? group->GetId() : 0;

    if (!fallbackBotGuid.IsEmpty())
    {
        auto it = m_dungeonOrders.find(fallbackBotGuid.GetCounter());
        if (it != m_dungeonOrders.end())
        {
            if (groupId == 0)
                groupId = it->second.groupId;
            m_dungeonOrders.erase(it);
        }
    }

    if (group)
    {
        for (auto const& slot : group->GetMemberSlots())
            m_dungeonOrders.erase(slot.guid.GetCounter());
    }

    if (groupId != 0)
        m_groupRallyStates.erase(groupId);
}

WorldPosition CapitalDungeonLfmMgr::SelectExteriorRallyPoint(uint32 targetMapId, Team team, uint32 groupId, uint8* outSpotIdx)
{
    struct RallySpotCoord
    {
        uint32 mapId;
        float x;
        float y;
        float z;
    };

    struct RallySpotEntry
    {
        uint32 targetMapId;
        std::vector<RallySpotCoord> allianceSpots;
        std::vector<RallySpotCoord> hordeSpots;
    };

    static std::vector<RallySpotEntry> const kCatalog = {
        // Low & Mid-Level Classic 5-Man Dungeons (verified dry-land TravelNode ground points, >= 45y from elites, >= 35y from hostiles).
        // Safe capital dungeons (RFC 389 in Orgrimmar, Stockade 34 in Stormwind) have no exterior elites and bypass Phase-1 staging.
        { 36,  // The Deadmines (Moonbrook exterior approaches)
            { { 0, -10961.2f, 1512.4f, 44.0f }, { 0, -11120.0f, 1362.7f, 58.6f }, { 0, -11147.9f, 1812.2f, 39.3f } },
            { { 0, -11147.9f, 1812.2f, 39.3f }, { 0, -11092.6f, 1298.0f, 57.4f } } },
        { 43,  // Wailing Caverns (Alliance east Ratchet/Shrine vs Horde west Crossroads)
            { { 1, -747.9f, -2477.3f, 92.3f }, { 1, -822.0f, -2178.9f, 118.1f } },
            { { 1, -1182.9f, -2501.4f, 95.5f }, { 1, -1245.4f, -2495.0f, 92.7f }, { 1, -1047.1f, -2569.4f, 99.3f } } },
        { 33,  // Shadowfang Keep (Alliance south Hillsbrad/Pyrewood vs Horde north Sepulcher)
            { { 0, -371.8f, 1200.2f, 66.2f }, { 0, -416.8f, 1161.0f, 73.6f }, { 0, -611.5f, 1320.6f, 55.8f } },
            { { 0, 196.6f, 1363.0f, 94.7f }, { 0, 241.3f, 1296.9f, 76.1f }, { 0, -216.6f, 1473.8f, 67.3f } } },
        { 48,  // Blackfathom Deeps (Alliance north Darkshore beach vs Horde south Zoram'gar/Falathim)
            { { 1, 4092.4f, 899.8f, 7.4f }, { 1, 4140.1f, 865.3f, 5.1f } },
            { { 1, 3930.9f, 758.3f, 8.8f }, { 1, 3961.7f, 810.5f, 9.6f }, { 1, 3652.6f, 710.7f, 8.6f } } },
        { 90,  // Gnomeregan (Alliance west Brewnall road vs Horde east Iceflow Lake)
            { { 0, -5348.4f, 338.9f, 396.6f }, { 0, -5399.8f, 316.8f, 397.2f }, { 0, -5458.4f, 293.7f, 397.9f } },
            { { 0, -5133.3f, 392.5f, 397.1f }, { 0, -5141.5f, 106.4f, 386.7f } } },
        { 47,  // Razorfen Kraul (Alliance NE Bael Modan vs Horde south Great Lift)
            { { 1, -4371.2f, -1888.5f, 89.0f }, { 1, -4343.6f, -1870.4f, 92.8f }, { 1, -4282.9f, -1883.3f, 92.6f } },
            { { 1, -4666.2f, -1851.3f, 85.7f }, { 1, -4536.2f, -1857.3f, 86.7f } } },
        { 189, // Scarlet Monastery - all 4 wings (Alliance east Scarlet Watch ridge vs Horde west Faol's Rest)
            { { 0, 2906.2f, -682.4f, 140.1f }, { 0, 2795.7f, -573.9f, 158.3f } },
            { { 0, 2645.3f, -568.8f, 100.3f }, { 0, 2626.2f, -597.0f, 104.2f }, { 0, 2642.2f, -683.6f, 106.2f } } },
        { 129, // Razorfen Downs (Alliance NE Bael Modan vs Horde SW Darkcloud ridge)
            { { 1, -4379.0f, -1886.6f, 88.3f }, { 1, -4311.8f, -1874.4f, 92.6f }, { 1, -4275.4f, -1916.5f, 99.9f } },
            { { 1, -4744.1f, -2362.5f, 92.2f }, { 1, -4736.0f, -2393.6f, 105.0f }, { 1, -4850.6f, -2132.1f, 77.9f } } },
        { 70,  // Uldaman (Alliance NE Loch Modan pass vs Horde SW Badlands Dustbowl)
            { { 0, -5891.1f, -3272.4f, 291.9f }, { 0, -5945.8f, -3299.4f, 278.8f }, { 0, -5786.2f, -3210.0f, 311.9f } },
            { { 0, -6403.3f, -3283.6f, 242.4f }, { 0, -6535.9f, -3017.8f, 266.4f }, { 0, -6226.2f, -3475.1f, 257.5f } } },
        { 209, // Zul'Farrak (Alliance SW Sandsorrow Watch vs Horde SE Gadgetzan road)
            { { 1, -7051.2f, -2917.8f, 10.1f }, { 1, -7092.8f, -2954.1f, 12.9f } },
            { { 1, -6976.1f, -3087.1f, 12.0f }, { 1, -7147.6f, -3199.1f, 12.2f }, { 1, -7079.1f, -3279.2f, 11.3f } } },
        { 349, // Maraudon - all wings (Alliance east Ethel Rethor vs Horde west Shadowprey)
            { { 1, -1326.5f, 2416.4f, 108.2f }, { 1, -1208.4f, 2410.0f, 93.5f } },
            { { 1, -1735.6f, 2725.2f, 98.6f }, { 1, -1691.4f, 2675.6f, 145.8f }, { 1, -1633.3f, 2544.9f, 160.7f } } },
        { 109, // Sunken Temple (Alliance SE Misty Reed road vs Horde west Stonard/Stagalbog)
            { { 0, -10695.2f, -4221.8f, 23.3f }, { 0, -10790.6f, -4180.5f, 23.9f } },
            { { 0, -10745.9f, -3712.4f, 25.6f }, { 0, -10777.8f, -3808.4f, 23.7f }, { 0, -10575.1f, -3442.7f, 28.5f } } },

        // Endgame Classic 5-Mans & Raids (BRM shared across BRD 230 / BRS 229 / MC 409 / BWL 469)
        { 230, // Blackrock Depths (Alliance north Searing Gorge vs Horde south Burning Steppes)
            { { 0, -7317.3f, -1093.9f, 278.0f }, { 0, -7332.8f, -992.5f, 279.3f } },
            { { 0, -7661.6f, -1024.3f, 229.4f }, { 0, -7689.6f, -1073.0f, 219.3f }, { 0, -7696.2f, -1129.8f, 216.0f } } },
        { 229, // Blackrock Spire - LBRS / UBRS
            { { 0, -7317.3f, -1093.9f, 278.0f }, { 0, -7332.8f, -992.5f, 279.3f } },
            { { 0, -7661.6f, -1024.3f, 229.4f }, { 0, -7689.6f, -1073.0f, 219.3f }, { 0, -7696.2f, -1129.8f, 216.0f } } },
        { 409, // Molten Core
            { { 0, -7317.3f, -1093.9f, 278.0f }, { 0, -7332.8f, -992.5f, 279.3f } },
            { { 0, -7661.6f, -1024.3f, 229.4f }, { 0, -7689.6f, -1073.0f, 219.3f }, { 0, -7696.2f, -1129.8f, 216.0f } } },
        { 469, // Blackwing Lair
            { { 0, -7317.3f, -1093.9f, 278.0f }, { 0, -7332.8f, -992.5f, 279.3f } },
            { { 0, -7661.6f, -1024.3f, 229.4f }, { 0, -7689.6f, -1073.0f, 219.3f }, { 0, -7696.2f, -1129.8f, 216.0f } } },
        { 429, // Dire Maul - E/W/N (Alliance west Feathermoon road vs Horde east Camp Mojache road)
            { { 1, -4313.3f, 1321.2f, 160.1f }, { 1, -4262.7f, 1344.3f, 161.8f }, { 1, -4212.0f, 1312.2f, 161.8f } },
            { { 1, -4038.7f, 888.9f, 160.5f }, { 1, -3984.1f, 873.8f, 161.7f } } },
        { 289, // Scholomance (Alliance north Caer Darrow shore vs Horde south island road)
            { { 0, 1147.4f, -2401.3f, 61.5f }, { 0, 1211.3f, -2403.0f, 61.6f } },
            { { 0, 1149.8f, -2597.6f, 65.7f }, { 0, 1211.3f, -2597.4f, 84.1f }, { 0, 1026.4f, -2521.3f, 60.5f } } },
        { 329, // Stratholme - Live/UD (Alliance NW Terrordale road vs Horde SE Eastwall Gate road)
            { { 0, 3349.5f, -3232.0f, 145.9f }, { 0, 3366.0f, -3297.5f, 149.2f }, { 0, 3392.6f, -3361.8f, 138.8f } },
            { { 0, 3370.8f, -3528.2f, 156.3f }, { 0, 3382.9f, -3465.9f, 153.0f } } },
        { 249, // Onyxia's Lair (Alliance east Tidefury/Theramore vs Horde west Dragonmurk/Brackenwall)
            { { 1, -4420.5f, -3751.7f, 43.6f }, { 1, -4321.1f, -3805.8f, 28.2f } },
            { { 1, -4655.5f, -3591.6f, 30.9f }, { 1, -4313.2f, -3645.2f, 46.4f } } },
        { 309, // Zul'Gurub (Alliance NW Kurzen/Stockpile vs Horde SW Mosh'Ogg/Grom'gol)
            { { 0, -11786.5f, -877.0f, 32.7f }, { 0, -11776.5f, -817.2f, 30.1f }, { 0, -11730.9f, -777.0f, 35.7f } },
            { { 0, -12096.4f, -1046.5f, 64.4f }, { 0, -11921.8f, -784.6f, 32.9f } } },
        { 509, // Ruins of Ahn'Qiraj - AQ20 (Alliance west terrace vs Horde south gate road)
            { { 1, -8298.3f, 1701.8f, 25.8f }, { 1, -8322.2f, 1760.7f, 38.2f }, { 1, -8353.3f, 1806.4f, 64.6f } },
            { { 1, -8357.2f, 1494.5f, 8.9f }, { 1, -8412.3f, 1501.4f, 30.3f } } },
        { 531, // Temple of Ahn'Qiraj - AQ40
            { { 1, -8298.3f, 1701.8f, 25.8f }, { 1, -8322.2f, 1760.7f, 38.2f }, { 1, -8353.3f, 1806.4f, 64.6f } },
            { { 1, -8357.2f, 1494.5f, 8.9f }, { 1, -8412.3f, 1501.4f, 30.3f } } },
        { 533, // Naxxramas (Alliance west Terrordale/Blackwood vs Horde east/NE Eastwall road)
            { { 0, 3039.0f, -3683.3f, 131.6f }, { 0, 3066.3f, -3738.6f, 122.9f } },
            { { 0, 3163.3f, -4020.0f, 109.1f }, { 0, 3217.1f, -4040.4f, 109.3f }, { 0, 3359.3f, -3541.7f, 152.9f } } }
    };

    for (auto const& entry : kCatalog)
    {
        if (entry.targetMapId != targetMapId)
            continue;

        std::vector<RallySpotCoord> const* pool = nullptr;
        if (team == ALLIANCE)
            pool = !entry.allianceSpots.empty() ? &entry.allianceSpots : &entry.hordeSpots;
        else
            pool = !entry.hordeSpots.empty() ? &entry.hordeSpots : &entry.allianceSpots;

        if (!pool || pool->empty())
            return WorldPosition();

        uint32 const hash = (groupId * 2654435761u) ^ (targetMapId * 40503u);
        uint8 const idx = static_cast<uint8>(hash % pool->size());
        if (outSpotIdx)
            *outSpotIdx = idx;

        RallySpotCoord const& spot = (*pool)[idx];
        return WorldPosition(spot.mapId, spot.x, spot.y, spot.z, 0.0f);
    }

    return WorldPosition();
}

bool CapitalDungeonLfmMgr::GetActiveExteriorRallyState(Player const* bot, ExteriorRallyState& outState, bool& outIsRaid)
{
    if (!bot)
        return false;

    uint32 const guidLow = bot->GetGUIDLow();
    if (sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().GetActiveDungeonRallyState(guidLow, outState))
    {
        outIsRaid = false;
        return true;
    }

    if (sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().GetActiveRaidRallyState(guidLow, outState))
    {
        outIsRaid = true;
        return true;
    }

    if (Group const* grp = bot->GetGroup())
    {
        uint32 const leaderLow = grp->GetLeaderGuid().GetCounter();
        if (leaderLow != 0 && leaderLow != guidLow)
        {
            if (sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().GetActiveDungeonRallyState(leaderLow, outState))
            {
                outIsRaid = false;
                return true;
            }
            if (sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().GetActiveRaidRallyState(leaderLow, outState))
            {
                outIsRaid = true;
                return true;
            }
        }
    }

    return false;
}

bool CapitalDungeonLfmMgr::GetActiveDungeonRallyState(uint32 botGuidLow, ExteriorRallyState& outState) const
{
    std::lock_guard<std::mutex> guard(m_mutex);
    auto ordIt = m_dungeonOrders.find(botGuidLow);
    if (ordIt == m_dungeonOrders.end() || ordIt->second.expiresAt <= time(nullptr) || ordIt->second.groupId == 0)
        return false;

    auto rIt = m_groupRallyStates.find(ordIt->second.groupId);
    if (rIt == m_groupRallyStates.end() || !rIt->second.rallyPos)
        return false;

    outState = rIt->second;
    return true;
}

void CapitalDungeonLfmMgr::MarkDungeonRallyStarted(uint32 groupId, time_t now)
{
    if (groupId == 0)
        return;

    ExteriorRallyState logged;
    bool didStart = false;
    {
        std::lock_guard<std::mutex> guard(m_mutex);
        auto it = m_groupRallyStates.find(groupId);
        if (it != m_groupRallyStates.end() && !it->second.rallyComplete && it->second.rallyStartedAt == 0)
        {
            it->second.rallyStartedAt = now;
            logged = it->second;
            didStart = true;
        }
    }

    if (didStart)
    {
        sLog.outDetail("CapitalDungeonLfm: Exterior rally started for grp %u (map %u, spot #%u at %.1f, %.1f, %.1f)",
            groupId, logged.targetMapId, uint32(logged.spotIdx),
            logged.rallyPos.getX(), logged.rallyPos.getY(), logged.rallyPos.getZ());
    }
}

void CapitalDungeonLfmMgr::MarkDungeonRallyComplete(uint32 groupId, char const* reason)
{
    if (groupId == 0)
        return;

    ExteriorRallyState logged;
    time_t elapsed = 0;
    bool didComplete = false;
    {
        std::lock_guard<std::mutex> guard(m_mutex);
        auto it = m_groupRallyStates.find(groupId);
        if (it != m_groupRallyStates.end() && !it->second.rallyComplete)
        {
            it->second.rallyComplete = true;
            logged = it->second;
            if (logged.rallyStartedAt > 0)
                elapsed = std::max<time_t>(0, time(nullptr) - logged.rallyStartedAt);
            didComplete = true;
        }
    }

    if (didComplete)
    {
        sLog.outDetail("CapitalDungeonLfm: Exterior rally complete for grp %u (map %u, spot #%u, %s, waited %us) - pushing to portal",
            groupId, logged.targetMapId, uint32(logged.spotIdx),
            reason ? reason : "ready", uint32(elapsed));
    }
}

void CapitalDungeonLfmMgr::MarkDungeonRallyAborted(uint32 groupId, char const* reason)
{
    if (groupId == 0)
        return;

    ExteriorRallyState logged;
    time_t elapsed = 0;
    bool didAbort = false;
    {
        // Pure map mutations under m_mutex only (no Group*/Player* deref) so SenseThreads can invoke safely.
        std::lock_guard<std::mutex> guard(m_mutex);
        time_t const now = time(nullptr);
        time_t const cdUntil = now + 300;

        auto rIt = m_groupRallyStates.find(groupId);
        if (rIt != m_groupRallyStates.end())
        {
            logged = rIt->second;
            if (logged.rallyStartedAt > 0)
                elapsed = std::max<time_t>(0, now - logged.rallyStartedAt);
            m_groupRallyStates.erase(rIt);
            didAbort = true;
        }

        for (auto oIt = m_dungeonOrders.begin(); oIt != m_dungeonOrders.end();)
        {
            if (oIt->second.groupId == groupId)
            {
                m_pendingLeaseReleaseGuids.push_back(ObjectGuid(HIGHGUID_PLAYER, oIt->first));
                oIt = m_dungeonOrders.erase(oIt);
                didAbort = true;
            }
            else
                ++oIt;
        }

        for (auto cIt = m_campaigns.begin(); cIt != m_campaigns.end();)
        {
            if (cIt->second.groupId == groupId)
            {
                m_leaderDispatchCooldownUntil[cIt->second.leaderGuid.GetCounter()] = cdUntil;
                m_pendingLeaseReleaseGuids.push_back(cIt->second.leaderGuid);
                if (cIt->second.humanLeaderGuid.IsEmpty())
                    m_pendingAbortDisbandLeaders.push_back(cIt->second.leaderGuid);
                cIt = m_campaigns.erase(cIt);
                didAbort = true;
            }
            else
                ++cIt;
        }

        if (didAbort)
        {
            m_groupDispatchCooldownUntil[groupId] = cdUntil;
            m_pendingLeaseReleaseGroupIds.push_back(groupId);
        }
    }

    if (didAbort)
    {
        sLog.outDetail("CapitalDungeonLfm: Exterior rally aborted for grp %u (map %u, spot #%u, %s, waited %us) - released slot (300s cd)",
            groupId, logged.targetMapId, uint32(logged.spotIdx),
            reason ? reason : "aborted", uint32(elapsed));
    }
}

bool CapitalDungeonLfmMgr::GetActiveDungeonOrder(uint32 botGuidLow, uint32& outMapId, std::string& outDungeonName, uint8* outWingId) const
{
    std::lock_guard<std::mutex> guard(m_mutex);
    auto it = m_dungeonOrders.find(botGuidLow);
    if (it == m_dungeonOrders.end())
        return false;

    if (it->second.expiresAt <= time(nullptr))
        return false;

    outMapId = it->second.mapId;
    outDungeonName = it->second.dungeonName;
    if (outWingId)
        *outWingId = it->second.wingId;
    return true;
}

bool CapitalDungeonLfmMgr::HasActiveDungeonCommitment(Player const* bot) const
{
    if (!bot)
        return false;

    uint32 const guidLow = bot->GetGUIDLow();
    Group const* grp = bot->GetGroup();
    uint32 const groupId = grp ? grp->GetId() : 0;
    time_t const now = time(nullptr);

    std::lock_guard<std::mutex> guard(m_mutex);

    auto ordIt = m_dungeonOrders.find(guidLow);
    if (ordIt != m_dungeonOrders.end() && ordIt->second.expiresAt > now)
        return true;

    if (groupId != 0)
    {
        for (auto const& [memberGuid, order] : m_dungeonOrders)
        {
            if (order.groupId == groupId && order.expiresAt > now)
                return true;
        }
    }

    for (auto const& [id, camp] : m_campaigns)
    {
        if (camp.expiresAt <= now)
            continue;

        if (camp.leaderGuid.GetCounter() == guidLow)
            return true;

        if (groupId != 0 && camp.groupId == groupId)
            return true;
    }

    return false;
}

uint32 CapitalDungeonLfmMgr::GetActiveCampaignCount(Team team) const
{
    std::lock_guard<std::mutex> guard(m_mutex);
    uint32 count = 0;
    for (auto const& [id, camp] : m_campaigns)
    {
        if (camp.team == team && camp.state == CapitalLfmState::Recruiting)
            ++count;
    }
    return count;
}

void CapitalDungeonLfmMgr::EnsureLeaseHookRegistered()
{
    static std::once_flag s_once;
    std::call_once(s_once, []()
    {
        RegisterGoalLeasePreemptCallback(&CapitalDungeonLfmMgr::OnGoalLeasePreempted);
    });
}

uint32 CapitalDungeonLfmMgr::ComputeLeaseDurationSec(time_t now, time_t expiresAt, uint32 fallbackSec)
{
    if (expiresAt > now)
        return static_cast<uint32>(expiresAt - now) + 60u;
    return std::max<uint32>(fallbackSec, 60u);
}

void CapitalDungeonLfmMgr::AcquireDungeonLease(Player* bot, uint32 durationSec, uint32 mapId)
{
    if (!bot || bot->isRealPlayer())
        return;

    PlayerbotAI* botAi = bot->GetPlayerbotAI();
    if (!botAi || botAi->HasRealPlayerMaster())
        return;

    botAi->TryAcquireGoalLease(GoalKind::DungeonLfm, GoalTier::DungeonOrRaid, durationSec, mapId);
}

void CapitalDungeonLfmMgr::ReleaseDungeonLeases(std::vector<ObjectGuid> const& guids)
{
    if (guids.empty())
        return;

    std::unordered_set<uint32> seen;
    seen.reserve(guids.size());
    for (ObjectGuid const& guid : guids)
    {
        if (guid.IsEmpty() || !seen.insert(guid.GetCounter()).second)
            continue;

        Player* member = sObjectMgr.GetPlayer(guid);
        if (!member || member->isRealPlayer())
            continue;

        if (PlayerbotAI* memberAi = member->GetPlayerbotAI())
            memberAi->ReleaseGoalLeaseByKind(GoalKind::DungeonLfm);
    }
}

void CapitalDungeonLfmMgr::OnGoalLeasePreempted(Player* bot, GoalLease const& displaced, GoalKind preemptor)
{
    if (!bot || displaced.kind != GoalKind::DungeonLfm)
        return;

    sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HandleGoalLeasePreempted(bot, displaced, preemptor);
}

void CapitalDungeonLfmMgr::HandleGoalLeasePreempted(Player* bot, GoalLease const& /*displaced*/, GoalKind preemptor)
{
    uint32 const guidLow = bot->GetGUIDLow();
    ObjectGuid const botGuid = bot->GetObjectGuid();
    Group const* botGrp = bot->GetGroup();
    uint32 const botGroupId = botGrp ? botGrp->GetId() : 0u;
    PlayerbotAI* botAi = bot->GetPlayerbotAI();
    ObjectGuid masterGuid;
    if (botAi && botAi->HasRealPlayerMaster() && botAi->GetMaster())
        masterGuid = botAi->GetMaster()->GetObjectGuid();

    std::lock_guard<std::mutex> guard(m_mutex);

    // Do not tear down our own HumanLeading campaign when handing off to its human leader.
    if (preemptor == GoalKind::HumanMaster && !masterGuid.IsEmpty())
    {
        for (auto const& [id, camp] : m_campaigns)
        {
            if (camp.state == CapitalLfmState::HumanLeading && camp.humanLeaderGuid == masterGuid &&
                (camp.leaderGuid == botGuid || (botGroupId != 0 && camp.groupId == botGroupId)))
            {
                m_dungeonOrders.erase(guidLow);
                m_pendingInviteLeases.erase(guidLow);
                return;
            }
        }
    }

    m_dungeonOrders.erase(guidLow);
    m_pendingInviteLeases.erase(guidLow);

    for (auto cIt = m_campaigns.begin(); cIt != m_campaigns.end();)
    {
        CapitalLfmCampaign const& camp = cIt->second;
        if (camp.leaderGuid == botGuid)
        {
            uint32 const campId = camp.id;
            uint32 const campGroupId = camp.groupId;
            bool const wasBotRecruiting = (camp.state == CapitalLfmState::Recruiting && camp.humanLeaderGuid.IsEmpty());

            for (auto hIt = m_pendingHumanOffers.begin(); hIt != m_pendingHumanOffers.end();)
            {
                if (hIt->second.campaignId == campId)
                    hIt = m_pendingHumanOffers.erase(hIt);
                else
                    ++hIt;
            }

            for (auto pIt = m_pendingInviteLeases.begin(); pIt != m_pendingInviteLeases.end();)
            {
                if (pIt->second.campaignId == campId)
                {
                    m_pendingLeaseReleaseGuids.push_back(ObjectGuid(HIGHGUID_PLAYER, pIt->first));
                    pIt = m_pendingInviteLeases.erase(pIt);
                }
                else
                    ++pIt;
            }

            if (campGroupId != 0)
            {
                m_groupRallyStates.erase(campGroupId);
                m_pendingLeaseReleaseGroupIds.push_back(campGroupId);
                for (auto oIt = m_dungeonOrders.begin(); oIt != m_dungeonOrders.end();)
                {
                    if (oIt->second.groupId == campGroupId)
                    {
                        m_pendingLeaseReleaseGuids.push_back(ObjectGuid(HIGHGUID_PLAYER, oIt->first));
                        oIt = m_dungeonOrders.erase(oIt);
                    }
                    else
                        ++oIt;
                }
                if (wasBotRecruiting)
                    m_pendingPreemptedMembers.emplace_back(campGroupId, botGuid);
            }

            cIt = m_campaigns.erase(cIt);
            continue;
        }

        bool const inCampGroup = (botGroupId != 0 &&
            ((camp.groupId != 0 && camp.groupId == botGroupId) ||
             (camp.groupId == 0 && botGrp && botGrp->IsLeader(camp.leaderGuid))));
        if (inCampGroup && camp.state == CapitalLfmState::Recruiting)
            m_pendingPreemptedMembers.emplace_back(botGroupId, botGuid);

        ++cIt;
    }
}

void CapitalDungeonLfmMgr::Update()
{
    if (!sPlayerbotAIConfig.enabled || !sPlayerbotAIConfig.capitalDungeonLfmEnabled)
        return;

    if (sWorld.IsStopped() || sWorld.IsShutdowning())
        return;

    EnsureLeaseHookRegistered();

    time_t const now = time(nullptr);

    bool hasFastReconcileWork = false;
    {
        std::lock_guard<std::mutex> guard(m_mutex);
        hasFastReconcileWork = !m_pendingPreemptedMembers.empty() ||
            !m_pendingLeaseReleaseGuids.empty() || !m_pendingLeaseReleaseGroupIds.empty();
        if (!hasFastReconcileWork)
        {
            for (auto const& [id, camp] : m_campaigns)
            {
                if (!camp.humanLeaderGuid.IsEmpty() && camp.state == CapitalLfmState::Recruiting)
                {
                    hasFastReconcileWork = true;
                    break;
                }
            }
        }
    }

    // Fast-path every 2s when a human invite or preemption cleanup is awaiting WorldThread reconcile.
    if (hasFastReconcileWork && (!m_lastFastReconcileAt || (now - m_lastFastReconcileAt) >= 2))
    {
        m_lastFastReconcileAt = now;
        ReconcileAndPassLeadership(now);
    }

    if (m_lastUpdateAt && (now - m_lastUpdateAt) < 5)
        return;

    m_lastUpdateAt = now;

    if (!hasFastReconcileWork)
        ReconcileAndPassLeadership(now);

    DispatchPreformedCapitalSquads(now);
    SeedNewCampaigns(now);
    BroadcastPendingAds(now);
    WhisperEligibleHumansInCapitals(now);
    RecruitCapitalBots(now);
    DispatchReadySquads(now);
}

void CapitalDungeonLfmMgr::ReconcileAndPassLeadership(time_t now)
{
    struct LeaderHandoff
    {
        uint32 campaignId;
        ObjectGuid botGuid;
        ObjectGuid humanGuid;
        std::string displayName;
    };

    struct LeaseRenewal
    {
        ObjectGuid botGuid;
        uint32 durationSec;
        uint32 mapId;
    };

    struct CompletedDungeonRun
    {
        std::string dungeonName;
        std::vector<ObjectGuid> memberGuids;
    };

    std::vector<LeaderHandoff> handoffs;
    std::vector<uint32> toErase;
    std::vector<std::pair<ObjectGuid, std::string>> fullPartyAnnouncements;
    std::vector<ObjectGuid> failedDispatchLeaders;
    std::vector<ObjectGuid> leasesToRelease;
    std::vector<uint32> pendingLeaseReleaseGroupIds;
    std::vector<std::pair<uint32, ObjectGuid>> pendingPreemptedMembers;
    std::vector<LeaseRenewal> leasesToRenew;
    std::vector<CompletedDungeonRun> completedRuns;
    std::unordered_set<uint32> activeCampaignGroupIds;

    {
        std::lock_guard<std::mutex> guard(m_mutex);

        if (!m_pendingLeaseReleaseGuids.empty())
        {
            leasesToRelease.insert(leasesToRelease.end(),
                m_pendingLeaseReleaseGuids.begin(), m_pendingLeaseReleaseGuids.end());
            m_pendingLeaseReleaseGuids.clear();
        }
        if (!m_pendingLeaseReleaseGroupIds.empty())
        {
            pendingLeaseReleaseGroupIds.swap(m_pendingLeaseReleaseGroupIds);
        }
        if (!m_pendingPreemptedMembers.empty())
        {
            pendingPreemptedMembers.swap(m_pendingPreemptedMembers);
        }

        // Reconcile in-flight recruit invite leases so declined/expired invites never leak GoalKind::DungeonLfm.
        for (auto pIt = m_pendingInviteLeases.begin(); pIt != m_pendingInviteLeases.end();)
        {
            auto cIt = m_campaigns.find(pIt->second.campaignId);
            if (cIt == m_campaigns.end())
            {
                leasesToRelease.push_back(ObjectGuid(HIGHGUID_PLAYER, pIt->first));
                pIt = m_pendingInviteLeases.erase(pIt);
                continue;
            }

            Player* invitee = sObjectMgr.GetPlayer(ObjectGuid(HIGHGUID_PLAYER, pIt->first));
            Group* inviteeGrp = invitee ? invitee->GetGroup() : nullptr;
            Player* campLeader = sObjectMgr.GetPlayer(cIt->second.leaderGuid);
            Group* campGrp = campLeader ? campLeader->GetGroup() : nullptr;
            if (inviteeGrp && ((cIt->second.groupId != 0 && inviteeGrp->GetId() == cIt->second.groupId) ||
                               (campGrp && inviteeGrp == campGrp)))
            {
                pIt = m_pendingInviteLeases.erase(pIt);
                continue;
            }

            if (now >= pIt->second.expiresAt || !invitee || (!inviteeGrp && !invitee->GetGroupInvite()))
            {
                leasesToRelease.push_back(ObjectGuid(HIGHGUID_PLAYER, pIt->first));
                pIt = m_pendingInviteLeases.erase(pIt);
                continue;
            }

            ++pIt;
        }

        auto collectCampaignLeases = [&](CapitalLfmCampaign const& camp, Group* grp)
        {
            leasesToRelease.push_back(camp.leaderGuid);
            if (grp)
            {
                for (auto const& slot : grp->GetMemberSlots())
                    leasesToRelease.push_back(slot.guid);
            }
            else if (camp.groupId != 0)
            {
                pendingLeaseReleaseGroupIds.push_back(camp.groupId);
            }
            if (camp.groupId != 0)
            {
                for (auto const& [guidLow, order] : m_dungeonOrders)
                {
                    if (order.groupId == camp.groupId)
                        leasesToRelease.push_back(ObjectGuid(HIGHGUID_PLAYER, guidLow));
                }
            }
            for (auto pIt = m_pendingInviteLeases.begin(); pIt != m_pendingInviteLeases.end();)
            {
                if (pIt->second.campaignId == camp.id)
                {
                    leasesToRelease.push_back(ObjectGuid(HIGHGUID_PLAYER, pIt->first));
                    pIt = m_pendingInviteLeases.erase(pIt);
                }
                else
                    ++pIt;
            }
        };

        // Expire old or disbanded dungeon orders.
        for (auto it = m_dungeonOrders.begin(); it != m_dungeonOrders.end();)
        {
            bool stale = (it->second.expiresAt <= now);
            if (!stale)
            {
                Player* member = sObjectMgr.GetPlayer(ObjectGuid(HIGHGUID_PLAYER, it->first));
                if (!member || (!member->IsInWorld() && !member->IsBeingTeleported()) || member->InBattleGround())
                {
                    stale = true;
                }
                else
                {
                    Group* memberGrp = member->GetGroup();
                    bool const inTargetLevelingDungeon = member->IsInWorld() && member->GetMap() &&
                        member->GetMap()->IsDungeon() && !member->GetMap()->IsRaid() &&
                        member->GetMapId() == it->second.mapId &&
                        member->GetLevel() < 50;
                    uint32 const minOrderMembers = inTargetLevelingDungeon ? 3u : 4u;
                    if (!memberGrp || memberGrp->IsRaidGroup() || memberGrp->GetMembersCount() < minOrderMembers ||
                        (it->second.groupId != 0 && memberGrp->GetId() != it->second.groupId))
                    {
                        stale = true;
                    }
                }
            }

            if (stale)
            {
                leasesToRelease.push_back(ObjectGuid(HIGHGUID_PLAYER, it->first));
                it = m_dungeonOrders.erase(it);
            }
            else
                ++it;
        }

        // Expire old human whisper offers.
        for (auto it = m_pendingHumanOffers.begin(); it != m_pendingHumanOffers.end();)
        {
            if (it->second.expiresAt <= now || m_campaigns.find(it->second.campaignId) == m_campaigns.end())
                it = m_pendingHumanOffers.erase(it);
            else
                ++it;
        }

        // Expire old unentered-dispatch cooldowns.
        for (auto it = m_groupDispatchCooldownUntil.begin(); it != m_groupDispatchCooldownUntil.end();)
        {
            if (it->second <= now)
                it = m_groupDispatchCooldownUntil.erase(it);
            else
                ++it;
        }
        for (auto it = m_leaderDispatchCooldownUntil.begin(); it != m_leaderDispatchCooldownUntil.end();)
        {
            if (it->second <= now)
                it = m_leaderDispatchCooldownUntil.erase(it);
            else
                ++it;
        }

        for (auto& [id, camp] : m_campaigns)
        {
            Player* leaderBot = sObjectMgr.GetPlayer(camp.leaderGuid);
            if (!leaderBot || (!leaderBot->IsInWorld() && !leaderBot->IsBeingTeleported()) || leaderBot->InBattleGround())
            {
                collectCampaignLeases(camp, nullptr);
                RemoveOrderLocked(camp.leaderGuid.GetCounter());
                toErase.push_back(id);
                continue;
            }

            Group* group = leaderBot->GetGroup();
            if (group && group->IsRaidGroup())
            {
                collectCampaignLeases(camp, group);
                ClearGroupOrdersLocked(group, camp.leaderGuid);
                toErase.push_back(id);
                continue;
            }

            if (group)
                camp.groupId = group->GetId();

            if (camp.state == CapitalLfmState::Recruiting)
            {
                // If a human player joined this group (either via 'lfm join' or direct invite), queue leader handoff!
                if (group)
                {
                    ObjectGuid targetHuman = camp.humanLeaderGuid;
                    if (targetHuman.IsEmpty())
                    {
                        for (auto const& slot : group->GetMemberSlots())
                        {
                            Player* m = sObjectMgr.GetPlayer(slot.guid);
                            if (m && m->isRealPlayer())
                            {
                                targetHuman = m->GetObjectGuid();
                                camp.humanLeaderGuid = targetHuman;
                                break;
                            }
                        }
                    }

                    if (!targetHuman.IsEmpty() && group->IsMember(targetHuman))
                    {
                        ClearGroupOrdersLocked(group, camp.leaderGuid);
                        camp.state = CapitalLfmState::HumanLeading;
                        camp.autoFillEnabled = sPlayerbotAIConfig.capitalDungeonLfmAutoFillAfterHuman;
                        camp.expiresAt = std::max<time_t>(camp.expiresAt, now + sPlayerbotAIConfig.capitalDungeonLfmRecruitTimeoutSec);
                        handoffs.push_back({ id, camp.leaderGuid, targetHuman, camp.displayName });
                        continue;
                    }
                }

                // Leader lost leadership to another bot -> drop campaign.
                if (group && !group->IsLeader(camp.leaderGuid) && camp.humanLeaderGuid.IsEmpty())
                {
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }

                // Leader already walked into a dungeon -> drop recruiting campaign.
                if (leaderBot->GetMap() && leaderBot->GetMap()->IsDungeon())
                {
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }
            }
            else if (camp.state == CapitalLfmState::HumanLeading)
            {
                Player* human = sObjectMgr.GetPlayer(camp.humanLeaderGuid);
                if (!human || !human->IsInWorld() || !group || !group->IsMember(camp.humanLeaderGuid))
                {
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }

                // Stop once group is full, entered a dungeon, stopped by player, or timed out.
                if (group->GetMembersCount() >= 5)
                {
                    fullPartyAnnouncements.push_back({ camp.leaderGuid, "We're 5/5 for " + camp.displayName + " now! Ready when you are, " + std::string(human->GetName()) + "." });
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }

                if (!camp.autoFillEnabled || now >= camp.expiresAt || (human->GetMap() && human->GetMap()->IsDungeon()))
                {
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }
            }
            else if (camp.state == CapitalLfmState::Dispatched)
            {
                // Retain the Dispatched campaign through the dungeon run so MaxPerDungeon genuinely caps
                // concurrent instances and HasActiveDungeonCommitment protects stragglers & wipe corpse-runs.
                uint32 const minActiveSquad = (camp.enteredDungeon && camp.minLevel < 50) ? 3u : 4u;
                if (!group || group->GetMembersCount() < minActiveSquad || !group->IsLeader(camp.leaderGuid) || now >= camp.expiresAt)
                {
                    collectCampaignLeases(camp, group);
                    ClearGroupOrdersLocked(group, camp.leaderGuid);
                    toErase.push_back(id);
                    continue;
                }

                uint32 inTargetDungeonCount = 0;
                uint32 deadMemberCount = 0;
                bool anyTeleporting = false;
                for (auto const& slot : group->GetMemberSlots())
                {
                    Player* m = sObjectMgr.GetPlayer(slot.guid);
                    if (!m)
                        continue;
                    if (m->IsBeingTeleported())
                    {
                        anyTeleporting = true;
                        continue;
                    }
                    if (!m->IsInWorld())
                        continue;
                    if (m->GetMapId() == camp.mapId)
                        ++inTargetDungeonCount;
                    if (!m->IsAlive() || m->IsDead())
                        ++deadMemberCount;
                }

                if (inTargetDungeonCount > 0 && !camp.enteredDungeon)
                {
                    camp.enteredDungeon = true;
                    camp.enteredDungeonAt = now;
                    if (camp.groupId)
                    {
                        auto rIt = m_groupRallyStates.find(camp.groupId);
                        if (rIt != m_groupRallyStates.end())
                            rIt->second.rallyComplete = true;
                    }

                    // Grant the full configured dungeon run duration from actual instance entry
                    // rather than burning it during overworld travel and portal rallying.
                    time_t const extendedExpire = now + sPlayerbotAIConfig.capitalDungeonLfmOrderDurationSec;
                    if (extendedExpire > camp.expiresAt)
                    {
                        camp.expiresAt = extendedExpire;
                        auto extendOrder = [&](uint32 guidLow)
                        {
                            auto ordIt = m_dungeonOrders.find(guidLow);
                            if (ordIt != m_dungeonOrders.end() &&
                                ordIt->second.groupId == group->GetId() &&
                                ordIt->second.expiresAt < extendedExpire)
                            {
                                ordIt->second.expiresAt = extendedExpire;
                            }
                        };
                        extendOrder(camp.leaderGuid.GetCounter());
                        uint32 const renewDur = ComputeLeaseDurationSec(now, extendedExpire, sPlayerbotAIConfig.capitalDungeonLfmOrderDurationSec);
                        leasesToRenew.push_back({ camp.leaderGuid, renewDur, camp.mapId });
                        for (auto const& slot : group->GetMemberSlots())
                        {
                            extendOrder(slot.guid.GetCounter());
                            leasesToRenew.push_back({ slot.guid, renewDur, camp.mapId });
                        }
                    }
                }

                uint32 const entryTimeoutSec = sPlayerbotAIConfig.capitalDungeonLfmEntryTimeoutSec;
                time_t const dispatchBase = camp.dispatchedAt ? camp.dispatchedAt : camp.createdAt;
                uint32 effectiveEntryTimeoutSec = entryTimeoutSec;
                if (entryTimeoutSec > 0 && !camp.enteredDungeon &&
                    leaderBot->IsInWorld() && leaderBot->IsAlive() && !leaderBot->InBattleGround())
                {
                    if (ClassicDungeonSpec const* spec = FindDungeonByMapId(camp.mapId))
                    {
                        if (leaderBot->GetMapId() == spec->preferredMapId &&
                            spec->hostZoneId != 0 && leaderBot->GetZoneId() == spec->hostZoneId)
                        {
                            effectiveEntryTimeoutSec += 300u;
                        }
                    }

                    // Grant staging grace while the squad is actively rallying outside the entrance.
                    if (camp.groupId)
                    {
                        auto rIt = m_groupRallyStates.find(camp.groupId);
                        if (rIt != m_groupRallyStates.end() &&
                            rIt->second.rallyStartedAt > 0 && !rIt->second.rallyComplete)
                        {
                            effectiveEntryTimeoutSec += 360u;
                        }
                    }
                }
                if (effectiveEntryTimeoutSec > 0 && !camp.enteredDungeon && inTargetDungeonCount == 0 && !anyTeleporting &&
                    (now - dispatchBase) >= static_cast<time_t>(effectiveEntryTimeoutSec))
                {
                    time_t const cdUntil = now + static_cast<time_t>(entryTimeoutSec);
                    if (camp.groupId)
                        m_groupDispatchCooldownUntil[camp.groupId] = cdUntil;
                    m_leaderDispatchCooldownUntil[camp.leaderGuid.GetCounter()] = cdUntil;
                    if (camp.humanLeaderGuid.IsEmpty())
                        failedDispatchLeaders.push_back(camp.leaderGuid);
                    collectCampaignLeases(camp, group);
                    ClearGroupOrdersLocked(group, camp.leaderGuid);
                    toErase.push_back(id);
                    sLog.outDetail("CapitalDungeonLfm: Timed out unentered dispatch #%u <%s> for %s after %us; releasing slot",
                        camp.id, leaderBot->GetName(), camp.displayName.c_str(), uint32(now - dispatchBase));
                    continue;
                }

                if (camp.enteredDungeon && inTargetDungeonCount == 0 && deadMemberCount == 0 && !anyTeleporting &&
                    (now - camp.enteredDungeonAt) >= 90)
                {
                    if (group)
                    {
                        CompletedDungeonRun run;
                        run.dungeonName = camp.displayName;
                        for (auto const& slot : group->GetMemberSlots())
                            run.memberGuids.push_back(slot.guid);
                        if (run.memberGuids.size() >= 2u)
                            completedRuns.push_back(std::move(run));
                    }
                    collectCampaignLeases(camp, group);
                    ClearGroupOrdersLocked(group, camp.leaderGuid);
                    toErase.push_back(id);
                    continue;
                }
            }
        }

        for (uint32 id : toErase)
            m_campaigns.erase(id);

        for (auto const& [id, camp] : m_campaigns)
        {
            if (camp.groupId != 0)
                activeCampaignGroupIds.insert(camp.groupId);
        }

        // Prune orphaned exterior rally states whose group no longer has any active order.
        if (!m_groupRallyStates.empty())
        {
            std::unordered_set<uint32> activeOrderGroups;
            for (auto const& [guidLow, order] : m_dungeonOrders)
            {
                if (order.groupId != 0)
                    activeOrderGroups.insert(order.groupId);
            }
            for (auto rIt = m_groupRallyStates.begin(); rIt != m_groupRallyStates.end();)
            {
                if (!activeOrderGroups.count(rIt->first))
                    rIt = m_groupRallyStates.erase(rIt);
                else
                    ++rIt;
            }
        }
        if (!m_pendingAbortDisbandLeaders.empty())
        {
            failedDispatchLeaders.insert(failedDispatchLeaders.end(),
                m_pendingAbortDisbandLeaders.begin(), m_pendingAbortDisbandLeaders.end());
            m_pendingAbortDisbandLeaders.clear();
        }
    }

    // Release GoalKind::DungeonLfm leases and remove preempted members on WorldThread outside m_mutex.
    if (!pendingLeaseReleaseGroupIds.empty())
    {
        std::unordered_set<uint32> seenGroups;
        for (uint32 grpId : pendingLeaseReleaseGroupIds)
        {
            if (grpId == 0 || activeCampaignGroupIds.count(grpId) || !seenGroups.insert(grpId).second)
                continue;
            if (Group* grp = sObjectMgr.GetGroupById(grpId))
            {
                for (auto const& slot : grp->GetMemberSlots())
                    leasesToRelease.push_back(slot.guid);
            }
        }
    }
    ReleaseDungeonLeases(leasesToRelease);

    for (auto const& [groupId, memberGuid] : pendingPreemptedMembers)
    {
        Player* m = sObjectMgr.GetPlayer(memberGuid);
        if (!m || m->isRealPlayer() || m->IsBeingTeleported() || m->InBattleGround() ||
            (m->GetMap() && m->GetMap()->IsDungeon()))
            continue;

        Group* grp = m->GetGroup();
        if (!grp || grp->GetId() != groupId || !grp->IsMember(memberGuid))
            continue;

        Player* grpLeader = sObjectMgr.GetPlayer(grp->GetLeaderGuid());
        if (grpLeader && grpLeader->isRealPlayer())
            continue;

        grp->RemoveMember(memberGuid, 0);
    }

    for (auto const& ren : leasesToRenew)
    {
        if (Player* m = sObjectMgr.GetPlayer(ren.botGuid))
            AcquireDungeonLease(m, ren.durationSec, ren.mapId);
    }

    // Record persistent DungeonBuddy social ties & episodic clear memories outside m_mutex.
    for (CompletedDungeonRun const& run : completedRuns)
    {
        std::vector<Player*> onlineMembers;
        std::vector<uint32> allGuids;
        onlineMembers.reserve(run.memberGuids.size());
        allGuids.reserve(run.memberGuids.size());

        for (ObjectGuid const& mGuid : run.memberGuids)
        {
            allGuids.push_back(mGuid.GetCounter());
            if (Player* m = sObjectMgr.GetPlayer(mGuid))
            {
                if (m->IsInWorld() && !m->isRealPlayer())
                    onlineMembers.push_back(m);
            }
        }

        for (Player* m : onlineMembers)
            sBotSocialMgr.RecordDungeonClear(m, run.dungeonName, allGuids);
    }

    // Disband failed scattered bot-only squads on WorldThread outside m_mutex so aborted/timed-out
    // exterior runs return their members cleanly to the solo pool instead of lingering across zones.
    if (!failedDispatchLeaders.empty())
    {
        std::unordered_set<uint32> seenLeaders;
        for (ObjectGuid const& leaderGuid : failedDispatchLeaders)
        {
            if (!seenLeaders.insert(leaderGuid.GetCounter()).second)
                continue;

            Player* failedLeader = sObjectMgr.GetPlayer(leaderGuid);
            if (!failedLeader || !failedLeader->IsInWorld() || failedLeader->isRealPlayer())
                continue;

            if (HasActiveDungeonCommitment(failedLeader))
                continue;

            Group* grp = failedLeader->GetGroup();
            if (!grp || grp->IsRaidGroup() || !grp->IsLeader(leaderGuid))
                continue;

            bool safeToDisband = true;
            bool isScattered = false;
            std::vector<Player*> formerMembers;
            for (auto const& slot : grp->GetMemberSlots())
            {
                Player* m = sObjectMgr.GetPlayer(slot.guid);
                if (!m)
                {
                    isScattered = true;
                    continue;
                }
                if (m->isRealPlayer() || m->InBattleGround() || m->IsBeingTeleported() ||
                    (m->GetMap() && m->GetMap()->IsDungeon()))
                {
                    safeToDisband = false;
                    break;
                }
                if (PlayerbotAI* mAi = m->GetPlayerbotAI())
                {
                    if (mAi->HasRealPlayerMaster())
                    {
                        safeToDisband = false;
                        break;
                    }
                }
                if (!m->IsInWorld() || m->GetMapId() != failedLeader->GetMapId() ||
                    !m->IsWithinDistInMap(failedLeader, 600.0f))
                {
                    isScattered = true;
                }
                if (m->IsInWorld())
                    formerMembers.push_back(m);
            }

            if (!safeToDisband || !isScattered)
                continue;

            std::string const leaderName = failedLeader->GetName();
            grp->Disband(true);
            sObjectMgr.RemoveGroup(grp);
            delete grp;

            for (Player* m : formerMembers)
            {
                if (PlayerbotAI* mAi = m->GetPlayerbotAI())
                {
                    mAi->ReleaseGoalLeaseByKind(GoalKind::DungeonLfm);
                    mAi->SetMaster(nullptr);
                    mAi->ResetStrategies();
                    mAi->Reset();
                }
            }

            sLog.outDetail("CapitalDungeonLfm: Disbanded failed scattered bot squad of <%s> (%zu bots returned to solo pool)",
                leaderName.c_str(), formerMembers.size());
        }
    }

    // Execute leadership handoffs on WorldThread outside m_mutex.
    for (auto const& h : handoffs)
    {
        Player* bot = sObjectMgr.GetPlayer(h.botGuid);
        Player* human = sObjectMgr.GetPlayer(h.humanGuid);
        if (!bot || !human || !bot->IsInWorld() || !human->IsInWorld())
            continue;

        Group* group = bot->GetGroup();
        if (!group || !group->IsMember(h.humanGuid))
            continue;

        if (!group->IsLeader(h.humanGuid))
            group->ChangeLeader(h.humanGuid);

        // Point every bot in the group at the human leader so they follow cleanly.
        for (auto const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || member == human)
                continue;

            PlayerbotAI* memberAi = member->GetPlayerbotAI();
            if (!memberAi)
                continue;

            // Release DungeonLfm before SetMaster(human) so HumanMaster handoff doesn't trigger a spurious preemption.
            memberAi->ReleaseGoalLeaseByKind(GoalKind::DungeonLfm);
            memberAi->SetMaster(human);
            memberAi->ResetStrategies();
            if (sRandomPlayerbotMgr.IsFreeBot(member))
            {
                std::string moveStrat = memberAi->GetDefaultMovementStrategy();
                memberAi->ChangeStrategy("+" + moveStrat, BotState::BOT_STATE_NON_COMBAT);
            }
            memberAi->ChangeStrategy("-lfg,-bg", BotState::BOT_STATE_NON_COMBAT);
            memberAi->Reset();
        }

        if (PlayerbotAI* botAi = bot->GetPlayerbotAI())
        {
            std::ostringstream msg;
            if (group->GetMembersCount() >= 5)
            {
                msg << "Passing you lead for " << h.displayName << ", " << human->GetName() << "! Full 5/5 group ready whenever you are.";
            }
            else if (sPlayerbotAIConfig.capitalDungeonLfmAutoFillAfterHuman)
            {
                msg << "Passing you lead for " << h.displayName << ", " << human->GetName()
                    << "! I'll keep filling the remaining spots in city chat (whisper me 'lfm stop' anytime to stop).";
            }
            else
            {
                msg << "Passing you lead for " << h.displayName << ", " << human->GetName() << "! Ready whenever you are.";
            }
            botAi->SayToParty(msg.str(), true);
        }

        sLog.outDetail("CapitalDungeonLfm: Passed leader of %s group (id=%u) from <%s> to human <%s> (%u/5)",
            h.displayName.c_str(), group->GetId(), bot->GetName(), human->GetName(), group->GetMembersCount());
    }

    for (auto const& [botGuid, text] : fullPartyAnnouncements)
    {
        if (Player* bot = sObjectMgr.GetPlayer(botGuid))
            if (PlayerbotAI* botAi = bot->GetPlayerbotAI())
                botAi->SayToParty(text, true);
    }
}

void CapitalDungeonLfmMgr::SeedNewCampaigns(time_t now)
{
    uint32 const maxPerFaction = std::max<uint32>(1, sPlayerbotAIConfig.capitalDungeonLfmMaxPerFaction);
    uint32 const maxPerDungeon = std::max<uint32>(1, sPlayerbotAIConfig.capitalDungeonLfmMaxPerDungeon);

    std::map<Team, uint32> activeByTeam;
    std::map<std::tuple<Team, uint32, uint8>, uint32> activeByDungeon;
    std::unordered_set<uint32> busyLeaderGuids;
    std::unordered_set<uint32> busyGroupIds;

    {
        std::lock_guard<std::mutex> guard(m_mutex);
        for (auto const& [id, camp] : m_campaigns)
        {
            busyLeaderGuids.insert(camp.leaderGuid.GetCounter());
            if (camp.groupId)
                busyGroupIds.insert(camp.groupId);

            if (camp.state == CapitalLfmState::Recruiting || camp.state == CapitalLfmState::HumanLeading)
            {
                activeByTeam[camp.team]++;
                activeByDungeon[{ camp.team, camp.mapId, camp.wingId }]++;
            }
            else if (camp.state == CapitalLfmState::Dispatched)
            {
                activeByDungeon[{ camp.team, camp.mapId, camp.wingId }]++;
            }
        }
        for (auto const& [guidLow, until] : m_leaderDispatchCooldownUntil)
        {
            if (until > now)
                busyLeaderGuids.insert(guidLow);
        }
        for (auto const& [grpId, until] : m_groupDispatchCooldownUntil)
        {
            if (until > now)
                busyGroupIds.insert(grpId);
        }
    }

    bool needAlliance = activeByTeam[ALLIANCE] < maxPerFaction;
    bool needHorde = activeByTeam[HORDE] < maxPerFaction;
    if (!needAlliance && !needHorde)
        return;

    struct PoolBotSummary
    {
        uint32 guidLow;
        uint32 groupId;
        uint8 level;
        bool isSoloRecruitable;
        bool strictTank;
        bool flexTank;
        bool isHealer;
    };

    std::vector<Player*> allianceLeaders;
    std::vector<Player*> hordeLeaders;
    std::vector<PoolBotSummary> alliancePool;
    std::vector<PoolBotSummary> hordePool;
    std::vector<uint8> onlineHumanAllianceLvls;
    std::vector<uint8> onlineHumanHordeLvls;
    std::unordered_set<uint32> capitalLeaderGuids;

    for (auto const& [hGuidLow, human] : sRandomPlayerbotMgr.GetPlayers())
    {
        if (!human || !human->IsInWorld() || human->InBattleGround())
            continue;
        if (human->GetTeam() == ALLIANCE)
            onlineHumanAllianceLvls.push_back(static_cast<uint8>(human->GetLevel()));
        else if (human->GetTeam() == HORDE)
            onlineHumanHordeLvls.push_back(static_cast<uint8>(human->GetLevel()));
    }

    sRandomPlayerbotMgr.ForEachPlayerbot([&](Player* bot)
    {
        // Capital AND same-continent overworld bots (like real /4 LookingForGroup); capital leaders are preferred below.
        if (!IsEligibleOverworldLfmBotBase(bot))
            return;

        if (bot->GetLevel() < 13)
            return;

        Team team = bot->GetTeam();
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai)
            return;

        Group* existingGrp = bot->GetGroup();
        if (!existingGrp || !existingGrp->IsRaidGroup())
        {
            bool const isSolo = (!existingGrp && !bot->GetGroupInvite() &&
                !busyLeaderGuids.count(bot->GetGUIDLow()) &&
                !HasActiveDungeonCommitment(bot) &&
                !sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot) &&
                ai->CanAcquireGoalLease(GoalTier::DungeonOrRaid, GoalKind::DungeonLfm));
            PoolBotSummary summary{
                bot->GetGUIDLow(),
                existingGrp ? existingGrp->GetId() : 0u,
                static_cast<uint8>(bot->GetLevel()),
                isSolo,
                PlayerbotAI::IsTank(bot, false),
                CanActAsDungeonTank(bot, true),
                PlayerbotAI::IsHeal(bot, false)
            };
            if (team == ALLIANCE)
                alliancePool.push_back(summary);
            else if (team == HORDE)
                hordePool.push_back(summary);
        }

        if (team == ALLIANCE && !needAlliance)
            return;
        if (team == HORDE && !needHorde)
            return;

        if (busyLeaderGuids.count(bot->GetGUIDLow()))
            return;

        bool const leadingSmallGroup = (existingGrp && !existingGrp->IsRaidGroup() &&
            existingGrp->GetMembersCount() < 5 && existingGrp->IsLeader(bot->GetObjectGuid()));
        if (leadingSmallGroup
            ? (ai->GetGrouperType() == GrouperType::SOLO)
            : (ai->GetGrouperType() < GrouperType::LEADER_2))
            return;

        if (!ai->CanAcquireGoalLease(GoalTier::DungeonOrRaid, GoalKind::DungeonLfm) ||
            sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
            return;

        if (Group* grp = bot->GetGroup())
        {
            if (grp->IsRaidGroup() || grp->GetMembersCount() >= 5 || !grp->IsLeader(bot->GetObjectGuid()))
                return;
            if (busyGroupIds.count(grp->GetId()))
                return;
            // Don't start an autonomous campaign on a group that already contains a real player or higher-tier lease.
            for (auto const& slot : grp->GetMemberSlots())
            {
                Player* m = sObjectMgr.GetPlayer(slot.guid);
                if (!m)
                    continue;
                if (m->isRealPlayer())
                    return;
                if (PlayerbotAI* mAi = m->GetPlayerbotAI())
                {
                    if (!mAi->CanAcquireGoalLease(GoalTier::DungeonOrRaid, GoalKind::DungeonLfm) ||
                        sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(m))
                        return;
                }
            }
        }

        if (team == ALLIANCE)
            allianceLeaders.push_back(bot);
        else if (team == HORDE)
            hordeLeaders.push_back(bot);

        if (ai->IsInCapitalCity())
            capitalLeaderGuids.insert(bot->GetGUIDLow());
    });

    auto seedForTeam = [&](Team team, std::vector<Player*>& candidates)
    {
        if (candidates.empty())
            return;

        // Shuffle so all level brackets (including higher-level characters) get fair representation.
        std::mt19937 rng(static_cast<uint32>(urand(1, 0x7FFFFFFF)));
        std::shuffle(candidates.begin(), candidates.end(), rng);

        // Priority tiers: 0 = capital city (authentic Trade/LFG city ads), 1 = overworld bot standing in the host
        // zone of a dungeon matching its level, 2 = any other same-continent overworld bot.
        auto leaderTier = [&](Player* p) -> uint32
        {
            if (capitalLeaderGuids.count(p->GetGUIDLow()))
                return 0;
            uint32 const zone = p->GetZoneId();
            uint32 const lvl = p->GetLevel();
            for (auto const& spec : GetDungeonCatalog())
            {
                if (spec.hostZoneId == zone && spec.preferredMapId == p->GetMapId() &&
                    lvl >= spec.minLevel && lvl <= spec.maxLevel &&
                    (spec.teamMask == 0 || spec.teamMask == static_cast<uint32>(team)))
                    return 1;
            }
            return 2;
        };

        std::vector<std::pair<uint32, Player*>> tiered;
        tiered.reserve(candidates.size());
        for (Player* p : candidates)
            tiered.emplace_back(leaderTier(p), p);
        std::stable_sort(tiered.begin(), tiered.end(),
            [](auto const& a, auto const& b) { return a.first < b.first; });

        // Seed at most 1 new campaign per faction per 5s tick so rollouts stagger naturally.
        for (auto const& [tier, leader] : tiered)
        {
            bool const leaderInCapital = (tier == 0);
            uint32 leaderLvl = leader->GetLevel();
            uint32 const leaderMap = leader->GetMapId();
            uint32 const leaderZone = leader->GetZoneId();
            std::vector<ClassicDungeonSpec const*> sameContQuest;
            std::vector<ClassicDungeonSpec const*> sameContZero;
            std::vector<ClassicDungeonSpec const*> sameContUnder;
            std::vector<ClassicDungeonSpec const*> otherContQuest;
            std::vector<ClassicDungeonSpec const*> otherContZero;
            std::vector<ClassicDungeonSpec const*> otherContUnder;

            for (auto const& spec : GetDungeonCatalog())
            {
                if (spec.teamMask != 0 && spec.teamMask != static_cast<uint32>(team))
                    continue;

                if (IsCrossContinentLowLevelMismatch(team, leaderMap, spec))
                    continue;

                if (leaderLvl < spec.minLevel || leaderLvl > spec.maxLevel)
                    continue;

                if (Group* leaderGrp = leader->GetGroup())
                {
                    uint32 const maxMemberLvl = std::min<uint32>(60u, uint32(spec.maxLevel) + 4u);
                    bool grpLevelsOk = true;
                    for (auto const& slot : leaderGrp->GetMemberSlots())
                    {
                        Player* m = sObjectMgr.GetPlayer(slot.guid);
                        if (!m)
                            continue;
                        uint32 const mLvl = m->GetLevel();
                        if (mLvl < spec.minLevel || mLvl > maxMemberLvl)
                        {
                            grpLevelsOk = false;
                            break;
                        }
                    }
                    if (!grpLevelsOk)
                        continue;
                }

                uint32 curForDungeon = activeByDungeon[{ team, spec.mapId, spec.wingId }];
                if (curForDungeon >= maxPerDungeon)
                    continue;

                // Ensure the realm actually has enough eligible bots (with Tank + Healer) or an online human
                // in [spec.minLevel, spec.maxLevel] before seeding, so pioneer vanguard bots at a newly
                // reached level bracket aren't trapped in perpetual unfillable LFM campaigns.
                auto const& humanLvls = (team == ALLIANCE) ? onlineHumanAllianceLvls : onlineHumanHordeLvls;
                bool hasEligibleHuman = false;
                for (uint8 hLvl : humanLvls)
                {
                    if (hLvl >= spec.minLevel && hLvl <= spec.maxLevel)
                    {
                        hasEligibleHuman = true;
                        break;
                    }
                }
                if (!hasEligibleHuman)
                {
                    auto const& teamPool = (team == ALLIANCE) ? alliancePool : hordePool;
                    uint32 const leaderGrpId = leader->GetGroup() ? leader->GetGroup()->GetId() : 0u;
                    uint32 const leaderGuidLow = leader->GetGUIDLow();
                    bool const allowFlex = (spec.minLevel < 50);
                    uint32 viablePeers = 0;
                    bool hasViableTank = false;
                    bool hasViableHealer = false;
                    for (PoolBotSummary const& entry : teamPool)
                    {
                        bool const inLeaderParty = (entry.guidLow == leaderGuidLow) ||
                            (leaderGrpId != 0 && entry.groupId == leaderGrpId);
                        if (!inLeaderParty && !entry.isSoloRecruitable)
                            continue;
                        if (entry.level < spec.minLevel || entry.level > spec.maxLevel)
                            continue;
                        ++viablePeers;
                        if (allowFlex ? entry.flexTank : entry.strictTank)
                            hasViableTank = true;
                        if (entry.isHealer)
                            hasViableHealer = true;
                    }
                    if (viablePeers < 4u || !hasViableTank || !hasViableHealer)
                        continue;
                }

                bool const sameContinent = (spec.preferredMapId == UINT32_MAX || spec.preferredMapId == leaderMap);
                bool const hasQuest = BotHasIncompleteDungeonQuest(leader, spec.mapId);
                uint32 guildEventMapId = 0;
                bool const matchesGuildEvent = (leader->GetGuildId() != 0 &&
                    sAutonomousGuildMgr.HasActiveGuildDungeonEvent(leader->GetGuildId(), guildEventMapId) &&
                    guildEventMapId == spec.mapId);

                // Low-level home-continent dungeons (< 30: RFC, DM, WC, SFK, Stockade, BFD, Gnomer) stay
                // same-continent so Undercity/Darnassus leaders don't strand groups at zeppelin towers/docks,
                // while SM (30+), RFK (30+), and all mid/endgame dungeons (incl. BRM) remain cross-continent open.
                if (spec.minLevel < 30 && !sameContinent)
                    continue;

                // Overworld leaders only seed dungeons on their current continent, and only when standing in the
                // dungeon's host zone, holding a quest for it, matching a guild event, or when nobody is running it yet.
                if (!leaderInCapital)
                {
                    if (spec.preferredMapId != leaderMap)
                        continue;
                    if (leaderZone != spec.hostZoneId && !hasQuest && !matchesGuildEvent && curForDungeon != 0)
                        continue;
                }

                if (hasQuest || matchesGuildEvent)
                    (sameContinent ? sameContQuest : otherContQuest).push_back(&spec);
                else if (curForDungeon == 0)
                    (sameContinent ? sameContZero : otherContZero).push_back(&spec);
                else
                    (sameContinent ? sameContUnder : otherContUnder).push_back(&spec);
            }

            ClassicDungeonSpec const* chosen = nullptr;
            if (!sameContQuest.empty())
                chosen = sameContQuest[urand(0, static_cast<uint32>(sameContQuest.size() - 1))];
            else if (!sameContZero.empty())
                chosen = sameContZero[urand(0, static_cast<uint32>(sameContZero.size() - 1))];
            else if (!sameContUnder.empty())
                chosen = sameContUnder[urand(0, static_cast<uint32>(sameContUnder.size() - 1))];
            else if (!otherContQuest.empty())
                chosen = otherContQuest[urand(0, static_cast<uint32>(otherContQuest.size() - 1))];
            else if (!otherContZero.empty())
                chosen = otherContZero[urand(0, static_cast<uint32>(otherContZero.size() - 1))];
            else if (!otherContUnder.empty())
                chosen = otherContUnder[urand(0, static_cast<uint32>(otherContUnder.size() - 1))];

            if (!chosen)
                continue;

            CapitalLfmCampaign camp;
            camp.team = team;
            camp.leaderGuid = leader->GetObjectGuid();
            camp.groupId = leader->GetGroup() ? leader->GetGroup()->GetId() : 0;
            camp.mapId = chosen->mapId;
            camp.wingId = chosen->wingId;
            camp.meetingStoneAreaId = chosen->meetingStoneAreaId;
            camp.minLevel = chosen->minLevel;
            camp.maxLevel = chosen->maxLevel;
            camp.shortName = chosen->shortName;
            camp.displayName = chosen->displayName;
            camp.state = CapitalLfmState::Recruiting;
            camp.createdAt = now;
            camp.expiresAt = now + sPlayerbotAIConfig.capitalDungeonLfmRecruitTimeoutSec;
            camp.lastBroadcastAt = 0; // Eligible to advertise on next broadcast pass
            camp.lastBotRecruitAt = now - 5;
            camp.channelCycle = static_cast<uint8>(urand(0, 2));
            camp.autoFillEnabled = sPlayerbotAIConfig.capitalDungeonLfmAutoFillAfterHuman;

            {
                std::lock_guard<std::mutex> guard(m_mutex);
                // Re-verify active cap under lock.
                uint32 countTeam = 0;
                uint32 countDungeon = 0;
                for (auto const& [id, existing] : m_campaigns)
                {
                    if (existing.leaderGuid == camp.leaderGuid)
                        return;
                    if (existing.team == team && (existing.state == CapitalLfmState::Recruiting || existing.state == CapitalLfmState::HumanLeading))
                    {
                        ++countTeam;
                        if (existing.mapId == camp.mapId && existing.wingId == camp.wingId)
                            ++countDungeon;
                    }
                    else if (existing.team == team && existing.state == CapitalLfmState::Dispatched &&
                             existing.mapId == camp.mapId && existing.wingId == camp.wingId)
                    {
                        ++countDungeon;
                    }
                }
                if (countTeam >= maxPerFaction || countDungeon >= maxPerDungeon)
                    return;

                camp.id = m_nextCampaignId++;
                m_campaigns[camp.id] = camp;
            }

            // Acquire GoalKind::DungeonLfm outside m_mutex on the leader and any existing bot party members.
            uint32 const leaseDur = ComputeLeaseDurationSec(now, camp.expiresAt, sPlayerbotAIConfig.capitalDungeonLfmRecruitTimeoutSec);
            AcquireDungeonLease(leader, leaseDur, camp.mapId);
            if (Group* leaderGrp = leader->GetGroup())
            {
                for (auto const& slot : leaderGrp->GetMemberSlots())
                {
                    if (slot.guid == leader->GetObjectGuid())
                        continue;
                    if (Player* m = sObjectMgr.GetPlayer(slot.guid))
                        AcquireDungeonLease(m, leaseDur, camp.mapId);
                }
            }

            sLog.outDetail("CapitalDungeonLfm: Seeded campaign #%u (%s) <%s> (lvl %u, %s zone %u) for %s (%u-%u)",
                camp.id, team == ALLIANCE ? "A" : "H", leader->GetName(), leaderLvl,
                leaderInCapital ? "capital" : "overworld", leaderZone,
                camp.displayName.c_str(), camp.minLevel, camp.maxLevel);
            return;
        }
    };

    if (needAlliance)
        seedForTeam(ALLIANCE, allianceLeaders);
    if (needHorde)
        seedForTeam(HORDE, hordeLeaders);
}

void CapitalDungeonLfmMgr::BroadcastPendingAds(time_t now)
{
    uint32 const minGlobalSec = sPlayerbotAIConfig.capitalDungeonLfmBroadcastMinSec;
    uint32 const perCampSec = sPlayerbotAIConfig.capitalDungeonLfmCampaignAdSec;

    struct PendingAd
    {
        uint32 campaignId;
        Team team;
        ObjectGuid leaderGuid;
        std::string shortName;
        std::string displayName;
        uint8 minLevel;
        uint8 maxLevel;
        uint8 channelCycle;
    };

    std::vector<PendingAd> adsToSend;

    {
        std::lock_guard<std::mutex> guard(m_mutex);
        for (Team team : { ALLIANCE, HORDE })
        {
            if (now - m_lastFactionBroadcast[team] < static_cast<time_t>(minGlobalSec))
                continue;

            CapitalLfmCampaign* best = nullptr;
            for (auto& [id, camp] : m_campaigns)
            {
                if (camp.team != team)
                    continue;
                if (camp.state != CapitalLfmState::Recruiting &&
                    !(camp.state == CapitalLfmState::HumanLeading && camp.autoFillEnabled))
                    continue;

                if (camp.lastBroadcastAt != 0 && (now - camp.lastBroadcastAt) < static_cast<time_t>(perCampSec))
                    continue;

                if (!best || camp.lastBroadcastAt < best->lastBroadcastAt)
                    best = &camp;
            }

            if (best)
            {
                best->lastBroadcastAt = now;
                uint8 cycle = best->channelCycle;
                best->channelCycle = static_cast<uint8>((best->channelCycle + 1) % 3);
                m_lastFactionBroadcast[team] = now;
                adsToSend.push_back({ best->id, team, best->leaderGuid, best->shortName, best->displayName, best->minLevel, best->maxLevel, cycle });
            }
        }
    }

    for (auto const& ad : adsToSend)
    {
        Player* bot = sObjectMgr.GetPlayer(ad.leaderGuid);
        if (!bot || !bot->IsInWorld())
            continue;

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai)
            continue;

        // Overworld recruiters (e.g. Westfall/Barrens) advertise in /4 LookingForGroup and /1 General - <Zone>.
        bool const inCapital = ai->IsInCapitalCity();
        if (!inCapital && (!bot->GetMap() || bot->GetMap()->IsDungeon() || bot->GetMap()->IsBattleGround()))
            continue;

        Group* group = bot->GetGroup();
        GroupRoleCounts counts = InspectRoleCounts(bot, group, ad.minLevel < 50);
        if (counts.members >= 5)
            continue;

        uint32 spotsLeft = 5 - counts.members;
        std::string needed = FormatNeededRoles(counts);

        std::ostringstream msg;
        switch (urand(0, 3))
        {
            case 0:
                msg << "LFM " << ad.displayName << " (" << counts.members << "/5, lvl " << uint32(ad.minLevel) << "-" << uint32(ad.maxLevel)
                    << ") - need " << needed << "! Whisper 'lfm join' for inv.";
                break;
            case 1:
                msg << "LF" << spotsLeft << "M " << ad.shortName << " - need " << needed
                    << " (" << uint32(ad.minLevel) << "-" << uint32(ad.maxLevel) << "). PST 'lfm join'!";
                break;
            case 2:
                msg << "Putting together a " << ad.displayName << " run (" << counts.members << "/5), looking for "
                    << needed << ". /w me 'lfm join' to come!";
                break;
            default:
                msg << "LF" << spotsLeft << "M " << ad.displayName << " (" << needed
                    << ") - heading out soon! Whisper 'lfm join'.";
                break;
        }

        EnsureCapitalChannels(bot);

        bool sent = false;
        if (!inCapital)
        {
            // No Trade chat outside capitals: alternate LFG <-> zone General.
            if (ad.channelCycle % 2 == 0)
            {
                sent = ai->SayToLFG(msg.str());
                if (!sent)
                    sent = ai->SayToGeneral(msg.str());
            }
            else
            {
                sent = ai->SayToGeneral(msg.str());
                if (!sent)
                    sent = ai->SayToLFG(msg.str());
            }
        }
        else switch (ad.channelCycle)
        {
            case 0:
                sent = ai->SayToLFG(msg.str());
                if (!sent)
                    sent = ai->SayToTrade(msg.str());
                if (!sent)
                    sent = ai->SayToGeneral(msg.str());
                break;
            case 1:
                sent = ai->SayToTrade(msg.str());
                if (!sent)
                    sent = ai->SayToLFG(msg.str());
                if (!sent)
                    sent = ai->SayToGeneral(msg.str());
                break;
            default:
                sent = ai->SayToGeneral(msg.str());
                if (!sent)
                    sent = ai->SayToTrade(msg.str());
                if (!sent)
                    sent = ai->SayToLFG(msg.str());
                break;
        }

        // Occasional local city /say if a real player is right next to the recruiter.
        if (sent && urand(1, 100) <= 20 && ai->HasPlayerNearby(sWorld.getConfig(CONFIG_FLOAT_LISTEN_RANGE_SAY)))
            ai->Say(msg.str());

        // Cross-post to /g when the recruiter's guild has an online real player.
        if (sent && bot->GetGuildId() && PlayerbotAI::GuildHasOnlineRealPlayer(bot->GetGuildId()) && (ad.channelCycle % 2 == 0))
            ai->SayToGuild(msg.str());
    }
}

void CapitalDungeonLfmMgr::WhisperEligibleHumansInCapitals(time_t now)
{
    auto const& humanPlayers = sRandomPlayerbotMgr.GetPlayers();
    if (humanPlayers.empty())
        return;

    struct HumanWhisperJob
    {
        ObjectGuid botGuid;
        ObjectGuid humanGuid;
        std::string humanName;
        std::string text;
    };

    std::vector<HumanWhisperJob> jobs;

    for (auto const& [guidLow, human] : humanPlayers)
    {
        if (!human || !human->IsInWorld() || !human->IsAlive() || human->IsDead())
            continue;

        if (human->GetGroup() || human->GetGroupInvite())
            continue;

        if (human->isDND() || human->isAFK() || human->InBattleGround() || human->InBattleGroundQueue() || human->IsTaxiFlying())
            continue;

        if (!IsPlayerInCapitalCity(human))
            continue;

        uint32 const hGuidLow = human->GetGUIDLow();
        uint32 const hLevel = human->GetLevel();
        Team const hTeam = human->GetTeam();

        std::lock_guard<std::mutex> guard(m_mutex);

        auto cdIt = m_humanAskCooldownUntil.find(hGuidLow);
        if (cdIt != m_humanAskCooldownUntil.end() && cdIt->second > now)
            continue;

        auto offerIt = m_pendingHumanOffers.find(hGuidLow);
        if (offerIt != m_pendingHumanOffers.end() && offerIt->second.expiresAt > now)
            continue;

        CapitalLfmCampaign* bestCamp = nullptr;
        uint32 bestMembers = 0;
        bool bestSameGuild = false;
        GroupRoleCounts bestCounts;
        uint32 const hGuildId = human->GetGuildId();

        for (auto& [id, camp] : m_campaigns)
        {
            if (camp.team != hTeam || camp.state != CapitalLfmState::Recruiting)
                continue;

            if (!camp.humanLeaderGuid.IsEmpty())
                continue;

            if (hLevel < camp.minLevel || hLevel > camp.maxLevel)
                continue;

            Player* bot = sObjectMgr.GetPlayer(camp.leaderGuid);
            if (!bot || !bot->IsInWorld() || !bot->GetPlayerbotAI() || !bot->GetPlayerbotAI()->IsInCapitalCity())
                continue;

            Group* grp = bot->GetGroup();
            bool const allowFlex = (camp.minLevel < 50);
            GroupRoleCounts counts = InspectRoleCounts(bot, grp, allowFlex);
            if (counts.members >= 5 || counts.hasHuman)
                continue;

            if (!PlayerFitsNeededRole(human, counts, allowFlex))
                continue;

            bool const sameGuild = (hGuildId != 0 && bot->GetGuildId() == hGuildId);

            // Strongly prefer same-guild runs, then groups closer to full (3/5 or 4/5).
            if (!bestCamp || (sameGuild && !bestSameGuild) || (sameGuild == bestSameGuild && counts.members > bestMembers))
            {
                bestCamp = &camp;
                bestMembers = counts.members;
                bestSameGuild = sameGuild;
                bestCounts = counts;
            }
        }

        if (!bestCamp)
            continue;

        PendingHumanOffer offer;
        offer.campaignId = bestCamp->id;
        offer.leaderBotGuid = bestCamp->leaderGuid;
        offer.expiresAt = now + 90;
        m_pendingHumanOffers[hGuidLow] = offer;
        m_humanAskCooldownUntil[hGuidLow] = now + sPlayerbotAIConfig.capitalDungeonLfmPlayerAskCooldown;
        bestCamp->humanHoldUntil = std::max<time_t>(bestCamp->humanHoldUntil, now + 60);

        std::ostringstream oss;
        if (bestSameGuild)
        {
            oss << "Hey " << human->GetName() << ", a few of us from the guild are putting together a " << bestCamp->displayName
                << " run (" << bestCounts.members << "/5) and still need " << FormatClassRoleHint(human)
                << ". Want in? Reply 'lfm join' (or 'lfm pass') and I'll pass you lead!";
        }
        else
        {
            oss << "Hey " << human->GetName() << ", we're putting together a " << bestCamp->displayName
                << " run (" << bestCounts.members << "/5) and still need " << FormatClassRoleHint(human)
                << ". Want in? Reply 'lfm join' (or 'lfm pass') and I'll pass you lead!";
        }

        jobs.push_back({ bestCamp->leaderGuid, human->GetObjectGuid(), human->GetName(), oss.str() });
    }

    for (auto const& job : jobs)
    {
        Player* bot = sObjectMgr.GetPlayer(job.botGuid);
        if (!bot || !bot->IsInWorld())
            continue;

        if (PlayerbotAI* ai = bot->GetPlayerbotAI())
            ai->Whisper(job.text, job.humanName);
    }
}

void CapitalDungeonLfmMgr::RecruitCapitalBots(time_t now)
{
    struct RecruitSlot
    {
        uint32 campaignId;
        Team team;
        ObjectGuid leaderBotGuid;
        ObjectGuid humanLeaderGuid;
        CapitalLfmState state;
        uint8 minLevel;
        uint8 maxLevel;
        uint32 targetSize;
        time_t createdAt;
        time_t expiresAt;
        uint32 mapId;
        uint32 hostZoneId;
    };

    std::vector<RecruitSlot> needRecruits;
    std::unordered_set<uint32> reservedBotGuids;

    {
        std::lock_guard<std::mutex> guard(m_mutex);
        for (auto& [id, camp] : m_campaigns)
        {
            reservedBotGuids.insert(camp.leaderGuid.GetCounter());

            if (camp.state == CapitalLfmState::Dispatched)
                continue;
            if (camp.state == CapitalLfmState::HumanLeading && !camp.autoFillEnabled)
                continue;
            if ((now - camp.lastBotRecruitAt) < 10)
                continue;

            uint32 targetSize = (camp.state == CapitalLfmState::Recruiting && now < camp.humanHoldUntil) ? 4u : 5u;
            ClassicDungeonSpec const* spec = FindDungeonByMapId(camp.mapId);
            needRecruits.push_back({ camp.id, camp.team, camp.leaderGuid, camp.humanLeaderGuid, camp.state, camp.minLevel, camp.maxLevel, targetSize, camp.createdAt, camp.expiresAt,
                camp.mapId, spec ? spec->hostZoneId : 0u });
        }
    }

    if (needRecruits.empty())
        return;

    // Collect solo eligible bots once per pass: capital cities AND same-continent overworld leveling zones.
    std::vector<Player*> soloAlliance;
    std::vector<Player*> soloHorde;

    sRandomPlayerbotMgr.ForEachPlayerbot([&](Player* bot)
    {
        if (!IsEligibleOverworldLfmBotBase(bot))
            return;

        if (bot->GetGroup() || bot->GetGroupInvite())
            return;

        if (reservedBotGuids.count(bot->GetGUIDLow()))
            return;

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai)
            return;

        // Never poach a bot already holding an equal-or-higher GoalLease or committed to another dungeon/raid (called outside m_mutex).
        if (!ai->CanAcquireGoalLease(GoalTier::DungeonOrRaid, GoalKind::DungeonLfm))
            return;

        if (HasActiveDungeonCommitment(bot) ||
            sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
            return;

        if (bot->GetTeam() == ALLIANCE)
            soloAlliance.push_back(bot);
        else if (bot->GetTeam() == HORDE)
            soloHorde.push_back(bot);
    });

    std::unordered_set<uint32> invitedThisTick;

    for (auto const& slot : needRecruits)
    {
        Player* recruiterBot = sObjectMgr.GetPlayer(slot.leaderBotGuid);
        if (!recruiterBot || !recruiterBot->IsInWorld())
            continue;

        Player* actualInviter = recruiterBot;
        if (slot.state == CapitalLfmState::HumanLeading)
        {
            actualInviter = sObjectMgr.GetPlayer(slot.humanLeaderGuid);
            if (!actualInviter || !actualInviter->IsInWorld() || !actualInviter->GetGroup())
                continue;
            if (!actualInviter->GetGroup()->IsLeader(actualInviter->GetObjectGuid()))
                continue;
        }

        Group* group = actualInviter->GetGroup();
        bool const allowFlexTank = (slot.minLevel < 50);
        GroupRoleCounts counts = InspectRoleCounts(actualInviter, group, allowFlexTank);
        if (counts.members >= slot.targetSize)
            continue;

        auto& pool = (slot.team == ALLIANCE) ? soloAlliance : soloHorde;
        Player* bestSameCont = nullptr;
        int bestSameContScore = -1;
        Player* bestCrossCont = nullptr;
        int bestCrossContScore = -1;

        uint32 const inviterZone = actualInviter->GetZoneId();
        uint32 const inviterMap = actualInviter->GetMapId();
        bool const inviterInCapital = IsPlayerInCapitalCity(actualInviter);
        time_t const campaignAge = now - slot.createdAt;
        bool const isLowExteriorBotCampaign = (slot.state != CapitalLfmState::HumanLeading &&
            slot.minLevel < 30 && slot.mapId != 389 && slot.mapId != 34);
        // Radius ramp: 0-60s near (<=3200y), 60-150s wide (<=5500y), >=150s any same-continent candidate
        // (capped at LFM_WIDE_RADIUS for <30 exterior bot campaigns so Silverpine/Westfall never cross-recruit).
        float const sameContRadius = (campaignAge >= 150)
            ? (isLowExteriorBotCampaign ? LFM_WIDE_RADIUS : -1.0f)
            : (campaignAge >= 60 ? LFM_WIDE_RADIUS : LFM_NEAR_RADIUS);
        bool const allowCrossContinentAge = campaignAge >= 150;

        uint32 const inviterGuildId = actualInviter->GetGuildId();

        for (Player* candidate : pool)
        {
            if (!candidate || candidate == actualInviter || candidate == recruiterBot)
                continue;

            if (invitedThisTick.count(candidate->GetGUIDLow()))
                continue;

            if (candidate->GetGroup() || candidate->GetGroupInvite())
                continue;

            uint32 lvl = candidate->GetLevel();
            if (lvl < slot.minLevel || lvl > slot.maxLevel)
                continue;

            bool const sameGuild = (inviterGuildId != 0 && candidate->GetGuildId() == inviterGuildId);
            bool const sameContinent = (candidate->GetMapId() == inviterMap);
            bool const candInCapital = IsPlayerInCapitalCity(candidate);
            uint32 const candZone = candidate->GetZoneId();
            float const distToInviter = sameContinent ? candidate->GetDistance(actualInviter, false) : 99999.0f;

            if (sameContinent)
            {
                bool const inLocalZone = (slot.hostZoneId && candZone == slot.hostZoneId) || candZone == inviterZone;
                if (isLowExteriorBotCampaign && !inLocalZone && distToInviter > LFM_WIDE_RADIUS)
                    continue;
                bool const nearby = inLocalZone || distToInviter <= LFM_NEAR_RADIUS ||
                    (!isLowExteriorBotCampaign && (sameGuild || candInCapital));
                if (!nearby && sameContRadius > 0.0f && distToInviter > sameContRadius)
                    continue;
            }
            else
            {
                // Cross-continent fallback only late, and only for level 30+ dungeons (SM/RFK/mid/endgame/BRM).
                // Keep < 30 dungeons (RFC, DM, WC, SFK, Stockade, BFD, Gnomer) strictly same-continent so
                // capital recruits never pile up at zeppelin towers/docks waiting 15m for a low-level run.
                if (!allowCrossContinentAge)
                    continue;
                if (slot.minLevel < 30)
                    continue;
            }

            if (slot.state == CapitalLfmState::HumanLeading)
            {
                PlayerbotAI* candAi = candidate->GetPlayerbotAI();
                if (!candAi || !candAi->GetSecurity()->CheckLevelFor(PlayerbotSecurityLevel::PLAYERBOT_SECURITY_INVITE, false, actualInviter))
                    continue;
            }

            if (!PlayerFitsNeededRole(candidate, counts, allowFlexTank))
                continue;

            bool isDedicatedTank = PlayerbotAI::IsTank(candidate, false);
            bool isFlexTank = !isDedicatedTank && CanActAsDungeonTank(candidate, allowFlexTank);
            bool isDedicatedHeal = PlayerbotAI::IsHeal(candidate, false);
            bool isFlexHeal = !isDedicatedHeal && CanActAsDungeonHealer(candidate, allowFlexTank);

            int score = 0;
            if (!counts.hasTank && isDedicatedTank)
                score = 110;
            else if (!counts.hasHealer && isDedicatedHeal)
                score = 105;
            else if (!counts.hasTank && isFlexTank)
                score = 95;
            else if (!counts.hasHealer && isFlexHeal)
                score = 85;
            else if (!isDedicatedTank && !isFlexTank && !isDedicatedHeal && !isFlexHeal)
                score = 60;
            else
                score = 25;

            if (sameGuild)
            {
                score += 40;
                uint32 guildEventMapId = 0;
                if (sAutonomousGuildMgr.HasActiveGuildDungeonEvent(inviterGuildId, guildEventMapId) &&
                    guildEventMapId == slot.mapId)
                    score += 30;
            }

            // Social-aware recruiting: favor known friends/dungeon buddies and PvE dungeon rats.
            int16 const affinity = sBotSocialMgr.GetAffinity(actualInviter->GetGUIDLow(), candidate->GetGUIDLow());
            score += std::clamp<int>(static_cast<int>(affinity) / 2, -20, 35);
            if (sBotSocialMgr.GetPlaystyleFlags(candidate->GetGUIDLow()) & PlaystyleFlag::PvE_DungeonRat)
                score += 15;

            if (PlayerbotAI* candAi = candidate->GetPlayerbotAI())
            {
                if (candAi->GetGrouperType() == GrouperType::SOLO)
                    score -= 20;
            }

            if (slot.hostZoneId && candZone == slot.hostZoneId)
                score += 80; // already right outside the dungeon
            else if (candZone == inviterZone)
                score += 60;
            else if (sameContinent && distToInviter <= LFM_NEAR_RADIUS)
                score += 45;
            else if (sameContinent && candInCapital)
                score += 25;
            else if (sameContinent)
                score += 15;

            if (sameContinent)
            {
                if (!bestSameCont || score > bestSameContScore)
                {
                    bestSameCont = candidate;
                    bestSameContScore = score;
                }
            }
            else
            {
                if (!bestCrossCont || score > bestCrossContScore)
                {
                    bestCrossCont = candidate;
                    bestCrossContScore = score;
                }
            }
        }

        Player* bestCandidate = bestSameCont ? bestSameCont : bestCrossCont;
        if (!bestCandidate)
            continue;

        if (SendGroupInvite(actualInviter, bestCandidate))
        {
            invitedThisTick.insert(bestCandidate->GetGUIDLow());
            if (slot.state == CapitalLfmState::Recruiting)
            {
                AcquireDungeonLease(bestCandidate,
                    ComputeLeaseDurationSec(now, slot.expiresAt, sPlayerbotAIConfig.capitalDungeonLfmRecruitTimeoutSec),
                    slot.mapId);
            }
            std::lock_guard<std::mutex> guard(m_mutex);
            auto it = m_campaigns.find(slot.campaignId);
            if (it != m_campaigns.end())
            {
                it->second.lastBotRecruitAt = now;
                if (Group* inviterGrp = actualInviter->GetGroup())
                    it->second.groupId = inviterGrp->GetId();
                if (slot.state == CapitalLfmState::Recruiting)
                    m_pendingInviteLeases[bestCandidate->GetGUIDLow()] = { slot.campaignId, now + 35 };
            }
        }
    }
}

void CapitalDungeonLfmMgr::DispatchReadySquads(time_t now)
{
    struct DispatchedSquadInfo
    {
        uint32 campId;
        ObjectGuid leaderGuid;
        uint32 mapId;
        time_t expiresAt;
        uint8 minLevel;
        std::string displayName;
    };

    std::vector<ObjectGuid> membersToDequeueBg;
    std::vector<DispatchedSquadInfo> dispatchedSquads;
    std::vector<ObjectGuid> timedOutPartialLeaders;
    std::vector<ObjectGuid> leasesToRelease;
    std::vector<uint32> releaseGroupIds;

    {
        std::lock_guard<std::mutex> guard(m_mutex);

        auto releaseCampLeases = [&](CapitalLfmCampaign const& camp, Group* grp)
        {
            leasesToRelease.push_back(camp.leaderGuid);
            if (grp)
            {
                for (auto const& slot : grp->GetMemberSlots())
                    leasesToRelease.push_back(slot.guid);
            }
            else if (camp.groupId != 0)
            {
                releaseGroupIds.push_back(camp.groupId);
            }
            for (auto pIt = m_pendingInviteLeases.begin(); pIt != m_pendingInviteLeases.end();)
            {
                if (pIt->second.campaignId == camp.id)
                {
                    leasesToRelease.push_back(ObjectGuid(HIGHGUID_PLAYER, pIt->first));
                    pIt = m_pendingInviteLeases.erase(pIt);
                }
                else
                    ++pIt;
            }
        };

        for (auto it = m_campaigns.begin(); it != m_campaigns.end();)
        {
            CapitalLfmCampaign& camp = it->second;
            if (camp.state != CapitalLfmState::Recruiting)
            {
                ++it;
                continue;
            }

            if (!camp.humanLeaderGuid.IsEmpty())
            {
                ++it;
                continue;
            }

            Player* leader = sObjectMgr.GetPlayer(camp.leaderGuid);
            if (!leader || !leader->IsInWorld())
            {
                releaseCampLeases(camp, nullptr);
                it = m_campaigns.erase(it);
                continue;
            }

            Group* group = leader->GetGroup();
            GroupRoleCounts counts = InspectRoleCounts(leader, group, camp.minLevel < 50);
            if (counts.hasHuman)
            {
                ++it;
                continue;
            }

            bool fullReady = (group && counts.members >= 5 && counts.hasTank && counts.hasHealer);
            bool timeoutReady = (group && now >= camp.expiresAt && counts.members >= 4 && counts.hasTank && counts.hasHealer);

            if (fullReady || timeoutReady)
            {
                time_t orderExpire = now + sPlayerbotAIConfig.capitalDungeonLfmOrderDurationSec;
                CapitalDungeonOrder order{ camp.mapId, camp.wingId, group->GetId(), camp.displayName, orderExpire };
                m_dungeonOrders[camp.leaderGuid.GetCounter()] = order;
                for (auto const& slot : group->GetMemberSlots())
                {
                    m_dungeonOrders[slot.guid.GetCounter()] = order;
                    membersToDequeueBg.push_back(slot.guid);
                }

                uint8 rallySpotIdx = 0;
                WorldPosition rallyPos = SelectExteriorRallyPoint(camp.mapId, camp.team, group->GetId(), &rallySpotIdx);
                if (rallyPos)
                {
                    m_groupRallyStates[group->GetId()] = ExteriorRallyState{ camp.mapId, group->GetId(), rallySpotIdx, rallyPos, 0, false };
                }

                camp.groupId = group->GetId();
                camp.state = CapitalLfmState::Dispatched;
                camp.dispatchedAt = now;
                camp.expiresAt = orderExpire;
                dispatchedSquads.push_back({ camp.id, camp.leaderGuid, camp.mapId, orderExpire, camp.minLevel, camp.displayName });

                sLog.outDetail("CapitalDungeonLfm: Dispatched bot squad #%u <%s> (%u/5, T:%u H:%u, %s) to %s (map %u, rally #%u at %.1f, %.1f, %.1f)",
                    camp.id, leader->GetName(), counts.members,
                    counts.hasTank ? 1u : 0u, counts.hasHealer ? 1u : 0u,
                    camp.team == ALLIANCE ? "A" : "H",
                    camp.displayName.c_str(), camp.mapId, uint32(rallySpotIdx),
                    rallyPos.getX(), rallyPos.getY(), rallyPos.getZ());
                ++it;
                continue;
            }

            // Timed out without reaching a viable 4-5 man squad -> cooldown leader/group and clean up partial party.
            if (now >= camp.expiresAt)
            {
                m_leaderDispatchCooldownUntil[camp.leaderGuid.GetCounter()] = now + 900;
                if (camp.groupId)
                    m_groupDispatchCooldownUntil[camp.groupId] = now + 900;
                if (group && !counts.hasHuman && counts.members < 4)
                    timedOutPartialLeaders.push_back(camp.leaderGuid);

                releaseCampLeases(camp, group);
                it = m_campaigns.erase(it);
                continue;
            }

            ++it;
        }
    }

    for (uint32 grpId : releaseGroupIds)
    {
        if (Group* grp = sObjectMgr.GetGroupById(grpId))
        {
            for (auto const& slot : grp->GetMemberSlots())
                leasesToRelease.push_back(slot.guid);
        }
    }
    ReleaseDungeonLeases(leasesToRelease);

    for (ObjectGuid const& leaderGuid : timedOutPartialLeaders)
    {
        Player* timedOutLeader = sObjectMgr.GetPlayer(leaderGuid);
        if (!timedOutLeader || !timedOutLeader->IsInWorld())
            continue;

        Group* grp = timedOutLeader->GetGroup();
        if (!grp || grp->IsRaidGroup() || grp->GetMembersCount() >= 4 || !grp->IsLeader(leaderGuid))
            continue;

        bool safeToDisband = true;
        std::vector<Player*> formerMembers;
        for (auto const& slot : grp->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m)
                continue;
            if (m->isRealPlayer() || m->InBattleGround() || (m->GetMap() && m->GetMap()->IsDungeon()))
            {
                safeToDisband = false;
                break;
            }
            if (PlayerbotAI* mAi = m->GetPlayerbotAI())
            {
                if (mAi->HasRealPlayerMaster())
                {
                    safeToDisband = false;
                    break;
                }
            }
            formerMembers.push_back(m);
        }

        if (!safeToDisband)
            continue;

        grp->Disband(true);
        sObjectMgr.RemoveGroup(grp);
        delete grp;

        for (Player* m : formerMembers)
        {
            if (PlayerbotAI* mAi = m->GetPlayerbotAI())
            {
                mAi->ReleaseGoalLeaseByKind(GoalKind::DungeonLfm);
                mAi->SetMaster(nullptr);
                mAi->ResetStrategies();
                mAi->Reset();
            }
        }
    }

    for (ObjectGuid const& guid : membersToDequeueBg)
    {
        if (Player* member = sObjectMgr.GetPlayer(guid))
            LeaveBattlegroundQueueIfQueued(member);
    }

    for (auto const& info : dispatchedSquads)
    {
        Player* oldLeader = sObjectMgr.GetPlayer(info.leaderGuid);
        if (!oldLeader || !oldLeader->IsInWorld())
            continue;

        Group* group = oldLeader->GetGroup();
        if (!group)
            continue;

        Player* newLeader = PromoteTankLeaderIfBotOnly(group, oldLeader, info.minLevel);
        if (newLeader && newLeader != oldLeader)
        {
            {
                std::lock_guard<std::mutex> guard(m_mutex);
                auto it = m_campaigns.find(info.campId);
                if (it != m_campaigns.end())
                    it->second.leaderGuid = newLeader->GetObjectGuid();
            }

            sLog.outDetail("CapitalDungeonLfm: Promoted tank <%s> to lead %s squad #%u (was <%s>)",
                newLeader->GetName(), info.displayName.c_str(), info.campId, oldLeader->GetName());
        }

        Player* effectiveLeader = (newLeader ? newLeader : oldLeader);
        EnsureDungeonHealerIfBotOnly(group, effectiveLeader, info.minLevel);
        NormalizeDungeonSquadFollowers(group, effectiveLeader);

        uint32 const leaseDur = ComputeLeaseDurationSec(now, info.expiresAt, sPlayerbotAIConfig.capitalDungeonLfmOrderDurationSec);
        for (auto const& slot : group->GetMemberSlots())
        {
            if (Player* member = sObjectMgr.GetPlayer(slot.guid))
                AcquireDungeonLease(member, leaseDur, info.mapId);
        }
    }
}

void CapitalDungeonLfmMgr::DispatchPreformedCapitalSquads(time_t now)
{
    if (!sPlayerbotAIConfig.capitalDungeonLfmDispatchFullParties)
        return;

    uint32 const maxPerDungeon = std::max<uint32>(1, sPlayerbotAIConfig.capitalDungeonLfmMaxPerDungeon);
    uint32 const levelGrace = sPlayerbotAIConfig.capitalDungeonLfmPreformedLevelGrace;

    bool allowAlliance = (now - m_lastPreformedDispatch[ALLIANCE]) >= 30;
    bool allowHorde = (now - m_lastPreformedDispatch[HORDE]) >= 30;
    if (!allowAlliance && !allowHorde)
        return;

    std::unordered_set<uint32> busyLeaderGuids;
    std::unordered_set<uint32> busyGroupIds;
    std::map<std::tuple<Team, uint32, uint8>, std::unordered_set<uint32>> activeRunGroupsByDungeon;

    {
        std::lock_guard<std::mutex> guard(m_mutex);
        for (auto const& [id, camp] : m_campaigns)
        {
            busyLeaderGuids.insert(camp.leaderGuid.GetCounter());
            if (camp.groupId)
                busyGroupIds.insert(camp.groupId);
            if (camp.state == CapitalLfmState::Dispatched && camp.groupId)
                activeRunGroupsByDungeon[{ camp.team, camp.mapId, camp.wingId }].insert(camp.groupId);
        }
        for (auto const& [guidLow, order] : m_dungeonOrders)
        {
            if (order.expiresAt <= now)
                continue;
            busyLeaderGuids.insert(guidLow);
            if (order.groupId)
            {
                busyGroupIds.insert(order.groupId);
                if (Player* p = sObjectMgr.GetPlayer(ObjectGuid(HIGHGUID_PLAYER, guidLow)))
                    activeRunGroupsByDungeon[{ p->GetTeam(), order.mapId, order.wingId }].insert(order.groupId);
            }
        }
        for (auto const& [guidLow, until] : m_leaderDispatchCooldownUntil)
        {
            if (until > now)
                busyLeaderGuids.insert(guidLow);
        }
        for (auto const& [grpId, until] : m_groupDispatchCooldownUntil)
        {
            if (until > now)
                busyGroupIds.insert(grpId);
        }
    }

    std::vector<Player*> allianceLeaders;
    std::vector<Player*> hordeLeaders;
    std::unordered_set<uint32> capitalLeaderGuids;
    std::vector<std::pair<Group*, ObjectGuid>> stragglersToPrune;

    sRandomPlayerbotMgr.ForEachPlayerbot([&](Player* bot)
    {
        if (!IsEligibleOverworldLfmBotBase(bot) || bot->GetLevel() < 13)
            return;
        if (busyLeaderGuids.count(bot->GetGUIDLow()))
            return;
        Group* grp = bot->GetGroup();
        if (!grp || grp->IsRaidGroup() || grp->GetMembersCount() != 5 || !grp->IsLeader(bot->GetObjectGuid()))
            return;
        if (busyGroupIds.count(grp->GetId()))
            return;

        uint32 cohesiveReady = 0;
        ObjectGuid stragglerGuid;
        for (auto const& slot : grp->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m || m->isRealPlayer())
                return;
            if (PlayerbotAI* mAi = m->GetPlayerbotAI())
                if (mAi->HasRealPlayerMaster())
                    return;

            bool const isCohesive = m->IsInWorld() && m->IsAlive() && !m->IsDead() &&
                !m->IsBeingTeleported() && !m->InBattleGround() && !m->IsTaxiFlying() && !m->IsInCombat() &&
                m->GetMapId() == bot->GetMapId() && m->IsWithinDistInMap(bot, 600.0f) &&
                !m->HasAura(SPELL_ID_PASSIVE_RESURRECTION_SICKNESS) && HasGoodDurability(m) &&
                m->GetPlayerbotAI() && m->GetPlayerbotAI()->AllowActivity(TRAVEL_ACTIVITY) &&
                m->GetPlayerbotAI()->IsAmmoReadyForGroup(400u);
            if (isCohesive)
            {
                ++cohesiveReady;
                continue;
            }

            bool const isFarOrBgStraggler = !m->IsInWorld() || m->InBattleGround() ||
                m->GetMapId() != bot->GetMapId() || !m->IsWithinDistInMap(bot, 2500.0f);
            if (isFarOrBgStraggler && stragglerGuid.IsEmpty() && slot.guid != bot->GetObjectGuid())
                stragglerGuid = slot.guid;
            else
                return;
        }

        if (cohesiveReady == 4 && !stragglerGuid.IsEmpty())
            stragglersToPrune.emplace_back(grp, stragglerGuid);
    });

    for (auto const& [grp, dropGuid] : stragglersToPrune)
    {
        if (grp && grp->IsMember(dropGuid) && grp->GetMembersCount() == 5)
            grp->RemoveMember(dropGuid, 0);
    }

    sRandomPlayerbotMgr.ForEachPlayerbot([&](Player* bot)
    {
        // Capital AND same-continent overworld bots (like real /4 LookingForGroup); capital leaders are preferred below.
        if (!IsEligibleOverworldLfmBotBase(bot))
            return;

        if (bot->GetLevel() < 13)
            return;

        Team const team = bot->GetTeam();
        if (team == ALLIANCE && !allowAlliance)
            return;
        if (team == HORDE && !allowHorde)
            return;

        if (busyLeaderGuids.count(bot->GetGUIDLow()))
            return;

        Group* grp = bot->GetGroup();
        if (!grp || grp->IsRaidGroup() || grp->GetMembersCount() < 4 || grp->GetMembersCount() > 5 || !grp->IsLeader(bot->GetObjectGuid()))
            return;

        if (busyGroupIds.count(grp->GetId()))
            return;

        GroupRoleCounts const counts = InspectRoleCounts(bot, grp, bot->GetLevel() <= 55);
        if (counts.members < 4 || counts.members > 5 || !counts.hasTank || !counts.hasHealer || counts.hasHuman)
            return;

        // Verify every member is online, alive, out of BG/combat, and has workable durability.
        for (auto const& slot : grp->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m || !m->IsInWorld() || !m->IsAlive() || m->IsDead() || m->isRealPlayer())
                return;
            if (m->IsBeingTeleported() || m->InBattleGround() || m->IsTaxiFlying() || m->IsInCombat())
                return;
            if (m->GetMapId() != bot->GetMapId() || !m->IsWithinDistInMap(bot, 600.0f))
                return;
            if (m->HasAura(SPELL_ID_PASSIVE_RESURRECTION_SICKNESS) || !HasGoodDurability(m))
                return;
            PlayerbotAI* mAi = m->GetPlayerbotAI();
            if (!mAi || mAi->HasRealPlayerMaster() || !mAi->AllowActivity(TRAVEL_ACTIVITY) || !mAi->IsAmmoReadyForGroup(400u))
                return;
            if (!mAi->CanAcquireGoalLease(GoalTier::DungeonOrRaid, GoalKind::DungeonLfm) ||
                sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(m))
                return;
        }

        if (team == ALLIANCE)
            allianceLeaders.push_back(bot);
        else if (team == HORDE)
            hordeLeaders.push_back(bot);

        if (bot->GetPlayerbotAI()->IsInCapitalCity())
            capitalLeaderGuids.insert(bot->GetGUIDLow());
    });

    auto dispatchOneForTeam = [&](Team team, std::vector<Player*>& candidates)
    {
        if (candidates.empty())
            return;

        std::mt19937 rng(static_cast<uint32>(urand(1, 0x7FFFFFFF)));
        std::shuffle(candidates.begin(), candidates.end(), rng);

        // Leader priority: 0 = overworld party already standing in the host zone of a level-matching same-continent
        // dungeon (e.g. 5/5 in Westfall -> DM, 5/5 in Barrens -> WC), 1 = capital party, 2 = other overworld party.
        auto leaderTier = [&](Player* p) -> uint32
        {
            uint32 const zone = p->GetZoneId();
            uint32 const lvl = p->GetLevel();
            for (auto const& spec : GetDungeonCatalog())
            {
                if (spec.hostZoneId == zone && spec.preferredMapId == p->GetMapId() &&
                    !IsCrossContinentLowLevelMismatch(team, p->GetMapId(), spec) &&
                    lvl >= spec.minLevel && lvl <= spec.maxLevel &&
                    (spec.teamMask == 0 || spec.teamMask == static_cast<uint32>(team)))
                    return 0;
            }
            return capitalLeaderGuids.count(p->GetGUIDLow()) ? 1u : 2u;
        };

        std::vector<std::pair<uint32, Player*>> tiered;
        tiered.reserve(candidates.size());
        for (Player* p : candidates)
            tiered.emplace_back(leaderTier(p), p);
        std::stable_sort(tiered.begin(), tiered.end(),
            [](auto const& a, auto const& b) { return a.first < b.first; });

        for (auto [tier, leader] : tiered)
        {
            Group* grp = leader->GetGroup();
            if (!grp || grp->GetMembersCount() < 4 || grp->GetMembersCount() > 5 || !grp->IsLeader(leader->GetObjectGuid()))
                continue;

            bool const leaderInCapital = capitalLeaderGuids.count(leader->GetGUIDLow()) != 0;
            uint32 const leaderLvl = leader->GetLevel();
            uint32 const leaderMap = leader->GetMapId();
            uint32 const leaderZone = leader->GetZoneId();
            std::vector<ClassicDungeonSpec const*> sameContHost;
            std::vector<ClassicDungeonSpec const*> sameContQuest;
            std::vector<ClassicDungeonSpec const*> sameContZero;
            std::vector<ClassicDungeonSpec const*> sameContUnder;
            std::vector<ClassicDungeonSpec const*> otherContQuest;
            std::vector<ClassicDungeonSpec const*> otherContZero;
            std::vector<ClassicDungeonSpec const*> otherContUnder;

            for (auto const& spec : GetDungeonCatalog())
            {
                if (spec.teamMask != 0 && spec.teamMask != static_cast<uint32>(team))
                    continue;

                if (IsCrossContinentLowLevelMismatch(team, leaderMap, spec))
                    continue;

                if (leaderLvl < spec.minLevel || leaderLvl > spec.maxLevel)
                    continue;

                if (spec.minLevel >= 50)
                {
                    GroupRoleCounts const strictCounts = InspectRoleCounts(leader, grp, false);
                    if (!strictCounts.hasTank || !strictCounts.hasHealer)
                        continue;
                }

                uint32 const curRuns = static_cast<uint32>(activeRunGroupsByDungeon[{ team, spec.mapId, spec.wingId }].size());
                if (curRuns >= maxPerDungeon)
                    continue;

                uint8 const minAllowed = (spec.minLevel > levelGrace)
                    ? static_cast<uint8>(spec.minLevel - levelGrace)
                    : 1u;
                uint8 const maxAllowed = static_cast<uint8>(std::min<uint32>(60u, uint32(spec.maxLevel) + 4u));

                bool membersEligible = true;
                uint32 inBracketCount = 0;
                for (auto const& slot : grp->GetMemberSlots())
                {
                    Player* m = sObjectMgr.GetPlayer(slot.guid);
                    if (!m)
                    {
                        membersEligible = false;
                        break;
                    }
                    uint32 const mLvl = m->GetLevel();
                    if (mLvl < minAllowed || mLvl > maxAllowed)
                    {
                        membersEligible = false;
                        break;
                    }
                    if (mLvl >= spec.minLevel && mLvl <= spec.maxLevel)
                        ++inBracketCount;
                }

                if (!membersEligible || inBracketCount < 3)
                    continue;

                // Overworld parties are never dispatched across the ocean.
                if (!leaderInCapital && spec.preferredMapId != leaderMap)
                    continue;

                bool const sameContinent = (spec.preferredMapId == UINT32_MAX || spec.preferredMapId == leaderMap);
                if (!leaderInCapital && leaderZone == spec.hostZoneId)
                    sameContHost.push_back(&spec);
                else if (BotHasIncompleteDungeonQuest(leader, spec.mapId))
                    (sameContinent ? sameContQuest : otherContQuest).push_back(&spec);
                else if (curRuns == 0)
                    (sameContinent ? sameContZero : otherContZero).push_back(&spec);
                else
                    (sameContinent ? sameContUnder : otherContUnder).push_back(&spec);
            }

            ClassicDungeonSpec const* chosen = nullptr;
            if (!sameContHost.empty())
                chosen = sameContHost[urand(0, static_cast<uint32>(sameContHost.size() - 1))];
            else if (!sameContQuest.empty())
                chosen = sameContQuest[urand(0, static_cast<uint32>(sameContQuest.size() - 1))];
            else if (!sameContZero.empty())
                chosen = sameContZero[urand(0, static_cast<uint32>(sameContZero.size() - 1))];
            else if (!sameContUnder.empty())
                chosen = sameContUnder[urand(0, static_cast<uint32>(sameContUnder.size() - 1))];
            else if (!otherContQuest.empty())
                chosen = otherContQuest[urand(0, static_cast<uint32>(otherContQuest.size() - 1))];
            else if (!otherContZero.empty())
                chosen = otherContZero[urand(0, static_cast<uint32>(otherContZero.size() - 1))];
            else if (!otherContUnder.empty())
                chosen = otherContUnder[urand(0, static_cast<uint32>(otherContUnder.size() - 1))];

            if (!chosen)
                continue;

            Player* promotedLeader = PromoteTankLeaderIfBotOnly(grp, leader, chosen->minLevel);
            if (promotedLeader && promotedLeader != leader)
            {
                sLog.outDetail("CapitalDungeonLfm: Promoted tank <%s> to lead pre-formed %s squad (was <%s>)",
                    promotedLeader->GetName(), chosen->displayName, leader->GetName());
                leader = promotedLeader;
            }

            EnsureDungeonHealerIfBotOnly(grp, leader, chosen->minLevel);
            NormalizeDungeonSquadFollowers(grp, leader);

            time_t const orderExpire = now + sPlayerbotAIConfig.capitalDungeonLfmOrderDurationSec;
            CapitalDungeonOrder order{ chosen->mapId, chosen->wingId, grp->GetId(), chosen->displayName, orderExpire };

            CapitalLfmCampaign camp;
            camp.team = team;
            camp.leaderGuid = leader->GetObjectGuid();
            camp.groupId = grp->GetId();
            camp.mapId = chosen->mapId;
            camp.wingId = chosen->wingId;
            camp.meetingStoneAreaId = chosen->meetingStoneAreaId;
            camp.minLevel = chosen->minLevel;
            camp.maxLevel = chosen->maxLevel;
            camp.shortName = chosen->shortName;
            camp.displayName = chosen->displayName;
            camp.state = CapitalLfmState::Dispatched;
            camp.createdAt = now;
            camp.dispatchedAt = now;
            camp.expiresAt = orderExpire;
            camp.lastBroadcastAt = now;
            camp.lastBotRecruitAt = now;
            camp.autoFillEnabled = false;

            std::vector<ObjectGuid> memberGuids;
            for (auto const& slot : grp->GetMemberSlots())
                memberGuids.push_back(slot.guid);

            uint8 rallySpotIdx = 0;
            WorldPosition rallyPos = SelectExteriorRallyPoint(chosen->mapId, team, grp->GetId(), &rallySpotIdx);

            {
                std::lock_guard<std::mutex> guard(m_mutex);
                camp.id = m_nextCampaignId++;
                m_campaigns[camp.id] = camp;
                for (ObjectGuid const& mGuid : memberGuids)
                    m_dungeonOrders[mGuid.GetCounter()] = order;
                if (rallyPos)
                    m_groupRallyStates[grp->GetId()] = ExteriorRallyState{ chosen->mapId, grp->GetId(), rallySpotIdx, rallyPos, 0, false };
                m_lastPreformedDispatch[team] = now;
            }

            uint32 const leaseDur = ComputeLeaseDurationSec(now, orderExpire, sPlayerbotAIConfig.capitalDungeonLfmOrderDurationSec);
            for (ObjectGuid const& mGuid : memberGuids)
            {
                if (Player* m = sObjectMgr.GetPlayer(mGuid))
                {
                    LeaveBattlegroundQueueIfQueued(m);
                    AcquireDungeonLease(m, leaseDur, chosen->mapId);
                }
            }

            sLog.outDetail("CapitalDungeonLfm: Dispatched pre-formed 5/5 squad #%u (%s) <%s> (lvl %u, grp %u, %s zone %u) to %s (map %u, rally #%u at %.1f, %.1f, %.1f)",
                camp.id, team == ALLIANCE ? "A" : "H", leader->GetName(), leaderLvl, grp->GetId(),
                leaderInCapital ? "capital" : "overworld", leaderZone,
                camp.displayName.c_str(), camp.mapId, uint32(rallySpotIdx),
                rallyPos.getX(), rallyPos.getY(), rallyPos.getZ());
            return;
        }
    };

    if (allowAlliance)
        dispatchOneForTeam(ALLIANCE, allianceLeaders);
    if (allowHorde)
        dispatchOneForTeam(HORDE, hordeLeaders);
}

bool CapitalDungeonLfmMgr::HandleLfmJoin(Player* bot, Player* requester)
{
    if (!bot || !requester || !bot->IsInWorld() || !requester->IsInWorld())
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    if (!sPlayerbotAIConfig.capitalDungeonLfmEnabled)
    {
        ai->Whisper("Capital dungeon LFM is currently disabled.", requester->GetName());
        return false;
    }

    if (requester->GetTeam() != bot->GetTeam())
        return false;

    if (requester->InBattleGround() || requester->InBattleGroundQueue() || requester->IsDead())
    {
        ai->Whisper("You need to be alive and out of battlegrounds to join a dungeon group.", requester->GetName());
        return false;
    }

    Group* reqGroup = requester->GetGroup();
    if (reqGroup && reqGroup != bot->GetGroup())
    {
        ai->Whisper("You're already in another group - leave it first and whisper 'lfm join' again!", requester->GetName());
        return false;
    }

    if (requester->GetGroupInvite())
    {
        ai->Whisper("You already have a pending group invite.", requester->GetName());
        return false;
    }

    time_t const now = time(nullptr);
    uint32 matchedCampId = 0;
    ObjectGuid recruiterGuid;
    std::string dungeonName;
    bool hadPendingOffer = false;

    {
        std::lock_guard<std::mutex> guard(m_mutex);

        // 1. Check direct campaign led by this bot (or same group).
        Group* botGroup = bot->GetGroup();
        for (auto const& [id, camp] : m_campaigns)
        {
            if (camp.state != CapitalLfmState::Recruiting)
                continue;

            if (camp.leaderGuid == bot->GetObjectGuid() || (botGroup && camp.groupId == botGroup->GetId()))
            {
                matchedCampId = id;
                recruiterGuid = camp.leaderGuid;
                dungeonName = camp.displayName;
                break;
            }
        }

        // 2. Check if this requester had an active direct whisper offer from this bot.
        auto offerIt = m_pendingHumanOffers.find(requester->GetGUIDLow());
        if (offerIt != m_pendingHumanOffers.end() && offerIt->second.expiresAt > now)
        {
            if (offerIt->second.leaderBotGuid == bot->GetObjectGuid() || offerIt->second.campaignId == matchedCampId)
            {
                hadPendingOffer = true;
                if (!matchedCampId && m_campaigns.count(offerIt->second.campaignId))
                {
                    auto const& c = m_campaigns[offerIt->second.campaignId];
                    if (c.state == CapitalLfmState::Recruiting)
                    {
                        matchedCampId = c.id;
                        recruiterGuid = c.leaderGuid;
                        dungeonName = c.displayName;
                    }
                }
            }
        }
    }

    if (!matchedCampId)
    {
        ai->Whisper("I'm not actively recruiting for a dungeon right now. Whisper 'lfm list' to see open runs!", requester->GetName());
        return false;
    }

    Player* recruiter = sObjectMgr.GetPlayer(recruiterGuid);
    if (!recruiter || !recruiter->IsInWorld())
    {
        ai->Whisper("That group just wrapped up - whisper 'lfm list' to see other active runs!", requester->GetName());
        return false;
    }

    Group* grp = recruiter->GetGroup();
    if (grp && grp->IsMember(requester->GetObjectGuid()))
    {
        ai->Whisper("You're already in our " + dungeonName + " group!", requester->GetName());
        return true;
    }

    if (grp && grp->IsFull())
    {
        // If we explicitly whispered this player and the bots filled the 5th slot right before they replied, make room.
        if (hadPendingOffer)
        {
            ObjectGuid dropGuid;
            for (auto const& slot : grp->GetMemberSlots())
            {
                if (slot.guid == recruiter->GetObjectGuid())
                    continue;
                Player* m = sObjectMgr.GetPlayer(slot.guid);
                if (!m || m->isRealPlayer())
                    continue;
                if (!PlayerbotAI::IsTank(m, false) && !PlayerbotAI::IsHeal(m, false))
                {
                    dropGuid = slot.guid;
                    break;
                }
                if (dropGuid.IsEmpty())
                    dropGuid = slot.guid;
            }
            if (!dropGuid.IsEmpty())
            {
                grp->RemoveMember(dropGuid, 0);
                {
                    std::lock_guard<std::mutex> guard(m_mutex);
                    RemoveOrderLocked(dropGuid.GetCounter());
                    m_pendingInviteLeases.erase(dropGuid.GetCounter());
                }
                ReleaseDungeonLeases({ dropGuid });
            }
        }

        if (grp->IsFull())
        {
            ai->Whisper("Sorry, our " + dungeonName + " group just filled 5/5! Whisper 'lfm list' to see other runs.", requester->GetName());
            return false;
        }
    }

    if (!SendGroupInvite(recruiter, requester))
    {
        ai->Whisper("Couldn't send the invite right now - make sure you aren't grouped and try 'lfm join' again.", requester->GetName());
        return false;
    }

    {
        std::lock_guard<std::mutex> guard(m_mutex);
        auto it = m_campaigns.find(matchedCampId);
        if (it != m_campaigns.end())
        {
            it->second.humanLeaderGuid = requester->GetObjectGuid();
            it->second.humanHoldUntil = std::max<time_t>(it->second.humanHoldUntil, now + 60);
        }
        m_pendingHumanOffers.erase(requester->GetGUIDLow());
    }

    if (PlayerbotAI* recAi = recruiter->GetPlayerbotAI())
        recAi->Whisper("Sending invite for " + dungeonName + "! I'll pass you party lead as soon as you accept.", requester->GetName());

    return true;
}

bool CapitalDungeonLfmMgr::HandleLfmPass(Player* bot, Player* requester)
{
    if (!bot || !requester)
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    time_t const now = time(nullptr);
    {
        std::lock_guard<std::mutex> guard(m_mutex);
        auto offerIt = m_pendingHumanOffers.find(requester->GetGUIDLow());
        if (offerIt != m_pendingHumanOffers.end())
        {
            auto campIt = m_campaigns.find(offerIt->second.campaignId);
            if (campIt != m_campaigns.end())
                campIt->second.humanHoldUntil = 0;
            m_pendingHumanOffers.erase(offerIt);
        }
        m_humanAskCooldownUntil[requester->GetGUIDLow()] = now + sPlayerbotAIConfig.capitalDungeonLfmPlayerDeclineCd;
    }

    ai->Whisper("No worries, I'll let you be for a while - good luck out there!", requester->GetName());
    return true;
}

bool CapitalDungeonLfmMgr::HandleLfmStatus(Player* bot, Player* requester)
{
    if (!bot || !requester)
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    if (!sPlayerbotAIConfig.capitalDungeonLfmEnabled)
    {
        ai->Whisper("Capital dungeon LFM is currently disabled.", requester->GetName());
        return true;
    }

    struct CampView
    {
        std::string leaderName;
        std::string displayName;
        uint8 minLevel;
        uint8 maxLevel;
        uint32 members;
        std::string needed;
        bool levelMatch;
        bool sameGuild;
    };

    std::vector<CampView> views;
    Team const team = requester->GetTeam();
    uint32 const reqLvl = requester->GetLevel();
    uint32 const reqGuildId = requester->GetGuildId();

    {
        std::lock_guard<std::mutex> guard(m_mutex);
        for (auto const& [id, camp] : m_campaigns)
        {
            if (camp.team != team || camp.state != CapitalLfmState::Recruiting)
                continue;

            Player* leader = sObjectMgr.GetPlayer(camp.leaderGuid);
            if (!leader || !leader->IsInWorld())
                continue;

            GroupRoleCounts counts = InspectRoleCounts(leader, leader->GetGroup(), camp.minLevel < 50);
            if (counts.members >= 5)
                continue;

            bool match = (reqLvl >= camp.minLevel && reqLvl <= camp.maxLevel);
            bool sameGuild = (reqGuildId != 0 && leader->GetGuildId() == reqGuildId);
            views.push_back({ leader->GetName(), camp.displayName, camp.minLevel, camp.maxLevel, counts.members, FormatNeededRoles(counts), match, sameGuild });
        }
    }

    if (views.empty())
    {
        ai->Whisper("No open dungeon LFM groups on our faction right now - check back in a minute!", requester->GetName());
        return true;
    }

    std::sort(views.begin(), views.end(), [](CampView const& a, CampView const& b)
    {
        if (a.sameGuild != b.sameGuild)
            return a.sameGuild > b.sameGuild;
        if (a.levelMatch != b.levelMatch)
            return a.levelMatch > b.levelMatch;
        if (a.members != b.members)
            return a.members > b.members;
        return a.minLevel < b.minLevel;
    });

    size_t const limit = std::min<size_t>(views.size(), 6);
    std::ostringstream header;
    header << "Active dungeon LFM runs (" << views.size() << " total, showing top " << limit << "):";
    ai->Whisper(header.str(), requester->GetName());

    for (size_t i = 0; i < limit; ++i)
    {
        auto const& v = views[i];
        std::ostringstream line;
        line << "  " << (v.sameGuild ? "[Guild] " : "") << "[" << v.displayName << " " << uint32(v.minLevel) << "-" << uint32(v.maxLevel) << "] "
             << v.members << "/5 (need " << v.needed << ") - /w " << v.leaderName << " lfm join";
        ai->Whisper(line.str(), requester->GetName());
    }

    return true;
}

bool CapitalDungeonLfmMgr::HandleLfmStop(Player* bot, Player* requester)
{
    if (!bot || !requester)
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    bool stopped = false;
    std::string dungeonName;

    {
        std::lock_guard<std::mutex> guard(m_mutex);
        Group* reqGroup = requester->GetGroup();
        for (auto& [id, camp] : m_campaigns)
        {
            if (camp.humanLeaderGuid == requester->GetObjectGuid() ||
                (reqGroup && camp.groupId == reqGroup->GetId() && reqGroup->IsLeader(requester->GetObjectGuid())))
            {
                camp.autoFillEnabled = false;
                dungeonName = camp.displayName;
                stopped = true;
            }
        }
    }

    if (stopped)
        ai->Whisper("Got it - stopped recruiting more bots for " + dungeonName + ".", requester->GetName());
    else
        ai->Whisper("No active LFM auto-fill running for your group.", requester->GetName());

    return stopped;
}
