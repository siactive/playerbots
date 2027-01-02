#include "PlayerbotMgr.h"
#include "playerbot/playerbot.h"
#include <stdarg.h>
#include <algorithm>
#include <iomanip>

#include "playerbot/AiFactory.h"

#include "MotionGenerators/MovementGenerator.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"
#include "strategy/values/LastMovementValue.h"
#include "strategy/actions/LogLevelAction.h"
#include "strategy/actions/SayAction.h"
#include "strategy/actions/EmoteAction.h"
#include "strategy/values/LastSpellCastValue.h"
#include "LootObjectStack.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "PlayerbotAI.h"
#include "playerbot/PlayerbotFactory.h"
#include "PlayerbotSecurity.h"
#include "Groups/Group.h"
#include "Entities/Pet.h"
#include "Spells/SpellAuras.h"
#include "Spells/SpellMgr.h"
#include "PlayerbotDbStore.h"
#include "strategy/values/PositionValue.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/TravelMgr.h"
#include "Chat/Channel.h"
#include "Movement/MoveSplineInitArgs.h"
#include "Maps/InstanceData.h"
#include "Maps/BotSenseState.h"
#include "ChatHelper.h"
#include "strategy/values/BudgetValues.h"
#include "strategy/values/MountValues.h"
#include "Social/SocialMgr.h"
#include "PlayerbotTextMgr.h"
#include "RandomItemMgr.h"
#include "strategy/ItemVisitors.h"
#include "strategy/values/LootValues.h"
#include "strategy/values/AttackersValue.h"
#include "strategy/values/PossibleTargetsValue.h"
#include "Entities/Transports.h"
#include "playerbot/TransportTrace.h"
#include "strategy/actions/MovementActions.h"
#include "playerbot/MapTickProfiler.h"
#include "Guilds/GuildMgr.h"
#include "Chat/ChannelMgr.h"
#include "PlayerbotLLMInterface.h"
#include "playerbot/AutonomousGuildMgr.h"
#include "playerbot/BossEncounterDriver.h"
#include "strategy/values/Stances.h"

#include <boost/algorithm/string.hpp>
#include <cctype>
#include <cstring>
#include <sstream>

#include "BattleGround/BattleGroundAV.h"


#ifdef BUILD_ELUNA
#include "LuaEngine/LuaEngine.h"
#endif
#include "AI/ScriptDevAI/ScriptDevAIMgr.h"
#include "strategy/values/GuildValues.h"

using namespace ai;

std::vector<std::string>& split(const std::string &s, char delim, std::vector<std::string> &elems);
std::vector<std::string> split(const std::string &s, char delim);
char * strstri (std::string str1, std::string str2);
uint64 extractGuid(WorldPacket& packet);
std::string &trim(std::string &s);

std::set<std::string> PlayerbotAI::unsecuredCommands;

uint32 PlayerbotChatHandler::extractQuestId(std::string str)
{
    // ChatHandler::Extract* uses strtok, which is not safe from map threads
    size_t pos = str.find("|Hquest:");
    if (pos != std::string::npos)
        return static_cast<uint32>(strtoul(str.c_str() + pos + 8, nullptr, 10));

    if (!str.empty() && str[0] >= '0' && str[0] <= '9')
        return static_cast<uint32>(strtoul(str.c_str(), nullptr, 10));

    return 0;
}

void PacketHandlingHelper::AddHandler(uint16 opcode, std::string handler, bool shouldDelay)
{
    handlers[opcode] = handler;
    delay[opcode] = shouldDelay;
    if (opcode < kMaxFastOpcode)
        handlerMask.set(opcode);
}

void PacketHandlingHelper::Handle(ExternalEventHelper &helper)
{
    std::unique_lock<std::mutex> lock(m_botPacketMutex, std::try_to_lock);
    if (!lock.owns_lock() || queue.empty()) //Packets do not have to be handled now. Handle them later.
        return;

    std::stack<WorldPacket> delayed;

    while (!queue.empty())
    {
        if (!helper.HandlePacket(handlers, queue.top()))
            if(delay[queue.top().GetOpcode()])
                delayed.push(std::move(queue.top()));
        queue.pop();
    }

    queue.swap(delayed);
}

void PacketHandlingHelper::AddPacket(const WorldPacket& packet)
{
    if (packet.empty() && packet.GetOpcode() != MSG_RAID_READY_CHECK)
        return;

    uint16 const opcode = packet.GetOpcode();
    if (opcode < kMaxFastOpcode && !handlerMask.test(opcode))
        return;

    m_botPacketMutex.lock(); //We are going to add packets. Stop any new handling and add them.

	if (handlers.find(opcode) != handlers.end())
        queue.push(WorldPacket(packet));

    m_botPacketMutex.unlock();
}

PlayerbotAI::PlayerbotAI() : PlayerbotAIBase(), bot(NULL), aiObjectContext(NULL),
    currentEngine(NULL), chatHelper(this), chatFilter(this), accountId(0), security(NULL), master(NULL), currentState(BotState::BOT_STATE_NON_COMBAT), faceTargetUpdateDelay(0), jumpTime(0), fallAfterJump(false)
{
    for (uint8 i = 0 ; i < (uint8)BotState::BOT_STATE_ALL; i++)
        engines[i] = NULL;

    for (int i = 0; i < MAX_ACTIVITY_TYPE; i++)
    {
        allowActiveCheckTimer[i] = time(nullptr);
        allowActive[i] = false;
    }
}

PlayerbotAI::PlayerbotAI(Player* bot) :
    PlayerbotAIBase(), chatHelper(this), chatFilter(this), security(bot), master(NULL), faceTargetUpdateDelay(0), jumpTime(0), fallAfterJump(false)
{
    this->bot = bot;
    if (!bot->isTaxiCheater() && HasCheat(BotCheatMask::taxi))
        bot->SetTaxiCheater(true);

    for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; i++)
        engines[i] = NULL;

    for (int i = 0; i < MAX_ACTIVITY_TYPE; i++)
    {
        allowActiveCheckTimer[i] = time(nullptr);
        allowActive[i] = false;
    }

	accountId = sObjectMgr.GetPlayerAccountIdByGUID(bot->GetObjectGuid());

    aiObjectContext = AiFactory::createAiObjectContext(bot, this);

    UpdateTalentSpec();

    engines[(uint8)BotState::BOT_STATE_COMBAT] = AiFactory::createCombatEngine(bot, this, aiObjectContext);
    engines[(uint8)BotState::BOT_STATE_NON_COMBAT] = AiFactory::createNonCombatEngine(bot, this, aiObjectContext);
    engines[(uint8)BotState::BOT_STATE_DEAD] = AiFactory::createDeadEngine(bot, this, aiObjectContext);
    engines[(uint8)BotState::BOT_STATE_REACTION] = reactionEngine = AiFactory::createReactionEngine(bot, this, aiObjectContext);

    StanceValue* stanceValue = (StanceValue*)aiObjectContext->GetValue<Stance*>("stance");

    if (stanceValue)
    {
        if (IsTank(bot))
            stanceValue->Load("turnback");
        else if (!IsRanged(bot))
            stanceValue->Load("behind");
        else
            stanceValue->Load("near");
    }

    for (uint8 e = 0; e < (uint8)BotState::BOT_STATE_ALL; e++)
    {
        engines[e]->initMode = false;
        engines[e]->Init();
    }
    RefreshDebugActionLogging();

    // Action history listeners. Engines own and delete these (ActionExecutionListeners dtor).
    engines[(uint8)BotState::BOT_STATE_COMBAT]->AddActionExecutionListener(new ActionHistoryListener(this, false));
    engines[(uint8)BotState::BOT_STATE_NON_COMBAT]->AddActionExecutionListener(new ActionHistoryListener(this, false));
    engines[(uint8)BotState::BOT_STATE_DEAD]->AddActionExecutionListener(new ActionHistoryListener(this, false));
    engines[(uint8)BotState::BOT_STATE_REACTION]->AddActionExecutionListener(new ActionHistoryListener(this, true));

    currentEngine = engines[(uint8)BotState::BOT_STATE_NON_COMBAT];
    currentState = BotState::BOT_STATE_NON_COMBAT;

    botOutgoingPacketHandlers.AddHandler(SMSG_PETITION_SHOW_SIGNATURES, "petition offer");
    botOutgoingPacketHandlers.AddHandler(SMSG_BATTLEFIELD_STATUS, "bg status");
    botOutgoingPacketHandlers.AddHandler(SMSG_GROUP_INVITE, "group invite");
    botOutgoingPacketHandlers.AddHandler(SMSG_GUILD_INVITE, "guild accept");
    botOutgoingPacketHandlers.AddHandler(SMSG_BUY_FAILED, "buy failed");
    botOutgoingPacketHandlers.AddHandler(SMSG_GROUP_SET_LEADER, "group set leader");
    botOutgoingPacketHandlers.AddHandler(SMSG_FORCE_RUN_SPEED_CHANGE, "check mount state");
    // shouldDelay=true: ExternalEventHelper::HandlePacket() returns false when the 'resurrect request'
    // trigger already holds an unconsumed event, and PacketHandlingHelper::Handle() only re-queues a
    // packet on false when the opcode was registered with shouldDelay. Without it the request is
    // dropped outright, so a corpse that is busy that tick never accepts and never gets resurrected.
    botOutgoingPacketHandlers.AddHandler(SMSG_RESURRECT_REQUEST, "resurrect request", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_TRADE_STATUS, "trade status");
    botOutgoingPacketHandlers.AddHandler(SMSG_LOOT_RESPONSE, "loot response", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_QUESTUPDATE_ADD_KILL, "quest update add kill", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_QUESTUPDATE_ADD_ITEM, "quest update add item", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_QUESTUPDATE_FAILED, "quest update failed", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_QUESTUPDATE_FAILEDTIMER, "quest update failed timer", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_QUESTUPDATE_COMPLETE, "quest update complete", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_ITEM_PUSH_RESULT, "item push result", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_PARTY_COMMAND_RESULT, "party command");
    botOutgoingPacketHandlers.AddHandler(SMSG_LEVELUP_INFO, "levelup", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_LOG_XPGAIN, "xpgain", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_PVP_CREDIT, "honorgain", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_TEXT_EMOTE, "receive text emote");
    botOutgoingPacketHandlers.AddHandler(SMSG_EMOTE, "receive emote");
    botOutgoingPacketHandlers.AddHandler(SMSG_LOOT_START_ROLL, "loot start roll", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_LOOT_ROLL_WON, "loot roll won", true);
    botOutgoingPacketHandlers.AddHandler(SMSG_SUMMON_REQUEST, "summon request");
    botOutgoingPacketHandlers.AddHandler(MSG_RAID_READY_CHECK, "ready check");
    botOutgoingPacketHandlers.AddHandler(SMSG_QUEST_CONFIRM_ACCEPT, "confirm quest");
    botOutgoingPacketHandlers.AddHandler(SMSG_QUESTGIVER_QUEST_DETAILS, "quest details");   


    botOutgoingPacketHandlers.AddHandler(SMSG_CAST_RESULT, "cast failed");
    botOutgoingPacketHandlers.AddHandler(SMSG_DUEL_REQUESTED, "duel requested");
    botOutgoingPacketHandlers.AddHandler(SMSG_INVENTORY_CHANGE_FAILURE, "inventory change failure");

    sBossEncounterDriver.EnsureInitialized();

    if (!HasRealPlayerMaster() && bot->GetFreeTalentPoints() > 0)
    {
        DoSpecificAction("auto talents");
    }
}

PlayerbotAI::~PlayerbotAI()
{
    ReleaseAllGoalLeases(ai::GoalKind::None);

    if (m_cachedSquad && bot)
        m_cachedSquad->ClearIncomingHealFrom(bot->GetObjectGuid());
    m_cachedSquad.reset();
    m_cachedSquadKey = ai::SquadBoardKey{};

    if (indexedMasterGuid && bot)
        sRandomPlayerbotMgr.UpdateBotMasterIndex(bot->GetGUIDLow(), indexedMasterGuid, 0);

    for (uint8 i = 0 ; i < (uint8)BotState::BOT_STATE_ALL; i++)
    {
        if (engines[i])
            delete engines[i];
    }

    if (aiObjectContext)
        delete aiObjectContext;
}

void PlayerbotAI::EnsureMasterPacketHandlersInitialized()
{
    std::call_once(m_masterPacketHandlersOnce, [this]()
    {
        masterIncomingPacketHandlers.AddHandler(CMSG_GAMEOBJ_USE, "use game object");
        masterIncomingPacketHandlers.AddHandler(CMSG_AREATRIGGER, "area trigger");
        masterIncomingPacketHandlers.AddHandler(CMSG_LOOT_ROLL, "loot roll", true);
        masterIncomingPacketHandlers.AddHandler(CMSG_GOSSIP_HELLO, "gossip hello");
        masterIncomingPacketHandlers.AddHandler(CMSG_QUESTGIVER_HELLO, "gossip hello");
        masterIncomingPacketHandlers.AddHandler(CMSG_QUESTGIVER_COMPLETE_QUEST, "complete quest");
        masterIncomingPacketHandlers.AddHandler(CMSG_QUESTGIVER_ACCEPT_QUEST, "accept quest");
        masterIncomingPacketHandlers.AddHandler(CMSG_QUEST_CONFIRM_ACCEPT, "confirm quest");
        masterIncomingPacketHandlers.AddHandler(CMSG_ACTIVATETAXI, "activate taxi");
        masterIncomingPacketHandlers.AddHandler(CMSG_ACTIVATETAXIEXPRESS, "activate taxi");
        masterIncomingPacketHandlers.AddHandler(CMSG_TAXICLEARALLNODES, "taxi done");
        masterIncomingPacketHandlers.AddHandler(CMSG_TAXICLEARNODE, "taxi done");
        masterIncomingPacketHandlers.AddHandler(CMSG_GROUP_UNINVITE, "uninvite");
        masterIncomingPacketHandlers.AddHandler(CMSG_GROUP_UNINVITE_GUID, "uninvite guid");
        masterIncomingPacketHandlers.AddHandler(CMSG_PUSHQUESTTOPARTY, "quest share");
        masterIncomingPacketHandlers.AddHandler(CMSG_CAST_SPELL, "see spell");
        masterIncomingPacketHandlers.AddHandler(CMSG_REPOP_REQUEST, "release spirit");
        masterIncomingPacketHandlers.AddHandler(CMSG_RECLAIM_CORPSE, "revive from corpse");

        masterOutgoingPacketHandlers.AddHandler(SMSG_PARTY_COMMAND_RESULT, "party command");
        m_masterPacketHandlersInit.store(true, std::memory_order_release);
    });
}

void PlayerbotAI::SetMaster(Player* master)
{
    bool const hadRealMaster = HasRealPlayerMaster();
    this->master = master;
    bool const hasRealMaster = HasRealPlayerMaster();
    if (hasRealMaster)
    {
        EnsureMasterPacketHandlersInitialized();
        if (!hadRealMaster && !ai::IsInParallelBotSense())
            ReleaseAllGoalLeases(ai::GoalKind::HumanMaster);
    }
    uint32 newGuid = master ? master->GetGUIDLow() : 0;
    if (indexedMasterGuid != newGuid && bot)
    {
        sRandomPlayerbotMgr.UpdateBotMasterIndex(bot->GetGUIDLow(), indexedMasterGuid, newGuid);
        indexedMasterGuid = newGuid;
    }
}

ai::GoalTier PlayerbotAI::GetActiveGoalTier() const
{
    if (HasRealPlayerMaster())
        return ai::GoalTier::HumanMaster;

    uint32 const nowSec = ai::NowGoalLeaseSec();
    ai::GoalTier tier = m_goalLease.GetTier(nowSec);

    if (bot && bot->InBattleGround() && tier < ai::GoalTier::DungeonOrRaid)
        tier = ai::GoalTier::DungeonOrRaid;

    if (tier < ai::GoalTier::TownErrand && m_townPlan.IsActive(nowSec))
        tier = ai::GoalTier::TownErrand;

    return tier;
}

bool PlayerbotAI::CanAcquireGoalLease(ai::GoalTier candidateTier, ai::GoalKind candidateKind) const
{
    uint32 const nowSec = ai::NowGoalLeaseSec();
    ai::GoalTier const activeTier = GetActiveGoalTier();

    if (HasRealPlayerMaster())
        return candidateKind == ai::GoalKind::HumanMaster || candidateTier == ai::GoalTier::HumanMaster;

    bool const sameKind = (candidateKind != ai::GoalKind::None &&
                           m_goalLease.kind == candidateKind &&
                           m_goalLease.IsActive(nowSec));
    bool const sameTownPlan = (candidateKind == ai::GoalKind::TownErrandPlan &&
                               m_townPlan.IsActive(nowSec));

    if (sameKind || sameTownPlan)
        return candidateTier >= activeTier || (sameKind && m_goalLease.tier >= activeTier);

    if (activeTier == ai::GoalTier::IdleOrWander)
        return true;

    return candidateTier > activeTier;
}

uint64 PlayerbotAI::TryAcquireGoalLease(ai::GoalKind kind, ai::GoalTier tier, uint32 durationSec, uint32 mapId, int32 targetEntry, uint32 areaId)
{
    if (kind == ai::GoalKind::None || ai::IsInParallelBotSense())
        return 0;

    if (!CanAcquireGoalLease(tier, kind))
        return 0;

    uint32 const nowSec = ai::NowGoalLeaseSec();
    if (!m_goalLease.IsEmpty())
    {
        ai::GoalLease const displaced = m_goalLease;
        bool const wasDifferentOwner = (displaced.kind != kind);
        m_goalLease.Clear();
        if (wasDifferentOwner)
        {
            if (displaced.kind == ai::GoalKind::TownErrandPlan)
                m_townPlan.Clear();
            ai::NotifyGoalLeasePreempted(bot, displaced, kind);
        }
    }
    else if (kind != ai::GoalKind::TownErrandPlan && !m_townPlan.IsEmpty())
    {
        m_townPlan.Clear();
    }

    m_goalLease.kind          = kind;
    m_goalLease.tier          = tier;
    m_goalLease.token         = ai::AllocateGoalLeaseToken();
    m_goalLease.acquiredAtSec = nowSec;
    m_goalLease.expiresAtSec  = (durationSec > 0) ? (nowSec + durationSec) : 0;
    m_goalLease.mapId         = mapId;
    m_goalLease.targetEntry   = targetEntry;
    m_goalLease.areaId        = areaId;
    return m_goalLease.token;
}

uint64 PlayerbotAI::PreemptGoalLease(ai::GoalKind kind, ai::GoalTier tier, uint32 durationSec, uint32 mapId, int32 targetEntry, uint32 areaId)
{
    if (kind == ai::GoalKind::None || ai::IsInParallelBotSense())
        return 0;

    if (HasRealPlayerMaster() && kind != ai::GoalKind::HumanMaster && tier != ai::GoalTier::HumanMaster)
        return 0;

    uint32 const nowSec = ai::NowGoalLeaseSec();
    if (!m_goalLease.IsEmpty())
    {
        ai::GoalLease const displaced = m_goalLease;
        bool const wasDifferentOwner = (displaced.kind != kind);
        m_goalLease.Clear();
        if (wasDifferentOwner)
        {
            if (displaced.kind == ai::GoalKind::TownErrandPlan)
                m_townPlan.Clear();
            ai::NotifyGoalLeasePreempted(bot, displaced, kind);
        }
    }
    else if (kind != ai::GoalKind::TownErrandPlan && !m_townPlan.IsEmpty())
    {
        m_townPlan.Clear();
    }

    m_goalLease.kind          = kind;
    m_goalLease.tier          = tier;
    m_goalLease.token         = ai::AllocateGoalLeaseToken();
    m_goalLease.acquiredAtSec = nowSec;
    m_goalLease.expiresAtSec  = (durationSec > 0) ? (nowSec + durationSec) : 0;
    m_goalLease.mapId         = mapId;
    m_goalLease.targetEntry   = targetEntry;
    m_goalLease.areaId        = areaId;
    return m_goalLease.token;
}

bool PlayerbotAI::RenewGoalLease(uint64 token, uint32 durationSec)
{
    if (token == 0 || ai::IsInParallelBotSense())
        return false;

    if (m_goalLease.IsEmpty() || m_goalLease.token != token)
        return false;

    uint32 const nowSec = ai::NowGoalLeaseSec();
    m_goalLease.expiresAtSec = (durationSec > 0) ? (nowSec + durationSec) : 0;
    return true;
}

bool PlayerbotAI::ReleaseGoalLease(uint64 token)
{
    if (token == 0 || ai::IsInParallelBotSense())
        return false;

    if (m_goalLease.IsEmpty() || m_goalLease.token != token)
        return false;

    if (m_goalLease.kind == ai::GoalKind::TownErrandPlan)
        m_townPlan.Clear();

    m_goalLease.Clear();
    return true;
}

void PlayerbotAI::ReleaseGoalLeaseByKind(ai::GoalKind kind)
{
    if (kind == ai::GoalKind::None || ai::IsInParallelBotSense())
        return;

    if (m_goalLease.kind == kind)
    {
        if (kind == ai::GoalKind::TownErrandPlan)
            m_townPlan.Clear();
        m_goalLease.Clear();
    }
}

void PlayerbotAI::ReleaseAllGoalLeases(ai::GoalKind reason)
{
    if (ai::IsInParallelBotSense())
        return;

    m_townPlan.Clear();

    if (!m_goalLease.IsEmpty())
    {
        ai::GoalLease const displaced = m_goalLease;
        m_goalLease.Clear();
        ai::NotifyGoalLeasePreempted(bot, displaced, reason);
    }
}

void PlayerbotAI::SyncSquadBlackboard()
{
    if (ai::IsInParallelBotSense() || !bot)
        return;

    Group* group = bot->GetGroup();
    ai::SquadBoardKey const key = ai::SquadBlackboardMgr::ComputeBoardKey(group, bot);
    if (!key.IsValid())
    {
        if (m_cachedSquad)
        {
            m_cachedSquad->ClearIncomingHealFrom(bot->GetObjectGuid());
            m_cachedSquad.reset();
            m_cachedSquadKey = ai::SquadBoardKey{};
        }
        return;
    }

    if (key != m_cachedSquadKey || !m_cachedSquad)
    {
        if (m_cachedSquad)
            m_cachedSquad->ClearIncomingHealFrom(bot->GetObjectGuid());
        m_cachedSquad = sSquadBlackboardMgr.GetOrCreate(key);
        m_cachedSquadKey = key;
    }

    if (m_cachedSquad && group && bot->IsInWorld())
        m_cachedSquad->RefreshRosterIfNeeded(group, bot->GetMap());
}

namespace MapProf
{
    static alignas(64) ContinentStats s_continentStats[2];
    static thread_local ContinentStats* t_activeProfiler = nullptr;

    ContinentStats* GetContinentStats(uint32_t mapId)
    {
        return (mapId < 2U) ? &s_continentStats[mapId] : nullptr;
    }

    ContinentStats* GetActiveProfiler()
    {
        if (ai::IsInParallelBotSense())
            return nullptr;
        return t_activeProfiler;
    }

    void SetActiveProfiler(ContinentStats* prof)
    {
        t_activeProfiler = prof;
    }
}

void PlayerbotAI::UpdateAI(uint32 elapsed, bool minimal)
{
    MapProf::ContinentStats* const mapProf = MapProf::GetActiveProfiler();
    const bool profTopLevel = (mapProf && mapProf->aiDepth == 0);
    struct AiDepthGuard
    {
        MapProf::ContinentStats* prof;
        bool top;
        MapProf::TimePoint t0;
        AiDepthGuard(MapProf::ContinentStats* p, bool isTop)
            : prof(p), top(isTop), t0(isTop ? MapProf::Clock::now() : MapProf::TimePoint{})
        {
            if (prof)
                ++prof->aiDepth;
        }
        ~AiDepthGuard()
        {
            if (prof)
            {
                --prof->aiDepth;
                if (top)
                {
                    ++prof->aiCalls;
                    prof->aiTotalUs += MapProf::ElapsedUs(t0, MapProf::Clock::now());
                }
            }
        }
    } aiProfGuard(mapProf, profTopLevel);

    AiObjectContext* context = aiObjectContext;
    std::unique_ptr<PerformanceMonitorOperation> pmo;
    if (sPlayerbotAIConfig.perfMonEnabled)
    {
        std::string mapString = WorldPosition(bot).isInstance() ? "I" : std::to_string(bot->GetMapId());
        pmo = sPerformanceMonitor.start(PERF_MON_TOTAL, "PlayerbotAI::UpdateAI " + mapString, nullptr, bot->GetMapId(), bot->GetInstanceId());
    }

    (void)context;
    RunPreEngineMaintenance(elapsed, minimal);

    if (profTopLevel)
        mapProf->aiPreEngineUs += MapProf::ElapsedUs(aiProfGuard.t0, MapProf::Clock::now());

    if (!bot->IsInWorld())
        return;

    bool idleOverworldBot = !inCombat && !HasRealPlayerMaster() && !bot->InBattleGround() &&
        !bot->IsBeingTeleported() && !bot->GetMap()->Instanceable() && bot->GetHealth() >= bot->GetMaxHealth() && chatCommands.empty();
    bool doMinimalReaction = minimal || !AllowActivity(REACT_ACTIVITY) || idleOverworldBot;

#ifdef PLAYERBOT_ELUNA
    // used by eluna
    if (Eluna* e = bot->GetEluna())
        e->OnUpdateAI(this, bot->GetName());
#endif

    const bool possessingRaidUnit = IsPossessingRaidUnit();

    // Only update the internal ai when no reaction is running and the internal ai can be updated
    const MapProf::TimePoint reactT0 = profTopLevel ? MapProf::Clock::now() : MapProf::TimePoint{};
    bool reactionRunning = possessingRaidUnit ? false : UpdateAIReaction(elapsed, doMinimalReaction, bot->IsTaxiFlying());
    if (profTopLevel)
        mapProf->aiReactionWallUs += MapProf::ElapsedUs(reactT0, MapProf::Clock::now());

    if (Group const* group = bot->GetGroup();
        group && !possessingRaidUnit && !reactionRunning && !inCombat && !isWaiting)
    {
        const MapProf::TimePoint mgT0 = profTopLevel ? MapProf::Clock::now() : MapProf::TimePoint{};
        const bool mounted = TryMountWithGroupMaster(*group);
        if (profTopLevel)
            mapProf->aiMountGroupUs += MapProf::ElapsedUs(mgT0, MapProf::Clock::now());
        if (mounted)
            return;
    }

    if (!reactionRunning && CanUpdateAIInternal())
    {
        struct AiInternalWallGuard
        {
            MapProf::ContinentStats* prof;
            bool active;
            MapProf::TimePoint t0;
            AiInternalWallGuard(MapProf::ContinentStats* p, bool a)
                : prof(p), active(a), t0(a ? MapProf::Clock::now() : MapProf::TimePoint{})
            {
            }
            ~AiInternalWallGuard()
            {
                if (active)
                    prof->aiInternalWallUs += MapProf::ElapsedUs(t0, MapProf::Clock::now());
            }
        } aiIntWallGuard(mapProf, profTopLevel);

        // Update the delay with the spell cast time (do not gate out active raid possession control)
        Spell* currentSpell = bot->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!possessingRaidUnit && currentSpell && (currentSpell->getState() == SPELL_STATE_CASTING) && (currentSpell->GetCastedTime() > 0U))
        {
            SetAIInternalUpdateDelay(currentSpell->GetCastedTime() + sPlayerbotAIConfig.reactDelay + sWorld.GetAverageDiff());

            // Cancel the update if the new delay increased
            if (!CanUpdateAIInternal())
            {
                return;
            }
        }

        if (profTopLevel)
            ++mapProf->aiInternalCalls;

        UpdateAIInternal(elapsed, minimal);

        bool min = minimal;
        // test fix lags because of BG
        if (!inCombat)
            min = true;

        if (bot && HasRealPlayerMaster())
            min = false;

        YieldAIInternalThread(min);
    }
}

void PlayerbotAI::RunPreEngineMaintenance(uint32 elapsed, bool minimal)
{
    AiObjectContext* context = aiObjectContext;

    if (NeedsVehicleDetach(bot))
        DetachFromVehicle(bot);

    SyncSquadBlackboard();
    RefreshActiveEncounter();

    // Reap expired GoalLease / TownErrandPlan and stale Battleground lease outside Stage A.
    if (!m_goalLease.IsEmpty() || !m_townPlan.IsEmpty())
    {
        uint32 const nowSec = ai::NowGoalLeaseSec();
        if (m_goalLease.kind == ai::GoalKind::Battleground && bot && !bot->InBattleGround() && !bot->IsBeingTeleported())
        {
            ReleaseGoalLeaseByKind(ai::GoalKind::Battleground);
        }
        else if (m_goalLease.IsExpired(nowSec))
        {
            ai::GoalLease const expired = m_goalLease;
            m_goalLease.Clear();
            if (expired.kind == ai::GoalKind::TownErrandPlan)
                m_townPlan.Clear();
            ai::NotifyGoalLeasePreempted(bot, expired, ai::GoalKind::None);
        }

        if (!m_townPlan.IsEmpty() && m_townPlan.IsExpired(nowSec))
            m_townPlan.Clear();
    }

    {
        std::deque<WorldPacket> deferredPackets;
        {
            std::lock_guard<std::mutex> guard(m_deferredOutgoingMutex);
            if (!m_deferredOutgoingPackets.empty())
                deferredPackets.swap(m_deferredOutgoingPackets);
        }
        for (const WorldPacket& pkt : deferredPackets)
            ProcessDeferredOutgoingPacket(pkt);
    }

    if (aiInternalUpdateDelay > elapsed)
    {
        aiInternalUpdateDelay -= elapsed;
    }
    else
    {
        aiInternalUpdateDelay = 0;
        isWaiting = false;
    }

    // cancel logout in combat
    if (bot->IsStunnedByLogout() || bot->GetSession()->isLogingOut())
    {
        if (sServerFacade.IsInCombat(bot) || (master && sServerFacade.IsInCombat(master) && sServerFacade.GetDistance2d(bot, master) < 30.0f))
        {
            WorldPacket p;
            bot->GetSession()->HandleLogoutCancelOpcode(p);
            TellPlayer(GetMaster(), BOT_TEXT("logout_cancel"));
        }
    }

    // Leontiesh - fix movement desync
    bool botMoving = false;
    if (!bot->IsStopped() || bot->GetMotionMaster()->GetCurrentMovementGeneratorType() != IDLE_MOTION_TYPE)
        botMoving = true;
    if (!bot->GetMotionMaster()->empty())
        if (MovementGenerator* movgen = bot->GetMotionMaster()->top())
            botMoving = true;

    if (botMoving && !bot->IsBeingTeleported() && bot->IsInWorld())
    {
        isMoving = true;

        GuidPosition lootObject(bot->GetLootGuid(), bot);

        bool shouldRelease = true;

        if (lootObject)
        {
            if (lootObject.IsGameObject() && lootObject.GetGameObjectInfo()->type == GAMEOBJECT_TYPE_FISHINGNODE)
                shouldRelease = false;
            else if (lootObject.GetWorldObject(bot->GetInstanceId()) && bot->GetDistance(lootObject.GetWorldObject(bot->GetInstanceId())) < INTERACTION_DISTANCE)
                shouldRelease = false;

            if (Loot* loot = sLootMgr.GetLoot(bot, bot->GetLootGuid()))
            {
                if (lootObject.IsUnit())
                {
                    Unit* unitTarget = (Unit*)loot->GetLootTarget();
                    LootAccess const* lootAccess = reinterpret_cast<LootAccess const*>(unitTarget->m_loot);
                    if (!lootAccess->m_playersLooting.contains(bot->GetObjectGuid()))
                    {
                        shouldRelease = false;
                    }
                }
                else if (lootObject.IsGameObject())
                {
                    GameObject* gameobjectTarget = (GameObject*)loot->GetLootTarget();
                    LootAccess const* lootAccess = reinterpret_cast<LootAccess const*>(gameobjectTarget->m_loot);
                    if (!lootAccess->m_playersLooting.contains(bot->GetObjectGuid()))
                    {
                        shouldRelease = false;
                    }
                }
                else
                {
                    shouldRelease = false;
                }
                // release loot if moving and far from object.
                if (shouldRelease)
                {
                    loot->Release(bot);
                }
            }
        }
    }
    else if (isMoving)
    {
        if (!bot->IsTaxiFlying())
            StopMoving();

        isMoving = false;
    }


    // wake up if in combat
    bool isCasting = bot->IsNonMeleeSpellCasted(true);
    if (sServerFacade.IsInCombat(bot))
    {
        if (!inCombat && !isCasting && !isWaiting)
        {
            ResetAIInternalUpdateDelay();
        }
        else if (!AllowActivity())
        {
            if (AllowActivity(ALL_ACTIVITY, true))
                ResetAIInternalUpdateDelay();
        }

        inCombat = true;
    }
    else
    {
        if (inCombat && !isCasting && !isWaiting)
            ResetAIInternalUpdateDelay();

        inCombat = false;
    }

    // force stop if moving but should not
    if (!bot->IsStopped() && !IsJumping() && !CanMove() && !bot->IsTaxiFlying() && !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_FLEEING) && !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CONFUSED))
    {
        StopMoving();
    }

    // land after knockback/jump
    uint32 curTime = sWorld.GetCurrentMSTime();
    if (jumpTime && (jumpTime < curTime || (jumpTime + 10000 < curTime)))
    {
        if (GetJumpDestination())
        {
            if (bot->IsInWorld() && bot->GetMap() && MaNGOS::IsValidMapCoord(jumpDestination.getX(), jumpDestination.getY(), jumpDestination.getZ()))
                bot->GetMap()->PlayerRelocation(bot, jumpDestination.getX(), jumpDestination.getY(), jumpDestination.getZ(), bot->GetOrientation());
            else
                bot->Relocate(jumpDestination.getX(), jumpDestination.getY(), jumpDestination.getZ());
        }

        if (!fallAfterJump)
        {
            bot->m_movementInfo.AddMovementFlag(MOVEFLAG_FALLINGFAR);

            WorldPacket stop(MSG_MOVE_STOP);
            stop << bot->m_movementInfo;
            QueuePacket(stop);

            bot->m_movementInfo.SetMovementFlags(MOVEFLAG_NONE);
            bot->m_movementInfo.jump = MovementInfo::JumpInfo();

            WorldPacket land(MSG_MOVE_FALL_LAND);
            land << bot->m_movementInfo;
            QueuePacket(land);
            sLog.outDetail("%s: Jump: Landed, landTime: %u", bot->GetName(), curTime);

            jumpTime = 0;
            fallAfterJump = false;
            ResetJumpDestination();

            bot->InterruptMoving();
        }
        else
        {
            bot->m_movementInfo.AddMovementFlag(MOVEFLAG_JUMPING);
            static bool useMoveFall = false;
            if (useMoveFall && bot->GetMotionMaster()->MoveFall())
            {
                jumpTime = 0;
                fallAfterJump = false;
                ResetJumpDestination();
                sLog.outDetail("%s: Jump: MoveFall activated", bot->GetName());
            }
            else
            {
                float landingHeight = bot->m_movementInfo.pos.z;
                bot->UpdateAllowedPositionZ(bot->m_movementInfo.pos.x, bot->m_movementInfo.pos.y, landingHeight);

                float gravity = 19.2911f;
                float terminalVelocity = 60.148f;
                float time;

                const float terminal_length = float(terminalVelocity * terminalVelocity) / (2.f * gravity);
                const float terminalFallTime = float(terminalVelocity / gravity);

                float path_length = fabs(bot->m_movementInfo.pos.z - landingHeight);
                if (path_length >= terminal_length)
                    time = (path_length - terminal_length) / terminalVelocity + terminalFallTime;
                else
                    time = sqrtf(2.f * path_length / gravity);

                SetJumpTime(curTime + uint32(time * static_cast<uint32>(IN_MILLISECONDS)) + 1000);
                fallAfterJump = false;
                jumpDestination = WorldPosition(bot->GetMapId(), bot->m_movementInfo.pos.x, bot->m_movementInfo.pos.y, landingHeight);
                sLog.outDetail("%s: Jump: Falling simulated, height: %f, timeToLand %u", bot->GetName(), landingHeight, jumpTime);
            }
        }
    }

    // cheat options
    if (bot->IsAlive() && ((uint32)GetCheat() > 0 || (uint32)sPlayerbotAIConfig.botCheatMask > 0 || sPlayerbotAIConfig.rndBotCheatMask > 0))
    {
        if (HasCheat(BotCheatMask::health))
            bot->SetHealthPercent(100);
        if (HasCheat(BotCheatMask::mana) && bot->GetPowerType() == POWER_MANA)
            bot->SetPower(POWER_MANA, bot->GetMaxPower(POWER_MANA));
        if (HasCheat(BotCheatMask::power) && bot->GetPowerType() != POWER_MANA)
            bot->SetPower(bot->GetPowerType(), bot->GetMaxPower(bot->GetPowerType()));
        if (HasCheat(BotCheatMask::cooldown))
            bot->RemoveAllCooldowns();
        if (HasCheat(BotCheatMask::movespeed))
        {
            bot->UpdateSpeed(MOVE_WALK, true, 10);
            bot->UpdateSpeed(MOVE_RUN, true, 10);
            bot->UpdateSpeed(MOVE_SWIM, true, 10);
        }
        if (HasCheat(BotCheatMask::breath))
        {
            bot->SetWaterBreathingIntervalMultiplier(0);
        }
        if (HasCheat(BotCheatMask::item) && sPlayerbotAIConfig.cheatFreeAmmo &&
            (bot->getClass() == CLASS_HUNTER || bot->getClass() == CLASS_ROGUE || bot->getClass() == CLASS_WARRIOR))
        {
            if (m_ammoCheckTimer > elapsed)
                m_ammoCheckTimer -= elapsed;
            else
            {
                m_ammoCheckTimer = 5000;
                if (Item* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
                {
                    if (ranged->GetProto()->SubClass == ITEM_SUBCLASS_WEAPON_THROWN && bot->getClass() != CLASS_HUNTER)
                    {
                        uint32 maxStack = ranged->GetProto()->GetMaxStackSize();
                        if (ranged->GetCount() < maxStack)
                            ranged->SetCount(maxStack);
                    }
                    else
                    {
                        uint32 itemId = bot->GetUInt32Value(PLAYER_AMMO_ID);
                        if (itemId)
                        {
                            uint32 ammoCount = bot->GetItemCount(itemId);
                            if (ammoCount > 0 && ammoCount < 100)
                            {
                                std::list<Item*> items = AI_VALUE2(std::list<Item*>, "inventory items", this->chatHelper.formatQItem(itemId));
                                for (auto item : items)
                                {
                                    if (bot->getClass() == CLASS_HUNTER && item->GetProto()->SubClass == ITEM_SUBCLASS_WEAPON_THROWN)
                                        break;
                                    item->SetCount(item->GetProto()->GetMaxStackSize());
                                    break;
                                }
                            }
                            else if (ammoCount == 0)
                            {
                                PlayerbotFactory(bot, bot->GetLevel(), 0).InitAmmo();
                            }
                        }
                        else
                        {
                            PlayerbotFactory(bot, bot->GetLevel(), 0).InitAmmo();
                        }
                    }
                }
            }
        }
    }

    // Organic ammo management: auto-equip best compatible bag/quiver ammo when current stack depletes,
    // and provide a basic white-arrow emergency fallback ONLY for Hunters inside an active Battleground.
    if (bot->IsAlive() && !sPlayerbotAIConfig.cheatFreeAmmo &&
        (bot->getClass() == CLASS_HUNTER || bot->getClass() == CLASS_ROGUE || bot->getClass() == CLASS_WARRIOR))
    {
        if (m_ammoCheckTimer > elapsed)
            m_ammoCheckTimer -= elapsed;
        else
        {
            m_ammoCheckTimer = 5000;
            if (Item* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
            {
                ItemPrototype const* rProto = ranged->GetProto();
                uint32 reqAmmoSubClass = 0;
                if (rProto)
                {
                    if (rProto->SubClass == ITEM_SUBCLASS_WEAPON_BOW || rProto->SubClass == ITEM_SUBCLASS_WEAPON_CROSSBOW)
                        reqAmmoSubClass = ITEM_SUBCLASS_ARROW;
                    else if (rProto->SubClass == ITEM_SUBCLASS_WEAPON_GUN)
                        reqAmmoSubClass = ITEM_SUBCLASS_BULLET;
                }

                if (reqAmmoSubClass != 0)
                {
                    uint32 const curAmmoId = bot->GetUInt32Value(PLAYER_AMMO_ID);
                    ItemPrototype const* curAmmoProto = curAmmoId ? sObjectMgr.GetItemPrototype(curAmmoId) : nullptr;
                    bool const curValid = curAmmoProto &&
                        curAmmoProto->Class == ITEM_CLASS_PROJECTILE &&
                        curAmmoProto->SubClass == reqAmmoSubClass &&
                        curAmmoProto->RequiredLevel <= bot->GetLevel() &&
                        bot->GetItemCount(curAmmoId) > 0;

                    if (!curValid)
                    {
                        uint32 bestAmmoId = 0;
                        float bestDps = -1.0f;
                        uint8 const level = bot->GetLevel();

                        auto considerItem = [&](Item const* it)
                        {
                            if (!it || it->GetCount() == 0)
                                return;
                            ItemPrototype const* p = it->GetProto();
                            if (!p || p->Class != ITEM_CLASS_PROJECTILE || p->SubClass != reqAmmoSubClass)
                                return;
                            if (p->RequiredLevel > level)
                                return;
                            float const dps = (p->Damage[0].DamageMin + p->Damage[0].DamageMax) * 0.5f;
                            if (dps > bestDps)
                            {
                                bestDps = dps;
                                bestAmmoId = p->ItemId;
                            }
                        };

                        for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
                            considerItem(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
                        for (uint8 bagSlot = INVENTORY_SLOT_BAG_START; bagSlot < INVENTORY_SLOT_BAG_END; ++bagSlot)
                        {
                            if (Bag const* bag = dynamic_cast<Bag const*>(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bagSlot)))
                            {
                                uint32 const sz = bag->GetBagSize();
                                for (uint8 s = 0; s < sz; ++s)
                                    considerItem(bag->GetItemByPos(s));
                            }
                        }

                        if (bestAmmoId != 0)
                        {
                            bot->SetAmmo(bestAmmoId);
                        }
                        else if (bot->getClass() == CLASS_HUNTER && bot->InBattleGround())
                        {
                            // BG-only emergency basic white-ammo fallback so a 2-hour AV never softlocks a Hunter.
                            uint32 emergencyId = 0;
                            if (reqAmmoSubClass == ITEM_SUBCLASS_ARROW)
                                emergencyId = (level < 10) ? 2512u : (level < 25 ? 2515u : (level < 40 ? 3030u : 11285u));
                            else
                                emergencyId = (level < 10) ? 2516u : (level < 25 ? 2519u : (level < 40 ? 3033u : 11284u));

                            if (emergencyId && bot->StoreNewItemInInventorySlot(emergencyId, 200))
                                bot->SetAmmo(emergencyId);
                        }
                    }
                }
            }
        }
    }

    // Alt level sync - level up non-random bots to match master level
    if (sPlayerbotAIConfig.syncAltLevelToMaster && bot->IsAlive() && master && !sRandomPlayerbotMgr.IsRandomBot(bot)
        && bot->GetGroup() && master->GetGroup() && IsSafe(master) && bot->GetGroup()->GetLeaderGuid() == master->GetObjectGuid())
    {
        uint32 botLevel = bot->GetLevel();
        uint32 masterLevel = master->GetLevel();
        uint32 maxLevel = sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL);

        if (botLevel < masterLevel && botLevel < maxLevel)
        {
            bot->GiveLevel(botLevel + 1);

            if (sPlayerbotAIConfig.hasLog("bot_events.csv"))
            {
                sPlayerbotAIConfig.logEvent(this, "AltLevelSync", ObjectGuid(),
                    "Leveled from " + std::to_string(botLevel) + " to " + std::to_string(bot->GetLevel()) +
                    " (master: " + std::to_string(masterLevel) + ")");
            }
        }
    }

    if (master && IsSafe(master) && bot->GetDistance(master) < INTERACTION_DISTANCE * 2.5 && master->GetTransport() != bot->GetTransport() && bot->GetMotionMaster()->GetCurrentMovementGeneratorType() == FOLLOW_MOTION_TYPE)
    {
        bot->StopMoving();
        if (master->GetTransport() && WorldPosition(bot).isOnTransport(master->GetTransport()))
            master->GetTransport()->AddPassenger(bot);
        else if (bot->GetTransport())
        {
            WorldPosition botPos(bot);
            ai::TransportTrace::instance().Event(bot, bot->GetTransport(), "ride", "eject_guard", "master_transport_mismatch");
            bot->GetTransport()->RemovePassenger(bot);
            bot->NearTeleportTo(bot->m_movementInfo.pos.x, bot->m_movementInfo.pos.y, bot->m_movementInfo.pos.z, bot->m_movementInfo.pos.o);
            MANGOS_ASSERT(botPos.fDist(bot) < 500.0f);
        }
    }
    else if (!HasRealPlayerMaster() && !bot->IsBeingTeleported() && bot->GetTransport() &&
             bot->GetMapId() == bot->GetTransport()->GetMapId() &&
             ai::TransportMode(this) == 2 && !MovementAction::IsRiding(this))
    {
        GenericTransport* transport = bot->GetTransport();
        TerrainInfo const* terrain = bot->GetMap() ? bot->GetMap()->GetTerrain() : nullptr;
        float const floorZ = terrain
            ? terrain->GetHeightStatic(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ() + 2.0f, true, 12.0f)
            : INVALID_HEIGHT;

        if (floorZ > INVALID_HEIGHT && std::fabs(floorZ - bot->GetPositionZ()) < 8.0f)
        {
            ai::TransportTrace::instance().Event(bot, transport, "ride", "eject_guard", "mode2_stray_passenger");
            transport->RemovePassenger(bot);
            PlayerbotAI::TeleportSafe(bot, bot->GetMapId(), bot->GetPositionX(), bot->GetPositionY(), floorZ + 0.5f, bot->GetOrientation(), 0);
            bot->StopMoving();
        }
    }
    else if (!HasRealPlayerMaster() && !bot->IsBeingTeleported() && bot->GetTransport() && bot->GetMapId() == bot->GetTransport()->GetMapId() && !WorldPosition(bot).isOnTransport(bot->GetTransport()) && !isMovingToTransport)
    {
        GenericTransport* transport = bot->GetTransport();

        if (bot->GetDistance2d(transport->GetPositionX(), transport->GetPositionY()) > 200.0f)
        {
            ai::TransportTrace::instance().Event(bot, transport, "ride", "eject_guard", "detached_far");

            if (MovementAction::IsRiding(this))
                MovementAction::RideLeave(this, "detached_far");

            transport->RemovePassenger(bot);
            bot->StopMoving();
        }
        else if (MovementAction::IsRiding(this))
        {
            ai::TransportTrace::instance().Event(bot, bot->GetTransport(), "ride", "eject_guard", "vmap_ray_miss");
        }
        else
        {
            if (HasStrategy("debug move", BotState::BOT_STATE_NON_COMBAT))
            {
                TellPlayer(GetMaster(), "Jumping off " + std::string(bot->GetTransport()->GetName()));
            }

            ai::TransportTrace::instance().Event(bot, bot->GetTransport(), "ride", "eject_guard", "vmap_ray_miss");

            WorldPosition botPos(bot);
            bot->GetTransport()->RemovePassenger(bot);
            bot->NearTeleportTo(bot->m_movementInfo.pos.x, bot->m_movementInfo.pos.y, bot->m_movementInfo.pos.z, bot->m_movementInfo.pos.o);
            MANGOS_ASSERT(botPos.fDist(bot) < 500.0f);
            bot->StopMoving();
        }
    }

    MovementAction::RideUpdate(this);

    // Drain validated LLM gameplay/social intents outside Stage A
    DrainLlmIntents();

    // Update facing
    UpdateFaceTarget(elapsed, minimal);
}

bool PlayerbotAI::PrepareInternalAIUpdate(bool& outMainMinimal)
{
    if (bot->IsBeingTeleported() || !bot->IsInWorld())
        return false;

    ExternalEventHelper helper(aiObjectContext);

    // Drain chat replies serially
    std::queue<ChatQueuedReply> pendingReplies;
    {
        std::scoped_lock lock(chatRepliesMutex);
        if (!chatReplies.empty())
            pendingReplies.swap(chatReplies);
    }

    std::list<ChatQueuedReply> delayedResponses;
    while (!pendingReplies.empty())
    {
        ChatQueuedReply holder = pendingReplies.front();
        time_t checkTime = holder.m_time;
        if (checkTime && time(0) < checkTime)
        {
            delayedResponses.push_back(holder);
            pendingReplies.pop();
            continue;
        }
        ChatReplyAction::ChatReplyDo(bot, holder.m_type, holder.m_guid1, holder.m_guid2, holder.m_msg, holder.m_chanName, holder.m_name);
        pendingReplies.pop();
    }

    if (!delayedResponses.empty())
    {
        std::scoped_lock lock(chatRepliesMutex);
        for (std::list<ChatQueuedReply>::iterator i = delayedResponses.begin(); i != delayedResponses.end(); ++i)
        {
            chatReplies.push(*i);
        }
    }

    // Logout if logout timer is ready or if instant logout is possible
    if (bot->IsStunnedByLogout() || bot->GetSession()->isLogingOut())
    {
        WorldSession* botWorldSessionPtr = bot->GetSession();
        bool logout = botWorldSessionPtr->ShouldLogOut(time(nullptr));
        if (!master || master->GetSession()->GetState() != WORLD_SESSION_STATE_READY)
            logout = true;

        if (bot->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_RESTING) || bot->IsTaxiFlying() ||
            botWorldSessionPtr->GetSecurity() >= (AccountTypes)sWorld.getConfig(CONFIG_UINT32_INSTANT_LOGOUT))
        {
            logout = true;
        }

        if (master && (master->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_RESTING) || master->IsTaxiFlying() ||
            (master->GetSession() && master->GetSession()->GetSecurity() >= (AccountTypes)sWorld.getConfig(CONFIG_UINT32_INSTANT_LOGOUT))))
        {
            logout = true;
        }

        if (logout && !bot->GetSession()->ShouldLogOut(time(nullptr)))
        {
            SetShouldLogOut(true);
            return false;
        }

        SetAIInternalUpdateDelay(sPlayerbotAIConfig.reactDelay);
        return false;
    }

    // Drain packet queues serially so external triggers are armed before Stage A
    botOutgoingPacketHandlers.Handle(helper);
    if (m_masterPacketHandlersInit.load(std::memory_order_acquire))
    {
        masterIncomingPacketHandlers.Handle(helper);
        masterOutgoingPacketHandlers.Handle(helper);
    }

    if (!bot->IsInWorld() || bot->IsBeingTeleported() || (GetMaster() && GetMaster()->IsBeingTeleported()))
    {
        SetAIInternalUpdateDelay(sPlayerbotAIConfig.globalCoolDown);
        return false;
    }

    // Clear stale combat targets if in non-combat engine while in combat
    if (currentEngine == engines[(uint8)BotState::BOT_STATE_NON_COMBAT] && sServerFacade.IsInCombat(bot))
    {
        if (aiObjectContext->GetValue<ObjectGuid>("current target")->Get() != NULL ||
            aiObjectContext->GetValue<ObjectGuid>("attack target")->Get() != ObjectGuid() ||
            aiObjectContext->GetValue<ObjectGuid>("dps target")->Get() != NULL)
        {
            Reset();
        }
    }

    // Clear stale combat start time after leaving combat
    if (currentEngine == engines[(uint8)BotState::BOT_STATE_NON_COMBAT] && !sServerFacade.IsInCombat(bot) && aiObjectContext->GetValue<time_t>("combat start time")->Get())
    {
        aiObjectContext->GetValue<time_t>("combat start time")->Set(0);
    }

    outMainMinimal = !AllowActivity();
    return true;
}

bool PlayerbotAI::UpdateAIPreSense(uint32 elapsed, bool minimal, BotSenseJob& outJob)
{
    outJob = BotSenseJob{};
    outJob.bot = bot;
    outJob.ai = this;
    outJob.elapsed = elapsed;
    outJob.minimal = minimal;

    MapProf::ContinentStats* const mapProf = MapProf::GetActiveProfiler();
    const bool profTopLevel = (mapProf && mapProf->aiDepth == 0);
    struct AiPreDepthGuard
    {
        MapProf::ContinentStats* prof;
        bool top;
        MapProf::TimePoint t0;
        AiPreDepthGuard(MapProf::ContinentStats* p, bool isTop)
            : prof(p), top(isTop), t0(isTop ? MapProf::Clock::now() : MapProf::TimePoint{})
        {
            if (prof)
                ++prof->aiDepth;
        }
        ~AiPreDepthGuard()
        {
            if (prof)
            {
                --prof->aiDepth;
                if (top)
                {
                    ++prof->aiCalls;
                    prof->aiTotalUs += MapProf::ElapsedUs(t0, MapProf::Clock::now());
                }
            }
        }
    } aiProfGuard(mapProf, profTopLevel);

    outJob.profileSense = profTopLevel;

    RunPreEngineMaintenance(elapsed, minimal);

    if (profTopLevel)
        mapProf->aiPreEngineUs += MapProf::ElapsedUs(aiProfGuard.t0, MapProf::Clock::now());

    if (!bot->IsInWorld())
        return false;

    bool idleOverworldBot = !inCombat && !HasRealPlayerMaster() && !bot->InBattleGround() &&
        !bot->IsBeingTeleported() && !bot->GetMap()->Instanceable() && bot->GetHealth() >= bot->GetMaxHealth() && chatCommands.empty();
    bool doMinimalReaction = minimal || !AllowActivity(REACT_ACTIVITY) || idleOverworldBot;

    outJob.doMinimalReaction = doMinimalReaction;
    outJob.isStunned = bot->IsTaxiFlying();

#ifdef PLAYERBOT_ELUNA
    if (Eluna* e = bot->GetEluna())
        e->OnUpdateAI(this, bot->GetName());
#endif

    const bool possessingRaidUnit = IsPossessingRaidUnit();

    // Stage 0 Reaction: tick ongoing reaction, start prior tick's incoming reaction,
    // and drain chat commands via HandleCommands() if a new reaction search is needed.
    const MapProf::TimePoint reactT0 = profTopLevel ? MapProf::Clock::now() : MapProf::TimePoint{};
    bool needReactionFind = false;
    const bool reactionRunning = possessingRaidUnit ? false : reactionEngine->UpdatePreSense(elapsed, doMinimalReaction, needReactionFind);
    if (profTopLevel)
        mapProf->aiReactionWallUs += MapProf::ElapsedUs(reactT0, MapProf::Clock::now());

    if (reactionRunning)
        return false;

    // Per #24 Catch #4: evaluate TryMountWithGroupMaster serially in Stage 0; if it triggers
    // a mount cast, return false so no parallel work runs for this bot this tick.
    if (Group const* group = bot->GetGroup();
        group && !possessingRaidUnit && !inCombat && !isWaiting)
    {
        const MapProf::TimePoint mgT0 = profTopLevel ? MapProf::Clock::now() : MapProf::TimePoint{};
        const bool mounted = TryMountWithGroupMaster(*group);
        if (profTopLevel)
            mapProf->aiMountGroupUs += MapProf::ElapsedUs(mgT0, MapProf::Clock::now());
        if (mounted)
        {
            if (needReactionFind)
                reactionEngine->FinalizeNoReactionDelay(doMinimalReaction);
            return false;
        }
    }

    outJob.needReactionFind = needReactionFind;

    // Main engine gate & Stage 0 preparation (cast-time gate, chatReplies, packet queues, stale targets)
    if (CanUpdateAIInternal())
    {
        const MapProf::TimePoint intT0 = profTopLevel ? MapProf::Clock::now() : MapProf::TimePoint{};
        bool allowInternal = true;

        Spell* currentSpell = bot->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!possessingRaidUnit && currentSpell && (currentSpell->getState() == SPELL_STATE_CASTING) && (currentSpell->GetCastedTime() > 0U))
        {
            SetAIInternalUpdateDelay(currentSpell->GetCastedTime() + sPlayerbotAIConfig.reactDelay + sWorld.GetAverageDiff());
            if (!CanUpdateAIInternal())
                allowInternal = false;
        }

        if (allowInternal)
        {
            bool mainMinimal = false;
            if (PrepareInternalAIUpdate(mainMinimal))
            {
                outJob.needMainSense = true;
                outJob.mainMinimal = mainMinimal;
            }
            else
            {
                bool min = minimal;
                if (!inCombat)
                    min = true;
                if (bot && HasRealPlayerMaster())
                    min = false;
                YieldAIInternalThread(min);
            }
        }

        if (profTopLevel)
            mapProf->aiInternalWallUs += MapProf::ElapsedUs(intT0, MapProf::Clock::now());
    }

    if (outJob.needReactionFind || outJob.needMainSense)
    {
        if (Group const* group = bot->GetGroup())
            outJob.groupId = group->GetId();
        else
            outJob.groupId = 0;
        return true;
    }

    return false;
}

void PlayerbotAI::SenseParallel(BotSenseJob& job)
{
    MapProf::SenseProfDelta* const profDelta = job.profileSense ? &job.prof : nullptr;
    const MapProf::TimePoint senseT0 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};

    if (job.needReactionFind)
    {
        const MapProf::TimePoint rt0 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};
        reactionEngine->FindReactionParallel(job.isStunned, job.deferredReactionTriggers, job.reactionParallelFound, profDelta);
        if (profDelta)
            profDelta->reactWallUs += MapProf::ElapsedUs(rt0, MapProf::Clock::now());
    }

    if (!job.reactionParallelFound && job.needMainSense)
    {
        const MapProf::TimePoint et0 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};
        currentEngine->PlanNextActionParallel((job.mainMinimal || job.minimal), job.isStunned, job.mainPlan, profDelta);
        if (profDelta)
        {
            const uint64_t engUs = MapProf::ElapsedUs(et0, MapProf::Clock::now());
            profDelta->engTotalUs += engUs;
            profDelta->aiInternalWallUs += engUs;
        }
    }

    if (profDelta)
        profDelta->aiTotalUs += MapProf::ElapsedUs(senseT0, MapProf::Clock::now());
}

void PlayerbotAI::ApplySenseResult(BotSenseJob& job)
{
    MapProf::ContinentStats* const mapProf = MapProf::GetActiveProfiler();
    const bool profTopLevel = (mapProf && mapProf->aiDepth == 0);

    // Fold Stage A per-job profiler counters serially (zero contention).
    if (profTopLevel && job.profileSense)
        mapProf->FoldSenseProfDelta(job.prof);

    struct AiApplyDepthGuard
    {
        MapProf::ContinentStats* prof;
        bool top;
        MapProf::TimePoint t0;
        AiApplyDepthGuard(MapProf::ContinentStats* p, bool isTop)
            : prof(p), top(isTop), t0(isTop ? MapProf::Clock::now() : MapProf::TimePoint{})
        {
            if (prof)
                ++prof->aiDepth;
        }
        ~AiApplyDepthGuard()
        {
            if (prof)
            {
                --prof->aiDepth;
                if (top)
                    prof->aiTotalUs += MapProf::ElapsedUs(t0, MapProf::Clock::now());
            }
        }
    } aiApplyGuard(mapProf, profTopLevel);

    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported())
    {
        job.mainPlan.Reset();
        return;
    }

    bool reactionRunning = false;
    if (job.needReactionFind)
    {
        const MapProf::TimePoint rt0 = profTopLevel ? MapProf::Clock::now() : MapProf::TimePoint{};
        bool reactionFound = false;
        reactionRunning = reactionEngine->ApplyReactionSense(
            job.doMinimalReaction,
            job.isStunned,
            job.deferredReactionTriggers,
            job.reactionParallelFound,
            reactionFound);
        (void)reactionFound;

        if (profTopLevel)
            mapProf->aiReactionWallUs += MapProf::ElapsedUs(rt0, MapProf::Clock::now());
    }
    else
    {
        reactionRunning = reactionEngine->HasIncomingReaction() || reactionEngine->IsReacting();
    }

    if (reactionRunning)
    {
        // Reaction found/active: discard or restore any mainPlan cleanly without leaking ActionNode*.
        if (job.mainPlan.hasPlan())
            currentEngine->CancelPlannedAction(job.mainPlan);
        else
            job.mainPlan.Reset();
        return;
    }

    if (job.needMainSense)
    {
        if (!bot->IsInWorld() || bot->IsBeingTeleported() || (GetMaster() && GetMaster()->IsBeingTeleported()))
        {
            job.mainPlan.Reset();
            SetAIInternalUpdateDelay(sPlayerbotAIConfig.globalCoolDown);
            return;
        }

        const MapProf::TimePoint intT0 = profTopLevel ? MapProf::Clock::now() : MapProf::TimePoint{};
        if (profTopLevel)
            ++mapProf->aiInternalCalls;

        aiTick++;

        const bool combinedMinimal = (job.mainMinimal || job.minimal);
        const bool isStunnedNow = bot->IsTaxiFlying();

        bool const executed = job.mainPlan.wasPlanned
            ? currentEngine->ExecutePlannedAction(job.mainPlan, combinedMinimal, isStunnedNow)
            : currentEngine->DoNextAction(nullptr, 0, combinedMinimal, isStunnedNow);

        RunPostDoNextActionCleanup(job.mainMinimal);
        LogKillEvents();

        // Do not stamp a 1000ms (20-tick) minimal lockout when a Map::Update background throttle tick
        // (job.minimal == true) skipped normal triggers without executing an action; leave the bot ready
        // to catch its upcoming non-minimal continent slice within a few ticks.
        if (executed || !job.minimal || job.mainMinimal)
        {
            bool min = job.minimal;
            if (!inCombat)
                min = true;
            if (bot && HasRealPlayerMaster())
                min = false;

            YieldAIInternalThread(min);
        }

        if (profTopLevel)
            mapProf->aiInternalWallUs += MapProf::ElapsedUs(intT0, MapProf::Clock::now());
    }
    else
    {
        job.mainPlan.Reset();
    }
}

bool PlayerbotAI::TryMountWithGroupMaster(Group const& group)
{
    ObjectGuid const leaderGuid = group.GetLeaderGuid();
    if (!leaderGuid || leaderGuid == bot->GetObjectGuid() || group.IsBattleGroup() ||
        !bot->IsInWorld() || !bot->IsAlive() || bot->IsMounted() || bot->IsBeingTeleported() ||
        bot->GetTransport() || bot->GetSession()->isLogingOut() ||
        bot->IsNonMeleeSpellCasted(false, false, true))
        return false;

    Player* leader = master && master->GetObjectGuid() == leaderGuid ? master : bot->GetMap()->GetPlayer(leaderGuid);
    if (!IsSafe(leader) || !leader->IsInWorld() || !MountValue::IsMountCast(leader->GetCurrentSpell(CURRENT_GENERIC_SPELL)))
        return false;

    if (!HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) && !HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT))
        return false;

    return DoSpecificAction("check mount state", Event("group master mount cast"), true);
}

bool PlayerbotAI::UpdateAIReaction(uint32 elapsed, bool minimal, bool isStunned)
{
    bool reactionFound;
    std::unique_ptr<PerformanceMonitorOperation> pmo;
    if (sPlayerbotAIConfig.perfMonEnabled)
    {
        std::string mapString = WorldPosition(bot).isInstance() ? "I" : std::to_string(bot->GetMapId());
        pmo = sPerformanceMonitor.start(PERF_MON_TOTAL, "PlayerbotAI::UpdateAIReaction " + mapString, nullptr, bot->GetMapId(), bot->GetInstanceId());
    }
    const bool reactionInProgress = reactionEngine->Update(elapsed, minimal, isStunned, reactionFound);
    pmo.reset();
    (void)reactionFound;

    return reactionInProgress;
}

void PlayerbotAI::UpdateFaceTarget(uint32 elapsed, bool minimal)
{
    faceTargetUpdateDelay = faceTargetUpdateDelay > elapsed ? faceTargetUpdateDelay - elapsed : 0U;
    if (faceTargetUpdateDelay <= 0U)
    {
        // Only update the target facing when in combat
        if (IsStateActive(BotState::BOT_STATE_COMBAT))
        {
            // Don't update facing if bot is moving
            if (!sServerFacade.isMoving(bot) && !bot->isMovingOrTurning())
            {
                AiObjectContext* context = GetAiObjectContext();
                Unit* target = bot->GetPlayerbotAI()->GetUnit(AI_VALUE(ObjectGuid, "current target"));
                if(target)
                {
                    // Do not update the facing while pulling
                    Unit* pullTarget = bot->GetPlayerbotAI()->GetUnit(AI_VALUE(ObjectGuid, "pull target"));
                    if (pullTarget == nullptr)
                    {
                        if (!AI_VALUE2(bool, "facing", "current target"))
                        {
                            if (!sServerFacade.UnitIsDead(bot) &&
                                !sServerFacade.IsFrozen(bot) &&
                                !sServerFacade.IsCharmed(bot) &&
                                !bot->IsPolymorphed() &&
                                !bot->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_GHOST) &&
                                !bot->IsBeingTeleported() &&
                                !bot->HasAuraType(SPELL_AURA_MOD_CONFUSE) &&
                                !bot->HasAuraType(SPELL_AURA_MOD_STUN) &&
                                !bot->IsTaxiFlying() &&
                                !bot->hasUnitState(UNIT_STAT_CAN_NOT_REACT_OR_LOST_CONTROL))
                            {
                                sServerFacade.SetFacingTo(bot, target);
                                bot->SetInFront(target);
                                WorldPacket data(MSG_MOVE_SET_FACING);
                                data << bot->GetPackGUID();
                                data << bot->m_movementInfo;
                                bot->GetMover()->SendMessageToSetExcept(data, bot);
                            }
                        }
                    }
                }
            }
        }

        faceTargetUpdateDelay = minimal ? sPlayerbotAIConfig.reactDelay * 10 : sPlayerbotAIConfig.reactDelay * 5;
    }
}

void PlayerbotAI::SetActionDuration(const Action* action)
{
    if (action)
    {
        if(action->IsReaction())
        {
            reactionEngine->SetReactionDuration(action);
        }
        else
        {
            SetAIInternalUpdateDelay(action->GetDuration());
        }
    }
}

void PlayerbotAI::SetActionDuration(uint32 duration)
{
    SetAIInternalUpdateDelay(duration);
}

const Action* PlayerbotAI::GetLastExecutedAction(BotState state) const
{
    const Engine* engine = engines[(uint8)state];
    if(engine)
    {
        return engine->GetLastExecutedAction();
    }

    return nullptr;
}

std::string PlayerbotAI::GetLastAction(BotState state)
{
    Engine* engine = engines[(uint8)state];
    if (engine)
    {
        return engine->GetLastAction();
    }

    return "";
}

std::string PlayerbotAI::GetLastExecutedActionName(BotState state)
{
    const Action* action = GetLastExecutedAction(state);
    if (action)
    {
        return const_cast<Action*>(action)->getName();
    }

    return "";
}

std::string PlayerbotAI::GetLastActionDecision(BotState state)
{
    // The engine's lastAction is a tick log joined by '|'; the final segment is the decision taken.
    std::string log = GetLastAction(state);

    size_t pos = log.find_last_of('|');
    std::string segment = (pos == std::string::npos) ? log : log.substr(pos + 1);

    size_t begin = segment.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos)
    {
        return "";
    }

    size_t end = segment.find_last_not_of(" \t\r\n");
    return segment.substr(begin, end - begin + 1);
}

void PlayerbotAI::SetActionHistorySize(uint32 size)
{
    actionHistorySize = size;

    if (!size)
        actionHistory.clear();
    else
        while (actionHistory.size() > size)
            actionHistory.pop_front();
}

void PlayerbotAI::RecordActionHistory(Action* action, bool executed, bool reaction, uint32 elapsedMs)
{
    if (!actionHistorySize || !action)
        return;

    ActionHistoryEntry entry;
    entry.tick = aiTick;
    entry.timeMs = WorldTimer::getMSTime();
    entry.elapsedMs = elapsedMs;
    entry.action = action->getName();
    entry.executed = executed;
    entry.reaction = reaction;
    entry.targetCounter = aiObjectContext->GetValue<ObjectGuid>("current target")->Get().GetCounter();

    WorldPosition pos(bot);
    entry.x = pos.getX();
    entry.y = pos.getY();
    entry.z = pos.getZ();
    entry.mapId = pos.getMapId();

    actionHistory.push_back(entry);

    while (actionHistory.size() > actionHistorySize)
        actionHistory.pop_front();
}

bool ActionHistoryListener::Before(Action* action, const Event& event)
{
    startMs = WorldTimer::getMSTime();
    return true;
}

void ActionHistoryListener::After(Action* action, bool executed, const Event& event)
{
    ai->RecordActionHistory(action, executed, reaction, WorldTimer::getMSTimeDiff(startMs, WorldTimer::getMSTime()));
}

bool PlayerbotAI::IsImmuneToSpell(uint32 spellId) const
{
    for (std::list<uint32>::iterator i = sPlayerbotAIConfig.immuneSpellIds.begin(); i != sPlayerbotAIConfig.immuneSpellIds.end(); ++i)
    {
        if (spellId == (*i))
        {
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::IsInPve()
{
    return !IsInPvp() && !IsInRaid();
}

bool PlayerbotAI::IsInPvp()
{
    if (IsSafe(bot))
    {
        const bool inDuel = bot->duel && bot->duel->opponent;
        if (!inDuel)
        {
            const bool inBattleground = bot->InBattleGround();
            bool inArena = false;
            if (!inBattleground && !inArena)
            {
                AiObjectContext* context = aiObjectContext;
                const bool isPlayerNear = AI_VALUE(bool, "has enemy player targets");
                if (!isPlayerNear)
                {
                    return false;
                }
            }
        }

        return true;
    }

    return false;
}

bool PlayerbotAI::IsInRaid()
{
    bool inRaidFight = false;
    if (IsSafe(bot))
    {
        const Map* map = bot->GetMap();
        if (map && map->IsRaid())
        {
            inRaidFight = true;
        }
        else if (!IsInPvp() && GetState() == BotState::BOT_STATE_COMBAT)
        {
            AiObjectContext* context = GetAiObjectContext();
            const std::list<ObjectGuid>& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
            for (const ObjectGuid& attackerGuid : attackers)
            {
                Creature* creature = GetCreature(attackerGuid);
                if (creature)
                {
                    const CreatureInfo* creatureInfo = creature->GetCreatureInfo();
                    if (creatureInfo)
                    {
                        if (creatureInfo->Rank == CREATURE_ELITE_WORLDBOSS)
                        {
                            inRaidFight = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    return inRaidFight;
}

bool PlayerbotAI::IsHighFidelityCombat() const
{
    if (!bot || !bot->IsInWorld() || !bot->IsInCombat())
        return false;

    if (bot->InBattleGround())
        return true;

    if (Map const* map = bot->GetMap(); map && (map->IsDungeon() || map->IsRaid()))
        return true;

    if (master && master->isRealPlayer())
        return true;

    auto const& realPlayers = sRandomPlayerbotMgr.GetPlayers();
    if (realPlayers.empty())
        return false;

    if (Group const* grp = bot->GetGroup(); grp && GroupHasOnlineRealPlayer(grp))
        return true;

    float const range = (sPlayerbotAIConfig.reactDistance > 0.0f) ? sPlayerbotAIConfig.reactDistance : 150.0f;
    float const sqRange = range * range;
    uint32 const mapId = bot->GetMapId();
    uint32 const instId = bot->GetInstanceId();
    float const bx = bot->GetPositionX();
    float const by = bot->GetPositionY();

    for (auto const& kv : realPlayers)
    {
        Player const* plr = kv.second;
        if (!plr || !plr->IsInWorld())
            continue;
        if (plr->IsGameMaster() && !plr->isGMVisible())
            continue;
        if (plr->GetMapId() != mapId || plr->GetInstanceId() != instId)
            continue;
        float const dx = plr->GetPositionX() - bx;
        float const dy = plr->GetPositionY() - by;
        if (dx * dx + dy * dy <= sqRange)
            return true;
    }

    return false;
}

Unit* PlayerbotAI::GetActiveEncounterBoss() const
{
    if (!m_activeEncounter || !m_activeEncounterBossGuid || !bot || !bot->IsInWorld())
        return nullptr;
    Map* map = bot->GetMap();
    if (!map)
        return nullptr;
    Unit* boss = map->GetUnit(m_activeEncounterBossGuid);
    if (!boss || !boss->IsInWorld() || !sServerFacade.IsAlive(boss))
        return nullptr;
    return boss;
}

void PlayerbotAI::RefreshActiveEncounter()
{
    if (!bot || !bot->IsInWorld() || !bot->IsAlive() || !bot->IsInCombat())
    {
        m_activeEncounter = nullptr;
        m_activeEncounterBossGuid.Clear();
        return;
    }

    Map* map = bot->GetMap();
    if (!map)
    {
        m_activeEncounter = nullptr;
        m_activeEncounterBossGuid.Clear();
        return;
    }

    uint32 const mapId = map->GetId();
    if (!sBossEncounterDriver.HasSpecsForMap(mapId))
    {
        m_activeEncounter = nullptr;
        m_activeEncounterBossGuid.Clear();
        return;
    }

    // Fast path: keep current cached encounter if the cached boss is still alive and in combat.
    if (m_activeEncounter && m_activeEncounterBossGuid)
    {
        if (Unit* existingBoss = map->GetUnit(m_activeEncounterBossGuid))
        {
            if (existingBoss->IsInWorld() && sServerFacade.IsAlive(existingBoss) && existingBoss->IsInCombat())
                return;
        }
    }

    m_activeEncounter = nullptr;
    m_activeEncounterBossGuid.Clear();

    auto tryMatchUnit = [&](Unit* u) -> bool
    {
        if (!u || !u->IsInWorld() || !u->IsCreature() || !sServerFacade.IsAlive(u) || !u->IsInCombat())
            return false;
        if (ai::BossEncounterSpec const* spec = sBossEncounterDriver.FindSpec(mapId, u->GetEntry()))
        {
            if (spec->requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
                return false;
            m_activeEncounter = spec;
            m_activeEncounterBossGuid = u->GetObjectGuid();
            return true;
        }
        return false;
    };

    if (AiObjectContext* context = aiObjectContext)
    {
        if (ObjectGuid curGuid = AI_VALUE(ObjectGuid, "current target"))
        {
            if (tryMatchUnit(map->GetUnit(curGuid)))
                return;
        }

        std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            if (tryMatchUnit(map->GetUnit(guid)))
                return;
        }
    }

    for (Unit* att : bot->getAttackers())
    {
        if (tryMatchUnit(att))
            return;
    }

    if (Group* grp = bot->GetGroup())
    {
        for (GroupReference* ref = grp->GetFirstMember(); ref; ref = ref->next())
        {
            Player* mate = ref->getSource();
            if (!mate || mate == bot || !mate->IsInWorld() || mate->GetMapId() != mapId)
                continue;
            if (tryMatchUnit(mate->GetVictim()))
                return;
            if (mate->GetSelectionGuid() && tryMatchUnit(map->GetUnit(mate->GetSelectionGuid())))
                return;
        }
    }
}

PlayerTalentSpec PlayerbotAI::GetTalentSpec()
{
    return aiObjectContext->GetValue<PlayerTalentSpec>("talent spec")->Get();
}

void PlayerbotAI::UpdateTalentSpec(PlayerTalentSpec spec)
{
    if(spec == PlayerTalentSpec::TALENT_SPEC_INVALID)
    {
        int talentsTab = 0;
        if(bot->GetLevel() < 10)
        {
            switch (bot->getClass())
            {
                case CLASS_MAGE:
                {
                    talentsTab = 1;
                    break;
                }

                case CLASS_PALADIN:
                {
                    talentsTab = 0;
                    break;
                }

                case CLASS_PRIEST:
                {
                    talentsTab = 1;
                    break;
                }
            }
        }
        else
        {
            talentsTab = AiFactory::GetPlayerSpecTab(bot);
        }

        spec = PlayerTalentSpec(((bot->getClass() * 3) - 2) + talentsTab);
    }

    aiObjectContext->GetValue<PlayerTalentSpec>("talent spec")->Set(spec);
}

bool PlayerbotAI::CanEnterArea(const AreaTrigger* area)
{
    if (!area || !World::IsMapUnlockedByContentPhase(area->target_mapId))
        return false;

    // Champions' Hall (map 449, AT 2532) and Hall of Legends (map 450, AT 2527) require CURRENT visualRank >= ENTER_HALL_RANK (6).
    // Enforce here so random bots cannot bypass Player::GetAreaTriggerLockStatus's PvP rank gate.
    if (area->entry == 2532 || area->target_mapId == 449)
    {
        if (bot->GetTeam() != ALLIANCE || bot->GetHonorRankInfo().visualRank < ENTER_HALL_RANK)
            return false;
    }
    else if (area->entry == 2527 || area->target_mapId == 450)
    {
        if (bot->GetTeam() != HORDE || bot->GetHonorRankInfo().visualRank < ENTER_HALL_RANK)
            return false;
    }

    if (sRandomPlayerbotMgr.IsRandomBot(GetBot()))
    {
        DungeonPersistentState* state = bot->GetBoundInstanceSaveForSelfOrGroup(area->target_mapId);
        Map* map = sMapMgr.FindMap(area->target_mapId, state ? state->GetInstanceId() : 0);
        const MapEntry* mapEntry = sMapStore.LookupEntry(area->target_mapId);

        // check if this account try to abuse reseting instance
        if (mapEntry->IsNonRaidDungeon())
        {
            if (!bot->CanEnterNewInstance(state ? state->GetInstanceId() : 0))
            {
                return false;
            }
        }

        // Map's state check
        if (map && map->IsDungeon())
        {
            // cannot enter if the instance is full (player cap), GMs don't count, must not check when teleporting around the same map
            if (bot->GetMapId() != area->target_mapId)
            {
                if (((DungeonMap*)map)->GetPlayersCountExceptGMs() >= ((DungeonMap*)map)->GetMaxPlayers())
                {
                    return false;
                }

                // In Combat check
                if (map && map->GetInstanceData() && map->GetInstanceData()->IsEncounterInProgress())
                {
                    return false;
                }

                // Bind Checks
                InstancePlayerBind* pBind = bot->GetBoundInstance(area->target_mapId);
                if (pBind && pBind->perm && pBind->state != state)
                {
                    return false;
                }

                if (pBind && pBind->perm && pBind->state != map->GetPersistentState())
                {
                    return false;
                }
            }
        }

        return true;
    }

    return false;
}

void PlayerbotAI::Unmount()
{
    bot->RemoveSpellsCausingAura(SPELL_AURA_MOUNTED);
    if ((bot->IsMounted() || bot->GetMountID()) && !bot->IsTaxiFlying())
    {
        bot->Unmount();
        bot->UpdateSpeed(MOVE_RUN, true);
        bot->UpdateSpeed(MOVE_RUN, false);

        if (bot->IsFlying())
        {
            bot->GetMotionMaster()->MoveFall();
            if (bot->m_movementInfo.HasMovementFlag(MOVEFLAG_LEVITATING))
                bot->m_movementInfo.RemoveMovementFlag(MOVEFLAG_LEVITATING);
        }
    }
}

bool PlayerbotAI::IsStateActive(BotState state) const
{
    return currentEngine == engines[(uint8)state];
}

time_t PlayerbotAI::GetCombatStartTime() const
{
    return aiObjectContext->GetValue<time_t>("combat start time")->Get();
}

void PlayerbotAI::OnCombatStarted()
{
    if(!IsStateActive(BotState::BOT_STATE_COMBAT))
    {
        // Reset the combat start timestamp, unless Reset() kept it because the bot never left combat
        if (!aiObjectContext->GetValue<time_t>("combat start time")->Get())
            aiObjectContext->GetValue<time_t>("combat start time")->Set(time(0));

        // Update stay position on location when combat starts
        if (HasStrategy("stay", BotState::BOT_STATE_COMBAT) && !HasStrategy("stay", BotState::BOT_STATE_NON_COMBAT))
        {
            aiObjectContext->GetValue<PositionEntry>("pos", "stay")->Set(PositionEntry(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ(), bot->GetMapId()));
        }

        // Stop follow movement on combat start
        if (!(HasStrategy("follow", BotState::BOT_STATE_COMBAT) || HasStrategy("wander", BotState::BOT_STATE_COMBAT)) &&
            (HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) || HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT)))
        {
            StopMoving();
        }

        aiObjectContext->GetValue<std::list<ObjectGuid>>("attackers", 1)->Reset();
        aiObjectContext->GetValue<bool>("has attackers")->Reset();

        if (m_cachedSquad && m_cachedSquad->GetPullState() == ai::SquadPullState::Pulling)
        {
            bool shouldEngage = false;
            ObjectGuid const pullerGuid = m_cachedSquad->GetPullerGuid();
            ObjectGuid const pullTargetGuid = m_cachedSquad->GetPullTargetGuid();
            Unit* pullTarget = pullTargetGuid ? GetUnit(pullTargetGuid) : nullptr;
            if (!pullTarget)
            {
                shouldEngage = true;
            }
            else
            {
                bool const isPuller = (bot->GetObjectGuid() == pullerGuid);
                float const arriveDist = isPuller ? 10.0f : 12.0f;
                if (sServerFacade.GetDistance2d(bot, pullTarget) <= arriveDist)
                    shouldEngage = true;
                else
                {
                    if (!isPuller)
                    {
                        if (Unit* puller = pullerGuid ? GetUnit(pullerGuid) : nullptr)
                        {
                            if (sServerFacade.GetDistance2d(puller, pullTarget) <= 10.0f)
                                shouldEngage = true;
                        }
                    }
                    if (!shouldEngage)
                    {
                        uint32 anchorMap = 0;
                        float ax = 0.0f, ay = 0.0f, az = 0.0f;
                        if (m_cachedSquad->GetPullAnchor(anchorMap, ax, ay, az) && pullTarget->GetMapId() == anchorMap)
                        {
                            float const dx = pullTarget->GetPositionX() - ax;
                            float const dy = pullTarget->GetPositionY() - ay;
                            if ((dx * dx + dy * dy) <= 100.0f)
                                shouldEngage = true;
                        }
                    }
                }
            }
            if (shouldEngage)
                m_cachedSquad->SetPullState(ai::SquadPullState::Engaged);
        }

        ChangeEngine(BotState::BOT_STATE_COMBAT);
        if (bot->IsSitState())
        {
            ResetAIInternalUpdateDelay();
        }
    }
}

void PlayerbotAI::OnCombatEnded()
{
    m_activeEncounter = nullptr;
    m_activeEncounterBossGuid.Clear();

    if (!IsStateActive(BotState::BOT_STATE_NON_COMBAT))
    {
        // Reset the combat start timestamp
        aiObjectContext->GetValue<time_t>("combat start time")->Set(0);

        // Stop following or chasing on combat end (prevents ChaseMovementGenerator from
        // continuing to track a vanished/stealthed target after combat drops).
        bool const isChasing = bot->GetMotionMaster() &&
            bot->GetMotionMaster()->GetCurrentMovementGeneratorType() == CHASE_MOTION_TYPE;
        if (isChasing ||
            ((HasStrategy("follow", BotState::BOT_STATE_COMBAT) || HasStrategy("wander", BotState::BOT_STATE_COMBAT)) &&
             !(HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) || HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT))))
        {
            StopMoving();
        }

        // Drop any held target/selection that is now hidden in stealth or invisibility.
        auto clearIfHidden = [&](const char* key)
        {
            ObjectGuid guid = aiObjectContext->GetValue<ObjectGuid>(key)->Get();
            if (!guid)
                return;
            Unit* u = GetUnit(guid);
            if (!u || PossibleTargetsValue::IsHiddenFrom(u, bot))
                aiObjectContext->GetValue<ObjectGuid>(key)->Set(ObjectGuid());
        };
        clearIfHidden("current target");
        clearIfHidden("attack target");
        clearIfHidden("pull target");

        if (ObjectGuid selGuid = bot->GetSelectionGuid())
        {
            Unit* sel = GetUnit(selGuid);
            if (sel && PossibleTargetsValue::IsHiddenFrom(sel, bot))
            {
                bot->SetSelectionGuid(ObjectGuid());
                bot->AttackStop();
            }
        }

        if (m_cachedSquad && bot)
        {
            m_cachedSquad->ClearIncomingHealFrom(bot->GetObjectGuid());
            if (Group* group = bot->GetGroup())
            {
                bool anyOtherInCombat = false;
                uint32 const mapId = bot->GetMapId();
                uint32 const instanceId = bot->GetInstanceId();
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->getSource();
                    if (!member || member == bot || !member->IsInWorld() || !member->IsAlive())
                        continue;
                    if (member->GetMapId() != mapId || member->GetInstanceId() != instanceId)
                        continue;
                    if (member->IsInCombat())
                    {
                        anyOtherInCombat = true;
                        break;
                    }
                }
                if (!anyOtherInCombat)
                    m_cachedSquad->OnGroupCombatEnded();
            }
        }

        ChangeEngine(BotState::BOT_STATE_NON_COMBAT);
    }
}

void PlayerbotAI::OnDeath()
{
    if (!IsStateActive(BotState::BOT_STATE_DEAD) && !sServerFacade.IsAlive(bot))
    {
        m_activeEncounter = nullptr;
        m_activeEncounterBossGuid.Clear();
        StopMoving();

        if (m_cachedSquad && bot)
        {
            m_cachedSquad->ClearIncomingHealFrom(bot->GetObjectGuid());
            m_cachedSquad->ClearStickyTasksForAssignee(bot->GetObjectGuid());
        }

        Player* master = GetMaster();
        AiObjectContext* context = aiObjectContext;
        if (!HasActivePlayerMaster() && !bot->InBattleGround())
        {

            SET_AI_VALUE(uint32, "death count", AI_VALUE(uint32, "death count") + 1);

            if (sPlayerbotAIConfig.hasLog("deaths.csv"))
            {
                WorldPosition botPos(bot);

                std::ostringstream out;
                out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
                out << bot->GetName() << ",";
                out << std::fixed << std::setprecision(2);

                out << std::to_string(bot->getRace()) << ",";
                out << std::to_string(bot->getClass()) << ",";
                float subLevel = ((float)bot->GetLevel() + ((float)bot->GetUInt32Value(PLAYER_XP) / (float)bot->GetUInt32Value(PLAYER_NEXT_LEVEL_XP)));

                out << subLevel << ",";

                botPos.printWKT(out);

                AiObjectContext* context = GetAiObjectContext();

                Unit* ctarget = bot->GetPlayerbotAI()->GetUnit(AI_VALUE(ObjectGuid, "current target"));

                if (ctarget)
                {
                    out << "\"" << ctarget->GetName() << "\"," << ctarget->GetLevel() << "," << ctarget->GetHealthPercent() << ",";
                }
                else
                    out << "\"none\",0,100,";

                std::list<ObjectGuid> targets = AI_VALUE_LAZY(std::list<ObjectGuid>, "all targets");

                out << "\"";

                uint32 adds = 0;

                for (auto target : targets)
                {
                    if (!target.IsCreature())
                        continue;

                    Unit* unit = GetUnit(target);
                    if (!unit)
                        continue;

                    if (unit->GetVictim() != bot)
                        continue;

                    if (unit == ctarget)
                        continue;

                    out << unit->GetName() << "(" << unit->GetLevel() << ")";

                    adds++;
                }

                out << "\"," << std::to_string(adds);

                sPlayerbotAIConfig.logRaw("deaths.csv", out.str());
            }
        }

        SET_AI_VALUE(ObjectGuid, "current target", ObjectGuid());
        SET_AI_VALUE(ObjectGuid, "enemy player target", ObjectGuid());
        SET_AI_VALUE(ObjectGuid, "pull target", ObjectGuid());
        SET_AI_VALUE(ObjectGuid, "attack target", ObjectGuid());
        SET_AI_VALUE(LootObject, "loot target", LootObject());
        SET_AI_VALUE(time_t, "combat start time", 0);
        SET_AI_VALUE2(bool, "manual bool", "enemies near corpse", false);
        SET_AI_VALUE2(bool, "manual bool", "enemies near graveyard", false);
        ChangeEngine(BotState::BOT_STATE_DEAD);

        // Persistent social mood & episodic wipe memory (works in both bot-only and human-grouped dungeons)
        if (!bot->InBattleGround())
        {
            Map* map = bot->GetMap();
            Group* grp = bot->GetGroup();
            bool recordedWipe = false;
            if (grp && map && map->IsDungeon())
            {
                uint32 sameMapCount = 0;
                uint32 deadCount = 0;
                for (Group::MemberSlot const& slot : grp->GetMemberSlots())
                {
                    Player* member = map->GetPlayer(slot.guid);
                    if (!member || !IsSafe(member))
                        continue;
                    ++sameMapCount;
                    if (!member->IsAlive())
                        ++deadCount;
                }
                if (deadCount >= 2 || sameMapCount <= 2)
                {
                    std::string locName;
                    if (MapEntry const* me = sMapStore.LookupEntry(bot->GetMapId()))
                        locName = me->name[0];
                    if (locName.empty())
                        locName = "a dungeon";
                    sBotSocialMgr.RecordWipe(bot, locName);
                    recordedWipe = true;
                }
            }
            if (!recordedWipe)
                sBotSocialMgr.AdjustMood(bot->GetGUIDLow(), -2);
        }

        if (sPlayerbotAIConfig.llmReactiveChat && !bot->InBattleGround())
        {
            if (Group* grp = bot->GetGroup(); grp && GroupHasOnlineRealPlayer(grp))
            {
                uint32 sameMapCount = 0;
                uint32 deadCount = 0;
                Map* map = bot->GetMap();
                for (Group::MemberSlot const& slot : grp->GetMemberSlots())
                {
                    Player* member = map ? map->GetPlayer(slot.guid) : nullptr;
                    if (!member || !IsSafe(member))
                        continue;
                    ++sameMapCount;
                    if (!member->IsAlive())
                        ++deadCount;
                }

                if (deadCount >= 2 || (sameMapCount <= 2 && map && map->IsDungeon()))
                {
                    std::string locName;
                    if (map && map->IsDungeon())
                    {
                        if (MapEntry const* me = sMapStore.LookupEntry(bot->GetMapId()))
                            locName = me->name[0];
                    }
                    if (locName.empty())
                    {
                        if (AreaTableEntry const* z = GetCurrentZone())
                            locName = GetLocalizedAreaName(z);
                        else
                            locName = "here";
                    }

                    ChatChannelSource const src = grp->IsRaidGroup() ? ChatChannelSource::SRC_RAID : ChatChannelSource::SRC_PARTY;
                    std::string const scope = "wipe|" + std::to_string(grp->GetId());
                    std::string const details = std::to_string(deadCount) + "/" + std::to_string(sameMapCount) + " down in " + locName;
                    ChatReplyAction::QueueReactiveLlmChat(bot, src, PlayerbotLLMInterface::BuildReactiveEventTopicPrompt("wipe", details), scope, 120, 90, urand(1500, 3500));
                }
            }
        }
    }
}

void PlayerbotAI::OnResurrected()
{
    if (IsStateActive(BotState::BOT_STATE_DEAD) && sServerFacade.IsAlive(bot))
    {
        // Stop following on resurrected
        if ((HasStrategy("follow", BotState::BOT_STATE_COMBAT) || HasStrategy("wander", BotState::BOT_STATE_COMBAT)) &&
            !(HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) || HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT)))
        {
            StopMoving();
        }

        ChangeEngine(BotState::BOT_STATE_NON_COMBAT);
    }
}

void PlayerbotAI::HandleCommands()
{
    ExternalEventHelper helper(aiObjectContext);
    std::list<ChatCommandHolder> delayed;
    while (!chatCommands.empty())
    {
        ChatCommandHolder holder = chatCommands.front();
        time_t checkTime = holder.GetTime();
        if (checkTime && time(0) < checkTime)
        {
            delayed.push_back(holder);
            chatCommands.pop();
            continue;
        }

        std::string command = holder.GetCommand();
        Player* owner = holder.GetOwner();
        bool const handled = helper.ParseChatCommand(command, owner);
        if (!handled && holder.GetType() == CHAT_MSG_WHISPER)
        {
            //ostringstream out; out << "Unknown command " << command;
            //TellPlayer(out);
            //helper.ParseChatCommand("help");
        }

        chatCommands.pop();
        // Dispatch one handled chat command per reaction cycle so multi-line macros execute in
        // FIFO order and strategy changes (e.g. follow/stay -> Init() -> queue.Clear()) never
        // wipe subsequent commands queued in the same tick.
        if (handled)
            break;
    }

    for (std::list<ChatCommandHolder>::iterator i = delayed.begin(); i != delayed.end(); ++i)
    {
        chatCommands.push(*i);
    }
}

void PlayerbotAI::RunOnOwningThread(Player* target, std::function<void(Player*)> action)
{
    if (!target || !action)
        return;

    // IsSafe() bundles the same-map/same-instance check and excludes targets that are mid-teleport,
    // so when it holds we are on the target's own thread and can run inline.
    if (target->IsInWorld() && IsSafe(target))
    {
        action(target);
        return;
    }

    // The target belongs to another map: defer to the world thread. The action must not
    // trust the raw pointer, so the target is resolved again by guid when it runs.
    ObjectGuid targetGuid = target->GetObjectGuid();
    sWorld.GetMessager().AddMessage([targetGuid, action](World* /*world*/)
    {
        Player* p = sObjectAccessor.FindPlayer(targetGuid);
        if (p && p->IsInWorld() && !p->IsBeingTeleported())
            action(p);
    });
}

namespace
{
    thread_local bool worldThread = false;
}

void PlayerbotAI::SetWorldThread()
{
    worldThread = true;
}

bool PlayerbotAI::IsWorldThread()
{
    return worldThread;
}

void PlayerbotAI::RunInWorldThread(std::function<void(Player*)> function)
{
    if (!function)
        return;

    if (IsWorldThread())
    {
        function(bot);
        return;
    }

    ObjectGuid botGuid = bot->GetObjectGuid();
    sWorld.GetMessager().AddMessage([botGuid, function](World* /*world*/)
    {
        Player* bot = sObjectMgr.GetPlayer(botGuid, false);
        if (bot && bot->GetPlayerbotAI())
            function(bot);
    });
}

bool PlayerbotAI::RunActionInWorldThread(const std::string& name, Event& event)
{
    if (IsWorldThread())
        return false;

    ObjectGuid ownerGuid = event.getOwner() ? event.getOwner()->GetObjectGuid() : ObjectGuid();
    std::string source = event.getSource();
    std::string param = event.getParam();
    WorldPacket packet(event.getPacket());
    RunInWorldThread([name, ownerGuid, source, param, packet](Player* bot)
    {
        if (!bot->IsInWorld())
            return;

        Player* owner = nullptr;
        if (ownerGuid)
        {
            owner = sObjectMgr.GetPlayer(ownerGuid);
            if (!owner)
                return;
        }

        WorldPacket eventPacket(packet);
        bot->GetPlayerbotAI()->DoSpecificAction(name, Event(source, param, eventPacket, owner), true);
    });
    return true;
}

bool PlayerbotAI::SendSummonRequest(Player* summoner, Player* target)
{
    if (!summoner)
        return false;

    float x, y, z;
    summoner->GetPosition(x, y, z);
    return SendSummonRequest(summoner, target, summoner->GetMapId(), x, y, z);
}

bool PlayerbotAI::SendSummonRequest(Player* summoner, Player* target, uint32 mapId, float x, float y, float z)
{
    if (!summoner || !target || !target->GetSession())
        return false;

    // The normal summon response path (WorldSession::HandleSummonResponseOpcode) refuses dead or
    // in-combat players, so let the caller fall back to a direct teleport in those cases.
    if (!target->IsAlive() || target->IsInCombat())
        return false;

    target->SetSummonPoint(mapId, x, y, z, summoner->GetObjectGuid());

    WorldPacket data(SMSG_SUMMON_REQUEST, 8 + 4 + 4);
    data << summoner->GetObjectGuid();
    data << uint32(summoner->GetZoneId());
    data << uint32(MAX_PLAYER_SUMMON_DELAY * IN_MILLISECONDS);
    target->GetSession()->SendPacket(data);
    return true;
}

bool PlayerbotAI::SendResurrectRequest(Player* summoner, Player* target, uint32 mapId, float x, float y, float z)
{
    if (!summoner || !target || !target->GetSession())
        return false;

    // Only dead targets without an already pending request can be resurrected.
    if (target->IsAlive() || target->isRessurectRequested())
        return false;

    // Any valid SpellEntry works - AddResurrectRequest only reads SPELL_ATTR_EX3_NO_RES_TIMER from
    // it; health/mana are supplied explicitly below.
    SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(2008); // Ancestral Spirit
    if (!spellInfo)
        return false;

    // The caster is a player, so ResurrectUsingRequestDataInit teleports the target to the stored
    // location before resurrecting it. The target accepts and applies both on its own map thread.
    target->AddResurrectRequest(summoner->GetObjectGuid(), spellInfo, Position(x, y, z, 0.0f), mapId, target->GetMaxHealth(), target->GetMaxPower(POWER_MANA), false, "");
    return true;
}

namespace
{
    std::mutex killLogMutex;
    std::map<uint32, time_t> killLogRegistry;

    bool MarkKillLogged(ObjectGuid guid)
    {
        time_t now = time(nullptr);
        std::scoped_lock lock(killLogMutex);
        for (auto it = killLogRegistry.begin(); it != killLogRegistry.end();)
        {
            if (now - it->second > 60)
                it = killLogRegistry.erase(it);
            else
                ++it;
        }
        if (killLogRegistry.find(guid.GetCounter()) != killLogRegistry.end())
            return false;
        killLogRegistry[guid.GetCounter()] = now;
        return true;
    }
}

void PlayerbotAI::LogKillEvents()
{
    if (!bot->IsInWorld())
        return;

    Map* map = bot->GetMap();
    if (!map)
        return;

    bool logging = sPlayerbotAIConfig.hasLog("bot_events.csv");

    AiObjectContext* context = GetAiObjectContext();
    ObjectGuid target = AI_VALUE(ObjectGuid, "current target");

    auto logIfDead = [this, map, logging](ObjectGuid guid)
    {
        if (guid.IsPlayer())
        {
            Player* victim = map->GetPlayer(guid);
            if (!victim || victim->IsAlive() || victim == bot || victim->GetTeam() == bot->GetTeam())
                return;
            if (CountProgressKill(guid))
                sBotSocialMgr.RecordPvpKill(bot, victim);
            return;
        }

        if (!guid.IsCreature())
            return;

        Creature* creature = map->GetCreature(guid);
        if (!creature || creature->IsAlive())
            return;

        if (CountProgressKill(guid))
        {
            progressKills++;
            killTimes.push_back(time(0));
            while (!killTimes.empty() && time(0) - killTimes.front() > 15 * MINUTE)
                killTimes.pop_front();
            while (killTimes.size() > 200)
                killTimes.pop_front();

            // Persistent episodic memory & teammate affinity for dungeon/raid/world boss kills
            bool const isTrackedBoss = creature->IsWorldBoss() ||
                (creature->GetCreatureInfo()->ExtraFlags & CREATURE_EXTRA_FLAG_INSTANCE_BIND) != 0 ||
                (map->IsDungeon() && creature->GetCreatureInfo()->Rank == CREATURE_ELITE_RAREELITE);
            if (isTrackedBoss && !bot->InBattleGround())
            {
                std::vector<uint32> teammateGuids;
                if (Group* grp = bot->GetGroup())
                {
                    teammateGuids.reserve(grp->GetMembersCount());
                    for (Group::MemberSlot const& slot : grp->GetMemberSlots())
                    {
                        if (slot.guid == bot->GetObjectGuid())
                            continue;
                        if (Player* mate = map->GetPlayer(slot.guid))
                        {
                            if (IsSafe(mate))
                                teammateGuids.push_back(mate->GetGUIDLow());
                        }
                    }
                }
                sBotSocialMgr.RecordBossKill(bot, creature->GetName(), teammateGuids, map->IsRaid());
            }

            if (sPlayerbotAIConfig.llmReactiveChat && !bot->InBattleGround())
            {
                Group* grp = bot->GetGroup();
                bool const hasRealGrp = (grp && GroupHasOnlineRealPlayer(grp));
                bool const hasRealGuild = (!hasRealGrp && creature->IsWorldBoss() && bot->GetGuildId() && GuildHasOnlineRealPlayer(bot->GetGuildId()));

                if (hasRealGrp || hasRealGuild)
                {
                    bool const isBoss = creature->IsWorldBoss() ||
                        (creature->GetCreatureInfo()->ExtraFlags & CREATURE_EXTRA_FLAG_INSTANCE_BIND) != 0 ||
                        (map->IsDungeon() && (creature->GetCreatureInfo()->Rank == CREATURE_ELITE_RAREELITE ||
                            !sTravelMgr.GetDestinations(PlayerTravelInfo(bot), (uint32)TravelDestinationPurpose::Boss, { static_cast<int32>(creature->GetEntry()) }, false, 1000.0f).empty()));

                    if (isBoss)
                    {
                        std::string locName;
                        if (map->IsDungeon())
                        {
                            if (MapEntry const* me = sMapStore.LookupEntry(bot->GetMapId()))
                                locName = me->name[0];
                        }
                        if (locName.empty())
                        {
                            if (AreaTableEntry const* z = GetCurrentZone())
                                locName = GetLocalizedAreaName(z);
                            else
                                locName = "Azeroth";
                        }

                        std::string const details = std::string(creature->GetName()) + " in " + locName;
                        if (hasRealGrp)
                        {
                            ChatChannelSource const src = grp->IsRaidGroup() ? ChatChannelSource::SRC_RAID : ChatChannelSource::SRC_PARTY;
                            std::string const scope = "boss|" + std::to_string(grp->GetId()) + "|" + std::to_string(creature->GetObjectGuid().GetCounter());
                            ChatReplyAction::QueueReactiveLlmChat(bot, src, PlayerbotLLMInterface::BuildReactiveEventTopicPrompt("boss_kill", details), scope, 45, 60, urand(900, 2400));
                        }
                        else if (hasRealGuild)
                        {
                            std::string const scope = "boss_g|" + std::to_string(bot->GetGuildId()) + "|" + std::to_string(creature->GetObjectGuid().GetCounter());
                            ChatReplyAction::QueueReactiveLlmChat(bot, ChatChannelSource::SRC_GUILD, PlayerbotLLMInterface::BuildReactiveEventTopicPrompt("boss_kill", details), scope, 90, 90, urand(1200, 3000));
                        }
                    }
                }
            }
        }

        if (logging && MarkKillLogged(guid))
            sPlayerbotAIConfig.logEvent(this, "KillCreature", creature->GetName(), std::to_string(creature->GetEntry()));
    };

    if (target != m_killWatchTarget)
    {
        ObjectGuid previous = m_killWatchTarget;
        m_killWatchTarget = target;
        logIfDead(previous);
    }

    logIfDead(target);
}

void PlayerbotAI::SetStuckDroppedTarget(ObjectGuid guid)
{
    if (!guid)
        return;

    stuckDroppedTarget = guid;
    stuckDroppedTime = WorldTimer::getMSTime();
}

bool PlayerbotAI::IsStuckDroppedTarget(ObjectGuid guid) const
{
    return guid && guid == stuckDroppedTarget && WorldTimer::getMSTimeDiff(stuckDroppedTime, WorldTimer::getMSTime()) < 60000;
}

bool PlayerbotAI::CountProgressKill(ObjectGuid guid)
{
    time_t now = time(0);

    for (auto it = progressKillRegistry.begin(); it != progressKillRegistry.end();)
    {
        if (now - it->second > 60)
            it = progressKillRegistry.erase(it);
        else
            ++it;
    }

    if (progressKillRegistry.find(guid.GetCounter()) != progressKillRegistry.end())
        return false;

    progressKillRegistry[guid.GetCounter()] = now;
    return true;
}

uint32 PlayerbotAI::GetKillCount(uint32 window) const
{
    time_t now = time(0);

    uint32 count = 0;
    for (time_t killed : killTimes)
    {
        if (now - killed <= (time_t)window)
            count++;
    }

    return count;
}

bool PlayerbotAI::IsStuckRearmed(const std::string& check) const
{
    if (!sPlayerbotAIConfig.stuckRearmSec)
        return false;

    auto it = stuckRearm.find(check);
    if (it == stuckRearm.end())
        return false;

    return time(0) - it->second < (time_t)sPlayerbotAIConfig.stuckRearmSec;
}

void PlayerbotAI::MarkStuckRearmed(const std::string& check)
{
    stuckRearm[check] = time(0);
}

void PlayerbotAI::UpdateAIInternal(uint32 elapsed, bool minimal)
{
    if (bot->IsBeingTeleported() || !bot->IsInWorld())
        return;

    aiTick++;

    std::unique_ptr<PerformanceMonitorOperation> pmo;
    if (sPlayerbotAIConfig.perfMonEnabled)
    {
        std::string mapString = WorldPosition(bot).isInstance() ? "I" : std::to_string(bot->GetMapId());
        pmo = sPerformanceMonitor.start(PERF_MON_TOTAL, "PlayerbotAI::UpdateAIInternal " + mapString, nullptr, bot->GetMapId(), bot->GetInstanceId());
    }

    ExternalEventHelper helper(aiObjectContext);

    // chat replies
    std::queue<ChatQueuedReply> pendingReplies;
    {
        std::scoped_lock lock(chatRepliesMutex);
        if (!chatReplies.empty())
            pendingReplies.swap(chatReplies);
    }

    std::list<ChatQueuedReply> delayedResponses;
    while (!pendingReplies.empty())
    {
        ChatQueuedReply holder = pendingReplies.front();
        time_t checkTime = holder.m_time;
        if (checkTime && time(0) < checkTime)
        {
            delayedResponses.push_back(holder);
            pendingReplies.pop();
            continue;
        }
        ChatReplyAction::ChatReplyDo(bot, holder.m_type, holder.m_guid1, holder.m_guid2, holder.m_msg, holder.m_chanName, holder.m_name);
        pendingReplies.pop();
    }

    if (!delayedResponses.empty())
    {
        std::scoped_lock lock(chatRepliesMutex);
        for (std::list<ChatQueuedReply>::iterator i = delayedResponses.begin(); i != delayedResponses.end(); ++i)
        {
            chatReplies.push(*i);
        }
    }
    // logout if logout timer is ready or if instant logout is possible
    if (bot->IsStunnedByLogout() || bot->GetSession()->isLogingOut())
    {
        WorldSession* botWorldSessionPtr = bot->GetSession();
        bool logout = botWorldSessionPtr->ShouldLogOut(time(nullptr));
        if (!master || master->GetSession()->GetState() != WORLD_SESSION_STATE_READY)
            logout = true;

        if (bot->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_RESTING) || bot->IsTaxiFlying() ||
            botWorldSessionPtr->GetSecurity() >= (AccountTypes)sWorld.getConfig(CONFIG_UINT32_INSTANT_LOGOUT))
        {
            logout = true;
        }

        if (master && (master->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_RESTING) || master->IsTaxiFlying() ||
            (master->GetSession() && master->GetSession()->GetSecurity() >= (AccountTypes)sWorld.getConfig(CONFIG_UINT32_INSTANT_LOGOUT))))
        {
            logout = true;
        }

        if (logout && !bot->GetSession()->ShouldLogOut(time(nullptr)))
        {
            SetShouldLogOut(true);
            return;
        }

        SetAIInternalUpdateDelay(sPlayerbotAIConfig.reactDelay);
        return;
    }

    botOutgoingPacketHandlers.Handle(helper);
    if (m_masterPacketHandlersInit.load(std::memory_order_acquire))
    {
        masterIncomingPacketHandlers.Handle(helper);
        masterOutgoingPacketHandlers.Handle(helper);
    }

	DoNextAction(minimal);
    LogKillEvents();
}

bool PlayerbotAI::IsDrivingVehicle(Player* player)
{
    return false;
}

bool PlayerbotAI::NeedsVehicleDetach(Player* player)
{
    if (!IsDrivingVehicle(player))
        return false;

    return false;
}

bool PlayerbotAI::DetachFromVehicle(Player* player)
{
    return false;
}

bool PlayerbotAI::TeleportSafe(Player* who, uint32 mapId, float x, float y, float z, float o, uint32 options)
{
    if (!who)
        return false;

    if (IsDrivingVehicle(who))
        DetachFromVehicle(who);

    return who->TeleportTo(mapId, x, y, z, o, options);
}

bool PlayerbotAI::TeleportSafe(Player* who, WorldPosition const& pos, uint32 options)
{
    return TeleportSafe(who, pos.getMapId(), pos.getX(), pos.getY(), pos.getZ(), pos.getO(), options);
}

bool PlayerbotAI::IsTeleportSpell(uint32 spellId)
{
    if (spellId == 8690 || spellId == 556)
        return true;

    SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellId);
    if (!spellInfo)
        return false;

    if (!IsSpellHaveEffect(spellInfo, SPELL_EFFECT_TELEPORT_UNITS) && !IsSpellHaveEffect(spellInfo, SPELL_EFFECT_TELEPORT_UNITS_FACE_CASTER))
        return false;

    return sSpellMgr.GetSpellTargetPosition(spellId) != nullptr;
}

void PlayerbotAI::HandleTeleportAck()
{
    bool const wasNear = bot->IsBeingTeleportedNear();
    bool const wasFar = bot->IsBeingTeleportedFar();

    if (IsRealPlayer() && wasFar)
        return;

    StopMoving();

    if (wasNear)
    {
        if (!bot->GetMotionMaster()->empty())
            if (MovementGenerator* movgen = bot->GetMotionMaster()->top())
                movgen->Interrupt(*bot);

       /* WorldLocation dest = bot->GetTeleportDest();
        bot->Relocate(dest.coord_x, dest.coord_y, dest.coord_z, dest.orientation);*/

        WorldPacket p = WorldPacket(MSG_MOVE_TELEPORT_ACK, 8 + 4 + 4);
        p << bot->GetObjectGuid();
        p << (uint32) 0; // supposed to be flags? not used currently
        p << (uint32) time(0); // time - not currently used
        bot->GetSession()->HandleMoveTeleportAckOpcode(p);

        // add delay to simulate teleport delay
        SetAIInternalUpdateDelay(urand(1000, 2000));
    }
    else if (wasFar)
    {
        bot->GetSession()->HandleMoveWorldportAckOpcode();
        SetAIInternalUpdateDelay(urand(2000, 5000));
    }

    if ((wasFar || wasNear) && bot->IsInWorld() && !bot->IsTaxiFlying() && !bot->GetTransport() && !bot->IsBeingTeleportedFar())
    {
        bot->GetMotionMaster()->Clear(false, true);
        bot->GetMotionMaster()->MoveIdle();
        StopMoving();

        if (wasFar && aiObjectContext)
        {
            if (aiObjectContext->HasValue("last movement"))
            {
                if (Value<LastMovement&>* lastMoveValue = aiObjectContext->GetValue<LastMovement&>("last movement"))
                {
                    LastMovement& lastMove = lastMoveValue->Get();
                    lastMove.lastPath.clear();
                    lastMove.lastMoveShort = WorldPosition();
                    lastMove.lastAreaTrigger = 0;
                    lastMove.nextTeleport = 0;
                    lastMove.pendingPath.clear();
                    lastMove.pendingFlee.clear();
                }
            }

            if (aiObjectContext->HasValue("last area trigger"))
            {
                if (Value<LastMovement&>* lastAtValue = aiObjectContext->GetValue<LastMovement&>("last area trigger"))
                {
                    lastAtValue->Get().lastAreaTrigger = 0;
                }
            }
        }
    }

    if (IsRealPlayer())
        bot->SendHeartBeat();

    Reset();
}

void PlayerbotAI::Reset(bool full)
{
    AiObjectContext* context = aiObjectContext;

    if (bot->IsTaxiFlying())
        return;

    if (!HasActivePlayerMaster() && currentEngine == engines[(uint8)BotState::BOT_STATE_COMBAT] && sServerFacade.IsInCombat(bot) && time(0) - AI_VALUE(time_t,"combat start time") > 5 * MINUTE)
    {
        bot->CombatStop();
    }

    currentEngine = engines[(uint8)BotState::BOT_STATE_NON_COMBAT];
    currentState = BotState::BOT_STATE_NON_COMBAT;
    ResetAIInternalUpdateDelay();
    reactionEngine->Reset();
    whispers.clear();

    PullStrategy* strategy = PullStrategy::Get(this);
    if (strategy)
        strategy->OnPullEnded();

    RESET_AI_VALUE(ObjectGuid,"old target");
    RESET_AI_VALUE(ObjectGuid,"current target");
    RESET_AI_VALUE(ObjectGuid,"pull target");
    RESET_AI_VALUE(ObjectGuid,"attack target");
    RESET_AI_VALUE(GuidPosition,"rpg target");
    RESET_AI_VALUE(LootObject,"loot target");
    RESET_AI_VALUE(uint32,"lfg proposal");
    // Keep the combat clock running while still in combat, so the 5 minute CombatStop() above can trigger
    if (!sServerFacade.IsInCombat(bot))
        RESET_AI_VALUE(time_t,"combat start time");
    bot->SetSelectionGuid(ObjectGuid());

    LastSpellCast & lastSpell = AI_VALUE(LastSpellCast&,"last spell cast");
    lastSpell.Reset();

    if (bot->GetTradeData())
        bot->TradeCancel(true);

    if (full)
    {
        RESET_AI_VALUE(LastMovement&,"last movement");
        RESET_AI_VALUE(LastMovement&,"last area trigger");
        RESET_AI_VALUE(LastMovement&,"last taxi");

        TravelTarget* target = AI_VALUE(TravelTarget*, "travel target");
        sTravelMgr.SetNullTravelTarget(target);
        target->SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
        target->SetExpireIn(1000);

        *AI_VALUE(FutureDestinations*, "future travel destinations") = FutureDestinations();
        RESET_AI_VALUE2(std::string, "manual string", "future travel purpose");
        RESET_AI_VALUE2(int, "manual int", "future travel relevance");

        InterruptSpell();

        StopMoving();

        jumpTime = 0;
        fallAfterJump = false;
        ResetJumpDestination();

        WorldSession* botWorldSessionPtr = bot->GetSession();
        bool logout = botWorldSessionPtr->ShouldLogOut(time(nullptr));

        // cancel logout
        if (!logout && (bot->IsStunnedByLogout() || bot->GetSession()->isLogingOut()))
        {
            WorldPacket p;
            bot->GetSession()->HandleLogoutCancelOpcode(p);
            TellPlayer(GetMaster(), BOT_TEXT("logout_cancel"));
        }
    }

    AI_VALUE(std::set<ObjectGuid>&,"ignore rpg target").clear();

    if (bot->IsTaxiFlying())
    {
        bot->OnTaxiFlightEject(true);
    }

    if (full)
    {
        for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; i++)
        {
            engines[i]->Init();
        }
    }
}

std::map<std::string,ChatMsg> chatMap;

bool PlayerbotAI::IsAllowedCommand(std::string text)
{
    if (unsecuredCommands.empty())
    {
        unsecuredCommands.insert("who");
        unsecuredCommands.insert("where");
        unsecuredCommands.insert("wts");
        unsecuredCommands.insert("sendmail");
        unsecuredCommands.insert("invite");
        unsecuredCommands.insert("leave");
        unsecuredCommands.insert("join");
        unsecuredCommands.insert("lfg");
        unsecuredCommands.insert("lfm");
        unsecuredCommands.insert("water");
        unsecuredCommands.insert("food");
        unsecuredCommands.insert("portal");
        unsecuredCommands.insert("enchant");
        unsecuredCommands.insert("lockpick");
        unsecuredCommands.insert("unlock");
        unsecuredCommands.insert("ritual");
        unsecuredCommands.insert("guild invite");
        unsecuredCommands.insert("guild leave");
    }

    for (std::set<std::string>::iterator i = unsecuredCommands.begin(); i != unsecuredCommands.end(); ++i)
    {
        if (text.find(*i) == 0)
        {
            return true;
        }
    }

    return false;
}

void PlayerbotAI::HandleCommand(uint32 type, const std::string& text, Player& fromPlayer, const uint32 lang)
{
    std::string filtered = text;

    if (!IsAllowedCommand(filtered) && !GetSecurity()->CheckLevelFor(PlayerbotSecurityLevel::PLAYERBOT_SECURITY_INVITE, type != CHAT_MSG_WHISPER, &fromPlayer))
        return;

    if (type == CHAT_MSG_ADDON)
        return;

    if (filtered.find("BOT\t") == 0) //Mangosbot has BOT prefix so we remove that.
        filtered = filtered.substr(4);
    else if (lang == LANG_ADDON) //Other addon messages should not command bots.
        return;

    if (type == CHAT_MSG_SYSTEM)
        return;

    if (filtered.find(sPlayerbotAIConfig.commandSeparator) != std::string::npos)
    {
        std::vector<std::string> commands;
        split(commands, filtered, sPlayerbotAIConfig.commandSeparator.c_str());
        for (std::vector<std::string>::iterator i = commands.begin(); i != commands.end(); ++i)
        {
            HandleCommand(type, *i, fromPlayer);
        }
        return;
    }

    if (!sPlayerbotAIConfig.commandPrefix.empty())
    {
        if (filtered.find(sPlayerbotAIConfig.commandPrefix) != 0)
            return;

        filtered = filtered.substr(sPlayerbotAIConfig.commandPrefix.size());
    }

    if (chatMap.empty())
    {
        chatMap["#w "] = CHAT_MSG_WHISPER;
        chatMap["#p "] = CHAT_MSG_PARTY;
        chatMap["#r "] = CHAT_MSG_RAID;
        chatMap["#a "] = CHAT_MSG_ADDON;
        chatMap["#g "] = CHAT_MSG_GUILD;
    }
    currentChat = std::pair<ChatMsg, time_t>(CHAT_MSG_WHISPER, 0);
    for (std::map<std::string,ChatMsg>::iterator i = chatMap.begin(); i != chatMap.end(); ++i)
    {
        if (filtered.find(i->first) == 0)
        {
            filtered = filtered.substr(3);
            currentChat = std::pair<ChatMsg, time_t>(i->second, time(0) + 3);
            break;
        }
    }

    filtered = chatFilter.Filter(trim((std::string&)filtered));
    if (filtered.empty())
        return;

    if (!sPlayerbotAIConfig.commandSeparator.empty() && filtered.find(sPlayerbotAIConfig.commandSeparator) != std::string::npos)
    {
        std::vector<std::string> commands;
        split(commands, filtered, sPlayerbotAIConfig.commandSeparator.c_str());
        for (const std::string& command : commands)
            HandleCommand(type, sPlayerbotAIConfig.commandPrefix + command, fromPlayer);
        return;
    }

    if (filtered.substr(0, 6) == "debug ")
    {
        std::string response = HandleRemoteCommand(filtered.substr(6));
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_ADDON, response.c_str(), LANG_ADDON,
                CHAT_TAG_NONE, bot->GetObjectGuid(), bot->GetName());
        sServerFacade.SendPacket(&fromPlayer, data);
        return;
    }

    if (!IsAllowedCommand(filtered) && !GetSecurity()->CheckLevelFor(PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, type != CHAT_MSG_WHISPER, &fromPlayer))
        return;

    if (type == CHAT_MSG_RAID_WARNING && filtered.find(bot->GetName()) != std::string::npos && filtered.find("award") == std::string::npos)
    {
        ChatCommandHolder cmd("warning", &fromPlayer, type);
        chatCommands.push(cmd);
        return;
    }

    if ((filtered.size() > 2 && filtered.substr(0, 2) == "d ") || (filtered.size() > 3 && filtered.substr(0, 3) == "do "))
    {
        Event event("do", "", &fromPlayer);
        std::string action = filtered.substr(filtered.find(" ") + 1);
        DoSpecificAction(action, event);
    }
    if (ChatHelper::parseValue("command", filtered).substr(0, 3) == "do ")
    {
        Event event("do", "", &fromPlayer);
        std::string action = ChatHelper::parseValue("command", filtered);
        action = action.substr(3);
        DoSpecificAction(action, event);
    }
    else if (type != CHAT_MSG_WHISPER && filtered.size() > 6 && filtered.substr(0, 6) == "queue ")
    {
        std::string remaining = filtered.substr(filtered.find(" ") + 1);
        int index = 1;
        Group* group = bot->GetGroup();
        if (group)
        {
            for (GroupReference *ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                if (ref->getSource() == master)
                    continue;

                if (ref->getSource() == bot)
                    break;

                index++;
            }
        }
        ChatCommandHolder cmd(remaining, &fromPlayer, type, time(0) + index);
        chatCommands.push(cmd);
    }
    else if (filtered == "reset")
    {
        Reset(true);
    }
    else if (filtered == "logout")
    {
        if (!(bot->IsStunnedByLogout() || bot->GetSession()->isLogingOut()))
        {
            if (type == CHAT_MSG_WHISPER)
                TellPlayer(&fromPlayer, BOT_TEXT("logout_start"));

            if (master && master->GetPlayerbotMgr())
                SetShouldLogOut(true);
        }
    }
    else if (filtered == "logout cancel")
    {
        if (bot->IsStunnedByLogout() || bot->GetSession()->isLogingOut())
        {
            if (type == CHAT_MSG_WHISPER)
                TellPlayer(&fromPlayer, BOT_TEXT("logout_cancel"));

            WorldPacket p;
            bot->GetSession()->HandleLogoutCancelOpcode(p);
            SetShouldLogOut(false);
        }
    }
    else if ((filtered.size() > 5) && (filtered.substr(0, 5) == "wait ") && (filtered.find("wait for attack") == std::string::npos))
    {
        std::string remaining = filtered.substr(filtered.find(" ") + 1);
        uint32 delay = atof(remaining.c_str()) * static_cast<uint32>(IN_MILLISECONDS);
        if (delay > 20000)
        {
            TellPlayer(&fromPlayer, "Max wait time is 20 seconds!");
            return;
        }

        IncreaseAIInternalUpdateDelay(delay);
        isWaiting = true;
        TellPlayer(&fromPlayer, "Waiting for " + remaining + " seconds!");
        return;
    }
    else
    {
        ChatCommandHolder cmd(filtered, &fromPlayer, type);
        chatCommands.push(cmd);
    }
}

void PlayerbotAI::HandleBotOutgoingPacket(const WorldPacket& packet)
{
    switch (packet.GetOpcode())
    {
    case SMSG_SPELL_FAILURE:
    case MSG_CHANNEL_UPDATE:
    case SMSG_SPELL_DELAYED:
    case SMSG_MESSAGECHAT:
    case SMSG_DUEL_WINNER:
    {
        std::lock_guard<std::mutex> guard(m_deferredOutgoingMutex);
        m_deferredOutgoingPackets.emplace_back(packet);
        return;
    }
    case SMSG_LEVELUP_INFO:
    case SMSG_LOOT_ROLL_WON:
    {
        {
            std::lock_guard<std::mutex> guard(m_deferredOutgoingMutex);
            m_deferredOutgoingPackets.emplace_back(packet);
        }
        botOutgoingPacketHandlers.AddPacket(packet);
        return;
    }
    case SMSG_EMOTE: // do not react to NPC emotes
    {
        WorldPacket p(packet);
        ObjectGuid source;
        uint32 emoteId;
        p.rpos(0);
        p >> emoteId >> source;
        if (source.IsPlayer())
            botOutgoingPacketHandlers.AddPacket(packet);

        return;
    }
    case SMSG_MOVE_KNOCK_BACK: // handle knockbacks
    {
        if (!sPlayerbotAIConfig.useKnockback || !HasPlayerNearby())
            return;

        WorldPacket p(packet);
        p.rpos(0);

        ObjectGuid guid;
        uint32 counter;
        float vcos, vsin, horizontalSpeed, verticalSpeed = 0.f;

        p >> guid.ReadAsPacked() >> counter >> vcos >> vsin >> horizontalSpeed >> verticalSpeed;
        verticalSpeed = -verticalSpeed;

        // stop casting
        InterruptSpell(false);

        // stop movement
        StopMoving();

        float timeToLand, distToLand, maxHeight;
        bool goodLanding = true;
        float angleRadian = (vsin > 0) ? acos(vcos) : -acos(vcos);
        float angle = angleRadian;
        std::vector<WorldPosition> path;
        WorldPosition dest_calculated = JumpAction::CalculateJumpParameters(WorldPosition(bot), bot, angle, verticalSpeed, horizontalSpeed, timeToLand, distToLand, maxHeight, goodLanding, path, 200.f);
        bool jumpInPlace = horizontalSpeed == 0.f;
        if (!dest_calculated)
        {
            sLog.outDetail("Knockback fail to calculate");
            return;
        }

        // set fall height for fall damage calculations
        bot->SetFallInformation(0, maxHeight);

        // fix height
        if (goodLanding)
        {
            float ox = dest_calculated.getX();
            float oy = dest_calculated.getY();
            float oz = dest_calculated.getZ();
            bot->UpdateAllowedPositionZ(ox, oy, oz);
            // set to fall after land if not at the ground
            if (fabs(oz - dest_calculated.getZ()) > 5.0f)
            {
                SetFallAfterJump();
            }
            else
            {
                dest_calculated = WorldPosition(dest_calculated.getMapId(), ox, oy, oz);
            }

        }
        else
            SetFallAfterJump();


        // add moveflags
        bot->m_movementInfo.SetMovementFlags(MOVEFLAG_JUMPING);
        bot->m_movementInfo.AddMovementFlag(MOVEFLAG_BACKWARD);

        // send ack
        WorldPacket ack(CMSG_MOVE_KNOCK_BACK_ACK);
        bot->m_movementInfo.jump.cosAngle = vcos;
        bot->m_movementInfo.jump.sinAngle = vsin;
        bot->m_movementInfo.jump.zspeed = -verticalSpeed;
        bot->m_movementInfo.jump.xyspeed = horizontalSpeed;
        ack << bot->GetObjectGuid();
        ack << uint32(0);
        ack << bot->m_movementInfo;
        bot->GetSession()->HandleMoveKnockBackAck(ack);

        // write jump time
        uint32 curTime = sWorld.GetCurrentMSTime();
        jumpTime = curTime + sWorld.GetAverageDiff() + (uint32)(timeToLand * static_cast<uint32>(IN_MILLISECONDS)) + 1000;
        SetJumpDestination(dest_calculated);

        // set highest jump point to relocate
        WorldPosition highestPoint = dest_calculated;
        for (auto& point : path)
        {
            if (point.getZ() > highestPoint.getZ())
                highestPoint = point;
        }

        if (bot->IsInWorld() && bot->GetMap() && MaNGOS::IsValidMapCoord(highestPoint.getX(), highestPoint.getY(), highestPoint.getZ()))
            bot->GetMap()->PlayerRelocation(bot, highestPoint.getX(), highestPoint.getY(), highestPoint.getZ(), bot->GetOrientation());
        else
            bot->Relocate(highestPoint.getX(), highestPoint.getY(), highestPoint.getZ());
        //bot->m_movementInfo.ChangePosition(dest_calculated.getX(), dest_calculated.getY(), dest_calculated.getZ(), bot->GetOrientation());
        sLog.outDetail("%s: KNOCKBACK x: %f, y: %f, z: %f, time: %f, dist: %f, maxHeight: %f inPlace: %u, landTime: %u", bot->GetName(), dest_calculated.getX(), dest_calculated.getY(), dest_calculated.getZ(), timeToLand, distToLand, maxHeight, jumpInPlace, jumpTime);
        return;
    }
    default:
        botOutgoingPacketHandlers.AddPacket(packet);
    }
}

void PlayerbotAI::ProcessDeferredOutgoingPacket(const WorldPacket& packet)
{
	switch (packet.GetOpcode())
	{
	case SMSG_SPELL_FAILURE:
	{
		WorldPacket p(packet);
		p.rpos(0);
		ObjectGuid casterGuid;
        p >> casterGuid.ReadAsPacked();
		if (casterGuid != bot->GetObjectGuid())
			return;

		uint32 spellId;
		p >> spellId;
		SpellInterrupted(spellId);
		return;
	}
    case MSG_CHANNEL_UPDATE:
    {
        WorldPacket p(packet);
        p.rpos(0);

        uint32 timeLeft;
        p >> timeLeft;
        // an interrupted channel only ends with MSG_CHANNEL_UPDATE 0, before its time is up
        if (!timeLeft)
            if (Spell const* channel = bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
                if (channel->GetCastedTime())
                    SpellInterrupted(channel->m_spellInfo->Id);
        return;
    }
	case SMSG_SPELL_DELAYED:
	{
		WorldPacket p(packet);
		p.rpos(0);
		ObjectGuid casterGuid;
        p >> casterGuid.ReadAsPacked();

		if (casterGuid != bot->GetObjectGuid())
			return;

		uint32 delaytime;
		p >> delaytime;
		if (delaytime <= 1000)
            IncreaseAIInternalUpdateDelay(delaytime);
		return;
	}
    case SMSG_LEVELUP_INFO:
    {
        WorldPacket p(packet);
        p.rpos(0);
        if (p.size() >= sizeof(uint32))
        {
            uint32 newLevel = 0;
            p >> newLevel;
            if (newLevel > 0 && (newLevel % 10 == 0 || newLevel == 60))
                sBotSocialMgr.RecordLevelMilestone(bot, newLevel);
        }
        return;
    }
    case SMSG_DUEL_WINNER:
    {
        WorldPacket p(packet);
        p.rpos(0);
        if (p.size() >= 3 && p.size() <= 256)
        {
            uint8 reason = 0;
            std::string winnerName, loserName;
            p >> reason >> winnerName >> loserName;
            if (winnerName == bot->GetName() && !loserName.empty())
            {
                if (Player* opp = sObjectAccessor.FindPlayerByName(loserName.c_str()))
                    sBotSocialMgr.RecordDuelResult(bot, opp, true);
            }
            else if (loserName == bot->GetName() && !winnerName.empty())
            {
                if (Player* opp = sObjectAccessor.FindPlayerByName(winnerName.c_str()))
                    sBotSocialMgr.RecordDuelResult(bot, opp, false);
            }
        }
        return;
    }
    case SMSG_LOOT_ROLL_WON:
    {
        WorldPacket p(packet);
        p.rpos(0);
        if (p.size() >= 34)
        {
            ObjectGuid lootGuid, targetGuid;
            uint32 itemSlot = 0, itemId = 0, randomSuffix = 0, randomPropertyId = 0;
            uint8 rollNumber = 0, rollType = 0;
            p >> lootGuid >> itemSlot >> itemId >> randomSuffix >> randomPropertyId >> targetGuid >> rollNumber >> rollType;
            if (targetGuid == bot->GetObjectGuid() && itemId != 0)
            {
                if (ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId))
                {
                    if (proto->Quality >= ITEM_QUALITY_RARE && proto->Name1 && proto->Name1[0])
                        sBotSocialMgr.RecordLootWin(bot, proto->Name1);
                }
            }
        }
        return;
    }
    case SMSG_MESSAGECHAT: // do not react to self or if not ready to reply
    {
        WorldPacket p(packet);
        if (!p.empty() && p.GetOpcode() == SMSG_MESSAGECHAT)
        {
            p.rpos(0);
            uint8 msgtype, chatTag;
            uint32 lang, textLen, unused;
            ObjectGuid guid1, guid2;
            std::string name, chanName, message;
            p >> msgtype >> lang;

            // filter msg type
            switch (msgtype)
            {
            case CHAT_MSG_CHANNEL:
            case CHAT_MSG_SAY:
            case CHAT_MSG_PARTY:
            case CHAT_MSG_YELL:
            case CHAT_MSG_WHISPER:
            case CHAT_MSG_GUILD:
            case CHAT_MSG_RAID:
            case CHAT_MSG_RAID_LEADER:
                break;
            case CHAT_MSG_BATTLEGROUND:
            case CHAT_MSG_BATTLEGROUND_LEADER:
            case CHAT_MSG_RAID_WARNING:
                if (!bot->InBattleGround())
                    return;
                break;
            default:
                return;
                break;
            }

            switch (msgtype)
            {
            case CHAT_MSG_SAY:
            case CHAT_MSG_PARTY:
            case CHAT_MSG_YELL:
                p >> guid1 >> guid2;
                break;
            case CHAT_MSG_CHANNEL:
                p >> chanName >> unused >> guid1;
                break;
            default:
                p >> guid1;
                break;
            }

            if (guid1.IsEmpty() || p.size() > 0x1000)
                return;

            p >> textLen >> message >> chatTag;

            if (message.empty())
                return;

            // Record every non-addon player conversation line into the shared recent-chat ring buffer
            // BEFORE reply cooldowns or AllowActivity() skips (deduped across bots inside BotSocialMgr; strictly in-memory, zero SQL).
            if (lang != LANG_ADDON && msgtype != CHAT_MSG_RAID_WARNING && guid1.IsPlayer())
            {
                std::string ringSenderName;
                if (guid1 == bot->GetObjectGuid())
                    ringSenderName = bot->GetName();
                else if (Player* senderPlr = sObjectAccessor.FindPlayer(guid1))
                    ringSenderName = senderPlr->GetName();
                else
                    ringSenderName = "Someone";
                uint32 const otherGuidForKey = (msgtype == CHAT_MSG_WHISPER || msgtype == CHAT_MSG_WHISPER_INFORM) ? guid1.GetCounter() : 0U;
                uint32 const chanKey = ai::BotSocialMgr::MakeChannelKeyForPlayer(bot, msgtype, chanName, otherGuidForKey);
                sBotSocialMgr.RecordChannelLine(chanKey, ringSenderName, message, guid1.GetCounter());
            }

            if (!AllowActivity())
                return;

            // Phase 5 Epic AV: Real-player /bg, /rw & /raid tactical keyword nudges (120s team-scoped, deduped in core)
            if (sPlayerbotAIConfig.avEpicTactics && lang != LANG_ADDON && bot->InBattleGround() &&
                (msgtype == CHAT_MSG_BATTLEGROUND || msgtype == CHAT_MSG_BATTLEGROUND_LEADER ||
                 msgtype == CHAT_MSG_RAID_WARNING || msgtype == CHAT_MSG_RAID || msgtype == CHAT_MSG_RAID_LEADER))
            {
                BattleGround* bg = bot->GetBattleGround();
                if (bg && bg->GetTypeId() == BATTLEGROUND_AV && bg->GetStatus() == STATUS_IN_PROGRESS)
                {
                    Player* sender = sObjectAccessor.FindPlayer(guid1);
                    if (sender && sender->isRealPlayer() &&
                        sender->GetTeam() == bot->GetTeam() &&
                        sender->GetBattleGround() == bg)
                    {
                        std::string lowerMsg;
                        lowerMsg.reserve(message.size());
                        for (unsigned char ch : message)
                            lowerMsg.push_back(static_cast<char>(std::tolower(ch)));

                        auto hasWord = [&lowerMsg](char const* word) -> bool
                        {
                            size_t const len = std::strlen(word);
                            size_t pos = lowerMsg.find(word);
                            while (pos != std::string::npos)
                            {
                                bool const leftOk = (pos == 0) || !std::isalnum(static_cast<unsigned char>(lowerMsg[pos - 1]));
                                bool const rightOk = (pos + len >= lowerMsg.size()) || !std::isalnum(static_cast<unsigned char>(lowerMsg[pos + len]));
                                if (leftOk && rightOk)
                                    return true;
                                pos = lowerMsg.find(word, pos + 1);
                            }
                            return false;
                        };
                        auto hasSub = [&lowerMsg](char const* sub) -> bool
                        {
                            return lowerMsg.find(sub) != std::string::npos;
                        };

                        AVTacticalNudgeType nudge = NUDGE_NONE;
                        if (hasSub("trinket") || hasSub("recall"))
                            nudge = NUDGE_TRINKET_RECALL;
                        else if (hasSub("defend") || hasSub("backcap") || hasSub("recap") || hasWord("base"))
                            nudge = NUDGE_DEFEND_BASE;
                        else if (hasSub("korrak") || hasSub("snowfall"))
                            nudge = NUDGE_SNOWFALL_KORRAK;
                        else if (hasSub("ivus") || hasSub("lokholar") || hasSub("summon") || hasSub("altar") || hasSub("ritual"))
                            nudge = NUDGE_ELEMENTAL;
                        else if (hasSub("cavalry") || hasWord("rams") || hasWord("wolves") || hasSub("riders"))
                            nudge = NUDGE_CAVALRY;
                        else if (hasWord("mines") || hasWord("mine") || hasSub("irondeep") || hasSub("coldtooth") || hasSub("supplies"))
                            nudge = NUDGE_MINES;
                        else if (hasSub("shredder") || hasSub("zinfizzlex"))
                            nudge = NUDGE_SHREDDER;
                        else if (hasWord("push") || hasSub("attack") || hasSub("galv") || hasSub("balinda") || hasSub("drek") || hasSub("vanndar"))
                            nudge = NUDGE_PUSH_OFFENSE;

                        if (nudge != NUDGE_NONE)
                        {
                            BattleGroundAV* avBg = static_cast<BattleGroundAV*>(bg);
                            avBg->SetTeamTacticalNudge(GetTeamIndexByTeamId(bot->GetTeam()), nudge, 120 * IN_MILLISECONDS, guid1);
                        }
                    }
                }
            }

            if (msgtype == CHAT_MSG_RAID_WARNING)
                return;

            bool isAiChat = sPlayerbotAIConfig.llmEnabled > 0 && (HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) || sPlayerbotAIConfig.llmEnabled == 3);

            if (m_recordIncommingMessages)
            {
                std::string recievedMessage = message;

                std::string senderName;
                if(!sObjectMgr.GetPlayerNameByGUID(guid1, senderName))
                    senderName = "unknown";

                std::string recievedChatType;

                //Add chat type prefix before recieved message. Ie. for Guilg "guild:".
                switch (msgtype)
                {
                    case CHAT_MSG_SAY:
                        recievedChatType = "says";
                        break;
                    case CHAT_MSG_YELL:
                        recievedChatType = "yells";
                        break;
                    case CHAT_MSG_PARTY:
                        recievedChatType = "party";
                        break;
                    case CHAT_MSG_GUILD:
                        recievedChatType = "guild";
                        break;
                    case CHAT_MSG_OFFICER:
                        recievedChatType = "officer";
                        break;
                    case CHAT_MSG_WHISPER:
                        //Get player name for whisper and add "<whispe:" before message.
                        recievedChatType = "whispers";
                        break;
                    case CHAT_MSG_CHANNEL: //Channel needs channel name to be added as prefix, so we add "c:" before channel name.
                        recievedChatType = chanName;
                        break;
                    default:
                        break;
                }

                recievedMessage = "[" + senderName + "] " + recievedChatType + ": " + recievedMessage;

                m_recordedMessages.push_back(recievedMessage);
            }

            if (isAiChat && (lang == LANG_ADDON || message.find("d:") == 0))
                return;

            if (guid1 != bot->GetObjectGuid()) // do not reply to self
            {
                // try to always reply to real player
                time_t lastChat = GetAiObjectContext()->GetValue<time_t>("last said", "chat")->Get();
                bool isPaused = time(0) < lastChat;
                bool shouldReply = false;
                bool isFromFreeBot = false;
                sObjectMgr.GetPlayerNameByGUID(guid1, name);
                uint32 accountId = sObjectMgr.GetPlayerAccountIdByGUID(guid1);
                isFromFreeBot = sPlayerbotAIConfig.IsInRandomAccountList(accountId);
                if (!isFromFreeBot)
                {

                    isFromFreeBot = sPlayerbotAIConfig.IsFreeAltBot(guid1);

                    if (isFromFreeBot)
                    {
                        Player* player = sObjectMgr.GetPlayer(guid1);
                        if (player && player->isRealPlayer())
                            isFromFreeBot = false;
                    }
                }

                bool isMentioned = message.find(bot->GetName()) != std::string::npos;
                

                ChatChannelSource chatChannelSource = GetChatChannelSource(bot, msgtype, chanName);
                bool const isPartyOrRaidChat = (msgtype == CHAT_MSG_PARTY || msgtype == CHAT_MSG_RAID || msgtype == CHAT_MSG_RAID_LEADER
                    );

                bool isFromBot = isFromFreeBot;
                if (!isFromBot && sPlayerbotAIConfig.llmReactiveChat && isPartyOrRaidChat)
                {
                    if (Player* senderPlr = sObjectAccessor.FindPlayer(guid1))
                    {
                        if (senderPlr->GetPlayerbotAI() && !senderPlr->GetPlayerbotAI()->IsRealPlayer())
                            isFromBot = true;
                    }
                }

                bool noDelay = isAiChat;
                uint32 customMaxDelaySec = 0;
                bool hasResponderCap = (sPlayerbotAIConfig.llmMaxChannelResponders || sPlayerbotAIConfig.llmMaxGuildResponders || sPlayerbotAIConfig.llmMaxSayResponders || sPlayerbotAIConfig.llmMaxPartyResponders || sPlayerbotAIConfig.llmMaxBotToBotResponders);
                std::string llmChanKey = chanName;
                if (msgtype == CHAT_MSG_GUILD)
                    llmChanKey = std::to_string(bot->GetGuildId());
                else if (isPartyOrRaidChat && bot->GetGroup())
                    llmChanKey = std::to_string(bot->GetGroup()->GetId());

                if (isAiChat && !isFromBot)
                {
                    if (msgtype == CHAT_MSG_CHANNEL && !chanName.empty())
                        PlayerbotLLMInterface::TouchChannelActivity(msgtype, chanName, true);
                    else if (msgtype == CHAT_MSG_GUILD && bot->GetGuildId())
                        PlayerbotLLMInterface::TouchChannelActivity(CHAT_MSG_GUILD, llmChanKey, true);
                    else if (isPartyOrRaidChat && bot->GetGroup())
                        PlayerbotLLMInterface::TouchChannelActivity(msgtype, llmChanKey, true);
                    else if (msgtype == CHAT_MSG_BATTLEGROUND || msgtype == CHAT_MSG_BATTLEGROUND_LEADER)
                        PlayerbotLLMInterface::TouchChannelActivity(CHAT_MSG_BATTLEGROUND, "", true);

                    if (!isMentioned && msgtype != CHAT_MSG_WHISPER)
                    {
                        if (isPaused && hasResponderCap && msgtype == CHAT_MSG_CHANNEL)
                            return;

                        if (hasResponderCap)
                        {
                            noDelay = false;
                            customMaxDelaySec = 3;
                        }
                    }
                }
                else if (isAiChat && isFromBot && sPlayerbotAIConfig.llmBotToBotChatChance > 0 &&
                    (sPlayerbotAIConfig.llmMaxBotToBotResponders > 0 || (sPlayerbotAIConfig.llmReactiveChat && isPartyOrRaidChat && sPlayerbotAIConfig.llmMaxPartyResponders > 0)))
                {
                    bool const allowHumanGroupPartyBanter = sPlayerbotAIConfig.llmReactiveChat && isPartyOrRaidChat &&
                        bot->GetGroup() && bot->GetGroup()->IsMember(guid1) && GroupHasOnlineRealPlayer(bot->GetGroup());

                    if (isPaused || bot->InBattleGround() || (HasRealPlayerMaster() && !allowHumanGroupPartyBanter) || lang == LANG_ADDON)
                        return;

                    if (chatChannelSource == ChatChannelSource::SRC_UNDEFINED
                        || sPlayerbotAIConfig.llmBlockedReplyChannels.find(chatChannelSource) != sPlayerbotAIConfig.llmBlockedReplyChannels.end())
                        return;

                    if (boost::algorithm::istarts_with(message, "LFG") || boost::algorithm::istarts_with(message, "LFM")
                        || boost::algorithm::istarts_with(message, "WTB")
                        || boost::algorithm::istarts_with(message, sPlayerbotAIConfig.toxicLinksPrefix)
                        || GetChatHelper()->ExtractAllItemIds(message).count(19019))
                        return;

                    if (msgtype == CHAT_MSG_CHANNEL)
                    {
                        if (chanName.empty() || !ChannelHasRealPlayer(chanName))
                            return;
                    }
                    else if (msgtype == CHAT_MSG_GUILD)
                    {
                        if (!GuildHasOnlineRealPlayer(bot->GetGuildId()))
                            return;
                    }
                    else if (isPartyOrRaidChat)
                    {
                        if (!sPlayerbotAIConfig.llmReactiveChat || !bot->GetGroup() || !GroupHasOnlineRealPlayer(bot->GetGroup()))
                            return;
                    }
                    else if (!HasPlayerNearby())
                    {
                        return;
                    }

                    if (!PlayerbotLLMInterface::CanBotJoinOrStartReplyWave(msgtype, llmChanKey, guid1.GetCounter(), message, sPlayerbotAIConfig.llmBotToBotCooldownSec))
                        return;

                    noDelay = false;
                    customMaxDelaySec = 3;
                }
                else
                {
                    // random bot speaks, chat CD
                    if ((isFromBot || isAiChat) && isPaused)
                        return;

                    // BG: react only if mentioned or if not channel and real player spoke
                    if (bot->InBattleGround() && !(isMentioned || (msgtype != CHAT_MSG_CHANNEL && !isFromBot)))
                        return;

                    if (HasRealPlayerMaster() && guid1 != GetMaster()->GetObjectGuid())
                    {
                        bool const allowReactivePartyBanter = sPlayerbotAIConfig.llmReactiveChat && isAiChat && isPartyOrRaidChat &&
                            bot->GetGroup() && bot->GetGroup()->IsMember(guid1);
                        if (!allowReactivePartyBanter)
                            return;
                    }

                    if (lang == LANG_ADDON)
                        return;

                    if (boost::algorithm::istarts_with(message, sPlayerbotAIConfig.toxicLinksPrefix)
                        && (GetChatHelper()->ExtractAllItemIds(message).size() > 0 || GetChatHelper()->ExtractAllQuestIds(message).size() > 0)
                        && sPlayerbotAIConfig.toxicLinksRepliesChance)
                    {
                        if (urand(0, 50) > 0 || urand(1, 100) > sPlayerbotAIConfig.toxicLinksRepliesChance)
                        {
                            return;
                        }
                    }
                    else if ((GetChatHelper()->ExtractAllItemIds(message).count(19019) && sPlayerbotAIConfig.thunderfuryRepliesChance))
                    {
                        if (urand(0, 60) > 0 || urand(1, 100) > sPlayerbotAIConfig.thunderfuryRepliesChance)
                        {
                            return;
                        }
                    }
                    else
                    {
                        if (isFromFreeBot && urand(0, 20))
                            return;

                        if (msgtype == CHAT_MSG_GUILD && (!sPlayerbotAIConfig.guildRepliesRate || urand(1, 100) >= sPlayerbotAIConfig.guildRepliesRate))
                            return;

                        if (!isFromFreeBot)
                        {
                            if (!isMentioned && urand(0, 4))
                                return;
                        }
                        else
                        {
                            if (urand(0, 20 + 10 * isMentioned))
                                return;
                        }
                    }

                    if (isAiChat && sPlayerbotAIConfig.llmMaxBotToBotResponders)
                    {
                        noDelay = false;
                        customMaxDelaySec = 2;
                    }
                }

                QueueChatResponse(msgtype, guid1, ObjectGuid(), message, chanName, name, noDelay, customMaxDelaySec);
                if (!isAiChat || !hasResponderCap)
                    GetAiObjectContext()->GetValue<time_t>("last said", "chat")->Set(time(0) + urand(5, 25));

                return;
            }

            if (isAiChat)
            {
                ChatChannelSource chatChannelSource = bot->GetPlayerbotAI()->GetChatChannelSource(bot, msgtype, chanName);

                std::string llmChannel;

                if (!sPlayerbotAIConfig.llmGlobalContext)
                    llmChannel = ((chatChannelSource == ChatChannelSource::SRC_WHISPER) ? name : std::to_string(chatChannelSource));

                AiObjectContext* context = aiObjectContext;
                std::string llmContext = AI_VALUE(std::string, "manual string::llmcontext" + llmChannel);
                llmContext = llmContext + " " + bot->GetName() + ":" + message;
                PlayerbotLLMInterface::LimitContext(llmContext, llmContext.size());
                SET_AI_VALUE(std::string, "manual string::llmcontext" + llmChannel, llmContext);
            }
        }

        return;
    }
    default:
        break;
	}
}

void PlayerbotAI::SpellInterrupted(uint32 spellid)
{
    if (m_cachedSquad && bot)
        m_cachedSquad->ClearIncomingHealFrom(bot->GetObjectGuid());

    LastSpellCast& lastSpell = aiObjectContext->GetValue<LastSpellCast&>("last spell cast")->Get();
    if (!spellid || lastSpell.id != spellid)
        return;

    time_t now = time(0);
    if (now < lastSpell.time)
        return;

    uint32 castTimeSpent = uint32(1000 * (now - lastSpell.time));
    uint32 globalCooldown = CalculateGlobalCooldown(lastSpell.id);
    if (castTimeSpent < globalCooldown)
        SetAIInternalUpdateDelay(globalCooldown - castTimeSpent);
    else
        SetAIInternalUpdateDelay(sPlayerbotAIConfig.reactDelay);

    lastSpell.id = 0;
}

int32 PlayerbotAI::CalculateGlobalCooldown(uint32 spellid)
{
    if (!spellid)
        return 0;

    int32 globalCooldown = 0;
    SpellEntry const* spellEntry = sSpellTemplate.LookupEntry<SpellEntry>(spellid);
    if (spellEntry)
    {
        globalCooldown = spellEntry->StartRecoveryTime;
    }

    return globalCooldown;
}

void PlayerbotAI::HandleMasterIncomingPacket(const WorldPacket& packet)
{
    EnsureMasterPacketHandlersInitialized();
    masterIncomingPacketHandlers.AddPacket(packet);
}

void PlayerbotAI::HandleMasterOutgoingPacket(const WorldPacket& packet)
{
    EnsureMasterPacketHandlersInitialized();
    masterOutgoingPacketHandlers.AddPacket(packet);
}

void PlayerbotAI::ChangeEngine(BotState type)
{
    Engine* engine = engines[(uint8)type];

    if (currentEngine != engine)
    {
        if (sPlayerbotAIConfig.hasLog("bot_states.csv"))
        {
            Engine* previous = currentEngine;

            std::ostringstream out;
            out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
            out << bot->GetName() << ",";
            out << (previous == engines[(uint8)BotState::BOT_STATE_COMBAT] ? "combat" :
                    previous == engines[(uint8)BotState::BOT_STATE_NON_COMBAT] ? "non-combat" :
                    previous == engines[(uint8)BotState::BOT_STATE_DEAD] ? "dead" :
                    previous == engines[(uint8)BotState::BOT_STATE_REACTION] ? "reaction" : "none")
                << ",";
            switch (type)
            {
            case BotState::BOT_STATE_COMBAT: out << "combat"; break;
            case BotState::BOT_STATE_NON_COMBAT: out << "non-combat"; break;
            case BotState::BOT_STATE_DEAD: out << "dead"; break;
            case BotState::BOT_STATE_REACTION: out << "reaction"; break;
            default: out << "?"; break;
            }
            out << ",";
            out << (bot->IsInCombat() ? "combat" : "safe") << ",";
            out << (!sServerFacade.IsAlive(bot) ? (bot->GetCorpse() ? "ghost" : "dead") : "alive") << ",";
            ObjectGuid target = aiObjectContext->GetValue<ObjectGuid>("current target")->Get();
            if (Unit* t = GetUnit(target))
                out << t->GetName();
            out << ",";
            WorldPosition(bot).printWKT(out);
            out << sPlayerbotAIConfig.LocationColumns(bot);

            sPlayerbotAIConfig.logRaw("bot_states.csv", out.str());
        }

        currentEngine = engine;
        currentState = type;
        InterruptSpell();
        currentEngine->ClearQueue();

        switch (type)
        {
        case BotState::BOT_STATE_COMBAT:
            sLog.outDebug( "=== %s COMBAT ===", bot->GetName());
            break;
        case BotState::BOT_STATE_NON_COMBAT:
            sLog.outDebug( "=== %s NON-COMBAT ===", bot->GetName());
            break;
        case BotState::BOT_STATE_DEAD:
            sLog.outDebug( "=== %s DEAD ===", bot->GetName());
            break;
        case BotState::BOT_STATE_REACTION:
            sLog.outDebug("=== %s REACTION ===", bot->GetName());
            break;
        default: break;
        }
    }
}


void PlayerbotAI::DoNextAction(bool min)
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || (GetMaster() && GetMaster()->IsBeingTeleported()))
    {
        SetAIInternalUpdateDelay(sPlayerbotAIConfig.globalCoolDown);
        return;
    }

    // if in combat but stuck with old data - clear targets
    if (currentEngine == engines[(uint8)BotState::BOT_STATE_NON_COMBAT] && sServerFacade.IsInCombat(bot))
    {
        if (aiObjectContext->GetValue<ObjectGuid>("current target")->Get() != NULL ||
            aiObjectContext->GetValue<ObjectGuid>("attack target")->Get() != ObjectGuid() ||
            aiObjectContext->GetValue<ObjectGuid>("dps target")->Get() != NULL)
        {
            Reset();
        }
    }

    // left combat after a Reset() kept the combat start time - clear it so the next fight starts fresh
    if (currentEngine == engines[(uint8)BotState::BOT_STATE_NON_COMBAT] && !sServerFacade.IsInCombat(bot) && aiObjectContext->GetValue<time_t>("combat start time")->Get())
    {
        aiObjectContext->GetValue<time_t>("combat start time")->Set(0);
    }

    bool minimal = !AllowActivity();

    currentEngine->DoNextAction(NULL, 0, (minimal || min), bot->IsTaxiFlying());

    RunPostDoNextActionCleanup(minimal);
}

void PlayerbotAI::RunPostDoNextActionCleanup(bool minimal)
{
    if (!bot->IsInWorld()) //Teleport out of bg
        return;

    if (minimal)
    {
        if (!MovementAction::MinimalMove(this) && !bot->isAFK() && !bot->InBattleGround() && !HasRealPlayerMaster())
            bot->ToggleAFK();

        SetAIInternalUpdateDelay(sPlayerbotAIConfig.passiveDelay);
        return;
    }
    else if (bot->isAFK())
        bot->ToggleAFK();


    Group *group = bot->GetGroup();

    if (tickResetStrategiesPending && time(NULL) - lastTickResetStrategies >= 2)
    {
        lastTickResetStrategies = time(NULL);
        tickResetStrategiesPending = false;
        ResetStrategies();
    }

    bool const inBattleGroup = bot->InBattleGround() || (group && group->IsBattleGroup());

    //Remove bot masters not in our group (and never follow a bot master inside a Battleground / BattleGroup).
    if (master && master != bot && !HasActivePlayerMaster() &&
        (!group || group->GetLeaderGuid() != master->GetObjectGuid() || (sPlayerbotAIConfig.pvpTacticsOverhaul && inBattleGroup)))
    {
        master = IsRealPlayer() ? bot : nullptr;
        SetMaster(master);
        if (time(NULL) - lastTickResetStrategies >= 2)
        {
            lastTickResetStrategies = time(NULL);
            ResetStrategies();
        }
        else
            tickResetStrategiesPending = true;
    }

    // test BG master set
    if ((!master || !HasActivePlayerMaster()) && group && !IsRealPlayer() &&
        !(sPlayerbotAIConfig.pvpTacticsOverhaul && inBattleGroup))
    {
        //Ideally we want to have the leader as master.
        Player* newMaster = GetGroupMaster();
        Player* playerMaster = nullptr;

        //Are there any non-bot players in the group?
        if (!newMaster || newMaster->GetPlayerbotAI())
            for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
            {
                Player* member = gref->getSource();

                if (!member)
                    continue;

                if (member == bot)
                    continue;

                if (member == newMaster)
                    continue;

                if (!member->IsInWorld())
                    continue;

                if (!member->IsInGroup(bot, true))
                    continue;

                //Do not make bots your master if they are nog group leader.
                if (member->GetPlayerbotAI() && !bot->InBattleGround())
                    continue;

                if (bot->InBattleGround())
                    continue;

                // same BG
                if (bot->InBattleGround() && bot->GetBattleGround()->GetTypeId() == BATTLEGROUND_AV && !member->GetPlayerbotAI() && member->InBattleGround() && bot->GetMapId() == member->GetMapId())
                {
                    // TODO disable move to objective if have master in bg
                    continue;

                    if (!group->SameSubGroup(bot, member))
                        continue;

                    if (member->GetLevel() < bot->GetLevel())
                        continue;

                    // follow real player only if he has more honor/arena points
                    bool isArena = false;
                    if (isArena)
                    {
                        if (group->IsLeader(member->GetObjectGuid()))
                        {
                            playerMaster = member;
                            break;
                        }
                        else
                            continue;
                    }
                    else
                    {
                        if (bot->GetHonorRankInfo().rank >= member->GetHonorRankInfo().rank)
                            continue;
                    }

                    playerMaster = member;
                    continue;
                }

                newMaster = member;
                break;
            }

        if (!newMaster && playerMaster)
        {
            newMaster = playerMaster;
        }

        if (newMaster && (!master || master != newMaster) && bot != newMaster)
        {
            master = newMaster;
            SetMaster(newMaster);
            if (time(NULL) - lastTickResetStrategies >= 2)
            {
                lastTickResetStrategies = time(NULL);
                ResetStrategies();
            }
            else
                tickResetStrategiesPending = true;

            if (sRandomPlayerbotMgr.IsFreeBot(bot))
            {
                std::string defaultMovementStrategy = GetDefaultMovementStrategy();
                ChangeStrategy("+" + defaultMovementStrategy, BotState::BOT_STATE_NON_COMBAT);
            }

            if (GetMaster() == GetGroupMaster())
            {
                TellPlayer(master, BOT_TEXT("hello_follow"));
            }
            else
            {
                TellPlayer(master, BOT_TEXT("hello"));
            }
        }
    }

    // fix bots in BG not having proper strategies
    bool const needsBgReset = bot->InBattleGround() &&
        (!HasStrategy("battleground", BotState::BOT_STATE_NON_COMBAT) ||
         (sPlayerbotAIConfig.pvpTacticsOverhaul && !HasActivePlayerMaster() &&
          (HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) || HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT))));
    if (needsBgReset && time(NULL) - lastTickResetStrategies >= 2)
    {
        lastTickResetStrategies = time(NULL);
        ResetStrategies();
    }

    if (master && master->IsInWorld())
	{
		if (master->m_movementInfo.HasMovementFlag(MOVEFLAG_WALK_MODE) && sServerFacade.GetDistance2d(bot, master) < 20.0f) bot->m_movementInfo.AddMovementFlag(MOVEFLAG_WALK_MODE);
		else bot->m_movementInfo.RemoveMovementFlag(MOVEFLAG_WALK_MODE);

        if (master->IsSitState() && aiInternalUpdateDelay < 1000)
        {
            if (!sServerFacade.isMoving(bot) && sServerFacade.GetDistance2d(bot, master) < 10.0f)
                bot->SetStandState(UNIT_STAND_STATE_SIT);
        }
        else if (aiInternalUpdateDelay < 1000)
            bot->SetStandState(UNIT_STAND_STATE_STAND);

        if (!group && sRandomPlayerbotMgr.IsFreeBot(bot) && !IsRealPlayer())
        {
            bot->GetPlayerbotAI()->SetMaster(nullptr);
        }
	}
	else if (bot->m_movementInfo.HasMovementFlag(MOVEFLAG_WALK_MODE)) bot->m_movementInfo.RemoveMovementFlag(MOVEFLAG_WALK_MODE);
    else if ((aiInternalUpdateDelay < 1000) && bot->IsSitState()) bot->SetStandState(UNIT_STAND_STATE_STAND);


    if (bot->IsTaxiFlying())
    {
        return;
    }
}

void PlayerbotAI::ReInitCurrentEngine()
{
    InterruptSpell();
    currentEngine->Init();
}

void PlayerbotAI::RefreshDebugActionLogging()
{
    bool enabled = false;
    for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; ++i)
    {
        if (engines[i] && engines[i]->HasDebugActionLogStrategy())
        {
            enabled = true;
            break;
        }
    }
    m_debugActionLogging = enabled;
}

void PlayerbotAI::ChangeStrategy(const std::string& names, BotState type)
{
    if(type == BotState::BOT_STATE_ALL)
    {
        for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; i++)
        {
            Engine* engine = engines[i];
            if (engine)
            {
                engine->ChangeStrategy(names);
            }
        }
    }
    else
    {
        Engine* engine = engines[(uint8)type];
        if (engine)
        {
            engine->ChangeStrategy(names);
        }
    }
}

void PlayerbotAI::SaveCombatOrders(bool preserveExisting)
{
    if (preserveExisting && hasSavedCombatOrders)
        return;

    savedCombatOrders.clear();
    const std::vector<std::string> orderStrategies = { "tank", "heal", "dps assist", "offheal", "passive" };
    for (const std::string& strategy : orderStrategies)
    {
        if (HasStrategy(strategy, BotState::BOT_STATE_COMBAT))
            savedCombatOrders.push_back(strategy);
    }
    savedCombatOrderDelay = aiObjectContext->GetValue<uint8>("wait for attack time")->Get();
    savedCombatOrderTarget = aiObjectContext->GetValue<std::string>("combat order target")->Get();
    const std::string resistOrder = aiObjectContext->GetValue<std::string>("resist order")->Get();
    savedResistOrder = resistOrder.substr(0, resistOrder.find(':'));
    hasSavedCombatOrders = true;
}

bool PlayerbotAI::RestoreCombatOrders()
{
    if (!hasSavedCombatOrders)
        return false;

    ChangeStrategy("-tank,-heal,-dps assist,-offheal,-passive", BotState::BOT_STATE_COMBAT);
    for (const std::string& strategy : savedCombatOrders)
        ChangeStrategy("+" + strategy, BotState::BOT_STATE_COMBAT);
    aiObjectContext->GetValue<uint8>("wait for attack time")->Set(savedCombatOrderDelay);
    aiObjectContext->GetValue<std::string>("combat order target")->Set(savedCombatOrderTarget);
    hasSavedCombatOrders = false;

    const std::string resistOrder = aiObjectContext->GetValue<std::string>("resist order")->Get();
    if (resistOrder.substr(0, resistOrder.find(':')) != savedResistOrder)
        DoSpecificAction("resist", Event("co restore", savedResistOrder.empty() ? "none" : savedResistOrder, GetMaster()), true);

    return true;
}

void PlayerbotAI::PrintStrategies(Player* requester, BotState type)
{
    if (type == BotState::BOT_STATE_ALL)
    {
        for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; i++)
        {
            Engine* engine = engines[i];
            if (engine)
            {
                engine->PrintStrategies(requester, BotStateToString(BotState(i)));
            }
        }
    }
    else
    {
        Engine* engine = engines[(uint8)type];
        if (engine)
        {
            engine->PrintStrategies(requester, BotStateToString(type));
        }
    }
}

void PlayerbotAI::ClearStrategies(BotState type)
{
    if (type == BotState::BOT_STATE_ALL)
    {
        for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; i++)
        {
            Engine* engine = engines[i];
            if (engine)
            {
                engine->removeAllStrategies();
            }
        }
    }
    else
    {
        Engine* engine = engines[(uint8)type];
        if (engine)
        {
            engine->removeAllStrategies();
        }
    }
}

std::list<std::string_view> PlayerbotAI::GetStrategies(BotState type)
{
    // Can't get all strategies for all engines
    if (type != BotState::BOT_STATE_ALL)
    {
        Engine* engine = engines[(uint8)type];
        if (engine)
        {
            return engine->GetStrategies();
        }
    }

    return std::list<std::string_view>();
}

bool PlayerbotAI::CanDoSpecificAction(const std::string& name, bool isUseful, bool isPossible)
{
    for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; i++)
    {
        Engine* engine = engines[i];
        if(engine)
        {
            if(engine->CanExecuteAction(name, isUseful, isPossible))
            {
                return true;
            }
        }
    }

    return false;
}

bool PlayerbotAI::DoSpecificAction(const std::string& name, Event event, bool silent)
{
    Player* requester = event.getOwner();
    for (uint8 i = 0 ; i < (uint8)BotState::BOT_STATE_ALL; i++)
    {
        Engine* engine = engines[i];
        if(engine)
        {
            ActionResult res = engine->ExecuteAction(name, event);
            switch (res)
            {
                case ACTION_RESULT_OK:
                {
                    if (!silent)
                    {
                        PlaySound(TEXTEMOTE_NOD);
                    }

                    return true;
                }

                case ACTION_RESULT_IMPOSSIBLE:
                {
                    if (!silent)
                    {
                        std::ostringstream out;
                        out << name << ": impossible";
                        TellError(requester, out.str());
                        PlaySound(TEXTEMOTE_NO);
                    }

                    return false;
                }

                case ACTION_RESULT_USELESS:
                {
                    if (!silent)
                    {
                        std::ostringstream out;
                        out << name << ": useless";
                        TellError(requester, out.str());
                        PlaySound(TEXTEMOTE_NO);
                    }

                    return false;
                }

                case ACTION_RESULT_FAILED:
                {
                    if (!silent)
                    {
                        std::ostringstream out;
                        out << name << ": failed";
                        TellError(requester, out.str());
                    }

                    return false;
                }

                default:
                {
                    if (!silent)
                    {
                        std::ostringstream out;
                        out << name << ": unknown action";
                        TellError(requester, out.str());
                    }

                    return false;
                }
            }
        }
        else
        {
            if (!silent)
            {
                std::ostringstream out;
                out << name << ": engine not ready";
                TellError(requester, out.str());
            }
        }
    }

    return false;
}

bool PlayerbotAI::PlaySound(uint32 emote)
{
    if (EmotesTextSoundEntry const* soundEntry = FindTextSoundEmoteFor(emote, bot->getRace(), bot->getGender()))
    {
        bot->PlayDistanceSound(soundEntry->SoundId);
        return true;
    }

    return false;
}

bool PlayerbotAI::PlayEmote(uint32 emote)
{
    WorldPacket data(SMSG_TEXT_EMOTE);
    data << (TextEmotes)emote;
    data << urand(0, EmoteAction::GetNumberOfEmoteVariants((TextEmotes)emote, bot->getRace(), bot->getGender()) - 1);
    data << ((master && (sServerFacade.GetDistance2d(bot, master) < 30.0f) && urand(0, 1)) ? master->GetObjectGuid() : (bot->GetSelectionGuid() && urand(0, 1)) ? bot->GetSelectionGuid() : ObjectGuid());
    bot->GetSession()->HandleTextEmoteOpcode(data);

    return false;
}

bool PlayerbotAI::ContainsStrategy(StrategyType type)
{
    for (uint8 i = 0 ; i < (uint8)BotState::BOT_STATE_ALL; i++)
    {
        if(engines[i])
        {
            if (engines[i]->ContainsStrategy(type))
            {
                return true;
            }
        }
    }

    return false;
}

bool PlayerbotAI::HasStrategy(const std::string& name, BotState type)
{
    // Can't check the strategy for all engines at once
    if(type != BotState::BOT_STATE_ALL)
    {
        const uint8 typeIndex = (uint8)type;
        if (engines[typeIndex])
        {
            return engines[typeIndex]->HasStrategy(name);
        }
    }

    return false;
}

void PlayerbotAI::ResetStrategies(bool autoLoad)
{
#ifdef GenerateBotTests
    std::map<uint8, std::vector<std::string>> testStrategies;
    for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; i++)
    {
        for (std::string_view strat : engines[i]->GetStrategies())
        {
            if (strat.rfind("test::", 0) == 0)
                testStrategies[i].push_back(std::string(strat));
        }
    }
#endif

    for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; i++)
    {
        engines[i]->initMode = true;
        engines[i]->removeAllStrategies();
    }

    AiFactory::AddDefaultCombatStrategies(bot, this, engines[(uint8)BotState::BOT_STATE_COMBAT]);
    AiFactory::AddDefaultNonCombatStrategies(bot, this, engines[(uint8)BotState::BOT_STATE_NON_COMBAT]);
    AiFactory::AddDefaultDeadStrategies(bot, this, engines[(uint8)BotState::BOT_STATE_DEAD]);
    AiFactory::AddDefaultReactionStrategies(bot, this, reactionEngine);

    StanceValue* stanceValue = (StanceValue*)aiObjectContext->GetValue<Stance*>("stance");

    if (stanceValue)
    {
        if (IsTank(bot))
            stanceValue->Load("turnback");
        else if (!IsRanged(bot))
            stanceValue->Load("behind");
        else
            stanceValue->Load("near");
    }

    if (autoLoad && (HasRealPlayerMaster() || !sRandomPlayerbotMgr.IsRandomBot(bot)) && !(sPlayerbotAIConfig.pvpTacticsOverhaul && bot->InBattleGround()))
        sPlayerbotDbStore.Load(this);

#ifdef GenerateBotTests
    for (auto& [state, strats] : testStrategies)
    {
        for (const auto& strat : strats)
            engines[state]->addStrategy(strat);
    }
#endif

    for (uint8 i = 0; i < (uint8)BotState::BOT_STATE_ALL; i++)
    {
        engines[i]->initMode = false;
        engines[i]->Init();
    }
}

bool PlayerbotAI::IsRanged(Player* player, bool inGroup)
{
    PlayerbotAI* botAi = player->GetPlayerbotAI();
    if (botAi)
    {
        bool isRanged = botAi->ContainsStrategy(STRATEGY_TYPE_RANGED);
        if (inGroup || isRanged)
            return isRanged;
    }

    switch (player->getClass())
    {
    case CLASS_PALADIN:
    case CLASS_WARRIOR:
    case CLASS_ROGUE:
        return false;
    case CLASS_DRUID:
        return !HasAnyAuraOf(player, "cat form", "bear form", "dire bear form", NULL);
    }
    return true;
}

bool PlayerbotAI::IsMelee(Player* player, bool inGroup)
{
    return !IsRanged(player, inGroup);
}

bool PlayerbotAI::IsTank(Player* player, bool inGroup)
{
    PlayerbotAI* botAi = player->GetPlayerbotAI();
    if (botAi)
    {
        bool isTank = botAi->ContainsStrategy(STRATEGY_TYPE_TANK);
        if (inGroup || isTank)
            return isTank;
    }

    BotRoles botRoles = AiFactory::GetPlayerRoles(player);

    return (botRoles & BOT_ROLE_TANK) != 0;
}

bool PlayerbotAI::IsHeal(Player* player, bool inGroup)
{
    PlayerbotAI* botAi = player->GetPlayerbotAI();
    if (botAi)
    {
        bool isHeal = botAi->ContainsStrategy(STRATEGY_TYPE_HEAL);
        if (inGroup || isHeal)
            return isHeal;
    }

    BotRoles botRoles = AiFactory::GetPlayerRoles(player);

    return (botRoles & BOT_ROLE_HEALER) != 0;
}

namespace MaNGOS
{

    class UnitByGuidInRangeCheck
    {
    public:
        UnitByGuidInRangeCheck(WorldObject const* obj, ObjectGuid guid, float range) : i_obj(obj), i_range(range), i_guid(guid) {}
        WorldObject const& GetFocusObject() const { return *i_obj; }
        bool operator()(Unit* u)
        {
            return u->GetObjectGuid() == i_guid && i_obj->IsWithinDistInMap(u, i_range);
        }
    private:
        WorldObject const* i_obj;
        float i_range;
        ObjectGuid i_guid;
    };

    class GameObjectByGuidInRangeCheck
    {
    public:
        GameObjectByGuidInRangeCheck(WorldObject const* obj, ObjectGuid guid, float range) : i_obj(obj), i_range(range), i_guid(guid) {}
        WorldObject const& GetFocusObject() const { return *i_obj; }
        bool operator()(GameObject* u)
        {
            if (u && i_obj->IsWithinDistInMap(u, i_range) && sServerFacade.isSpawned(u) && u->GetGOInfo() && u->GetObjectGuid() == i_guid)
                return true;

            return false;
        }
    private:
        WorldObject const* i_obj;
        float i_range;
        ObjectGuid i_guid;
    };

};


Unit* PlayerbotAI::GetUnit(ObjectGuid guid)
{
    if (!guid)
        return NULL;

    Map* map = bot->GetMap();
    if (!map)
        return NULL;

    return sObjectAccessor.GetUnit(*bot, guid);
}

Unit* PlayerbotAI::GetUnit(CreatureDataPair const* creatureDataPair)
{
    if (!creatureDataPair)
        return NULL;

    ObjectGuid guid(HIGHGUID_UNIT, creatureDataPair->second.id, creatureDataPair->first);

    if (!guid)
        return NULL;

    if (ai::IsInParallelBotSense())
    {
        PlayerbotAI const* ownerAi = static_cast<PlayerbotAI const*>(ai::g_parallelSenseOwner);
        Player* ownerBot = ownerAi ? const_cast<PlayerbotAI*>(ownerAi)->GetBot() : nullptr;
        if (!ownerBot || ownerBot->GetMapId() != creatureDataPair->second.mapid)
            return nullptr;
    }

    Map* map = sMapMgr.FindMap(creatureDataPair->second.mapid);

    if (!map)
        return NULL;

    return map->GetUnit(guid);
}


Creature* PlayerbotAI::GetCreature(ObjectGuid guid) const
{
    if (!guid)
        return NULL;

    Map* map = bot->GetMap();
    if (!map)
        return NULL;

    return map->GetCreature(guid);
}

Creature* PlayerbotAI::GetAnyTypeCreature(ObjectGuid guid) const
{
    if (!guid)
        return NULL;

    Map* map = bot->GetMap();
    if (!map)
        return NULL;

    return map->GetAnyTypeCreature(guid);
}

GameObject* PlayerbotAI::GetGameObject(ObjectGuid guid)
{
    if (!guid)
        return NULL;

    Map* map = bot->GetMap();
    if (!map)
        return NULL;

    return map->GetGameObject(guid);
}

GameObject* PlayerbotAI::GetGameObject(GameObjectDataPair const* gameObjectDataPair)
{
    if (!gameObjectDataPair)
        return NULL;

    ObjectGuid guid(HIGHGUID_GAMEOBJECT, gameObjectDataPair->second.id, gameObjectDataPair->first);

    if (!guid)
        return NULL;

    if (ai::IsInParallelBotSense())
    {
        PlayerbotAI const* ownerAi = static_cast<PlayerbotAI const*>(ai::g_parallelSenseOwner);
        Player* ownerBot = ownerAi ? const_cast<PlayerbotAI*>(ownerAi)->GetBot() : nullptr;
        if (!ownerBot || ownerBot->GetMapId() != gameObjectDataPair->second.mapid)
            return nullptr;
    }

    Map* map = sMapMgr.FindMap(gameObjectDataPair->second.mapid);

    if (!map)
        return NULL;

    return map->GetGameObject(guid);
}

WorldObject* PlayerbotAI::GetWorldObject(ObjectGuid guid)
{
    if (!guid)
        return NULL;

    Map* map = bot->GetMap();
    if (!map)
        return NULL;

    return map->GetWorldObject(guid);
}

std::vector<Player*> PlayerbotAI::GetPlayersInGroup()
{
    std::vector<Player*> members;

    Group* group = bot->GetGroup();

    if (!group)
        return members;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* member = ref->getSource();

        if (member->GetPlayerbotAI() && !member->GetPlayerbotAI()->IsRealPlayer())
            continue;

        members.push_back(ref->getSource());
    }

    return members;
}

void PlayerbotAI::DropQuest(uint32 questIdToDrop)
{
    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
            continue;

        QuestStatus status = bot->GetQuestStatus(questId);
        if (questId == questIdToDrop)
        {
            bot->SetQuestSlot(slot, 0);

            //We ignore unequippable quest items in this case, its' still be equipped
            bot->TakeQuestSourceItem(questId, false);

            bot->SetQuestStatus(questId, QUEST_STATUS_NONE);
            bot->getQuestStatusMap()[questId].m_rewarded = false;

            //TODO should probably also remove quest items?

            return;
        }
    }
}

std::vector<const Quest*> PlayerbotAI::GetAllCurrentQuests()
{
    std::vector<const Quest*> result;

    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
        {
            continue;
        }

        result.push_back(sObjectMgr.GetQuestTemplate(questId));
    }

    return result;
}

std::vector<const Quest*> PlayerbotAI::GetCurrentIncompleteQuests()
{
    std::vector<const Quest*> result;

    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
        {
            continue;
        }

        QuestStatus status = bot->GetQuestStatus(questId);
        if (status == QUEST_STATUS_INCOMPLETE || status == QUEST_STATUS_NONE)
        {
            result.push_back(sObjectMgr.GetQuestTemplate(questId));
        }
    }

    return result;
}

std::set<uint32> PlayerbotAI::GetAllCurrentQuestIds()
{
    std::set<uint32> result;

    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
        {
            continue;
        }

        result.insert(questId);
    }

    return result;
}

std::set<uint32> PlayerbotAI::GetCurrentIncompleteQuestIds()
{
    std::set<uint32> result;

    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
        {
            continue;
        }

        QuestStatus status = bot->GetQuestStatus(questId);
        if (status == QUEST_STATUS_INCOMPLETE || status == QUEST_STATUS_NONE)
        {
            result.insert(questId);
        }
    }

    return result;
}

const Quest* PlayerbotAI::GetCurrentIncompleteQuestWithId(uint32 pQuestId)
{
    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
            continue;

        QuestStatus status = bot->GetQuestStatus(questId);
        if (pQuestId == questId && status == QUEST_STATUS_INCOMPLETE || status == QUEST_STATUS_NONE)
            return sObjectMgr.GetQuestTemplate(questId);
    }

    return nullptr;
}

bool PlayerbotAI::HasCurrentIncompleteQuestWithId(uint32 pQuestId)
{
    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
            continue;

        QuestStatus status = bot->GetQuestStatus(questId);
        if (pQuestId == questId && status == QUEST_STATUS_INCOMPLETE || status == QUEST_STATUS_NONE)
            return true;
    }

    return false;
}

/*
* @return vector of pair<quest, count>
*/
std::vector<std::pair<const Quest*, uint32>> PlayerbotAI::GetCurrentQuestsRequiringItemId(uint32 itemId)
{
    std::vector<std::pair<const Quest*, uint32>> result;

    if (!itemId)
    {
        return result;
    }

    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE; ++slot)
    {
        uint32 questId = bot->GetQuestSlotQuestId(slot);
        if (!questId)
            continue;

        QuestStatus status = bot->GetQuestStatus(questId);
        const Quest* quest = sObjectMgr.GetQuestTemplate(questId);
        if (!quest)
            continue;

        for (uint8 i = 0; i < std::size(quest->ReqItemId); ++i)
        {
            if (quest->ReqItemId[i] == itemId)
            {
                result.push_back(std::pair(quest, quest->ReqItemCount[i]));
                break;
            }
        }
    }

    return result;
}

const AreaTableEntry* PlayerbotAI::GetCurrentArea()
{
    return GetAreaEntryByAreaID(sServerFacade.GetAreaId(bot));
}

const AreaTableEntry* PlayerbotAI::GetCurrentZone()
{
    return GetAreaEntryByAreaID(sTerrainMgr.GetZoneId(bot->GetMapId(), bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ()));
}

/*
* @return localized area_name
*/
std::string PlayerbotAI::GetLocalizedAreaName(const AreaTableEntry* entry)
{
    return entry->area_name[BroadcastHelper::GetLocale()];
}

bool PlayerbotAI::IsInCapitalCity()
{
    AreaTableEntry const* current_area = GetAreaEntryByAreaID(sServerFacade.GetAreaId(bot));
    if (!current_area)
    {
        return false;
    }
    return current_area->flags & AREA_FLAG_CAPITAL;
}

ChatChannelSource PlayerbotAI::GetChatChannelSource(Player* bot, uint32 type, std::string channelName)
{
    if (type == CHAT_MSG_CHANNEL)
    {
        if (channelName == "World")
        {
            return ChatChannelSource::SRC_WORLD;
        }
        else
        {
            ChannelMgr* cMgr = channelMgr(bot->GetTeam());
            if (!cMgr)
            {
                return ChatChannelSource::SRC_UNDEFINED;
            }

            const Channel* channel = cMgr->GetChannel(channelName, bot);

            if (channel)
            {
                switch (channel->GetChannelId())
                {
                case ChatChannelId::GENERAL:
                {
                    return ChatChannelSource::SRC_GENERAL;
                }
                case ChatChannelId::TRADE:
                {
                    return ChatChannelSource::SRC_TRADE;
                }
                case ChatChannelId::LOCAL_DEFENSE:
                {
                    return ChatChannelSource::SRC_LOCAL_DEFENSE;
                }
                case ChatChannelId::WORLD_DEFENSE:
                {
                    return ChatChannelSource::SRC_WORLD_DEFENSE;
                }
                case ChatChannelId::LOOKING_FOR_GROUP:
                {
                    return ChatChannelSource::SRC_LOOKING_FOR_GROUP;
                }
                case ChatChannelId::GUILD_RECRUITMENT:
                {
                    return ChatChannelSource::SRC_GUILD_RECRUITMENT;
                }
                default:
                    return ChatChannelSource::SRC_UNDEFINED;
                }
            }
        }
    }
    else
    {
        switch (type)
        {
        case CHAT_MSG_WHISPER:
        {
            return ChatChannelSource::SRC_WHISPER;
        }
        case CHAT_MSG_SAY:
        {
            return ChatChannelSource::SRC_SAY;
        }
        case CHAT_MSG_YELL:
        {
            return ChatChannelSource::SRC_YELL;
        }
        case CHAT_MSG_GUILD:
        {
            return ChatChannelSource::SRC_GUILD;
        }
        case CHAT_MSG_PARTY:
        {
            return ChatChannelSource::SRC_PARTY;
        }
        case CHAT_MSG_RAID:
        case CHAT_MSG_RAID_LEADER:
        {
            return ChatChannelSource::SRC_RAID;
        }
        case CHAT_MSG_BATTLEGROUND:
        case CHAT_MSG_BATTLEGROUND_LEADER:
        {
            return ChatChannelSource::SRC_BATTLEGROUND;
        }
        case CHAT_MSG_EMOTE:
        {
            return ChatChannelSource::SRC_EMOTE;
        }
        case CHAT_MSG_TEXT_EMOTE:
        {
            return ChatChannelSource::SRC_TEXT_EMOTE;
        }
        default:
            return ChatChannelSource::SRC_UNDEFINED;
        }
    }

    return ChatChannelSource::SRC_UNDEFINED;
}

std::string PlayerbotAI::BuildAvBattleContextPrompt(Player const* bot)
{
    if (!bot || !bot->InBattleGround() || !sPlayerbotAIConfig.avEpicTactics)
        return "";

    BattleGround* bg = bot->GetBattleGround();
    if (!bg || bg->GetTypeId() != BATTLEGROUND_AV || bg->GetStatus() != STATUS_IN_PROGRESS)
        return "";

    BattleGroundAV const* avBg = static_cast<BattleGroundAV const*>(bg);
    if (!avBg->IsEpicAvMode())
        return "";

    bool const isAlliance = (bot->GetTeam() == ALLIANCE);
    PvpTeamIndex const teamIdx = GetTeamIndexByTeamId(bot->GetTeam());
    PvpTeamIndex const enemyTeamIdx = isAlliance ? TEAM_INDEX_HORDE : TEAM_INDEX_ALLIANCE;

    std::vector<std::string> parts;
    parts.reserve(8);

    uint8 const armorTier = avBg->GetArmorScrapTier(teamIdx);
    if (armorTier > 0)
        parts.push_back("Armor Tier " + std::to_string(armorTier) + " guards");
    else
        parts.push_back("Armor Tier 0 (" + std::to_string(avBg->GetTeamQuestProgress(teamIdx, 0)) + "/" + std::to_string(avBg->GetTeamQuestQuota(0)) + " scraps)");

    if (avBg->IsKorrakEnabled() && !avBg->GetKorrakGuid().IsEmpty())
        parts.push_back("Korrak alive at Snowfall");
    else
    {
        PvpTeamIndex const sfOwner = avBg->GetNodeOwner(BG_AV_NODES_SNOWFALL_GRAVE);
        if (sfOwner == teamIdx)
            parts.push_back("our team holds Snowfall");
        else if (sfOwner == enemyTeamIdx)
            parts.push_back("enemy holds Snowfall");
    }

    char const* ourBoss = isAlliance ? "Ivus" : "Lokholar";
    char const* enemyBoss = isAlliance ? "Lokholar" : "Ivus";
    switch (avBg->GetElementalState(teamIdx))
    {
        case ELEM_ESCORT_READY:
        case ELEM_ESCORTING:        parts.push_back(std::string(ourBoss) + " escort moving"); break;
        case ELEM_RITUAL_READY:     parts.push_back(std::string(ourBoss) + " summoning ritual up"); break;
        case ELEM_SUMMONED_STAGING: parts.push_back(std::string(ourBoss) + " staging in Field of Strife"); break;
        case ELEM_MARCHING:         parts.push_back(std::string(ourBoss) + " marching on enemy base"); break;
        default: break;
    }
    AVElementalState const enemyElem = avBg->GetElementalState(enemyTeamIdx);
    if (enemyElem == ELEM_SUMMONED_STAGING || enemyElem == ELEM_MARCHING)
        parts.push_back(std::string("enemy ") + enemyBoss + " is on the field");

    if (avBg->GetCavalryState(teamIdx) == CAV_CHARGING)
        parts.push_back("our Cavalry is charging");
    if (avBg->GetGroundAssaultState(teamIdx) == GA_MARCHING)
        parts.push_back("our Ground Assault squad is marching");
    if (avBg->IsShreddersEnabled() && avBg->GetShredderState(teamIdx) == SHREDDER_ACTIVE)
        parts.push_back("our Shredder is active");

    for (uint8 idx = 0; idx < 3; ++idx)
    {
        AVWingCmdrState const wc = avBg->GetWingCommanderState(teamIdx, idx);
        if (wc == WC_AIRBORNE)
        {
            parts.push_back("our Air Strike is airborne");
            break;
        }
        if (wc == WC_BEACON_ARMING)
        {
            parts.push_back("our Air Strike beacon is arming");
            break;
        }
    }

    switch (avBg->GetTeamTacticalNudge(teamIdx))
    {
        case NUDGE_DEFEND_BASE:     parts.push_back("team callout: defend base"); break;
        case NUDGE_TRINKET_RECALL:  parts.push_back("team callout: trinket recall"); break;
        case NUDGE_SNOWFALL_KORRAK: parts.push_back("team callout: Snowfall/Korrak"); break;
        case NUDGE_ELEMENTAL:       parts.push_back("team callout: Elemental boss"); break;
        case NUDGE_CAVALRY:         parts.push_back("team callout: Cavalry"); break;
        case NUDGE_MINES:           parts.push_back("team callout: Mines"); break;
        case NUDGE_SHREDDER:        parts.push_back("team callout: Shredder"); break;
        case NUDGE_PUSH_OFFENSE:    parts.push_back("team callout: push offense"); break;
        default: break;
    }

    std::ostringstream oss;
    oss << "Current Alterac Valley battle status (weave in naturally only if relevant): ";
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i > 0)
            oss << "; ";
        oss << parts[i];
    }
    oss << ".";
    return oss.str();
}

bool PlayerbotAI::GuildHasOnlineRealPlayer(uint32 guildId)
{
    if (!guildId)
        return false;

    for (auto const& [guid, plr] : sRandomPlayerbotMgr.GetPlayers())
    {
        if (plr && plr->IsInWorld() && plr->GetGuildId() == guildId)
            return true;
    }

    return false;
}

std::string PlayerbotAI::BuildGuildContextPrompt(Player const* bot)
{
    if (!bot)
        return "";

    uint32 const guildId = bot->GetGuildId();
    if (!guildId)
        return "";

    Guild* guild = sGuildMgr.GetGuildById(guildId);
    if (!guild)
        return "";

    static char const* kGuildVibes[] = {
        "laid-back social leveling and dungeon crew",
        "tight-knit banter-heavy guild that teases each other warmly",
        "helpful alt-friendly crew always sharing bags, mats, and tips",
        "scrappy PvP-minded guild eager for WSG, AB, and AV runs",
        "curious Azeroth explorers who enjoy quests, lore, and dungeons",
        "ambitious dungeon crawlers gearing up toward endgame raids",
        "chill late-night grinders hanging out while questing",
        "close-knit underdog guild growing stronger together"
    };

    char const* vibe = kGuildVibes[guildId % (sizeof(kGuildVibes) / sizeof(kGuildVibes[0]))];
    ai::GuildCulture culture;
    bool const hasCulture = sAutonomousGuildMgr.GetGuildCulture(guildId, culture);
    if (hasCulture)
        vibe = ai::AutonomousGuildMgr::GuildIdentityToString(culture.identity);

    ai::BotProfile prof;
    bool const hasProf = sBotSocialMgr.TryGetProfile(bot->GetGUIDLow(), prof);

    int32 const rankId = guild->GetRank(bot->GetObjectGuid());
    std::string const rankName = (rankId >= 0) ? guild->GetRankName(static_cast<uint32>(rankId)) : "";

    uint32 onlineCount = 1; // include self
    std::vector<std::string> sampleOnline;
    sampleOnline.reserve(4);

    auto collector = [&](Player* member)
    {
        if (!member || !member->IsInWorld())
            return;
        ++onlineCount;
        if (sampleOnline.size() < 4 && (member->isRealPlayer() || (member->GetMap() && member->GetMap()->IsDungeon()) || sampleOnline.size() < 2))
        {
            WorldPosition pos(member);
            std::string loc = pos.getAreaName();
            if (loc.empty())
                loc = "Azeroth";
            sampleOnline.push_back(std::string(member->GetName()) + " (lvl " + std::to_string(member->GetLevel()) + " " + ChatHelper::formatClass(member->getClass()) + " in " + loc + ")");
        }
    };
    guild->BroadcastWorker(collector, const_cast<Player*>(bot));

    std::ostringstream oss;
    oss << "Guild context: you belong to <" << guild->GetName() << ">";
    if (!rankName.empty())
        oss << " (rank: " << rankName << ")";
    if (hasProf && prof.guildRole != ai::BotGuildRole::Member)
        oss << ", guild role: " << ai::BotSocialMgr::GuildRoleToString(prof.guildRole);
    oss << ", vibe: " << vibe << ", " << onlineCount << " online";
    if (hasCulture && culture.activeEventKind != ai::GuildEventKind::None && !culture.activeEventLabel.empty())
        oss << ", active guild event: " << ai::AutonomousGuildMgr::GuildEventKindToString(culture.activeEventKind) << " (" << culture.activeEventLabel << ")";
    std::string motd = guild->GetMOTD();
    if (!motd.empty())
    {
        if (motd.size() > 110)
            motd.resize(110);
        oss << ", MOTD: \"" << motd << "\"";
    }
    if (!sampleOnline.empty())
    {
        oss << ", guildmates online include ";
        for (size_t i = 0; i < sampleOnline.size(); ++i)
        {
            if (i > 0)
                oss << ", ";
            oss << sampleOnline[i];
        }
    }
    oss << ". Weave guild details in naturally only when relevant.";
    return oss.str();
}

bool PlayerbotAI::GroupHasOnlineRealPlayer(Group const* group)
{
    if (!group)
        return false;

    auto const& realPlayers = sRandomPlayerbotMgr.GetPlayers();
    if (realPlayers.empty())
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        auto it = realPlayers.find(slot.guid.GetCounter());
        if (it != realPlayers.end() && it->second && it->second->IsInWorld())
            return true;
    }

    return false;
}

std::string PlayerbotAI::BuildGroundedContextPrompt(Player const* bot, ChatChannelSource source, uint32 focusOtherGuid)
{
    if (!sPlayerbotAIConfig.llmReactiveChat || !bot || !bot->IsInWorld())
        return "";

    Player* mutBot = const_cast<Player*>(bot);
    PlayerbotAI* ai = mutBot->GetPlayerbotAI();
    if (!ai)
        return "";

    std::ostringstream oss;

    // 1. Spec & Role
    std::string spec = ChatHelper::specName(bot);
    std::string cls = ChatHelper::formatClass(bot->getClass());
    bool const inGrp = (bot->GetGroup() != nullptr);
    char const* roleStr = IsTank(mutBot, inGrp) ? "Tank" : (IsHeal(mutBot, inGrp) ? "Healer" : "DPS");
    oss << "Character context: " << spec << " " << cls << " (" << roleStr << ")";

    // 2. Dungeon/Raid or Zone + Combat/OOM/Boss/Wipe state
    Map* map = bot->GetMap();
    if (map && map->IsDungeon())
    {
        MapEntry const* mapEntry = sMapStore.LookupEntry(bot->GetMapId());
        std::string const instName = (mapEntry && mapEntry->name[0]) ? mapEntry->name[0] : "dungeon";
        oss << ", in " << instName << (map->IsRaid() ? " (Raid)" : " (Dungeon)");
    }
    else if (AreaTableEntry const* zone = ai->GetCurrentZone())
    {
        oss << ", in " << ai->GetLocalizedAreaName(zone);
    }

    if (bot->IsDead())
        oss << ", currently dead";
    else if (bot->IsInCombat())
        oss << ", in combat";

    if (bot->GetPowerType() == POWER_MANA)
    {
        uint8 const manaPct = ai->GetManaPercent();
        if (manaPct <= 20)
            oss << ", low mana (" << static_cast<uint32>(manaPct) << "%)";
    }

    if (bot->IsInCombat() && ai->GetAiObjectContext())
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        ObjectGuid targetGuid = AI_VALUE(ObjectGuid, "current target");
        if (Unit* target = ai->GetUnit(targetGuid))
        {
            if (target->IsCreature() && target->IsAlive())
            {
                Creature* cr = static_cast<Creature*>(target);
                if (cr->IsWorldBoss() || (map && map->IsDungeon() && cr->IsElite()))
                    oss << ", fighting " << cr->GetName() << " (" << static_cast<uint32>(cr->GetHealthPercent()) << "% HP)";
            }
        }
    }

    // 3. Party / Raid Composition & Wipe Snapshot
    if (Group const* grp = bot->GetGroup())
    {
        uint32 const totalMembers = grp->GetMembersCount();
        uint32 deadSameMap = 0;
        std::vector<std::string> memberSummaries;
        memberSummaries.reserve(5);

        for (Group::MemberSlot const& slot : grp->GetMemberSlots())
        {
            Player* member = map ? map->GetPlayer(slot.guid) : nullptr;
            if (member && IsSafe(mutBot, member))
            {
                bool const dead = !member->IsAlive();
                if (dead)
                    ++deadSameMap;

                if (member != bot && memberSummaries.size() < 5)
                {
                    char const* mRole = IsTank(member, true) ? "Tank" : (IsHeal(member, true) ? "Healer" : "DPS");
                    std::string summary = std::string(member->GetName()) + " (" + ChatHelper::formatClass(member->getClass()) + " " + mRole;
                    if (dead)
                        summary += ", dead";
                    summary += ")";
                    memberSummaries.push_back(std::move(summary));
                }
            }
            else if (slot.guid != bot->GetObjectGuid() && memberSummaries.size() < 5)
            {
                memberSummaries.push_back(slot.name);
            }
        }

        if (source == ChatChannelSource::SRC_PARTY || source == ChatChannelSource::SRC_RAID || (map && map->IsDungeon()) || deadSameMap >= 2)
        {
            oss << "; " << (grp->IsRaidGroup() ? "Raid" : "Party") << " (" << totalMembers << ")";
            if (!memberSummaries.empty())
            {
                oss << ": ";
                for (size_t i = 0; i < memberSummaries.size(); ++i)
                {
                    if (i > 0)
                        oss << ", ";
                    oss << memberSummaries[i];
                }
            }
            if (deadSameMap >= 2)
                oss << " [" << deadSameMap << " dead/wipe]";
        }
    }

    // 4. Top 1-2 active quests
    std::vector<std::string> activeQuests;
    activeQuests.reserve(2);
    for (uint16 slot = 0; slot < MAX_QUEST_LOG_SIZE && activeQuests.size() < 2; ++slot)
    {
        uint32 const qId = bot->GetQuestSlotQuestId(slot);
        if (!qId)
            continue;
        Quest const* q = sObjectMgr.GetQuestTemplate(qId);
        if (!q)
            continue;
        QuestStatus const st = bot->GetQuestStatus(qId);
        if (st != QUEST_STATUS_INCOMPLETE && st != QUEST_STATUS_COMPLETE)
            continue;
        std::string title = q->GetTitle();
        if (mutBot->CanRewardQuest(q, false))
            title += " (ready)";
        activeQuests.push_back(std::move(title));
    }
    if (!activeQuests.empty())
    {
        oss << "; Quests: ";
        for (size_t i = 0; i < activeQuests.size(); ++i)
        {
            if (i > 0)
                oss << ", ";
            oss << activeQuests[i];
        }
    }

    // 5. Primary professions + skill levels
    static SkillType const kPrimaryProfs[] = {
        SKILL_ALCHEMY, SKILL_BLACKSMITHING, SKILL_ENCHANTING, SKILL_ENGINEERING,
        SKILL_HERBALISM, SKILL_LEATHERWORKING, SKILL_MINING, SKILL_SKINNING, SKILL_TAILORING
    };
    std::vector<std::string> profs;
    profs.reserve(2);
    for (SkillType sk : kPrimaryProfs)
    {
        if (!bot->HasSkill(sk))
            continue;
        SkillLineEntry const* sl = sSkillLineStore.LookupEntry(sk);
        std::string pName = (sl && sl->name[0]) ? sl->name[0] : "Profession";
        profs.push_back(pName + " " + std::to_string(bot->GetSkillValue(sk)) + "/" + std::to_string(bot->GetSkillMax(sk)));
        if (profs.size() >= 2)
            break;
    }
    if (!profs.empty())
    {
        oss << "; Professions: ";
        for (size_t i = 0; i < profs.size(); ++i)
        {
            if (i > 0)
                oss << ", ";
            oss << profs[i];
        }
    }

    // 6. Persistent personality profile, speaker relationship, and top episodic memories (Stage-A safe)
    ai::BotProfile prof;
    if (sBotSocialMgr.TryGetProfile(bot->GetGUIDLow(), prof))
    {
        oss << "; Mood: " << ai::BotSocialMgr::MoodToString(prof.mood);
        if (!prof.currentGoal.empty())
            oss << "; Goal: " << prof.currentGoal;
        oss << "; Playstyle: " << ai::BotSocialMgr::PlaystyleFlagsToString(prof.playstyleFlags);
        if (prof.guildRole != ai::BotGuildRole::Member)
            oss << "; Guild role: " << ai::BotSocialMgr::GuildRoleToString(prof.guildRole);
    }

    if (focusOtherGuid != 0 && focusOtherGuid != bot->GetGUIDLow())
    {
        ai::SocialEdge edge;
        if (sBotSocialMgr.GetRelationship(bot->GetGUIDLow(), focusOtherGuid, edge))
        {
            oss << "; History with speaker: affinity " << static_cast<int32>(edge.affinity);
            if (edge.sharedDungeons > 0)
                oss << ", " << edge.sharedDungeons << " shared dungeons";
            if (edge.sharedTrades > 0)
                oss << ", " << edge.sharedTrades << " trades";
            if (edge.flags & ai::PvpRival)
                oss << ", PvP rival";
            else if (edge.flags & ai::Friend)
                oss << ", friend";
            if (!edge.lastContext.empty())
                oss << " (last: " << edge.lastContext << ")";
        }
    }

    std::vector<ai::EpisodicMemory> memories;
    sBotSocialMgr.GetRelevantMemories(bot->GetGUIDLow(), focusOtherGuid, memories, 3);
    if (!memories.empty())
    {
        oss << "; Recent memories: ";
        for (size_t i = 0; i < memories.size(); ++i)
        {
            if (i > 0)
                oss << " | ";
            oss << memories[i].summary;
        }
    }

    oss << ". Reference these facts only when natural.";
    return oss.str();
}

bool PlayerbotAI::SayToGuild(std::string msg, bool likePlayer)
{
    if (msg.empty())
    {
        return false;
    }

    if (bot->GetGuildId())
    {
        if (Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId()))
        {

            for (auto& player : sRandomPlayerbotMgr.GetPlayers())
            {
                if (player.second->GetGuildId() == bot->GetGuildId())
                {
                    if (likePlayer || (sPlayerbotAIConfig.llmEnabled > 0 && (HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) || sPlayerbotAIConfig.llmEnabled == 3) &&
                        sPlayerbotAIConfig.llmBotToBotChatChance))
                    {
                        WorldPacket packet_template(CMSG_MESSAGECHAT);

                        uint32 lang = LANG_UNIVERSAL;

                        packet_template << CHAT_MSG_GUILD;
                        packet_template << LANG_UNIVERSAL;
                        packet_template << msg;

                        std::unique_ptr<WorldPacket> packetPtr(new WorldPacket(packet_template));

                        bot->GetSession()->QueuePacket(std::move(packetPtr));
                        return true;
                    }
                    break;
                }
            }
            if (!guild->HasRankRight(bot->GetRank(), GR_RIGHT_GCHATSPEAK))
            {
                return false;
            }

            guild->BroadcastToGuild(bot->GetSession(), msg.c_str(), LANG_UNIVERSAL);
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::SayToWorld(std::string msg)
{
    if (msg.empty())
    {
        return false;
    }

    ChannelMgr* cMgr = channelMgr(bot->GetTeam());
    if (!cMgr)
    {
        return false;
    }

    //no zone
    if (Channel* worldChannel = cMgr->GetChannel("World", bot))
    {
        worldChannel->Say(bot, msg.c_str(), LANG_UNIVERSAL);
        return true;
    }

    return false;
}

bool PlayerbotAI::SayToGeneral(std::string msg)
{
    if (msg.empty())
    {
        return false;
    }

    ChannelMgr* cMgr = channelMgr(bot->GetTeam());
    if (!cMgr)
    {
        return false;
    }

    AreaTableEntry const* current_zone = GetCurrentZone();
    if (!current_zone)
    {
        return false;
    }

    for (auto const& [key, channel] : cMgr->GetChannels())
    {
        //check for current zone
        if (channel && channel->GetChannelId() == ChatChannelId::GENERAL
            && boost::algorithm::contains(channel->GetName(), GetLocalizedAreaName(current_zone)))
        {
            channel->Say(bot, msg.c_str(), LANG_UNIVERSAL);
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::SayToTrade(std::string msg)
{
    if (msg.empty())
    {
        return false;
    }

    ChannelMgr* cMgr = channelMgr(bot->GetTeam());
    if (!cMgr)
    {
        return false;
    }

    //can only be used in major cities (bugged in TBC, players only join City versions if they logout/login within a city)
    if (!IsInCapitalCity())
    {
        return false;
    }

    for (auto const& [key, channel] : cMgr->GetChannels())
    {
        if (channel && channel->GetChannelId() == ChatChannelId::TRADE
            && boost::algorithm::contains(channel->GetName(), GetLocalizedAreaName(GetAreaEntryByAreaID(ImportantAreaId::CITY))))
        {
            channel->Say(bot, msg.c_str(), LANG_UNIVERSAL);
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::SayToLFG(std::string msg)
{
    if (msg.empty())
    {
        return false;
    }

    ChannelMgr* cMgr = channelMgr(bot->GetTeam());
    if (!cMgr)
    {
        return false;
    }

    for (auto const& [key, channel] : cMgr->GetChannels())
    {
        //check for current zone
        if (channel && channel->GetChannelId() == ChatChannelId::LOOKING_FOR_GROUP)
        {
            channel->Say(bot, msg.c_str(), LANG_UNIVERSAL);
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::SayToLocalDefense(std::string msg)
{
    if (msg.empty())
    {
        return false;
    }

    ChannelMgr* cMgr = channelMgr(bot->GetTeam());
    if (!cMgr)
    {
        return false;
    }

    AreaTableEntry const* current_zone = GetCurrentZone();
    if (!current_zone)
    {
        return false;
    }

    for (auto const& [key, channel] : cMgr->GetChannels())
    {
        //check for current zone
        if (channel && channel->GetChannelId() == ChatChannelId::LOCAL_DEFENSE
            && boost::algorithm::contains(channel->GetName(), GetLocalizedAreaName(current_zone)))
        {
            channel->Say(bot, msg.c_str(), LANG_UNIVERSAL);
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::SayToWorldDefense(std::string msg)
{
    //check if 11 honor rank
    if (bot->GetHonorRankInfo().rank < 11)
    {
        return false;
    }
    if (msg.empty())
    {
        return false;
    }

    ChannelMgr* cMgr = channelMgr(bot->GetTeam());
    if (!cMgr)
    {
        return false;
    }

    for (auto const& [key, channel] : cMgr->GetChannels())
    {
        if (channel && channel->GetChannelId() == ChatChannelId::WORLD_DEFENSE)
        {
            channel->Say(bot, msg.c_str(), LANG_UNIVERSAL);
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::SayToGuildRecruitment(std::string msg)
{
    //check for bot's level? level 60?
    if (msg.empty())
    {
        return false;
    }

    ChannelMgr* cMgr = channelMgr(bot->GetTeam());
    if (!cMgr)
    {
        return false;
    }

    //can only be used in major cities
    if (!IsInCapitalCity())
    {
        return false;
    }

    for (auto const& [key, channel] : cMgr->GetChannels())
    {
        //check for current zone (can only be used in major cities)
        if (channel && channel->GetChannelId() == ChatChannelId::GUILD_RECRUITMENT
            && boost::algorithm::contains(channel->GetName(), GetLocalizedAreaName(GetAreaEntryByAreaID(ImportantAreaId::CITY))))
        {
            channel->Say(bot, msg.c_str(), LANG_UNIVERSAL);
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::SayToParty(std::string msg, bool likePlayer)
{
    if (!bot->GetGroup())
    {
        return false;
    }

    if (likePlayer || (sPlayerbotAIConfig.llmEnabled > 0 && (HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) || sPlayerbotAIConfig.llmEnabled == 3) &&
        sPlayerbotAIConfig.llmBotToBotChatChance))
    {
        for (auto reciever : GetPlayersInGroup())
        {
            if (likePlayer || reciever->isRealPlayer())
            {
                WorldPacket packet_template(CMSG_MESSAGECHAT);

                uint32 lang = LANG_UNIVERSAL;

                packet_template << CHAT_MSG_PARTY;
                packet_template << LANG_UNIVERSAL;
                packet_template << msg;

                std::unique_ptr<WorldPacket> packetPtr(new WorldPacket(packet_template));

                bot->GetSession()->QueuePacket(std::move(packetPtr));
                return true;
            }
        }
    }

    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_PARTY, msg.c_str(), LANG_UNIVERSAL, CHAT_TAG_NONE, bot->GetObjectGuid(), bot->GetName());

    for (auto reciever : GetPlayersInGroup())
    {
        sServerFacade.SendPacket(reciever, data);
    }

    return true;
}

bool PlayerbotAI::SayToRaid(std::string msg, bool likePlayer)
{
    if (!bot->GetGroup() || !bot->GetGroup()->IsRaidGroup())
    {
        return false;
    }

    if (likePlayer || (sPlayerbotAIConfig.llmReactiveChat && sPlayerbotAIConfig.llmEnabled > 0 &&
        (HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) || sPlayerbotAIConfig.llmEnabled == 3) &&
        sPlayerbotAIConfig.llmBotToBotChatChance))
    {
        if (likePlayer || GroupHasOnlineRealPlayer(bot->GetGroup()))
        {
            WorldPacket packet_template(CMSG_MESSAGECHAT);
            packet_template << CHAT_MSG_RAID;
            packet_template << LANG_UNIVERSAL;
            packet_template << msg;

            std::unique_ptr<WorldPacket> packetPtr(new WorldPacket(packet_template));
            bot->GetSession()->QueuePacket(std::move(packetPtr));
            return true;
        }
    }

    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_RAID, msg.c_str(), LANG_UNIVERSAL, CHAT_TAG_NONE, bot->GetObjectGuid(), bot->GetName());

    for (auto reciever : GetPlayersInGroup())
    {
        sServerFacade.SendPacket(reciever, data);
    }

    return true;
}

bool PlayerbotAI::Yell(std::string msg, bool likePlayer)
{
    uint32 lang = LANG_UNIVERSAL;
    if (bot->GetTeam() == ALLIANCE)
    {
        lang =  LANG_COMMON;
    }
    else
    {
        lang = LANG_ORCISH;
    }

    if (likePlayer || (sPlayerbotAIConfig.llmEnabled > 0 && (HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) || sPlayerbotAIConfig.llmEnabled == 3) &&
        sPlayerbotAIConfig.llmBotToBotChatChance))
    {
        if (likePlayer || this->HasPlayerNearby(sWorld.getConfig(CONFIG_FLOAT_LISTEN_RANGE_YELL)))
        {
            WorldPacket packet_template(CMSG_MESSAGECHAT);

            packet_template << CHAT_MSG_YELL;
            packet_template << lang;
            packet_template << msg;

            std::unique_ptr<WorldPacket> packetPtr(new WorldPacket(packet_template));

            bot->GetSession()->QueuePacket(std::move(packetPtr));
            return true;
        }
    }

    bot->Yell(msg, lang);

    return true;
}

bool PlayerbotAI::Say(std::string msg, bool likePlayer)
{
    uint32 lang = LANG_UNIVERSAL;
    if (bot->GetTeam() == ALLIANCE)
    {
        lang =  LANG_COMMON;
    }
    else
    {
        lang = LANG_ORCISH;
    }

    if (likePlayer || (sPlayerbotAIConfig.llmEnabled > 0 && (HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) || sPlayerbotAIConfig.llmEnabled == 3) &&
        sPlayerbotAIConfig.llmBotToBotChatChance))
    {
        if (likePlayer || this->HasPlayerNearby(sWorld.getConfig(CONFIG_FLOAT_LISTEN_RANGE_SAY)))
        {

            WorldPacket packet_template(CMSG_MESSAGECHAT);

            packet_template << CHAT_MSG_SAY;
            packet_template << lang;
            packet_template << msg;

            std::unique_ptr<WorldPacket> packetPtr(new WorldPacket(packet_template));

            bot->GetSession()->QueuePacket(std::move(packetPtr));
            return true;
        }
    }

    bot->Say(msg, lang);

    return true;
}

bool PlayerbotAI::Whisper(std::string msg, std::string receiverName, bool likePlayer)
{
    ObjectGuid receiver = sObjectMgr.GetPlayerGuidByName(receiverName);
    Player* rPlayer = sObjectMgr.GetPlayer(receiver);

    if (!rPlayer)
    {
        return false;
    }

    if (rPlayer == bot)
    {
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, msg.c_str(), LANG_UNIVERSAL, bot->GetChatTag(), bot->GetObjectGuid(), bot->GetName());
        rPlayer->GetSession()->SendPacket(data);

        return true;
    }

    if (bot->GetTeam() == ALLIANCE)
    {
        bot->Whisper(msg, LANG_COMMON, receiver);
    }
    else
    {
        bot->Whisper(msg, LANG_ORCISH, receiver);
    }

    return true;
}

bool PlayerbotAI::TellPlayerNoFacing(Player* player, std::string text, PlayerbotSecurityLevel securityLevel, bool isPrivate, bool noRepeat, bool ignoreSilent)
{
    if (ai::IsInParallelBotSense())
        return false;

    if(!player)
        return false;

    if (!ignoreSilent && HasStrategy("silent", BotState::BOT_STATE_NON_COMBAT))
        return false;

    time_t lastSaid = whispers[text];
    if (!noRepeat || !lastSaid || (time(0) - lastSaid) >= sPlayerbotAIConfig.repeatDelay / 1000)
    {
        whispers[text] = time(0);

        if (m_recordMessages)
        {
            m_recordedMessages.push_back(text);
        }

        std::vector<Player*> recievers;

        ChatMsg type = CHAT_MSG_SYSTEM;

        const bool allowNonPrivateReply =
            HasRealPlayerMaster() ||
            player->isRealPlayer() ||
            sPlayerbotAIConfig.randomBotSayWithoutMaster ||
            HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT);

        const bool explicitPlayerTrigger = (lastEvent.getOwner() == player && player->isRealPlayer());
        const bool suppressAutonomousHousekeeping =
            !isPrivate &&
            !explicitPlayerTrigger &&
            !sPlayerbotAIConfig.randomBotSayWithoutMaster &&
            !HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT) &&
            (text.rfind("Posting ", 0) == 0 ||
             text.rfind("Buying ", 0) == 0 ||
             text.rfind("Selling ", 0) == 0 ||
             text.rfind("Disenchanting ", 0) == 0 ||
             text.rfind("Milling ", 0) == 0 ||
             text.rfind("Prospecting ", 0) == 0 ||
             text.rfind("Learning ", 0) == 0 ||
             text.rfind("Opening ", 0) == 0);

        if (!suppressAutonomousHousekeeping)
        {
            if (!isPrivate && bot->GetGroup() && allowNonPrivateReply)
            {
                recievers = GetPlayersInGroup();
                if (!recievers.empty())
                {
                    type = bot->GetGroup()->IsRaidGroup() ? CHAT_MSG_RAID : CHAT_MSG_PARTY;
                }
            }

            if (type == CHAT_MSG_SYSTEM && HasRealPlayerMaster())
                type = CHAT_MSG_WHISPER;

            if (type == CHAT_MSG_SYSTEM && (sPlayerbotAIConfig.randomBotSayWithoutMaster || HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT)))
                type = CHAT_MSG_SAY;

            if (type == CHAT_MSG_SYSTEM && player->isRealPlayer())
                type = CHAT_MSG_WHISPER;
        }

        if ((sPlayerbotAIConfig.hasLog("chat_log.csv") && HasStrategy("debug log", BotState::BOT_STATE_NON_COMBAT)) || HasStrategy("debug logname", BotState::BOT_STATE_NON_COMBAT))
        {
            std::ostringstream out;
            out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
            out << bot->GetName() << ",";
            out << std::fixed << std::setprecision(2);

            out << std::to_string(bot->getRace()) << ",";
            out << std::to_string(bot->getClass()) << ",";
            float subLevel = GetLevelFloat();

            out << subLevel << ",";
            out << std::fixed << std::setprecision(2);
            WorldPosition(bot).printWKT(out);

            out << type << ",";
            out << text;

            if (HasStrategy("debug logname", BotState::BOT_STATE_NON_COMBAT))
            {
                std::string fileName = "chat_log_";
                fileName += bot->GetName();
                fileName += ".csv";
                if (!sPlayerbotAIConfig.isLogOpen(fileName))
                    sPlayerbotAIConfig.openLog(fileName, "a", true);
                sPlayerbotAIConfig.logRaw(fileName, out.str());
            }
            else
                sPlayerbotAIConfig.logRaw("chat_log.csv", out.str());
        }

        WorldPacket data;

        switch (type)
        {
            case CHAT_MSG_SAY:
            {
                bot->Say(text, (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));
                return true;
            }

            case CHAT_MSG_RAID:
            {
                this->SayToRaid(text.c_str());

                return true;
            }
            case CHAT_MSG_PARTY:
            {
                SayToParty(text.c_str());

                return true;
            }

            case CHAT_MSG_WHISPER:
            {
                if (!IsTellAllowed(player, securityLevel))
                    return false;

                if (!HasRealPlayerMaster() && !player->isRealPlayer())
                    return false;

                whispers[text] = time(0);

                if (currentChat.second >= time(0))
                   type = currentChat.first;

                if (type == CHAT_MSG_ADDON)
                {
                    text = "BOT\t" + text;

                    ChatHandler::BuildChatPacket(data, type == CHAT_MSG_ADDON ? CHAT_MSG_PARTY : type, text.c_str(), type == CHAT_MSG_ADDON ? LANG_ADDON : LANG_UNIVERSAL, CHAT_TAG_NONE, bot->GetObjectGuid(), bot->GetName());
                    sServerFacade.SendPacket(player, data);
                    return true;
                }

                this->Whisper(text, player->GetName());
                return true;
            }

            default:
                return true;
        }
    }

    return true;
}

bool PlayerbotAI::TellError(Player* player, std::string text, PlayerbotSecurityLevel securityLevel, bool ignoreSilent)
{
    if (ai::IsInParallelBotSense())
        return false;

    if (!IsTellAllowed(player, securityLevel) || !IsSafe(player) || player->GetPlayerbotAI())
        return false;

    if (!ignoreSilent && HasStrategy("silent", BotState::BOT_STATE_NON_COMBAT))
        return false;

    PlayerbotMgr* mgr = player->GetPlayerbotMgr();
    if (mgr) mgr->TellError(bot->GetName(), text);

    return false;
}

bool PlayerbotAI::IsTellAllowed(Player* player, PlayerbotSecurityLevel securityLevel)
{
    if (!player || player->IsBeingTeleported())
        return false;

    if (!GetSecurity()->CheckLevelFor(securityLevel, true, player))
        return false;

    if (sPlayerbotAIConfig.whisperDistance && !bot->GetGroup() && sRandomPlayerbotMgr.IsFreeBot(bot) &&
            player->GetSession()->GetSecurity() < SEC_GAMEMASTER &&
            (bot->GetMapId() != player->GetMapId() || sServerFacade.GetDistance2d(bot, player) > sPlayerbotAIConfig.whisperDistance))
        return false;

    return true;
}

bool PlayerbotAI::TellPlayer(Player* player, std::string text, PlayerbotSecurityLevel securityLevel, bool isPrivate, bool ignoreSilent)
{
    if (!TellPlayerNoFacing(player, text, securityLevel, isPrivate, ignoreSilent))
        return false;

    if (player && !player->IsBeingTeleported() && !sServerFacade.isMoving(bot) && !sServerFacade.IsInCombat(bot) && bot->GetMapId() == player->GetMapId() && !bot->IsTaxiFlying() && !bot->IsFlying())
    {
        if (!sServerFacade.IsInFront(bot, player, sPlayerbotAIConfig.sightDistance, EMOTE_ANGLE_IN_FRONT))
            sServerFacade.SetFacingTo(bot, player);

        bot->HandleEmoteCommand(EMOTE_ONESHOT_TALK);
    }

    return true;
}

bool IsRealAura(Player* bot, Aura const* aura, Unit* unit)
{
    if (!aura)
        return false;

    if (!sServerFacade.IsHostileTo(unit, bot))
        return true;

    uint32 stacks = aura->GetStackAmount();
    if (stacks >= aura->GetSpellProto()->StackAmount)
        return true;

    if (aura->GetCaster() == bot || IsPositiveSpell(aura->GetSpellProto()) || aura->IsAreaAura())
        return true;

    return false;
}

bool PlayerbotAI::HasAura(std::string name, Unit* unit, bool maxStack, bool checkIsOwner, int maxAuraAmount, bool hasMyAura, int minDuration, int auraTypeId)
{
    if (!unit)
        return false;

    const bool noAuras = unit->GetSpellAuraHolderMap().empty();
    if (noAuras && maxAuraAmount != 0)
        return false;

    std::wstring wnamepart;

    const auto& ids = chatHelper.SpellIds(name);

    if (ids.empty())
    {
        //sLog.outError("Please add %s to spell list", name.c_str());
        if (!Utf8toWStr(name, wnamepart))
            return 0;

        wstrToLower(wnamepart);
    }

    if (noAuras)
        return maxAuraAmount == 0;

    int firstType = SPELL_AURA_BIND_SIGHT;
    int endType = TOTAL_AURAS;
    if (auraTypeId != TOTAL_AURAS)
    {
        if (auraTypeId < firstType || auraTypeId >= endType)
            return maxAuraAmount == 0;

        firstType = auraTypeId;
        endType = auraTypeId + 1;
    }
    else if (!ids.empty() && std::none_of(ids.begin(), ids.end(), [unit](uint32 id) { return unit->HasAura(id); }))
        return maxAuraAmount == 0;

    int auraAmount = 0;

    for (int auraType = firstType; auraType < endType; ++auraType)
    {
        Unit::AuraList const& auras = unit->GetAurasByType((AuraType)auraType);

        if (auras.empty())
            continue;

        for (Unit::AuraList::const_iterator i = auras.begin(); i != auras.end(); ++i)
        {
            Aura* aura = *i;
            if (!aura)
                continue;

            if (ids.empty())
            {
                const std::string auraName = aura->GetSpellProto()->SpellName[0];
                if (auraName.empty() || auraName.length() != wnamepart.length() || !Utf8FitTo(auraName, wnamepart))
                    continue;
            }
            else
            {
                if (std::find(ids.begin(), ids.end(), aura->GetSpellProto()->Id) == ids.end())
                    continue;
            }

			if (IsRealAura(bot, aura, unit))
            {
                if (hasMyAura && aura->GetHolder())
                {
                    if (aura->GetHolder()->GetCasterGuid() == bot->GetObjectGuid())
                        return true;
                    else
                        continue;
                }

                if (checkIsOwner && aura->GetHolder())
                {
                    if (aura->GetHolder()->GetCasterGuid() != bot->GetObjectGuid())
                        continue;
                }

                uint32 maxStackAmount = aura->GetSpellProto()->StackAmount;
                uint32 maxProcCharges = aura->GetSpellProto()->procCharges;

                if (maxStack)
                {
                    if (maxStackAmount && aura->GetStackAmount() >= maxStackAmount)
                        auraAmount++;

                    if (maxProcCharges && aura->GetHolder()->GetAuraCharges() >= maxProcCharges)
                        auraAmount++;
                }
                else
                    auraAmount++;

                bool minDurationPassed = true;

                if (minDuration > 0)
                {
                    int32 auraDuration = aura->GetHolder()->GetAuraDuration();
                    minDurationPassed = minDuration <= auraDuration;
                }

                if (maxAuraAmount < 0 && minDurationPassed)
                    return auraAmount > 0;
            }
		}
    }

    if (maxAuraAmount >= 0)
    {
        return auraAmount == maxAuraAmount || (auraAmount > 0 && auraAmount <= maxAuraAmount);
    }

    return false;
}

bool PlayerbotAI::HasAura(uint32 spellId, Unit* unit, bool checkOwner)
{
    Aura* aura = GetAura(spellId, unit, checkOwner);
    return aura != nullptr;
}

Aura* PlayerbotAI::GetAura(uint32 spellId, Unit* unit, bool checkIsOwner)
{
    Aura* aura = nullptr;
    if (spellId != 0 && unit)
    {
        for (uint32 effect = EFFECT_INDEX_0; effect <= EFFECT_INDEX_2; effect++)
        {
            Aura* auraTmp = ((Unit*)unit)->GetAura(spellId, (SpellEffectIndex)effect);
            if (IsRealAura(bot, auraTmp, (Unit*)unit))
            {
                if (checkIsOwner)
                {
                    if (auraTmp->GetHolder() && auraTmp->GetHolder()->GetCasterGuid() == bot->GetObjectGuid())
                    {
                        aura = auraTmp;
                        break;
                    }
                }
                else
                {
                    aura = auraTmp;
                    break;
                }
            }
        }
    }

    return aura;
}

Aura* PlayerbotAI::GetAura(std::string name, Unit* unit, bool checkIsOwner)
{
    if (!name.empty() && unit && !unit->GetSpellAuraHolderMap().empty())
    {
        std::wstring wnamepart;
        const auto& ids = chatHelper.SpellIds(name);

        if (ids.empty())
        {
            //sLog.outError("Please add %s to spell list", name.c_str());
            if (!Utf8toWStr(name, wnamepart))
                return 0;

            wstrToLower(wnamepart);
        }
        else if (std::none_of(ids.begin(), ids.end(), [unit](uint32 id) { return unit->HasAura(id); }))
            return nullptr;

        for (uint32 auraType = SPELL_AURA_BIND_SIGHT; auraType < TOTAL_AURAS; auraType++)
        {
            Unit::AuraList const& auras = unit->GetAurasByType((AuraType)auraType);

            if (auras.empty())
                continue;

            for (Unit::AuraList::const_iterator i = auras.begin(); i != auras.end(); ++i)
            {
                Aura* aura = *i;
                if (!aura)
                    continue;

                if (ids.empty())
                {
                    const std::string auraName = aura->GetSpellProto()->SpellName[0];
                    if (auraName.empty() || auraName.length() != wnamepart.length() || !Utf8FitTo(auraName, wnamepart))
                        continue;
                }
                else
                {
                    if (std::find(ids.begin(), ids.end(), aura->GetSpellProto()->Id) == ids.end())
                        continue;
                }

                if (IsRealAura(bot, aura, unit))
                {
                    if (checkIsOwner && aura->GetHolder())
                    {
                        if (aura->GetHolder()->GetCasterGuid() == bot->GetObjectGuid())
                        {
                            return aura;
                        }
                    }
                    else
                    {
                        return aura;
                    }
                }
            }
        }
    }

    return nullptr;
}

std::vector<Aura*> PlayerbotAI::GetAuras(Unit* unit, bool allAuras, bool positive)
{
    std::vector<Aura*> outAuras;
    if (!unit || unit->GetSpellAuraHolderMap().empty())
        return outAuras;

    for (uint32 auraType = SPELL_AURA_BIND_SIGHT; auraType < TOTAL_AURAS; auraType++)
    {
        Unit::AuraList const& auras = unit->GetAurasByType((AuraType)auraType);

        if (auras.empty())
            continue;

        for (Unit::AuraList::const_iterator i = auras.begin(); i != auras.end(); ++i)
        {
            Aura* aura = *i;
            if (aura)
            {
                if (allAuras || (positive && aura->IsPositive()) || (!positive && !aura->IsPositive()))
                {
                    outAuras.push_back(aura);
                }
            }
        }
    }

    return outAuras;
}

bool PlayerbotAI::HasAnyAuraOf(Unit* player, ...)
{
    if (!player)
        return false;

    va_list vl;
    va_start(vl, player);

    const char* cur;
    do {
        cur = va_arg(vl, const char*);
        if (cur && HasAura(cur, player)) {
            va_end(vl);
            return true;
        }
    }
    while (cur);

    va_end(vl);
    return false;
}

bool PlayerbotAI::GetSpellRange(std::string name, float* maxRange, float* minRange)
{
    // Copied from Spell::GetMinMaxRange
    const uint32 spellId = aiObjectContext->GetValue<uint32>("spell id", name)->Get();
    if(spellId)
    {
        const SpellEntry* spellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (spellInfo)
        {
            const SpellRangeEntry* spellRangeEntry = sServerFacade.LookupSpellRangeEntry(spellInfo->rangeIndex);
            if(spellRangeEntry)
            {
                float spellMinRange = 0.0f, spellMaxRange = 0.0f, rangeMod = 0.0f;
                if (spellRangeEntry->Flags & SPELL_RANGE_FLAG_MELEE)
                {
                    rangeMod = bot->GetCombinedCombatReach(bot, true, 0.f);
                }
                else
                {
                    float meleeRange = 0.0f;
                    if (spellRangeEntry->Flags & SPELL_RANGE_FLAG_RANGED)
                    {
                        meleeRange = bot->GetCombinedCombatReach(bot, true, 0.f);
                    }

                    spellMinRange = spellRangeEntry->minRange + meleeRange;
                    spellMaxRange = spellRangeEntry->maxRange;
                }

                if (spellInfo->HasAttribute(SPELL_ATTR_USES_RANGED_SLOT))
                {
                    if (Item* rangedWeapon = bot->GetWeaponForAttack(RANGED_ATTACK))
                    {
                        spellMaxRange *= rangedWeapon->GetProto()->RangedModRange * 0.01f;
                    }
                }

                if (Player* modOwner = bot->GetSpellModOwner())
                {
                    modOwner->ApplySpellMod(spellInfo->Id, SPELLMOD_RANGE, spellMaxRange);
                }

                spellMaxRange += rangeMod;

                if(maxRange)
                {
                    *maxRange = spellMaxRange;
                }

                if(minRange)
                {
                    *minRange = spellMinRange;
                }

                return true;
            }
        }
    }

    return false;
}

uint32 PlayerbotAI::GetSpellCastDuration(Spell* spell)
{
    uint32 spellDuration = 0;
    if(spell)
    {
        const SpellEntry* const pSpellInfo = spell->m_spellInfo;
        spellDuration = spell->GetCastTime();
        if (IsChanneledSpell(pSpellInfo))
        {
            int32 duration = GetSpellDuration(pSpellInfo);
            if (duration > 0)
            {
                spellDuration += duration;
            }
        }

        spellDuration = ceil(spellDuration);

        // fix Feign Death
        if (pSpellInfo->Id == 5384)
        {
            spellDuration = 1000;
        }
        // fix cannibalize
        else if (pSpellInfo->Id == 20577)
        {
            spellDuration = 10000;
        }

        uint32 globalCooldown = CalculateGlobalCooldown(pSpellInfo->Id);
        if (spellDuration < (int32)globalCooldown)
        {
            spellDuration = globalCooldown;
        }
    }

    return spellDuration + sPlayerbotAIConfig.reactDelay;
}

bool PlayerbotAI::HasSpell(std::string name) const
{
    return HasSpell(aiObjectContext->GetValue<uint32>("spell id", name)->Get());
}

bool PlayerbotAI::HasSpell(uint32 spellid) const
{
    Pet* pet = bot->GetPet();
    if (pet && pet->HasSpell(spellid))
    {
        return true;
    }
    else if (bot->HasSpell(spellid))
    {
        return true;
    }

    return false;
}

bool PlayerbotAI::CanCastSpell(std::string name, Unit* target, uint8 effectMask, Item* itemTarget, bool ignoreRange, bool ignoreInCombat, bool ignoreMount, SpellCastResult* checkResult)
{
    return CanCastSpell(aiObjectContext->GetValue<uint32>("spell id", name)->Get(), target, 0, true, itemTarget, ignoreRange, ignoreInCombat, ignoreMount, checkResult);
}

bool PlayerbotAI::CanCastSpell(uint32 spellid, Unit* target, uint8 effectMask, bool checkHasSpell, Item* itemTarget, bool ignoreRange, bool ignoreInCombat, bool ignoreMount, SpellCastResult* checkResult)
{
    if (!spellid)
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_KNOWN;
        }

        return false;
    }

    Pet* pet = bot->GetPet();
    if (pet && pet->HasSpell(spellid) && pet->IsSpellReady(spellid))
    {
        if (checkResult)
        {
            *checkResult = SPELL_CAST_OK;
        }

        return true;
    }

    if (bot->hasUnitState(UNIT_STAT_CAN_NOT_REACT_OR_LOST_CONTROL))
    {
        // Spells that can be casted while out of control
        const std::list<uint32> ignoreOutOfControllSpells = { 642, 1020, 1499, 1953, 5579, 7744, 11958, 12328, 13795, 13809, 13813, 14302, 14303, 14304, 14305, 14310, 14311, 14316, 14317, 18499, 23273, 23274, 23276, 23277, 27023, 27025, 34600, 49055, 49056, 49066, 49067 };
        if (std::find(ignoreOutOfControllSpells.begin(), ignoreOutOfControllSpells.end(), spellid) == ignoreOutOfControllSpells.end())
        {
            if (checkResult)
            {
                *checkResult = SPELL_FAILED_NOT_IN_CONTROL;
            }

            return false;
        }
    }

    if (!target)
        target = bot;

    if (checkHasSpell && !HasSpell(spellid))
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_KNOWN;
        }

        return false;
    }

    if (!bot->IsSpellReady(spellid))
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_READY;
        }

        return false;
    }

	SpellEntry const *spellInfo = sServerFacade.LookupSpellInfo(spellid);
	if (!spellInfo)
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_KNOWN;
        }

        return false;
    }

    // already active next melee swing spell
    if (IsNextMeleeSwingSpell(spellInfo))
    {
        Spell* autorepeatSpell = bot->GetCurrentSpell(CURRENT_MELEE_SPELL);
        if (autorepeatSpell)
        {
            if (autorepeatSpell->m_spellInfo->Id == spellInfo->Id)
            {
                if (checkResult)
                {
                    *checkResult = SPELL_FAILED_SPELL_IN_PROGRESS;
                }

                return false;
            }
        }
    }

	if (!itemTarget)
	{
        // Consider neutral spells (spells that are neither positive or negative (e.g. feign death, hunter traps, ...)
        const std::list<uint32> neutralSpells = { 1499, 5384, 13795, 13809, 13813, 14302, 14303, 14304, 14305, 14310, 14311, 14316, 14317, 27023, 27025, 34600, 49055, 49056, 49066, 49067 };
        const bool neutralSpell = std::find(neutralSpells.begin(), neutralSpells.end(), spellid) != neutralSpells.end();
        if(!neutralSpell)
        {
            const bool positiveSpell = IsPositiveSpell(spellInfo);
            if (positiveSpell && !NeedsComboPoints(spellInfo) && sServerFacade.IsHostileTo(bot, target))
            {
                if (checkResult)
                {
                    *checkResult = SPELL_FAILED_TARGET_ENEMY;
                }

                return false;
            }

            if (!positiveSpell && sServerFacade.IsFriendlyTo(bot, target))
            {
                if (checkResult)
                {
                    *checkResult = SPELL_FAILED_TARGET_FRIENDLY;
                }
                
                return false;
            }
        }

        bool damage = false;
        for (int32 i = EFFECT_INDEX_0; i <= EFFECT_INDEX_2; i++)
        {
            // direct damage
            if (spellInfo->Effect[(SpellEffectIndex)i] == SPELL_EFFECT_SCHOOL_DAMAGE)
            {
                damage = true;
                break;
            }
            // periodic damage
            if (spellInfo->Effect[(SpellEffectIndex)i] == SPELL_EFFECT_APPLY_AURA && spellInfo->EffectBasePoints[i] >= 0)
            {
                if (spellInfo->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_DAMAGE)
                {
                    damage = true;
                    break;
                }
            }
        }

        bool immune = target->IsImmuneToSpell(spellInfo, false, effectMask, bot);
        if (!damage)
        {
            if (!immune)
            {
                for (int32 i = EFFECT_INDEX_0; i <= EFFECT_INDEX_2; i++)
                    immune = target->IsImmuneToSpellEffect(spellInfo, SpellEffectIndex(i), false);
            }

            if (immune)
            {
                if (checkResult)
                {
                    *checkResult = SPELL_FAILED_IMMUNE;
                }

                return false;
            }
        }
        else
        {
            if (!immune)
                immune = target->IsImmuneToDamage(GetSpellSchoolMask(spellInfo));
                
            if (immune)
            {
                if (checkResult)
                {
                    *checkResult = SPELL_FAILED_IMMUNE;
                }

                return false;
            }
        }

        if (!ignoreRange && bot != target && sServerFacade.GetDistance2d(bot, target) > sPlayerbotAIConfig.sightDistance)
        {
            if (checkResult)
            {
                *checkResult = SPELL_FAILED_OUT_OF_RANGE;
            }

            return false;
        }
	}

	ObjectGuid oldSel = bot->GetSelectionGuid();
	//bot->SetSelectionGuid(target->GetObjectGuid());
	Spell *spell = new Spell(bot, spellInfo, false);

    spell->m_targets.setUnitTarget(target);
    spell->SetCastItem(itemTarget ? itemTarget : aiObjectContext->GetValue<Item*>("item for spell", spellid)->Get());
    spell->m_targets.setItemTarget(spell->GetCastItem());

    SpellCastResult result = spell->CheckCast(true);
    delete spell;
	//if (oldSel)
	//	bot->SetSelectionGuid(oldSel);

    if (checkResult)
    {
        *checkResult = result;
    }

    switch (result)
    {
        case SPELL_FAILED_NOT_INFRONT:
        case SPELL_FAILED_NOT_STANDING:
        case SPELL_FAILED_UNIT_NOT_INFRONT:
        case SPELL_FAILED_MOVING:
        case SPELL_FAILED_TRY_AGAIN:
        case SPELL_CAST_OK:
            return true;
        case SPELL_FAILED_OUT_OF_RANGE:
        case SPELL_FAILED_LINE_OF_SIGHT:
            return ignoreRange;
        case SPELL_FAILED_AFFECTING_COMBAT:
            return ignoreInCombat;
        case SPELL_FAILED_NOT_MOUNTED:
            return ignoreMount;
        default:
            return false;
    }
}

bool PlayerbotAI::CanCastSpell(uint32 spellid, GameObject* goTarget, uint8 effectMask, bool checkHasSpell, bool ignoreRange, bool ignoreInCombat, bool ignoreMount, SpellCastResult* checkResult)
{
    if (!spellid)
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_KNOWN;
        }

        return false;
    }

    Pet* pet = bot->GetPet();
    if (pet && pet->HasSpell(spellid) && pet->IsSpellReady(spellid))
    {
        if (checkResult)
        {
            *checkResult = SPELL_CAST_OK;
        }

        return true;
    }

    if (bot->hasUnitState(UNIT_STAT_CAN_NOT_REACT_OR_LOST_CONTROL))
    {
        // Spells that can be casted while out of control
        const std::list<uint32> ignoreOutOfControllSpells = { 642, 1020, 1499, 1953, 5579, 7744, 11958, 12328, 13795, 13809, 13813, 14302, 14303, 14304, 14305, 14310, 14311, 14316, 14317, 18499, 23273, 23274, 23276, 23277, 27023, 27025, 34600, 49055, 49056, 49066, 49067 };
        if (std::find(ignoreOutOfControllSpells.begin(), ignoreOutOfControllSpells.end(), spellid) == ignoreOutOfControllSpells.end())
        {
            if (checkResult)
            {
                *checkResult = SPELL_FAILED_NOT_IN_CONTROL;
            }

            return false;
        }
    }

    if (checkHasSpell && !HasSpell(spellid))
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_KNOWN;
        }

        return false;
    }

    if (!bot->IsSpellReady(spellid))
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_READY;
        }

        return false;
    }

    SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellid);
    if (!spellInfo)
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_KNOWN;
        }

        return false;
    }

    bool damage = false;
    for (int32 i = EFFECT_INDEX_0; i <= EFFECT_INDEX_2; i++)
    {
        if (spellInfo->Effect[(SpellEffectIndex)i] == SPELL_EFFECT_SCHOOL_DAMAGE)
        {
            damage = true;
            break;
        }
    }

    if (sServerFacade.GetDistance2d(bot, goTarget) > sPlayerbotAIConfig.sightDistance)
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_OUT_OF_RANGE;
        }

        return false;
    }

    //ObjectGuid oldSel = bot->GetSelectionGuid();
    if (!ai::IsInParallelBotSense())
        bot->SetSelectionGuid(goTarget->GetObjectGuid());
    Spell* spell = new Spell(bot, spellInfo, false);

    spell->m_targets.setGOTarget(goTarget);
    spell->SetCastItem(aiObjectContext->GetValue<Item*>("item for spell", spellid)->Get());
    spell->m_targets.setItemTarget(spell->GetCastItem());

    SpellCastResult result = spell->CheckCast(true);
    delete spell;
    //if (oldSel)
    //    bot->SetSelectionGuid(oldSel);

    if (checkResult)
    {
        *checkResult = result;
    }

    switch (result)
    {
        case SPELL_FAILED_NOT_INFRONT:
        case SPELL_FAILED_NOT_STANDING:
        case SPELL_FAILED_UNIT_NOT_INFRONT:
        case SPELL_FAILED_MOVING:
        case SPELL_FAILED_TRY_AGAIN:
        case SPELL_CAST_OK:
            return true;
        case SPELL_FAILED_OUT_OF_RANGE:
            return ignoreRange;
        case SPELL_FAILED_AFFECTING_COMBAT:
            return ignoreInCombat;
        case SPELL_FAILED_NOT_MOUNTED:
            return ignoreMount;
        default:
            return false;
    }
}

bool PlayerbotAI::CanCastSpell(uint32 spellid, float x, float y, float z, uint8 effectMask, bool checkHasSpell, Item* itemTarget, bool ignoreRange, bool ignoreInCombat, bool ignoreMount, SpellCastResult* checkResult)
{
    if (!spellid)
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_KNOWN;
        }

        return false;
    }

    Pet* pet = bot->GetPet();
    if (pet && pet->HasSpell(spellid) && pet->IsSpellReady(spellid))
    {
        if (checkResult)
        {
            *checkResult = SPELL_CAST_OK;
        }

        return true;
    }

    if (bot->hasUnitState(UNIT_STAT_CAN_NOT_REACT_OR_LOST_CONTROL))
    {
        // Spells that can be casted while out of control
        const std::list<uint32> ignoreOutOfControllSpells = { 642, 1020, 1499, 1953, 5579, 7744, 11958, 12328, 13795, 13809, 13813, 14302, 14303, 14304, 14305, 14310, 14311, 14316, 14317, 18499, 23273, 23274, 23276, 23277, 27023, 27025, 34600, 49055, 49056, 49066, 49067 };
        if (std::find(ignoreOutOfControllSpells.begin(), ignoreOutOfControllSpells.end(), spellid) == ignoreOutOfControllSpells.end())
        {
            if (checkResult)
            {
                *checkResult = SPELL_FAILED_NOT_IN_CONTROL;
            }

            return false;
        }
    }

    if (checkHasSpell && !HasSpell(spellid))
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_KNOWN;
        }

        return false;
    }

    SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellid);
    if (!spellInfo)
    {
        if (checkResult)
        {
            *checkResult = SPELL_FAILED_NOT_KNOWN;
        }

        return false;
    }

    if (!itemTarget)
    {
        if (sqrt(bot->GetDistance(x,y,z)) > sPlayerbotAIConfig.sightDistance)
        {
            if (checkResult)
            {
                *checkResult = SPELL_FAILED_OUT_OF_RANGE;
            }

            return false;
        }
    }

    Spell* spell = new Spell(bot, spellInfo, false);

    spell->m_targets.setDestination(x, y, z);
    spell->SetCastItem(itemTarget ? itemTarget : aiObjectContext->GetValue<Item*>("item for spell", spellid)->Get());
    spell->m_targets.setItemTarget(spell->GetCastItem());

    SpellCastResult result = spell->CheckCast(true);
    delete spell;

    if (checkResult)
    {
        *checkResult = result;
    }

    switch (result)
    {
        case SPELL_FAILED_NOT_INFRONT:
        case SPELL_FAILED_NOT_STANDING:
        case SPELL_FAILED_UNIT_NOT_INFRONT:
        case SPELL_FAILED_MOVING:
        case SPELL_FAILED_TRY_AGAIN:
        case SPELL_CAST_OK:
            return true;
        case SPELL_FAILED_OUT_OF_RANGE:
            return ignoreRange;
        case SPELL_FAILED_AFFECTING_COMBAT:
            return ignoreInCombat;
        case SPELL_FAILED_NOT_MOUNTED:
            return ignoreMount;
        default:
            return false;
    }
}

uint8 PlayerbotAI::GetHealthPercent(const Unit& target) const
{
   return (static_cast<float>(target.GetHealth()) / target.GetMaxHealth()) * 100;
}

uint8 PlayerbotAI::GetHealthPercent() const
{
   return GetHealthPercent(*bot);
}

uint8 PlayerbotAI::GetManaPercent(const Unit& target) const
{
   return target.GetPowerPercent();
}

uint8 PlayerbotAI::GetManaPercent() const
{
   return GetManaPercent(*bot);
}

bool PlayerbotAI::CastSpell(std::string name, Unit* target, Item* itemTarget, bool waitForSpell, uint32* outSpellDuration)
{
    bool result = CastSpell(aiObjectContext->GetValue<uint32>("spell id", name)->Get(), target, itemTarget, waitForSpell, outSpellDuration);
    if (result)
    {
        aiObjectContext->GetValue<time_t>("last spell cast time", name)->Set(time(0));
    }

    return result;
}

bool PlayerbotAI::CastSpell(uint32 spellId, Unit* target, Item* itemTarget, bool waitForSpell, uint32* outSpellDuration)
{
    if (!spellId)
        return false;

    if (IsPossessingRaidUnit())
        return false;

    if (!target)
        target = bot;

    if (target == bot && IsDrivingVehicle(bot) && IsTeleportSpell(spellId))
    {
        DetachFromVehicle(bot);
        StopMoving();
    }

    Pet* pet = bot->GetPet();
    if (pet && pet->HasSpell(spellId))
    {
        return CastPetSpell(spellId, target);
    }

    aiObjectContext->GetValue<LastMovement&>("last movement")->Get().Set(NULL);
    aiObjectContext->GetValue<time_t>("stay time")->Set(0);

    MotionMaster &mm = *bot->GetMotionMaster();

    if (bot->IsFlying() || bot->IsTaxiFlying())
        return false;

	//bot->clearUnitState(UNIT_STAT_CHASE);
	//bot->clearUnitState(UNIT_STAT_FOLLOW);

	bool failWithDelay = false;
    // Respect native seated-casting permissions for eating and drinking.
    SpellEntry const* sitCheckInfo = sServerFacade.LookupSpellInfo(spellId);
    if (!bot->IsStandState() && !(sitCheckInfo && sitCheckInfo->HasAttribute(SPELL_ATTR_ALLOW_WHILE_SITTING)))
    {
        bot->SetStandState(UNIT_STAND_STATE_STAND);
        failWithDelay = true;
    }

	ObjectGuid oldSel = bot->GetSelectionGuid();
	bot->SetSelectionGuid(target->GetObjectGuid());

    WorldObject* faceTo = target;
    if (!sServerFacade.IsInFront(bot, faceTo, sPlayerbotAIConfig.sightDistance, CAST_ANGLE_IN_FRONT))
    {
        sServerFacade.SetFacingTo(bot, faceTo);
        if (!HasRealPlayerMaster()) failWithDelay = true;
    }

    if (failWithDelay)
    {
        if(waitForSpell)
        {
            SetAIInternalUpdateDelay(sPlayerbotAIConfig.globalCoolDown);
        }

        if(outSpellDuration)
        {
            *outSpellDuration = sPlayerbotAIConfig.globalCoolDown;
        }

        return false;
    }

    const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
    Spell *spell = new Spell(bot, pSpellInfo, false);

    SpellCastTargets targets;
    if ((pSpellInfo->Targets & TARGET_FLAG_ITEM) || spellId == 1804)
    {
        spell->SetCastItem(itemTarget ? itemTarget : aiObjectContext->GetValue<Item*>("item for spell", spellId)->Get());
        targets.setItemTarget(spell->GetCastItem());

        if (bot->GetTradeData())
        {
            bot->GetTradeData()->SetSpell(spellId);
			delete spell;
            return true;
        }
    }
    else if (pSpellInfo->Targets & TARGET_FLAG_DEST_LOCATION)
    {
        WorldLocation aoe = aiObjectContext->GetValue<WorldLocation>("aoe position")->Get();
        if (aoe.coord_x != 0)
            targets.setDestination(aoe.coord_x, aoe.coord_y, aoe.coord_z);
        else if (target && target->GetObjectGuid() != bot->GetObjectGuid())
            targets.setDestination(target->GetPositionX(), target->GetPositionY(), target->GetPositionZ());
    }
    else if (pSpellInfo->Targets & TARGET_FLAG_SOURCE_LOCATION)
    {
        targets.setDestination(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
    }
    else
    {
        targets.setUnitTarget(target);
    }

    if (spellId == 1953) // simulate blink coordinates
    {
        float angle = bot->GetOrientation();
        float distance = 20.0f;
        float fx = bot->GetPositionX() + cos(angle) * distance;
        float fy = bot->GetPositionY() + sin(angle) * distance;
        float fz = bot->GetPositionZ();

        float ox, oy, oz;
        bot->GetPosition(ox, oy, oz);
        bot->UpdateAllowedPositionZ(fx, fy, fz);
        targets.setDestination(fx, fy, fz);
    }

    if (pSpellInfo->Effect[0] == SPELL_EFFECT_OPEN_LOCK ||
        pSpellInfo->Effect[0] == SPELL_EFFECT_SKINNING)
    {
        LootObject loot = *aiObjectContext->GetValue<LootObject>("loot target");
        GameObject* go = GetGameObject(loot.guid);
        if (go && sServerFacade.isSpawned(go))
        {
            targets.setGOTarget(go);
            faceTo = go;
        }
        else
        {
            Unit* creature = GetUnit(loot.guid);
            if (creature)
            {
                targets.setUnitTarget(creature);
                faceTo = creature;
            }
        }
    }

    // Fail the cast if the bot is moving and the spell is a casting/channeled spell
    if (sServerFacade.isMoving(bot) && ((GetSpellCastTime(pSpellInfo, bot, spell) > 0) || (IsChanneledSpell(pSpellInfo) && (GetSpellDuration(pSpellInfo) > 0))))
    {
        // always fail when jumping
        if (IsJumping() || bot->IsFalling())
        {
            spell->cancel();
            return false;
        }

        StopMoving();

        // fail if not with real player to avoid movement glitches
        if (!HasActivePlayerMaster())
        {
            if (waitForSpell)
            {
                SetAIInternalUpdateDelay(sPlayerbotAIConfig.globalCoolDown);
            }

            spell->cancel();
            return false;
        }
    }

    for (uint32 j = 0; j < MAX_EFFECT_INDEX; ++j)
    {
        uint8 slot = 0;
        switch (pSpellInfo->Effect[j])
        {
        case SPELL_EFFECT_SUMMON_OBJECT_SLOT1: slot = 0; break;
        case SPELL_EFFECT_SUMMON_OBJECT_SLOT2: slot = 1; break;
        case SPELL_EFFECT_SUMMON_OBJECT_SLOT3: slot = 2; break;
        case SPELL_EFFECT_SUMMON_OBJECT_SLOT4: slot = 3; break;
        default: continue;
        }

        if (ObjectGuid guid = bot->m_ObjectSlotGuid[slot])
        {
            if (GameObject* obj = bot ? bot->GetMap()->GetGameObject(guid) : nullptr)
            {
                //Object is not mine because I created an object with same guid on different map. 
                //Make object mine, remove it from my list and give it back to the original owner.
                if (obj->GetOwnerGuid() != bot->GetObjectGuid())
                {
                    ObjectGuid ownerGuid = obj->GetOwnerGuid();
                    obj->SetOwnerGuid(bot->GetObjectGuid());
                    obj->SetLootState(GO_JUST_DEACTIVATED);

                    bot->RemoveGameObject(obj, false, pSpellInfo->Id != obj->GetSpellId());
                    bot->m_ObjectSlotGuid[slot].Clear();

                    obj->SetOwnerGuid(ownerGuid);
                }
            }
        }
    }


    SpellCastResult spellSuccess = spell->SpellStart(&targets);

    if (pSpellInfo->Effect[0] == SPELL_EFFECT_OPEN_LOCK ||
        pSpellInfo->Effect[0] == SPELL_EFFECT_SKINNING)
    {
        if (!spell->m_targets.getItemTarget())
        {
            LootObject loot = *aiObjectContext->GetValue<LootObject>("loot target");
            if (!loot.IsLootPossible(bot))
            {
                spell->cancel();
                //delete spell;
                return false;
            }
        }
    }

    if (spellSuccess != SPELL_CAST_OK)
        return false;

    PlayAttackEmote(6);

    if(waitForSpell)
    {
        WaitForSpellCast(spell);
    }

    if(outSpellDuration)
    {
        *outSpellDuration = GetSpellCastDuration(spell);
    }

    if (spell->GetCastTime() || (IsChanneledSpell(pSpellInfo) && GetSpellDuration(pSpellInfo) > 0))
        aiObjectContext->GetValue<LastSpellCast&>("last spell cast")->Get().Set(spellId, target->GetObjectGuid(), time(0));

    if (m_cachedSquad && target && bot && spell->GetCastTime() > 0 && sServerFacade.IsFriendlyTo(bot, target))
    {
        uint32 estHeal = 0;
        for (uint8 i = 0; i < MAX_EFFECT_INDEX; ++i)
        {
            uint32 const eff = pSpellInfo->Effect[i];
            if (eff == SPELL_EFFECT_HEAL)
            {
                int32 const base = pSpellInfo->EffectBasePoints[i] + 1 +
                    (pSpellInfo->EffectDieSides[i] > 1 ? (pSpellInfo->EffectDieSides[i] / 2) : 0);
                if (base > 0)
                {
                    uint32 const done = bot->SpellHealingBonusDone(target, pSpellInfo, SpellEffectIndex(i), base, HEAL);
                    estHeal += target->SpellHealingBonusTaken(bot, pSpellInfo, SpellEffectIndex(i), static_cast<int32>(done), HEAL);
                }
            }
            else if (eff == SPELL_EFFECT_HEAL_MAX_HEALTH)
            {
                estHeal += target->GetMaxHealth();
            }
        }
        if (estHeal > 0)
            m_cachedSquad->RegisterIncomingHeal(bot->GetObjectGuid(), target->GetObjectGuid(), estHeal, spell->GetCastTime());
    }

    aiObjectContext->GetValue<ai::PositionMap&>("position")->Get()["random"].Reset();

    if (oldSel)
        bot->SetSelectionGuid(oldSel);

    if (HasStrategy("debug spell", BotState::BOT_STATE_NON_COMBAT))
    {
        std::ostringstream out;
        out << "Casting " << ChatHelper::formatSpell(pSpellInfo) << " spellid " << pSpellInfo->Id;
        TellPlayerNoFacing(GetMaster() ? GetMaster() : bot, out);
    }

    return true;
}

bool PlayerbotAI::CastSpell(uint32 spellId, GameObject* goTarget, Item* itemTarget, bool waitForSpell, uint32* outSpellDuration)
{
    if (!spellId)
        return false;

    if (IsPossessingRaidUnit())
        return false;

    aiObjectContext->GetValue<LastMovement&>("last movement")->Get().Set(NULL);
    aiObjectContext->GetValue<time_t>("stay time")->Set(0);

    MotionMaster& mm = *bot->GetMotionMaster();

    if (bot->IsFlying() || bot->IsTaxiFlying())
        return false;

    //bot->clearUnitState(UNIT_STAT_CHASE);
    //bot->clearUnitState(UNIT_STAT_FOLLOW);

    bool failWithDelay = false;
    if (!bot->IsStandState())
    {
        bot->SetStandState(UNIT_STAND_STATE_STAND);
        failWithDelay = true;
    }

    WorldObject* faceTo = goTarget;
    if (!sServerFacade.IsInFront(bot, faceTo, sPlayerbotAIConfig.sightDistance, CAST_ANGLE_IN_FRONT))
    {
        sServerFacade.SetFacingTo(bot, faceTo);
        //failWithDelay = true;
    }

    if (failWithDelay)
    {
        if (waitForSpell)
        {
            SetAIInternalUpdateDelay(sPlayerbotAIConfig.globalCoolDown);
        }

        if (outSpellDuration)
        {
            *outSpellDuration = sPlayerbotAIConfig.globalCoolDown;
        }

        return false;
    }

    const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
    Spell* spell = new Spell(bot, pSpellInfo, false);

    SpellCastTargets targets;
    if (pSpellInfo->Targets & TARGET_FLAG_DEST_LOCATION)
    {
        WorldLocation aoe = aiObjectContext->GetValue<WorldLocation>("aoe position")->Get();
        if (aoe.coord_x != 0)
            targets.setDestination(aoe.coord_x, aoe.coord_y, aoe.coord_z);
        else if (goTarget && goTarget->GetObjectGuid() != bot->GetObjectGuid())
            targets.setDestination(goTarget->GetPositionX(), goTarget->GetPositionY(), goTarget->GetPositionZ());
    }
    else if (pSpellInfo->Targets & TARGET_FLAG_SOURCE_LOCATION)
    {
        targets.setDestination(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
    }

    targets.setGOTarget(goTarget);
    spell->SetCastItem(itemTarget ? itemTarget : aiObjectContext->GetValue<Item*>("item for spell", spellId)->Get());
    targets.setItemTarget(spell->GetCastItem());

    if (goTarget->GetGoType() == GAMEOBJECT_TYPE_CHEST)
    {
        auto context = GetAiObjectContext();
        AI_VALUE(LootObjectStack*, "available loot")->Add(goTarget->GetObjectGuid());
    }

    if (spellId == 1953) // simulate blink coordinates
    {
        float angle = bot->GetOrientation();
        float distance = 20.0f;
        float fx = bot->GetPositionX() + cos(angle) * distance;
        float fy = bot->GetPositionY() + sin(angle) * distance;
        float fz = bot->GetPositionZ();

        float ox, oy, oz;
        bot->GetPosition(ox, oy, oz);
        bot->UpdateAllowedPositionZ(fx, fy, fz);
        targets.setDestination(fx, fy, fz);
    }

    // Fail the cast if the bot is moving and the spell is a casting/channeled spell
    if (sServerFacade.isMoving(bot) && ((GetSpellCastTime(pSpellInfo, bot, spell) > 0) || (IsChanneledSpell(pSpellInfo) && (GetSpellDuration(pSpellInfo) > 0))))
    {
        // always fail when jumping
        if (IsJumping() || bot->IsFalling())
        {
            spell->cancel();
            return false;
        }

        StopMoving();

        // fail if not with real player to avoid movement glitches
        if (!HasActivePlayerMaster())
        {
            if (waitForSpell)
            {
                SetAIInternalUpdateDelay(sPlayerbotAIConfig.globalCoolDown);
            }

            spell->cancel();
            return false;
        }
    }

    SpellCastResult spellSuccess = spell->SpellStart(&targets);
    if (spellSuccess != SPELL_CAST_OK)
        return false;

    PlayAttackEmote(6);

    if (waitForSpell)
    {
        WaitForSpellCast(spell);
    }

    if (outSpellDuration)
    {
        *outSpellDuration = GetSpellCastDuration(spell);
    }

    if (spell->GetCastTime() || (IsChanneledSpell(pSpellInfo) && GetSpellDuration(pSpellInfo) > 0))
        aiObjectContext->GetValue<LastSpellCast&>("last spell cast")->Get().Set(spellId, goTarget->GetObjectGuid(), time(0));

    aiObjectContext->GetValue<ai::PositionMap&>("position")->Get()["random"].Reset();

    if (HasStrategy("debug spell", BotState::BOT_STATE_NON_COMBAT))
    {
        std::ostringstream out;
        out << "Casting " << ChatHelper::formatSpell(pSpellInfo) << " spellid " << pSpellInfo->Id;
        TellPlayerNoFacing(GetMaster() ? GetMaster() : bot, out);
    }

    return true;
}

bool PlayerbotAI::CastSpell(uint32 spellId, float x, float y, float z, Item* itemTarget, bool waitForSpell, uint32* outSpellDuration)
{
    if (!spellId)
        return false;

    if (IsPossessingRaidUnit())
        return false;

    Pet* pet = bot->GetPet();
    if (pet && pet->HasSpell(spellId))
    {
        return CastPetSpell(spellId, nullptr);
    }

    aiObjectContext->GetValue<LastMovement&>("last movement")->Get().Set(NULL);
    aiObjectContext->GetValue<time_t>("stay time")->Set(0);

    MotionMaster& mm = *bot->GetMotionMaster();

    if (bot->IsFlying() || bot->IsTaxiFlying())
        return false;

    bot->clearUnitState(UNIT_STAT_CHASE);
    bot->clearUnitState(UNIT_STAT_FOLLOW);

    bool failWithDelay = false;
    if (!bot->IsStandState())
    {
        bot->SetStandState(UNIT_STAND_STATE_STAND);
        failWithDelay = true;
    }

    ObjectGuid oldSel = bot->GetSelectionGuid();

    if (!sServerFacade.isMoving(bot)) sServerFacade.SetFacingTo(bot, bot->GetAngleAt(bot->GetPositionX(), bot->GetPositionY(), x, y));

    if (failWithDelay)
    {
        if (waitForSpell)
        {
            SetAIInternalUpdateDelay(sPlayerbotAIConfig.globalCoolDown);
        }

        if (outSpellDuration)
        {
            *outSpellDuration = sPlayerbotAIConfig.globalCoolDown;
        }

        return false;
    }

    const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
    Spell* spell = new Spell(bot, pSpellInfo, false);

    SpellCastTargets targets;
    if ((pSpellInfo->Targets & TARGET_FLAG_ITEM) || spellId == 1804)
    {
        spell->SetCastItem(itemTarget ? itemTarget : aiObjectContext->GetValue<Item*>("item for spell", spellId)->Get());
        targets.setItemTarget(spell->GetCastItem());

        if (bot->GetTradeData())
        {
            bot->GetTradeData()->SetSpell(spellId);
            delete spell;
            return true;
        }
    }
    else if (pSpellInfo->Targets & TARGET_FLAG_DEST_LOCATION)
    {
        WorldLocation aoe = aiObjectContext->GetValue<WorldLocation>("aoe position")->Get();
        targets.setDestination(x, y, z);
    }
    else if (pSpellInfo->Targets & TARGET_FLAG_SOURCE_LOCATION)
    {
        targets.setDestination(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
    }
    else
    {
        return false;
    }

    if (pSpellInfo->Effect[0] == SPELL_EFFECT_OPEN_LOCK ||
        pSpellInfo->Effect[0] == SPELL_EFFECT_SKINNING)
    {
        return false;
    }

    // Fail the cast if the bot is moving and the spell is a casting/channeled spell
    if (sServerFacade.isMoving(bot) && ((GetSpellCastTime(pSpellInfo, bot, spell) > 0) || (IsChanneledSpell(pSpellInfo) && (GetSpellDuration(pSpellInfo) > 0))))
    {
        // always fail when jumping
        if (IsJumping() || bot->IsFalling())
        {
            spell->cancel();
            return false;
        }

        StopMoving();

        // fail if not with real player to avoid movement glitches
        if (!HasActivePlayerMaster())
        {
            if (waitForSpell)
            {
                SetAIInternalUpdateDelay(sPlayerbotAIConfig.globalCoolDown);
            }

            spell->cancel();
            return false;
        }
    }

    spell->SpellStart(&targets);

    if (pSpellInfo->Effect[0] == SPELL_EFFECT_OPEN_LOCK ||
        pSpellInfo->Effect[0] == SPELL_EFFECT_SKINNING)
    {
        if (!spell->m_targets.getItemTarget())
        {
            LootObject loot = *aiObjectContext->GetValue<LootObject>("loot target");
            if (!loot.IsLootPossible(bot))
            {
                spell->cancel();
                //delete spell;
                return false;
            }
        }
    }

    if (waitForSpell)
    {
        WaitForSpellCast(spell);
    }

    if (outSpellDuration)
    {
        *outSpellDuration = GetSpellCastDuration(spell);
    }

    aiObjectContext->GetValue<LastSpellCast&>("last spell cast")->Get().Set(spellId, bot->GetObjectGuid(), time(0));
    aiObjectContext->GetValue<ai::PositionMap&>("position")->Get()["random"].Reset();

    if (oldSel)
        bot->SetSelectionGuid(oldSel);

    if (HasStrategy("debug spell", BotState::BOT_STATE_NON_COMBAT))
    {
        std::ostringstream out;
        out << "Casting " << ChatHelper::formatSpell(pSpellInfo) << " spellid " << pSpellInfo->Id;
        TellPlayerNoFacing(GetMaster() ? GetMaster() : bot, out);
    }

    return true;
}

bool PlayerbotAI::CastPetSpell(uint32 spellId, Unit* target)
{
    Pet* pet = bot->GetPet();
    if (pet && spellId && pet->HasSpell(spellId))
    {
        auto IsAutocastActive = [&pet, &spellId]() -> bool
        {
            for (AutoSpellList::iterator i = pet->m_autospells.begin(); i != pet->m_autospells.end(); ++i)
            {
                if (*i == spellId)
                {
                    return true;
                }
            }

            return false;
        };

        // Send pet spell action packet
        uint8 flag = ACT_PASSIVE;
        if (IsAutocastable(spellId))
        {
            flag = IsAutocastActive() ? ACT_ENABLED : ACT_DISABLED;
        }

        uint32 command = (flag << 24) | spellId;

        WorldPacket data(CMSG_PET_ACTION);
        data << pet->GetObjectGuid();
        data << command;
        data << (target ? target->GetObjectGuid() : ObjectGuid());
        bot->GetSession()->HandlePetAction(data);
        return true;
    }

    return false;
}

bool PlayerbotAI::CanCastVehicleSpell(uint32 spellId, Unit* target)
{
    return false;
}

bool PlayerbotAI::CastVehicleSpell(uint32 spellId, Unit* target, float projectileSpeed, bool needTurn)
{
    return false;
}

bool PlayerbotAI::IsInVehicle(bool canControl, bool canCast, bool canAttack, bool canTurn, bool fixed, std::string vehicleName)
{
    return false;
}

void PlayerbotAI::WaitForSpellCast(Spell *spell)
{
    SetAIInternalUpdateDelay(GetSpellCastDuration(spell));
}

bool PlayerbotAI::IsPossessingRaidUnit() const
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !bot)
        return false;

    Spell* chanSpell = bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    if (chanSpell && chanSpell->m_spellInfo &&
        (chanSpell->m_spellInfo->Id == 19832 || chanSpell->m_spellInfo->Id == 10912))
        return true;

    if (Unit* charm = bot->GetCharm())
    {
        if (charm->IsAlive())
        {
            uint32 const entry = charm->GetEntry();
            if (entry == 12435 || entry == 16506 || entry == 16803)
                return true;
        }
    }

    return false;
}

void PlayerbotAI::InterruptSpell(bool withMeleeAndAuto)
{
    if (IsPossessingRaidUnit())
        return;

    if (m_cachedSquad && bot)
        m_cachedSquad->ClearIncomingHealFrom(bot->GetObjectGuid());

    for (int type = CURRENT_MELEE_SPELL; type < CURRENT_CHANNELED_SPELL; type++)
    {
        if (!withMeleeAndAuto)
        {
            if (type == CURRENT_MELEE_SPELL || type == CURRENT_AUTOREPEAT_SPELL)
                continue;
        }
        Spell* currentSpell = bot->GetCurrentSpell((CurrentSpellTypes)type);
        if (currentSpell && currentSpell->CanBeInterrupted())
        {
            bot->InterruptSpell((CurrentSpellTypes)type);
            SpellInterrupted(currentSpell->m_spellInfo->Id);
        }
    }
}

bool PlayerbotAI::RemoveAura(const std::string& name)
{
    const Aura* aura = GetAura(name, bot);
    if (aura)
    {
        const uint32 spellId = aura->GetSpellProto()->Id;
        if (spellId > 0)
        {
            bot->RemoveAurasDueToSpell(spellId);
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::IsInterruptableSpellCasting(Unit* target, std::string spell)
{
	uint32 spellid = aiObjectContext->GetValue<uint32>("spell id", spell)->Get();
	if (!spellid || !target->IsNonMeleeSpellCasted(true) || !target->IsInterruptible())
		return false;

	SpellEntry const *spellInfo = sServerFacade.LookupSpellInfo(spellid);
	if (!spellInfo)
		return false;

	for (uint8 i = EFFECT_INDEX_0; i <= EFFECT_INDEX_2; i++)
    {
        if (target->IsImmuneToSpell(spellInfo, false, (1 << SpellEffectIndex(i)), bot) || target->IsImmuneToSpellEffect(spellInfo, SpellEffectIndex(i), false))
            return false;
	}
    for (uint8 i = EFFECT_INDEX_0; i <= EFFECT_INDEX_2; i++)
    {
        if (spellInfo->Effect[i] == SPELL_EFFECT_INTERRUPT_CAST)
            return true;

        if ((spellInfo->Effect[i] == SPELL_EFFECT_APPLY_AURA) && (spellInfo->EffectApplyAuraName[i] == SPELL_AURA_MOD_SILENCE || spellInfo->EffectApplyAuraName[i] == SPELL_AURA_MOD_STUN))
            return true;
    }

	return false;
}

bool PlayerbotAI::HasAuraToDispel(Unit* target, uint32 dispelType)
{
    bool isFriend = sServerFacade.IsFriendlyTo(bot, target);
	for (uint32 type = SPELL_AURA_NONE; type < TOTAL_AURAS; ++type)
	{
		Unit::AuraList const& auras = target->GetAurasByType((AuraType)type);
		for (Unit::AuraList::const_iterator itr = auras.begin(); itr != auras.end(); ++itr)
		{
			const Aura* aura = *itr;
			const SpellEntry* entry = aura->GetSpellProto();
			uint32 spellId = entry->Id;

			bool isPositiveSpell = IsPositiveSpell(spellId);
            bool isPositiveAuraEffect = IsPositiveAuraEffect(entry, aura->GetEffIndex());
			if ((isPositiveSpell || isPositiveAuraEffect) && isFriend)
				continue;

			if (!isPositiveSpell && !isFriend)
				continue;

			if (sPlayerbotAIConfig.dispelAuraDuration && aura->GetAuraDuration() && aura->GetAuraDuration() < (int32)sPlayerbotAIConfig.dispelAuraDuration)
			    continue;

			if (sPlayerbotAIConfig.classicRaidMechanics)
			{
			    // Never dispel Delusions of Jin'do (24306) or Hakkar Poisonous Blood (24321).
			    if (spellId == 24306 || spellId == 24321)
			        continue;

			    // Princess Huhuran Wyvern Sting (26180): restrict cleanse strictly to active Tanks.
			    if (spellId == 26180)
			    {
			        Player* targetPlayer = dynamic_cast<Player*>(target);
			        bool isTankTarget = targetPlayer && PlayerbotAI::IsTank(targetPlayer);
			        if (!isTankTarget)
			        {
			            for (Unit* attacker : target->getAttackers())
			            {
			                if (attacker && attacker->GetEntry() == 15509 && attacker->GetVictim() == target)
			                {
			                    isTankTarget = true;
			                    break;
			                }
			            }
			        }
			        if (!isTankTarget)
			            continue;
			    }

			    // Grobbulus Mutating Injection (28169): block cleanse until target is >= 22y from Grobbulus and >= 12y from non-tank allies.
			    if (spellId == 28169 && target->IsInWorld())
			    {
			        bool tooClose = false;
			        std::list<Unit*> grobbulusList;
			        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(target, 15931, 25.0f);
			        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(grobbulusList, u_check);
			        Cell::VisitAllObjects(target, searcher, 25.0f, ai::IsInParallelBotSense());
			        for (Unit* u : grobbulusList)
			        {
			            if (u && u->IsAlive() && target->GetDistance(u) < 22.0f)
			            {
			                tooClose = true;
			                break;
			            }
			        }

			        if (!tooClose)
			        {
			            if (Group* group = bot->GetGroup())
			            {
			                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
			                {
			                    Player* member = ref->getSource();
			                    if (!member || member == target || !member->IsInWorld() || member->GetMap() != target->GetMap())
			                        continue;
			                    if (!sServerFacade.IsAlive(member) || PlayerbotAI::IsTank(member))
			                        continue;
			                    if (target->GetDistance(member) < 12.0f)
			                    {
			                        tooClose = true;
			                        break;
			                    }
			                }
			            }
			        }

			        if (tooClose)
			            continue;
			    }
			}

			if (canDispel(entry, dispelType))
				return true;
		}
	}
	return false;
}

#ifndef WIN32
inline int strcmpi(const char* s1, const char* s2)
{
    for (; *s1 && *s2 && (toupper(*s1) == toupper(*s2)); ++s1, ++s2);
    return *s1 - *s2;
}
#endif

bool PlayerbotAI::canDispel(const SpellEntry* entry, uint32 dispelType)
{
    if (entry->Dispel != dispelType)
        return false;

    if (sPlayerbotAIConfig.classicRaidMechanics && (entry->Id == 24306 || entry->Id == 24321))
        return false;

    return !entry->SpellName[0] ||
        (strcmpi((const char*)entry->SpellName[0], "demon skin") &&
        strcmpi((const char*)entry->SpellName[0], "mage armor") &&
        strcmpi((const char*)entry->SpellName[0], "frost armor") &&
        strcmpi((const char*)entry->SpellName[0], "wavering will") &&
        strcmpi((const char*)entry->SpellName[0], "chilled") &&
        strcmpi((const char*)entry->SpellName[0], "mana tap") &&
        strcmpi((const char*)entry->SpellName[0], "ice armor"));
}

bool PlayerbotAI::IsHealSpell(const SpellEntry* spell)
{
    // Holy Light/Flash of Light
    if (spell->SpellFamilyName == SPELLFAMILY_PALADIN)
    {
        if (spell->SpellIconID == 70 ||
            spell->SpellIconID == 242)
            return true;
    }

    for (uint8 i = 0; i < MAX_EFFECT_INDEX; ++i)
    {
        switch (spell->Effect[i])
        {
            case SPELL_EFFECT_HEAL:
            case SPELL_EFFECT_HEAL_MAX_HEALTH:
                return true;
            case SPELL_EFFECT_APPLY_AURA:
            case SPELL_EFFECT_APPLY_AREA_AURA_FRIEND:
            case SPELL_EFFECT_APPLY_AREA_AURA_PARTY:
            case SPELL_EFFECT_APPLY_AREA_AURA_PET:
            {
                switch (spell->EffectApplyAuraName[i])
                {
                    case SPELL_AURA_PERIODIC_HEAL:
                        return true;
                }
                break;
            }
        }
    }
    return false;
}

bool PlayerbotAI::IsMiningNode(const GameObject* go)
{
    if (go)
    {
        const GameObjectInfo* goInfo = go->GetGOInfo();
        if (goInfo)
        {
            const LockEntry* lockInfo = sLockStore.LookupEntry(goInfo->GetLockId());
            if (lockInfo)
            {
                for (int i = 0; i < 8; ++i)
                {
                    if (lockInfo->Type[i] == LOCK_KEY_SKILL)
                    {
                        const uint32 skillId = SkillByLockType(LockType(lockInfo->Index[i]));
                        if (skillId == SKILL_MINING)
                        {
                            return true;
                        }
                    }
                }
            }
        }
    }

    return false;
}

bool PlayerbotAI::IsHerb(const GameObject* go)
{
    if (go)
    {
        const GameObjectInfo* goInfo = go->GetGOInfo();
        if (goInfo)
        {
            const LockEntry* lockInfo = sLockStore.LookupEntry(goInfo->GetLockId());
            if (lockInfo)
            {
                for (int i = 0; i < 8; ++i)
                {
                    if (lockInfo->Type[i] == LOCK_KEY_SKILL)
                    {
                        const uint32 skillId = SkillByLockType(LockType(lockInfo->Index[i]));
                        if (skillId == SKILL_HERBALISM)
                        {
                            return true;
                        }
                    }
                }
            }
        }
    }

    return false;
}

bool PlayerbotAI::IsTradeCraftSpell(uint32 spellId)
{
    const SpellEntry* spellEntry = sSpellTemplate.LookupEntry<SpellEntry>(spellId);
    if (!spellEntry)
        return false;

    bool isCraftOrEnchant = false;
    for (uint8 i = 0; i < MAX_EFFECT_INDEX; ++i)
    {
        if (spellEntry->Effect[i] == SPELL_EFFECT_CREATE_ITEM || spellEntry->Effect[i] == SPELL_EFFECT_ENCHANT_ITEM)
        {
            isCraftOrEnchant = true;
            break;
        }
    }

    if (!isCraftOrEnchant)
        return false;

    SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(spellId);
    for (SkillLineAbilityMap::const_iterator itr = bounds.first; itr != bounds.second; ++itr)
    {
        switch (itr->second->skillId)
        {
            case SKILL_BLACKSMITHING:
            case SKILL_LEATHERWORKING:
            case SKILL_ALCHEMY:
            case SKILL_TAILORING:
            case SKILL_ENGINEERING:
            case SKILL_ENCHANTING:
            case SKILL_MINING:
            case SKILL_COOKING:
            case SKILL_FIRST_AID:
                return true;
            default:
                break;
        }
    }

    return false;
}

bool PlayerbotAI::HasFreeCraftingCheat() const
{
    return HasCheat(BotCheatMask::item) && sPlayerbotAIConfig.cheatFreeCrafting;
}

namespace
{
    bool IsRoguePoisonSpell(uint32 spellId)
    {
        SkillLineAbilityMapBounds bounds = sSpellMgr.GetSkillLineAbilityMapBoundsBySpellId(spellId);
        for (SkillLineAbilityMap::const_iterator itr = bounds.first; itr != bounds.second; ++itr)
        {
            if (itr->second && itr->second->skillId == SKILL_POISONS)
                return true;
        }
        return false;
    }

    bool IsVanillaRoguePoisonItem(uint32 itemId)
    {
        switch (itemId)
        {
            // Instant Poison I-VI
            case 6947: case 6949: case 6950: case 8926: case 8927: case 8928:
            // Deadly Poison I-V
            case 2892: case 2893: case 8984: case 8985: case 20844:
            // Crippling Poison I-II
            case 3775: case 3776:
            // Mind-numbing Poison I-III
            case 5237: case 6951: case 9186:
            // Wound Poison I-IV
            case 10918: case 10920: case 10921: case 10922:
                return true;
            default:
                return false;
        }
    }
}

uint32 PlayerbotAI::GetEquippedAmmoCount() const
{
    if (!bot)
        return 0;

    Item const* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
    if (!ranged)
        return 0;

    ItemPrototype const* rProto = ranged->GetProto();
    if (!rProto)
        return 0;

    if (rProto->SubClass == ITEM_SUBCLASS_WEAPON_THROWN && bot->getClass() != CLASS_HUNTER)
    {
        uint32 total = ranged->GetCount();
        uint32 const entry = rProto->ItemId;
        for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        {
            if (Item const* it = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                if (it->GetEntry() == entry)
                    total += it->GetCount();
        }
        for (uint8 bagSlot = INVENTORY_SLOT_BAG_START; bagSlot < INVENTORY_SLOT_BAG_END; ++bagSlot)
        {
            if (Bag const* bag = dynamic_cast<Bag const*>(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bagSlot)))
            {
                uint32 const sz = bag->GetBagSize();
                for (uint8 s = 0; s < sz; ++s)
                {
                    if (Item const* it = bag->GetItemByPos(s))
                        if (it->GetEntry() == entry)
                            total += it->GetCount();
                }
            }
        }
        return total;
    }

    uint32 reqAmmoSubClass = 0;
    if (rProto->SubClass == ITEM_SUBCLASS_WEAPON_BOW || rProto->SubClass == ITEM_SUBCLASS_WEAPON_CROSSBOW)
        reqAmmoSubClass = ITEM_SUBCLASS_ARROW;
    else if (rProto->SubClass == ITEM_SUBCLASS_WEAPON_GUN)
        reqAmmoSubClass = ITEM_SUBCLASS_BULLET;
    else
        return 0;

    uint32 total = 0;
    uint8 const level = bot->GetLevel();
    auto countAmmo = [&](Item const* it)
    {
        if (!it)
            return;
        ItemPrototype const* p = it->GetProto();
        if (p && p->Class == ITEM_CLASS_PROJECTILE && p->SubClass == reqAmmoSubClass && p->RequiredLevel <= level)
            total += it->GetCount();
    };

    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        countAmmo(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
    for (uint8 bagSlot = INVENTORY_SLOT_BAG_START; bagSlot < INVENTORY_SLOT_BAG_END; ++bagSlot)
    {
        if (Bag const* bag = dynamic_cast<Bag const*>(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bagSlot)))
        {
            uint32 const sz = bag->GetBagSize();
            for (uint8 s = 0; s < sz; ++s)
                countAmmo(bag->GetItemByPos(s));
        }
    }

    return total;
}

bool PlayerbotAI::NeedsAmmoRestock(uint32 threshold) const
{
    if (sPlayerbotAIConfig.cheatFreeAmmo || !bot || HasRealPlayerMaster())
        return false;

    uint8 const cls = bot->getClass();
    if (cls != CLASS_HUNTER && cls != CLASS_WARRIOR && cls != CLASS_ROGUE)
        return false;

    Item const* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
    if (!ranged || !ranged->GetProto())
        return false;

    uint32 const sub = ranged->GetProto()->SubClass;
    if (cls == CLASS_HUNTER)
    {
        if (sub != ITEM_SUBCLASS_WEAPON_BOW && sub != ITEM_SUBCLASS_WEAPON_CROSSBOW && sub != ITEM_SUBCLASS_WEAPON_GUN)
            return false;
        return GetEquippedAmmoCount() < threshold;
    }

    if (sub != ITEM_SUBCLASS_WEAPON_BOW && sub != ITEM_SUBCLASS_WEAPON_CROSSBOW &&
        sub != ITEM_SUBCLASS_WEAPON_GUN && sub != ITEM_SUBCLASS_WEAPON_THROWN)
        return false;

    uint32 const pullThreshold = std::min<uint32>(threshold, 40u);
    return GetEquippedAmmoCount() < pullThreshold;
}

bool PlayerbotAI::IsAmmoReadyForGroup(uint32 minAmmo) const
{
    if (sPlayerbotAIConfig.cheatFreeAmmo || !bot || bot->getClass() != CLASS_HUNTER)
        return true;

    Item const* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
    if (!ranged || !ranged->GetProto())
        return true;

    uint32 const sub = ranged->GetProto()->SubClass;
    if (sub != ITEM_SUBCLASS_WEAPON_BOW && sub != ITEM_SUBCLASS_WEAPON_CROSSBOW && sub != ITEM_SUBCLASS_WEAPON_GUN)
        return true;

    return GetEquippedAmmoCount() >= minAmmo;
}

bool PlayerbotAI::NeedsFoodOrWaterRestock() const
{
    if (sPlayerbotAIConfig.cheatFreeFoodAndWater || !bot || HasRealPlayerMaster())
        return false;

    uint8 const cls   = bot->getClass();
    uint8 const level = bot->GetLevel();
    // Mages conjure their own food/water.
    bool const needsFood  = !(cls == CLASS_MAGE && level >= 6);
    bool const needsWater = (cls != CLASS_WARRIOR && cls != CLASS_ROGUE && !(cls == CLASS_MAGE && level >= 4));
    Pet const* pet = (cls == CLASS_HUNTER) ? bot->GetPet() : nullptr;
    bool const needsPetFood = (pet != nullptr);

    if (!needsFood && !needsWater && !needsPetFood)
        return false;

    uint32 foodCount = 0;
    uint32 waterCount = 0;
    uint32 petFoodCount = 0;

    auto inspectItem = [&](Item const* it)
    {
        if (!it || it->GetCount() == 0)
            return;
        ItemPrototype const* p = it->GetProto();
        if (!p || p->RequiredLevel > level)
            return;

        if (needsPetFood && p->FoodType != 0 && pet->HaveInDiet(p))
            petFoodCount += it->GetCount();

        if (p->Class != ITEM_CLASS_CONSUMABLE)
            return;

        uint32 const spId = p->Spells[0].SpellId;
        if (!spId)
            return;
        SpellEntry const* sp = sSpellTemplate.LookupEntry<SpellEntry>(spId);
        if (!sp)
            return;

        bool isDrink = (sp->Category == 59);
        bool isFood  = (sp->Category == 11);
        if (!isDrink && !isFood)
        {
            for (uint8 i = 0; i < MAX_EFFECT_INDEX; ++i)
            {
                if (sp->Effect[i] == SPELL_EFFECT_APPLY_AURA)
                {
                    if (sp->EffectApplyAuraName[i] == SPELL_AURA_MOD_POWER_REGEN)
                        isDrink = true;
                    else if (sp->EffectApplyAuraName[i] == SPELL_AURA_MOD_REGEN)
                        isFood = true;
                }
            }
        }

        if (isDrink)
            waterCount += it->GetCount();
        else if (isFood)
            foodCount += it->GetCount();
    };

    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        inspectItem(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
    for (uint8 bagSlot = INVENTORY_SLOT_BAG_START; bagSlot < INVENTORY_SLOT_BAG_END; ++bagSlot)
    {
        if (Bag const* bag = dynamic_cast<Bag const*>(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bagSlot)))
        {
            uint32 const sz = bag->GetBagSize();
            for (uint8 s = 0; s < sz; ++s)
                inspectItem(bag->GetItemByPos(s));
        }
    }

    if (needsFood && foodCount < 5u)
        return true;
    if (needsWater && waterCount < 5u)
        return true;
    if (needsPetFood && petFoodCount < 3u)
        return true;
    return false;
}

bool PlayerbotAI::NeedsPoisonRestock() const
{
    if (sPlayerbotAIConfig.cheatFreePoisons || !bot || HasRealPlayerMaster())
        return false;

    if (bot->getClass() != CLASS_ROGUE || bot->GetLevel() < 20)
        return false;

    uint32 poisonCount = 0;
    uint8 const level = bot->GetLevel();
    auto inspectItem = [&](Item const* it)
    {
        if (!it || it->GetCount() == 0)
            return;
        ItemPrototype const* p = it->GetProto();
        if (p && p->RequiredLevel <= level && IsVanillaRoguePoisonItem(p->ItemId))
            poisonCount += it->GetCount();
    };

    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        inspectItem(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
    for (uint8 bagSlot = INVENTORY_SLOT_BAG_START; bagSlot < INVENTORY_SLOT_BAG_END; ++bagSlot)
    {
        if (Bag const* bag = dynamic_cast<Bag const*>(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bagSlot)))
        {
            uint32 const sz = bag->GetBagSize();
            for (uint8 s = 0; s < sz; ++s)
                inspectItem(bag->GetItemByPos(s));
        }
    }

    return poisonCount < 4u;
}

bool PlayerbotAI::HasSpellItems(uint32 spellId, const Item* castItem) const
{
    // Note: Returning true causes Spell::IgnoreItemRequirements() to skip BOTH reagent checks
    // and reagent consumption. Only return true when BotCheatMask::item + the matching granular
    // cheatFree* config flag explicitly exempts this spell's reagents/totems.
    if (!HasCheat(BotCheatMask::item))
        return false;

    // Never bypass item requirements for consumables/potions/food/water/oils/stones/poisons cast from an item.
    if (castItem)
        return false;

    const SpellEntry* spellEntry = sSpellTemplate.LookupEntry<SpellEntry>(spellId);
    if (!spellEntry)
        return false;

    // Rogue Poison brewing respects cheatFreePoisons (organic when 0).
    if (IsRoguePoisonSpell(spellId))
        return sPlayerbotAIConfig.cheatFreePoisons;

    // Profession crafting/enchanting respects cheatFreeCrafting (organic when 0).
    if (IsTradeCraftSpell(spellId))
        return sPlayerbotAIConfig.cheatFreeCrafting;

    // Non-craft class spells: exempt Soul Shards (6265) under cheatFreeSoulShards,
    // and vendor class spell reagents / Shaman totems under cheatFreeClassReagents.
    bool hasAnyRequirement = false;
    for (uint32 i = 0; i < MAX_SPELL_REAGENTS; ++i)
    {
        if (spellEntry->Reagent[i] <= 0)
            continue;

        hasAnyRequirement = true;
        uint32 const itemId = static_cast<uint32>(spellEntry->Reagent[i]);
        if (itemId == 6265u)
        {
            if (!sPlayerbotAIConfig.cheatFreeSoulShards)
                return false;
        }
        else
        {
            if (!sPlayerbotAIConfig.cheatFreeClassReagents)
                return false;
        }
    }

    for (uint32 totemId : spellEntry->Totem)
    {
        if (totemId != 0)
        {
            hasAnyRequirement = true;
            if (!sPlayerbotAIConfig.cheatFreeClassReagents)
                return false;
        }
    }

    return hasAnyRequirement;
}

void PlayerbotAI::DurabilityLoss(Item* item, double percent)
{
    if (item)
    {
        const uint32 pCurrDurability = item->GetUInt32Value(ITEM_FIELD_DURABILITY);
        const uint32 pMaxDurability = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
        if (pMaxDurability)
        {
            if (!HasCheat(BotCheatMask::repair))
            {
                // Break item
                uint32 pDurabilityLoss = std::max(uint32(pMaxDurability * percent), 1U);
                bot->DurabilityPointsLoss(item, pDurabilityLoss);
            }
            else if (pCurrDurability < pMaxDurability)
            {
                // Repair if broken
                bot->DurabilityRepair(item->GetPos(), false, 0.0f);
            }
        }
    }
}

bool IsAlliance(uint8 race)
{
    return race == RACE_HUMAN || race == RACE_DWARF || race == RACE_NIGHTELF ||
           race == RACE_GNOME;
}

uint32 PlayerbotAI::GetFixedBotNumber(BotTypeNumber typeNumber, uint32 maxNum, float cyclePerMin, bool ignoreGuid)
{
    static const uint32 activitySeed = std::mt19937(uint8(BotTypeNumber::ACTIVITY_TYPE_NUMBER))();
    uint32 randnum = typeNumber == BotTypeNumber::ACTIVITY_TYPE_NUMBER ? activitySeed : std::mt19937(uint8(typeNumber))();

    if (!ignoreGuid)
        randnum += bot->GetGUIDLow();                              //but fixed number for each bot.

    if (cyclePerMin > 0)
    {
        uint32 cycle = floor(WorldTimer::getMSTime() / (1000));    //Semi-random number adds 1 each second.
        cycle = cycle * cyclePerMin / 60;                          //Cycles cyclePerMin per minute.
        randnum += cycle;                                          //Make the random number cylce.
    }
    randnum = (randnum % (maxNum+1));                              //Loops the randomnumber at maxNum. Bassically removes all the numbers above 99.
    return randnum;                                                //Now we have a number unique for each bot between 0 and maxNum that increases by cyclePerMin.
}

GrouperType PlayerbotAI::GetGrouperType()
{
    AiObjectContext* context = GetAiObjectContext();
    int32 grouperOverride = AI_VALUE2(int32, "manual saved int", "grouper override");

    if (grouperOverride >= 0)
        return GrouperType(grouperOverride);

    uint32 maxGroupType = sPlayerbotAIConfig.randomBotRaidNearby ? 100 : 95;
    uint32 grouperNumber = GetFixedBotNumber(BotTypeNumber::GROUPER_TYPE_NUMBER, maxGroupType, 0);

    //20% solo
    //50% member
    //20% leader
    //10% raider

    if (grouperNumber < 20 && !HasRealPlayerMaster())
        return GrouperType::SOLO;

    uint32 const level = bot->GetLevel();
    uint32 const memberLimit  = (level >= 13) ? 74 : 75;
    uint32 const leader2Limit = (level >= 13) ? 76 : 80;
    uint32 const leader3Limit = (level >= 13) ? 79 : 85;
    uint32 const leader4Limit = (level >= 13) ? 84 : 90;

    if (grouperNumber < memberLimit)
        return GrouperType::MEMBER;
    if (grouperNumber < leader2Limit || level < 3)
        return GrouperType::LEADER_2;
    if (grouperNumber < leader3Limit || level < 5)
        return GrouperType::LEADER_3;
    if (grouperNumber < leader4Limit || level < 7)
        return GrouperType::LEADER_4;
    if (grouperNumber <= 95 || level < 9 || level < 58)
        return GrouperType::LEADER_5;
    if (grouperNumber <= 97)
        return GrouperType::RAIDER_20;
   return GrouperType::RAIDER_MAX;
}

bool PlayerbotAI::IsEligibleRaidLeader()
{
    if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsDead())
        return false;

    if (bot->GetLevel() < DEFAULT_MAX_LEVEL)
        return false;

    if (bot->InBattleGround() || bot->InBattleGroundQueue() || bot->IsBeingTeleported() || bot->IsTaxiFlying() || bot->IsInCombat())
        return false;

    if (HasRealPlayerMaster() || !sRandomPlayerbotMgr.IsRandomBot(bot))
        return false;

    if (!AllowActivity(TRAVEL_ACTIVITY))
        return false;

    if (bot->HasAura(SPELL_ID_PASSIVE_RESURRECTION_SICKNESS))
        return false;

    if (GetGrouperType() == GrouperType::SOLO)
        return false;

    uint32 totalMax = 0;
    uint32 totalCur = 0;
    for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
    {
        Item const* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        if (!item)
            continue;
        uint32 maxDur = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
        if (!maxDur)
            continue;
        totalMax += maxDur;
        totalCur += item->GetUInt32Value(ITEM_FIELD_DURABILITY);
    }
    if (totalMax > 0 && (totalCur * 100u / totalMax) <= 60u)
        return false;

    if (aiObjectContext && aiObjectContext->GetValue<uint8>("bag space")->Get() >= 80)
        return false;

    if (sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot))
        return false;

    if (sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
        return false;

    return true;
}

GuilderType PlayerbotAI::GetGuilderType()
{
    AiObjectContext* context = GetAiObjectContext();
    int32 guilderOverride = AI_VALUE2(int32, "manual saved int", "guilder override");

    if (guilderOverride >= 0)
        return GuilderType(guilderOverride);

    uint32 grouperNumber = GetFixedBotNumber(BotTypeNumber::GUILDER_TYPE_NUMBER, 100, 0);

    if (grouperNumber < 20 && !HasRealPlayerMaster())
        return GuilderType::SOLO;
    if (grouperNumber < 30)
        return GuilderType::TINY;
    if (grouperNumber < 40)
        return GuilderType::SMALL;
    if (grouperNumber < 60)
        return GuilderType::MEDIUM;
    if (grouperNumber < 80)
        return GuilderType::LARGE;

    return GuilderType::MASSIVE;
}

uint32 PlayerbotAI::GetMaxPreferedGuildSize()
{
    uint32 maxSize = (uint8)GetGuilderType();

    if (!bot->GetGuildId()) return maxSize;

    Guild* guild =sGuildMgr.GetGuildById(bot->GetGuildId());

    uint32 maxRank = guild->GetRanksSize();

    MemberSlot* botMember = guild->GetMemberSlot(bot->GetObjectGuid());

    if (!botMember->RankId) return maxSize;

    uint32 memberMod = (botMember->RankId * 20) / maxRank;

    return (maxSize * (100 - memberMod)) / 100;
}

bool PlayerbotAI::HasPlayerNearby(WorldPosition pos, float range)
{
    if (!range)
        range = pos.getVisibilityDistance();

    float sqRange = range * range;
    bool nearPlayer = false;
    for (auto& i : sRandomPlayerbotMgr.GetPlayers())
    {
        Player* player = i.second;
        if (!player->IsGameMaster() || player->isGMVisible())
        {
            if (player->GetMapId() != bot->GetMapId())
                continue;

            if (pos.sqDistance(WorldPosition(player)) < sqRange)
                nearPlayer = true;

            // if player is far check farsight/cinematic camera
            Camera& viewPoint = player->GetCamera();
            WorldObject* viewObj = viewPoint.GetBody();
            if (viewObj && viewObj != player)
            {
                if (pos.sqDistance(WorldPosition(viewObj)) < sqRange)
                    nearPlayer = true;
            }
        }
    }

    return nearPlayer;
}

bool PlayerbotAI::HasPlayerNearby(float range)
{
    return HasPlayerNearby(bot, range);
}

bool PlayerbotAI::HasManyPlayersNearby(uint32 trigerrValue, float range)
{
    float sqRange = range * range;
    uint32 found = 0;

    for (auto& i : sRandomPlayerbotMgr.GetPlayers())
    {
        Player* player = i.second;
        if ((!player->IsGameMaster() || player->isGMVisible()) && sServerFacade.GetDistance2d(player, bot) < sqRange)
        {
            found++;

            if (found >= trigerrValue)
                return true;
        }
    }
    return false;
}

bool PlayerbotAI::ChannelHasRealPlayer(std::string channelName)
{
    if (ChannelMgr* cMgr = channelMgr(bot->GetTeam()))
    {

        if (Channel* chn = cMgr->GetChannel(channelName, bot))
        {
            ChannelAcces* chna = reinterpret_cast<ChannelAcces*>(chn);

            for (auto& player : sRandomPlayerbotMgr.GetPlayers())
                if (chna->IsOn(player.second->GetObjectGuid()))
                    return true;
        }
    }

    return false;
}

/*
enum ActivityType
{
    GRIND_ACTIVITY = 1,
    RPG_ACTIVITY = 2,
    TRAVEL_ACTIVITY = 3,
    OUT_OF_PARTY_ACTIVITY = 4,
    PACKET_ACTIVITY = 5,
    DETAILED_MOVE_ACTIVITY = 6,
    PARTY_ACTIVITY = 7
    ALL_ACTIVITY = 8
};

   General function to check if a bot is allowed to be active or not.
   This function should be checked first before doing heavy-workload.


*/

ActivePiorityType PlayerbotAI::GetPriorityType()
{
    //First priority - priorities disabled or has player master. Always active.
    if (sPlayerbotAIConfig.disableActivityPriorities || HasRealPlayerMaster())
        return ActivePiorityType::HAS_REAL_PLAYER_MASTER;

    //Self bot in a group with a bot master.
    if (IsRealPlayer())
        return ActivePiorityType::IS_REAL_PLAYER;

    Group* group = bot->GetGroup();
    if (group)
    {
        for (GroupReference* gref = group->GetFirstMember(); gref; gref = gref->next())
        {
            Player* member = gref->getSource();

            if (!member || !member->IsInWorld())
                continue;

            if (member == bot)
                continue;

            if (!member->GetPlayerbotAI() || (member->GetPlayerbotAI() && member->GetPlayerbotAI()->HasRealPlayerMaster()))
                return ActivePiorityType::IN_GROUP_WITH_REAL_PLAYER;
        }
    }

    if (bot->IsBeingTeleported()) //We might end up in a bg so stay active.
        return ActivePiorityType::IN_BATTLEGROUND;

    if (WorldPosition(bot).isBg())
        return ActivePiorityType::IN_BATTLEGROUND;

    AiObjectContext* context = GetAiObjectContext();

#ifdef GenerateBotTests
    if (AI_VALUE2(bool, "manual bool", "is running test"))
        return ActivePiorityType::IS_RUNNING_TEST;
#endif

    if (!WorldPosition(bot).isOverworld())
    {
        if ((bot->GetMap() && bot->GetMap()->IsDungeon()) || !sPlayerbotAIConfig.enableMinimalMove)
            return ActivePiorityType::IN_INSTANCE;
        else
        {
            LastMovement& lastMove = AI_VALUE(LastMovement&, "last movement");
            if (lastMove.lastPath.empty())
                return ActivePiorityType::IN_INSTANCE;
        }
    }

    if (HasPlayerNearby())
        return ActivePiorityType::VISIBLE_FOR_PLAYER;

    if (sPlayerbotAIConfig.guildOrderAlwaysActive && bot->IsInWorld() && bot->GetGuildId())
    {
        AiObjectContext* context = GetAiObjectContext();
        GuildOrder guildOrder = AI_VALUE(GuildOrder, "guild order");
        if (guildOrder.IsValid())
            return ActivePiorityType::IS_ALWAYS_ACTIVE;
    }

    if (sServerFacade.IsInCombat(bot))
        return ActivePiorityType::IN_COMBAT;

    if (HasPlayerNearby(WorldPosition(bot).getVisibilityDistance() + sPlayerbotAIConfig.reactDistance))
        return ActivePiorityType::NEARBY_PLAYER;

    if (sPlayerbotAIConfig.IsFreeAltBot(bot) || HasStrategy("travel once", BotState::BOT_STATE_NON_COMBAT))
        return ActivePiorityType::IS_ALWAYS_ACTIVE;

    if (bot->InBattleGroundQueue())
        return ActivePiorityType::IN_BG_QUEUE;

    bool isLFG = false;

    if (isLFG)
        return ActivePiorityType::IN_LFG;

    if (sPlayerbotAIConfig.enableMinimalMove)
    {
        AiObjectContext* context = GetAiObjectContext();
        LastMovement& lastMove = AI_VALUE(LastMovement&, "last movement");
        if (lastMove.lastPath.empty() && !urand(0, 5))
            return ActivePiorityType::NO_PATH;
    }

    //If has real players - slow down continents without player
    //This means we first disable bots in a different continent/area.
    if (sRandomPlayerbotMgr.GetPlayers().empty())
        return ActivePiorityType::IN_EMPTY_SERVER;

    // friends always active
    for (auto& i : sRandomPlayerbotMgr.GetPlayers())
    {
        Player* player = i.second;
        if (!player || !player->IsInWorld())
            continue;

        if (player->GetSocial()->HasFriend(bot->GetObjectGuid()))
            return ActivePiorityType::PLAYER_FRIEND;
    }

    // real guild always active if member+ (or any guild containing an online real player)
    if (IsInRealGuild() || GuildHasOnlineRealPlayer(bot->GetGuildId()))
        return ActivePiorityType::PLAYER_GUILD;

    if (bot->IsBeingTeleported() || !bot->IsInWorld() || !bot->GetMap()->HasRealPlayers())
        return ActivePiorityType::IN_INACTIVE_MAP;

    if (!bot->GetMap()->HasActiveZone(bot->GetZoneId()))
        return ActivePiorityType::IN_ACTIVE_MAP;

    return ActivePiorityType::IN_ACTIVE_AREA;
}

//Returns the lower and upper bracket for bots to be active.
//Ie. 10,20 means all bots in this bracket will be inactive below 10% activityMod, all bots in this bracket will be active above 20% activityMod and scale between those values.
std::pair<uint32, uint32> PlayerbotAI::GetPriorityBracket(ActivePiorityType type)
{
    switch (type)
    {
    case ActivePiorityType::HAS_REAL_PLAYER_MASTER:
    case ActivePiorityType::IS_REAL_PLAYER:
    case ActivePiorityType::IN_GROUP_WITH_REAL_PLAYER:
    case ActivePiorityType::VISIBLE_FOR_PLAYER:
    case ActivePiorityType::IN_BATTLEGROUND:
    case ActivePiorityType::IS_RUNNING_TEST:
        return { 0,0 };
    case ActivePiorityType::IN_INSTANCE:
        return { 0,5 };
    case ActivePiorityType::IS_ALWAYS_ACTIVE:
        return { 0,0 };
    case ActivePiorityType::IN_COMBAT:
    {
        if (sPlayerbotAIConfig.limitCombatActivity)
            return { 99,100 };

        return { 0,10 };
    }
    case ActivePiorityType::IN_BG_QUEUE:
        return { 0,20 };
    case ActivePiorityType::IN_LFG:
        return { 0,30 };
    case ActivePiorityType::NEARBY_PLAYER:
        return { 0,40 };
    case ActivePiorityType::PLAYER_FRIEND:
    case ActivePiorityType::PLAYER_GUILD:
        return { 0,50 };
    case ActivePiorityType::NO_PATH:
        return { 50, 99};
    case ActivePiorityType::IN_ACTIVE_AREA:
    case ActivePiorityType::IN_EMPTY_SERVER:
        return { 50,100 }; //Note lower 100 means multiply by activity percentage.
    case ActivePiorityType::IN_ACTIVE_MAP:
        return { 70,100 };
    case ActivePiorityType::IN_INACTIVE_MAP:
        return { 80,100 };
    default :
        return { 90, 100 };
    }

    return { 90, 100 };
}

bool PlayerbotAI::AllowActive(ActivityType activityType)
{
    ActivePiorityType type = GetPriorityType();

    if (activityType == DETAILED_MOVE_ACTIVITY)
    {
        switch (type)
        {
        case ActivePiorityType::HAS_REAL_PLAYER_MASTER:
        case ActivePiorityType::IS_REAL_PLAYER:
        case ActivePiorityType::IN_GROUP_WITH_REAL_PLAYER:
        case ActivePiorityType::IN_INSTANCE:
        case ActivePiorityType::VISIBLE_FOR_PLAYER:
        case ActivePiorityType::IN_COMBAT:
        case ActivePiorityType::NEARBY_PLAYER:
        case ActivePiorityType::IS_RUNNING_TEST:
            return true;
            break;
        case ActivePiorityType::IS_ALWAYS_ACTIVE:
        case ActivePiorityType::IN_BG_QUEUE:
        case ActivePiorityType::IN_LFG:
        case ActivePiorityType::PLAYER_FRIEND:
        case ActivePiorityType::PLAYER_GUILD:
        case ActivePiorityType::NO_PATH:
        case ActivePiorityType::IN_ACTIVE_AREA:
        case ActivePiorityType::IN_EMPTY_SERVER:
        case ActivePiorityType::IN_ACTIVE_MAP:
        case ActivePiorityType::IN_INACTIVE_MAP:
        default:
            break;
        }
    }
    else if (activityType == REACT_ACTIVITY)
    {
        switch (type)
        {
        case ActivePiorityType::HAS_REAL_PLAYER_MASTER:
        case ActivePiorityType::IS_REAL_PLAYER:
        case ActivePiorityType::IN_GROUP_WITH_REAL_PLAYER:
        case ActivePiorityType::IN_INSTANCE:
        case ActivePiorityType::IS_ALWAYS_ACTIVE:
        case ActivePiorityType::IS_RUNNING_TEST:
            return true;
        case ActivePiorityType::VISIBLE_FOR_PLAYER:
            if (sPlayerbotAIConfig.forceActiveWhenNearPlayer)
                return true;
            break;
        case ActivePiorityType::IN_COMBAT:
        case ActivePiorityType::NEARBY_PLAYER:
        case ActivePiorityType::IN_BG_QUEUE:
        case ActivePiorityType::IN_LFG:
        case ActivePiorityType::PLAYER_FRIEND:
        case ActivePiorityType::PLAYER_GUILD:
        case ActivePiorityType::NO_PATH:
        case ActivePiorityType::IN_ACTIVE_AREA:
        case ActivePiorityType::IN_EMPTY_SERVER:
        case ActivePiorityType::IN_ACTIVE_MAP:
        case ActivePiorityType::IN_INACTIVE_MAP:
        default:
            break;
        }
    }

    std::pair<uint8, uint8> priorityBracket = GetPriorityBracket(type);

    float activityPercentage = sRandomPlayerbotMgr.getActivityPercentage(); //Activity between 0 and 100.

    if (!priorityBracket.second) //No scaling
        return true;

    if (priorityBracket.first >= activityPercentage)
        return false;
    if (priorityBracket.second <= activityPercentage && priorityBracket.second < 100)
        return true;

    float activePerc = (activityPercentage - priorityBracket.first) / (priorityBracket.second - priorityBracket.first);

    activePerc *= (priorityBracket.second == 100) ? sPlayerbotAIConfig.botActiveAlone : 100;

    uint32 ActivityNumber = GetFixedBotNumber(BotTypeNumber::ACTIVITY_TYPE_NUMBER, 100, activePerc * 0.01f); //The last number if the amount it cycles per min. Currently set to 1% of the active bots.

    return ActivityNumber <= (activePerc);           //The given percentage of bots should be active and rotate 1% of those active bots each minute.
}

bool PlayerbotAI::AllowActivity(ActivityType activityType, bool checkNow)
{
    if (!allowActiveCheckTimer[activityType])
        allowActiveCheckTimer[activityType] = time(NULL);

    if (!checkNow && time(NULL) < (allowActiveCheckTimer[activityType] + 5))
        return allowActive[activityType];

    bool allowed = AllowActive(activityType);
    allowActive[activityType] = allowed;
    allowActiveCheckTimer[activityType] = time(NULL);
    return allowed;
}

bool PlayerbotAI::HasCheat(BotCheatMask mask) const
{
    if (((uint32)mask & (uint32)cheatMask) != 0)
        return true;

    if (sRandomPlayerbotMgr.IsRandomBot(bot))
    {
        if (((uint32)mask & sPlayerbotAIConfig.rndBotCheatMask) != 0)
            return true;
    }
    else
    {
        if (((uint32)mask & sPlayerbotAIConfig.botCheatMask) != 0)
            return true;
    }

    return false;
}

bool PlayerbotAI::IsOpposing(Player* player)
{
    return IsOpposing(player->getRace(), bot->getRace());
}

bool PlayerbotAI::IsOpposing(uint8 race1, uint8 race2)
{
    return (IsAlliance(race1) && !IsAlliance(race2)) || (!IsAlliance(race1) && IsAlliance(race2));
}

void PlayerbotAI::RemoveShapeshift()
{
    if (!bot->HasCharm())
    {
        RemoveAura("bear form");
        RemoveAura("dire bear form");
        RemoveAura("moonkin form");
        RemoveAura("travel form");
        RemoveAura("cat form");
        RemoveAura("flight form");
        RemoveAura("swift flight form");
        RemoveAura("aquatic form");
        RemoveAura("ghost wolf");
        RemoveAura("tree of life");
    }

}

uint32 PlayerbotAI::GetEquipGearScore(Player* player, bool withBags, bool withBank)
{
    std::vector<uint32> gearScore(EQUIPMENT_SLOT_END);
    uint32 twoHandScore = 0;

    for (uint8 i = EQUIPMENT_SLOT_START; i < EQUIPMENT_SLOT_END; ++i)
    {
        if (Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            _fillGearScoreData(player, item, &gearScore, twoHandScore);
    }

    if (withBags)
    {
        // check inventory
        for (int i = INVENTORY_SLOT_ITEM_START; i < INVENTORY_SLOT_ITEM_END; ++i)
        {
            if (Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
                _fillGearScoreData(player, item, &gearScore, twoHandScore);
        }

        // check bags
        for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
        {
            if (Bag* pBag = (Bag*)player->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            {
                for (uint32 j = 0; j < pBag->GetBagSize(); ++j)
                {
                    if (Item* item2 = pBag->GetItemByPos(j))
                        _fillGearScoreData(player, item2, &gearScore, twoHandScore);
                }
            }
        }
    }

    if (withBank)
    {
        for (uint8 i = BANK_SLOT_ITEM_START; i < BANK_SLOT_ITEM_END; ++i)
        {
            if (Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
                _fillGearScoreData(player, item, &gearScore, twoHandScore);
        }

        for (uint8 i = BANK_SLOT_BAG_START; i < BANK_SLOT_BAG_END; ++i)
        {
            if (Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            {
                if (item->IsBag())
                {
                    Bag* bag = (Bag*)item;
                    for (uint8 j = 0; j < bag->GetBagSize(); ++j)
                    {
                        if (Item* item2 = bag->GetItemByPos(j))
                            _fillGearScoreData(player, item2, &gearScore, twoHandScore);
                    }
                }
            }
        }
    }

    uint8 count = EQUIPMENT_SLOT_END - 2;   // ignore body and tabard slots
    uint32 sum = 0;

    // check if 2h hand is higher level than main hand + off hand
    if (gearScore[EQUIPMENT_SLOT_MAINHAND] + gearScore[EQUIPMENT_SLOT_OFFHAND] < twoHandScore * 2)
    {
        gearScore[EQUIPMENT_SLOT_OFFHAND] = 0;  // off hand is ignored in calculations if 2h weapon has higher score
        --count;
        gearScore[EQUIPMENT_SLOT_MAINHAND] = twoHandScore;
    }

    for (uint8 i = EQUIPMENT_SLOT_START; i < EQUIPMENT_SLOT_END; ++i)
    {
       sum += gearScore[i];
    }

    if (count)
    {
        uint32 res = uint32(sum / count);
        return res;
    }
    else
        return 0;
}

uint32 PlayerbotAI::GetEquipStatsValue(Player* player)
{
    uint32 statsValue = 0;
    uint32 specId = sRandomItemMgr.GetPlayerSpecId(player);

    for (uint8 i = EQUIPMENT_SLOT_START; i < EQUIPMENT_SLOT_END; ++i)
    {
        if (Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            statsValue += sRandomItemMgr.GetStatWeight(item->GetProto()->ItemId, specId);
    }

    return statsValue;
}

void PlayerbotAI::_fillGearScoreData(Player *player, Item* item, std::vector<uint32>* gearScore, uint32& twoHandScore)
{
    if (!item)
        return;

    if (player->CanUseItem(item->GetProto()) != EQUIP_ERR_OK)
        return;

    uint8 type   = item->GetProto()->InventoryType;
    uint32 level = item->GetProto()->ItemLevel;

    switch (type)
    {
        case INVTYPE_2HWEAPON:
            twoHandScore = std::max(twoHandScore, level);
            break;
        case INVTYPE_WEAPON:
        case INVTYPE_WEAPONMAINHAND:
            (*gearScore)[SLOT_MAIN_HAND] = std::max((*gearScore)[SLOT_MAIN_HAND], level);
            break;
        case INVTYPE_SHIELD:
        case INVTYPE_WEAPONOFFHAND:
        case INVTYPE_HOLDABLE:
            (*gearScore)[EQUIPMENT_SLOT_OFFHAND] = std::max((*gearScore)[EQUIPMENT_SLOT_OFFHAND], level);
            break;
        case INVTYPE_THROWN:
        case INVTYPE_RANGEDRIGHT:
        case INVTYPE_RANGED:
        case INVTYPE_QUIVER:
        case INVTYPE_RELIC:
            (*gearScore)[EQUIPMENT_SLOT_RANGED] = std::max((*gearScore)[EQUIPMENT_SLOT_RANGED], level);
            break;
        case INVTYPE_HEAD:
            (*gearScore)[EQUIPMENT_SLOT_HEAD] = std::max((*gearScore)[EQUIPMENT_SLOT_HEAD], level);
            break;
        case INVTYPE_NECK:
            (*gearScore)[EQUIPMENT_SLOT_NECK] = std::max((*gearScore)[EQUIPMENT_SLOT_NECK], level);
            break;
        case INVTYPE_SHOULDERS:
            (*gearScore)[EQUIPMENT_SLOT_SHOULDERS] = std::max((*gearScore)[EQUIPMENT_SLOT_SHOULDERS], level);
            break;
        case INVTYPE_BODY:
            (*gearScore)[EQUIPMENT_SLOT_BODY] = std::max((*gearScore)[EQUIPMENT_SLOT_BODY], level);
            break;
        case INVTYPE_CHEST:
        case INVTYPE_ROBE:
            (*gearScore)[EQUIPMENT_SLOT_CHEST] = std::max((*gearScore)[EQUIPMENT_SLOT_CHEST], level);
            break;
        case INVTYPE_WAIST:
            (*gearScore)[EQUIPMENT_SLOT_WAIST] = std::max((*gearScore)[EQUIPMENT_SLOT_WAIST], level);
            break;
        case INVTYPE_LEGS:
            (*gearScore)[EQUIPMENT_SLOT_LEGS] = std::max((*gearScore)[EQUIPMENT_SLOT_LEGS], level);
            break;
        case INVTYPE_FEET:
            (*gearScore)[EQUIPMENT_SLOT_FEET] = std::max((*gearScore)[EQUIPMENT_SLOT_FEET], level);
            break;
        case INVTYPE_WRISTS:
            (*gearScore)[EQUIPMENT_SLOT_WRISTS] = std::max((*gearScore)[EQUIPMENT_SLOT_WRISTS], level);
            break;
        case INVTYPE_HANDS:
            (*gearScore)[EQUIPMENT_SLOT_HANDS] = std::max((*gearScore)[EQUIPMENT_SLOT_HANDS], level);
            break;
        // equipped gear score check uses both rings and trinkets for calculation, assume that for bags/banks it is the same
        // with keeping second highest score at second slot
        case INVTYPE_FINGER:
        {
            if ((*gearScore)[EQUIPMENT_SLOT_FINGER1] < level)
            {
                (*gearScore)[EQUIPMENT_SLOT_FINGER2] = (*gearScore)[EQUIPMENT_SLOT_FINGER1];
                (*gearScore)[EQUIPMENT_SLOT_FINGER1] = level;
            }
            else if ((*gearScore)[EQUIPMENT_SLOT_FINGER2] < level)
                (*gearScore)[EQUIPMENT_SLOT_FINGER2] = level;
            break;
        }
        case INVTYPE_TRINKET:
        {
            if ((*gearScore)[EQUIPMENT_SLOT_TRINKET1] < level)
            {
                (*gearScore)[EQUIPMENT_SLOT_TRINKET2] = (*gearScore)[EQUIPMENT_SLOT_TRINKET1];
                (*gearScore)[EQUIPMENT_SLOT_TRINKET1] = level;
            }
            else if ((*gearScore)[EQUIPMENT_SLOT_TRINKET2] < level)
                (*gearScore)[EQUIPMENT_SLOT_TRINKET2] = level;
            break;
        }
        case INVTYPE_CLOAK:
            (*gearScore)[EQUIPMENT_SLOT_BACK] = std::max((*gearScore)[EQUIPMENT_SLOT_BACK], level);
            break;
        default:
            break;
    }
}

std::string PlayerbotAI::BotStateToString(BotState state)
{
    switch (state)
    {
        case BotState::BOT_STATE_COMBAT: return "Combat";
        case BotState::BOT_STATE_NON_COMBAT: return "Non Combat";
        case BotState::BOT_STATE_DEAD: return "Dead";
        case BotState::BOT_STATE_REACTION: return "Reaction";
        default: return "";
    }
}

std::string PlayerbotAI::GetDefaultMovementStrategy()
{
    // Player master -> follow
    if (HasActivePlayerMaster())
        return "follow";

    // Bot/no master -> wander
    return "wander";
}

void PlayerbotAI::EnsureDefaultMovementStrategy(Player* requester)
{
    std::string movement = GetDefaultMovementStrategy();

    for (BotState state : { BotState::BOT_STATE_REACTION, BotState::BOT_STATE_NON_COMBAT })
    {
        if (HasStrategy("stay", state))
            ChangeStrategy("-stay", state);

        if (!HasStrategy(movement, state))
            ChangeStrategy("+" + movement, state);
    }

    if (requester)
    {
        TellPlayerNoFacing(
            requester,
            "Welcome back!",
            PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL,
            false
        );
    }
}

std::string PlayerbotAI::HandleRemoteCommand(std::string command)
{
    if (command == "state")
    {
        switch (currentState)
        {
        case BotState::BOT_STATE_COMBAT:
            return "combat";
        case BotState::BOT_STATE_DEAD:
            return "dead";
        case BotState::BOT_STATE_NON_COMBAT:
            return "non-combat";
        default:
            return "unknown";
        }
    }
    else if (command == "position")
    {
        std::ostringstream out; out << bot->GetPositionX() << " " << bot->GetPositionY() << " " << bot->GetPositionZ() << " " << bot->GetMapId() << " " << bot->GetOrientation();
        uint32 area = sServerFacade.GetAreaId(bot);
        if (const AreaTableEntry* areaEntry = GetAreaEntryByAreaID(area))
        {
            if (AreaTableEntry const* zoneEntry = areaEntry->zone ? GetAreaEntryByAreaID(areaEntry->zone) : areaEntry)
                out << " |" << zoneEntry->area_name[0] << "|";
        }
        return out.str();
    }
    else if (command == "tpos")
    {
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        Unit* target = ai->GetUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get());
        if (!target) {
            return "";
        }

        std::ostringstream out; out << target->GetPositionX() << " " << target->GetPositionY() << " " << target->GetPositionZ() << " " << target->GetMapId() << " " << target->GetOrientation();
        return out.str();
    }
    else if (command == "target")
    {
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        Unit* target = ai->GetUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get());
        if (!target) {
            return "";
        }

        return target->GetName();
    }
    else if (command == "hp")
    {
        int pct = (int)((static_cast<float> (bot->GetHealth()) / bot->GetMaxHealth()) * 100);
        std::ostringstream out; out << pct << "%";

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        Unit* target = ai->GetUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get());
        if (!target) {
            return out.str();
        }

        pct = (int)((static_cast<float> (target->GetHealth()) / target->GetMaxHealth()) * 100);
        out << " / " << pct << "%";
        return out.str();
    }
    else if (command == "combat")
    {
        std::ostringstream out;

        bool unitFlagInCombat = bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IN_COMBAT);
        out << "UNIT_FLAG_IN_COMBAT: " << (unitFlagInCombat ? "SET" : "clear");

        out << ", IsInCombat(): " << (bot->IsInCombat() ? "true" : "false");

        out << ", CMaNGOS attackers: " << bot->getAttackers().size();

        Unit* victim = bot->GetVictim();
        out << ", victim: " << (victim ? victim->GetName() : "none");

        out << " | BotAI: current target: ";
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        Unit* aiTarget = ai->GetUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get());
        if (aiTarget)
        {
            out << aiTarget->GetName() << " (" << aiTarget->GetObjectGuid().GetCounter() << ")";
            bool isInvalid = GetAiObjectContext()->GetValue<bool>("invalid target", "current target")->Get();
            out << ", invalid: " << (isInvalid ? "YES" : "no");
        }
        else
        {
            out << "none";
        }

        bool hasAttackers = GetAiObjectContext()->GetValue<bool>("has attackers")->Get();
        out << ", has attackers: " << (hasAttackers ? "true" : "false");

        out << " | Selection: " << bot->GetSelectionGuid().GetCounter();

        return out.str();
    }
    else if (command == "strategy")
    {
        return currentEngine->ListStrategies();
    }
    else if (command == "action")
    {
        return currentEngine->GetLastAction();
    }
    else if (command == "values")
    {
        return GetAiObjectContext()->FormatValues();
    }
    else if (command == "travel")
    {
        std::ostringstream out;

        TravelTarget* target = GetAiObjectContext()->GetValue<TravelTarget*>("travel target")->Get();

        if (target->GetGroupmember() && target->GetGroupmember().GetPlayer())
            out << target->GetGroupmember().GetPlayer()->GetName() << "'s ";

        if (target->GetDestination()) {
            out << "Target: " << target->GetDestination()->GetTitle();
        }

        if (target->GetStatus() != TravelStatus::TRAVEL_STATUS_NONE)
        {
            out << "\nStatus: ";
            if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_READY)
                out << "ready";
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
                out << "preparing";
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL)
                out << (target->IsForced() ? "forced traveling" : "traveling");
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK)
                out << "working";
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_COOLDOWN)
                out << "cooldown";
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_EXPIRED)
                out << "expired";

            if (target->GetStatus() != TravelStatus::TRAVEL_STATUS_EXPIRED)
                out << " [for " << (target->GetTimeLeft() / 1000) << "s]";

            if (target->GetRetryCount(true) || target->GetRetryCount(false))
                out << "(retry " << target->GetRetryCount(true) << "/" << target->GetRetryCount(false) << ")";           
        }

        return out.str();
    }
    else if (command == "traveldetail")
    {
        std::ostringstream out;

        TravelTarget* target = GetAiObjectContext()->GetValue<TravelTarget*>("travel target")->Get();

        if (target->GetGroupmember() && target->GetGroupmember().GetPlayer())
            out << target->GetGroupmember().GetPlayer()->GetName() << "'s ";

        if (target->GetDestination()) {
            out << target->GetDestination()->GetShortName() << " travel target";

            out << "\nTarget: " << target->GetDestination()->GetTitle();

            out << "\nDistance " << round(target->GetDestination()->DistanceTo(bot)) << "y";

            if (*target->GetPosition())
            {
                out << "\nLocation: " << target->GetPosition()->getAreaName();
                out << " (" << round(target->GetPosition()->distance(bot)) << "y)";
            }
        }
        
        if (target->GetStatus() != TravelStatus::TRAVEL_STATUS_NONE)
        {
            out << "\nStatus: ";
            if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_READY)
                out << "ready";
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
                out << "preparing";
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_TRAVEL)
                out << (target->IsForced() ? "forced traveling" : "traveling");
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK)
                out << "working";
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_COOLDOWN)
                out << "cooldown";
            else if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_EXPIRED)
                out << "expired";

            if (target->GetStatus() != TravelStatus::TRAVEL_STATUS_EXPIRED)
                out << " [for " << (target->GetTimeLeft() / 1000) << "s]";

            if (target->GetRetryCount(true) || target->GetRetryCount(false))
                out << "(retry " << target->GetRetryCount(true) << "/" << target->GetRetryCount(false) << ")";

            if (target->GetConditions().size())
            {
                out << "\nConditions: ";

                for (auto& condition : target->GetConditions())
                {
                    AiObjectContext* context = GetAiObjectContext();
                    out << condition;
                    if (AI_VALUE(bool, condition))
                        out << " (true)";
                    else
                        out << " (false)";

                    if (condition != target->GetConditions().back())
                        out << ", ";
                }
            }
        }

        return out.str();
    }
    else if (command.find("budget") == 0)
    {
        std::string sub;

        if (command.size() > 7)
            sub = command.substr(7);

        std::ostringstream out;

        AiObjectContext* context = GetAiObjectContext();

        if (sub.empty())
        {
            out << "Current money: " << ChatHelper::formatMoney(bot->GetMoney()) << " free to use:" << ChatHelper::formatMoney(AI_VALUE2(uint32, "free money for", (uint32)NeedMoneyFor::anything)) << "\n";
            out << "Purpose: Needed | Available\n";
        }

        for (uint32 i = 1; i < (uint32)NeedMoneyFor::anything; i++)
        {
            NeedMoneyFor needMoneyFor = NeedMoneyFor(i);

            std::unordered_map<NeedMoneyFor, std::string> needStrMap =
            { { NeedMoneyFor::none, "nothing"},
              { NeedMoneyFor::repair, "repair"},
              { NeedMoneyFor::ammo, "ammo"},
              { NeedMoneyFor::spells, "spells"},
              { NeedMoneyFor::travel, "travel"},
              { NeedMoneyFor::consumables, "consumables"},
              { NeedMoneyFor::gear, "gear"},
              { NeedMoneyFor::guild, "guild"},
              { NeedMoneyFor::tradeskill, "tradeskill"},
              { NeedMoneyFor::skilltraining, "skilltraining"},
              { NeedMoneyFor::ah, "ah"},
              { NeedMoneyFor::mount, "mount"},
              { NeedMoneyFor::anything, "anything"}};

            if (!sub.empty() && needStrMap.at(needMoneyFor).find(sub) == std::string::npos)
                continue;

            out <<  needStrMap.at(needMoneyFor);

            out << ": " << ChatHelper::formatMoney(AI_VALUE2(uint32, "money needed for", i)) << " | " << ChatHelper::formatMoney(AI_VALUE2(uint32, "free money for", i));

            if (i != (uint32)NeedMoneyFor::mount)
                out << "\n";
        }

        return out.str();
    }
    std::ostringstream out; out << "invalid command: " << command;
    return out.str();
}

bool PlayerbotAI::HasSkill(SkillType skill)
{
    return bot->HasSkill(skill) && bot->GetSkillValue(skill) > 0;
}

bool ChatHandler::HandlePlayerbotCommand(char* args)
{
    return PlayerbotMgr::HandlePlayerbotMgrCommand(this, args);
}

bool ChatHandler::HandleRandomPlayerbotCommand(char* args)
{
    return RandomPlayerbotMgr::HandlePlayerbotConsoleCommand(this, args);
}

float PlayerbotAI::GetRange(std::string type)
{
    float val = 0;

    if (type == "follow" && bot->GetGroup() && bot->GetGroup()->IsRaidGroup())
        type = "followraid";

    if (aiObjectContext) val = aiObjectContext->GetValue<float>("range", type)->Get();
    if (abs(val) >= 0.1f) return val;

    if (type == "spell") return sPlayerbotAIConfig.spellDistance;
    if (type == "shoot") return sPlayerbotAIConfig.shootDistance;
    if (type == "flee") return sPlayerbotAIConfig.fleeDistance;
    if (type == "heal") return sPlayerbotAIConfig.healDistance;
    if (type == "follow") return sPlayerbotAIConfig.followDistance;
    if (type == "guard") return sPlayerbotAIConfig.sightDistance;
    if (type == "loot") return sPlayerbotAIConfig.lootDistance;
    if (type == "followraid") return sPlayerbotAIConfig.raidFollowDistance;
    if (type == "wandermin") return sPlayerbotAIConfig.wanderMinDistance;
    if (type == "wandermax") return sPlayerbotAIConfig.wanderMaxDistance;
    if (type == "attack") return 0;
    return 0;
}

//Copy from reputation GetFactionReaction
ReputationRank PlayerbotAI::GetFactionReaction(FactionTemplateEntry const* thisTemplate, FactionTemplateEntry const* otherTemplate)
{
    MANGOS_ASSERT(thisTemplate)
        MANGOS_ASSERT(otherTemplate)

        // Original logic begins

        if (otherTemplate->factionGroupMask & thisTemplate->enemyGroupMask)
            return REP_HOSTILE;

    if (thisTemplate->enemyFaction[0] && otherTemplate->faction)
    {
        for (unsigned int i : thisTemplate->enemyFaction)
        {
            if (i == otherTemplate->faction)
                return REP_HOSTILE;
        }
    }

    if (otherTemplate->factionGroupMask & thisTemplate->friendGroupMask)
        return REP_FRIENDLY;

    if (thisTemplate->friendFaction[0] && otherTemplate->faction)
    {
        for (unsigned int i : thisTemplate->friendFaction)
        {
            if (i == otherTemplate->faction)
                return REP_FRIENDLY;
        }
    }

    if (thisTemplate->factionGroupMask & otherTemplate->friendGroupMask)
        return REP_FRIENDLY;

    if (otherTemplate->friendFaction[0] && thisTemplate->faction)
    {
        for (unsigned int i : otherTemplate->friendFaction)
        {
            if (i == thisTemplate->faction)
                return REP_FRIENDLY;
        }
    }
    return REP_NEUTRAL;
}

bool PlayerbotAI::AddAura(Unit* unit, uint32 spellId)
{
    // number or [name] Shift-click form |color|Hspell:spell_id|h[name]|h|r or Htalent form

    SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(spellId);
    if (!spellInfo)
        return false;

    if (!IsSpellAppliesAura(spellInfo, (1 << EFFECT_INDEX_0) | (1 << EFFECT_INDEX_1) | (1 << EFFECT_INDEX_2)) &&
        !IsSpellHaveEffect(spellInfo, SPELL_EFFECT_PERSISTENT_AREA_AURA))
    {
        return false;
    }

    SpellAuraHolder* holder = CreateSpellAuraHolder(spellInfo, unit, unit);

    for (uint32 i = 0; i < MAX_EFFECT_INDEX; ++i)
    {
        uint8 eff = spellInfo->Effect[i];
        if (eff >= MAX_SPELL_EFFECTS)
            continue;
        if (IsAreaAuraEffect(eff) ||
            eff == SPELL_EFFECT_APPLY_AURA ||
            eff == SPELL_EFFECT_PERSISTENT_AREA_AURA)
        {
            int32 basePoints = spellInfo->CalculateSimpleValue(SpellEffectIndex(i));
            int32 damage = basePoints;
            Aura* aur = CreateAura(spellInfo, SpellEffectIndex(i), &damage, &basePoints, holder, unit);
            holder->AddAura(aur, SpellEffectIndex(i));
        }
    }
    if (!unit->AddSpellAuraHolder(holder))
        delete holder;

    return true;
}

void PlayerbotAI::InventoryIterateItems(IterateItemsVisitor* visitor, IterateItemsMask mask)
{
    if ((uint8)mask & (uint8)IterateItemsMask::ITERATE_ITEMS_IN_BAGS)
        InventoryIterateItemsInBags(visitor);

    if ((uint8)mask & (uint8)IterateItemsMask::ITERATE_ITEMS_IN_EQUIP)
        InventoryIterateItemsInEquip(visitor);

    if ((uint8)mask & (uint8)IterateItemsMask::ITERATE_ITEMS_IN_BANK)
        InventoryIterateItemsInBank(visitor);

    if ((uint8)mask & (uint8)IterateItemsMask::ITERATE_ITEMS_IN_BUYBACK)
        InventoryIterateItemsInBuyBack(visitor);
}

std::vector<Bag*> PlayerbotAI::GetEquippedAnyBags()
{
    std::vector<Bag*> bags;

    for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
    {
        if (Bag* bag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            bags.push_back(bag);
        }
    }

    return bags;
}

std::vector<Bag*> PlayerbotAI::GetEquippedQuivers()
{
    std::vector<Bag*> bags;

    for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
    {
        if (Bag* bag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            if (bag->GetProto()->Class == ITEM_CLASS_QUIVER)
            {
                bags.push_back(bag);
            }
        }
    }

    return bags;
}

std::vector<Item*> PlayerbotAI::GetInventoryAndEquippedItems()
{
    std::vector<Item*> items;

    for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
    {
        if (Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            for (uint32 j = 0; j < pBag->GetBagSize(); ++j)
            {
                if (Item* pItem = pBag->GetItemByPos(j))
                {
                    items.push_back(pItem);
                }
            }
        }
    }

    for (int i = INVENTORY_SLOT_ITEM_START; i < INVENTORY_SLOT_ITEM_END; ++i)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            items.push_back(pItem);
        }
    }

    for (int i = KEYRING_SLOT_START; i < KEYRING_SLOT_END; ++i)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            items.push_back(pItem);
        }
    }

    for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; slot++)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
        {
            items.push_back(pItem);
        }
    }

    return items;
}

std::vector<Item*> PlayerbotAI::GetInventoryItems()
{
    std::vector<Item*> items;

    for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
    {
        if (Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            for (uint32 j = 0; j < pBag->GetBagSize(); ++j)
            {
                if (Item* pItem = pBag->GetItemByPos(j))
                {
                    items.push_back(pItem);
                }
            }
        }
    }

    for (int i = INVENTORY_SLOT_ITEM_START; i < INVENTORY_SLOT_ITEM_END; ++i)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            items.push_back(pItem);
        }
    }

    for (int i = KEYRING_SLOT_START; i < KEYRING_SLOT_END; ++i)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            items.push_back(pItem);
        }
    }

    return items;
}

uint32 PlayerbotAI::GetInventoryItemsCountWithId(uint32 itemId)
{
    uint32 count = 0;

    for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
    {
        if (Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            for (uint32 j = 0; j < pBag->GetBagSize(); ++j)
            {
                if (Item* pItem = pBag->GetItemByPos(j))
                {
                    if (pItem->GetProto()->ItemId == itemId)
                    {
                        count += pItem->GetCount();
                    }
                }
            }
        }
    }

    for (int i = INVENTORY_SLOT_ITEM_START; i < INVENTORY_SLOT_ITEM_END; ++i)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            if (pItem->GetProto()->ItemId == itemId)
            {
                count += pItem->GetCount();
            }
        }
    }

    for (int i = KEYRING_SLOT_START; i < KEYRING_SLOT_END; ++i)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            if (pItem->GetProto()->ItemId == itemId)
            {
                count += pItem->GetCount();
            }
        }
    }

    return count;
}

bool PlayerbotAI::HasItemInInventory(uint32 itemId)
{

    for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
    {
        if (Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            for (uint32 j = 0; j < pBag->GetBagSize(); ++j)
            {
                if (Item* pItem = pBag->GetItemByPos(j))
                {
                    if (pItem->GetProto()->ItemId == itemId)
                    {
                        return true;
                    }
                }
            }
        }
    }

    for (int i = INVENTORY_SLOT_ITEM_START; i < INVENTORY_SLOT_ITEM_END; ++i)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            if (pItem->GetProto()->ItemId == itemId)
            {
                return true;
            }
        }
    }

    for (int i = KEYRING_SLOT_START; i < KEYRING_SLOT_END; ++i)
    {
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            if (pItem->GetProto()->ItemId == itemId)
            {
                return true;
            }
        }
    }

    return false;
}

/*
* @return true if has stacks which are not full for these items
*/
bool PlayerbotAI::HasNotFullStacksInBagsForLootItems(LootItemList &lootItemList)
{
    for (auto lootItem : lootItemList)
    {
        for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
        {
            if (Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            {
                for (uint32 j = 0; j < pBag->GetBagSize(); ++j)
                {
                    if (Item* pItem = pBag->GetItemByPos(j))
                    {
                        if (pItem->GetProto()->ItemId == lootItem->itemId
                            && pItem->GetCount() < pItem->GetMaxStackCount())
                        {
                            return true;
                        }
                    }
                }
            }
        }

        for (int i = INVENTORY_SLOT_ITEM_START; i < INVENTORY_SLOT_ITEM_END; ++i)
        {
            if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            {
                if (pItem->GetProto()->ItemId == lootItem->itemId
                    && pItem->GetCount() < pItem->GetMaxStackCount())
                {
                    return true;
                }
            }
        }
    }

    return false;
}

bool PlayerbotAI::HasQuestItemsInWOLootList(WorldObject* wo)
{
    if (!wo)
        return false;

    LootItemList lootItemList = {};

    if (wo->m_loot)
        wo->m_loot->GetLootItemsListFor(bot, lootItemList);

    if (HasQuestItemsInLootList(lootItemList))
    {
        return true;
    }

    return false;
}

bool PlayerbotAI::HasQuestItemsInLootList(LootItemList &lootItemList)
{
    for (auto lootItem : lootItemList)
    {
        if (lootItem->lootItemType == LOOTITEM_TYPE_QUEST)
        {
            return true;
        }
    }

    return false;
}

bool PlayerbotAI::CanLootSomethingFromWO(WorldObject* wo)
{
    if (!wo)
        return false;

    ObjectGuid guid = wo->GetObjectGuid();
    if (guid.IsCreature())
    {
        Creature* creature = GetCreature(guid);
        if (creature && sServerFacade.GetDeathState(creature) == CORPSE)
        {
            if (creature->m_loot->GetGoldAmount() > 0)
            {
                return true;
            }
            LootItemList lootItemList = {};

            if (creature->m_loot)
                creature->m_loot->GetLootItemsListFor(bot, lootItemList);

            if (HasNotFullStacksInBagsForLootItems(lootItemList))
            {
                return true;
            }
        }
    }
    else if (wo->IsGameObject())
    {
        GameObject* go = GetGameObject(guid);
        if (go)
        {
            LootItemList lootItemList = {};

            if (go->m_loot)
                go->m_loot->GetLootItemsListFor(bot, lootItemList);

            if (HasNotFullStacksInBagsForLootItems(lootItemList))
            {
                return true;
            }
        }
    }

    return false;
}

void PlayerbotAI::InventoryIterateItemsInBags(IterateItemsVisitor* visitor)
{
    for (int i = INVENTORY_SLOT_ITEM_START; i < INVENTORY_SLOT_ITEM_END; ++i)
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            if (!visitor->Visit(pItem))
                return;

    for (int i = KEYRING_SLOT_START; i < KEYRING_SLOT_END; ++i)
        if (Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            if (!visitor->Visit(pItem))
                return;

    for (int i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
        if (Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            for (uint32 j = 0; j < pBag->GetBagSize(); ++j)
                if (Item* pItem = pBag->GetItemByPos(j))
                    if (!visitor->Visit(pItem))
                        return;
}

void PlayerbotAI::InventoryIterateItemsInEquip(IterateItemsVisitor* visitor)
{
    for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; slot++)
    {
        Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        if (!pItem)
            continue;

        if (!visitor->Visit(pItem))
            return;
    }
}

void PlayerbotAI::InventoryIterateItemsInBank(IterateItemsVisitor* visitor)
{
    for (uint8 slot = BANK_SLOT_ITEM_START; slot < BANK_SLOT_ITEM_END; slot++)
    {
        Item* pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        if (!pItem)
            continue;

        if (!visitor->Visit(pItem))
            return;
    }

    for (int i = BANK_SLOT_BAG_START; i < BANK_SLOT_BAG_END; ++i)
    {
        if (Bag* pBag = (Bag*)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
        {
            if (pBag)
            {
                for (uint32 j = 0; j < pBag->GetBagSize(); ++j)
                {
                    if (Item* pItem = pBag->GetItemByPos(j))
                    {
                        if (!pItem)
                            continue;

                        if (!visitor->Visit(pItem))
                            return;
                    }
                }
            }
        }
    }

}

void PlayerbotAI::InventoryIterateItemsInBuyBack(IterateItemsVisitor* visitor)
{
    for (uint8 slot = BUYBACK_SLOT_START; slot < BUYBACK_SLOT_END; slot++)
    {
        Item* pItem = bot->GetItemFromBuyBackSlot(slot);
        if (!pItem)
            continue;

        if (!visitor->Visit(pItem))
            return;
    }
}

bool compare_items(const ItemPrototype* proto1, const ItemPrototype* proto2)
{
    if (proto1->Class != proto2->Class)
        return proto1->Class > proto2->Class;

    if (proto1->SubClass != proto2->SubClass)
        return proto1->SubClass < proto2->SubClass;

    if (proto1->Quality != proto2->Quality)
        return proto1->Quality < proto2->Quality;

    if (proto1->ItemLevel != proto2->ItemLevel)
        return proto1->ItemLevel > proto2->ItemLevel;

    return false;
}

bool compare_items_by_level(const Item* item1, const Item* item2)
{
    return compare_items(item1->GetProto(), item2->GetProto());
}

void PlayerbotAI::InventoryTellItems(Player* player, std::map<uint32, int> itemMap, std::map<uint32, bool> soulbound)
{
    std::list<ItemPrototype const*> items;
    for (std::map<uint32, int>::iterator i = itemMap.begin(); i != itemMap.end(); i++)
    {
        items.push_back(sObjectMgr.GetItemPrototype(i->first));
    }

    items.sort(compare_items);

    uint32 oldClass = -1;
    for (std::list<ItemPrototype const*>::iterator i = items.begin(); i != items.end(); i++)
    {
        ItemPrototype const* proto = *i;

        if (proto->Class != oldClass)
        {
            oldClass = proto->Class;
            switch (proto->Class)
            {
            case ITEM_CLASS_CONSUMABLE:
                TellPlayer(player, "--- consumable ---");
                break;
            case ITEM_CLASS_CONTAINER:
                TellPlayer(player, "--- container ---");
                break;
            case ITEM_CLASS_WEAPON:
                TellPlayer(player, "--- weapon ---");
                break;
            case ITEM_CLASS_ARMOR:
                TellPlayer(player, "--- armor ---");
                break;
            case ITEM_CLASS_REAGENT:
                TellPlayer(player, "--- reagent ---");
                break;
            case ITEM_CLASS_PROJECTILE:
                TellPlayer(player, "--- projectile ---");
                break;
            case ITEM_CLASS_TRADE_GOODS:
                TellPlayer(player, "--- trade goods ---");
                break;
            case ITEM_CLASS_RECIPE:
                TellPlayer(player, "--- recipe ---");
                break;
            case ITEM_CLASS_QUIVER:
                TellPlayer(player, "--- quiver ---");
                break;
            case ITEM_CLASS_QUEST:
                TellPlayer(player, "--- quest items ---");
                break;
            case ITEM_CLASS_KEY:
                TellPlayer(player, "--- keys ---");
                break;
            case ITEM_CLASS_MISC:
                TellPlayer(player, "--- other ---");
                break;
            }
        }

        InventoryTellItem(player, proto, itemMap[proto->ItemId], soulbound[proto->ItemId]);
    }
}

void PlayerbotAI::InventoryTellItem(Player* player, ItemPrototype const* proto, int count, bool soulbound)
{
    std::ostringstream out;
    out << GetChatHelper()->formatItem(proto, count);
    if (soulbound)
        out << " (soulbound)";
    TellPlayer(player, out.str());
}

#define VISIT_MASK(visitmask) \
    InventoryIterateItems(&visitor, visitmask);\
    found.insert(visitor.GetResult().begin(), visitor.GetResult().end())

#define VISIT \
    InventoryIterateItems(&visitor, mask);\
    found.insert(visitor.GetResult().begin(), visitor.GetResult().end())

#define RETURN_SORT_FOUND \
    std::list<Item*> result; \
    for (std::set<Item*>::iterator i = found.begin(); i != found.end(); ++i)\
        result.push_back(*i); \
    result.sort(compare_items_by_level); \
    return result

#define RETURN_FOUND \
    std::list<Item*> result; \
    for (std::set<Item*>::iterator i = found.begin(); i != found.end(); ++i)\
        result.push_back(*i); \
    return result


std::list<Item*> PlayerbotAI::InventoryParseItems(std::string text, IterateItemsMask mask)
{
    if (text.empty())
    {
        std::list<Item*> result;
        return result;
    }

    AiObjectContext* context = aiObjectContext;

    std::set<Item*> found;
    size_t pos = text.find(" ");
    int count = pos != std::string::npos ? atoi(text.substr(pos + 1).c_str()) : 999;

    //Look for item id's in the command.
    ItemIds ids = GetChatHelper()->parseItems(text);
    if (!ids.empty() && text.find("usage ") == std::string::npos)
    {
        for (ItemIds::iterator i = ids.begin(); i != ids.end(); i++)
        {
            FindItemByIdVisitor visitor(*i);
            VISIT;
        }

        //We want to stop looking if we found items from links or ids. However if the command is like "all 3" itemId 3 will be found. If so keep looking for more items.
        if (text.find("Hfound:") != -1 || text.find("Hitem:") != -1 || pos == std::string::npos)
        {
            RETURN_SORT_FOUND;
        }
    }

    if (text == "all" || text == "*")
    {
        FindAllItemVisitor visitor;
        VISIT_MASK(mask);
        RETURN_SORT_FOUND;
    }
    else if (text == "equip")
    {
        if (!((uint8)mask & (uint8)IterateItemsMask::ITERATE_ITEMS_IN_EQUIP))
            return {};

        FindAllItemVisitor visitor;
        VISIT_MASK(IterateItemsMask::ITERATE_ITEMS_IN_EQUIP);
        RETURN_SORT_FOUND;
    }
    else if (text == "inventory")
    {
        if (!((uint8)mask & (uint8)IterateItemsMask::ITERATE_ITEMS_IN_BAGS))
            return {};

        FindAllItemVisitor visitor;
        VISIT_MASK(IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
        RETURN_SORT_FOUND;
    }
    else if (text == "bank")
    {
        if (!((uint8)mask & (uint8)IterateItemsMask::ITERATE_ITEMS_IN_BANK))
            return {};

        FindAllItemVisitor visitor;
        VISIT_MASK(IterateItemsMask::ITERATE_ITEMS_IN_BANK);
        RETURN_SORT_FOUND;
    }
    else if (text == "buyback")
    {
        if (!((uint8)mask & (uint8)IterateItemsMask::ITERATE_ITEMS_IN_BUYBACK))
            return {};

        FindAllItemVisitor visitor;
        VISIT_MASK(IterateItemsMask::ITERATE_ITEMS_IN_BUYBACK);
        RETURN_SORT_FOUND;
    }
    else if (text == "food" || text == "conjured food")
    {
        FindFoodVisitor visitor(bot, 11, (text == "conjured food"));
        VISIT;
    }
    else if (text == "drink" || text == "water" || text == "conjured drink" || text == "conjured water")
    {
        FindFoodVisitor visitor(bot, 59, (text == "conjured drink" || text == "conjured water"));
        VISIT;
    }
    else if (text == "mana potion")
    {
        FindPotionVisitor visitor(bot, SPELL_EFFECT_ENERGIZE);
        VISIT;
    }
    else if (text == "healing potion")
    {
        FindPotionVisitor visitor(bot, SPELL_EFFECT_HEAL);
        VISIT;
    }
    else if (text == "mount")
    {
        FindMountVisitor visitor(bot);
        VISIT;
    }
    else if (text == "pet")
    {
        FindPetVisitor visitor(bot);
        VISIT;
    }
    else if (text == "ammo")
    {
        Item* const pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
        if (pItem)
        {
            FindAmmoVisitor visitor(bot, pItem->GetProto()->SubClass);
            VISIT;
        }
    }
    else if (text == "recipe")
    {
        FindRecipeVisitor visitor(bot);
        VISIT;
    }
    else if (text == "open")
    {
        FindOpenItemVisitor visitor(bot);
        VISIT;
    }
    else if (text == "quest")
    {
        FindQuestItemVisitor visitor(bot);
        VISIT;
    }
    else if (text.find("usage ") == 0)
    {
        FindItemUsageVisitor visitor(bot, ItemUsage(stoi(text.substr(6))));
        VISIT_MASK(mask == IterateItemsMask::ITERATE_ITEMS_IN_BANK ? IterateItemsMask::ITERATE_ITEMS_IN_BANK : IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
    }
    else if (text == "tradeskill")
    {
        FindItemUsageVisitor visitor(bot, ItemUsage::ITEM_USAGE_SKILL);
        VISIT;
    }
    else if (text == "use")
    {
        FindItemUsageVisitor visitor(bot, ItemUsage::ITEM_USAGE_USE);
        VISIT;
    }
    else if (text == "ah")
    {
        FindItemUsageVisitor visitor(bot, ItemUsage::ITEM_USAGE_AH);
        VISIT_MASK(IterateItemsMask::ITERATE_ITEMS_IN_BAGS);

        visitor = FindItemUsageVisitor(bot, ItemUsage::ITEM_USAGE_BROKEN_AH);
        VISIT_MASK(IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
    }
    else if (text == "vendor")
    {
        bool vendorAH = AI_VALUE(uint8, "bag space") > 80 && !urand(0, 10);
        FindVendorItemsVisitor visitor(bot, vendorAH);
        VISIT_MASK(IterateItemsMask::ITERATE_ITEMS_IN_BAGS);      
    }

    uint32 quality = GetChatHelper()->parseItemQuality(text);
    if (quality != MAX_ITEM_QUALITY)
    {
        FindItemsByQualityVisitor visitor(quality, count);
        VISIT;
    }

    uint32 itemClass = MAX_ITEM_CLASS, itemSubClass = 0;
    GetChatHelper()->parseItemClass(text, &itemClass, &itemSubClass);
    if (itemClass != MAX_ITEM_CLASS)
    {
        FindItemsByClassVisitor visitor(itemClass, itemSubClass);
        VISIT;
    }

    uint32 fromSlot = GetChatHelper()->parseSlot(text);
    if (fromSlot != EQUIPMENT_SLOT_END)
    {
        if ((uint8)mask & (uint8)IterateItemsMask::ITERATE_ITEMS_IN_EQUIP)
        {
            Item* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, fromSlot);
            if (item)
                found.insert(item);
        }

        FindItemBySlotVisitor visitor(bot, fromSlot);
        VISIT;
    }

    ItemIds outfit = InventoryFindOutfitItems(text);
    if (!outfit.empty())
    {
        FindItemByIdsVisitor visitor(outfit);
        VISIT;
    }

    if (found.size() == 0 && quality == MAX_ITEM_QUALITY && itemClass == MAX_ITEM_CLASS && fromSlot == EQUIPMENT_SLOT_END && outfit.empty())
    {
        FindNamedItemVisitor visitor(bot, text);
        VISIT;
    }

    RETURN_SORT_FOUND;
}

uint32 PlayerbotAI::InventoryGetItemCount(FindItemVisitor* visitor, IterateItemsMask mask)
{
    InventoryIterateItems(visitor, mask);
    uint32 count = 0;
    std::list<Item*>& items = visitor->GetResult();
    for (std::list<Item*>::iterator i = items.begin(); i != items.end(); ++i)
    {
        Item* item = *i;
        count += item->GetCount();
    }
    return count;
}

ItemIds PlayerbotAI::InventoryFindOutfitItems(std::string name)
{
    AiObjectContext* context = GetAiObjectContext();
    std::list<std::string>& outfits = AI_VALUE(std::list<std::string>&, "outfit list");
    for (std::list<std::string>::iterator i = outfits.begin(); i != outfits.end(); ++i)
    {
        std::string outfit = *i;
        if (name == InventoryParseOutfitName(outfit))
            return InventoryParseOutfitItems(outfit);
    }
    return std::set<uint32>();
}

void PlayerbotAI::AccelerateRespawn(Creature* creature, float accelMod)
{
    if (!creature)
        return;

    if (!sPlayerbotAIConfig.respawnModForPlayerBots && HasRealPlayerMaster())
        return;

    if (!sPlayerbotAIConfig.respawnModForInstances && !WorldPosition(creature).isOverworld())
        return;

    AiObjectContext* context = aiObjectContext;
    if (!accelMod)
    {
        if (!sPlayerbotAIConfig.respawnModHostile && !sPlayerbotAIConfig.respawnModNeutral)
            return;

        uint32 playersNr = AI_VALUE_LAZY(std::list<ObjectGuid>, "nearest friendly players").size()+1;


        if (playersNr <= sPlayerbotAIConfig.respawnModThreshold)
            return;

        playersNr = std::min(playersNr - sPlayerbotAIConfig.respawnModThreshold, sPlayerbotAIConfig.respawnModMax);

        accelMod = playersNr * (creature->CanAttackOnSight(bot) ? sPlayerbotAIConfig.respawnModHostile : sPlayerbotAIConfig.respawnModNeutral) * 0.01f;
    }

    if (!accelMod)
        return;

    uint32 m_respawnDelay;
    uint32 m_corpseAccelerationDecayDelay;

    if (accelMod >= 1)
    {
        m_respawnDelay = 0;
        m_corpseAccelerationDecayDelay = 0;
    }
    else
    {
        CreatureData const* data = sObjectMgr.GetCreatureData(creature->GetDbGuid());

        if (!data)
            return;

        m_respawnDelay = data->GetRandomRespawnTime() * IN_MILLISECONDS;
        m_corpseAccelerationDecayDelay = MINIMUM_LOOTING_TIME;

        uint32 totalDelay = m_respawnDelay + m_corpseAccelerationDecayDelay;

        if (m_respawnDelay < totalDelay * accelMod)
        {
            if ((m_corpseAccelerationDecayDelay- ((totalDelay * accelMod) - m_respawnDelay)) < 0)
                sLog.outError("m_corpseAccelerationDecayDelay: %d, totalDelay: %d, accelMod: %f, m_respawnDelay: %d", m_corpseAccelerationDecayDelay, totalDelay, accelMod, m_respawnDelay);

            m_corpseAccelerationDecayDelay -= (totalDelay * accelMod) - m_respawnDelay;
            m_respawnDelay = 0;
        }
        else
            m_respawnDelay -= totalDelay * accelMod;
    }

    creature->SetRespawnDelay(m_respawnDelay / IN_MILLISECONDS,true);

    if (!m_corpseAccelerationDecayDelay && creature->m_loot)
    {
        LootAccess const* lootAccess = reinterpret_cast<LootAccess const*>(creature->m_loot);

        if (lootAccess->IsLootedForAll()) //No loot left. Just despawn the corpse.
        {
            creature->RemoveCorpse();
            return;
        }

        uint32 defaultDelay = 2 * MINUTE;

        CreatureInfo const* cinfo = creature->GetCreatureInfo();

        if (cinfo->CorpseDelay)
            defaultDelay = cinfo->CorpseDelay;
        else if (sObjectMgr.IsEncounter(creature->GetEntry(), creature->GetMapId()))
        {
            // encounter boss forced decay timer to 1h
            defaultDelay = 3600;                               // TODO: maybe add that to config file
        }
        else
        {
            switch (cinfo->Rank)
            {
            case CREATURE_ELITE_RARE:
                defaultDelay = sWorld.getConfig(CONFIG_UINT32_CORPSE_DECAY_RARE);
                break;
            case CREATURE_ELITE_ELITE:
                defaultDelay = sWorld.getConfig(CONFIG_UINT32_CORPSE_DECAY_ELITE);
                break;
            case CREATURE_ELITE_RAREELITE:
                defaultDelay = sWorld.getConfig(CONFIG_UINT32_CORPSE_DECAY_RAREELITE);
                break;
            case CREATURE_ELITE_WORLDBOSS:
                defaultDelay = sWorld.getConfig(CONFIG_UINT32_CORPSE_DECAY_WORLDBOSS);
                break;
            default:
                defaultDelay = sWorld.getConfig(CONFIG_UINT32_CORPSE_DECAY_NORMAL);
                break;
            }
        }

        defaultDelay *= static_cast<uint32>(IN_MILLISECONDS) / (1+accelMod);

        //We will decrease the loot time by a factor capping at 20 seconds.
        m_corpseAccelerationDecayDelay = std::max(uint32(20 * static_cast<uint32>(IN_MILLISECONDS)), defaultDelay);
        creature->SetCorpseAccelerationDelay(m_corpseAccelerationDecayDelay);

        creature->ReduceCorpseDecayTimer();
        return;
    }
    MANGOS_ASSERT(m_corpseAccelerationDecayDelay < 24 * HOUR * static_cast<uint32>(IN_MILLISECONDS));
    creature->SetCorpseAccelerationDelay(m_corpseAccelerationDecayDelay);
}

std::list<Unit*> PlayerbotAI::GetAllHostileUnitsAroundWO(WorldObject* wo, float distanceAround)
{
    std::list<Unit*> hostileUnits;
    MaNGOS::AnyUnfriendlyUnitInObjectRangeCheck u_check(wo, distanceAround);
    MaNGOS::UnitListSearcher<MaNGOS::AnyUnfriendlyUnitInObjectRangeCheck> searcher(hostileUnits, u_check);
    Cell::VisitAllObjects(wo, searcher, distanceAround);

    //bugs out with players very rarely - returns friendly as hostile to bots

    return hostileUnits;
}

std::list<Unit*> PlayerbotAI::GetAllHostileNPCNonPetUnitsAroundWO(WorldObject* wo, float distanceAround)
{
    std::list<Unit*> hostileUnitsNonPlayers;
    for (auto hostileUnit : GetAllHostileUnitsAroundWO(wo, distanceAround))
    {
        if (!hostileUnit->IsPlayer() && !hostileUnit->IsCorpse())
        {
            if (hostileUnit->IsCreature())
            {
                Creature* creature = GetCreature(hostileUnit->GetObjectGuid());
                if (!creature || (creature && creature->IsPet()) || !sServerFacade.IsHostileTo(bot, creature))
                {
                    continue;
                }
            }

            hostileUnitsNonPlayers.push_back(hostileUnit);
        }
    }

    return hostileUnitsNonPlayers;
}

void PlayerbotAI::SendDelayedPacket(WorldSession* session, futurePackets futPackets)
{
    std::thread t([session, futPacket = std::move(futPackets)]() mutable {
        for (auto& delayedPacket : futPacket.get())
        {
            if (delayedPacket.second)
                std::this_thread::sleep_for(std::chrono::milliseconds(delayedPacket.second));

            std::unique_ptr<WorldPacket> packetPtr(new WorldPacket(delayedPacket.first));
            session->QueuePacket(std::move(packetPtr));
        }
    });

    t.detach();
}

void PlayerbotAI::SendDelayedPacket(uint32 botGuidLow, futurePackets futPackets)
{
    std::thread t([botGuidLow, futPacket = std::move(futPackets)]() mutable {
        for (auto& delayedPacket : futPacket.get())
        {
            uint32 remainingMs = delayedPacket.second;
            while (remainingMs > 0)
            {
                if (sWorld.IsStopped())
                    return;

                uint32 step = remainingMs > 200 ? 200 : remainingMs;
                std::this_thread::sleep_for(std::chrono::milliseconds(step));
                remainingMs -= step;
            }

            if (sWorld.IsStopped())
                return;

            sRandomPlayerbotMgr.QueueDelayedBotPacket(botGuidLow, std::move(delayedPacket.first));
        }
    });

    t.detach();
}

void PlayerbotAI::ReceiveDelayedPacket(futurePackets futPackets)
{
    PacketHandlingHelper* handler = &botOutgoingPacketHandlers;
    std::thread t([handler, futPackets = std::move(futPackets)]() mutable {
        for (auto& delayedPacket : futPackets.get())
        {            
            handler->AddPacket(delayedPacket.first);
            if(delayedPacket.second)
                std::this_thread::sleep_for(std::chrono::milliseconds(delayedPacket.second));
        }
        });

    t.detach();
}

PlayerbotHolder* PlayerbotAI::GetHolder() const
{
    if (sRandomPlayerbotMgr.IsRandomBot(bot))
        return &sRandomPlayerbotMgr;

    if (bot->GetMaster())
        return static_cast<Player*>(bot->GetMaster())->GetPlayerbotMgr();

    return bot->GetPlayerbotMgr();
}

std::string PlayerbotAI::InventoryParseOutfitName(std::string outfit)
{
    int pos = outfit.find("=");
    if (pos == -1) return "";
    return outfit.substr(0, pos);
}

ItemIds PlayerbotAI::InventoryParseOutfitItems(std::string text)
{
    ItemIds itemIds;

    uint8 pos = text.find("=") + 1;
    while (pos < text.size())
    {
        int endPos = text.find(',', pos);
        if (endPos == -1)
            endPos = text.size();

        std::string idC = text.substr(pos, endPos - pos);
        uint32 id = atol(idC.c_str());
        pos = endPos + 1;
        if (id)
            itemIds.insert(id);
    }

    return itemIds;
}

void PlayerbotAI::Ping(float x, float y)
{
    WorldPacket data(MSG_MINIMAP_PING, (8 + 4 + 4));
    data << bot->GetObjectGuid();
    data << x;
    data << y;

    if (bot->GetGroup())
    {
        bot->GetGroup()->BroadcastPacket(
            data,
            true, -1, bot->GetObjectGuid());
    }
    else
    {
        bot->GetSession()->SendPacket(
            data
            );
    }
}

void PlayerbotAI::Poi(float x, float y, std::string icon_name, Player* player, uint32 flags, uint32 icon, uint32 icon_data)
{
    if (!player)
        player = master;

    if (!player)
        return;

    WorldPacket data(SMSG_GOSSIP_POI, (4 + 4 + 4 + 4 + 4 + 10)); // guess size
    data << flags;
    data << x;
    data << y;
    data << icon;
    data << icon_data;
    data << icon_name;

    sServerFacade.SendPacket(player, data);
}

//Find Poison ...Natsukawa
Item* PlayerbotAI::FindPoison() const
{
   // list out items in main backpack
   for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; slot++)
   {
      Item* const pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
      if (pItem)
      {
         const ItemPrototype* const pItemProto = pItem->GetProto();

         if (!pItemProto || bot->CanUseItem(pItemProto) != EQUIP_ERR_OK)
            continue;

         if (pItemProto->Class == ITEM_CLASS_CONSUMABLE && pItemProto->SubClass == 6)
            return pItem;
      }
   }
   // list out items in other removable backpacks
   for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
   {
      const Bag* const pBag = (Bag *)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
      if (pBag)
         for (uint8 slot = 0; slot < pBag->GetBagSize(); ++slot)
         {
            Item* const pItem = bot->GetItemByPos(bag, slot);
            if (pItem)
            {
               const ItemPrototype* const pItemProto = pItem->GetProto();

               if (!pItemProto || bot->CanUseItem(pItemProto) != EQUIP_ERR_OK)
                  continue;

               if (pItemProto->Class == ITEM_CLASS_CONSUMABLE && pItemProto->SubClass == 6)
                  return pItem;
            }
         }
   }
   return NULL;
}

Item* PlayerbotAI::FindConsumable(uint32 displayId) const
{
   // list out items in main backpack
   for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; slot++)
   {
      Item* const pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
      if (pItem)
      {
         const ItemPrototype* const pItemProto = pItem->GetProto();

         if (!pItemProto || bot->CanUseItem(pItemProto) != EQUIP_ERR_OK)
            continue;

         if ((pItemProto->Class == ITEM_CLASS_CONSUMABLE || pItemProto->Class == ITEM_CLASS_TRADE_GOODS) && pItemProto->DisplayInfoID == displayId)
            return pItem;
      }
   }
   // list out items in other removable backpacks
   for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
   {
      const Bag* const pBag = (Bag *)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
      if (pBag)
         for (uint8 slot = 0; slot < pBag->GetBagSize(); ++slot)
         {
            Item* const pItem = bot->GetItemByPos(bag, slot);
            if (pItem)
            {
               const ItemPrototype* const pItemProto = pItem->GetProto();

               if (!pItemProto || bot->CanUseItem(pItemProto) != EQUIP_ERR_OK)
                  continue;

               if ((pItemProto->Class == ITEM_CLASS_CONSUMABLE || pItemProto->Class == ITEM_CLASS_TRADE_GOODS) && pItemProto->DisplayInfoID == displayId)
                  return pItem;
            }
         }
   }
   return NULL;
}

Item* PlayerbotAI::FindBandage() const
{
   auto isBandage = [](const ItemPrototype* pItemProto) -> bool {
      if (pItemProto->Class != ITEM_CLASS_CONSUMABLE)
         return false;
      // ClassicDB stores bandages with SubClass == ITEM_SUBCLASS_FOOD (5) and SpellCategory == 150 (First Aid),
      // while Hyjal Nectar also uses SubClass == 5 (SpellCategory == 59); accept ITEM_SUBCLASS_BANDAGE (7) too.
      return pItemProto->SubClass == ITEM_SUBCLASS_BANDAGE ||
         (pItemProto->SubClass == ITEM_SUBCLASS_FOOD && pItemProto->Spells[0].SpellCategory == 150);
   };

   // list out items in main backpack
   for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; slot++)
   {
      Item* const pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
      if (pItem)
      {
         const ItemPrototype* const pItemProto = pItem->GetProto();

         if (!pItemProto || bot->CanUseItem(pItemProto) != EQUIP_ERR_OK)
            continue;

         if (isBandage(pItemProto))
            return pItem;
      }
   }
   // list out items in other removable backpacks
   for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
   {
      const Bag* const pBag = (Bag *)bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
      if (pBag)
         for (uint8 slot = 0; slot < pBag->GetBagSize(); ++slot)
         {
            Item* const pItem = bot->GetItemByPos(bag, slot);
            if (pItem)
            {
               const ItemPrototype* const pItemProto = pItem->GetProto();

               if (!pItemProto || bot->CanUseItem(pItemProto) != EQUIP_ERR_OK)
                  continue;

               if (isBandage(pItemProto))
                  return pItem;
            }
         }
   }
   return nullptr;
}

static const uint32 uPriorizedSharpStoneIds[8] =
{
    ADAMANTITE_SHARPENING_DISPLAYID, FEL_SHARPENING_DISPLAYID, ELEMENTAL_SHARPENING_DISPLAYID, DENSE_SHARPENING_DISPLAYID,
    SOLID_SHARPENING_DISPLAYID, HEAVY_SHARPENING_DISPLAYID, COARSE_SHARPENING_DISPLAYID, ROUGH_SHARPENING_DISPLAYID
};

static const uint32 uPriorizedWeightStoneIds[8] =
{
    ADAMANTITE_WEIGHTSTONE_DISPLAYID, FEL_WEIGHTSTONE_DISPLAYID, ELEMENTAL_SHARPENING_DISPLAYID, DENSE_WEIGHTSTONE_DISPLAYID,
    SOLID_WEIGHTSTONE_DISPLAYID, HEAVY_WEIGHTSTONE_DISPLAYID, COARSE_WEIGHTSTONE_DISPLAYID, ROUGH_WEIGHTSTONE_DISPLAYID
};

/**
 * FindStoneFor()
 * return Item* Returns sharpening/weight stone item eligible to enchant a bot weapon
 *
 * params:weapon Item* the weap�n the function should search and return a enchanting item for
 * return nullptr if no relevant item is found in bot inventory, else return a sharpening or weight
 * stone based on the weapon subclass
 *
 */
Item* PlayerbotAI::FindStoneFor(Item* weapon) const
{
    Item* stone;
    ItemPrototype const* pProto = weapon->GetProto();
    if (pProto && pProto->Class == ITEM_CLASS_WEAPON && (pProto->SubClass == ITEM_SUBCLASS_WEAPON_SWORD || pProto->SubClass == ITEM_SUBCLASS_WEAPON_SWORD2
        || pProto->SubClass == ITEM_SUBCLASS_WEAPON_AXE || pProto->SubClass == ITEM_SUBCLASS_WEAPON_AXE2
        || pProto->SubClass == ITEM_SUBCLASS_WEAPON_DAGGER))
    {
        for (uint8 i = 0; i < countof(uPriorizedSharpStoneIds); ++i)
        {
            stone = FindConsumable(uPriorizedSharpStoneIds[i]);
            if (stone)
                return stone;
        }
    }
    else if (pProto && pProto->Class == ITEM_CLASS_WEAPON && (pProto->SubClass == ITEM_SUBCLASS_WEAPON_MACE || pProto->SubClass == ITEM_SUBCLASS_WEAPON_MACE2))
    {
        for (uint8 i = 0; i < countof(uPriorizedWeightStoneIds); ++i)
        {
            stone = FindConsumable(uPriorizedWeightStoneIds[i]);
            if (stone)
                return stone;
        }
    }

    return nullptr;
}

static const uint32 uPriorizedWizardOilIds[5] =
{
    MINOR_WIZARD_OIL, LESSER_WIZARD_OIL, BRILLIANT_WIZARD_OIL, WIZARD_OIL, SUPERIOR_WIZARD_OIL
};

static const uint32 uPriorizedManaOilIds[4] =
{
   MINOR_MANA_OIL, LESSER_MANA_OIL, BRILLIANT_MANA_OIL, SUPERIOR_MANA_OIL,
};

Item* PlayerbotAI::FindOilFor(Item* weapon) const
{
    Item* oil = nullptr;
    ItemPrototype const* pProto = weapon->GetProto();

    const std::vector<uint32> uPriorizedWizardOilIds = { MINOR_WIZARD_OIL, LESSER_WIZARD_OIL, BRILLIANT_WIZARD_OIL, WIZARD_OIL, SUPERIOR_WIZARD_OIL };
    const std::vector<uint32> uPriorizedManaOilIds = { MINOR_MANA_OIL, LESSER_MANA_OIL, BRILLIANT_MANA_OIL, SUPERIOR_MANA_OIL };

    if (pProto && (pProto->SubClass == ITEM_SUBCLASS_WEAPON_SWORD || pProto->SubClass == ITEM_SUBCLASS_WEAPON_STAFF || pProto->SubClass == ITEM_SUBCLASS_WEAPON_DAGGER))
    {
        for (uint8 i = 0; i < uPriorizedWizardOilIds.size(); i++)
        {
            oil = FindConsumable(uPriorizedWizardOilIds[i]);
            if (!oil && i < uPriorizedManaOilIds.size())
            {
                oil = FindConsumable(uPriorizedManaOilIds[i]);
            }

            if(oil)
            {
                break;
            }
        }
    }
    else if (pProto && (pProto->SubClass == ITEM_SUBCLASS_WEAPON_MACE || pProto->SubClass == ITEM_SUBCLASS_WEAPON_MACE2))
    {
        for (uint8 i = 0; i < uPriorizedManaOilIds.size(); i++)
        {
            oil = FindConsumable(uPriorizedManaOilIds[i]);
            if (!oil && i < uPriorizedWizardOilIds.size())
            {
                oil = FindConsumable(uPriorizedWizardOilIds[i]);
            }

            if (oil)
            {
                break;
            }
        }
    }

    return oil;
}

//  on self
void PlayerbotAI::ImbueItem(Item* item)
{
   ImbueItem(item, TARGET_FLAG_SELF, ObjectGuid());
}

//  item on unit
void PlayerbotAI::ImbueItem(Item* item, Unit* target)
{
   if (!target)
      return;

   ImbueItem(item, TARGET_FLAG_UNIT, target->GetObjectGuid());
}

//  item on equipped item
void PlayerbotAI::ImbueItem(Item* item, uint8 targetInventorySlot)
{
   if (targetInventorySlot >= EQUIPMENT_SLOT_END)
      return;

   Item* const targetItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, targetInventorySlot);
   if (!targetItem)
      return;

   ImbueItem(item, TARGET_FLAG_ITEM, targetItem->GetObjectGuid());
}

// generic item use method
void PlayerbotAI::ImbueItem(Item* item, uint16 targetFlag, ObjectGuid targetGUID)
{
   if (!item)
      return;

   uint8 bagIndex = item->GetBagSlot();
   uint8 slot = item->GetSlot();
   uint8 cast_count = 0;
   ObjectGuid item_guid = item->GetObjectGuid();

   uint32 spellId = 0;
   uint8 spell_index = 0;
   for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
   {
      if (item->GetProto()->Spells[i].SpellId > 0)
      {
         spellId = item->GetProto()->Spells[i].SpellId;
         spell_index = i;
         break;
      }
   }

   std::unique_ptr<WorldPacket> packet(new WorldPacket(CMSG_USE_ITEM, 20));

   *packet << bagIndex;
   *packet << slot;
   *packet << spell_index;
   *packet << targetFlag;

   if (targetFlag & (TARGET_FLAG_UNIT | TARGET_FLAG_ITEM | TARGET_FLAG_GAMEOBJECT))
      *packet << targetGUID.WriteAsPacked();

   bot->GetSession()->QueuePacket(std::move(packet));
}

void PlayerbotAI::EnchantItemT(uint32 spellid, uint8 slot, Item* item)
{
    Item* pItem = nullptr;
    if (item)
        pItem = item;
    else
        pItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);

   if (!pItem)
    return;

   if (pItem->GetSlot() != slot)
       return;

   if (pItem->GetOwner() == nullptr)
       return;

   SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(spellid);
   if (!spellInfo)
      return;

   uint32 enchantid = spellInfo->EffectMiscValue[0];
   if (!enchantid)
   {
      sLog.outError("%u: Invalid enchantid %s %s" , enchantid , " report to devs", bot->GetName());
      return;
   }

   // Every restriction the spell sets must match, not just one of them: a ring
   // otherwise passes on the sub class bit alone and gets a chest enchant.
   if ((spellInfo->EquippedItemClass >= 0 &&
        uint32(spellInfo->EquippedItemClass) != pItem->GetProto()->Class) ||
       (spellInfo->EquippedItemSubClassMask &&
        !((uint32(1) << pItem->GetProto()->SubClass) & uint32(spellInfo->EquippedItemSubClassMask))) ||
       (spellInfo->EquippedItemInventoryTypeMask &&
        !((uint32(1) << pItem->GetProto()->InventoryType) & uint32(spellInfo->EquippedItemInventoryTypeMask))))
   {

      sLog.outError("%s: items could not be enchanted, wrong item type equipped", bot->GetName());

      return;
   }

   EnchantmentSlot enchantSlot = PERM_ENCHANTMENT_SLOT;

   bot->ApplyEnchantment(pItem, enchantSlot, false);
   pItem->SetEnchantment(enchantSlot, enchantid, 0, 0);
   bot->ApplyEnchantment(pItem, enchantSlot, true);

   sLog.outDetail("%s: items was enchanted successfully!", bot->GetName());
}

uint32 PlayerbotAI::GetBuffedCount(Player* player, std::string spellname)
{
    Group* group = bot->GetGroup();
    uint32 bcount = 0;

    if (group)
    {
        for (GroupReference *gref = group->GetFirstMember(); gref; gref = gref->next())
        {
            Player* member = gref->getSource();
            if (!member || !member->IsInWorld() && member->GetMapId() != bot->GetMapId())
                continue;

            if (!member->IsInGroup(player, true))
                continue;

            if (HasAura(spellname, member))
                bcount++;
        }
    }
    return bcount;
}

bool PlayerbotAI::CanMove()
{
    if (IsPossessingRaidUnit())
        return false;

    // do not allow if not vehicle driver
    if (IsInVehicle() && !IsInVehicle(true))
    {
        return false;
    }

    if (sServerFacade.IsFrozen(bot))
    {
        return false;
    }
    if (sServerFacade.IsInRoots(bot))
    {
        return false;
    }
    if (sServerFacade.IsFeared(bot))
    {
        return false;
    }
    if (sServerFacade.IsCharmed(bot))
    {
        return false;
    }
    if (bot->IsStunned())
    {
        return false;
    }
    if (bot->HasAuraType(SPELL_AURA_SPIRIT_OF_REDEMPTION))
    {
        return false;
    }
    if (bot->IsPolymorphed())
    {
        return false;
    }
    if (bot->IsTaxiFlying())
    {
        return false;
    }
    if (sServerFacade.UnitIsDead(bot) && !bot->HasFlag(PLAYER_FLAGS, PLAYER_FLAGS_GHOST))
    {
        return false;
    }
    if (bot->IsBeingTeleported())
    {
        return false;
    }
    if (bot->hasUnitState(UNIT_STAT_CAN_NOT_REACT_OR_LOST_CONTROL))
    {
        return false;
    }
    if (bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST))
    {
        return false;
    }
    if (IsJumping())
    {
        return false;
    }
    if (bot->IsFalling())
    {
        return false;
    }

    MotionMaster& mm = *bot->GetMotionMaster();
    MovementGeneratorType currentMotion = mm.GetCurrentMovementGeneratorType();
    
    if (currentMotion == TAXI_MOTION_TYPE)
    {
        return false;
    }
    if (currentMotion == FALL_MOTION_TYPE)
    {
        return false;
    }
    return true;
}

void PlayerbotAI::StopMoving()
{
    if (bot->IsTaxiFlying())
        return;

    if (IsInVehicle())
        return;

    if (bot->IsBeingTeleportedFar())
        return;

    if (bot->GetTransport())
        bot->m_movementInfo.SetMovementFlags(MOVEFLAG_ONTRANSPORT);
    else
    {
        bot->m_movementInfo.SetMovementFlags(MOVEFLAG_NONE);
    }
    
    bot->InterruptMoving(true);

    Position pos = bot->GetPosition();

    bool airborne = bot->IsFlying() || bot->IsFreeFlying() || IsJumping() || bot->IsFalling() ||
        bot->m_movementInfo.HasMovementFlag(MOVEFLAG_FALLINGFAR) ||
        bot->m_movementInfo.HasMovementFlag(MOVEFLAG_HOVER) ||
        bot->m_movementInfo.HasMovementFlag(MOVEFLAG_LEVITATING);

    if (!bot->GetTransport() && !airborne && !bot->IsInWater() && !sServerFacade.IsUnderwater(bot))
    {
        float groundZ = pos.z;
        bot->UpdateAllowedPositionZ(pos.x, pos.y, pos.z);
        if (fabs(pos.z - groundZ) > 0.1f)
            bot->Relocate(pos.x, pos.y, pos.z, pos.o);
    }

    MovementInfo mInfo = bot->m_movementInfo;
    mInfo.ChangePosition(pos.x, pos.y, pos.z, pos.o);
    WorldPacket data(MSG_MOVE_STOP);
    data << mInfo;
    bot->GetSession()->HandleMovementOpcodes(data);

    if (bot->GetMotionMaster()->GetCurrentMovementGeneratorType())
    {
        bot->GetMotionMaster()->Clear(false, true);
        bot->GetMotionMaster()->MoveIdle();
    }
}

bool PlayerbotAI::IsInRealGuild()
{
    if (!bot->GetGuildId())
        return false;

    Guild* guild = sGuildMgr.GetGuildById(bot->GetGuildId());
    if (!guild)
        return false;

    uint32 leaderAccount = sObjectMgr.GetPlayerAccountIdByGUID(guild->GetLeaderGuid());
    if (!leaderAccount)
        return false;

    return !sPlayerbotAIConfig.IsInRandomAccountList(leaderAccount);
}

bool PlayerbotAI::HasPlayerRelation()
{
    if (HasRealPlayerMaster())
        return true;

    if (IsInRealGuild() || GuildHasOnlineRealPlayer(bot->GetGuildId()))
        return true;

    if (IsPlayerFriend())
        return true;

    if (!sRandomPlayerbotMgr.IsRandomBot(bot))
        return true;

    for (auto& p : sRandomPlayerbotMgr.GetPlayers())
    {
        if (p.second && p.second->GetSocial()->HasFriend(bot->GetObjectGuid()))
        {
            SetPlayerFriend(true);
            return true;
        }
    }

    return false;
}

void PlayerbotAI::QueueChatResponse(uint32 msgType, ObjectGuid guid1, ObjectGuid guid2, std::string message, std::string chanName, std::string name, bool noDelay, uint32 customMaxDelaySec)
{
    std::scoped_lock lock(chatRepliesMutex);
    uint32 delaySec = 0;
    if (!noDelay)
        delaySec = customMaxDelaySec > 0 ? urand(0, customMaxDelaySec) : urand(inCombat ? 15 : 10, inCombat ? 30 : 20);
    chatReplies.push(ChatQueuedReply(msgType, guid1.GetCounter(), guid2.GetCounter(), message, chanName, name, time(0) + delaySec));
}

void PlayerbotAI::QueueLlmIntent(const ai::LlmIntentRequest& req)
{
    std::lock_guard<std::mutex> lock(m_llmIntentsMutex);
    if (m_pendingLlmIntents.size() < 8)
        m_pendingLlmIntents.push_back(req);
}

void PlayerbotAI::QueueLlmIntent(uint32 botGuidLow, const ai::LlmIntentRequest& req)
{
    sRandomPlayerbotMgr.QueueBotLlmIntent(botGuidLow, req);
}

void PlayerbotAI::DrainLlmIntents()
{
    std::deque<ai::LlmIntentRequest> pending;
    {
        std::lock_guard<std::mutex> lock(m_llmIntentsMutex);
        if (m_pendingLlmIntents.empty())
            return;
        pending.swap(m_pendingLlmIntents);
    }

    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported())
        return;

    uint32 const nowSec = static_cast<uint32>(time(nullptr));

    for (ai::LlmIntentRequest const& req : pending)
    {
        switch (req.type)
        {
        case ai::LlmIntentRequest::Type::MemoryNote:
        {
            if (!req.arg.empty())
                sBotSocialMgr.AddMemory(bot->GetGUIDLow(), req.speakerGuid.GetCounter(), ai::MemoryKind::ChatNote, 4, req.arg);
            break;
        }
        case ai::LlmIntentRequest::Type::AffinityNudge:
        {
            int8 const clampedDelta = std::clamp<int8>(req.delta, -5, 5);
            if (clampedDelta != 0 && req.speakerGuid.IsPlayer() && req.speakerGuid != bot->GetObjectGuid())
            {
                Player* sp = sObjectAccessor.FindPlayer(req.speakerGuid);
                bool const isHuman = (sp && sp->isRealPlayer());
                sBotSocialMgr.RecordInteraction(bot->GetGUIDLow(), req.speakerGuid.GetCounter(), clampedDelta,
                    ai::SOCIAL_FLAG_NONE, req.arg.empty() ? "chat" : req.arg, isHuman);
            }
            break;
        }
        case ai::LlmIntentRequest::Type::InviteSpeaker:
        {
            if (nowSec - m_lastLlmIntentActionAtSec < 60)
                break;
            if (!bot->IsAlive() || bot->IsInCombat() || bot->InBattleGround() || bot->InBattleGroundQueue())
                break;
            if (HasRealPlayerMaster() || !CanAcquireGoalLease(ai::GoalTier::QuestAndGather))
                break;
            if (Group* grp = bot->GetGroup())
            {
                if (grp->IsFull() || !grp->IsLeader(bot->GetObjectGuid()))
                    break;
            }
            if (!req.speakerGuid.IsPlayer() || req.speakerGuid == bot->GetObjectGuid())
                break;

            Player* speaker = sObjectAccessor.FindPlayer(req.speakerGuid);
            if (!speaker || !speaker->IsInWorld() || !speaker->IsAlive() || speaker->GetTeam() != bot->GetTeam())
                break;
            if (speaker->GetGroup() || speaker->GetGroupInvite() || speaker->InBattleGround())
                break;
            if (std::abs(static_cast<int32>(bot->GetLevel()) - static_cast<int32>(speaker->GetLevel())) > 10)
                break;
            if (!speaker->GetPlayerbotAI() && !GetSecurity()->CheckLevelFor(PlayerbotSecurityLevel::PLAYERBOT_SECURITY_INVITE, true, speaker))
                break;

            m_lastLlmIntentActionAtSec = nowSec;
            ObjectGuid const speakerGuid = speaker->GetObjectGuid();
            std::string const speakerName = speaker->GetName();
            bool const isSpeakerHuman = speaker->isRealPlayer();

            RunInWorldThread([speakerGuid, speakerName](Player* inviter)
            {
                Player* target = sObjectMgr.GetPlayer(speakerGuid);
                if (!inviter || !target || !inviter->IsInWorld() || !target->IsInWorld())
                    return;
                if (target->GetGroup() || target->GetGroupInvite() || inviter->GetTeam() != target->GetTeam())
                    return;
                if (Group* grp = inviter->GetGroup(); grp && (grp->IsFull() || !grp->IsLeader(inviter->GetObjectGuid())))
                    return;

                WorldPacket p;
                uint32 rolesMask = 0;
                p << speakerName;
                p << rolesMask;
                inviter->GetSession()->HandleGroupInviteOpcode(p);
            });

            sBotSocialMgr.RecordInteraction(bot->GetGUIDLow(), speakerGuid.GetCounter(), 3, ai::Friend, "invited from chat", isSpeakerHuman);
            break;
        }
        case ai::LlmIntentRequest::Type::OfferService:
        {
            if (nowSec - m_lastLlmIntentActionAtSec < 60)
                break;
            if (!bot->IsAlive() || bot->IsInCombat() || bot->InBattleGround())
                break;
            if (!req.speakerGuid.IsPlayer() || req.speakerGuid == bot->GetObjectGuid())
                break;

            Player* speaker = sObjectAccessor.FindPlayer(req.speakerGuid);
            if (!speaker || !speaker->IsInWorld() || !speaker->IsAlive() || speaker->GetTeam() != bot->GetTeam())
                break;
            if (speaker->GetMapId() != bot->GetMapId() || speaker->GetInstanceId() != bot->GetInstanceId())
                break;
            if (bot->GetDistance(speaker) > 35.0f)
                break;

            std::string svc = req.arg;
            for (char& c : svc)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

            bool validService = false;
            bool isBuffService = false;
            if (svc.find("water") != std::string::npos || svc.find("food") != std::string::npos || svc.find("drink") != std::string::npos)
                validService = (bot->getClass() == CLASS_MAGE);
            else if (svc.find("portal") != std::string::npos || svc.find("port") != std::string::npos)
                validService = (bot->getClass() == CLASS_MAGE && bot->GetLevel() >= 40);
            else if (svc.find("summon") != std::string::npos)
                validService = (bot->getClass() == CLASS_WARLOCK && bot->GetLevel() >= 20);
            else if (svc.find("enchant") != std::string::npos)
                validService = bot->HasSkill(SKILL_ENCHANTING);
            else if (svc.find("lockpick") != std::string::npos || svc.find("lockbox") != std::string::npos)
                validService = (bot->getClass() == CLASS_ROGUE && bot->HasSkill(SKILL_LOCKPICKING));
            else if (svc.find("buff") != std::string::npos)
            {
                validService = (bot->getClass() == CLASS_PRIEST || bot->getClass() == CLASS_MAGE ||
                                bot->getClass() == CLASS_DRUID || bot->getClass() == CLASS_PALADIN);
                isBuffService = validService;
            }

            if (!validService)
                break;

            m_lastLlmIntentActionAtSec = nowSec;
            if (isBuffService && bot->GetDistance(speaker) <= 30.0f)
                DoSpecificAction("buff", Event("llm offer service", "", speaker), true);

            sBotSocialMgr.RecordInteraction(bot->GetGUIDLow(), speaker->GetGUIDLow(), 4, ai::TrustedCrafter,
                "offered " + svc, speaker->isRealPlayer());
            sBotSocialMgr.AddMemory(bot->GetGUIDLow(), speaker->GetGUIDLow(), ai::MemoryKind::ChatNote, 5,
                "Offered " + svc + " to " + std::string(speaker->GetName()));
            break;
        }
        default:
            break;
        }
    }
}

bool PlayerbotAI::PlayAttackEmote(float chanceMultiplier)
{
    auto group = bot->GetGroup();
    if (group) chanceMultiplier /= (group->GetMembersCount() - 1);
    if ((float)urand(0, 10000) * chanceMultiplier < sPlayerbotAIConfig.attackEmoteChance * 10000.0f && bot->IsInCombat())
    {
        std::vector<uint32> sounds;
        sounds.push_back(TEXTEMOTE_OPENFIRE);
        sounds.push_back(305);
        sounds.push_back(307);
        PlaySound(sounds[urand(0, sounds.size() - 1)]);
        return true;
    }

    return false;
}

void PlayerbotAI::QueuePacket(WorldPacket& pkt)
{
    std::unique_ptr<WorldPacket> packet(new WorldPacket(pkt.GetOpcode()));
    *packet = pkt;
    bot->GetSession()->QueuePacket(std::move(packet));
}

float PlayerbotAI::GetLevelFloat() const
{
    float level = bot->GetLevel();

    uint32 nextLevelXp = bot->GetUInt32Value(PLAYER_NEXT_LEVEL_XP);

    if (!nextLevelXp)
        return level;

    uint32 xp = bot->GetUInt32Value(PLAYER_XP);

    while (xp > nextLevelXp)
    {
        level++;
        xp -= nextLevelXp;

        nextLevelXp = sObjectMgr.GetXPForLevel(level);
    }

    level += float(xp) / float(nextLevelXp);

    return level;
}

bool PlayerbotAI::CanSpellClick(Player* bot, uint32 entry)
{
    return false;
}

bool PlayerbotAI::CanSpellClick(ObjectGuid guid) const
{
    return false;
}

bool PlayerbotAI::HandleSpellClick(uint32 entry) 
{
    return false;
}

bool PlayerbotAI::HandleSpellClick(ObjectGuid guid)
{
    return false;
}
