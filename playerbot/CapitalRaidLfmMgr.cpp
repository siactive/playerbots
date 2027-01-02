#include "playerbot/playerbot.h"
#include "CapitalRaidLfmMgr.h"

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
#include "playerbot/strategy/generic/WorldBuffTravelStrategy.h"
#include "playerbot/strategy/values/LastMovementValue.h"
#include "playerbot/strategy/values/MaintenanceValues.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <sstream>
#include <unordered_set>

using namespace ai;

namespace
{
    constexpr uint32 ITEM_AQUAL_QUINTESSENCE   = 17333;
    constexpr uint32 ITEM_ETERNAL_QUINTESSENCE = 22754;

    bool HasGoodRaidDurability(Player const* player)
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

        return (totalCur * 100u / totalMax) > 60u;
    }

    bool IsEligibleRaidBotBase(Player* bot)
    {
        if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsDead())
            return false;

        if (bot->GetLevel() < DEFAULT_MAX_LEVEL)
            return false;

        if (bot->IsBeingTeleported() || bot->InBattleGround() || bot->InBattleGroundQueue())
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

        if (bot->GetMapId() != 0 && bot->GetMapId() != 1)
            return false;

        if (!HasGoodRaidDurability(bot))
            return false;

        if (!ai->IsAmmoReadyForGroup(400u))
            return false;

        return true;
    }

    std::string FormatClassRoleHint(Player* player)
    {
        if (PlayerbotAI::IsTank(player, false))
            return "a Tank";
        if (PlayerbotAI::IsHeal(player, false))
            return "a Healer";
        return "DPS";
    }

    uint32 CountWorldBuffsOnPlayer(Player* player)
    {
        if (!player)
            return 0;

        uint32 count = 0;
        if (player->HasAura(WorldBuffTravelSpells::SPELL_RALLYING_CRY))
            ++count;
        if (player->HasAura(WorldBuffTravelSpells::SPELL_SPIRIT_OF_ZANDALAR))
            ++count;
        if (player->HasAura(WorldBuffTravelSpells::SPELL_SONGFLOWER))
            ++count;
        if (HasAllDMTributeBuffs(player))
            ++count;
        if (player->GetTeam() == HORDE && player->HasAura(WorldBuffTravelSpells::SPELL_WARCHIEFS_BLESSING))
            ++count;
        return count;
    }

    void StripWorldBuffTravelAndClearForcedTarget(Player* member)
    {
        if (!member || !member->IsInWorld() || member->isRealPlayer())
            return;

        PlayerbotAI* mAi = member->GetPlayerbotAI();
        if (!mAi || mAi->HasRealPlayerMaster())
            return;

        if (mAi->HasStrategy("wbuff travel", BotState::BOT_STATE_NON_COMBAT))
            mAi->ChangeStrategy("-wbuff travel", BotState::BOT_STATE_NON_COMBAT);

        if (AiObjectContext* ctx = mAi->GetAiObjectContext())
        {
            ctx->GetValue<uint8>("world buff travel step")->Set(static_cast<uint8>(WorldBuffTravelStep::STEP_DONE));
            if (TravelTarget* tt = ctx->GetValue<TravelTarget*>("travel target")->Get())
            {
                tt->SetForced(false);
                sTravelMgr.SetNullTravelTarget(tt);
            }
            ctx->ClearValues("no active travel destinations");
        }
    }

    void EnsureBotMcQuintessence(Player* leader, uint32 mapId)
    {
        if (mapId != 409 || !leader || !leader->IsInWorld() || leader->isRealPlayer())
            return;

        PlayerbotAI* lAi = leader->GetPlayerbotAI();
        if (!lAi || lAi->HasRealPlayerMaster())
            return;

        if (!leader->HasItemCount(ITEM_ETERNAL_QUINTESSENCE, 1) &&
            !leader->HasItemCount(ITEM_AQUAL_QUINTESSENCE, 1))
        {
            leader->StoreNewItemInBestSlots(ITEM_ETERNAL_QUINTESSENCE, 1);
            sLog.outDetail("CapitalRaidLfm: Granted Eternal Quintessence (%u) to MC raid leader <%s>",
                ITEM_ETERNAL_QUINTESSENCE, leader->GetName());
        }
    }

    // WorldThread-only helper (must be called OUTSIDE m_mutex).
    // Promotes a Tank to raid leader for autonomous bot-only raids so a Tank leads pulls
    // and sets MainTank + Assistant roles on the raid frame.
    Player* PromoteRaidTankLeaderIfBotOnly(Group* group, Player* currentLeader)
    {
        if (!group || !currentLeader || !currentLeader->IsInWorld())
            return currentLeader;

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

        auto tankScore = [](Player const* p) -> uint32
        {
            uint32 score = p->GetLevel() * 10u;
            if (p->getClass() == CLASS_WARRIOR)
                score += 300;
            else if (p->getClass() == CLASS_DRUID)
                score += 200;
            else if (p->getClass() == CLASS_PALADIN)
                score += 100;
            return score;
        };

        Player* bestTank = nullptr;
        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m || !m->IsInWorld() || !m->IsAlive() || m->IsDead())
                continue;
            if (m->IsBeingTeleported() || m->InBattleGround() || m->IsTaxiFlying())
                continue;

            PlayerbotAI* mAi = m->GetPlayerbotAI();
            if (!mAi || !mAi->AllowActivity(TRAVEL_ACTIVITY))
                continue;
            if (!PlayerbotAI::IsTank(m, false))
                continue;

            if (!bestTank || tankScore(m) > tankScore(bestTank))
                bestTank = m;
        }

        if (!bestTank || bestTank == currentLeader)
            return currentLeader;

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
                    if (moveStrat != "follow" && moveStrat != "wander")
                        moveStrat = "follow";
                    mAi->ChangeStrategy("+" + moveStrat, BotState::BOT_STATE_NON_COMBAT);
                }
                mAi->ChangeStrategy("-lfg,-bg", BotState::BOT_STATE_NON_COMBAT);
            }
            mAi->Reset();
        }

        return bestTank;
    }

    void ConfigureRaidRolesAndFollowers(Group* group, Player* leader)
    {
        if (!group || !leader || !leader->IsInWorld())
            return;

        bool hasHumanOrAlt = false;
        ObjectGuid mainTankGuid;
        ObjectGuid assistantGuid;

        for (auto const& slot : group->GetMemberSlots())
        {
            Player* m = sObjectMgr.GetPlayer(slot.guid);
            if (!m)
                continue;
            if (m->isRealPlayer())
                hasHumanOrAlt = true;
            if (PlayerbotAI* mAi = m->GetPlayerbotAI())
                if (mAi->HasRealPlayerMaster())
                    hasHumanOrAlt = true;

            if (PlayerbotAI::IsTank(m, false))
            {
                if (mainTankGuid.IsEmpty() || m == leader)
                    mainTankGuid = m->GetObjectGuid();
                else if (assistantGuid.IsEmpty())
                    assistantGuid = m->GetObjectGuid();
            }
            else if (assistantGuid.IsEmpty() && PlayerbotAI::IsHeal(m, false) && m != leader)
            {
                assistantGuid = m->GetObjectGuid();
            }
        }

        if (group->IsRaidGroup())
        {
            if (!mainTankGuid.IsEmpty())
                group->SetMainTank(mainTankGuid);
            if (!assistantGuid.IsEmpty())
                group->SetAssistant(assistantGuid, true);
        }

        if (hasHumanOrAlt)
            return;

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
                if (AiObjectContext* ctx = mAi->GetAiObjectContext())
                {
                    if (TravelTarget* tt = ctx->GetValue<TravelTarget*>("travel target")->Get())
                    {
                        bool isRaidLfmTarget = false;
                        for (auto const& cond : tt->GetConditions())
                        {
                            if (cond == "should travel named::raid lfm")
                            {
                                isRaidLfmTarget = true;
                                break;
                            }
                        }
                        if (!isRaidLfmTarget)
                        {
                            tt->SetForced(false);
                            sTravelMgr.SetNullTravelTarget(tt);
                        }
                    }
                    ctx->ClearValues("no active travel destinations");
                }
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

const std::vector<ClassicRaidSpec>& CapitalRaidLfmMgr::GetRaidCatalog()
{
    static const std::vector<ClassicRaidSpec> catalog =
    {
        { 249, 40, 25, 3, 4, 8, 10,   15, "Onyxia", "Onyxia's Lair",       1 }, // Dustwallow Marsh
        { 409, 40, 25, 3, 4, 8, 10,   46, "MC",     "Molten Core",         1 }, // Burning Steppes
        { 309, 20, 15, 2, 2, 4,  5,   33, "ZG",     "Zul'Gurub",           2 }, // Stranglethorn Vale
        { 469, 40, 25, 3, 4, 8, 10,   46, "BWL",    "Blackwing Lair",      2 }, // Burning Steppes
        { 509, 20, 15, 2, 2, 4,  5, 1377, "AQ20",   "Ruins of Ahn'Qiraj",  3 }, // Silithus
        { 531, 40, 25, 3, 4, 8, 10, 1377, "AQ40",   "Temple of Ahn'Qiraj", 3 }, // Silithus
        { 533, 40, 25, 3, 4, 8, 10,  139, "Naxx",   "Naxxramas",           4 }, // Eastern Plaguelands
    };
    return catalog;
}

const ClassicRaidSpec* CapitalRaidLfmMgr::FindRaidByMapId(uint32 mapId)
{
    for (auto const& spec : GetRaidCatalog())
    {
        if (spec.mapId == mapId)
            return &spec;
    }
    return nullptr;
}

uint32 CapitalRaidLfmMgr::GetMinZoneInForMap(uint32 mapId) const
{
    if (ClassicRaidSpec const* spec = FindRaidByMapId(mapId))
        return spec->minZoneIn;
    return 15u;
}

bool CapitalRaidLfmMgr::IsPlayerInCapitalCity(Player const* player)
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

CapitalRaidLfmMgr::RaidRoleCounts CapitalRaidLfmMgr::InspectRoleCounts(Player* leaderOrMember, Group* group)
{
    RaidRoleCounts counts;
    counts.members = 0;

    if (!group)
    {
        if (!leaderOrMember)
            return counts;

        counts.members = 1;
        counts.hasHuman = leaderOrMember->isRealPlayer();
        if (PlayerbotAI::IsTank(leaderOrMember, false))
            counts.tanks = 1;
        else if (PlayerbotAI::IsHeal(leaderOrMember, false))
            counts.healers = 1;
        else
            counts.dps = 1;
        return counts;
    }

    Group::MemberSlotList const& slots = group->GetMemberSlots();
    counts.members = static_cast<uint32>(slots.size());
    for (auto const& slot : slots)
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member)
            continue;

        if (member->isRealPlayer())
            counts.hasHuman = true;

        if (PlayerbotAI::IsTank(member, false))
            ++counts.tanks;
        else if (PlayerbotAI::IsHeal(member, false))
            ++counts.healers;
        else
            ++counts.dps;
    }

    return counts;
}

std::string CapitalRaidLfmMgr::FormatNeededRoles(RaidRoleCounts const& counts, ClassicRaidSpec const& spec)
{
    if (counts.members >= spec.targetSize)
        return "full";

    std::vector<std::string> parts;
    if (counts.tanks < spec.minTanks)
        parts.push_back(std::to_string(spec.minTanks - counts.tanks) + "T");
    else if (counts.tanks < spec.maxTanks)
        parts.push_back("0-" + std::to_string(spec.maxTanks - counts.tanks) + "T");

    if (counts.healers < spec.minHealers)
        parts.push_back(std::to_string(spec.minHealers - counts.healers) + "H");
    else if (counts.healers < spec.maxHealers)
        parts.push_back("0-" + std::to_string(spec.maxHealers - counts.healers) + "H");

    uint32 slotsLeft = spec.targetSize - counts.members;
    uint32 minReserved = (counts.tanks < spec.minTanks ? (spec.minTanks - counts.tanks) : 0u) +
                         (counts.healers < spec.minHealers ? (spec.minHealers - counts.healers) : 0u);
    if (slotsLeft > minReserved)
        parts.push_back("DPS");

    if (parts.empty())
        parts.push_back("DPS");

    std::ostringstream oss;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0)
            oss << ", ";
        oss << parts[i];
    }
    return oss.str();
}

bool CapitalRaidLfmMgr::PlayerFitsNeededRole(Player* player, RaidRoleCounts const& counts, ClassicRaidSpec const& spec)
{
    if (!player || counts.members >= spec.targetSize)
        return false;

    bool const isTank = PlayerbotAI::IsTank(player, false);
    bool const isHeal = PlayerbotAI::IsHeal(player, false);

    if (isTank)
        return counts.tanks < spec.maxTanks;

    if (isHeal)
        return counts.healers < spec.maxHealers;

    uint32 const slotsLeft = spec.targetSize - counts.members;
    uint32 const reservedTanks = (counts.tanks < spec.minTanks) ? (spec.minTanks - counts.tanks) : 0u;
    uint32 const reservedHealers = (counts.healers < spec.minHealers) ? (spec.minHealers - counts.healers) : 0u;
    return slotsLeft > (reservedTanks + reservedHealers);
}

void CapitalRaidLfmMgr::EnsureCapitalChannels(Player* bot)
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

bool CapitalRaidLfmMgr::SendGroupInvite(Player* inviter, Player* invitee)
{
    if (!inviter || !invitee || inviter == invitee)
        return false;

    if (!inviter->IsInWorld() || !invitee->IsInWorld() || !inviter->GetSession())
        return false;

    if (invitee->GetGroup() || invitee->GetGroupInvite())
        return false;

    if (Group* group = inviter->GetGroup())
    {
        if (group->IsFull())
            return false;
        if (!group->IsLeader(inviter->GetObjectGuid()) && !group->IsAssistant(inviter->GetObjectGuid()))
            return false;
    }

    WorldPacket p;
    uint32 rolesMask = 0;
    p << std::string(invitee->GetName());
    p << rolesMask;
    inviter->GetSession()->HandleGroupInviteOpcode(p);
    return true;
}

void CapitalRaidLfmMgr::LeaveBattlegroundQueueIfQueued(Player* member)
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

void CapitalRaidLfmMgr::RemoveOrderLocked(uint32 botGuidLow)
{
    m_raidOrders.erase(botGuidLow);
}

void CapitalRaidLfmMgr::ClearGroupOrdersLocked(Group* group, ObjectGuid fallbackBotGuid)
{
    uint32 groupId = group ? group->GetId() : 0;

    if (!fallbackBotGuid.IsEmpty())
    {
        auto it = m_raidOrders.find(fallbackBotGuid.GetCounter());
        if (it != m_raidOrders.end())
        {
            if (groupId == 0)
                groupId = it->second.groupId;
            m_raidOrders.erase(it);
        }
    }

    if (group)
    {
        for (auto const& slot : group->GetMemberSlots())
            m_raidOrders.erase(slot.guid.GetCounter());
    }

    if (groupId != 0)
        m_groupRallyStates.erase(groupId);
}

bool CapitalRaidLfmMgr::GetActiveRaidRallyState(uint32 botGuidLow, ExteriorRallyState& outState) const
{
    std::shared_lock<std::shared_mutex> guard(m_mutex);
    auto ordIt = m_raidOrders.find(botGuidLow);
    if (ordIt == m_raidOrders.end() || ordIt->second.expiresAt <= time(nullptr) || ordIt->second.groupId == 0)
        return false;

    auto rIt = m_groupRallyStates.find(ordIt->second.groupId);
    if (rIt == m_groupRallyStates.end() || !rIt->second.rallyPos)
        return false;

    outState = rIt->second;
    return true;
}

void CapitalRaidLfmMgr::MarkRaidRallyStarted(uint32 groupId, time_t now)
{
    if (groupId == 0)
        return;

    ExteriorRallyState logged;
    bool didStart = false;
    {
        std::unique_lock<std::shared_mutex> guard(m_mutex);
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
        sLog.outDetail("CapitalRaidLfm: Exterior rally started for raid grp %u (map %u, spot #%u at %.1f, %.1f, %.1f)",
            groupId, logged.targetMapId, uint32(logged.spotIdx),
            logged.rallyPos.getX(), logged.rallyPos.getY(), logged.rallyPos.getZ());
    }
}

void CapitalRaidLfmMgr::MarkRaidRallyComplete(uint32 groupId, char const* reason)
{
    if (groupId == 0)
        return;

    ExteriorRallyState logged;
    time_t elapsed = 0;
    bool didComplete = false;
    {
        std::unique_lock<std::shared_mutex> guard(m_mutex);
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
        sLog.outDetail("CapitalRaidLfm: Exterior rally complete for raid grp %u (map %u, spot #%u, %s, waited %us) - pushing to portal",
            groupId, logged.targetMapId, uint32(logged.spotIdx),
            reason ? reason : "ready", uint32(elapsed));
    }
}

void CapitalRaidLfmMgr::MarkRaidRallyAborted(uint32 groupId, char const* reason)
{
    if (groupId == 0)
        return;

    ExteriorRallyState logged;
    time_t elapsed = 0;
    bool didAbort = false;
    {
        // Pure map mutations under unique_lock only (no Group*/Player* deref) so SenseThreads can invoke safely.
        std::unique_lock<std::shared_mutex> guard(m_mutex);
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

        for (auto oIt = m_raidOrders.begin(); oIt != m_raidOrders.end();)
        {
            if (oIt->second.groupId == groupId)
            {
                m_pendingLeaseReleaseGuids.push_back(ObjectGuid(HIGHGUID_PLAYER, oIt->first));
                oIt = m_raidOrders.erase(oIt);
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
        sLog.outDetail("CapitalRaidLfm: Exterior rally aborted for raid grp %u (map %u, spot #%u, %s, waited %us) - released slot (300s cd)",
            groupId, logged.targetMapId, uint32(logged.spotIdx),
            reason ? reason : "aborted", uint32(elapsed));
    }
}

bool CapitalRaidLfmMgr::GetActiveRaidOrder(uint32 botGuidLow, uint32& outMapId, std::string& outRaidName) const
{
    std::shared_lock<std::shared_mutex> guard(m_mutex);
    auto it = m_raidOrders.find(botGuidLow);
    if (it == m_raidOrders.end())
        return false;

    if (it->second.expiresAt <= time(nullptr))
        return false;

    outMapId = it->second.mapId;
    outRaidName = it->second.raidName;
    return true;
}

bool CapitalRaidLfmMgr::HasActiveRaidCommitment(Player const* bot) const
{
    if (!bot)
        return false;

    uint32 const guidLow = bot->GetGUIDLow();
    Group const* grp = bot->GetGroup();
    uint32 const groupId = grp ? grp->GetId() : 0;
    time_t const now = time(nullptr);

    std::shared_lock<std::shared_mutex> guard(m_mutex);

    auto ordIt = m_raidOrders.find(guidLow);
    if (ordIt != m_raidOrders.end() && ordIt->second.expiresAt > now)
        return true;

    if (groupId != 0)
    {
        for (auto const& [memberGuid, order] : m_raidOrders)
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

bool CapitalRaidLfmMgr::IsWithinStagingGrace(Player const* bot) const
{
    if (!bot)
        return false;

    uint32 const guidLow = bot->GetGUIDLow();
    Group const* grp = bot->GetGroup();
    uint32 const groupId = grp ? grp->GetId() : 0;
    time_t const now = time(nullptr);

    std::shared_lock<std::shared_mutex> guard(m_mutex);

    auto ordIt = m_raidOrders.find(guidLow);
    if (ordIt != m_raidOrders.end() && ordIt->second.expiresAt > now && ordIt->second.stagingGraceUntil > now)
        return true;

    for (auto const& [id, camp] : m_campaigns)
    {
        if (camp.expiresAt <= now)
            continue;

        if (camp.leaderGuid.GetCounter() == guidLow || (groupId != 0 && camp.groupId == groupId))
        {
            if (camp.state == CapitalRaidLfmState::Recruiting ||
                camp.state == CapitalRaidLfmState::HumanLeading ||
                camp.state == CapitalRaidLfmState::WorldBuffing ||
                camp.stagingGraceUntil > now)
                return true;
        }
    }

    return false;
}

bool CapitalRaidLfmMgr::HasPendingHumanOffer(uint32 humanGuidLow) const
{
    time_t const now = time(nullptr);
    std::shared_lock<std::shared_mutex> guard(m_mutex);
    auto it = m_pendingHumanOffers.find(humanGuidLow);
    return it != m_pendingHumanOffers.end() && it->second.expiresAt > now;
}

bool CapitalRaidLfmMgr::IsRaidCampaignBot(Player const* bot) const
{
    if (!bot)
        return false;

    uint32 const guidLow = bot->GetGUIDLow();
    Group const* grp = bot->GetGroup();
    uint32 const groupId = grp ? grp->GetId() : 0;
    time_t const now = time(nullptr);

    std::shared_lock<std::shared_mutex> guard(m_mutex);
    for (auto const& [id, camp] : m_campaigns)
    {
        if (camp.expiresAt <= now)
            continue;
        if (camp.leaderGuid.GetCounter() == guidLow || (groupId != 0 && camp.groupId == groupId))
            return true;
    }
    return false;
}

uint32 CapitalRaidLfmMgr::GetActiveCampaignCount(Team team) const
{
    std::shared_lock<std::shared_mutex> guard(m_mutex);
    uint32 count = 0;
    for (auto const& [id, camp] : m_campaigns)
    {
        if (camp.team == team)
            ++count;
    }
    return count;
}

void CapitalRaidLfmMgr::EnsureLeaseHookRegistered()
{
    static std::once_flag s_once;
    std::call_once(s_once, []()
    {
        RegisterGoalLeasePreemptCallback(&CapitalRaidLfmMgr::OnGoalLeasePreempted);
    });
}

uint32 CapitalRaidLfmMgr::ComputeLeaseDurationSec(time_t now, time_t expiresAt, uint32 fallbackSec)
{
    if (expiresAt > now)
        return static_cast<uint32>(expiresAt - now) + 60u;
    return std::max<uint32>(fallbackSec, 60u);
}

void CapitalRaidLfmMgr::AcquireRaidLease(Player* bot, uint32 durationSec, uint32 mapId)
{
    if (!bot || bot->isRealPlayer())
        return;

    PlayerbotAI* botAi = bot->GetPlayerbotAI();
    if (!botAi || botAi->HasRealPlayerMaster())
        return;

    botAi->TryAcquireGoalLease(GoalKind::RaidLfm, GoalTier::DungeonOrRaid, durationSec, mapId);
}

void CapitalRaidLfmMgr::ReleaseRaidLeases(std::vector<ObjectGuid> const& guids)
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
            memberAi->ReleaseGoalLeaseByKind(GoalKind::RaidLfm);
    }
}

void CapitalRaidLfmMgr::OnGoalLeasePreempted(Player* bot, GoalLease const& displaced, GoalKind preemptor)
{
    if (!bot || displaced.kind != GoalKind::RaidLfm)
        return;

    sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HandleGoalLeasePreempted(bot, displaced, preemptor);
}

void CapitalRaidLfmMgr::HandleGoalLeasePreempted(Player* bot, GoalLease const& /*displaced*/, GoalKind preemptor)
{
    uint32 const guidLow = bot->GetGUIDLow();
    ObjectGuid const botGuid = bot->GetObjectGuid();
    Group const* botGrp = bot->GetGroup();
    uint32 const botGroupId = botGrp ? botGrp->GetId() : 0u;
    PlayerbotAI* botAi = bot->GetPlayerbotAI();
    ObjectGuid masterGuid;
    if (botAi && botAi->HasRealPlayerMaster() && botAi->GetMaster())
        masterGuid = botAi->GetMaster()->GetObjectGuid();

    std::unique_lock<std::shared_mutex> guard(m_mutex);

    // Never drop a bot from a WorldBuffing raid if WorldBuffTravel temporarily preempted RaidLfm.
    if (preemptor == GoalKind::WorldBuffTravel)
    {
        for (auto const& [id, camp] : m_campaigns)
        {
            if (camp.state == CapitalRaidLfmState::WorldBuffing &&
                (camp.leaderGuid == botGuid || (botGroupId != 0 && camp.groupId == botGroupId)))
            {
                return;
            }
        }
    }

    // Do not tear down our own HumanLeading campaign when handing off to its human leader.
    if (preemptor == GoalKind::HumanMaster && !masterGuid.IsEmpty())
    {
        for (auto const& [id, camp] : m_campaigns)
        {
            if (camp.state == CapitalRaidLfmState::HumanLeading && camp.humanLeaderGuid == masterGuid &&
                (camp.leaderGuid == botGuid || (botGroupId != 0 && camp.groupId == botGroupId)))
            {
                m_raidOrders.erase(guidLow);
                m_pendingInviteLeases.erase(guidLow);
                return;
            }
        }
    }

    m_raidOrders.erase(guidLow);
    m_pendingInviteLeases.erase(guidLow);

    for (auto cIt = m_campaigns.begin(); cIt != m_campaigns.end();)
    {
        CapitalRaidLfmCampaign const& camp = cIt->second;
        if (camp.leaderGuid == botGuid)
        {
            uint32 const campId = camp.id;
            uint32 const campGroupId = camp.groupId;
            bool const wasBotRecruiting = (camp.state == CapitalRaidLfmState::Recruiting && camp.humanLeaderGuid.IsEmpty());
            bool const wasWorldBuffing = (camp.state == CapitalRaidLfmState::WorldBuffing);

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

            if (wasWorldBuffing)
                m_pendingStripWorldBuffBots.push_back(botGuid);

            if (campGroupId != 0)
            {
                m_groupRallyStates.erase(campGroupId);
                m_pendingLeaseReleaseGroupIds.push_back(campGroupId);
                if (wasWorldBuffing)
                    m_pendingStripWorldBuffGroupIds.push_back(campGroupId);

                for (auto oIt = m_raidOrders.begin(); oIt != m_raidOrders.end();)
                {
                    if (oIt->second.groupId == campGroupId)
                    {
                        m_pendingLeaseReleaseGuids.push_back(ObjectGuid(HIGHGUID_PLAYER, oIt->first));
                        oIt = m_raidOrders.erase(oIt);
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
        if (inCampGroup)
        {
            if (camp.state == CapitalRaidLfmState::Recruiting)
            {
                m_pendingPreemptedMembers.emplace_back(botGroupId, botGuid);
            }
            else if (camp.state == CapitalRaidLfmState::WorldBuffing)
            {
                m_pendingStripWorldBuffBots.push_back(botGuid);
                m_pendingPreemptedMembers.emplace_back(botGroupId, botGuid);
            }
        }

        ++cIt;
    }
}

void CapitalRaidLfmMgr::Update()
{
    if (!sPlayerbotAIConfig.enabled || !sPlayerbotAIConfig.capitalRaidLfmEnabled)
        return;

    if (sWorld.IsStopped() || sWorld.IsShutdowning())
        return;

    EnsureLeaseHookRegistered();

    time_t const now = time(nullptr);

    bool hasFastReconcileWork = false;
    {
        std::shared_lock<std::shared_mutex> guard(m_mutex);
        hasFastReconcileWork = !m_pendingPreemptedMembers.empty() ||
            !m_pendingLeaseReleaseGuids.empty() || !m_pendingLeaseReleaseGroupIds.empty() ||
            !m_pendingStripWorldBuffBots.empty() || !m_pendingStripWorldBuffGroupIds.empty();
        if (!hasFastReconcileWork)
        {
            for (auto const& [id, camp] : m_campaigns)
            {
                if (!camp.humanLeaderGuid.IsEmpty() && camp.state == CapitalRaidLfmState::Recruiting)
                {
                    hasFastReconcileWork = true;
                    break;
                }
            }
        }
    }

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

    SeedNewCampaigns(now);
    BroadcastPendingAds(now);
    WhisperEligibleHumansInCapitals(now);
    RecruitRaidBots(now);
    AdvanceWorldBuffingAndDispatch(now);
}

void CapitalRaidLfmMgr::ReconcileAndPassLeadership(time_t now)
{
    struct LeaderHandoff
    {
        uint32 campaignId;
        ObjectGuid botGuid;
        ObjectGuid humanGuid;
        std::string displayName;
        uint32 targetSize;
    };

    struct LeaseRenewal
    {
        ObjectGuid botGuid;
        uint32 durationSec;
        uint32 mapId;
    };

    struct CompletedRaidRun
    {
        std::string raidName;
        std::vector<ObjectGuid> memberGuids;
    };

    std::vector<LeaderHandoff> handoffs;
    std::vector<uint32> toErase;
    std::vector<Group*> convertToRaidGroups;
    std::vector<std::pair<ObjectGuid, std::string>> fullRaidAnnouncements;
    std::vector<ObjectGuid> stripWorldBuffBots;
    std::vector<ObjectGuid> leasesToRelease;
    std::vector<uint32> pendingLeaseReleaseGroupIds;
    std::vector<uint32> pendingStripWorldBuffGroupIds;
    std::vector<std::pair<uint32, ObjectGuid>> pendingPreemptedMembers;
    std::vector<LeaseRenewal> leasesToRenew;
    std::vector<CompletedRaidRun> completedRaidRuns;
    std::unordered_set<uint32> activeCampaignGroupIds;

    {
        std::unique_lock<std::shared_mutex> guard(m_mutex);

        if (!m_pendingLeaseReleaseGuids.empty())
        {
            leasesToRelease.insert(leasesToRelease.end(),
                m_pendingLeaseReleaseGuids.begin(), m_pendingLeaseReleaseGuids.end());
            m_pendingLeaseReleaseGuids.clear();
        }
        if (!m_pendingLeaseReleaseGroupIds.empty())
            pendingLeaseReleaseGroupIds.swap(m_pendingLeaseReleaseGroupIds);
        if (!m_pendingPreemptedMembers.empty())
            pendingPreemptedMembers.swap(m_pendingPreemptedMembers);
        if (!m_pendingStripWorldBuffBots.empty())
        {
            stripWorldBuffBots.insert(stripWorldBuffBots.end(),
                m_pendingStripWorldBuffBots.begin(), m_pendingStripWorldBuffBots.end());
            m_pendingStripWorldBuffBots.clear();
        }
        if (!m_pendingStripWorldBuffGroupIds.empty())
            pendingStripWorldBuffGroupIds.swap(m_pendingStripWorldBuffGroupIds);

        // Reconcile in-flight recruit invite leases so declined/expired invites never leak GoalKind::RaidLfm.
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

        auto collectCampaignLeases = [&](CapitalRaidLfmCampaign const& camp, Group* grp)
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
                for (auto const& [guidLow, order] : m_raidOrders)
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

        // Expire stale raid orders.
        for (auto it = m_raidOrders.begin(); it != m_raidOrders.end();)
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
                    if (!memberGrp || !memberGrp->IsRaidGroup() || memberGrp->GetMembersCount() < 5 ||
                        (it->second.groupId != 0 && memberGrp->GetId() != it->second.groupId))
                    {
                        stale = true;
                    }
                }
            }

            if (stale)
            {
                leasesToRelease.push_back(ObjectGuid(HIGHGUID_PLAYER, it->first));
                it = m_raidOrders.erase(it);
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

        // Expire old dispatch cooldowns.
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
                ClearGroupOrdersLocked(nullptr, camp.leaderGuid);
                toErase.push_back(id);
                continue;
            }

            Group* group = leaderBot->GetGroup();
            if (group)
            {
                camp.groupId = group->GetId();
                if (group->GetMembersCount() >= 2 && !group->IsRaidGroup())
                    convertToRaidGroups.push_back(group);
            }

            if (camp.state == CapitalRaidLfmState::Recruiting)
            {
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
                        camp.state = CapitalRaidLfmState::HumanLeading;
                        camp.autoFillEnabled = sPlayerbotAIConfig.capitalRaidLfmAutoFillAfterHuman;
                        camp.expiresAt = std::max<time_t>(camp.expiresAt, now + sPlayerbotAIConfig.capitalRaidLfmRecruitTimeoutSec);
                        handoffs.push_back({ id, camp.leaderGuid, targetHuman, camp.displayName, camp.targetSize });
                        continue;
                    }
                }

                if (group && !group->IsLeader(camp.leaderGuid) && camp.humanLeaderGuid.IsEmpty())
                {
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }

                if (leaderBot->GetMap() && leaderBot->GetMap()->IsDungeon())
                {
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }
            }
            else if (camp.state == CapitalRaidLfmState::HumanLeading)
            {
                Player* human = sObjectMgr.GetPlayer(camp.humanLeaderGuid);
                if (!human || !human->IsInWorld() || !group || !group->IsMember(camp.humanLeaderGuid))
                {
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }

                if (group->GetMembersCount() >= camp.targetSize)
                {
                    fullRaidAnnouncements.push_back({ camp.leaderGuid,
                        "We're " + std::to_string(group->GetMembersCount()) + "/" + std::to_string(camp.targetSize) +
                        " for " + camp.displayName + " now! Ready when you are, " + std::string(human->GetName()) + "." });
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }

                if (!camp.autoFillEnabled || now >= camp.expiresAt || (human->GetMap() && human->GetMap()->IsRaid()))
                {
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }
            }
            else if (camp.state == CapitalRaidLfmState::WorldBuffing)
            {
                if (!group || group->GetMembersCount() < camp.minZoneIn || !group->IsLeader(camp.leaderGuid))
                {
                    if (group)
                    {
                        for (auto const& slot : group->GetMemberSlots())
                            stripWorldBuffBots.push_back(slot.guid);
                    }
                    else if (camp.groupId != 0)
                    {
                        pendingStripWorldBuffGroupIds.push_back(camp.groupId);
                    }
                    collectCampaignLeases(camp, group);
                    toErase.push_back(id);
                    continue;
                }
            }
            else if (camp.state == CapitalRaidLfmState::Dispatched)
            {
                uint32 const minActive = camp.enteredRaid ? 5u : camp.minZoneIn;
                if (!group || !group->IsRaidGroup() || group->GetMembersCount() < minActive ||
                    !group->IsLeader(camp.leaderGuid) || now >= camp.expiresAt)
                {
                    collectCampaignLeases(camp, group);
                    ClearGroupOrdersLocked(group, camp.leaderGuid);
                    toErase.push_back(id);
                    continue;
                }

                uint32 inTargetRaidCount = 0;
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
                        ++inTargetRaidCount;
                    if (!m->IsAlive() || m->IsDead())
                        ++deadMemberCount;
                }

                if (inTargetRaidCount > 0 && !camp.enteredRaid)
                {
                    camp.enteredRaid = true;
                    camp.enteredRaidAt = now;
                    if (camp.groupId)
                    {
                        auto rIt = m_groupRallyStates.find(camp.groupId);
                        if (rIt != m_groupRallyStates.end())
                            rIt->second.rallyComplete = true;
                    }

                    // Grant the full configured raid run duration from actual instance entry
                    // rather than burning it during overworld travel and staging.
                    time_t const extendedExpire = now + sPlayerbotAIConfig.capitalRaidLfmOrderDurationSec;
                    if (extendedExpire > camp.expiresAt)
                    {
                        camp.expiresAt = extendedExpire;
                        auto extendOrder = [&](uint32 guidLow)
                        {
                            auto ordIt = m_raidOrders.find(guidLow);
                            if (ordIt != m_raidOrders.end() &&
                                ordIt->second.groupId == group->GetId() &&
                                ordIt->second.expiresAt < extendedExpire)
                            {
                                ordIt->second.expiresAt = extendedExpire;
                            }
                        };
                        extendOrder(camp.leaderGuid.GetCounter());
                        uint32 const renewDur = ComputeLeaseDurationSec(now, extendedExpire, sPlayerbotAIConfig.capitalRaidLfmOrderDurationSec);
                        leasesToRenew.push_back({ camp.leaderGuid, renewDur, camp.mapId });
                        for (auto const& slot : group->GetMemberSlots())
                        {
                            extendOrder(slot.guid.GetCounter());
                            leasesToRenew.push_back({ slot.guid, renewDur, camp.mapId });
                        }
                    }
                }

                uint32 const entryTimeoutSec = sPlayerbotAIConfig.capitalRaidLfmEntryTimeoutSec;
                uint32 effectiveEntryTimeoutSec = entryTimeoutSec;
                if (effectiveEntryTimeoutSec > 0 && !camp.enteredRaid && camp.groupId)
                {
                    auto rIt = m_groupRallyStates.find(camp.groupId);
                    if (rIt != m_groupRallyStates.end() &&
                        rIt->second.rallyStartedAt > 0 && !rIt->second.rallyComplete)
                    {
                        effectiveEntryTimeoutSec += 300u;
                    }
                }
                time_t const dispatchBase = camp.dispatchedAt ? camp.dispatchedAt : camp.createdAt;
                if (effectiveEntryTimeoutSec > 0 && !camp.enteredRaid && inTargetRaidCount == 0 && !anyTeleporting &&
                    (now - dispatchBase) >= static_cast<time_t>(effectiveEntryTimeoutSec))
                {
                    time_t const cdUntil = now + static_cast<time_t>(entryTimeoutSec);
                    if (camp.groupId)
                        m_groupDispatchCooldownUntil[camp.groupId] = cdUntil;
                    m_leaderDispatchCooldownUntil[camp.leaderGuid.GetCounter()] = cdUntil;
                    collectCampaignLeases(camp, group);
                    ClearGroupOrdersLocked(group, camp.leaderGuid);
                    toErase.push_back(id);
                    sLog.outDetail("CapitalRaidLfm: Timed out unentered raid dispatch #%u <%s> for %s after %us; releasing slot",
                        camp.id, leaderBot->GetName(), camp.displayName.c_str(), uint32(now - dispatchBase));
                    continue;
                }

                if (camp.enteredRaid && inTargetRaidCount == 0 && deadMemberCount == 0 && !anyTeleporting &&
                    (now - camp.enteredRaidAt) >= 120)
                {
                    if (group)
                    {
                        CompletedRaidRun run;
                        run.raidName = camp.displayName;
                        for (auto const& slot : group->GetMemberSlots())
                            run.memberGuids.push_back(slot.guid);
                        if (run.memberGuids.size() >= 2u)
                            completedRaidRuns.push_back(std::move(run));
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

        // Prune orphaned raid exterior rally states.
        if (!m_groupRallyStates.empty())
        {
            std::unordered_set<uint32> activeOrderGroups;
            for (auto const& [guidLow, order] : m_raidOrders)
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
    }

    // Release GoalKind::RaidLfm leases and remove preempted members on WorldThread outside m_mutex.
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
    if (!pendingStripWorldBuffGroupIds.empty())
    {
        std::unordered_set<uint32> seenGroups;
        for (uint32 grpId : pendingStripWorldBuffGroupIds)
        {
            if (grpId == 0 || activeCampaignGroupIds.count(grpId) || !seenGroups.insert(grpId).second)
                continue;
            if (Group* grp = sObjectMgr.GetGroupById(grpId))
            {
                for (auto const& slot : grp->GetMemberSlots())
                    stripWorldBuffBots.push_back(slot.guid);
            }
        }
    }
    ReleaseRaidLeases(leasesToRelease);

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
            AcquireRaidLease(m, ren.durationSec, ren.mapId);
    }

    for (Group* grp : convertToRaidGroups)
    {
        if (grp && !grp->IsRaidGroup() && grp->GetMembersCount() >= 2)
            grp->ConvertToRaid();
    }

    for (ObjectGuid const& botGuid : stripWorldBuffBots)
    {
        if (Player* m = sObjectMgr.GetPlayer(botGuid))
            StripWorldBuffTravelAndClearForcedTarget(m);
    }

    // Record persistent raid completion social ties & episodic memories outside m_mutex.
    for (CompletedRaidRun const& run : completedRaidRuns)
    {
        std::vector<Player*> onlineMembers;
        std::vector<uint32> coreTeammates;
        onlineMembers.reserve(run.memberGuids.size());
        coreTeammates.reserve(std::min<size_t>(run.memberGuids.size(), 10u));

        for (ObjectGuid const& mGuid : run.memberGuids)
        {
            if (coreTeammates.size() < 10u)
                coreTeammates.push_back(mGuid.GetCounter());
            if (Player* m = sObjectMgr.GetPlayer(mGuid))
            {
                if (m->IsInWorld() && !m->isRealPlayer())
                    onlineMembers.push_back(m);
            }
        }

        for (Player* m : onlineMembers)
            sBotSocialMgr.RecordBossKill(m, run.raidName, coreTeammates, true);
    }

    for (auto const& h : handoffs)
    {
        Player* bot = sObjectMgr.GetPlayer(h.botGuid);
        Player* human = sObjectMgr.GetPlayer(h.humanGuid);
        if (!bot || !human || !bot->IsInWorld() || !human->IsInWorld())
            continue;

        Group* group = bot->GetGroup();
        if (!group || !group->IsMember(h.humanGuid))
            continue;

        if (group->GetMembersCount() >= 2 && !group->IsRaidGroup())
            group->ConvertToRaid();

        if (!group->IsLeader(h.humanGuid))
            group->ChangeLeader(h.humanGuid);

        if (group->IsRaidGroup())
            group->SetAssistant(h.botGuid, true);

        for (auto const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || member == human)
                continue;

            PlayerbotAI* memberAi = member->GetPlayerbotAI();
            if (!memberAi)
                continue;

            // Release RaidLfm before SetMaster(human) so HumanMaster handoff doesn't trigger a spurious preemption.
            memberAi->ReleaseGoalLeaseByKind(GoalKind::RaidLfm);
            memberAi->SetMaster(human);
            memberAi->ResetStrategies();
            if (sRandomPlayerbotMgr.IsFreeBot(member))
            {
                std::string moveStrat = memberAi->GetDefaultMovementStrategy();
                if (moveStrat != "follow" && moveStrat != "wander")
                    moveStrat = "follow";
                memberAi->ChangeStrategy("+" + moveStrat, BotState::BOT_STATE_NON_COMBAT);
            }
            memberAi->ChangeStrategy("-lfg,-bg", BotState::BOT_STATE_NON_COMBAT);
            memberAi->Reset();
        }

        if (PlayerbotAI* botAi = bot->GetPlayerbotAI())
        {
            std::ostringstream msg;
            if (group->GetMembersCount() >= h.targetSize)
            {
                msg << "Passing you raid lead for " << h.displayName << ", " << human->GetName()
                    << "! Full " << group->GetMembersCount() << "/" << h.targetSize << " raid ready whenever you are.";
            }
            else if (sPlayerbotAIConfig.capitalRaidLfmAutoFillAfterHuman)
            {
                msg << "Passing you raid lead for " << h.displayName << ", " << human->GetName()
                    << "! I'll stay on as assistant to keep filling spots (whisper me 'lfm stop' anytime to stop).";
            }
            else
            {
                msg << "Passing you raid lead for " << h.displayName << ", " << human->GetName()
                    << "! Ready whenever you are.";
            }
            botAi->SayToParty(msg.str(), true);
        }

        sLog.outDetail("CapitalRaidLfm: Passed raid lead of %s (grp=%u) from <%s> to human <%s> (%u/%u)",
            h.displayName.c_str(), group->GetId(), bot->GetName(), human->GetName(), group->GetMembersCount(), h.targetSize);
    }

    for (auto const& [botGuid, text] : fullRaidAnnouncements)
    {
        if (Player* bot = sObjectMgr.GetPlayer(botGuid))
            if (PlayerbotAI* botAi = bot->GetPlayerbotAI())
                botAi->SayToParty(text, true);
    }
}

void CapitalRaidLfmMgr::SeedNewCampaigns(time_t now)
{
    uint32 const maxPerFaction = std::clamp<uint32>(sPlayerbotAIConfig.capitalRaidLfmMaxPerFaction, 1u, 2u);

    std::map<Team, uint32> activeByTeam;
    std::map<std::pair<Team, uint32>, uint32> activeByRaid;
    std::unordered_set<uint32> busyLeaderGuids;
    std::unordered_set<uint32> busyGroupIds;

    {
        std::shared_lock<std::shared_mutex> guard(m_mutex);
        for (auto const& [id, camp] : m_campaigns)
        {
            busyLeaderGuids.insert(camp.leaderGuid.GetCounter());
            if (camp.groupId)
                busyGroupIds.insert(camp.groupId);

            activeByTeam[camp.team]++;
            activeByRaid[{ camp.team, camp.mapId }]++;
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

    bool const needAlliance = activeByTeam[ALLIANCE] < maxPerFaction;
    bool const needHorde = activeByTeam[HORDE] < maxPerFaction;
    if (!needAlliance && !needHorde)
        return;

    std::vector<ClassicRaidSpec const*> unlockedRaids;
    for (auto const& spec : GetRaidCatalog())
    {
        if (World::IsMapUnlockedByContentPhase(spec.mapId))
            unlockedRaids.push_back(&spec);
    }
    if (unlockedRaids.empty())
        return;

    std::vector<Player*> allianceLeaders;
    std::vector<Player*> hordeLeaders;

    sRandomPlayerbotMgr.ForEachPlayerbot([&](Player* bot)
    {
        if (!IsEligibleRaidBotBase(bot))
            return;

        Team const team = bot->GetTeam();
        if (team == ALLIANCE && !needAlliance)
            return;
        if (team == HORDE && !needHorde)
            return;

        if (busyLeaderGuids.count(bot->GetGUIDLow()))
            return;

        if (bot->GetGroup() || bot->GetGroupInvite())
            return;

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai || !ai->IsEligibleRaidLeader())
            return;

        if (!ai->CanAcquireGoalLease(GoalTier::DungeonOrRaid, GoalKind::RaidLfm) ||
            sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot))
            return;

        if (team == ALLIANCE)
            allianceLeaders.push_back(bot);
        else if (team == HORDE)
            hordeLeaders.push_back(bot);
    });

    auto seedForTeam = [&](Team team, std::vector<Player*>& candidates)
    {
        if (candidates.empty())
            return;

        std::mt19937 rng(static_cast<uint32>(urand(1, 0x7FFFFFFF)));
        std::shuffle(candidates.begin(), candidates.end(), rng);

        // Prefer capital-city leaders, then Tank leaders, then others.
        std::stable_sort(candidates.begin(), candidates.end(), [](Player* a, Player* b)
        {
            bool const aCap = IsPlayerInCapitalCity(a);
            bool const bCap = IsPlayerInCapitalCity(b);
            if (aCap != bCap)
                return aCap > bCap;
            bool const aTank = PlayerbotAI::IsTank(a, false);
            bool const bTank = PlayerbotAI::IsTank(b, false);
            return aTank > bTank;
        });

        for (Player* leader : candidates)
        {
            std::vector<ClassicRaidSpec const*> availableSpecs;
            for (ClassicRaidSpec const* spec : unlockedRaids)
            {
                if (activeByRaid[{ team, spec->mapId }] > 0)
                    continue;
                if (leader->GetBoundInstanceSaveForSelfOrGroup(spec->mapId))
                    continue;
                availableSpecs.push_back(spec);
            }

            if (availableSpecs.empty())
                continue;

            ClassicRaidSpec const* chosen = availableSpecs[urand(0, static_cast<uint32>(availableSpecs.size() - 1))];

            CapitalRaidLfmCampaign camp;
            camp.team = team;
            camp.leaderGuid = leader->GetObjectGuid();
            camp.mapId = chosen->mapId;
            camp.targetSize = chosen->targetSize;
            camp.minZoneIn = chosen->minZoneIn;
            camp.minTanks = chosen->minTanks;
            camp.maxTanks = chosen->maxTanks;
            camp.minHealers = chosen->minHealers;
            camp.maxHealers = chosen->maxHealers;
            camp.shortName = chosen->shortName;
            camp.displayName = chosen->displayName;
            camp.state = CapitalRaidLfmState::Recruiting;
            camp.createdAt = now;
            camp.expiresAt = now + sPlayerbotAIConfig.capitalRaidLfmRecruitTimeoutSec;
            camp.lastBroadcastAt = 0;
            camp.lastBotRecruitAt = now - 5;
            camp.channelCycle = static_cast<uint8>(urand(0, 2));
            camp.autoFillEnabled = sPlayerbotAIConfig.capitalRaidLfmAutoFillAfterHuman;

            {
                std::unique_lock<std::shared_mutex> guard(m_mutex);
                uint32 teamCount = 0;
                bool dupRaid = false;
                for (auto const& [id, existing] : m_campaigns)
                {
                    if (existing.leaderGuid == camp.leaderGuid)
                        return;
                    if (existing.team == team)
                    {
                        ++teamCount;
                        if (existing.mapId == camp.mapId)
                            dupRaid = true;
                    }
                }
                if (teamCount >= maxPerFaction || dupRaid)
                    return;

                camp.id = m_nextCampaignId++;
                m_campaigns[camp.id] = camp;
            }

            AcquireRaidLease(leader,
                ComputeLeaseDurationSec(now, camp.expiresAt, sPlayerbotAIConfig.capitalRaidLfmRecruitTimeoutSec),
                camp.mapId);

            sLog.outDetail("CapitalRaidLfm: Seeded raid campaign #%u (%s) <%s> for %s (%u-man, min zone-in %u)",
                camp.id, team == ALLIANCE ? "A" : "H", leader->GetName(),
                camp.displayName.c_str(), camp.targetSize, camp.minZoneIn);
            return;
        }
    };

    if (needAlliance)
        seedForTeam(ALLIANCE, allianceLeaders);
    if (needHorde)
        seedForTeam(HORDE, hordeLeaders);
}

void CapitalRaidLfmMgr::BroadcastPendingAds(time_t now)
{
    uint32 const minGlobalSec = sPlayerbotAIConfig.capitalRaidLfmBroadcastMinSec;
    uint32 const perCampSec = sPlayerbotAIConfig.capitalRaidLfmCampaignAdSec;

    struct PendingAd
    {
        uint32 campaignId;
        Team team;
        ObjectGuid leaderGuid;
        ClassicRaidSpec spec;
        uint8 channelCycle;
    };

    std::vector<PendingAd> adsToSend;

    {
        std::unique_lock<std::shared_mutex> guard(m_mutex);
        for (Team team : { ALLIANCE, HORDE })
        {
            if (now - m_lastFactionBroadcast[team] < static_cast<time_t>(minGlobalSec))
                continue;

            CapitalRaidLfmCampaign* best = nullptr;
            for (auto& [id, camp] : m_campaigns)
            {
                if (camp.team != team)
                    continue;
                if (camp.state != CapitalRaidLfmState::Recruiting &&
                    !(camp.state == CapitalRaidLfmState::HumanLeading && camp.autoFillEnabled))
                    continue;

                if (camp.lastBroadcastAt != 0 && (now - camp.lastBroadcastAt) < static_cast<time_t>(perCampSec))
                    continue;

                if (!best || camp.lastBroadcastAt < best->lastBroadcastAt)
                    best = &camp;
            }

            if (best)
            {
                ClassicRaidSpec const* spec = FindRaidByMapId(best->mapId);
                if (!spec)
                    continue;

                best->lastBroadcastAt = now;
                uint8 cycle = best->channelCycle;
                best->channelCycle = static_cast<uint8>((best->channelCycle + 1) % 3);
                m_lastFactionBroadcast[team] = now;
                adsToSend.push_back({ best->id, team, best->leaderGuid, *spec, cycle });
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

        bool const inCapital = IsPlayerInCapitalCity(bot);
        if (!inCapital && (!bot->GetMap() || bot->GetMap()->IsDungeon() || bot->GetMap()->IsBattleGround()))
            continue;

        RaidRoleCounts counts = InspectRoleCounts(bot, bot->GetGroup());
        if (counts.members >= ad.spec.targetSize)
            continue;

        std::string needed = FormatNeededRoles(counts, ad.spec);

        std::ostringstream msg;
        switch (urand(0, 2))
        {
            case 0:
                msg << "LFM [" << ad.spec.displayName << "] " << counts.members << "/" << ad.spec.targetSize
                    << " (need " << needed << ") - whisper 'lfm join' to hop in!";
                break;
            case 1:
                msg << "LF" << (ad.spec.targetSize - counts.members) << "M " << ad.spec.shortName
                    << " (" << counts.members << "/" << ad.spec.targetSize << ", need " << needed
                    << ") - /w me 'lfm join' for raid invite!";
                break;
            default:
                msg << "Forming [" << ad.spec.displayName << "] " << counts.members << "/" << ad.spec.targetSize
                    << " (need " << needed << "). PST 'lfm join' to join up!";
                break;
        }

        EnsureCapitalChannels(bot);

        bool sent = false;
        if (!inCapital)
        {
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

        if (sent && bot->GetGuildId() && PlayerbotAI::GuildHasOnlineRealPlayer(bot->GetGuildId()) && (ad.channelCycle % 2 == 0))
            ai->SayToGuild(msg.str());
    }
}

void CapitalRaidLfmMgr::WhisperEligibleHumansInCapitals(time_t now)
{
    if (!sPlayerbotAIConfig.randomBotInvitePlayer)
        return;

    auto const& humanPlayers = sRandomPlayerbotMgr.GetPlayers();
    if (humanPlayers.empty())
        return;

    struct HumanWhisperJob
    {
        ObjectGuid botGuid;
        std::string humanName;
        std::string text;
    };

    std::vector<HumanWhisperJob> jobs;

    for (auto const& [guidLow, human] : humanPlayers)
    {
        if (!human || !human->IsInWorld() || !human->IsAlive() || human->IsDead())
            continue;

        if (human->GetLevel() < DEFAULT_MAX_LEVEL)
            continue;

        if (human->GetGroup() || human->GetGroupInvite())
            continue;

        if (human->isDND() || human->isAFK() || human->InBattleGround() || human->InBattleGroundQueue() || human->IsTaxiFlying())
            continue;

        uint32 const hGuidLow = human->GetGUIDLow();
        Team const hTeam = human->GetTeam();
        uint32 const hGuildId = human->GetGuildId();
        bool const humanInCapital = IsPlayerInCapitalCity(human);

        std::unique_lock<std::shared_mutex> guard(m_mutex);

        auto cdIt = m_humanAskCooldownUntil.find(hGuidLow);
        if (cdIt != m_humanAskCooldownUntil.end() && cdIt->second > now)
            continue;

        auto offerIt = m_pendingHumanOffers.find(hGuidLow);
        if (offerIt != m_pendingHumanOffers.end() && offerIt->second.expiresAt > now)
            continue;

        CapitalRaidLfmCampaign* bestCamp = nullptr;
        uint32 bestMembers = 0;
        bool bestSameGuild = false;
        RaidRoleCounts bestCounts;
        ClassicRaidSpec const* bestSpec = nullptr;

        for (auto& [id, camp] : m_campaigns)
        {
            if (camp.team != hTeam || camp.state != CapitalRaidLfmState::Recruiting)
                continue;

            if (!camp.humanLeaderGuid.IsEmpty())
                continue;

            Player* bot = sObjectMgr.GetPlayer(camp.leaderGuid);
            if (!bot || !bot->IsInWorld())
                continue;

            bool const sameGuild = (hGuildId != 0 && bot->GetGuildId() == hGuildId);
            if (!humanInCapital && !sameGuild)
                continue;

            ClassicRaidSpec const* spec = FindRaidByMapId(camp.mapId);
            if (!spec)
                continue;

            Group* grp = bot->GetGroup();
            RaidRoleCounts counts = InspectRoleCounts(bot, grp);
            if (counts.members >= spec->targetSize || counts.hasHuman)
                continue;

            if (!PlayerFitsNeededRole(human, counts, *spec))
                continue;

            if (!bestCamp || (sameGuild && !bestSameGuild) || (sameGuild == bestSameGuild && counts.members > bestMembers))
            {
                bestCamp = &camp;
                bestMembers = counts.members;
                bestSameGuild = sameGuild;
                bestCounts = counts;
                bestSpec = spec;
            }
        }

        if (!bestCamp || !bestSpec)
            continue;

        PendingRaidHumanOffer offer;
        offer.campaignId = bestCamp->id;
        offer.leaderBotGuid = bestCamp->leaderGuid;
        offer.expiresAt = now + 90;
        m_pendingHumanOffers[hGuidLow] = offer;
        m_humanAskCooldownUntil[hGuidLow] = now + sPlayerbotAIConfig.capitalRaidLfmPlayerAskCooldown;
        bestCamp->humanHoldUntil = std::max<time_t>(bestCamp->humanHoldUntil, now + 60);

        std::string needed = FormatNeededRoles(bestCounts, *bestSpec);
        std::ostringstream oss;
        if (bestSameGuild)
        {
            oss << "LFM [" << bestCamp->displayName << "] " << bestCounts.members << "/" << bestSpec->targetSize
                << " (need " << needed << ") — guildies are forming up! Whisper 'lfm join' to hop in as "
                << FormatClassRoleHint(human) << " (or 'lfm pass').";
        }
        else
        {
            oss << "LFM [" << bestCamp->displayName << "] " << bestCounts.members << "/" << bestSpec->targetSize
                << " (need " << needed << ") — whisper 'lfm join' to hop in or 'lfm pass'.";
        }

        jobs.push_back({ bestCamp->leaderGuid, human->GetName(), oss.str() });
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

void CapitalRaidLfmMgr::RecruitRaidBots(time_t now)
{
    struct RecruitSlot
    {
        uint32 campaignId;
        Team team;
        ObjectGuid leaderBotGuid;
        ObjectGuid humanLeaderGuid;
        CapitalRaidLfmState state;
        uint32 mapId;
        uint32 targetSize;
        time_t expiresAt;
    };

    std::vector<RecruitSlot> needRecruits;
    std::unordered_set<uint32> reservedBotGuids;

    {
        std::shared_lock<std::shared_mutex> guard(m_mutex);
        for (auto const& [id, camp] : m_campaigns)
        {
            reservedBotGuids.insert(camp.leaderGuid.GetCounter());

            if (camp.state != CapitalRaidLfmState::Recruiting &&
                !(camp.state == CapitalRaidLfmState::HumanLeading && camp.autoFillEnabled))
                continue;

            uint32 const targetCap = (camp.state == CapitalRaidLfmState::Recruiting && now < camp.humanHoldUntil && camp.targetSize > 1)
                ? (camp.targetSize - 1)
                : camp.targetSize;

            needRecruits.push_back({ camp.id, camp.team, camp.leaderGuid, camp.humanLeaderGuid, camp.state, camp.mapId, targetCap, camp.expiresAt });
        }
    }

    if (needRecruits.empty())
        return;

    std::vector<Player*> soloAlliance;
    std::vector<Player*> soloHorde;

    sRandomPlayerbotMgr.ForEachPlayerbot([&](Player* bot)
    {
        if (!IsEligibleRaidBotBase(bot))
            return;

        if (bot->GetGroup() || bot->GetGroupInvite())
            return;

        if (reservedBotGuids.count(bot->GetGUIDLow()))
            return;

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai)
            return;

        if (!ai->CanAcquireGoalLease(GoalTier::DungeonOrRaid, GoalKind::RaidLfm))
            return;

        if (sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot))
            return;

        if (HasActiveRaidCommitment(bot))
            return;

        if (bot->GetTeam() == ALLIANCE)
            soloAlliance.push_back(bot);
        else if (bot->GetTeam() == HORDE)
            soloHorde.push_back(bot);
    });

    std::unordered_set<uint32> invitedThisTick;

    for (auto const& slot : needRecruits)
    {
        ClassicRaidSpec const* spec = FindRaidByMapId(slot.mapId);
        if (!spec)
            continue;

        Player* recruiterBot = sObjectMgr.GetPlayer(slot.leaderBotGuid);
        if (!recruiterBot || !recruiterBot->IsInWorld())
            continue;

        Player* actualInviter = recruiterBot;
        if (slot.state == CapitalRaidLfmState::HumanLeading)
        {
            actualInviter = sObjectMgr.GetPlayer(slot.humanLeaderGuid);
            if (!actualInviter || !actualInviter->IsInWorld() || !actualInviter->GetGroup())
                continue;
            if (!actualInviter->GetGroup()->IsLeader(actualInviter->GetObjectGuid()))
                continue;
        }

        Group* group = actualInviter->GetGroup();
        if (group && group->GetMembersCount() >= 2 && !group->IsRaidGroup())
            group->ConvertToRaid();

        // Wait for the initial 2-man conversion before inviting past 5.
        uint32 const maxInvitesPerTick = (group && group->IsRaidGroup()) ? 5u : 2u;
        uint32 const inviterGuildId = actualInviter->GetGuildId();
        uint32 const inviterMapId = actualInviter->GetMapId();

        RaidRoleCounts counts = InspectRoleCounts(actualInviter, group);
        auto& pool = (slot.team == ALLIANCE) ? soloAlliance : soloHorde;
        uint32 sentCount = 0;
        std::vector<uint32> invitedLeaseGuids;

        for (uint32 pass = 0; pass < maxInvitesPerTick; ++pass)
        {
            if (counts.members >= slot.targetSize)
                break;

            Player* bestCandidate = nullptr;
            int bestScore = -1;

            for (Player* candidate : pool)
            {
                if (!candidate || candidate == actualInviter || candidate == recruiterBot)
                    continue;
                if (invitedThisTick.count(candidate->GetGUIDLow()))
                    continue;
                if (candidate->GetGroup() || candidate->GetGroupInvite())
                    continue;
                if (candidate->GetBoundInstanceSaveForSelfOrGroup(slot.mapId))
                    continue;

                if (slot.state == CapitalRaidLfmState::HumanLeading)
                {
                    PlayerbotAI* candAi = candidate->GetPlayerbotAI();
                    if (!candAi || !candAi->GetSecurity()->CheckLevelFor(PlayerbotSecurityLevel::PLAYERBOT_SECURITY_INVITE, false, actualInviter))
                        continue;
                }

                if (!PlayerFitsNeededRole(candidate, counts, *spec))
                    continue;

                bool const isTank = PlayerbotAI::IsTank(candidate, false);
                bool const isHeal = PlayerbotAI::IsHeal(candidate, false);
                bool const sameGuild = (inviterGuildId != 0 && candidate->GetGuildId() == inviterGuildId);
                bool const inCapital = IsPlayerInCapitalCity(candidate);
                bool const sameContinent = (candidate->GetMapId() == inviterMapId);

                int score = 0;
                if (isTank)
                {
                    score = (counts.tanks < spec->minTanks) ? 300 : 120;
                    score += 15; // needed role match
                }
                else if (isHeal)
                {
                    score = (counts.healers < spec->minHealers) ? 280 : 110;
                    score += 15;
                }
                else
                {
                    bool const coreRolesMet = (counts.tanks >= spec->minTanks && counts.healers >= spec->minHealers);
                    score = coreRolesMet ? 90 : 30;
                    if (coreRolesMet)
                        score += 15;
                }

                if (sameGuild)
                {
                    score += 100;
                    GuildCulture gc;
                    if (sAutonomousGuildMgr.GetGuildCulture(inviterGuildId, gc) &&
                        gc.activeEventKind == GuildEventKind::GuildRaidNight &&
                        gc.activeEventTarget == static_cast<int32>(slot.mapId))
                        score += 30;
                }
                if (inCapital)
                    score += 40;
                if (sameContinent)
                    score += 25;

                // Social-aware raid recruiting: favor friends/dungeon buddies and raiders.
                int16 const affinity = sBotSocialMgr.GetAffinity(actualInviter->GetGUIDLow(), candidate->GetGUIDLow());
                score += std::clamp<int>(static_cast<int>(affinity) / 2, -20, 35);
                uint16 const pFlags = sBotSocialMgr.GetPlaystyleFlags(candidate->GetGUIDLow());
                if (pFlags & PlaystyleFlag::Raider)
                    score += 15;
                else if (pFlags & PlaystyleFlag::PvE_DungeonRat)
                    score += 8;

                if (PlayerbotAI* candAi = candidate->GetPlayerbotAI())
                {
                    if (candAi->GetGrouperType() == GrouperType::SOLO)
                        score -= 20;
                }

                if (!bestCandidate || score > bestScore)
                {
                    bestCandidate = candidate;
                    bestScore = score;
                }
            }

            if (!bestCandidate)
                break;

            Player* inviteSender = (group && group->IsRaidGroup() && group->IsAssistant(recruiterBot->GetObjectGuid()))
                ? recruiterBot
                : actualInviter;

            if (!SendGroupInvite(inviteSender, bestCandidate))
                break;

            invitedThisTick.insert(bestCandidate->GetGUIDLow());
            if (slot.state == CapitalRaidLfmState::Recruiting)
            {
                AcquireRaidLease(bestCandidate,
                    ComputeLeaseDurationSec(now, slot.expiresAt, sPlayerbotAIConfig.capitalRaidLfmRecruitTimeoutSec),
                    slot.mapId);
                invitedLeaseGuids.push_back(bestCandidate->GetGUIDLow());
            }
            ++sentCount;
            ++counts.members;
            if (PlayerbotAI::IsTank(bestCandidate, false))
                ++counts.tanks;
            else if (PlayerbotAI::IsHeal(bestCandidate, false))
                ++counts.healers;
            else
                ++counts.dps;

            // Update counts locally so next invite in this tick respects quotas.
            if (!group)
                break;
        }

        if (sentCount > 0)
        {
            std::unique_lock<std::shared_mutex> guard(m_mutex);
            auto it = m_campaigns.find(slot.campaignId);
            if (it != m_campaigns.end())
            {
                it->second.lastBotRecruitAt = now;
                if (Group* inviterGrp = actualInviter->GetGroup())
                    it->second.groupId = inviterGrp->GetId();
                for (uint32 gLow : invitedLeaseGuids)
                    m_pendingInviteLeases[gLow] = { slot.campaignId, now + 35 };
            }
        }
    }
}

void CapitalRaidLfmMgr::FinalizeDispatchToRaid(CapitalRaidLfmCampaign& camp, Group* group, time_t now, bool stripWorldBuffs)
{
    time_t const orderExpire = now + sPlayerbotAIConfig.capitalRaidLfmOrderDurationSec;
    time_t const graceUntil = now + sPlayerbotAIConfig.capitalRaidLfmStagingGraceSec;

    CapitalRaidOrder order{ camp.mapId, group->GetId(), camp.displayName, orderExpire, graceUntil };
    m_raidOrders[camp.leaderGuid.GetCounter()] = order;
    for (auto const& slot : group->GetMemberSlots())
        m_raidOrders[slot.guid.GetCounter()] = order;

    uint8 rallySpotIdx = 0;
    WorldPosition rallyPos = CapitalDungeonLfmMgr::SelectExteriorRallyPoint(camp.mapId, camp.team, group->GetId(), &rallySpotIdx);
    if (rallyPos)
    {
        m_groupRallyStates[group->GetId()] = ExteriorRallyState{ camp.mapId, group->GetId(), rallySpotIdx, rallyPos, 0, false };
        sLog.outDetail("CapitalRaidLfm: Assigned exterior rally #%u (%s) for raid grp %u -> %s (map %u at %.1f, %.1f, %.1f)",
            uint32(rallySpotIdx), camp.team == ALLIANCE ? "A" : "H", group->GetId(),
            camp.displayName.c_str(), camp.mapId, rallyPos.getX(), rallyPos.getY(), rallyPos.getZ());
    }

    camp.groupId = group->GetId();
    camp.state = CapitalRaidLfmState::Dispatched;
    camp.dispatchedAt = now;
    camp.stagingGraceUntil = graceUntil;
    camp.expiresAt = orderExpire;
    if (stripWorldBuffs)
        camp.worldBuffDone = true;
}

void CapitalRaidLfmMgr::AdvanceWorldBuffingAndDispatch(time_t now)
{
    struct WorldBuffStartJob
    {
        uint32 campId;
        uint32 mapId;
        time_t expiresAt;
        std::vector<ObjectGuid> memberGuids;
    };

    struct DispatchJob
    {
        uint32 campId;
        ObjectGuid leaderGuid;
        uint32 mapId;
        time_t expiresAt;
        std::string displayName;
        bool stripWorldBuffs;
        std::vector<ObjectGuid> memberGuids;
    };

    std::vector<WorldBuffStartJob> startBuffJobs;
    std::vector<DispatchJob> dispatchJobs;
    std::vector<ObjectGuid> leasesToRelease;
    std::vector<uint32> releaseGroupIds;
    std::vector<ObjectGuid> stripWorldBuffBots;
    std::vector<uint32> stripWorldBuffGroupIds;

    {
        std::unique_lock<std::shared_mutex> guard(m_mutex);

        auto releaseCampLeases = [&](CapitalRaidLfmCampaign const& camp, Group* grp)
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
            CapitalRaidLfmCampaign& camp = it->second;

            if (camp.state == CapitalRaidLfmState::Recruiting)
            {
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
                RaidRoleCounts counts = InspectRoleCounts(leader, group);
                if (counts.hasHuman)
                {
                    ++it;
                    continue;
                }

                bool const meetsMin = group &&
                    counts.members >= camp.minZoneIn &&
                    counts.tanks >= camp.minTanks &&
                    counts.healers >= camp.minHealers;

                bool const fullReady = meetsMin && counts.members >= camp.targetSize;
                bool const stalledReady = meetsMin &&
                    (now >= camp.expiresAt ||
                     (camp.lastBotRecruitAt > 0 && (now - camp.lastBotRecruitAt) >= 45 && (now - camp.createdAt) >= 120));

                if (fullReady || stalledReady)
                {
                    if (group && group->GetMembersCount() >= 2 && !group->IsRaidGroup())
                        group->ConvertToRaid();

                    if (sPlayerbotAIConfig.capitalRaidLfmGatherWorldBuffs && !camp.worldBuffDone)
                    {
                        camp.state = CapitalRaidLfmState::WorldBuffing;
                        camp.worldBuffStartedAt = now;
                        camp.expiresAt = now + 600;
                        camp.worldBuffPeakCount = 0;

                        WorldBuffStartJob wbJob;
                        wbJob.campId = camp.id;
                        wbJob.mapId = camp.mapId;
                        wbJob.expiresAt = camp.expiresAt;
                        for (auto const& slot : group->GetMemberSlots())
                            wbJob.memberGuids.push_back(slot.guid);
                        startBuffJobs.push_back(std::move(wbJob));

                        sLog.outDetail("CapitalRaidLfm: Raid #%u <%s> (%u/%u, T:%u H:%u) entering WorldBuffing for %s",
                            camp.id, leader->GetName(), counts.members, camp.targetSize,
                            counts.tanks, counts.healers, camp.displayName.c_str());
                    }
                    else
                    {
                        DispatchJob dj;
                        dj.campId = camp.id;
                        dj.leaderGuid = camp.leaderGuid;
                        dj.mapId = camp.mapId;
                        dj.displayName = camp.displayName;
                        dj.stripWorldBuffs = false;
                        for (auto const& slot : group->GetMemberSlots())
                            dj.memberGuids.push_back(slot.guid);

                        FinalizeDispatchToRaid(camp, group, now, false);
                        dj.expiresAt = camp.expiresAt;
                        dispatchJobs.push_back(std::move(dj));

                        sLog.outDetail("CapitalRaidLfm: Dispatched raid #%u <%s> (%u/%u, T:%u H:%u) to %s (map %u)",
                            camp.id, leader->GetName(), counts.members, camp.targetSize,
                            counts.tanks, counts.healers, camp.displayName.c_str(), camp.mapId);
                    }
                    ++it;
                    continue;
                }

                if (now >= camp.expiresAt)
                {
                    sLog.outDetail("CapitalRaidLfm: Recruiting campaign #%u <%s> for %s timed out at %u/%u (T:%u H:%u)",
                        camp.id, leader->GetName(), camp.displayName.c_str(),
                        counts.members, camp.targetSize, counts.tanks, counts.healers);
                    releaseCampLeases(camp, group);
                    it = m_campaigns.erase(it);
                    continue;
                }
            }
            else if (camp.state == CapitalRaidLfmState::WorldBuffing)
            {
                Player* leader = sObjectMgr.GetPlayer(camp.leaderGuid);
                Group* group = leader ? leader->GetGroup() : nullptr;
                if (!leader || !leader->IsInWorld() || !group || group->GetMembersCount() < camp.minZoneIn)
                {
                    if (group)
                    {
                        for (auto const& slot : group->GetMemberSlots())
                            stripWorldBuffBots.push_back(slot.guid);
                    }
                    else if (camp.groupId != 0)
                    {
                        stripWorldBuffGroupIds.push_back(camp.groupId);
                    }
                    releaseCampLeases(camp, group);
                    it = m_campaigns.erase(it);
                    continue;
                }

                bool const timedOut = (now - camp.worldBuffStartedAt) >= 600;
                uint32 doneCount = 0;
                uint32 totalBots = 0;
                uint32 totalBuffs = 0;

                for (auto const& slot : group->GetMemberSlots())
                {
                    Player* m = sObjectMgr.GetPlayer(slot.guid);
                    if (!m || !m->IsInWorld() || m->isRealPlayer())
                        continue;

                    PlayerbotAI* mAi = m->GetPlayerbotAI();
                    if (!mAi || mAi->HasRealPlayerMaster())
                        continue;

                    ++totalBots;
                    totalBuffs += CountWorldBuffsOnPlayer(m);

                    bool stepDone = !mAi->HasStrategy("wbuff travel", BotState::BOT_STATE_NON_COMBAT);
                    if (!stepDone)
                    {
                        if (AiObjectContext* ctx = mAi->GetAiObjectContext())
                        {
                            uint8 step = ctx->GetValue<uint8>("world buff travel step")->Get();
                            if (step == static_cast<uint8>(WorldBuffTravelStep::STEP_DONE))
                                stepDone = true;
                        }
                    }
                    if (stepDone)
                        ++doneCount;
                }

                if (totalBuffs > camp.worldBuffPeakCount)
                    camp.worldBuffPeakCount = totalBuffs;

                // Never loop: if timeout hits, all bots finished STEP_DONE, or buffs dropped significantly after being gained,
                // immediately strip -wbuff travel & forced travel targets and dispatch.
                bool const buffLost = (camp.worldBuffPeakCount >= 4 && totalBuffs + 3 <= camp.worldBuffPeakCount && (now - camp.worldBuffStartedAt) >= 30);
                bool const allDone = (totalBots > 0 && doneCount >= totalBots);

                if (timedOut || allDone || buffLost)
                {
                    DispatchJob dj;
                    dj.campId = camp.id;
                    dj.leaderGuid = camp.leaderGuid;
                    dj.mapId = camp.mapId;
                    dj.displayName = camp.displayName;
                    dj.stripWorldBuffs = true;
                    for (auto const& slot : group->GetMemberSlots())
                        dj.memberGuids.push_back(slot.guid);

                    FinalizeDispatchToRaid(camp, group, now, true);
                    dj.expiresAt = camp.expiresAt;
                    dispatchJobs.push_back(std::move(dj));

                    sLog.outDetail("CapitalRaidLfm: Raid #%u WorldBuffing -> Dispatched (%s, %u/%u done, buffs=%u peak=%u) for %s",
                        camp.id, timedOut ? "timeout" : (buffLost ? "buff-lost" : "complete"),
                        doneCount, totalBots, totalBuffs, camp.worldBuffPeakCount, camp.displayName.c_str());
                }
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
    for (uint32 grpId : stripWorldBuffGroupIds)
    {
        if (Group* grp = sObjectMgr.GetGroupById(grpId))
        {
            for (auto const& slot : grp->GetMemberSlots())
                stripWorldBuffBots.push_back(slot.guid);
        }
    }
    ReleaseRaidLeases(leasesToRelease);
    for (ObjectGuid const& botGuid : stripWorldBuffBots)
    {
        if (Player* m = sObjectMgr.GetPlayer(botGuid))
            StripWorldBuffTravelAndClearForcedTarget(m);
    }

    for (auto const& job : startBuffJobs)
    {
        uint32 const leaseDur = ComputeLeaseDurationSec(now, job.expiresAt, 600u);
        for (ObjectGuid const& guid : job.memberGuids)
        {
            Player* m = sObjectMgr.GetPlayer(guid);
            if (!m || !m->IsInWorld() || m->isRealPlayer())
                continue;

            PlayerbotAI* mAi = m->GetPlayerbotAI();
            if (!mAi || mAi->HasRealPlayerMaster())
                continue;

            // Renew RaidLfm before adding +wbuff travel so RaidLfm remains the active Tier 7 lease during WorldBuffing.
            AcquireRaidLease(m, leaseDur, job.mapId);

            if (!mAi->HasStrategy("wbuff travel", BotState::BOT_STATE_NON_COMBAT))
                mAi->ChangeStrategy("+wbuff travel", BotState::BOT_STATE_NON_COMBAT);
        }
    }

    for (auto const& job : dispatchJobs)
    {
        uint32 const leaseDur = ComputeLeaseDurationSec(now, job.expiresAt, sPlayerbotAIConfig.capitalRaidLfmOrderDurationSec);
        for (ObjectGuid const& guid : job.memberGuids)
        {
            Player* member = sObjectMgr.GetPlayer(guid);
            if (!member)
                continue;

            if (job.stripWorldBuffs)
                StripWorldBuffTravelAndClearForcedTarget(member);

            LeaveBattlegroundQueueIfQueued(member);
            AcquireRaidLease(member, leaseDur, job.mapId);
        }

        Player* oldLeader = sObjectMgr.GetPlayer(job.leaderGuid);
        if (!oldLeader || !oldLeader->IsInWorld())
            continue;

        Group* group = oldLeader->GetGroup();
        if (!group)
            continue;

        if (group->GetMembersCount() >= 2 && !group->IsRaidGroup())
            group->ConvertToRaid();

        Player* newLeader = PromoteRaidTankLeaderIfBotOnly(group, oldLeader);
        if (newLeader && newLeader != oldLeader)
        {
            {
                std::unique_lock<std::shared_mutex> guard(m_mutex);
                auto it = m_campaigns.find(job.campId);
                if (it != m_campaigns.end())
                    it->second.leaderGuid = newLeader->GetObjectGuid();
            }

            sLog.outDetail("CapitalRaidLfm: Promoted tank <%s> to lead %s raid #%u (was <%s>)",
                newLeader->GetName(), job.displayName.c_str(), job.campId, oldLeader->GetName());
        }

        Player* effectiveLeader = newLeader ? newLeader : oldLeader;
        ConfigureRaidRolesAndFollowers(group, effectiveLeader);
        EnsureBotMcQuintessence(effectiveLeader, job.mapId);
    }
}

bool CapitalRaidLfmMgr::HandleLfmJoin(Player* bot, Player* requester)
{
    if (!bot || !requester || !bot->IsInWorld() || !requester->IsInWorld())
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    if (!sPlayerbotAIConfig.capitalRaidLfmEnabled)
    {
        ai->Whisper("Raid LFM is currently disabled.", requester->GetName());
        return false;
    }

    if (requester->GetTeam() != bot->GetTeam())
        return false;

    if (requester->GetLevel() < DEFAULT_MAX_LEVEL)
    {
        ai->Whisper("You need to be level 60 to join a raid campaign.", requester->GetName());
        return false;
    }

    if (requester->InBattleGround() || requester->InBattleGroundQueue() || requester->IsDead())
    {
        ai->Whisper("You need to be alive and out of battlegrounds to join a raid.", requester->GetName());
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
    std::string raidName;
    bool hadPendingOffer = false;

    {
        std::shared_lock<std::shared_mutex> guard(m_mutex);

        Group* botGroup = bot->GetGroup();
        for (auto const& [id, camp] : m_campaigns)
        {
            if (camp.state != CapitalRaidLfmState::Recruiting)
                continue;

            if (camp.leaderGuid == bot->GetObjectGuid() || (botGroup && camp.groupId == botGroup->GetId()))
            {
                matchedCampId = id;
                recruiterGuid = camp.leaderGuid;
                raidName = camp.displayName;
                break;
            }
        }

        auto offerIt = m_pendingHumanOffers.find(requester->GetGUIDLow());
        if (offerIt != m_pendingHumanOffers.end() && offerIt->second.expiresAt > now)
        {
            if (offerIt->second.leaderBotGuid == bot->GetObjectGuid() || offerIt->second.campaignId == matchedCampId)
            {
                hadPendingOffer = true;
                if (!matchedCampId)
                {
                    auto cIt = m_campaigns.find(offerIt->second.campaignId);
                    if (cIt != m_campaigns.end() && cIt->second.state == CapitalRaidLfmState::Recruiting)
                    {
                        matchedCampId = cIt->second.id;
                        recruiterGuid = cIt->second.leaderGuid;
                        raidName = cIt->second.displayName;
                    }
                }
            }
        }
    }

    if (!matchedCampId)
        return false;

    Player* recruiter = sObjectMgr.GetPlayer(recruiterGuid);
    if (!recruiter || !recruiter->IsInWorld())
    {
        ai->Whisper("That raid just wrapped up - whisper 'lfm list' to see other active runs!", requester->GetName());
        return false;
    }

    Group* grp = recruiter->GetGroup();
    if (grp && grp->IsMember(requester->GetObjectGuid()))
    {
        ai->Whisper("You're already in our " + raidName + " raid!", requester->GetName());
        return true;
    }

    if (grp && grp->GetMembersCount() >= 2 && !grp->IsRaidGroup())
        grp->ConvertToRaid();

    if (grp && grp->IsFull())
    {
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
                    std::unique_lock<std::shared_mutex> guard(m_mutex);
                    RemoveOrderLocked(dropGuid.GetCounter());
                    m_pendingInviteLeases.erase(dropGuid.GetCounter());
                }
                ReleaseRaidLeases({ dropGuid });
            }
        }

        if (grp->IsFull())
        {
            ai->Whisper("Sorry, our " + raidName + " raid just filled! Whisper 'lfm list' to see other runs.", requester->GetName());
            return false;
        }
    }

    if (!SendGroupInvite(recruiter, requester))
    {
        ai->Whisper("Couldn't send the raid invite right now - make sure you aren't grouped and try 'lfm join' again.", requester->GetName());
        return false;
    }

    {
        std::unique_lock<std::shared_mutex> guard(m_mutex);
        auto it = m_campaigns.find(matchedCampId);
        if (it != m_campaigns.end())
        {
            it->second.humanLeaderGuid = requester->GetObjectGuid();
            it->second.humanHoldUntil = std::max<time_t>(it->second.humanHoldUntil, now + 60);
        }
        m_pendingHumanOffers.erase(requester->GetGUIDLow());
    }

    if (PlayerbotAI* recAi = recruiter->GetPlayerbotAI())
        recAi->Whisper("Sending raid invite for " + raidName + "! I'll pass you raid lead as soon as you accept.", requester->GetName());

    return true;
}

bool CapitalRaidLfmMgr::HandleLfmPass(Player* bot, Player* requester)
{
    if (!bot || !requester)
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    time_t const now = time(nullptr);
    bool matched = false;
    {
        std::unique_lock<std::shared_mutex> guard(m_mutex);
        auto offerIt = m_pendingHumanOffers.find(requester->GetGUIDLow());
        if (offerIt != m_pendingHumanOffers.end())
        {
            matched = true;
            auto campIt = m_campaigns.find(offerIt->second.campaignId);
            if (campIt != m_campaigns.end())
                campIt->second.humanHoldUntil = 0;
            m_pendingHumanOffers.erase(offerIt);
        }
        m_humanAskCooldownUntil[requester->GetGUIDLow()] = now + sPlayerbotAIConfig.capitalRaidLfmPlayerDeclineCd;
    }

    if (matched)
        ai->Whisper("No worries, I'll take you off the raid LFM list for a while - good luck out there!", requester->GetName());
    return matched;
}

void CapitalRaidLfmMgr::AppendLfmStatusLines(Player* bot, Player* requester)
{
    if (!bot || !requester || !sPlayerbotAIConfig.capitalRaidLfmEnabled)
        return;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return;

    struct RaidView
    {
        std::string leaderName;
        std::string displayName;
        uint32 members;
        uint32 targetSize;
        std::string needed;
        bool sameGuild;
    };

    std::vector<RaidView> views;
    Team const team = requester->GetTeam();
    uint32 const reqGuildId = requester->GetGuildId();

    {
        std::shared_lock<std::shared_mutex> guard(m_mutex);
        for (auto const& [id, camp] : m_campaigns)
        {
            if (camp.team != team || camp.state != CapitalRaidLfmState::Recruiting)
                continue;

            Player* leader = sObjectMgr.GetPlayer(camp.leaderGuid);
            if (!leader || !leader->IsInWorld())
                continue;

            ClassicRaidSpec const* spec = FindRaidByMapId(camp.mapId);
            if (!spec)
                continue;

            RaidRoleCounts counts = InspectRoleCounts(leader, leader->GetGroup());
            if (counts.members >= spec->targetSize)
                continue;

            bool const sameGuild = (reqGuildId != 0 && leader->GetGuildId() == reqGuildId);
            views.push_back({ leader->GetName(), camp.displayName, counts.members, spec->targetSize, FormatNeededRoles(counts, *spec), sameGuild });
        }
    }

    if (views.empty())
        return;

    std::ostringstream header;
    header << "Active raid LFM campaigns (" << views.size() << "):";
    ai->Whisper(header.str(), requester->GetName());

    for (auto const& v : views)
    {
        std::ostringstream line;
        line << "  " << (v.sameGuild ? "[Guild] " : "") << "[" << v.displayName << "] "
             << v.members << "/" << v.targetSize << " (need " << v.needed << ") - /w " << v.leaderName << " lfm join";
        ai->Whisper(line.str(), requester->GetName());
    }
}

bool CapitalRaidLfmMgr::HandleLfmStatus(Player* bot, Player* requester)
{
    if (!bot || !requester)
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    if (!sPlayerbotAIConfig.capitalRaidLfmEnabled)
    {
        ai->Whisper("Raid LFM is currently disabled.", requester->GetName());
        return true;
    }

    AppendLfmStatusLines(bot, requester);
    return true;
}

bool CapitalRaidLfmMgr::HandleLfmStop(Player* bot, Player* requester)
{
    if (!bot || !requester)
        return false;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    bool stopped = false;
    std::string raidName;

    {
        std::unique_lock<std::shared_mutex> guard(m_mutex);
        Group* reqGroup = requester->GetGroup();
        for (auto& [id, camp] : m_campaigns)
        {
            if (camp.humanLeaderGuid == requester->GetObjectGuid() ||
                (reqGroup && camp.groupId == reqGroup->GetId() && reqGroup->IsLeader(requester->GetObjectGuid())))
            {
                camp.autoFillEnabled = false;
                raidName = camp.displayName;
                stopped = true;
            }
        }
    }

    if (stopped)
        ai->Whisper("Got it - stopped recruiting more bots for " + raidName + ".", requester->GetName());

    return stopped;
}
