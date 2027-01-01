#include "Config/Config.h"

#include "playerbot/playerbot.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/PlayerbotFactory.h"
#include "strategy/values/LastMovementValue.h"
#include "strategy/values/MaintenanceValues.h"
#include "strategy/values/PossibleTargetsValue.h"
#include "strategy/actions/MovementActions.h"
#include "strategy/actions/BattleGroundTactics.h"
#include "strategy/actions/PlayerServiceAction.h"
#include "Accounts/AccountMgr.h"
#include "Globals/ObjectMgr.h"
#include "Database/DatabaseEnv.h"
#include "PlayerbotAI.h"
#include "Entities/Player.h"
#include "playerbot/AiFactory.h"
#include "PlayerbotCommandServer.h"
#include "MemoryMonitor.h"

#include "Grids/GridNotifiers.h"
#include "Maps/GridDefines.h"
#include "Maps/BotSenseState.h"
#include "MotionGenerators/MoveMap.h"

#ifdef MANGOSBOT_TWO
#include "Vmap/VMapFactory.h"
#include "Vmap/VMapManager2.h"
#else
#include "vmap/VMapFactory.h"
#include "vmap/VMapManager2.h"
#endif

#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"
#include "FleeManager.h"
#include "playerbot/ServerFacade.h"

#include "BattleGround/BattleGround.h"
#include "BattleGround/BattleGroundMgr.h"
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
#include "BattleGround/BattleGroundAV.h"
#endif

#ifdef GenerateBotTests
#include "strategy/tests/TestRegistry.h"
#include "strategy/tests/TravelProbe.h"
#endif
#include "Chat/ChannelMgr.h"
#include "Guilds/GuildMgr.h"
#include "GameEvents/GameEventMgr.h"
#include "World/WorldState.h"
#include "PlayerbotLoginMgr.h"
#include "Entities/Transports.h"

#ifndef MANGOSBOT_ZERO
#ifdef CMANGOS
#include "Arena/ArenaTeam.h"
#endif
#ifdef MANGOS
#include "ArenaTeam.h"
#endif
#endif

#include "playerbot/TravelMgr.h"
#include "playerbot/PlayerbotLLMInterface.h"
#include "playerbot/PlayerbotTextMgr.h"
#include "strategy/actions/SayAction.h"
#include <future>
#include <iomanip>
#include <float.h>

#if PLATFORM == PLATFORM_WINDOWS
#include "windows.h"
#include "psapi.h"
#endif

using namespace ai;
using namespace MaNGOS;

INSTANTIATE_SINGLETON_1(RandomPlayerbotMgr);

#ifdef CMANGOS
#include <boost/thread/thread.hpp>
#endif

#ifdef MANGOS
class PrintStatsThread: public ACE_Task <ACE_MT_SYNCH>
{
public:
    int svc(void) { sRandomPlayerbotMgr.PrintStats(); return 0; }
};
#endif
#ifdef CMANGOS
void PrintStatsThread(uint32 requesterGuid)
{
    sRandomPlayerbotMgr.PrintStats(requesterGuid);
}
#endif

void activatePrintStatsThread(uint32 requesterGuid)
{
#ifdef MANGOS
    PrintStatsThread *thread = new PrintStatsThread();
    thread->activate();
#endif
#ifdef CMANGOS
    boost::thread t(PrintStatsThread, requesterGuid);
    t.detach();
#endif
}

#ifdef MANGOS
class CheckBgQueueThread : public ACE_Task <ACE_MT_SYNCH>
{
public:
    int svc(void) { sRandomPlayerbotMgr.CheckBgQueue(); return 0; }
};
#endif
#ifdef CMANGOS
void CheckBgQueueThread()
{
    sRandomPlayerbotMgr.CheckBgQueue();
}
#endif

void activateCheckBgQueueThread()
{
#ifdef MANGOS
    CheckBgQueueThread *thread = new CheckBgQueueThread();
    thread->activate();
#endif
#ifdef CMANGOS
    boost::thread t(CheckBgQueueThread);
    t.detach();
#endif
}

#ifdef MANGOS
class CheckLfgQueueThread : public ACE_Task <ACE_MT_SYNCH>
{
public:
    int svc(void) { sRandomPlayerbotMgr.CheckLfgQueue(); return 0; }
};
#endif
#ifdef CMANGOS
void CheckLfgQueueThread()
{
    sRandomPlayerbotMgr.CheckLfgQueue();
}
#endif

void activateCheckLfgQueueThread()
{
#ifdef MANGOS
    CheckLfgQueueThread *thread = new CheckLfgQueueThread();
    thread->activate();
#endif
#ifdef CMANGOS
    boost::thread t(CheckLfgQueueThread);
    t.detach();
#endif
}

#ifdef MANGOS
class CheckPlayersThread : public ACE_Task <ACE_MT_SYNCH>
{
public:
    int svc(void) { sRandomPlayerbotMgr.CheckPlayers(); return 0; }
};
#endif
#ifdef CMANGOS
void CheckPlayersThread()
{
    sRandomPlayerbotMgr.CheckPlayers();
}
#endif

void activateCheckPlayersThread()
{
#ifdef MANGOS
    CheckPlayersThread *thread = new CheckPlayersThread();
    thread->activate();
#endif
#ifdef CMANGOS
    boost::thread t(CheckPlayersThread);
    t.detach();
#endif
}

class botPIDImpl
{
public:
    botPIDImpl(double dt, double max, double min, double Kp, double Ki, double Kd);
    ~botPIDImpl();
    double calculate(double setpoint, double pv);
    void adjust(double Kp, double Ki, double Kd) { _Kp = Kp; _Ki = Ki; _Kd = Kd; }
    void reset() { _integral = 0; }

private:
    double _dt;
    double _max;
    double _min;
    double _Kp;
    double _Ki;
    double _Kd;
    double _pre_error;
    double _integral;
};


botPID::botPID(double dt, double max, double min, double Kp, double Ki, double Kd)
{
    pimpl = new botPIDImpl(dt, max, min, Kp, Ki, Kd);
}
void botPID::adjust(double Kp, double Ki, double Kd)
{
    pimpl->adjust(Kp, Ki, Kd);
}
void botPID::reset()
{
    pimpl->reset();
}
double botPID::calculate(double setpoint, double pv)
{
    return pimpl->calculate(setpoint, pv);
}
botPID::~botPID()
{
    delete pimpl;
}


/**
 * Implementation
 */
botPIDImpl::botPIDImpl(double dt, double max, double min, double Kp, double Ki, double Kd) :
    _dt(dt),
    _max(max),
    _min(min),
    _Kp(Kp),
    _Ki(Ki),
    _Kd(Kd),
    _pre_error(0),
    _integral(0)
{
}

double botPIDImpl::calculate(double setpoint, double pv)
{

    // Calculate error
    double error = setpoint - pv;

    // Proportional term
    double Pout = _Kp * error;

    // Integral term
    _integral += error * _dt;

    double Iout = _Ki * _integral;

    // Derivative term
    double derivative = (error - _pre_error) / _dt;
    double Dout = _Kd * derivative;

    // Calculate total output
    double output = Pout + Iout + Dout;

    // Restrict to max/min
    if (output > _max)
    {
        output = _max;
        _integral -= error * _dt; //Stop integral buildup at max
    }
    else if (output < _min)
    {
        output = _min;
        _integral -= error * _dt; //Stop integral buildup at min
    }

    // Save error to previous error
    _pre_error = error;

    return output;
}

botPIDImpl::~botPIDImpl()
{
}

RandomPlayerbotMgr::RandomPlayerbotMgr() 
: PlayerbotHolder()
, processTicks(0)
, loginProgressBar(NULL)
{
    if (sPlayerbotAIConfig.enabled && sPlayerbotAIConfig.randomBotAutologin)
    {
        sPlayerbotCommandServer.Start();
        PrepareTeleportCache();

        for (int i = BG_BRACKET_ID_FIRST; i < MAX_BATTLEGROUND_BRACKETS; ++i)
        {
            for (int j = BATTLEGROUND_QUEUE_AV; j < MAX_BATTLEGROUND_QUEUE_TYPES; ++j)
            {
                BgPlayers[j][i][0] = 0;
                BgPlayers[j][i][1] = 0;
                BgBots[j][i][0] = 0;
                BgBots[j][i][1] = 0;
                BgHealers[j][i][0] = 0;
                BgHealers[j][i][1] = 0;
                ArenaBots[j][i][0][0] = 0;
                ArenaBots[j][i][0][1] = 0;
                ArenaBots[j][i][1][0] = 0;
                ArenaBots[j][i][1][1] = 0;
                NeedBots[j][i][0] = false;
                NeedBots[j][i][1] = false;
            }
        }

        //1) Proportional: Amount activity is adjusted based on diff being above or below wanted diff. (100 wanted diff & 0.1 p = 150 diff = -5% activity)
        //2) Integral: Same as proportional but builds up each tick. (100 wanted diff & 0.01 i = 150 diff = -0.5% activity each tick)
        //3) Derative: Based on speed of diff. (+5 diff last tick & 0.05 d = -0.25% activity)
        pid.adjust(0.05,0.001,0.05);
        BgCheckTimer = 0;
        LfgCheckTimer = 0;
        PlayersCheckTimer = 0;
        EventTimeSyncTimer = 0;
        OfflineGroupBotsTimer = 0;
        guildsDeleted = false;
        arenaTeamsDeleted = false;

        std::list<uint32> availableBots = GetBots();

        for (auto& bot : availableBots)
        {
            if(GetEventValue(bot,"login"))
                SetEventValue(bot, "login", 0, 0);
        }

#ifndef MANGOSBOT_ZERO
        // load random bot team members
        auto results = CharacterDatabase.PQuery("SELECT guid FROM arena_team_member");
        if (results)
        {
            sLog.outString("Loading arena team bot members...");
            do
            {
                Field* fields = results->Fetch();
                uint32 lowguid = fields[0].GetUInt32();
                arenaTeamMembers.push_back(lowguid);
            } while (results->NextRow());
        }
#endif
        // sync event timers
        SyncEventTimers();

        for (uint32 i = 0; i < sMapStore.GetNumRows(); ++i)
        {
            if (!sMapStore.LookupEntry(i))
                continue;

            uint32 mapId = sMapStore.LookupEntry(i)->MapID;
            facingFix[mapId] = {};
        }

        showLoginWarning = true;
    }
}

RandomPlayerbotMgr::~RandomPlayerbotMgr()
{
}

int RandomPlayerbotMgr::GetMaxAllowedBotCount()
{
    return GetEventValue(0, "bot_count");
}

inline void print_line(Unit* bot, const std::vector<std::pair<int, int>> line, bool is_sqDist_greater_200)
{
    std::ostringstream out;
    out << bot->GetName() << ",";
    out << std::fixed << std::setprecision(1);
    out << "\"LINESTRING(";
    for (auto& p : line)
    {
        out << p.first << " " << p.second << (&p == &line.back() ? "" : ",");
    }    
    out << ")\",";
    out << bot->GetOrientation() << ",";
    out << std::to_string(bot->getRace()) << ",";
    out << std::to_string(bot->getClass()) << ",";
    out << (is_sqDist_greater_200 ? "1" : "0");
    sPlayerbotAIConfig.logRaw("player_paths.csv", out.str());
}

inline void print_path(Unit* bot, std::vector<std::pair<int, int>>& log)
{
    std::vector<std::pair<int, int>> line;

    std::pair<int, int> lastP = {0, 0};

    for (auto& p : log)
    {
        if (lastP.first && lastP.second && pow(lastP.first - p.first, 2) + pow(lastP.second - p.second, 2) > 200 * 200)
        {
            if (line.size()>1)
                print_line(bot, line, false);      //Print previous path.
            print_line(bot, {lastP, p}, true); //Print jump.
            line.clear();
        }
        line.push_back(p);
        lastP = p;
    }
    if (line.size() > 1)
        print_line(bot, line, false); //Print remaining path.
}

namespace
{
    struct LiveMapSample
    {
        uint32 mapId = 0;
        float x = 0.0f;
        float y = 0.0f;
        uint32 flags = 0;
        uint32 level = 0;
        time_t written = 0;
    };

    std::unordered_map<uint32, LiveMapSample> liveMapSamples;
    time_t liveMapLastSample = 0;

    void AppendLiveMapRow(std::string& buffer, std::unordered_set<uint32>& seen, Player* bot, const std::string& timestamp, time_t now)
    {
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported())
            return;

        if (!seen.insert(bot->GetObjectGuid().GetCounter()).second)
            return;

        PlayerbotAI* ai = bot->GetPlayerbotAI();
        bool isBot = ai && !ai->IsRealPlayer();
        uint32 flags = 0;
        if (bot->IsInCombat()) flags |= 1;
        if (bot->IsDead()) flags |= bot->GetCorpse() ? 4 : 2;
        if (bot->GetGroup()) flags |= 8;
        if (ai && ai->AllowActivity(ALL_ACTIVITY)) flags |= 16;
        if (ai && !ai->IsActive()) flags |= 32;
        if (bot->IsTaxiFlying()) flags |= 64;
        if (ai && ai->GetAiObjectContext()->GetValue<bool>("manual bool", "is running test")->Get()) flags |= 128;

        uint32 guid = bot->GetObjectGuid().GetCounter();
        LiveMapSample& last = liveMapSamples[guid];
        float dx = bot->GetPositionX() - last.x;
        float dy = bot->GetPositionY() - last.y;
        bool changed = last.written == 0 || last.mapId != bot->GetMapId() || last.flags != flags || last.level != bot->GetLevel() || dx * dx + dy * dy > 4.0f;
        if (!changed && now - last.written < 60)
            return;

        last.mapId = bot->GetMapId();
        last.x = bot->GetPositionX();
        last.y = bot->GetPositionY();
        last.flags = flags;
        last.level = bot->GetLevel();
        last.written = now;

        uint32 zoneId = 0, areaId = 0;
        bot->GetZoneAndAreaId(zoneId, areaId);

        std::ostringstream out;
        out << timestamp << "+00," << now << "," << guid << "," << bot->GetName() << "," << (isBot ? 1 : 0) << ",";
        out << sPlayerbotAIConfig.LocationColumns(bot, true) << ",";
        out << std::fixed << std::setprecision(2) << bot->GetOrientation() << ",";
        out << zoneId << "," << areaId << "," << bot->GetLevel() << ",";
        out << std::setprecision(0) << bot->GetHealthPercent() << "," << bot->GetPowerPercent() << ",";
        out << flags << ",";
        out << (bot->GetGroup() ? bot->GetGroup()->GetLeaderGuid().GetCounter() : 0) << ",";
        out << bot->GetMoney() << "\n";
        buffer += out.str();
    }
}

void RandomPlayerbotMgr::LogLiveMapPositions()
{
    if (!sPlayerbotAIConfig.hasLog("bot_positions.csv"))
        return;

    time_t now = time(nullptr);
    if (now - liveMapLastSample < (time_t)sPlayerbotAIConfig.liveMapSampleSec)
        return;
    liveMapLastSample = now;

    std::string timestamp = sPlayerbotAIConfig.GetTimestampStr();
    std::string buffer;
    std::unordered_set<uint32> seen;

    if (sPlayerbotAIConfig.randomBotAutologin)
        ForEachPlayerbot([&](Player* bot) { AppendLiveMapRow(buffer, seen, bot, timestamp, now); });

    for (auto i : GetPlayers())
    {
        AppendLiveMapRow(buffer, seen, i.second, timestamp, now);
        if (i.second && i.second->GetPlayerbotMgr())
            i.second->GetPlayerbotMgr()->ForEachPlayerbot([&](Player* bot) { AppendLiveMapRow(buffer, seen, bot, timestamp, now); });
    }

    sPlayerbotAIConfig.logRaw("bot_positions.csv", buffer);
}

void RandomPlayerbotMgr::LogPlayerLocation()
{
    botCount = 0;
    activeBots = 0;
    if (sPlayerbotAIConfig.randomBotAutologin)
    {
        ForEachPlayerbot([&](Player* bot) {
            if (bot->GetPlayerbotAI())
            {

                botCount++;
                if (bot->GetPlayerbotAI()->AllowActivity(ALL_ACTIVITY))
                {
                    activeBots++;
                }
            }
        });
    }

    for (auto i : GetPlayers())
    {
        Player* bot = i.second;
        if (!bot)
            continue;
        if (bot->GetPlayerbotAI())
        {
            botCount++;
            if (bot->GetPlayerbotAI()->AllowActivity(ALL_ACTIVITY))
                activeBots++;
        }
    }

    if (sPlayerbotAIConfig.hasLog("player_location.csv"))
    {
        try
        {
            sPlayerbotAIConfig.openLog("player_location.csv", "w");

            if (sPlayerbotAIConfig.hasLog("player_route.csv"))
                sPlayerbotAIConfig.openLog("player_route.csv", "w");

            if (sPlayerbotAIConfig.randomBotAutologin)
            {
                ForEachPlayerbot([&](Player* bot) {
                    std::ostringstream out;
                    out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
                    out << "RND" << ",";
                    out << bot->GetName() << ",";
                    out << std::fixed << std::setprecision(2);
                    WorldPosition(bot).printWKT(out);
                    out << bot->GetOrientation() << ",";
                    out << std::to_string(bot->getRace()) << ",";
                    out << std::to_string(bot->getClass()) << ",";
                    out << bot->GetMapId() << ",";
                    out << bot->GetLevel() << ",";
                    out << bot->GetHealth() << ",";
                    out << bot->GetPowerPercent() << ",";
                    out << bot->GetMoney() << ",";

                    if (bot->GetPlayerbotAI())
                    {
                        out << std::to_string(uint8(bot->GetPlayerbotAI()->GetGrouperType())) << ",";
                        out << std::to_string(uint8(bot->GetPlayerbotAI()->GetGuilderType())) << ",";
                        out << (bot->GetPlayerbotAI()->AllowActivity(ALL_ACTIVITY) ? "active" : "inactive") << ",";
                        out << (bot->GetPlayerbotAI()->IsActive() ? "active" : "delay") << ",";
                        out << bot->GetPlayerbotAI()->HandleRemoteCommand("state") << ",";
                        PlayerbotAI* ai = bot->GetPlayerbotAI();
                        AiObjectContext* context = ai->GetAiObjectContext();

                        out << (AI_VALUE(bool, "should get money") ? "should get money" : "has enough money") << ",";

                        if (sPlayerbotAIConfig.hasLog("player_route.csv") && WorldPosition(bot))
                        {
                            LastMovement& lastMove = AI_VALUE(LastMovement&, "last movement");

                            std::vector<PathNodePoint> fullPath = lastMove.lastPath.getPath();

                            if (!fullPath.empty())
                            {
                                std::vector<std::pair<std::vector<WorldPosition>, bool>> splitPath;

                                bool currentWalkable = fullPath[0].isWalkable();
                                std::vector<WorldPosition> currentSegment;
                                currentSegment.push_back(fullPath[0].point);

                                for (size_t i = 1; i < fullPath.size(); i++)
                                {
                                    bool walkable = fullPath[i].isWalkable();

                                    if (walkable != currentWalkable)
                                    {
                                        // End current segment, start new one beginning with the last point
                                        splitPath.push_back({currentSegment, currentWalkable});
                                        currentSegment.clear();
                                        currentSegment.push_back(fullPath[i - 1].point); // shared junction point
                                        currentWalkable = walkable;
                                    }

                                    currentSegment.push_back(fullPath[i].point);
                                }

                                splitPath.push_back({currentSegment, currentWalkable});

                                uint32 segmentNr = 0;

                                for (auto& [segement, walkable] : splitPath)
                                {
                                    segmentNr++;
                                    std::ostringstream out;
                                    out << bot->GetName() << ",";
                                    out << std::fixed << std::setprecision(1);

                                    out << segmentNr << ",";

                                    WorldPosition().printWKT(segement, out, 1, false);

                                    out << bot->GetOrientation() << ",";
                                    out << std::to_string(bot->getRace()) << ",";
                                    out << std::to_string(bot->getClass()) << ",";
                                    out << (walkable ? "1" : "0") << ",";
                                    out << lastMove.moveEvent.getSource();
                                    sPlayerbotAIConfig.logRaw("player_route.csv", out.str());
                                }
                            }
                        }
                    }
                    else
                    {
                        out << 0 << "," << 0 << ",err,err,err,err,";
                    }

                    out << (bot->IsInCombat() ? "combat" : "safe") << ",";
                    out << (bot->IsDead() ? (bot->GetCorpse() ? "ghost" : "dead") : "alive") << ",";

                    if (bot->GetGroup())
                        WorldPosition(bot).printWKT({bot, sObjectMgr.GetPlayer(bot->GetGroup()->GetLeaderGuid())}, out, 1);

                    sPlayerbotAIConfig.logRaw("player_location.csv", out.str());

                    PlayerbotAI* heartbeatAi = bot->GetPlayerbotAI();
                    if (sPlayerbotAIConfig.hasLog("bot_heartbeat.csv") && heartbeatAi && heartbeatAi->HasStrategy("debug heartbeat", BotState::BOT_STATE_NON_COMBAT))
                    {
                        std::ostringstream hb;
                        hb << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
                        hb << bot->GetName() << ",";
                        hb << bot->GetLevel() << ",";
                        hb << bot->GetHealth() << ",";
                        hb << bot->GetPowerPercent() << ",";
                        hb << (bot->IsInCombat() ? "combat" : "non-combat") << ",";
                        WorldPosition(bot).printWKT(hb);
                        hb << sPlayerbotAIConfig.LocationColumns(bot, true);

                        sPlayerbotAIConfig.logRaw("bot_heartbeat.csv", hb.str());
                    }

                    if (sPlayerbotAIConfig.hasLog("player_paths.csv") && WorldPosition(bot))
                    {
                        auto& botMoveLog = playerBotMoveLog[bot->GetObjectGuid().GetCounter()];

                        std::pair<int32, int32> curDisplayPos = std::make_pair(WorldPosition(bot).getDisplayX(), WorldPosition(bot).getDisplayY());

                        botMoveLog.push_back(curDisplayPos);

                        if (botMoveLog.size() > 100)
                        {
                            print_path(bot, botMoveLog);
                            botMoveLog.clear();
                            botMoveLog.push_back(curDisplayPos); //Start next path at current position.
                        }
                    }
                });
            }

            for (auto i : GetPlayers())
            {
                Player* bot = i.second;
                if (!bot)
                    continue;

                std::ostringstream out;
                out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
                out << "PLR" << ",";
                out << bot->GetName() << ",";
                out << std::fixed << std::setprecision(2);
                WorldPosition(bot).printWKT(out);
                out << bot->GetOrientation() << ",";
                out << std::to_string(bot->getRace()) << ",";
                out << std::to_string(bot->getClass()) << ",";
                out << bot->GetMapId() << ",";
                out << bot->GetLevel() << ",";
                out << bot->GetHealth() << ",";
                out << bot->GetPowerPercent() << ",";
                out << bot->GetMoney() << ",";
                if (bot->GetPlayerbotAI())
                {
                    out << std::to_string(uint8(bot->GetPlayerbotAI()->GetGrouperType())) << ",";
                    out << std::to_string(uint8(bot->GetPlayerbotAI()->GetGuilderType())) << ",";
                    out << (bot->GetPlayerbotAI()->AllowActivity(ALL_ACTIVITY) ? "active" : "inactive") << ",";
                    out << (bot->GetPlayerbotAI()->IsActive() ? "active" : "delay") << ",";
                    out << bot->GetPlayerbotAI()->HandleRemoteCommand("state") << ",";
                    PlayerbotAI* ai = bot->GetPlayerbotAI();
                    AiObjectContext* context = ai->GetAiObjectContext();

                    out << (AI_VALUE(bool, "should get money") ? "should get money" : "has enough money") << ",";
                }
                else
                {
                    out << 0 << "," << 0 << ",player,player,player,player,";
                }

                out << (bot->IsInCombat() ? "combat" : "safe") << ",";
                out << (bot->IsDead() ? (bot->GetCorpse() ? "ghost" : "dead") : "alive") << ",";

                if (bot->GetGroup())
                    WorldPosition(bot).printWKT({bot, sObjectMgr.GetPlayer(bot->GetGroup()->GetLeaderGuid())}, out, 1);

                sPlayerbotAIConfig.logRaw("player_location.csv", out.str());

                if (sPlayerbotAIConfig.hasLog("player_paths.csv") && WorldPosition(bot))
                {
                    auto& botMoveLog = playerBotMoveLog[bot->GetObjectGuid().GetCounter()];

                    std::pair<int32, int32> curDisplayPos = std::make_pair(WorldPosition(bot).getDisplayX(), WorldPosition(bot).getDisplayY());

                    botMoveLog.push_back(curDisplayPos);

                    if (botMoveLog.size() > 100)
                    {
                        print_path(bot, botMoveLog);
                        botMoveLog.clear();
                        botMoveLog.push_back(curDisplayPos); //Start next path at current position.
                    }
                }
            }
        }
        catch (...)
        {
            return;
            //This is to prevent some thread-unsafeness. Crashes would happen if bots get added or removed.
            //We really don't care here. Just skip a log. Making this thread-safe is not worth the effort.
        }
    }
    if (sPlayerbotAIConfig.hasLog("transport.csv"))
    {
        sPlayerbotAIConfig.openLog("transport.csv", "w");
        sPlayerbotAIConfig.log("transport.csv", "ts,name,entry,point,o,mapId,guid,passengers");
        for (auto& [mapId, map] : sMapMgr.Maps())
        {
            for (auto& transport : WorldPosition(map->GetId(), 1, 1).getTransports())
            {
                std::ostringstream out;
                out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
                if (transport->GetName() == nullptr || transport->GetName()[0] == '\0')
                {
                    GameObjectInfo const* data = sGOStorage.LookupEntry<GameObjectInfo>(transport->GetEntry());
                    out << data->name << ",";
                }
                else
                    out << transport->GetName() << ",";

                out << transport->GetEntry() << ",";
                out << std::fixed << std::setprecision(2);
                WorldPosition(transport).printWKT(out);
                out << transport->GetOrientation() << ",";
                out << transport->GetMapId() << ",";
                out << transport->GetGUIDLow() << ",";
                out << transport->GetPassengers().size();

                sPlayerbotAIConfig.log("transport.csv", "%s", out.str().c_str());
            }
        }
    }
}

#ifdef GenerateBotTests
void RandomPlayerbotMgr::AutoTestTick()
{
    const uint32 interval = sPlayerbotAIConfig.autoTestIntervalMin * 60;
    if (!interval)
        return;

    const std::vector<std::string>& smoke = sPlayerbotAIConfig.autoTestSmokeTests;
    const std::string& sample = sPlayerbotAIConfig.autoTestSample;
    if (smoke.empty() && sample.empty())
        return;

    const time_t now = time(nullptr);
    if (!AutoTestTimer)
    {
        AutoTestTimer = now;
        return;
    }

    if (now - AutoTestTimer < interval)
        return;

    AutoTestTimer = now;

    const uint32 unfinished = GetUnfinishedTestCount();
    if (unfinished)
    {
        sLog.outString("[AutoTest] tick skipped (%u test(s) pending or running)", unfinished);
        return;
    }

    std::vector<std::string> retry;
    retry.swap(AutoTestRetry);

    for (const auto& done : TakeTestResultsSince(AutoTestResultsSeen))
    {
        if (std::find(smoke.begin(), smoke.end(), done.testName) == smoke.end())
            continue;

        if (done.result == "PASS")
        {
            AutoTestRetried.erase(std::remove(AutoTestRetried.begin(), AutoTestRetried.end(), done.testName), AutoTestRetried.end());
            continue;
        }

        if (std::find(AutoTestRetried.begin(), AutoTestRetried.end(), done.testName) != AutoTestRetried.end())
            continue;

        AutoTestRetried.push_back(done.testName);
        retry.push_back(done.testName);
    }

    std::vector<std::string> planned;
    std::ostringstream names;
    auto plan = [&](const std::string& testName)
    {
        if (std::find(planned.begin(), planned.end(), testName) != planned.end())
            return;

        if (!TestRegistry::HasTest(testName))
        {
            sLog.outError("[AutoTest] '%s' is not a registered test: skipped", testName.c_str());
            return;
        }

        planned.push_back(testName);
        if (planned.size() > 1)
            names << ", ";
        names << testName;
    };

    for (const std::string& testName : retry)
        plan(testName);

    const uint32 smokePerTick = sPlayerbotAIConfig.autoTestSmokePerTick;
    uint32 smokePicked = 0;
    for (size_t visited = 0; visited < smoke.size() && smokePicked < smokePerTick; ++visited)
    {
        const std::string& testName = smoke[AutoTestSmokeCursor % smoke.size()];
        ++AutoTestSmokeCursor;

        const size_t before = planned.size();
        plan(testName);
        if (planned.size() > before)
            ++smokePicked;
    }

    for (const std::string& testName : planned)
    {
        std::list<std::string> messages = HandlePlayerbotCommand("runtest " + testName, nullptr, SEC_PLAYER);
        for (const std::string& message : messages)
            if (message.find("Queued ") != 0)
                sLog.outError("[AutoTest] %s: %s", testName.c_str(), message.c_str());
    }

    if (!sample.empty())
    {
        std::list<std::string> messages = HandlePlayerbotCommand("runtest " + sample, nullptr, SEC_PLAYER);
        for (const std::string& message : messages)
            if (message.find("Queued ") != 0)
                sLog.outError("[AutoTest] sample '%s': %s", sample.c_str(), message.c_str());
    }

    std::ostringstream tick;
    tick << "[AutoTest] tick: queued " << planned.size() << " test(s)";
    if (!planned.empty())
        tick << ": " << names.str();
    if (!sample.empty())
        tick << " + sample '" << sample << "'";

    sLog.outString("%s", tick.str().c_str());
}
#endif

void RandomPlayerbotMgr::UpdateAIInternal(uint32 elapsed, bool minimal)
{
#ifdef MEMORY_MONITOR
    sMemoryMonitor.LogCount(sConfig.GetStringDefault("LogsDir") + "/" + "memory.csv");
    sMemoryMonitor.SampleDiagnostics();
#endif

    if (sPlayerbotAIConfig.enabled)
    {
        LogLiveMapPositions();
        DrainDelayedBotPackets();
    }

    if (!sPlayerbotAIConfig.randomBotAutologin || !sPlayerbotAIConfig.enabled)
        return;

    if (sPlayerbotAIConfig.IsPartyBotOnly())
        return;

#ifdef GenerateBotTests
    if (sPlayerbotAIConfig.startupRunTestsPending)
    {
        sPlayerbotAIConfig.startupRunTestsPending = false;

        for (const std::string& runTestParam : sPlayerbotAIConfig.startupRunTests)
        {
            std::list<std::string> messages = HandlePlayerbotCommand("runtest " + runTestParam, nullptr, SEC_PLAYER);
            for (const std::string& message : messages)
                sLog.outString("[Config RunTest] %s", message.c_str());
        }
    }

    AutoTestTick();
#endif

    if (!playersLevel)
        playersLevel = sPlayerbotAIConfig.syncLevelNoPlayer;

    ScaleBotActivity();
    if (sPlayerbotAIConfig.asyncBotLogin)
    {
        auto pmo = sPerformanceMonitor.start(PERF_MON_RNDBOT, "AsyncBotLogin");
        sPlayerBotLoginMgr.Update(players);
        pmo.reset();
    }

    uint32 maxAllowedBotCount = GetEventValue(0, "bot_count");
    if (!maxAllowedBotCount || ((uint32)maxAllowedBotCount < sPlayerbotAIConfig.minRandomBots || (uint32)maxAllowedBotCount > sPlayerbotAIConfig.maxRandomBots))
    {
        maxAllowedBotCount = urand(sPlayerbotAIConfig.minRandomBots, sPlayerbotAIConfig.maxRandomBots);
        SetEventValue(0, "bot_count", maxAllowedBotCount,
            urand(sPlayerbotAIConfig.randomBotCountChangeMinInterval, sPlayerbotAIConfig.randomBotCountChangeMaxInterval));
    }

    std::list<uint32> availableBots = GetBots();    
    uint32 availableBotCount = availableBots.size();
    uint32 onlineBotCount = GetPlayerbotsAmount();
    
    SetAIInternalUpdateDelay(sPlayerbotAIConfig.randomBotUpdateInterval);

    auto pmo = sPerformanceMonitor.start(PERF_MON_RNDBOT,
        onlineBotCount < maxAllowedBotCount ? "RandomPlayerbotMgr::Login" : "RandomPlayerbotMgr::UpdateAIInternal");

    if (time(nullptr) > (EventTimeSyncTimer + 30))
        SaveCurTime();

    if (availableBotCount < maxAllowedBotCount && !sWorld.IsShutdowning())
    {
        bool logInAllowed = true;
        if (sPlayerbotAIConfig.randomBotLoginWithPlayer)
        {
            logInAllowed = !players.empty();
        }

        if (logInAllowed)
        {
            AddRandomBots();
        }
    }

    if (sPlayerbotAIConfig.syncLevelWithPlayers && players.size())
    {
        if (time(nullptr) > (PlayersCheckTimer + 60))
            CheckPlayers();
    }

    if (sPlayerbotAIConfig.randomBotJoinLfg && players.size())
    {
        if (time(nullptr) > (LfgCheckTimer + 30))
            CheckLfgQueue();
    }

    if (sPlayerbotAIConfig.randomBotJoinBG/* && players.size()*/)
    {
        if (time(nullptr) > (BgCheckTimer + 30))
            CheckBgQueue();
    }

    if (sPlayerbotAIConfig.worldPvpDefenseEnabled)
        ProcessZoneAttacks();

    if (time(nullptr) >= kazzakAliveCheckTimer)
    {
        kazzakAliveCheckTimer = time(nullptr) + 2;
        TravelMgr::UpdateLordKazzakAliveState();
    }

    if (sPlayerbotAIConfig.capitalDungeonLfmEnabled)
        capitalDungeonLfmMgr.Update();

    if (sPlayerbotAIConfig.capitalRaidLfmEnabled)
        capitalRaidLfmMgr.Update();

    if (sPlayerbotAIConfig.worldEventsEnabled)
        ProcessWorldEvents();

    if (sPlayerbotAIConfig.capitalGateDuelsEnabled)
        ProcessCapitalGateDuels();

    if (sPlayerbotAIConfig.playerServicesEnabled)
        ProcessPlayerServicesTick();

    if (sPlayerbotAIConfig.llmReactiveChat)
    {
        ProcessLivingWorldCrowds();
        if (sPlayerbotAIConfig.llmEnabled > 0 && !players.empty())
        {
            ProcessReactiveHumanLevelUps();
            ProcessReactiveDungeonDowntime();
        }
    }

    if (sPlayerbotAIConfig.llmEnabled > 0 && !players.empty())
    {
        if (sPlayerbotAIConfig.llmAmbientGeneralMinSec > 0)
        {
            ProcessAmbientGeneralChat();
            if (sPlayerbotAIConfig.avEpicTactics)
                ProcessAmbientAvChat();
        }
        if (sPlayerbotAIConfig.llmAmbientGuildMinSec > 0)
            ProcessAmbientGuildChat();
    }

    if (time(nullptr) > (OfflineGroupBotsTimer + 5) && players.size())
        AddOfflineGroupBots();

    uint32 updateBots = sPlayerbotAIConfig.randomBotsPerInterval == 0 ? UINT32_MAX : sPlayerbotAIConfig.randomBotsPerInterval;

    //Update bots
    for (auto bot : availableBots)
    {
        if (GetPlayerBot(bot))
        {
            if (ProcessBot(bot))
                updateBots--;

            if (!updateBots)
                break;
        }
    }

    uint32 maxLogins = sPlayerbotAIConfig.randomBotsMaxLoginsPerInterval;

    //Log in bots
    if (sRandomPlayerbotMgr.GetDatabaseDelay("CharacterDatabase") < 10 * IN_MILLISECONDS && !sPlayerbotAIConfig.asyncBotLogin && onlineBotCount < maxAllowedBotCount && maxLogins > 0)
    {
        for (auto bot : availableBots)
        {
            if (GetPlayerBot(bot))
                continue;

            bool hasCachedEvents;
            {
                std::lock_guard<std::mutex> guard(eventCacheLock);
                hasCachedEvents = !eventCache[bot].empty();
            }

            if (hasCachedEvents && GetEventValue(bot, "login"))
            {
                onlineBotCount++;
                continue;
            }

            if (GetEventValue(bot, "login"))
                onlineBotCount++;

            if (onlineBotCount >= maxAllowedBotCount)
                break;

            if (ProcessBot(bot)) {
                --maxLogins;
            }

            if (maxLogins == 0)
                break;
        }
    }

    LoginFreeBots();

    //sLog.outString("[char %d, bot %d]", CharacterDatabase.m_threadBody->m_sqlQueue.size(), CharacterDatabase.m_threadBody->m_sqlQueue.size());
   
    LogPlayerLocation();

    DelayedFacingFix();

    if (time(nullptr) > (MirrorAhTimer + 10))
    {
        MirrorAhTimer = time(nullptr);
        MirrorAh();
    }

    for (auto& [mapId, map] : sMapMgr.Maps())
    {
        sPerformanceMonitor.Init(map->GetId(), map->GetInstanceId());
    }

    //Ping character database.
    CharacterDatabase.AsyncPQuery(&RandomPlayerbotMgr::DatabasePing, sWorld.GetCurrentMSTime(), std::string("CharacterDatabase"), "SELECT 1");

    PlayerbotHolder::UpdateAIInternal(elapsed, minimal);
}

void RandomPlayerbotMgr::QueueDelayedBotPacket(uint32 botGuidLow, WorldPacket&& packet)
{
    std::lock_guard<std::mutex> guard(delayedBotPacketsMutex);
    if (pendingDelayedBotPackets.size() < 256)
        pendingDelayedBotPackets.emplace_back(botGuidLow, std::move(packet));
}

void RandomPlayerbotMgr::DrainDelayedBotPackets()
{
    std::vector<std::pair<uint32, WorldPacket>> packets;
    {
        std::lock_guard<std::mutex> guard(delayedBotPacketsMutex);
        if (pendingDelayedBotPackets.empty())
            return;
        packets.swap(pendingDelayedBotPackets);
    }

    if (sWorld.IsStopped())
        return;

    for (auto& entry : packets)
    {
        Player* bot = sObjectAccessor.FindPlayer(ObjectGuid(HIGHGUID_PLAYER, entry.first));
        if (!bot || !bot->IsInWorld())
            continue;

        WorldSession* session = bot->GetSession();
        if (!session)
            continue;

        session->QueuePacket(std::make_unique<WorldPacket>(std::move(entry.second)));
    }
}

void RandomPlayerbotMgr::ProcessAmbientGeneralChat()
{
    if (!sPlayerbotAIConfig.llmEnabled || !sPlayerbotAIConfig.llmAmbientGeneralMinSec)
        return;

    if (players.empty() || sWorld.IsStopped() || sWorld.IsShutdowning())
        return;

    if (sPlayerbotAIConfig.llmBlockedReplyChannels.count(static_cast<uint32>(ChatChannelSource::SRC_GENERAL)))
        return;

    struct AmbientTarget
    {
        uint32 zoneId = 0;
        Team team = TEAM_NONE;
        std::string channelName;
        ChannelAcces* channelAcces = nullptr;
    };

    std::map<uint64, AmbientTarget> targets;
    for (auto const& [guid, plr] : players)
    {
        if (!plr || !plr->IsInWorld() || !plr->GetMap() || plr->GetMap()->Instanceable() || plr->InBattleGround())
            continue;

        uint32 zoneId = plr->GetZoneId();
        Team team = plr->GetTeam();
        if (!zoneId || team == TEAM_NONE)
            continue;

        uint64 key = (static_cast<uint64>(zoneId) << 32) | static_cast<uint64>(team);
        if (targets.count(key))
            continue;

        ChannelMgr* cMgr = channelMgr(team);
        if (!cMgr)
            continue;

        for (auto const& [chanKey, channel] : cMgr->GetChannels())
        {
            if (!channel || channel->GetChannelId() != ChatChannelId::GENERAL)
                continue;

            ChannelAcces* chna = reinterpret_cast<ChannelAcces*>(channel);
            if (chna->IsOn(plr->GetObjectGuid()))
            {
                targets[key] = { zoneId, team, channel->GetName(), chna };
                break;
            }
        }
    }

    if (targets.empty())
        return;

    const time_t now = time(nullptr);
    const uint32 minSec = sPlayerbotAIConfig.llmAmbientGeneralMinSec;
    const uint32 maxSec = std::max(minSec, sPlayerbotAIConfig.llmAmbientGeneralMaxSec);

    for (auto const& [key, target] : targets)
    {
        auto timerIt = ambientGeneralNextTime.find(key);
        if (timerIt == ambientGeneralNextTime.end())
        {
            // First time observing a real player in this zone: schedule a quick initial opener (20-60s).
            uint32 initMax = std::min<uint32>(60, maxSec);
            uint32 initMin = std::min<uint32>(20, initMax);
            ambientGeneralNextTime[key] = now + urand(initMin, initMax);
            continue;
        }

        if (now < timerIt->second)
            continue;

        if (PlayerbotLLMInterface::SecondsSinceChannelActivity(CHAT_MSG_CHANNEL, target.channelName) < 60)
        {
            timerIt->second = now + urand(45, 90);
            continue;
        }

        timerIt->second = now + urand(minSec, maxSec);

        std::vector<Player*> candidates;
        ForEachPlayerbot([&](Player* bot)
        {
            if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsInCombat() || bot->IsBeingTeleported() || bot->InBattleGround())
                return;

            if (bot->GetTeam() != target.team || bot->GetZoneId() != target.zoneId)
                return;

            PlayerbotAI* ai = bot->GetPlayerbotAI();
            if (!ai || ai->HasRealPlayerMaster() || ai->HasStrategy("silent", BotState::BOT_STATE_NON_COMBAT))
                return;

            if (!ai->HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) && sPlayerbotAIConfig.llmEnabled != 3)
                return;

            if (!target.channelAcces->IsOn(bot->GetObjectGuid()))
                return;

            candidates.push_back(bot);
        });

        if (candidates.empty())
            continue;

        uint32 lastSpeaker = 0;
        auto lastIt = lastAmbientSpeakerByZone.find(key);
        if (lastIt != lastAmbientSpeakerByZone.end())
            lastSpeaker = lastIt->second;

        if (candidates.size() > 1 && lastSpeaker != 0)
        {
            candidates.erase(
                std::remove_if(candidates.begin(), candidates.end(),
                    [lastSpeaker](Player* b) { return b->GetGUIDLow() == lastSpeaker; }),
                candidates.end());
        }

        Player* speaker = candidates[urand(0, candidates.size() - 1)];
        lastAmbientSpeakerByZone[key] = speaker->GetGUIDLow();

        std::map<std::string, std::string> placeholders;
        // Pass speaker for both sender & receiver so <receiver name> is non-empty and
        // LLMResponseDeletePattern (<receiver name>:) never turns into a bare ":".
        ChatReplyAction::GetAIChatPlaceholders(placeholders, speaker, speaker);
        ChatReplyAction::GetAIChatPlaceholders(placeholders, speaker, "bot");
        placeholders["<channel name>"] = "in the general channel";

        AreaTableEntry const* zoneEntry = GetAreaEntryByAreaID(target.zoneId);
        bool isCapitalCity = zoneEntry && ((zoneEntry->flags & AREA_FLAG_CAPITAL) != 0);

        PlayerbotAI* speakerAi = speaker->GetPlayerbotAI();
        std::string persona = speakerAi->GetAiObjectContext()->GetValue<std::string>("manual saved string", "llmdefaultprompt")->Get();
        if (sPlayerbotAIConfig.llmPersonasEnabled && persona.empty())
            persona = PlayerbotLLMInterface::BuildBotPersonaPrompt(speaker->GetGUIDLow(), speaker->getRace(), speaker->getClass(), speaker->GetLevel(), true);

        bool const darkmoonActive = sGameEventMgr.IsActiveEvent(4) || sGameEventMgr.IsActiveEvent(5) ||
            sGameEventMgr.IsActiveEvent(23) || sGameEventMgr.IsActiveEvent(26) || sGameEventMgr.IsActiveEvent(28) || sGameEventMgr.IsActiveEvent(37);
        bool const fishingActive = sGameEventMgr.IsActiveEvent(14) || sGameEventMgr.IsActiveEvent(15) || sGameEventMgr.IsActiveEvent(34);
        bool const winterVeilActive = sGameEventMgr.IsActiveEvent(2) || sGameEventMgr.IsActiveEvent(21);

        std::string topicPrompt = PlayerbotLLMInterface::BuildAmbientGeneralTopicPrompt(
            speaker->getClass(), speaker->GetLevel(), isCapitalCity, darkmoonActive, fishingActive, winterVeilActive);

        std::map<std::string, std::string> jsonFill;
        jsonFill["<pre prompt>"] = sPlayerbotAIConfig.llmAmbientGeneralPrompt + (persona.empty() ? "" : (" " + persona));
        jsonFill["<prompt>"] = topicPrompt;
        jsonFill["<post prompt>"] = sPlayerbotAIConfig.llmPostPrompt;
        jsonFill["<context>"] = "";

        for (auto& prompt : jsonFill)
            prompt.second = PlayerbotTextMgr::GetReplacePlaceholders(prompt.second, placeholders);

        for (auto& prompt : jsonFill)
            prompt.second = PlayerbotLLMInterface::SanitizeForJson(prompt.second);

        for (auto& placeholder : placeholders)
            placeholder.second = PlayerbotLLMInterface::SanitizeForJson(placeholder.second);

        std::string startPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseStartPattern, placeholders);
        std::string endPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseEndPattern, placeholders);
        std::string deletePattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseDeletePattern, placeholders);
        std::string splitPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseSplitPattern, placeholders);

        std::string json = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmApiJson, jsonFill);
        json = PlayerbotTextMgr::GetReplacePlaceholders(json, placeholders);

        // Refresh channel activity without blocking bot-to-bot replies to this opener.
        PlayerbotLLMInterface::TouchChannelActivity(CHAT_MSG_CHANNEL, target.channelName, false);

        bool debug = speakerAi->HasStrategy("debug llm", BotState::BOT_STATE_NON_COMBAT);
        WorldPacket chatTemplate = ChatReplyAction::GetPacketTemplate(CMSG_MESSAGECHAT, CHAT_MSG_CHANNEL, speaker, nullptr, target.channelName);
        WorldPacket emoteTemplate;
        WorldPacket systemTemplate = ChatReplyAction::GetPacketTemplate(CMSG_MESSAGECHAT, CHAT_MSG_WHISPER, speaker, speaker);

        futurePackets futPackets = std::async(std::launch::async, ChatReplyAction::GenerateResponsePackets,
            json, chatTemplate, emoteTemplate, systemTemplate, startPattern, endPattern, deletePattern, splitPattern, debug, 0u);

        PlayerbotAI::SendDelayedPacket(speaker->GetGUIDLow(), std::move(futPackets));
    }
}

void RandomPlayerbotMgr::ProcessAmbientAvChat()
{
#if defined(MANGOSBOT_ZERO) && defined(CMANGOS)
    if (!sPlayerbotAIConfig.llmEnabled || !sPlayerbotAIConfig.llmAmbientGeneralMinSec || !sPlayerbotAIConfig.avEpicTactics)
        return;

    if (players.empty() || sWorld.IsStopped() || sWorld.IsShutdowning())
        return;

    if (sPlayerbotAIConfig.llmBlockedReplyChannels.count(static_cast<uint32>(ChatChannelSource::SRC_BATTLEGROUND)))
        return;

    struct AmbientAvTarget
    {
        BattleGroundAV const* avBg = nullptr;
        uint32 instanceId = 0;
        Team team = TEAM_NONE;
    };

    std::map<uint64, AmbientAvTarget> targets;
    for (auto const& [guid, plr] : players)
    {
        if (!plr || !plr->IsInWorld() || !plr->InBattleGround())
            continue;

        BattleGround* bg = plr->GetBattleGround();
        if (!bg || bg->GetTypeId() != BATTLEGROUND_AV || bg->GetStatus() != STATUS_IN_PROGRESS)
            continue;

        BattleGroundAV const* avBg = static_cast<BattleGroundAV const*>(bg);
        if (!avBg->IsEpicAvMode())
            continue;

        Team const team = plr->GetTeam();
        if (team == TEAM_NONE)
            continue;

        uint32 const instId = bg->GetInstanceId();
        uint64 const key = (static_cast<uint64>(instId) << 32) | static_cast<uint64>(team);
        if (!targets.count(key))
            targets[key] = { avBg, instId, team };
    }

    if (targets.empty())
        return;

    time_t const now = time(nullptr);
    uint32 const minSec = std::max<uint32>(120u, sPlayerbotAIConfig.llmAmbientGeneralMinSec);
    uint32 const maxSec = std::max<uint32>(240u, std::max<uint32>(minSec, sPlayerbotAIConfig.llmAmbientGeneralMaxSec));

    for (auto const& [key, target] : targets)
    {
        auto timerIt = ambientAvNextTime.find(key);
        if (timerIt == ambientAvNextTime.end())
        {
            ambientAvNextTime[key] = now + urand(45, 90);
            continue;
        }

        if (now < timerIt->second)
            continue;

        if (PlayerbotLLMInterface::SecondsSinceChannelActivity(CHAT_MSG_BATTLEGROUND, "") < 60)
        {
            timerIt->second = now + urand(45, 90);
            continue;
        }

        timerIt->second = now + urand(minSec, maxSec);

        std::vector<Player*> candidates;
        ForEachPlayerbot([&](Player* bot)
        {
            if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsBeingTeleported() || !bot->InBattleGround())
                return;

            if (bot->GetTeam() != target.team || bot->GetBattleGround() != target.avBg)
                return;

            Group* grp = bot->GetGroup();
            if (!grp || !grp->IsBattleGroup())
                return;

            PlayerbotAI* ai = bot->GetPlayerbotAI();
            if (!ai || ai->HasRealPlayerMaster() || ai->HasStrategy("silent", BotState::BOT_STATE_NON_COMBAT))
                return;

            if (!ai->HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) && sPlayerbotAIConfig.llmEnabled != 3)
                return;

            candidates.push_back(bot);
        });

        if (candidates.empty())
            continue;

        uint32 lastSpeaker = 0;
        auto lastIt = lastAmbientSpeakerByAv.find(key);
        if (lastIt != lastAmbientSpeakerByAv.end())
            lastSpeaker = lastIt->second;

        if (candidates.size() > 1 && lastSpeaker != 0)
        {
            candidates.erase(
                std::remove_if(candidates.begin(), candidates.end(),
                    [lastSpeaker](Player* b) { return b->GetGUIDLow() == lastSpeaker; }),
                candidates.end());
        }

        Player* speaker = candidates[urand(0, candidates.size() - 1)];
        lastAmbientSpeakerByAv[key] = speaker->GetGUIDLow();

        std::map<std::string, std::string> placeholders;
        ChatReplyAction::GetAIChatPlaceholders(placeholders, speaker, speaker);
        ChatReplyAction::GetAIChatPlaceholders(placeholders, speaker, "bot");
        placeholders["<channel name>"] = "in battleground chat";

        PlayerbotAI* speakerAi = speaker->GetPlayerbotAI();
        std::string persona = speakerAi->GetAiObjectContext()->GetValue<std::string>("manual saved string", "llmdefaultprompt")->Get();
        if (sPlayerbotAIConfig.llmPersonasEnabled && persona.empty())
            persona = PlayerbotLLMInterface::BuildBotPersonaPrompt(speaker->GetGUIDLow(), speaker->getRace(), speaker->getClass(), speaker->GetLevel(), true);

        std::string const avContext = PlayerbotAI::BuildAvBattleContextPrompt(speaker);
        if (!avContext.empty())
            persona = persona.empty() ? avContext : (persona + " " + avContext);

        std::string const topicPrompt = "Post one brief, casual battleground (/bg) tactical callout or reaction based on the current Alterac Valley fight (pushing, defending, Korrak, Snowfall, scraps, mines, cavalry, or summoning). Keep it under 110 characters, natural WoW player tone.";

        std::map<std::string, std::string> jsonFill;
        jsonFill["<pre prompt>"] = sPlayerbotAIConfig.llmAmbientGeneralPrompt + (persona.empty() ? "" : (" " + persona));
        jsonFill["<prompt>"] = topicPrompt;
        jsonFill["<post prompt>"] = sPlayerbotAIConfig.llmPostPrompt;
        jsonFill["<context>"] = "";

        for (auto& prompt : jsonFill)
            prompt.second = PlayerbotTextMgr::GetReplacePlaceholders(prompt.second, placeholders);

        for (auto& prompt : jsonFill)
            prompt.second = PlayerbotLLMInterface::SanitizeForJson(prompt.second);

        for (auto& placeholder : placeholders)
            placeholder.second = PlayerbotLLMInterface::SanitizeForJson(placeholder.second);

        std::string startPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseStartPattern, placeholders);
        std::string endPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseEndPattern, placeholders);
        std::string deletePattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseDeletePattern, placeholders);
        std::string splitPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseSplitPattern, placeholders);

        std::string json = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmApiJson, jsonFill);
        json = PlayerbotTextMgr::GetReplacePlaceholders(json, placeholders);

        PlayerbotLLMInterface::TouchChannelActivity(CHAT_MSG_BATTLEGROUND, "", false);

        bool debug = speakerAi->HasStrategy("debug llm", BotState::BOT_STATE_NON_COMBAT);
        WorldPacket chatTemplate = ChatReplyAction::GetPacketTemplate(CMSG_MESSAGECHAT, CHAT_MSG_BATTLEGROUND, speaker, nullptr);
        WorldPacket emoteTemplate;
        WorldPacket systemTemplate = ChatReplyAction::GetPacketTemplate(CMSG_MESSAGECHAT, CHAT_MSG_WHISPER, speaker, speaker);

        futurePackets futPackets = std::async(std::launch::async, ChatReplyAction::GenerateResponsePackets,
            json, chatTemplate, emoteTemplate, systemTemplate, startPattern, endPattern, deletePattern, splitPattern, debug, 0u);

        PlayerbotAI::SendDelayedPacket(speaker->GetGUIDLow(), std::move(futPackets));
    }
#endif
}

void RandomPlayerbotMgr::ProcessAmbientGuildChat()
{
    if (!sPlayerbotAIConfig.llmEnabled || !sPlayerbotAIConfig.llmAmbientGuildMinSec)
        return;

    if (players.empty() || sWorld.IsStopped() || sWorld.IsShutdowning())
        return;

    if (sPlayerbotAIConfig.llmBlockedReplyChannels.count(static_cast<uint32>(ChatChannelSource::SRC_GUILD)))
        return;

    std::set<uint32> activeGuildIds;
    for (auto const& [guid, plr] : players)
    {
        if (!plr || !plr->IsInWorld())
            continue;

        if (uint32 gid = plr->GetGuildId())
            activeGuildIds.insert(gid);
    }

    if (activeGuildIds.empty())
        return;

    const time_t now = time(nullptr);
    const uint32 minSec = sPlayerbotAIConfig.llmAmbientGuildMinSec;
    const uint32 maxSec = std::max(minSec, sPlayerbotAIConfig.llmAmbientGuildMaxSec);

    bool const darkmoonActive = sGameEventMgr.IsActiveEvent(4) || sGameEventMgr.IsActiveEvent(5) ||
        sGameEventMgr.IsActiveEvent(23) || sGameEventMgr.IsActiveEvent(26) || sGameEventMgr.IsActiveEvent(28) || sGameEventMgr.IsActiveEvent(37);
    bool const fishingActive = sGameEventMgr.IsActiveEvent(14) || sGameEventMgr.IsActiveEvent(15) || sGameEventMgr.IsActiveEvent(34);
    bool const winterVeilActive = sGameEventMgr.IsActiveEvent(2) || sGameEventMgr.IsActiveEvent(21);

    for (uint32 guildId : activeGuildIds)
    {
        Guild* guild = sGuildMgr.GetGuildById(guildId);
        if (!guild)
            continue;

        auto timerIt = ambientGuildNextTime.find(guildId);
        if (timerIt == ambientGuildNextTime.end())
        {
            uint32 initMax = std::min<uint32>(90, maxSec);
            uint32 initMin = std::min<uint32>(35, initMax);
            ambientGuildNextTime[guildId] = now + urand(initMin, initMax);
            continue;
        }

        if (now < timerIt->second)
            continue;

        std::string const guildChanKey = std::to_string(guildId);
        if (PlayerbotLLMInterface::SecondsSinceChannelActivity(CHAT_MSG_GUILD, guildChanKey) < 90)
        {
            timerIt->second = now + urand(60, 120);
            continue;
        }

        timerIt->second = now + urand(minSec, maxSec);

        std::vector<Player*> candidates;
        ForEachPlayerbot([&](Player* bot)
        {
            if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsInCombat() || bot->IsBeingTeleported() || bot->InBattleGround())
                return;

            if (bot->GetGuildId() != guildId)
                return;

            PlayerbotAI* ai = bot->GetPlayerbotAI();
            if (!ai || ai->HasRealPlayerMaster() || ai->HasStrategy("silent", BotState::BOT_STATE_NON_COMBAT))
                return;

            if (!ai->HasStrategy("ai chat", BotState::BOT_STATE_NON_COMBAT) && sPlayerbotAIConfig.llmEnabled != 3)
                return;

            candidates.push_back(bot);
        });

        if (candidates.empty())
            continue;

        uint32 lastSpeaker = 0;
        auto lastIt = lastAmbientSpeakerByGuild.find(guildId);
        if (lastIt != lastAmbientSpeakerByGuild.end())
            lastSpeaker = lastIt->second;

        if (candidates.size() > 1 && lastSpeaker != 0)
        {
            candidates.erase(
                std::remove_if(candidates.begin(), candidates.end(),
                    [lastSpeaker](Player* b) { return b->GetGUIDLow() == lastSpeaker; }),
                candidates.end());
        }

        Player* speaker = candidates[urand(0, candidates.size() - 1)];
        lastAmbientSpeakerByGuild[guildId] = speaker->GetGUIDLow();

        std::map<std::string, std::string> placeholders;
        ChatReplyAction::GetAIChatPlaceholders(placeholders, speaker, speaker);
        ChatReplyAction::GetAIChatPlaceholders(placeholders, speaker, "bot");
        placeholders["<channel name>"] = "in guild chat";

        PlayerbotAI* speakerAi = speaker->GetPlayerbotAI();
        std::string persona = speakerAi->GetAiObjectContext()->GetValue<std::string>("manual saved string", "llmdefaultprompt")->Get();
        if (sPlayerbotAIConfig.llmPersonasEnabled && persona.empty())
            persona = PlayerbotLLMInterface::BuildBotPersonaPrompt(speaker->GetGUIDLow(), speaker->getRace(), speaker->getClass(), speaker->GetLevel(), true);

        std::string const guildContext = PlayerbotAI::BuildGuildContextPrompt(speaker);
        if (!guildContext.empty())
            persona = persona.empty() ? guildContext : (persona + " " + guildContext);

        bool const inDungeon = (speaker->GetMap() && speaker->GetMap()->IsDungeon());
        std::string topicPrompt = PlayerbotLLMInterface::BuildAmbientGuildTopicPrompt(
            speaker->getClass(), speaker->GetLevel(), inDungeon, guild->GetName(), darkmoonActive, fishingActive, winterVeilActive);

        std::map<std::string, std::string> jsonFill;
        jsonFill["<pre prompt>"] = sPlayerbotAIConfig.llmAmbientGuildPrompt + (persona.empty() ? "" : (" " + persona));
        jsonFill["<prompt>"] = topicPrompt;
        jsonFill["<post prompt>"] = sPlayerbotAIConfig.llmPostPrompt;
        jsonFill["<context>"] = "";

        for (auto& prompt : jsonFill)
            prompt.second = PlayerbotTextMgr::GetReplacePlaceholders(prompt.second, placeholders);

        for (auto& prompt : jsonFill)
            prompt.second = PlayerbotLLMInterface::SanitizeForJson(prompt.second);

        for (auto& placeholder : placeholders)
            placeholder.second = PlayerbotLLMInterface::SanitizeForJson(placeholder.second);

        std::string startPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseStartPattern, placeholders);
        std::string endPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseEndPattern, placeholders);
        std::string deletePattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseDeletePattern, placeholders);
        std::string splitPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseSplitPattern, placeholders);

        std::string json = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmApiJson, jsonFill);
        json = PlayerbotTextMgr::GetReplacePlaceholders(json, placeholders);

        PlayerbotLLMInterface::TouchChannelActivity(CHAT_MSG_GUILD, guildChanKey, false);

        bool debug = speakerAi->HasStrategy("debug llm", BotState::BOT_STATE_NON_COMBAT);
        WorldPacket chatTemplate = ChatReplyAction::GetPacketTemplate(CMSG_MESSAGECHAT, CHAT_MSG_GUILD, speaker, nullptr);
        WorldPacket emoteTemplate;
        WorldPacket systemTemplate = ChatReplyAction::GetPacketTemplate(CMSG_MESSAGECHAT, CHAT_MSG_WHISPER, speaker, speaker);

        futurePackets futPackets = std::async(std::launch::async, ChatReplyAction::GenerateResponsePackets,
            json, chatTemplate, emoteTemplate, systemTemplate, startPattern, endPattern, deletePattern, splitPattern, debug, 0u);

        PlayerbotAI::SendDelayedPacket(speaker->GetGUIDLow(), std::move(futPackets));
    }
}

namespace
{
    struct DuelGateSpot
    {
        uint32 mapId;
        float x;
        float y;
        float z;
        Team team;
        uint32 homeZoneA;
        uint32 homeZoneB;
    };

    static DuelGateSpot const kDuelGateSpots[] = {
        { 0, -9150.0f,  360.0f,  89.0f, ALLIANCE, 1519, 12 },   // Stormwind Main Gate (Elwynn Forest)
        { 0, -5075.0f, -792.0f, 495.1f, ALLIANCE, 1537,  1 },   // Gates of Ironforge (Dun Morogh)
        { 1,  1336.0f, -4372.0f, 26.2f, HORDE,    1637, 14 },   // Orgrimmar Front Gate (Durotar)
    };

    bool HasLowDurabilityOrBrokenWeapon(Player const* bot)
    {
        if (!sPlayerbotAIConfig.livingEconomyOverhaul || !bot)
            return false;

        if (ai::CanRepairValue::HasBrokenEquippedWeapon(bot))
            return true;

        uint32 totalMaxDur = 0;
        uint32 totalCurDur = 0;
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            Item const* eqItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!eqItem)
                continue;
            uint32 const maxDur = eqItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
            if (!maxDur)
                continue;
            totalMaxDur += maxDur;
            totalCurDur += eqItem->GetUInt32Value(ITEM_FIELD_DURABILITY);
        }
        return totalMaxDur > 0 && (totalCurDur * 100u / totalMaxDur) < 40u;
    }

    bool DispatchTemporaryTravelSpot(Player* bot, WorldPosition const& destPos, uint32 durationSec, std::string const& condTag)
    {
        if (!bot || !bot->GetPlayerbotAI() || !bot->GetPlayerbotAI()->GetAiObjectContext())
            return false;

        AiObjectContext* context = bot->GetPlayerbotAI()->GetAiObjectContext();
        TravelTarget* target = context->GetValue<TravelTarget*>("travel target")->Get();
        if (!target)
            return false;

        auto tempDest = TemporaryTravelDestination::Create(destPos, 0);
        target->SetTarget(tempDest);
        target->SetConditions({ condTag });
        target->SetStatus(TravelStatus::TRAVEL_STATUS_TRAVEL);
        target->SetExpireIn(durationSec * IN_MILLISECONDS);
        target->SetForced(true);

        // Reset stale RPG, travel-state cache, and movement route state on forced handover.
        if (auto* rpgVal = context->GetValue<GuidPosition>("rpg target"))
            rpgVal->Reset();
        if (auto* ignoreVal = context->GetValue<std::set<ObjectGuid>&>("ignore rpg target"))
            ignoreVal->Get().clear();
        if (auto* activeVal = context->GetValue<bool>("travel target active"))
            activeVal->Reset();
        if (auto* readyVal = context->GetValue<bool>("travel target ready"))
            readyVal->Reset();
        if (auto* travelingVal = context->GetValue<bool>("travel target traveling"))
            travelingVal->Reset();
        if (auto* workingVal = context->GetValue<bool>("travel target working"))
            workingVal->Reset();
        if (auto* lastMoveVal = context->GetValue<LastMovement&>("last movement"))
        {
            LastMovement& lastMove = lastMoveVal->Get();
            lastMove.lastPath.clear();
            lastMove.clearMacroPath();
            lastMove.pendingPath.clear();
        }
        return true;
    }

    void ClearTemporaryTravelIfTagged(Player* bot, std::string const& condTag)
    {
        if (!bot || !bot->GetPlayerbotAI() || !bot->GetPlayerbotAI()->GetAiObjectContext())
            return;

        AiObjectContext* context = bot->GetPlayerbotAI()->GetAiObjectContext();
        TravelTarget* target = context->GetValue<TravelTarget*>("travel target")->Get();
        if (!target)
            return;

        for (std::string const& c : target->GetConditions())
        {
            if (c == condTag)
            {
                target->SetForced(false);
                sTravelMgr.SetNullTravelTarget(target);
                if (auto* activeVal = context->GetValue<bool>("travel target active"))
                    activeVal->Reset();
                if (auto* readyVal = context->GetValue<bool>("travel target ready"))
                    readyVal->Reset();
                if (auto* travelingVal = context->GetValue<bool>("travel target traveling"))
                    travelingVal->Reset();
                if (auto* workingVal = context->GetValue<bool>("travel target working"))
                    workingVal->Reset();
                return;
            }
        }
    }
}

bool RandomPlayerbotMgr::IsAtCapitalDuelGate(Player const* bot)
{
    if (!bot || !bot->IsInWorld())
        return false;

    uint32 const mapId = bot->GetMapId();
    for (DuelGateSpot const& spot : kDuelGateSpots)
    {
        if (spot.mapId != mapId)
            continue;
        float const dx = bot->GetPositionX() - spot.x;
        float const dy = bot->GetPositionY() - spot.y;
        if ((dx * dx + dy * dy) <= (55.0f * 55.0f))
            return true;
    }
    return false;
}

bool RandomPlayerbotMgr::HasWorldEventOrder(uint32 botGuidLow) const
{
    std::shared_lock<std::shared_mutex> lock(worldEventsMutex);
    return worldEventOrderGuids.find(botGuidLow) != worldEventOrderGuids.end();
}

bool RandomPlayerbotMgr::HasCapitalGateDuelOrder(uint32 botGuidLow) const
{
    std::shared_lock<std::shared_mutex> lock(capitalGateDuelsMutex);
    return capitalGateDuelOrderGuids.find(botGuidLow) != capitalGateDuelOrderGuids.end();
}

void RandomPlayerbotMgr::ProcessWorldEvents()
{
    time_t const now = time(nullptr);
    if (now < worldEventsNextCheck)
        return;
    worldEventsNextCheck = now + 60;

    if (sWorld.IsStopped() || sWorld.IsShutdowning())
        return;

    bool const dmfElwynn = sGameEventMgr.IsActiveEvent(4);
    bool const dmfMulgore = sGameEventMgr.IsActiveEvent(5);
    bool const fishContest = sGameEventMgr.IsActiveEvent(15);
    bool const fishAnnounceOrTurnin = sGameEventMgr.IsActiveEvent(14) || sGameEventMgr.IsActiveEvent(34);
    bool const gurubashiActive = sGameEventMgr.IsActiveEvent(16);
    bool const winterVeilActive = sGameEventMgr.IsActiveEvent(2) || sGameEventMgr.IsActiveEvent(21);

    enum EventTag : uint32
    {
        EV_DMF_ELWYNN = 1,
        EV_DMF_MULGORE = 2,
        EV_FISH_CONTEST = 3,
        EV_FISH_BOOTYBAY = 4,
        EV_GURUBASHI = 5,
        EV_WINTER_IF = 6,
        EV_WINTER_ORG = 7
    };

    auto isEventStillRunning = [&](uint32 tag) -> bool
    {
        switch (tag)
        {
            case EV_DMF_ELWYNN:    return dmfElwynn;
            case EV_DMF_MULGORE:   return dmfMulgore;
            case EV_FISH_CONTEST:  return fishContest;
            case EV_FISH_BOOTYBAY: return fishAnnounceOrTurnin && !fishContest;
            case EV_GURUBASHI:     return gurubashiActive;
            case EV_WINTER_IF:
            case EV_WINTER_ORG:    return winterVeilActive;
            default:               return false;
        }
    };

    // Expire finished / invalid world-event assignments and count active slots per event tag.
    std::map<uint32, uint32> activeCountByTag;
    for (auto it = worldEventAssignments.begin(); it != worldEventAssignments.end(); )
    {
        Player* bot = GetPlayerBot(it->first);
        bool const invalid = !bot || !bot->IsInWorld() || bot->GetGroup() || bot->InBattleGround() ||
            (bot->GetPlayerbotAI() && bot->GetPlayerbotAI()->HasRealPlayerMaster()) ||
            now >= it->second.expireAt || !isEventStillRunning(it->second.tag);

        if (invalid)
        {
            if (bot && bot->IsInWorld() && bot->GetPlayerbotAI())
            {
                if (it->second.addedStrategy && it->second.tag == EV_FISH_CONTEST)
                    bot->GetPlayerbotAI()->ChangeStrategy("-fish", BotState::BOT_STATE_NON_COMBAT);
                ClearTemporaryTravelIfTagged(bot, "should travel named::world event");
            }
            it = worldEventAssignments.erase(it);
        }
        else
        {
            activeCountByTag[it->second.tag]++;
            // Winter Veil festive emotes when hanging out near Greatfather Winter
            if ((it->second.tag == EV_WINTER_IF || it->second.tag == EV_WINTER_ORG) &&
                bot->IsAlive() && !bot->IsInCombat() && !bot->IsMoving() && urand(1, 100) <= 35)
            {
                static uint32 const kFestiveEmotes[] = { EMOTE_ONESHOT_CHEER, EMOTE_ONESHOT_APPLAUD, EMOTE_ONESHOT_DANCE };
                bot->HandleEmoteCommand(kFestiveEmotes[urand(0, 2)]);
            }
            ++it;
        }
    }

    {
        std::unique_lock<std::shared_mutex> lock(worldEventsMutex);
        worldEventOrderGuids.clear();
        for (auto const& [guidLow, assign] : worldEventAssignments)
            worldEventOrderGuids.insert(guidLow);
    }

    if (!dmfElwynn && !dmfMulgore && !fishContest && !fishAnnounceOrTurnin && !gurubashiActive && !winterVeilActive)
        return;

    auto isEligible = [&](Player* bot) -> bool
    {
        if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsInCombat() || bot->IsBeingTeleported() ||
            bot->IsTaxiFlying() || bot->GetGroup() || bot->InBattleGround() || bot->InBattleGroundQueue() ||
            bot->GetTrader() || bot->duel || bot->GetTransport())
            return false;
        uint32 const guidLow = bot->GetGUIDLow();
        if (worldEventAssignments.count(guidLow) || capitalGateDuelAssignments.count(guidLow) || livingWorldAssignments.count(guidLow))
            return false;
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai || ai->HasRealPlayerMaster() || !ai->AllowActivity(TRAVEL_ACTIVITY) ||
            ai->HasStrategy("stay", BotState::BOT_STATE_NON_COMBAT))
            return false;
        if (capitalDungeonLfmMgr.HasActiveDungeonCommitment(bot) ||
            capitalRaidLfmMgr.HasActiveRaidCommitment(bot))
            return false;
        if (sPlayerbotAIConfig.intentLeaseAndMacroRoute &&
            !TravelMgr::CanPreemptBotIntent(bot, BotIntentTier::WORLD_EVENT_OR_GUILD_OR_PVP))
            return false;
        if (HasLowDurabilityOrBrokenWeapon(bot))
            return false;
        return true;
    };

    auto dispatchWave = [&](uint32 tag, uint32 cap, uint32 durationMin, uint32 durationMax,
                            std::function<bool(Player*)> filter,
                            std::function<WorldPosition(Player*)> spotPicker,
                            bool addFishStrat = false)
    {
        uint32 cur = activeCountByTag[tag];
        if (cur >= cap)
            return;

        std::vector<Player*> pool;
        ForEachPlayerbot([&](Player* bot)
        {
            if (isEligible(bot) && filter(bot))
                pool.push_back(bot);
        });

        if (pool.empty())
            return;

        std::shuffle(pool.begin(), pool.end(), *GetRandomGenerator());
        uint32 const needed = cap - cur;
        uint32 dispatched = 0;
        for (Player* bot : pool)
        {
            if (dispatched >= needed)
                break;

            uint32 const dur = urand(durationMin, durationMax);
            WorldPosition spot = spotPicker(bot);
            if (!DispatchTemporaryTravelSpot(bot, spot, dur, "should travel named::world event"))
                continue;

            bool added = false;
            if (addFishStrat && !bot->GetPlayerbotAI()->HasStrategy("fish", BotState::BOT_STATE_NON_COMBAT))
            {
                bot->GetPlayerbotAI()->ChangeStrategy("+fish", BotState::BOT_STATE_NON_COMBAT);
                added = true;
            }

            worldEventAssignments[bot->GetGUIDLow()] = { now + static_cast<time_t>(dur), tag, added };
            activeCountByTag[tag]++;
            ++dispatched;
        }
    };

    // 1. Darkmoon Faire (Elwynn / Mulgore)
    if (dmfElwynn)
    {
        dispatchWave(EV_DMF_ELWYNN, 14, 600, 900,
            [](Player* b) { return b->GetMapId() == 0 && b->GetLevel() >= 10 && (b->GetTeam() == ALLIANCE || b->GetLevel() >= 25); },
            [](Player*) { return WorldPosition(0, -9535.0f + frand(-14.0f, 14.0f), 84.0f + frand(-14.0f, 14.0f), 59.0f, 0.0f); });
    }
    if (dmfMulgore)
    {
        dispatchWave(EV_DMF_MULGORE, 14, 600, 900,
            [](Player* b) { return b->GetMapId() == 1 && b->GetLevel() >= 10 && (b->GetTeam() == HORDE || b->GetLevel() >= 25); },
            [](Player*) { return WorldPosition(1, -1575.0f + frand(-14.0f, 14.0f), 141.0f + frand(-14.0f, 14.0f), -7.5f, 0.0f); });
    }

    // 2. Sunday STV Fishing Extravaganza
    if (fishContest)
    {
        static float const kStvCoastSpots[][3] = {
            { -12304.6f, 351.4f, 2.0f },
            { -12538.4f,  10.4f, 2.0f },
            { -13054.4f, 498.1f, 2.0f },
            { -14344.7f,  53.7f, 2.0f },
            { -14658.5f, 199.4f, 2.0f }
        };
        dispatchWave(EV_FISH_CONTEST, 16, 600, 900,
            [](Player* b) { return b->GetMapId() == 0 && b->GetLevel() >= 30 && b->HasSkill(SKILL_FISHING); },
            [](Player*)
            {
                uint32 idx = urand(0, 4);
                return WorldPosition(0, kStvCoastSpots[idx][0], kStvCoastSpots[idx][1], kStvCoastSpots[idx][2], 0.0f);
            },
            true);
    }
    else if (fishAnnounceOrTurnin)
    {
        dispatchWave(EV_FISH_BOOTYBAY, 8, 360, 600,
            [](Player* b) { return b->GetMapId() == 0 && b->GetLevel() >= 30 && b->HasSkill(SKILL_FISHING); },
            [](Player*) { return WorldPosition(0, -14437.9f + frand(-5.0f, 5.0f), 474.4f + frand(-5.0f, 5.0f), 16.0f, 0.0f); });
    }

    // 3. Gurubashi Arena Chest (every 3h)
    if (gurubashiActive)
    {
        dispatchWave(EV_GURUBASHI, 8, 360, 600,
            [](Player* b) { return b->GetMapId() == 0 && b->GetLevel() >= 35; },
            [](Player*) { return WorldPosition(0, -13215.0f + frand(-10.0f, 10.0f), 224.0f + frand(-10.0f, 10.0f), 21.8f, 0.0f); });
    }

    // 4. Feast of Winter Veil (Ironforge & Orgrimmar Greatfather Winter trees)
    if (winterVeilActive)
    {
        dispatchWave(EV_WINTER_IF, 8, 360, 600,
            [](Player* b) { return b->GetTeam() == ALLIANCE && b->GetZoneId() == 1537; },
            [](Player*) { return WorldPosition(0, -4914.4f + frand(-8.0f, 8.0f), -976.1f + frand(-8.0f, 8.0f), 501.5f, 0.0f); });
        dispatchWave(EV_WINTER_ORG, 8, 360, 600,
            [](Player* b) { return b->GetTeam() == HORDE && b->GetZoneId() == 1637; },
            [](Player*) { return WorldPosition(1, 1626.7f + frand(-8.0f, 8.0f), -4416.8f + frand(-8.0f, 8.0f), 15.6f, 0.0f); });
    }

    std::unique_lock<std::shared_mutex> lock(worldEventsMutex);
    worldEventOrderGuids.clear();
    for (auto const& [guidLow, assign] : worldEventAssignments)
        worldEventOrderGuids.insert(guidLow);
}

void RandomPlayerbotMgr::ProcessCapitalGateDuels()
{
    time_t const now = time(nullptr);
    if (sWorld.IsStopped() || sWorld.IsShutdowning())
        return;

    // Lightweight spectator emotes (every 25s) when a live duel is happening at a capital gate.
    if (now >= capitalGateEmoteNextTime)
    {
        capitalGateEmoteNextTime = now + 25;
        std::vector<Player*> activeDuelists;
        ForEachPlayerbot([&](Player* b)
        {
            if (b && b->IsInWorld() && b->duel && IsAtCapitalDuelGate(b))
                activeDuelists.push_back(b);
        });
        for (auto const& [guidLow, plr] : players)
        {
            if (plr && plr->IsInWorld() && plr->duel && IsAtCapitalDuelGate(plr))
                activeDuelists.push_back(plr);
        }

        if (!activeDuelists.empty())
        {
            uint32 emoted = 0;
            for (auto const& [guidLow, assign] : capitalGateDuelAssignments)
            {
                if (emoted >= 2)
                    break;
                Player* spec = GetPlayerBot(guidLow);
                if (!spec || !spec->IsInWorld() || !spec->IsAlive() || spec->IsInCombat() || spec->duel || !IsAtCapitalDuelGate(spec))
                    continue;
                for (Player* duelist : activeDuelists)
                {
                    if (duelist->GetMapId() == spec->GetMapId() &&
                        spec->IsWithinDistInMap(duelist, 35.0f) &&
                        !ai::PossibleTargetsValue::IsHiddenFrom(duelist, spec))
                    {
                        static uint32 const kCheerEmotes[] = { EMOTE_ONESHOT_CHEER, EMOTE_ONESHOT_APPLAUD, EMOTE_ONESHOT_ROAR };
                        spec->SetFacingToObject(duelist);
                        spec->HandleEmoteCommand(kCheerEmotes[urand(0, 2)]);
                        ++emoted;
                        break;
                    }
                }
            }
        }
    }

    if (now < capitalGateDuelsNextCheck)
        return;
    capitalGateDuelsNextCheck = now + 45;

    // Reap expired / invalid assignments (never strip mid-duel).
    uint32 activePerSpot[3] = { 0, 0, 0 };
    for (auto it = capitalGateDuelAssignments.begin(); it != capitalGateDuelAssignments.end(); )
    {
        Player* bot = GetPlayerBot(it->first);
        bool const inActiveDuel = (bot && bot->IsInWorld() && bot->duel != nullptr);
        bool const invalid = !bot || !bot->IsInWorld() || bot->GetGroup() || bot->InBattleGround() ||
            (bot->GetPlayerbotAI() && bot->GetPlayerbotAI()->HasRealPlayerMaster()) ||
            (!inActiveDuel && now >= it->second.expireAt);

        if (invalid)
        {
            if (bot && bot->IsInWorld() && bot->GetPlayerbotAI())
            {
                if (it->second.addedStrategy)
                    bot->GetPlayerbotAI()->ChangeStrategy("-start duel", BotState::BOT_STATE_NON_COMBAT);
                ClearTemporaryTravelIfTagged(bot, "should travel named::duel gate");
            }
            it = capitalGateDuelAssignments.erase(it);
        }
        else
        {
            if (it->second.tag < 3)
                activePerSpot[it->second.tag]++;
            ++it;
        }
    }

    {
        std::unique_lock<std::shared_mutex> lock(capitalGateDuelsMutex);
        capitalGateDuelOrderGuids.clear();
        for (auto const& [guidLow, assign] : capitalGateDuelAssignments)
            capitalGateDuelOrderGuids.insert(guidLow);
    }

    // Target rotating crowd: SW Gate (5), IF Gate (4), Orgrimmar Front Gate (8) -> 6-10 bots/faction
    static uint32 const kSpotCaps[3] = { 5, 4, 8 };

    for (uint32 spotIdx = 0; spotIdx < 3; ++spotIdx)
    {
        if (activePerSpot[spotIdx] >= kSpotCaps[spotIdx])
            continue;

        DuelGateSpot const& spot = kDuelGateSpots[spotIdx];
        std::vector<Player*> candidates;
        ForEachPlayerbot([&](Player* bot)
        {
            if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsInCombat() || bot->IsBeingTeleported() ||
                bot->IsTaxiFlying() || bot->GetGroup() || bot->InBattleGround() || bot->InBattleGroundQueue() ||
                bot->GetTrader() || bot->duel || bot->GetTransport())
                return;
            if (bot->GetTeam() != spot.team || bot->GetLevel() < 10 || bot->GetMapId() != spot.mapId)
                return;
            uint32 const zone = bot->GetZoneId();
            if (zone != spot.homeZoneA && zone != spot.homeZoneB)
                return;
            uint32 const guidLow = bot->GetGUIDLow();
            if (capitalGateDuelAssignments.count(guidLow) || worldEventAssignments.count(guidLow) || livingWorldAssignments.count(guidLow))
                return;
            PlayerbotAI* ai = bot->GetPlayerbotAI();
            if (!ai || ai->HasRealPlayerMaster() || !ai->AllowActivity(TRAVEL_ACTIVITY) ||
                ai->HasStrategy("stay", BotState::BOT_STATE_NON_COMBAT))
                return;
            if (capitalDungeonLfmMgr.HasActiveDungeonCommitment(bot) ||
                capitalRaidLfmMgr.HasActiveRaidCommitment(bot))
                return;

            if (sPlayerbotAIConfig.intentLeaseAndMacroRoute &&
                !TravelMgr::CanPreemptBotIntent(bot, BotIntentTier::AMBIENT_CROWD_OR_DUEL))
                return;

            if (HasLowDurabilityOrBrokenWeapon(bot))
                return;
            candidates.push_back(bot);
        });

        if (candidates.empty())
            continue;

        std::shuffle(candidates.begin(), candidates.end(), *GetRandomGenerator());
        uint32 const needed = kSpotCaps[spotIdx] - activePerSpot[spotIdx];
        uint32 dispatched = 0;
        for (Player* bot : candidates)
        {
            if (dispatched >= needed)
                break;

            uint32 const dur = urand(360, 720);
            WorldPosition dest(spot.mapId, spot.x + frand(-15.0f, 15.0f), spot.y + frand(-15.0f, 15.0f), spot.z, 0.0f);
            if (!DispatchTemporaryTravelSpot(bot, dest, dur, "should travel named::duel gate"))
                continue;

            bool added = false;
            PlayerbotAI* ai = bot->GetPlayerbotAI();
            if (!ai->HasStrategy("start duel", BotState::BOT_STATE_NON_COMBAT))
            {
                ai->ChangeStrategy("+start duel", BotState::BOT_STATE_NON_COMBAT);
                added = true;
            }

            capitalGateDuelAssignments[bot->GetGUIDLow()] = { now + static_cast<time_t>(dur), spotIdx, added };
            activePerSpot[spotIdx]++;
            ++dispatched;
        }
    }

    std::unique_lock<std::shared_mutex> lock(capitalGateDuelsMutex);
    capitalGateDuelOrderGuids.clear();
    for (auto const& [guidLow, assign] : capitalGateDuelAssignments)
        capitalGateDuelOrderGuids.insert(guidLow);
}

void RandomPlayerbotMgr::ProcessPlayerServicesTick()
{
    time_t const now = time(nullptr);
    if (now < playerServicesNextTick)
        return;
    playerServicesNextTick = now + 1;

    if (sWorld.IsStopped() || sWorld.IsShutdowning())
        return;

    ai::PlayerServiceAction::TickActiveServices();

    if (sPlayerbotAIConfig.llmReactiveChat && !players.empty() && now >= playerServiceTradeAdNextCheck)
    {
        playerServiceTradeAdNextCheck = now + 60;
        ProcessPlayerServiceTradeAds();
    }
}

void RandomPlayerbotMgr::ProcessPlayerServiceTradeAds()
{
    if (!sPlayerbotAIConfig.playerServicesEnabled || !sPlayerbotAIConfig.llmReactiveChat || players.empty())
        return;

    for (Team team : { ALLIANCE, HORDE })
    {
        bool realPlayerOnline = false;
        for (auto const& [guidLow, plr] : players)
        {
            if (!plr || !plr->IsInWorld() || plr->GetTeam() != team)
                continue;
            if (WorldPosition(plr).HasAreaFlag(AREA_FLAG_CAPITAL))
            {
                realPlayerOnline = true;
                break;
            }
        }
        if (!realPlayerOnline)
            continue;

        std::vector<Player*> candidates;
        ForEachPlayerbot([&](Player* bot)
        {
            if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsInCombat() || bot->GetGroup() || bot->InBattleGround())
                return;
            if (bot->GetTeam() != team)
                return;
            if (!WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL))
                return;
            PlayerbotAI* ai = bot->GetPlayerbotAI();
            if (!ai || ai->HasRealPlayerMaster() || ai->HasStrategy("silent", BotState::BOT_STATE_NON_COMBAT))
                return;
            if (!ai::PlayerServiceAction::BuildTradeServiceAd(bot).empty())
                candidates.push_back(bot);
        });

        if (candidates.empty())
            continue;

        std::shuffle(candidates.begin(), candidates.end(), *GetRandomGenerator());
        for (Player* candidate : candidates)
        {
            if (ai::PlayerServiceAction::TrySendTradeServiceAd(candidate))
                break;
        }
    }
}

namespace
{
    bool IsCapitalFactionLeaderEntry(uint32 entry)
    {
        switch (entry)
        {
            case 1748:  // Highlord Bolvar Fordragon
            case 2784:  // King Magni Bronzebeard
            case 7937:  // High Tinker Mekkatorque
            case 7999:  // Tyrande Whisperwind
            case 3516:  // Arch Druid Fandral Staghelm
            case 4949:  // Thrall
            case 10540: // Vol'jin
            case 3057:  // Cairne Bloodhoof
            case 10181: // Lady Sylvanas Windrunner
            case 2425:  // Varimathras
                return true;
            default:
                return false;
        }
    }

    struct LivingWorldSpot
    {
        uint32 mapId;
        float x;
        float y;
        float z;
        uint32 areaId;
        uint8 minLevel;
        Team team;
        uint32 tag; // 0 = tavern/inn, 1 = landmark, 2 = boat/zeppelin/tram dock
        char const* label;
    };

    static LivingWorldSpot const kLivingWorldSpots[] = {
        // Alliance Taverns / Inns
        { 0, -8867.8f,   673.7f,   98.0f, 1519,  5, ALLIANCE, 0, "Stormwind Inn" },
        { 0, -9462.7f,    16.2f,   57.0f,   87,  5, ALLIANCE, 0, "Goldshire Lion's Pride Inn" },
        { 0, -5601.6f,  -531.2f,  399.7f,  131,  5, ALLIANCE, 0, "Kharanos Tavern" },
        { 0, -4840.7f,  -857.1f,  502.0f, 1537,  5, ALLIANCE, 0, "Ironforge Stonefire Tavern" },
        { 0, -9224.0f, -2157.1f,   64.0f,   69, 15, ALLIANCE, 0, "Lakeshire Inn" },
        { 0, -10516.0f, -1161.2f,  28.1f,   42, 25, ALLIANCE, 0, "Darkshire Scarlet Raven Tavern" },
        { 0, -3827.9f,  -831.9f,   10.1f,  150, 20, ALLIANCE, 0, "Menethil Deepwater Tavern" },
        { 0,  -857.1f,  -570.8f,   11.3f,  271, 22, ALLIANCE, 0, "Southshore Inn" },
        { 1,  6406.5f,   515.4f,    8.7f,  442, 12, ALLIANCE, 0, "Auberdine Inn" },
        { 1, 10127.9f,  2224.8f, 1328.8f, 1657,  5, ALLIANCE, 0, "Darnassus Craftsmen's Terrace Inn" },
        { 1, -3756.5f, -4497.3f,   13.8f,  513, 36, ALLIANCE, 0, "Theramore Inn" },

        // Horde Taverns / Inns
        { 1,  1634.0f, -4439.4f,   15.5f, 1637,  5, HORDE,    0, "Orgrimmar Valley of Strength Inn" },
        { 1,   340.4f, -4686.3f,   16.5f,  362,  5, HORDE,    0, "Razor Hill Inn" },
        { 1, -1087.9f,  -225.0f,  159.3f, 1638,  5, HORDE,    0, "Thunder Bluff Inn" },
        { 0,  1635.4f,   223.3f,  -43.0f, 1497,  5, HORDE,    0, "Undercity Trade Quarter Inn" },
        { 0,  2269.5f,   244.9f,   34.3f,  159,  5, HORDE,    0, "Brill Gallows' End Tavern" },
        { 0,    -6.0f,  -942.3f,   57.2f,  272, 20, HORDE,    0, "Tarren Mill Inn" },
        { 0, -12434.4f,  211.6f,    2.4f,  117, 35, HORDE,    0, "Grom'gol Base Camp Inn" },
        { 1, -2365.4f,  -347.3f,   -8.9f,  222,  5, HORDE,    0, "Bloodhoof Village Inn" },

        // Neutral Taverns / Inns
        { 0, -14457.7f,  495.3f,   15.2f,   35, 42, TEAM_BOTH_ALLOWED, 0, "Booty Bay Salty Sailor Tavern" },
        { 1, -1050.0f, -3664.8f,   24.0f,  392, 15, TEAM_BOTH_ALLOWED, 0, "Ratchet Inn" },
        { 1, -7159.0f, -3841.6f,    8.8f,  976, 40, TEAM_BOTH_ALLOWED, 0, "Gadgetzan Inn" },
        { 1,  6695.1f, -4673.0f,  721.7f, 2255, 55, TEAM_BOTH_ALLOWED, 0, "Everlook Inn" },

        // Landmarks
        { 0, -8834.0f,   622.0f,   94.0f, 1519,  5, ALLIANCE, 1, "Stormwind Trade District" },
        { 0, -8570.0f,   827.0f,  106.5f, 1519,  5, ALLIANCE, 1, "Stormwind Cathedral Square" },
        { 0, -4920.0f,  -955.0f,  501.5f, 1537,  5, ALLIANCE, 1, "Ironforge Commons" },
        { 1,  9655.0f,  2520.0f, 1331.5f, 1657,  5, ALLIANCE, 1, "Darnassus Temple of the Moon" },
        { 1,  1600.0f, -4385.0f,   12.5f, 1637,  5, HORDE,    1, "Orgrimmar Plaza" },
        { 1,  1910.0f, -4150.0f,   40.5f, 1637, 10, HORDE,    1, "Orgrimmar Grommash Hold" },
        { 1, -1265.0f,    85.0f,  128.0f, 1638,  5, HORDE,    1, "Thunder Bluff Rise" },
        { 0,  1585.0f,   240.0f,  -52.0f, 1497,  5, HORDE,    1, "Undercity Courtyard" },
        { 0, -14427.2f,  456.5f,   15.3f,   35, 42, TEAM_BOTH_ALLOWED, 1, "Booty Bay Harbor" },

        // Boat / Zeppelin / Tram Docks
        { 0, -3898.3f,  -597.7f,    5.5f,  150, 20, ALLIANCE, 2, "Menethil-Theramore Dock" },
        { 0, -3721.4f,  -582.2f,    6.4f,  150, 12, ALLIANCE, 2, "Menethil-Auberdine Dock" },
        { 1,  6419.3f,   818.9f,    6.2f,  442, 12, ALLIANCE, 2, "Auberdine-Menethil Dock" },
        { 1,  6581.1f,   763.4f,    6.0f,  442, 12, ALLIANCE, 2, "Auberdine-Teldrassil Dock" },
        { 1,  8546.2f,  1023.0f,    6.1f,  702, 11, ALLIANCE, 2, "Rut'theran Village Dock" },
        { 1, -4007.0f, -4730.3f,    5.5f,  513, 36, ALLIANCE, 2, "Theramore Dock" },
        { 0, -8346.5f,   514.0f,   92.6f, 1519,  5, ALLIANCE, 2, "Deeprun Tram Stormwind Entrance" },
        { 0, -4840.3f, -1330.5f,  504.2f, 1537,  5, ALLIANCE, 2, "Deeprun Tram Ironforge Entrance" },
        { 369,  69.2f,    10.4f,   -4.3f, 2257,  5, ALLIANCE, 2, "Deeprun Tram Stormwind Platform" },
        { 369,  67.8f,  2491.0f,   -4.3f, 2257,  5, ALLIANCE, 2, "Deeprun Tram Ironforge Platform" },
        { 1,  1319.3f, -4658.1f,   53.7f, 1637,  5, HORDE,    2, "Orgrimmar-Undercity Zeppelin Tower" },
        { 1,  1359.6f, -4632.2f,   53.7f, 1637, 10, HORDE,    2, "Orgrimmar-Grom'gol Zeppelin Tower" },
        { 0,  2064.0f,   292.3f,   97.1f,  159,  5, HORDE,    2, "Undercity-Orgrimmar Zeppelin Tower" },
        { 0,  2061.4f,   235.6f,  100.2f,  159, 10, HORDE,    2, "Undercity-Grom'gol Zeppelin Tower" },
        { 0, -12452.0f,  221.1f,   31.8f,  117, 35, HORDE,    2, "Grom'gol-Orgrimmar Zeppelin Tower" },
        { 0, -12407.5f,  211.8f,   31.5f,  117, 35, HORDE,    2, "Grom'gol-Undercity Zeppelin Tower" },
        { 0, -14279.5f,  571.2f,    6.1f,   35, 42, TEAM_BOTH_ALLOWED, 2, "Booty Bay Boat Dock" },
        { 1,  -997.4f, -3830.2f,    5.6f,  392, 15, TEAM_BOTH_ALLOWED, 2, "Ratchet Boat Dock" },
    };
}

bool RandomPlayerbotMgr::HasLivingWorldOrder(uint32 botGuidLow) const
{
    std::shared_lock<std::shared_mutex> lock(livingWorldMutex);
    return livingWorldOrderGuids.find(botGuidLow) != livingWorldOrderGuids.end();
}

void RandomPlayerbotMgr::ProcessLivingWorldCrowds()
{
    if (!sPlayerbotAIConfig.llmReactiveChat || sWorld.IsStopped() || sWorld.IsShutdowning())
        return;

    time_t const now = time(nullptr);
    constexpr size_t kNumSpots = sizeof(kLivingWorldSpots) / sizeof(kLivingWorldSpots[0]);

    // Periodic social emotes / sitting for arrived living-world bots
    if (now >= livingWorldEmoteNextTime && !livingWorldAssignments.empty())
    {
        livingWorldEmoteNextTime = now + 20;
        uint32 emoted = 0;
        for (auto const& [guidLow, assign] : livingWorldAssignments)
        {
            if (emoted >= 3)
                break;
            Player* bot = GetPlayerBot(guidLow);
            if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsInCombat() || bot->IsMoving() || bot->GetTransport())
                continue;
            uint32 const spotIdx = assign.tag & 0xFFFFu;
            if (spotIdx >= kNumSpots)
                continue;
            LivingWorldSpot const& spot = kLivingWorldSpots[spotIdx];
            if (bot->GetMapId() != spot.mapId || bot->GetDistance2d(spot.x, spot.y) > 14.0f)
                continue;

            if (spot.tag == 0 && urand(1, 100) <= 35)
            {
                if (bot->getStandState() != UNIT_STAND_STATE_SIT)
                    bot->SetStandState(UNIT_STAND_STATE_SIT);
                else
                {
                    static uint32 const kTavernEmotes[] = { EMOTE_ONESHOT_LAUGH, EMOTE_ONESHOT_CHEER, EMOTE_ONESHOT_TALK };
                    bot->HandleEmoteCommand(kTavernEmotes[urand(0, 2)]);
                }
                ++emoted;
            }
            else if (urand(1, 100) <= 30)
            {
                static uint32 const kDockEmotes[] = { EMOTE_ONESHOT_WAVE, EMOTE_ONESHOT_TALK, EMOTE_ONESHOT_CHEER };
                bot->HandleEmoteCommand(kDockEmotes[urand(0, 2)]);
                ++emoted;
            }
        }
    }

    if (now < livingWorldNextCheck)
        return;
    livingWorldNextCheck = now + 45;

    // 1. Reap expired or invalid assignments
    std::map<uint32, uint32> activePerSpot;
    for (auto it = livingWorldAssignments.begin(); it != livingWorldAssignments.end(); )
    {
        Player* bot = GetPlayerBot(it->first);
        bool const onTransport = (bot && bot->IsInWorld() && bot->GetTransport() != nullptr);
        bool const hardExpire = (onTransport && now >= (it->second.expireAt + 120));
        bool const invalid = !bot || !bot->IsInWorld() || bot->GetGroup() || bot->InBattleGround() ||
            bot->InBattleGroundQueue() || bot->IsInCombat() || bot->GetTrader() || bot->duel ||
            (bot->GetPlayerbotAI() && bot->GetPlayerbotAI()->HasRealPlayerMaster()) ||
            players.empty() || (!onTransport && now >= it->second.expireAt) || hardExpire;

        if (invalid)
        {
            if (bot && bot->IsInWorld())
            {
                if (bot->getStandState() == UNIT_STAND_STATE_SIT)
                    bot->SetStandState(UNIT_STAND_STATE_STAND);
                ClearTemporaryTravelIfTagged(bot, "should travel named::living crowd");
                ClearTemporaryTravelIfTagged(bot, "should travel named::dock crowd");
            }
            it = livingWorldAssignments.erase(it);
        }
        else
        {
            activePerSpot[it->second.tag & 0xFFFFu]++;
            ++it;
        }
    }

    {
        std::unique_lock<std::shared_mutex> lock(livingWorldMutex);
        livingWorldOrderGuids.clear();
        for (auto const& [guidLow, assign] : livingWorldAssignments)
            livingWorldOrderGuids.insert(guidLow);
    }

    if (players.empty() || livingWorldAssignments.size() >= 20)
        return;

    // 2. Select spots near online real players (rotating inns/landmarks + active docks)
    uint32 const rotationSlot = static_cast<uint32>(now / 600);
    std::vector<uint32> selectedSpots;

    for (auto const& [plrGuid, plr] : players)
    {
        if (!plr || !plr->IsInWorld() || plr->InBattleGround() || (plr->GetMap() && plr->GetMap()->Instanceable()))
            continue;

        std::vector<uint32> nearTaverns;
        std::vector<uint32> nearLandmarks;
        std::vector<uint32> nearDocks;

        for (uint32 idx = 0; idx < static_cast<uint32>(kNumSpots); ++idx)
        {
            LivingWorldSpot const& spot = kLivingWorldSpots[idx];
            if (spot.mapId != plr->GetMapId())
                continue;
            if (spot.team != TEAM_BOTH_ALLOWED && spot.team != plr->GetTeam())
                continue;
            if (plr->GetDistance2d(spot.x, spot.y) > 2200.0f)
                continue;

            if (spot.tag == 0)
                nearTaverns.push_back(idx);
            else if (spot.tag == 1)
                nearLandmarks.push_back(idx);
            else
                nearDocks.push_back(idx);
        }

        if (!nearTaverns.empty())
            selectedSpots.push_back(nearTaverns[(rotationSlot + plrGuid) % nearTaverns.size()]);
        if (!nearLandmarks.empty())
            selectedSpots.push_back(nearLandmarks[(rotationSlot + plrGuid) % nearLandmarks.size()]);
        if (!nearDocks.empty())
        {
            selectedSpots.push_back(nearDocks[(rotationSlot + plrGuid) % nearDocks.size()]);
            if (nearDocks.size() > 1)
                selectedSpots.push_back(nearDocks[(rotationSlot + plrGuid + 1) % nearDocks.size()]);
        }
    }

    if (selectedSpots.empty())
        return;

    std::sort(selectedSpots.begin(), selectedSpots.end());
    selectedSpots.erase(std::unique(selectedSpots.begin(), selectedSpots.end()), selectedSpots.end());

    for (uint32 spotIdx : selectedSpots)
    {
        if (livingWorldAssignments.size() >= 20)
            break;

        LivingWorldSpot const& spot = kLivingWorldSpots[spotIdx];
        uint32 const cap = (spot.tag == 2) ? 2u : 3u;
        uint32 cur = activePerSpot[spotIdx];
        if (cur >= cap)
            continue;

        AreaTableEntry const* area = GetAreaEntryByAreaID(spot.areaId);
        if (!area)
            continue;

        std::vector<Player*> candidates;
        ForEachPlayerbot([&](Player* bot)
        {
            if (!bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsInCombat() || bot->IsBeingTeleported() ||
                bot->IsTaxiFlying() || bot->GetGroup() || bot->InBattleGround() || bot->InBattleGroundQueue() ||
                bot->GetTrader() || bot->duel || bot->GetTransport())
                return;

            if (bot->GetMapId() != spot.mapId)
                return;

            if (spot.team != TEAM_BOTH_ALLOWED && bot->GetTeam() != spot.team)
                return;

            if (TravelMgr::IsOppositeFactionHomeZone(spot.areaId, bot->GetTeam()))
                return;

            if (bot->GetLevel() < spot.minLevel)
                return;

            if (area->area_level > 0 && bot->GetLevel() < static_cast<uint32>(area->area_level))
                return;

            if (bot->GetDistance2d(spot.x, spot.y) > 1800.0f)
                return;

            uint32 const guidLow = bot->GetGUIDLow();
            if (livingWorldAssignments.count(guidLow) || worldEventAssignments.count(guidLow) || capitalGateDuelAssignments.count(guidLow))
                return;

            PlayerbotAI* ai = bot->GetPlayerbotAI();
            if (!ai || ai->HasRealPlayerMaster() || !ai->AllowActivity(TRAVEL_ACTIVITY) ||
                ai->HasStrategy("stay", BotState::BOT_STATE_NON_COMBAT))
                return;

            if (capitalDungeonLfmMgr.HasActiveDungeonCommitment(bot) ||
                capitalRaidLfmMgr.HasActiveRaidCommitment(bot))
                return;

            if (sPlayerbotAIConfig.intentLeaseAndMacroRoute &&
                !TravelMgr::CanPreemptBotIntent(bot, BotIntentTier::AMBIENT_CROWD_OR_DUEL))
                return;

            if (HasLowDurabilityOrBrokenWeapon(bot))
                return;

            candidates.push_back(bot);
        });

        if (candidates.empty())
            continue;

        std::shuffle(candidates.begin(), candidates.end(), *GetRandomGenerator());
        uint32 const needed = cap - cur;
        uint32 dispatched = 0;
        std::string const condTag = (spot.tag == 2) ? "should travel named::dock crowd" : "should travel named::living crowd";

        for (Player* bot : candidates)
        {
            if (dispatched >= needed || livingWorldAssignments.size() >= 20)
                break;

            uint32 const dur = urand(300, 540);
            float const spread = (spot.tag == 2) ? 3.5f : 5.0f;
            WorldPosition dest(spot.mapId, spot.x + frand(-spread, spread), spot.y + frand(-spread, spread), spot.z, 0.0f);
            if (!DispatchTemporaryTravelSpot(bot, dest, dur, condTag))
                continue;

            livingWorldAssignments[bot->GetGUIDLow()] = { now + static_cast<time_t>(dur), spotIdx, false };
            activePerSpot[spotIdx]++;
            ++dispatched;
        }
    }

    std::unique_lock<std::shared_mutex> lock(livingWorldMutex);
    livingWorldOrderGuids.clear();
    for (auto const& [guidLow, assign] : livingWorldAssignments)
        livingWorldOrderGuids.insert(guidLow);
}

void RandomPlayerbotMgr::ProcessReactiveHumanLevelUps()
{
    if (!sPlayerbotAIConfig.llmReactiveChat || sPlayerbotAIConfig.llmEnabled == 0 || players.empty())
        return;

    time_t const now = time(nullptr);
    if (now < reactiveHumanLevelCheckTimer)
        return;
    reactiveHumanLevelCheckTimer = now + 2;

    for (auto const& [guidLow, plr] : players)
    {
        if (!plr || !plr->IsInWorld())
            continue;

        uint32 const curLevel = plr->GetLevel();
        auto it = lastSeenHumanLevel.find(guidLow);
        if (it == lastSeenHumanLevel.end())
        {
            lastSeenHumanLevel[guidLow] = curLevel;
            continue;
        }

        if (curLevel <= it->second)
        {
            it->second = curLevel;
            continue;
        }

        it->second = curLevel;

        // Pick 1 eligible bot in the player's group or guild to congratulate them
        ChatChannelSource targetSrc = ChatChannelSource::SRC_UNDEFINED;
        std::vector<Player*> candidates;

        if (Group* grp = plr->GetGroup())
        {
            targetSrc = grp->IsRaidGroup() ? ChatChannelSource::SRC_RAID : ChatChannelSource::SRC_PARTY;
            for (Group::MemberSlot const& slot : grp->GetMemberSlots())
            {
                if (slot.guid == plr->GetObjectGuid())
                    continue;
                Player* bot = GetPlayerBot(slot.guid.GetCounter());
                if (!bot)
                    bot = sObjectMgr.GetPlayer(slot.guid);
                if (bot && bot->IsInWorld() && bot->GetPlayerbotAI() && !bot->GetPlayerbotAI()->IsRealPlayer())
                    candidates.push_back(bot);
            }
        }
        else if (uint32 gid = plr->GetGuildId())
        {
            targetSrc = ChatChannelSource::SRC_GUILD;
            ForEachPlayerbot([&](Player* bot)
            {
                if (bot && bot->IsInWorld() && bot->GetGuildId() == gid && !bot->InBattleGround())
                    candidates.push_back(bot);
            });
        }

        if (candidates.empty() || targetSrc == ChatChannelSource::SRC_UNDEFINED)
            continue;

        std::shuffle(candidates.begin(), candidates.end(), *GetRandomGenerator());
        std::string const details = std::string(plr->GetName()) + " (now level " + std::to_string(curLevel) + ")";
        std::string const topic = PlayerbotLLMInterface::BuildReactiveEventTopicPrompt("human_levelup", details);
        std::string const scope = "lvlup|" + std::to_string(guidLow) + "|" + std::to_string(curLevel);

        for (Player* candidate : candidates)
        {
            if (ai::ChatReplyAction::QueueReactiveLlmChat(candidate, targetSrc, topic, scope, 90, 60, urand(1000, 2800)))
                break;
        }
    }
}

void RandomPlayerbotMgr::ProcessReactiveDungeonDowntime()
{
    if (!sPlayerbotAIConfig.llmReactiveChat || sPlayerbotAIConfig.llmEnabled == 0 || players.empty())
        return;

    time_t const now = time(nullptr);
    if (now < reactiveDungeonDowntimeTimer)
        return;
    reactiveDungeonDowntimeTimer = now + 20;

    for (auto const& [guidLow, plr] : players)
    {
        if (!plr || !plr->IsInWorld() || plr->IsInCombat() || !plr->IsAlive())
            continue;

        Map* map = plr->GetMap();
        if (!map || !map->IsDungeon())
            continue;

        Group* grp = plr->GetGroup();
        if (!grp)
            continue;

        bool anyInCombat = false;
        bool anyDrinkingOrLowMana = false;
        std::vector<Player*> candidates;

        for (Group::MemberSlot const& slot : grp->GetMemberSlots())
        {
            Player* member = map->GetPlayer(slot.guid);
            if (!member || !member->IsInWorld())
                continue;

            if (member->IsInCombat())
            {
                anyInCombat = true;
                break;
            }

            if (member->GetPowerType() == POWER_MANA && member->GetMaxPower(POWER_MANA) > 0)
            {
                uint32 const pct = (member->GetPower(POWER_MANA) * 100u) / member->GetMaxPower(POWER_MANA);
                if (pct < 45)
                    anyDrinkingOrLowMana = true;
            }

            if (member != plr && member->IsAlive() && !member->IsMoving() && member->GetPlayerbotAI() && !member->GetPlayerbotAI()->IsRealPlayer())
                candidates.push_back(member);
        }

        if (anyInCombat || candidates.empty())
            continue;

        MapEntry const* me = sMapStore.LookupEntry(map->GetId());
        std::string const instName = (me && me->name[0]) ? me->name[0] : "this dungeon";
        std::string details = "out of combat in " + instName;
        if (anyDrinkingOrLowMana)
            details += ", mana users drinking/recovering";

        ChatChannelSource const src = grp->IsRaidGroup() ? ChatChannelSource::SRC_RAID : ChatChannelSource::SRC_PARTY;
        std::string const scope = "downtime|" + std::to_string(grp->GetId());
        std::string const topic = PlayerbotLLMInterface::BuildReactiveEventTopicPrompt("dungeon_downtime", details);

        std::shuffle(candidates.begin(), candidates.end(), *GetRandomGenerator());
        for (Player* candidate : candidates)
        {
            if (ai::ChatReplyAction::QueueReactiveLlmChat(candidate, src, topic, scope, 240, 120, urand(1200, 3000)))
                break;
        }
    }
}

void RandomPlayerbotMgr::OnZoneUnderAttack(Creature const* victim, Player const* attacker)
{
    if (!sPlayerbotAIConfig.enabled || !sPlayerbotAIConfig.worldPvpDefenseEnabled || !victim || !attacker)
        return;

    if (!victim->IsInWorld() || victim->GetMap()->Instanceable())
        return;

    // Filter out neutral and contested-guard creatures (Booty Bay, Gadgetzan, Ratchet, Everlook, Cenarion Hold, etc.).
    FactionTemplateEntry const* fte = victim->GetFactionTemplateEntry();
    if (!fte || fte->IsContestedGuardFaction())
        return;

    const bool isAllianceVictim = (fte->factionGroupMask & FACTION_GROUP_MASK_ALLIANCE) != 0;
    const bool isHordeVictim = (fte->factionGroupMask & FACTION_GROUP_MASK_HORDE) != 0;
    if (isAllianceVictim == isHordeVictim)
        return;

    const Team defendingTeam = isAllianceVictim ? ALLIANCE : HORDE;
    if (attacker->GetTeam() == defendingTeam)
        return;

    // Filter out PvP-prohibited zones, areas without exploreFlag, and (unless LlmReactiveChat capital defense is active) capital cities.
    const uint32 areaId = victim->GetAreaId();
    const uint32 zoneId = victim->GetZoneId();
    if (sPlayerbotAIConfig.IsInPvpProhibitedZone(areaId) || sPlayerbotAIConfig.IsInPvpProhibitedZone(zoneId))
        return;

    AreaTableEntry const* area = GetAreaEntryByAreaID(areaId);
    AreaTableEntry const* zone = GetAreaEntryByAreaID(zoneId);
    bool const isCapital = (area && (area->flags & AREA_FLAG_CAPITAL)) || (zone && (zone->flags & AREA_FLAG_CAPITAL));
    bool const isLeaderAttack = victim->IsWorldBoss() || IsCapitalFactionLeaderEntry(victim->GetEntry());

    if (isCapital)
    {
        if (!sPlayerbotAIConfig.llmReactiveChat)
            return;

        if (!victim->IsGuard() && !isLeaderAttack)
            return;

        if (!area && !zone)
            return;
    }
    else
    {
        if (!area || !area->exploreFlag)
            return;
    }

    ZoneAttackEvent attackEvent;
    attackEvent.mapId = victim->GetMapId();
    attackEvent.areaId = areaId;
    attackEvent.zoneId = zoneId;
    attackEvent.x = victim->GetPositionX();
    attackEvent.y = victim->GetPositionY();
    attackEvent.z = victim->GetPositionZ();
    attackEvent.defendingTeam = defendingTeam;
    attackEvent.attackerLevel = attacker->GetLevel();
    attackEvent.isCapital = isCapital;
    attackEvent.isLeaderAttack = isLeaderAttack;

    std::lock_guard<std::mutex> guard(worldPvpMutex);
    if (pendingZoneAttacks.size() < 100)
        pendingZoneAttacks.push_back(attackEvent);
}

bool RandomPlayerbotMgr::GetWorldPvpDefenseOrder(uint32 botGuid, uint32& areaId, std::string& location, uint32* outMapId, float* outX, float* outY, float* outZ, bool* outIsCapital)
{
    std::lock_guard<std::mutex> guard(worldPvpMutex);

    auto order = worldPvpDefenseOrders.find(botGuid);
    if (order == worldPvpDefenseOrders.end())
        return false;

    if (order->second.expire <= time(nullptr))
    {
        worldPvpDefenseOrders.erase(order);
        return false;
    }

    areaId = order->second.areaId;
    location = order->second.location;
    if (outMapId) *outMapId = order->second.mapId;
    if (outX) *outX = order->second.x;
    if (outY) *outY = order->second.y;
    if (outZ) *outZ = order->second.z;
    if (outIsCapital) *outIsCapital = order->second.isCapital;
    return true;
}

void RandomPlayerbotMgr::ProcessZoneAttacks()
{
    const time_t now = time(nullptr);
    std::vector<ZoneAttackEvent> attackEvents;

    {
        std::lock_guard<std::mutex> guard(worldPvpMutex);
        attackEvents.swap(pendingZoneAttacks);

        for (auto order = worldPvpDefenseOrders.begin(); order != worldPvpDefenseOrders.end();)
        {
            if (order->second.expire <= now)
                order = worldPvpDefenseOrders.erase(order);
            else
                ++order;
        }
    }

    const int32 maxPlayerLevel = (int32)sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL);

    for (auto const& attackEvent : attackEvents)
    {
        AreaTableEntry const* area = GetAreaEntryByAreaID(attackEvent.areaId);
        AreaTableEntry const* zone = GetAreaEntryByAreaID(attackEvent.zoneId);
        if (!attackEvent.isCapital && (!area || !area->exploreFlag))
            continue;

        AreaTableEntry const* nameArea = (area && area->area_name[0] && area->area_name[0][0]) ? area : zone;
        if (!nameArea)
            continue;

        const std::string location = nameArea->area_name[0];
        if (location.empty())
            continue;

        uint32 const cdKey = attackEvent.isCapital ? (attackEvent.zoneId ? attackEvent.zoneId : attackEvent.areaId) : attackEvent.areaId;
        uint32 const cdDuration = attackEvent.isLeaderAttack
            ? std::min<uint32>(sPlayerbotAIConfig.worldPvpDefenseCooldown, 120u)
            : sPlayerbotAIConfig.worldPvpDefenseCooldown;

        {
            std::lock_guard<std::mutex> guard(worldPvpMutex);
            auto cooldown = worldPvpDefenseCooldowns.find(cdKey);
            if (cooldown != worldPvpDefenseCooldowns.end() && cooldown->second > now)
                continue;

            worldPvpDefenseCooldowns[cdKey] = now + cdDuration;
        }

        uint32 const maxResponders = attackEvent.isLeaderAttack
            ? std::max<uint32>(sPlayerbotAIConfig.worldPvpDefenseMaxResponders, 20u)
            : sPlayerbotAIConfig.worldPvpDefenseMaxResponders;

        // Pick the closest eligible defenders. Never pull bots out of groups (incl. dungeon/raid groups),
        // battlegrounds, combat or flight paths, and skip sleeping or under-leveled bots.
        std::vector<std::pair<float, uint32>> candidates;
        ForEachPlayerbot([&](Player* bot)
        {
            if (!bot->IsInWorld() || !bot->IsAlive() || bot->IsBeingTeleported())
                return;

            if (bot->GetTeam() != attackEvent.defendingTeam || bot->GetMapId() != attackEvent.mapId)
                return;

            if (bot->GetGroup() || bot->InBattleGround() || bot->IsInCombat() || bot->IsTaxiFlying() ||
                bot->GetTrader() || bot->duel)
                return;

            if (!IsRandomBot(bot) || !bot->GetPlayerbotAI())
                return;

            if (!bot->GetPlayerbotAI()->AllowActivity(TRAVEL_ACTIVITY))
                return;

            if (capitalDungeonLfmMgr.HasActiveDungeonCommitment(bot) ||
                capitalRaidLfmMgr.HasActiveRaidCommitment(bot))
                return;

            if (sPlayerbotAIConfig.intentLeaseAndMacroRoute &&
                !TravelMgr::CanPreemptBotIntent(bot, BotIntentTier::WORLD_EVENT_OR_GUILD_OR_PVP))
                return;

            if (sPlayerbotAIConfig.livingEconomyOverhaul)
            {
                if (ai::CanRepairValue::HasBrokenEquippedWeapon(bot))
                    return;

                uint32 totalMaxDur = 0;
                uint32 totalCurDur = 0;
                for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
                {
                    Item const* eqItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
                    if (!eqItem)
                        continue;
                    uint32 const maxDur = eqItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
                    if (!maxDur)
                        continue;
                    totalMaxDur += maxDur;
                    totalCurDur += eqItem->GetUInt32Value(ITEM_FIELD_DURABILITY);
                }
                if (totalMaxDur > 0 && (totalCurDur * 100u / totalMaxDur) < 40u)
                    return;
            }

            const int32 level = (int32)bot->GetLevel();
            if (attackEvent.isCapital)
            {
                if (attackEvent.isLeaderAttack)
                {
                    if (level < 40 && std::abs(level - (int32)attackEvent.attackerLevel) > (int32)sPlayerbotAIConfig.worldPvpDefenseLevelRange)
                        return;
                }
                else
                {
                    if (level < (int32)sPlayerbotAIConfig.worldPvpMinLevel)
                        return;
                    if (std::abs(level - (int32)attackEvent.attackerLevel) > (int32)sPlayerbotAIConfig.worldPvpDefenseLevelRange &&
                        !(level >= 55 && attackEvent.attackerLevel >= 55))
                        return;
                }
            }
            else
            {
                if (level < (int32)sPlayerbotAIConfig.worldPvpMinLevel)
                    return;

                if (area && area->area_level > 0 && level < area->area_level && level < maxPlayerLevel)
                    return;

                if (std::abs(level - (int32)attackEvent.attackerLevel) > (int32)sPlayerbotAIConfig.worldPvpDefenseLevelRange)
                    return;
            }

            const float distance = bot->GetDistance2d(attackEvent.x, attackEvent.y);
            float const maxDist = (attackEvent.isCapital && !attackEvent.isLeaderAttack)
                ? std::min<float>(sPlayerbotAIConfig.worldPvpDefenseMaxDistance, 800.0f)
                : sPlayerbotAIConfig.worldPvpDefenseMaxDistance;
            if (distance > maxDist && !(attackEvent.isCapital && bot->GetZoneId() == attackEvent.zoneId))
                return;

            candidates.push_back(std::make_pair(distance, bot->GetObjectGuid().GetCounter()));
        });

        std::sort(candidates.begin(), candidates.end());

        uint32 responders = 0;
        std::vector<uint32> capitalDispatchedGuids;
        {
            std::lock_guard<std::mutex> guard(worldPvpMutex);
            for (auto const& [distance, botGuid] : candidates)
            {
                if (responders >= maxResponders)
                    break;

                if (worldPvpDefenseOrders.find(botGuid) != worldPvpDefenseOrders.end())
                    continue; // Already responding elsewhere.

                worldPvpDefenseOrders[botGuid] = {
                    attackEvent.areaId, location, now + (time_t)sPlayerbotAIConfig.worldPvpDefenseDuration,
                    attackEvent.mapId, attackEvent.x, attackEvent.y, attackEvent.z, attackEvent.isCapital
                };

                if (attackEvent.isCapital)
                    capitalDispatchedGuids.push_back(botGuid);
                ++responders;
            }
        }

        Player* firstResponder = nullptr;
        for (uint32 botGuid : capitalDispatchedGuids)
        {
            if (Player* bot = GetPlayerBot(botGuid))
            {
                if (!firstResponder)
                    firstResponder = bot;
                DispatchTemporaryTravelSpot(bot,
                    WorldPosition(attackEvent.mapId, attackEvent.x + frand(-6.0f, 6.0f), attackEvent.y + frand(-6.0f, 6.0f), attackEvent.z, 0.0f),
                    sPlayerbotAIConfig.worldPvpDefenseDuration, "should travel named::pvp defense");
            }
        }

        if (attackEvent.isCapital && firstResponder && sPlayerbotAIConfig.llmReactiveChat)
        {
            std::string const scope = "capdef|" + std::to_string(cdKey);
            std::string const details = location + (attackEvent.isLeaderAttack ? " (faction leader under attack!)" : "");
            ai::ChatReplyAction::QueueReactiveLlmChat(firstResponder, ChatChannelSource::SRC_LOCAL_DEFENSE,
                PlayerbotLLMInterface::BuildReactiveEventTopicPrompt("capital_defense", details), scope, 180, 120, urand(500, 1500));
        }

        sLog.outDetail("World PvP defense: %s%s under attack by level %u %s, %u of %u eligible bots responding",
            location.c_str(), attackEvent.isLeaderAttack ? " (Leader)" : "", attackEvent.attackerLevel,
            attackEvent.defendingTeam == ALLIANCE ? "Horde" : "Alliance",
            responders, (uint32)candidates.size());
    }
}

void RandomPlayerbotMgr::ScaleBotActivity()
{
    float activityPercentage = getActivityPercentage();

    //if (activityPercentage >= 100.0f || activityPercentage <= 0.0f) pid.reset(); //Stop integer buildup during max/min activity

    //    % increase/decrease                   wanted diff                                         , avg diff
    float activityPercentageMod = pid.calculate(sRandomPlayerbotMgr.GetPlayers().empty() ? sPlayerbotAIConfig.diffEmpty : sPlayerbotAIConfig.diffWithPlayer, sWorld.GetAverageDiff());

    activityPercentage = activityPercentageMod + 50;

    //Cap the percentage between 0 and 100.
    activityPercentage = std::max(0.0f, std::min(100.0f, activityPercentage));

    setActivityPercentage(activityPercentage);

    if (sPlayerbotAIConfig.hasLog("activity_pid.csv"))
    {
        double virtualMemUsedByMe = 0;
#if PLATFORM == PLATFORM_WINDOWS
        PROCESS_MEMORY_COUNTERS_EX pmc;
        GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pmc, sizeof(pmc));
        virtualMemUsedByMe = pmc.PrivateUsage;
#endif

        std::ostringstream out;
        out << sWorld.GetCurrentMSTime() << ", ";

        out << sWorld.GetCurrentDiff() << ",";
        out << sWorld.GetAverageDiff() << ",";
        out << sWorld.GetMaxDiff() << ",";
        out << virtualMemUsedByMe << ",";
        out << activityPercentage << ",";
        out << activityPercentageMod << ",";
        out << activeBots << ",";
        out << GetPlayerbotsAmount() << ",";

        float totalLevel = 0, totalGold = 0, totalGearscore = 0;

        if (sPlayerbotAIConfig.randomBotAutologin)
        {
            ForEachPlayerbot([&](Player* bot)
            {
                if (bot->GetPlayerbotAI()->AllowActivity())
                {
                    std::string bracket = "level:" + std::to_string(bot->GetLevel() / 10);

                    float level = bot->GetPlayerbotAI()->GetLevelFloat();
                    totalLevel += level;
                    float gold = bot->GetMoney() / 10000;
                    totalGold += gold;
                    float gearscore = bot->GetPlayerbotAI()->GetEquipGearScore(bot, false, false);
                    totalGearscore += gearscore;

                    const uint32 botGuid = bot->GetObjectGuid().GetCounter();
                    PushMetric(botPerformanceMetrics[bracket], botGuid, level);
                    PushMetric(botPerformanceMetrics["gold"], botGuid, gold);
                    PushMetric(botPerformanceMetrics["gearscore"], botGuid, gearscore);
                }
            });
        }

        out << std::fixed << std::setprecision(4);
        out << totalLevel << ",";

        for (uint8 i = 0; i < (DEFAULT_MAX_LEVEL / 10) + 1; i++)
        {
            out << GetMetricDelta(botPerformanceMetrics["level:" + std::to_string(i)]) * 12 * 60 << ",";
        }

        out << totalGold << ",";
        out << GetMetricDelta(botPerformanceMetrics["gold"]) * 12 * 60 << ",";
        out << totalGearscore << ",";
        out << GetMetricDelta(botPerformanceMetrics["gearscore"]) * 12 * 60 << ",";
        //out << CharacterDatabase.m_threadBody->m_sqlQueue.size();

        sPlayerbotAIConfig.logRaw("activity_pid.csv", out.str());
    }
}

bool RandomPlayerbotMgr::BumpDeferredJoinTries(uint32 botGuid)
{
    uint32 tries = GetValue(botGuid, "create group tries") + 1;
    SetValue(botGuid, "create group tries", tries);

    if (tries < 300)
        return false;

    SetValue(botGuid, "create group tries", 0);
    return true;
}

void RandomPlayerbotMgr::LoginFreeBots()
{
    if (!sPlayerbotAIConfig.freeAltBots.empty() && sPlayerbotAIConfig.botAutologin != BotAutoLogin::LOGIN_ONLY_ALWAYS_ACTIVE)
    {
        std::vector<std::pair<uint32, uint32>> botsToRemove;

        for (auto [accountId, botGuid] : sPlayerbotAIConfig.freeAltBots)
        {
            ObjectGuid guid(ObjectGuid(HIGHGUID_PLAYER, botGuid));
            Player* bot = sObjectMgr.GetPlayer(guid, false);

            if (!bot)
            {
                sLog.outDetail("Add player %d", botGuid);
                AddPlayerBot(botGuid, accountId);
            }
            else if (!bot->IsBeingTeleported())
            {
                if (sRandomPlayerbotMgr.GetValue(botGuid, "create levelup"))
                {
                    PlayerbotFactory factory(bot, bot->GetLevel());
                    factory.Randomize(true, false);

                    sRandomPlayerbotMgr.SetValue(botGuid, "create levelup", 0);
                }

                Player* master = nullptr;

                if (sRandomPlayerbotMgr.GetValue(botGuid, "create group"))
                {
                    std::string groupWith = sRandomPlayerbotMgr.GetData(botGuid, "create group");

                    if (!groupWith.empty())
                    {
                        master = sObjectAccessor.FindPlayerByName(groupWith.c_str());

                        if (master)
                        {
                            Group* masterGroup = master->GetGroup();
                            bool joined = masterGroup && bot->GetGroup() == masterGroup;

                            if (!joined)
                                joined = bot->GetPlayerbotAI()->DoSpecificAction("join", Event("create group", "", master));

                            if (joined)
                            {
                                if (master->GetPlayerbotAI() && master->GetPlayerbotAI()->HasStrategy("debug heartbeat", BotState::BOT_STATE_NON_COMBAT))
                                    bot->GetPlayerbotAI()->ChangeStrategy("+debug heartbeat,+debug reactions", BotState::BOT_STATE_NON_COMBAT);
                                sRandomPlayerbotMgr.SetValue(botGuid, "create group tries", 0);
                                sRandomPlayerbotMgr.SetValue(botGuid, "create group", 0);
                            }
                            else if (sRandomPlayerbotMgr.BumpDeferredJoinTries(botGuid))
                            {
                                sRandomPlayerbotMgr.SetValue(botGuid, "create group", 0);
                            }
                        }
                        else if (sRandomPlayerbotMgr.BumpDeferredJoinTries(botGuid))
                        {
                            sRandomPlayerbotMgr.SetValue(botGuid, "create group", 0);
                        }
                    }
                    else
                    {
                        sRandomPlayerbotMgr.SetValue(botGuid, "create group", 0);
                    }
                }

                if (sRandomPlayerbotMgr.GetValue(botGuid, "create gear"))
                {
                    std::string gear = sRandomPlayerbotMgr.GetData(botGuid, "create gear");
                    if (gear == "empty")
                    {
                        for (uint8 slot = 0; slot < EQUIPMENT_SLOT_END; ++slot)
                        {
                            bot->DestroyItem(INVENTORY_SLOT_BAG_0, slot, true);
                        }
                    }

                    else if (gear == "green" || gear == "uncommon")
                    {
                        PlayerbotFactory factory(bot, bot->GetLevel(), ITEM_QUALITY_UNCOMMON);
                        factory.EquipGear();
                    }
                    else if (gear == "blue" || gear == "rare")
                    {
                        PlayerbotFactory factory(bot, bot->GetLevel(), ITEM_QUALITY_RARE);
                        factory.EquipGear();
                    }
                    else if (gear == "purple" || gear == "epic")
                    {
                        PlayerbotFactory factory(bot, bot->GetLevel(), ITEM_QUALITY_EPIC);
                        factory.EquipGear();
                    }
                    else if (gear == "upgrade")
                    {
                        PlayerbotFactory factory(bot, master ? master->GetLevel() : bot->GetLevel(), ITEM_QUALITY_NORMAL);
                        factory.UpgradeGear(false);
                    }
                    else if (gear == "sync")
                    {
                        PlayerbotFactory factory(bot, master ? master->GetLevel() : bot->GetLevel(), ITEM_QUALITY_NORMAL);
                        factory.UpgradeGear(true);
                    }
                    else if (gear == "best")
                    {
                        PlayerbotFactory factory(bot, bot->GetLevel());
                        factory.EquipGearBest();
                    }
                    else if (gear == "partial")
                    {
                        PlayerbotFactory factory(bot, bot->GetLevel());
                        factory.EquipGearPartialUpgrade();
                    }
                    else
                    {
                        PlayerbotFactory factory(bot, bot->GetLevel());
                        factory.EquipGear();
                    }
                }

#ifdef GenerateBotTests
                if (GetEventValue(botGuid, "test"))
                {
                    std::string testName = GetEventData(botGuid, "test");
                    TestRegistry::StartTest(bot->GetPlayerbotAI(), testName);

                    sRandomPlayerbotMgr.SetValue(botGuid, "test", 0);
                }
#endif

                if (!IsRandomBot(bot) && GetPlayerBot(guid)) //Place bot in player manager.
                {
                    for (auto& [mGuid, master] : players)
                    {
                        ObjectGuid masterGuid(ObjectGuid(HIGHGUID_PLAYER, mGuid));
                        if (accountId == sObjectMgr.GetPlayerAccountIdByGUID(masterGuid))
                        {
                            PlayerbotMgr* mgr = master->GetPlayerbotMgr();
                            if (mgr)
                            {
                                MovePlayerBot(guid, mgr);
                            }
                        }
                    }
                }

                if (master)
                {
                    // Only move the bot when it is genuinely not with its master. A freshly created bot is
                    // saved at the master's position - CreateBot flags a pending teleport so SaveToDB()
                    // persists that destination - so teleporting unconditionally here would be a second
                    // movement to the spot the bot is already standing on. The gate also makes the
                    // repeated per-pass teleport a no-op once the bot is in place, instead of re-issuing
                    // it every pass.
                    const bool sameMap = (bot->GetMapId() == master->GetMapId());
                    const float masterDistance = sameMap ? bot->GetDistance(master) : -1.0f;
                    if (!sameMap || masterDistance > INTERACTION_DISTANCE)
                    {
                        PlayerbotAI::TeleportSafe(bot, WorldPosition(master));
                    }
                }

                BotAlwaysOnline always = BotAlwaysOnline(sRandomPlayerbotMgr.GetValue(botGuid, "always"));
                if (always != BotAlwaysOnline::ACTIVE && !sRandomPlayerbotMgr.GetValue(botGuid, "create group"))
                {
                    botsToRemove.push_back({accountId, botGuid});
                }
            }
        }

        sPlayerbotAIConfig.freeAltBots.remove_if([&](const std::pair<uint32, uint32>& entry) {
            return std::find(botsToRemove.begin(), botsToRemove.end(), entry) != botsToRemove.end();
        });

        if (!botsToRemove.empty())
            sPlayerbotAIConfig.RebuildFreeAltBotGuids();
    }
}

void RandomPlayerbotMgr::UpdateBotMasterIndex(uint32 botGuidLow, uint32 oldMasterGuidLow, uint32 newMasterGuidLow)
{
    if (!botGuidLow || oldMasterGuidLow == newMasterGuidLow)
        return;

    std::unique_lock<std::shared_mutex> lock(m_masterBotsMutex);
    if (oldMasterGuidLow)
    {
        auto it = m_botsByMaster.find(oldMasterGuidLow);
        if (it != m_botsByMaster.end())
        {
            it->second.erase(botGuidLow);
            if (it->second.empty())
                m_botsByMaster.erase(it);
        }
    }
    if (newMasterGuidLow)
        m_botsByMaster[newMasterGuidLow].insert(botGuidLow);
}

void RandomPlayerbotMgr::ClearMasterIndex(uint32 masterGuidLow)
{
    if (!masterGuidLow)
        return;

    std::unique_lock<std::shared_mutex> lock(m_masterBotsMutex);
    m_botsByMaster.erase(masterGuidLow);
}

void RandomPlayerbotMgr::ForEachMasterRandomBot(Player* master, std::function<void(Player*)> fct) const
{
    if (!master)
        return;

    std::vector<uint32> guids;
    {
        std::shared_lock<std::shared_mutex> lock(m_masterBotsMutex);
        auto it = m_botsByMaster.find(master->GetGUIDLow());
        if (it == m_botsByMaster.end() || it->second.empty())
            return;
        guids.assign(it->second.begin(), it->second.end());
    }

    for (uint32 guid : guids)
    {
        Player* bot = GetPlayerBot(guid);
        if (bot && bot->GetPlayerbotAI() && bot->GetPlayerbotAI()->GetMaster() == master)
            fct(bot);
    }
}

void RandomPlayerbotMgr::DelayedFacingFix()
{
    if (!sPlayerbotAIConfig.turnInRpg)
        return;

    std::unordered_map<uint32, std::unordered_map<uint32, std::vector<std::pair<ObjectGuid, time_t>>>> localFacingFix;
    {
        std::lock_guard<std::mutex> guard(facingFixMutex);
        if (facingFix.empty())
            return;
        localFacingFix.swap(facingFix);
    }

    const time_t now = time(0);
    for (auto& fMap : localFacingFix) {
        for (auto& fInstance : fMap.second) {
            for (auto obj : fInstance.second) {
                if (now - obj.second > 5)
                {
                    if (!obj.first.IsCreature())
                        continue;

                    GuidPosition guidP(obj.first, WorldPosition(fMap.first, 0, 0, 0));

                    Creature* unit = guidP.GetCreature(fInstance.first);

                    if (!unit)
                        continue;

                    CreatureData* data = guidP.GetCreatureData();

                    if (!data)
                        continue;

                    if (unit->GetOrientation() == data->orientation)
                        continue;

                    unit->SetFacingTo(data->orientation);
                }
                else
                {
                    std::lock_guard<std::mutex> guard(facingFixMutex);
                    facingFix[fMap.first][fInstance.first].push_back(obj);
                }
            }
        }
    }
}

void RandomPlayerbotMgr::DatabasePing(QueryResult* result, uint32 pingStart, std::string db)
{
    sRandomPlayerbotMgr.SetDatabaseDelay(db, sWorld.GetCurrentMSTime() - pingStart);
    delete result;
}

void RandomPlayerbotMgr::LoadNamedLocations()
{
    namedLocations.clear();

    auto result = WorldDatabase.Query("SELECT `name`, `map_id`, `position_x`, `position_y`, `position_z`, `orientation` FROM `ai_playerbot_named_location` WHERE `name` NOT LIKE 'FISH_LOCATION%'");

    if (!result)
    {
        sLog.outString(">> Loaded 0 named locations - table is empty!");
        sLog.outString();
        return;
    }

    uint32 count = 0;
    do
    {
        ++count;

        Field* fields = result->Fetch();

        std::string name = fields[0].GetCppString();
        uint32 mapId = fields[1].GetUInt32();
        float positionX = fields[2].GetFloat();
        float positionY = fields[3].GetFloat();
        float positionZ = fields[4].GetFloat();
        float orientation = fields[5].GetFloat();

        AddNamedLocation(name, WorldLocation(mapId, positionX, positionY, positionZ, orientation));
    } while (result->NextRow());

    sLog.outString(">> Loaded %u named locations", count);
    sLog.outString();
}

bool RandomPlayerbotMgr::AddNamedLocation(std::string const& name, WorldLocation const& location)
{
    if (namedLocations.find(name) != namedLocations.end())
    {
        sLog.outError("RandomPlayerbotMgr::AddNamedLocation: Failed to add named location '%s' - already exists!", name.c_str());
        return false;
    }

    namedLocations[name] = location;

    return true;
}

bool RandomPlayerbotMgr::GetNamedLocation(std::string const& name, WorldLocation& location)
{
    auto itr = namedLocations.find(name);
    if (itr == namedLocations.end())
    {
        sLog.outError("RandomPlayerbotMgr::GetNamedLocation: Named location '%s' not found! Please ensure that your ai_playerbot_named_location table is up to date.", name.c_str());
        return false;
    }

    location = itr->second;

    return true;
}

uint32 RandomPlayerbotMgr::AddRandomBots()
{
    uint32 maxAllowedBotCount = GetEventValue(0, "bot_count");    
    uint32 currentAllowedBotCount = maxAllowedBotCount;

    uint32 maxLevel = sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL);
    float currentAvgLevel = 0, wantedAvgLevel = 0, randomAvgLevel = 0;

    if(sPlayerbotAIConfig.asyncBotLogin)
        return 0;
  
    if (currentBots.size() < currentAllowedBotCount)
    {
        if (sPlayerbotAIConfig.syncLevelWithPlayers)
        {
            maxLevel = std::max(sPlayerbotAIConfig.randomBotMinLevel, std::min(playersLevel + sPlayerbotAIConfig.syncLevelMaxAbove, sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL)));

            wantedAvgLevel = maxLevel / 2;
            uint32 botsAmount = 0;
            ForEachPlayerbot([&](Player* bot)
            {
                currentAvgLevel += bot->GetLevel();
                botsAmount++;
            });
                

            if(currentAvgLevel)
            {
                currentAvgLevel = currentAvgLevel / botsAmount;
            }

            randomAvgLevel = (sPlayerbotAIConfig.randomBotMinLevel + std::max(sPlayerbotAIConfig.randomBotMinLevel, std::min(playersLevel+ sPlayerbotAIConfig.syncLevelMaxAbove, sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL)))) / 2;
        }

        currentAllowedBotCount -= currentBots.size();

        int32 neededAddBots = currentAllowedBotCount;

        currentAllowedBotCount = currentAllowedBotCount*2;      

        CharacterDatabase.AllowAsyncTransactions();
        CharacterDatabase.BeginTransaction();

        bool enoughBotsForCriteria = true;

        for (uint32 noCriteria = 0; noCriteria < 3; noCriteria++)
        {
            int32  classRaceAllowed[MAX_CLASSES][MAX_RACES] = { 0 };

            for (uint32 race = 1; race < MAX_RACES; ++race)
            {
                for (uint32 cls = 1; cls < MAX_CLASSES; ++cls)
                {
                    if (sPlayerbotAIConfig.useFixedClassRaceCounts)
                    {
                        classRaceAllowed[cls][race] = sPlayerbotAIConfig.fixedClassRaceCounts[{cls, race}];
                    }
                    else
                    {
                        if (sPlayerbotAIConfig.classRaceProbability[cls][race])
                            classRaceAllowed[cls][race] = ((sPlayerbotAIConfig.classRaceProbability[cls][race] * maxAllowedBotCount / sPlayerbotAIConfig.classRaceProbabilityTotal) + 1) * (noCriteria + 1);
                    }
                }
            }

            for (std::list<uint32>::iterator i = sPlayerbotAIConfig.randomBotAccounts.begin(); i != sPlayerbotAIConfig.randomBotAccounts.end(); i++)
            {
                uint32 accountId = *i;

                std::unique_ptr<QueryResult> result;

                if (noCriteria == 2)
                {
                    result = CharacterDatabase.PQuery("SELECT guid, level, totaltime, race, class FROM characters WHERE account = '%u'", accountId);
                }
                else
                {
                    bool needToIncrease = wantedAvgLevel && currentAvgLevel + 1 < wantedAvgLevel;
                    bool needToLower = wantedAvgLevel && currentAvgLevel > wantedAvgLevel + 1;
                    bool rndCanIncrease = !sPlayerbotAIConfig.disableRandomLevels && randomAvgLevel > currentAvgLevel;
                    bool rndCanLower = !sPlayerbotAIConfig.disableRandomLevels && randomAvgLevel < currentAvgLevel;

                    std::string query = "SELECT guid, level, totaltime, race, class FROM characters WHERE account = '%u' AND level <= %u";
                    std::string wasRand = sPlayerbotAIConfig.instantRandomize ? "totaltime" : "(level > 1)";

                    if (needToIncrease) //We need more higher level bots.
                    {
                        query += " AND (level > %u";
                        if (rndCanIncrease) //Log in higher level bots or bots that will be randomized.
                            query += " OR !" + wasRand;
                        query += ")";

                        result = CharacterDatabase.PQuery(query.c_str(), accountId, maxLevel, (uint32)wantedAvgLevel);
                    }
                    else
                    {
                        if (needToLower && !rndCanLower) //Do not load unrandomized if it'll only increase level.
                            query += " AND " + wasRand;

                        result = CharacterDatabase.PQuery(query.c_str(), accountId, maxLevel);
                    }
                }

                if (!result)
                    continue;

                do
                {
                    Field* fields = result->Fetch();
                    uint32 guid = fields[0].GetUInt32();
                    uint32 level = fields[1].GetUInt32();
                    uint32 totaltime = fields[2].GetUInt32();
                    uint32 race = fields[3].GetUInt32();
                    uint32 cls = fields[4].GetUInt32();

                    if (GetEventValue(guid, "add"))
                    {
                        if (!noCriteria)
                            classRaceAllowed[cls][race]--;
                        continue;
                    }

                    if (GetEventValue(guid, "logout"))
                        continue;

                    if (GetPlayerBot(guid))
                    {
                        if (!noCriteria)
                            classRaceAllowed[cls][race]--;
                        continue;
                    }

                    if (std::find(currentBots.begin(), currentBots.end(), guid) != currentBots.end())
                    {
                        if (!noCriteria)
                            classRaceAllowed[cls][race]--;
                        continue;
                    }

                    if (classRaceAllowed[cls][race] <= 0)
                        continue;

                    SetEventValue(guid, "add", 1, urand(sPlayerbotAIConfig.minRandomBotInWorldTime, sPlayerbotAIConfig.maxRandomBotInWorldTime));
                    SetEventValue(guid, "logout", 0, 0);
                    currentBots.push_back(guid);

                    if(!noCriteria)
                        classRaceAllowed[cls][race]--;

                    if (wantedAvgLevel)
                    {
                        if (sPlayerbotAIConfig.instantRandomize ? totaltime : level > 1)
                            currentAvgLevel += (float)level / currentBots.size();
                        else
                            currentAvgLevel += (float)level + randomAvgLevel; //Use predicted randomized level. This will be wrong but avarage out correct.
                    }

                    currentAllowedBotCount--;
                    neededAddBots--;

                    if (!currentAllowedBotCount)
                        break;

                } while (result->NextRow());

                if (!currentAllowedBotCount)
                    break;
            }

            if (!currentAllowedBotCount)
                break;

            if (showLoginWarning && neededAddBots > 0)
            {
                sLog.outError("Not enough accounts to meet selection criteria. A random selection of bots was activated to fill the server.");

                if (sPlayerbotAIConfig.syncLevelWithPlayers)
                    sLog.outError("Only bots between level %d and %d are selected to sync with player level", uint32((currentAvgLevel + 1 < wantedAvgLevel) ? wantedAvgLevel : 1), maxLevel);

                ChatHelper chat(nullptr);

                for (uint32 race = 1; race < MAX_RACES; ++race)
                {
                    for (uint32 cls = 1; cls < MAX_CLASSES; ++cls)
                    {

                            int32 moreWanted = classRaceAllowed[cls][race];
                            if (moreWanted > 0)
                            {
                                if (sPlayerbotAIConfig.useFixedClassRaceCounts)
                                {
                                    int32 totalWanted = sPlayerbotAIConfig.fixedClassRaceCounts[{cls, race}];
                                    sLog.outError("%d %s %ss needed but only %d found.", totalWanted, chat.formatRace(race).c_str(), chat.formatClass(cls).c_str(), totalWanted - moreWanted);
                                }
                                else
                                {
                                    int32 totalWanted = ((sPlayerbotAIConfig.classRaceProbability[cls][race] * maxAllowedBotCount / sPlayerbotAIConfig.classRaceProbabilityTotal) + 1);
                                    float percentage = float(sPlayerbotAIConfig.classRaceProbability[cls][race]) * 100.0f / sPlayerbotAIConfig.classRaceProbabilityTotal;
                                    sLog.outError("%d %s %ss needed to get %3.2f%% of total but only %d found.", totalWanted, chat.formatRace(race).c_str(), chat.formatClass(cls).c_str(), percentage, totalWanted - moreWanted);
                                }
                            }
                        
                    }
                }

                showLoginWarning = false;
            }
        }

        CharacterDatabase.CommitTransaction();

        if (currentAllowedBotCount)
            currentAllowedBotCount = std::max(int64(GetEventValue(0, "bot_count")) - int64(currentBots.size()), int64(0));

        if(currentAllowedBotCount && sPlayerbotAIConfig.randomBotAutoCreate && !sPlayerbotAIConfig.useFixedClassRaceCounts)
#ifdef MANGOSBOT_TWO
            sLog.outError("Not enough random bot accounts available. Need %d more!!", (uint32)ceil(currentAllowedBotCount / 10.0));
#else
            sLog.outError("Not enough random bot accounts available. Need %d more!!", (uint32)ceil(currentAllowedBotCount / 9.0));
#endif
      
    }

    return currentBots.size();
}

void RandomPlayerbotMgr::LoadBattleMastersCache()
{
    BattleMastersCache.clear();

    sLog.outString("---------------------------------------");
    sLog.outString("          Loading BattleMasters Cache  ");
    sLog.outString("---------------------------------------");
    sLog.outString();

    auto result = WorldDatabase.Query("SELECT `entry`,`bg_template` FROM `battlemaster_entry`");

    uint32 count = 0;

    if (!result)
    {
        sLog.outString(">> Loaded 0 battlemaster entries - table is empty!");
        sLog.outString();
        return;
    }

    do
    {
        ++count;

        Field* fields = result->Fetch();

        uint32 entry = fields[0].GetUInt32();
        uint32 bgTypeId = fields[1].GetUInt32();

        CreatureInfo const* bmaster = sObjectMgr.GetCreatureTemplate(entry);
        if (!bmaster)
            continue;

#ifdef MANGOS
        FactionTemplateEntry const* bmFaction = sFactionTemplateStore.LookupEntry(bmaster->FactionAlliance);
#endif
#ifdef CMANGOS
        FactionTemplateEntry const* bmFaction = sFactionTemplateStore.LookupEntry(bmaster->Faction);
#endif
        uint32 bmFactionId = bmFaction->faction;
#ifdef MANGOS
        FactionEntry const* bmParentFaction = sFactionStore.LookupEntry(bmFactionId);
#endif
#ifdef CMANGOS
#ifdef MANGOSBOT_ONE
        FactionEntry const* bmParentFaction = sFactionStore.LookupEntry<FactionEntry>(bmFactionId);
#else
        FactionEntry const* bmParentFaction = sFactionStore.LookupEntry(bmFactionId);
#endif
#endif
        uint32 bmParentTeam = bmParentFaction->team;
        Team bmTeam = TEAM_BOTH_ALLOWED;
        if (bmParentTeam == 891)
            bmTeam = ALLIANCE;
        if (bmFactionId == 189)
            bmTeam = ALLIANCE;
        if (bmParentTeam == 892)
            bmTeam = HORDE;
        if (bmFactionId == 66)
            bmTeam = HORDE;

        BattleMastersCache[bmTeam][BattleGroundTypeId(bgTypeId)].insert(BattleMastersCache[bmTeam][BattleGroundTypeId(bgTypeId)].end(), entry);
        sLog.outDetail("Cached Battmemaster #%d for BG Type %d (%s)", entry, bgTypeId, bmTeam == ALLIANCE ? "Alliance" : bmTeam == HORDE ? "Horde" : "Neutral");

    } while (result->NextRow());

    sLog.outString(">> Loaded %u battlemaster entries", count);
    sLog.outString();
}

uint32 RandomPlayerbotMgr::GetBgBotsCount(uint32 queueTypeId, uint32 bracketId, uint32 slot) const
{
    std::shared_lock<std::shared_mutex> lock(m_bgStatsMutex);
    auto it1 = BgBots.find(queueTypeId);
    if (it1 == BgBots.end()) return 0;
    auto it2 = it1->second.find(bracketId);
    if (it2 == it1->second.end()) return 0;
    auto it3 = it2->second.find(slot);
    return (it3 != it2->second.end()) ? it3->second : 0;
}

uint32 RandomPlayerbotMgr::GetBgHealersCount(uint32 queueTypeId, uint32 bracketId, uint32 slot) const
{
    std::shared_lock<std::shared_mutex> lock(m_bgStatsMutex);
    auto it1 = BgHealers.find(queueTypeId);
    if (it1 == BgHealers.end()) return 0;
    auto it2 = it1->second.find(bracketId);
    if (it2 == it1->second.end()) return 0;
    auto it3 = it2->second.find(slot);
    return (it3 != it2->second.end()) ? it3->second : 0;
}

uint32 RandomPlayerbotMgr::GetBgPlayersCount(uint32 queueTypeId, uint32 bracketId, uint32 slot) const
{
    std::shared_lock<std::shared_mutex> lock(m_bgStatsMutex);
    auto it1 = BgPlayers.find(queueTypeId);
    if (it1 == BgPlayers.end()) return 0;
    auto it2 = it1->second.find(bracketId);
    if (it2 == it1->second.end()) return 0;
    auto it3 = it2->second.find(slot);
    return (it3 != it2->second.end()) ? it3->second : 0;
}

bool RandomPlayerbotMgr::GetNeedBotsFlag(uint32 queueTypeId, uint32 bracketId, uint32 slot) const
{
    std::shared_lock<std::shared_mutex> lock(m_bgStatsMutex);
    auto it1 = NeedBots.find(queueTypeId);
    if (it1 == NeedBots.end()) return false;
    auto it2 = it1->second.find(bracketId);
    if (it2 == it1->second.end()) return false;
    auto it3 = it2->second.find(slot);
    return (it3 != it2->second.end()) ? it3->second : false;
}

uint32 RandomPlayerbotMgr::GetArenaBotsCount(uint32 queueTypeId, uint32 bracketId, uint32 isRated, uint32 teamId) const
{
    std::shared_lock<std::shared_mutex> lock(m_bgStatsMutex);
    auto it1 = ArenaBots.find(queueTypeId);
    if (it1 == ArenaBots.end()) return 0;
    auto it2 = it1->second.find(bracketId);
    if (it2 == it1->second.end()) return 0;
    auto it3 = it2->second.find(isRated);
    if (it3 == it2->second.end()) return 0;
    auto it4 = it3->second.find(teamId);
    return (it4 != it3->second.end()) ? it4->second : 0;
}

void RandomPlayerbotMgr::AdjustBgBots(uint32 queueTypeId, uint32 bracketId, uint32 slot, int32 delta)
{
    std::unique_lock<std::shared_mutex> lock(m_bgStatsMutex);
    uint32& count = BgBots[queueTypeId][bracketId][slot];
    if (delta >= 0)
        count += static_cast<uint32>(delta);
    else
    {
        uint32 dec = static_cast<uint32>(-delta);
        count = (count > dec) ? (count - dec) : 0;
    }
}

void RandomPlayerbotMgr::AdjustBgHealers(uint32 queueTypeId, uint32 bracketId, uint32 slot, int32 delta)
{
    std::unique_lock<std::shared_mutex> lock(m_bgStatsMutex);
    uint32& count = BgHealers[queueTypeId][bracketId][slot];
    if (delta >= 0)
        count += static_cast<uint32>(delta);
    else
    {
        uint32 dec = static_cast<uint32>(-delta);
        count = (count > dec) ? (count - dec) : 0;
    }
}

void RandomPlayerbotMgr::AdjustArenaBots(uint32 queueTypeId, uint32 bracketId, uint32 isRated, uint32 teamId, int32 delta)
{
    std::unique_lock<std::shared_mutex> lock(m_bgStatsMutex);
    uint32& count = ArenaBots[queueTypeId][bracketId][isRated][teamId];
    if (delta >= 0)
        count += static_cast<uint32>(delta);
    else
    {
        uint32 dec = static_cast<uint32>(-delta);
        count = (count > dec) ? (count - dec) : 0;
    }
}

void RandomPlayerbotMgr::SetBgPlayersCount(uint32 queueTypeId, uint32 bracketId, uint32 slot, uint32 value)
{
    std::unique_lock<std::shared_mutex> lock(m_bgStatsMutex);
    BgPlayers[queueTypeId][bracketId][slot] = value;
}

void RandomPlayerbotMgr::SetNeedBotsFlag(uint32 queueTypeId, uint32 bracketId, uint32 slot, bool value)
{
    std::unique_lock<std::shared_mutex> lock(m_bgStatsMutex);
    NeedBots[queueTypeId][bracketId][slot] = value;
}

std::vector<uint32> RandomPlayerbotMgr::GetLfgDungeonsCopy(Team team) const
{
    std::shared_lock<std::shared_mutex> lock(m_bgStatsMutex);
    auto it = LfgDungeons.find(team);
    return (it != LfgDungeons.end()) ? it->second : std::vector<uint32>{};
}

bool RandomPlayerbotMgr::HasQueuedGuildPlayer(uint32 queueTypeId, uint32 bracketId, uint32 guildId) const
{
    if (!guildId)
        return false;

    std::shared_lock<std::shared_mutex> lock(m_bgStatsMutex);
    auto qIt = BgPlayerGuilds.find(queueTypeId);
    if (qIt == BgPlayerGuilds.end())
        return false;
    auto bIt = qIt->second.find(bracketId);
    if (bIt == qIt->second.end())
        return false;
    return bIt->second.count(guildId) > 0;
}

void RandomPlayerbotMgr::CheckBgQueue()
{
    if (!BgCheckTimer)
        BgCheckTimer = time(nullptr);

    if (time(nullptr) < (BgCheckTimer + 30))
    {
        return;
    }
    else
    {
        BgCheckTimer = time(nullptr);
    }

    sLog.outDetail("Checking BG Queue...");

    {
        std::unique_lock<std::shared_mutex> lock(m_bgStatsMutex);
        BgPlayerGuilds.clear();
        for (int i = BG_BRACKET_ID_FIRST; i < MAX_BATTLEGROUND_BRACKETS; ++i)
        {
            for (int j = BATTLEGROUND_QUEUE_AV; j < MAX_BATTLEGROUND_QUEUE_TYPES; ++j)
            {
                BgPlayers[j][i][0] = 0;
                BgPlayers[j][i][1] = 0;
                BgBots[j][i][0] = 0;
                BgBots[j][i][1] = 0;
                BgHealers[j][i][0] = 0;
                BgHealers[j][i][1] = 0;
                ArenaBots[j][i][0][0] = 0;
                ArenaBots[j][i][0][1] = 0;
                ArenaBots[j][i][1][0] = 0;
                ArenaBots[j][i][1][1] = 0;
                NeedBots[j][i][0] = false;
                NeedBots[j][i][1] = false;
            }
        }
    }

    for (auto i : players)
    {
        Player* player = i.second;

        if (!player || !player->IsInWorld())
            continue;

        if (!player->InBattleGroundQueue())
            continue;

        if (player->InBattleGround() && player->GetBattleGround()->GetStatus() == STATUS_WAIT_LEAVE)
            continue;

        for (int i = 0; i < PLAYER_MAX_BATTLEGROUND_QUEUES; ++i)
        {
            BattleGroundQueueTypeId queueTypeId = player->GetBattleGroundQueueTypeId(i);
            if (queueTypeId == BATTLEGROUND_QUEUE_NONE)
                continue;

            uint32 TeamId = player->GetTeam() == ALLIANCE ? 0 : 1;

            BattleGroundTypeId bgTypeId = sServerFacade.BgTemplateId(queueTypeId);
#ifndef MANGOSBOT_TWO
            BattleGroundBracketId bracketId = sBattleGroundMgr.GetBattleGroundBracketIdFromLevel(bgTypeId, player->GetLevel());
#endif
#ifdef MANGOSBOT_TWO
            BattleGround* bg = sBattleGroundMgr.GetBattleGroundTemplate(bgTypeId);
            uint32 mapId = bg->GetMapId();
            PvPDifficultyEntry const* pvpDiff = GetBattlegroundBracketByLevel(mapId, player->GetLevel());
            if (!pvpDiff)
                continue;

            BattleGroundBracketId bracketId = pvpDiff->GetBracketId();
#endif
#ifdef MANGOSBOT_TWO
            /* to fix
            if (ArenaType arenaType = sServerFacade.BgArenaType(queueTypeId))
            {
                BattleGroundQueue& bgQueue = sServerFacade.bgQueue(queueTypeId);
                GroupQueueInfo ginfo;
                uint32 tempT = TeamId;

                if (bgQueue.GetPlayerGroupInfoData(player->GetObjectGuid(), &ginfo))
                {
                    if (ginfo.isRated)
                    {
                        for (uint32 arena_slot = 0; arena_slot < MAX_ARENA_SLOT; ++arena_slot)
                        {
                            uint32 arena_team_id = player->GetArenaTeamId(arena_slot);
                            ArenaTeam* arenateam = sObjectMgr.GetArenaTeamById(arena_team_id);
                            if (!arenateam)
                                continue;
                            if (arenateam->GetType() != arenaType)
                                continue;

                            Rating[queueTypeId][bracketId][1] = arenateam->GetRating();
                        }
                    }
                    TeamId = ginfo.isRated ? 1 : 0;
                }
                if (player->InArena())
                {
                    if (player->GetBattleGround()->IsRated())
                        TeamId = 1;
                    else
                        TeamId = 0;
                }
                ArenaBots[queueTypeId][bracketId][TeamId][tempT]++;
            }
         */
#endif
#ifdef MANGOSBOT_ONE
            if (ArenaType arenaType = sServerFacade.BgArenaType(queueTypeId))
            {
                sWorld.GetBGQueue().GetMessager().AddMessage([queueTypeId, playerId = player->GetObjectGuid(), arenaType = arenaType, bracketId = bracketId, tempT = TeamId](BattleGroundQueue* bgQueue)
                    {
                        uint32 TeamId;
                        GroupQueueInfo ginfo;

                        BattleGroundQueueItem* queueItem = &bgQueue->GetBattleGroundQueue(queueTypeId);
                        Player *player = RandomPlayerbotMgr::instance().GetPlayer(playerId);

                        if (!player)
                            return;

                        if (queueItem->GetPlayerGroupInfoData(player->GetObjectGuid(), &ginfo))
                        {
                            if (ginfo.isRated)
                            {
                                for (uint32 arena_slot = 0; arena_slot < MAX_ARENA_SLOT; ++arena_slot)
                                {
                                    uint32 arena_team_id = player->GetArenaTeamId(arena_slot);
                                    ArenaTeam* arenateam = sObjectMgr.GetArenaTeamById(arena_team_id);
                                    if (!arenateam)
                                        continue;
                                    if (arenateam->GetType() != arenaType)
                                        continue;

                                    std::unique_lock<std::shared_mutex> lock(sRandomPlayerbotMgr.m_bgStatsMutex);
                                    sRandomPlayerbotMgr.Rating[queueTypeId][bracketId][1] = arenateam->GetRating();
                                }
                            }
                            TeamId = ginfo.isRated ? 1 : 0;
                        }
                        if (player->InArena())
                        {
                            if (player->GetBattleGround()->IsRated()/* && (ginfo.isRated && ginfo.arenaTeamId && ginfo.arenaTeamRating && ginfo.opponentsTeamRating)*/)
                                TeamId = 1;
                            else
                                TeamId = 0;
                        }
                        sRandomPlayerbotMgr.AdjustArenaBots(queueTypeId, bracketId, TeamId, tempT, 1);

                    }
                );
            }
#endif
            {
                std::unique_lock<std::shared_mutex> lock(m_bgStatsMutex);
                if (player->GetPlayerbotAI())
                {
                    BgBots[queueTypeId][bracketId][TeamId]++;
                    if (PlayerbotAI::IsHeal(player))
                        BgHealers[queueTypeId][bracketId][TeamId]++;
                }
                else
                {
                    BgPlayers[queueTypeId][bracketId][TeamId]++;
                    if (AiFactory::GetPlayerRoles(player) & BOT_ROLE_HEALER)
                        BgHealers[queueTypeId][bracketId][TeamId]++;
                    if (uint32 gid = player->GetGuildId())
                        BgPlayerGuilds[queueTypeId][bracketId].insert(gid);
                }

                if (!player->IsInvitedForBattleGroundQueueType(queueTypeId) && (!player->InBattleGround() || player->GetBattleGround()->GetTypeId() != sServerFacade.BgTemplateId(queueTypeId)))
                {
#ifndef MANGOSBOT_ZERO
                    if (ArenaType arenaType = sServerFacade.BgArenaType(queueTypeId))
                    {
                        NeedBots[queueTypeId][bracketId][TeamId] = true;
                    }
                    else
                    {
                        NeedBots[queueTypeId][bracketId][0] = true;
                        NeedBots[queueTypeId][bracketId][1] = true;
                    }
#else
                    NeedBots[queueTypeId][bracketId][0] = true;
                    NeedBots[queueTypeId][bracketId][1] = true;
#endif
                }
            }
        }
    }

    ForEachPlayerbot([&](Player* bot)
    {
        if (!bot || !bot->IsInWorld())
            return;

        if (!bot->InBattleGroundQueue())
            return;

        if (!IsFreeBot(bot))
            return;

        if (bot->InBattleGround() && bot->GetBattleGround() && bot->GetBattleGround()->GetStatus() == STATUS_WAIT_LEAVE)
            return;

        for (int i = 0; i < PLAYER_MAX_BATTLEGROUND_QUEUES; ++i)
        {
            BattleGroundQueueTypeId queueTypeId = bot->GetBattleGroundQueueTypeId(i);
            if (queueTypeId == BATTLEGROUND_QUEUE_NONE)
                continue;

            uint32 TeamId = bot->GetTeam() == ALLIANCE ? 0 : 1;

            BattleGroundTypeId bgTypeId = sServerFacade.BgTemplateId(queueTypeId);

#ifndef MANGOSBOT_TWO
            BattleGroundBracketId bracketId = sBattleGroundMgr.GetBattleGroundBracketIdFromLevel(bgTypeId, bot->GetLevel());;
#endif
#ifdef MANGOSBOT_TWO
            BattleGround* bg = sBattleGroundMgr.GetBattleGroundTemplate(bgTypeId);
            uint32 mapId = bg->GetMapId();
            PvPDifficultyEntry const* pvpDiff = GetBattlegroundBracketByLevel(mapId, bot->GetLevel());
            if (!pvpDiff)
                continue;

            BattleGroundBracketId bracketId = pvpDiff->GetBracketId();
#endif
#ifdef MANGOSBOT_TWO
            /* to fix
            ArenaType arenaType = sServerFacade.BgArenaType(queueTypeId);
            if (arenaType != ARENA_TYPE_NONE)
            {
                BattleGroundQueue& bgQueue = sServerFacade.bgQueue(queueTypeId);
                GroupQueueInfo ginfo;
                uint32 tempT = TeamId;
                if (bgQueue.GetPlayerGroupInfoData(bot->GetObjectGuid(), &ginfo))
                {
                    TeamId = ginfo.isRated ? 1 : 0;
                }
                if (bot->InArena())
                {
                    if (bot->GetBattleGround()->IsRated())
                        TeamId = 1;
                    else
                        TeamId = 0;
                }
                ArenaBots[queueTypeId][bracketId][TeamId][tempT]++;
            }
        */
#endif
#ifdef MANGOSBOT_ONE
            ArenaType arenaType = sServerFacade.BgArenaType(queueTypeId);
            if (arenaType != ARENA_TYPE_NONE)
            {
                sWorld.GetBGQueue().GetMessager().AddMessage([queueTypeId, botId = bot->GetObjectGuid(), arenaType = arenaType, bracketId = bracketId, tempT = TeamId](BattleGroundQueue* bgQueue)
                    {
                        uint32 TeamId;
                        GroupQueueInfo ginfo;

                        BattleGroundQueueItem* queueItem = &bgQueue->GetBattleGroundQueue(queueTypeId);
                        Player *bot = RandomPlayerbotMgr::instance().GetPlayer(botId);
                        if (!bot)
                            return;

                        if (queueItem->GetPlayerGroupInfoData(bot->GetObjectGuid(), &ginfo))
                        {
                            TeamId = ginfo.isRated ? 1 : 0;
                        }
                        if (bot->InArena())
                        {
                            if (bot->GetBattleGround()->IsRated()/* && (ginfo.isRated && ginfo.arenaTeamId && ginfo.arenaTeamRating && ginfo.opponentsTeamRating)*/)
                                TeamId = 1;
                            else
                                TeamId = 0;
                        }

                        

                        sRandomPlayerbotMgr.AdjustArenaBots(queueTypeId, bracketId, TeamId, tempT, 1);

                    }
                );
            }
#endif
            AdjustBgBots(queueTypeId, bracketId, TeamId, 1);
            if (PlayerbotAI::IsHeal(bot))
                AdjustBgHealers(queueTypeId, bracketId, TeamId, 1);
        }
    });

    {
        std::shared_lock<std::shared_mutex> lock(m_bgStatsMutex);
        for (int i = BG_BRACKET_ID_FIRST; i < MAX_BATTLEGROUND_BRACKETS; ++i)
        {
            for (int j = BATTLEGROUND_QUEUE_AV; j < MAX_BATTLEGROUND_QUEUE_TYPES; ++j)
            {
                BattleGroundQueueTypeId queueTypeId = BattleGroundQueueTypeId(j);

                if ((BgPlayers[j][i][0] + BgBots[j][i][0] + BgPlayers[j][i][1] + BgBots[j][i][1]) == 0)
                    continue;

#ifndef MANGOSBOT_ZERO
                if (ArenaType type = sServerFacade.BgArenaType(queueTypeId))
                {
                    sLog.outDetail("ARENA:%s %s: Plr (Skirmish:%d, Rated:%d) Bot (Skirmish:%d, Rated:%d) Total (Skirmish:%d Rated:%d)",
                        type == ARENA_TYPE_2v2 ? "2v2" : type == ARENA_TYPE_3v3 ? "3v3" : "5v5",
                        i == 0 ? "10-19" : i == 1 ? "20-29" : i == 2 ? "30-39" : i == 3 ? "40-49" : i == 4 ? "50-59" : (i == 5 && MAX_BATTLEGROUND_BRACKETS == 6) ? "60" : (i == 5 && MAX_BATTLEGROUND_BRACKETS == 7) ? "60-69" : i == 6 ? (i == 6 && MAX_BATTLEGROUND_BRACKETS == 16) ? "70-79" : "70" : "80",
                        BgPlayers[j][i][0],
                        BgPlayers[j][i][1],
                        BgBots[j][i][0],
                        BgBots[j][i][1],
                        BgPlayers[j][i][0] + BgBots[j][i][0],
                        BgPlayers[j][i][1] + BgBots[j][i][1]
                    );
                    continue;
                }
#endif
                BattleGroundTypeId bgTypeId = sServerFacade.BgTemplateId(queueTypeId);
                std::string _bgType;
                switch (bgTypeId)
                {
                case BATTLEGROUND_AV:
                    _bgType = "AV";
                    break;
                case BATTLEGROUND_WS:
                    _bgType = "WSG";
                    break;
                case BATTLEGROUND_AB:
                    _bgType = "AB";
                    break;
#ifndef MANGOSBOT_ZERO
                case BATTLEGROUND_EY:
                    _bgType = "EotS";
                    break;
#endif
#ifdef MANGOSBOT_TWO
                case BATTLEGROUND_RB:
                    _bgType = "Random";
                    break;
                case BATTLEGROUND_SA:
                    _bgType = "SotA";
                    break;
                case BATTLEGROUND_IC:
                    _bgType = "IoC";
                    break;
#endif
                default:
                    _bgType = "Other";
                    break;
                }
                sLog.outDetail("BG:%s %s: Plr (%d:%d) Bot (%d:%d) Total (A:%d H:%d)",
                    _bgType.c_str(),
                    i == 0 ? "10-19" : i == 1 ? "20-29" : i == 2 ? "30-39" : i == 3 ? "40-49" : i == 4 ? "50-59" : (i == 5 && MAX_BATTLEGROUND_BRACKETS == 6) ? "60" : (i == 5 && MAX_BATTLEGROUND_BRACKETS == 7) ? "60-69" : i == 6 ? (i == 6 && MAX_BATTLEGROUND_BRACKETS == 16) ? "70-79" : "70" : "80",
                    BgPlayers[j][i][0],
                    BgPlayers[j][i][1],
                    BgBots[j][i][0],
                    BgBots[j][i][1],
                    BgPlayers[j][i][0] + BgBots[j][i][0],
                    BgPlayers[j][i][1] + BgBots[j][i][1]
                );
            }
        }
    }

    sLog.outDetail("BG Queue check finished");
    return;
}

void RandomPlayerbotMgr::CheckLfgQueue()
{
    if (!LfgCheckTimer || time(NULL) > (LfgCheckTimer + 30))
        LfgCheckTimer = time(NULL);

    if (sPlayerbotAIConfig.logRandomBotJoinLfg)
    {
        sLog.outDetail("Checking LFG Queue...");
    }

    // Build new LFG list off-lock and swap atomically under m_bgStatsMutex
    std::map<Team, std::vector<uint32>> newLfg;
    newLfg[HORDE];
    newLfg[ALLIANCE];

    for (auto i : players)
    {
        Player* player = i.second;

        if (!player || !player->IsInWorld())
            continue;

        bool isLFG = false;

#ifdef MANGOSBOT_ZERO
        WorldSafeLocsEntry const* ClosestGrave = player->GetMap()->GetGraveyardManager().GetClosestGraveYard(player->GetPositionX(), player->GetPositionY(), player->GetPositionZ(), player->GetMapId(), player->GetTeam());
        uint32 zoneId = ClosestGrave ? ClosestGrave->ID : 0;

        Group* group = player->GetGroup();
        if (group)
        {
            if (sWorld.GetLFGQueue().IsGroupInQueue(group->GetId()))
            {
                isLFG = true;
                LFGGroupQueueInfo lfgInfo;
                sWorld.GetLFGQueue().GetGroupQueueInfo(&lfgInfo, group->GetId());
                uint32 lfgType = (zoneId << 16) | lfgInfo.areaId;
                newLfg[player->GetTeam()].push_back(lfgType);
            }
        }
        else
        {
            if (sWorld.GetLFGQueue().IsPlayerInQueue(player->GetObjectGuid()))
            {
                isLFG = true;
                LFGPlayerQueueInfo lfgInfo;
                sWorld.GetLFGQueue().GetPlayerQueueInfo(&lfgInfo, player->GetObjectGuid());
                uint32 lfgType = (zoneId << 16) | lfgInfo.areaId;
                newLfg[player->GetTeam()].push_back(lfgType);
            }
        }
#endif

#ifdef MANGOSBOT_ONE
        /* todo: Fix with new system
        WorldSafeLocsEntry const* ClosestGrave = player->GetMap()->GetGraveyardManager().GetClosestGraveYard(player->GetPositionX(), player->GetPositionY(), player->GetPositionZ(), player->GetMapId(), player->GetTeam());
        uint32 zoneId = ClosestGrave ? ClosestGrave->ID : 0;

        Group* group = player->GetGroup();
        if (group && !group->IsFull())
        {
            if (group->IsLeader(player->GetObjectGuid()))
            {
                if (player->GetSession()->m_lfgInfo.queued && player->GetSession()->LookingForGroup_auto_add && player->m_lookingForGroup.more.isAuto())
                {
                    uint32 lfgType = (zoneId << 16) | ((1 << 8) | uint8(player->m_lookingForGroup.more.entry));
                    newLfg[player->GetTeam()].push_back(lfgType);
                    isLFG = true;
                }
            }
        }
        else if (!group)
        {
            for (int i = 0; i < MAX_LOOKING_FOR_GROUP_SLOT; ++i)
                if (!player->m_lookingForGroup.group[i].empty() && player->GetSession()->LookingForGroup_auto_join && player->m_lookingForGroup.group[i].isAuto())
                {
                    isLFG = true;
                    uint32 lfgType = (zoneId << 16) | ((0 << 8) | uint8(player->m_lookingForGroup.group[i].entry));
                    newLfg[player->GetTeam()].push_back(lfgType);
                }

            if (!player->m_lookingForGroup.more.empty() && player->GetSession()->LookingForGroup_auto_add && player->m_lookingForGroup.more.isAuto())
            {
                uint32 lfgType = (zoneId << 16) | ((1 << 8) | uint8(player->m_lookingForGroup.more.entry));
                newLfg[player->GetTeam()].push_back(lfgType);
                isLFG = true;
            }
        }
        */
#endif

#ifdef MANGOSBOT_TWO
        Group* group = player->GetGroup();
        if (group)
        {
            if (group->IsLFGGroup())
            {
                isLFG = true;
                LFGQueueData& lfgData = sWorld.GetLFGQueue().GetQueueData(group->GetObjectGuid());
                if (lfgData.GetState() != LFG_STATE_NONE && lfgData.GetState() < LFG_STATE_DUNGEON)
                {
                    LfgDungeonSet dList = lfgData.GetDungeons();
                    for (auto dungeon : dList)
                    {
                        newLfg[player->GetTeam()].push_back(dungeon);
                    }
                }
            }
        }
        else
        {
            if (player->GetLfgData().GetState() != LFG_STATE_NONE)
            {
                LFGQueueData& lfgData = sWorld.GetLFGQueue().GetQueueData(player->GetObjectGuid());
                isLFG = true;
                if (lfgData.GetState() < LFG_STATE_DUNGEON)
                {
                    LfgDungeonSet dList = lfgData.GetDungeons();
                    for (auto dungeon : dList)
                    {
                        newLfg[player->GetTeam()].push_back(dungeon);
                    }
                }
            }
        }
#endif
    }

    {
        std::unique_lock<std::shared_mutex> lock(m_bgStatsMutex);
        LfgDungeons.swap(newLfg);
    }

#ifdef MANGOSBOT_ONE
    /* todo: Fix with new system
    ForEachPlayerbot([&](Player* bot)
    {
        if (!bot || !bot->IsInWorld())
            return;

        if (LfgDungeons[bot->GetTeam()].empty())
            return;

        WorldSafeLocsEntry const* ClosestGrave = bot->GetMap()->GetGraveyardManager().GetClosestGraveYard(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ(), bot->GetMapId(), bot->GetTeam());
        uint32 zoneId = ClosestGrave ? ClosestGrave->ID : 0;

        Group* group = bot->GetGroup();
        if (group && !group->IsFull())
        {
            if (group->IsLeader(bot->GetObjectGuid()))
            {
                if (bot->GetSession()->m_lfgInfo.queued && bot->GetSession()->m_lfgInfo.autofill)
                {
                    uint32 lfgType = (zoneId << 16) | ((1 << 8) | uint8(bot->m_lookingForGroup.more.entry));
                    LfgDungeons[bot->GetTeam()].push_back(lfgType);
                }
            }
        }
        else if (!group)
        {
            if (!bot->m_lookingForGroup.more.empty() && bot->GetSession()->LookingForGroup_auto_add && bot->m_lookingForGroup.more.isAuto())
            {
                uint32 lfgType = (zoneId << 16) | ((1 << 8) | uint8(bot->m_lookingForGroup.more.entry));
                LfgDungeons[bot->GetTeam()].push_back(lfgType);
            }
        }
    });
    */
#endif

    if (sPlayerbotAIConfig.logRandomBotJoinLfg)
    {
       if (LfgDungeons[ALLIANCE].size() || LfgDungeons[HORDE].size())
            sLog.outDetail("LFG Queue check finished. There are real players in queue.");
       else
           sLog.outDetail("LFG Queue check finished. No real players in queue.");
    }
    return;
}

void RandomPlayerbotMgr::AddOfflineGroupBots()
{
    if (!OfflineGroupBotsTimer || time(NULL) > (OfflineGroupBotsTimer + 5))
        OfflineGroupBotsTimer = time(NULL);

    uint32 totalCounter = 0;
    for (const auto& i : players)
    {
        Player* player = i.second;

        if (!player || !player->IsInWorld() || !player->GetGroup())
            continue;

        Group* group = player->GetGroup();
        if (group && group->IsLeader(player->GetObjectGuid()))
        {
            std::vector<uint32> botsToAdd;
            Group::MemberSlotList const& slots = group->GetMemberSlots();
            for (Group::MemberSlotList::const_iterator i = slots.begin(); i != slots.end(); ++i)
            {
                ObjectGuid member = i->guid;
                if (member == player->GetObjectGuid())
                    continue;

                if (!IsFreeBot(member.GetCounter()))
                    continue;

                if (sObjectMgr.GetPlayer(member))
                    continue;

                if (GetPlayerBot(member))
                    continue;

                botsToAdd.push_back(member.GetCounter());
            }

            if (botsToAdd.empty())
                return;

            uint32 maxToAdd = urand(1, 5);
            uint32 counter = 0;
            for (auto& guid : botsToAdd)
            {
                if (counter >= maxToAdd)
                    break;

                if (sPlayerbotAIConfig.IsFreeAltBot(guid))
                {
                    for (auto& bot : sPlayerbotAIConfig.freeAltBots)
                    {
                        if (bot.second == guid)
                        {
                            Player* player = GetPlayerBot(bot.second);
                            if (!player)
                            {
                                AddPlayerBot(bot.second, bot.first);
                            }
                        }
                    }
                }
                else
                    AddRandomBot(guid);

                counter++;
                totalCounter++;
            }
        }
    }

    if (totalCounter)
        sLog.outDetail("Added %u offline bots from groups", totalCounter);
}

Item* RandomPlayerbotMgr::CreateTempItem(uint32 item, uint32 count, Player const* player, uint32 randomPropertyId)
{
    if (count < 1)
        return nullptr;                                        // don't create item at zero count

    if (ItemPrototype const* pProto = ObjectMgr::GetItemPrototype(item))
    {
        if (count > pProto->GetMaxStackSize())
            count = pProto->GetMaxStackSize();

        MANGOS_ASSERT(count != 0 && "pProto->Stackable == 0 but checked at loading already");

        Item* pItem = NewItemOrBag(pProto);
        if (pItem->Create(0, item, player))
        {
            pItem->SetCount(count);
            if (int32 randId = randomPropertyId ? randomPropertyId : Item::GenerateItemRandomPropertyId(item))
                pItem->SetItemRandomProperties(randId);

            return pItem;
        }
        delete pItem;
    }
    return nullptr;
}

InventoryResult RandomPlayerbotMgr::CanEquipUnseenItem(Player* player, uint8 slot, uint16& dest, uint32 item)
{
    dest = 0;
    Item* pItem = RandomPlayerbotMgr::CreateTempItem(item, 1, player);

    if (pItem)
    {
        InventoryResult result = player->CanEquipItem(slot, dest, pItem, true, false);

        pItem->RemoveFromUpdateQueueOf(player);

        if (!player->GetItemUpdateQueue().empty() && !player->GetItemUpdateQueue().back()) //Prevent queue overflow.
            player->GetItemUpdateQueue().pop_back();

        delete pItem;
        return result;
    }

    return EQUIP_ERR_ITEM_NOT_FOUND;
}

void RandomPlayerbotMgr::SaveCurTime()
{
    if (!EventTimeSyncTimer || time(NULL) > (EventTimeSyncTimer + 60))
        EventTimeSyncTimer = time(NULL);

    SetValue(uint32(0), "current_time", uint32(time(nullptr)));
}

void RandomPlayerbotMgr::SyncEventTimers()
{
    uint32 oldTime = GetValue(uint32(0), "current_time");
    if (oldTime)
    {
        uint32 curTime = time(nullptr);
        uint32 timeDiff = curTime - oldTime;
        CharacterDatabase.PExecute("UPDATE ai_playerbot_random_bots SET time = time + %u WHERE owner = 0 AND bot <> 0", timeDiff);
    }
}

void RandomPlayerbotMgr::CheckPlayers()
{
    if (!PlayersCheckTimer || time(NULL) > (PlayersCheckTimer + 60))
        PlayersCheckTimer = time(NULL);

    sLog.outDetail("Checking Players...");

    uint32 newPlayersLevel = 0;

    for (auto i : players)
    {
        Player* player = i.second;

        if (player->IsGameMaster())
            continue;

        //if (player->GetSession()->GetSecurity() > SEC_PLAYER)
        //    continue;

        if (player->GetLevel() > newPlayersLevel)
            newPlayersLevel = player->GetLevel();
    }

    if(playersLevel!= newPlayersLevel)
        sLog.outDetail("Max player level is %d, max bot level changed from %d to %d", newPlayersLevel, playersLevel, newPlayersLevel);
    else
        sLog.outDetail("Max player level is %d, max bot level set to %d", newPlayersLevel, newPlayersLevel);

    playersLevel = newPlayersLevel;

    return;
}

void RandomPlayerbotMgr::ScheduleRandomize(uint32 bot, uint32 time)
{
    SetEventValue(bot, "randomize", 1, time);
}

void RandomPlayerbotMgr::ScheduleTeleport(uint32 bot, uint32 time)
{
    if (!time)
        time = 60 + urand(sPlayerbotAIConfig.randomBotTeleportMinInterval, sPlayerbotAIConfig.randomBotTeleportMaxInterval);
    SetEventValue(bot, "teleport", 1, time);
}

void RandomPlayerbotMgr::ScheduleChangeStrategy(uint32 bot, uint32 time)
{
    if (!time)
        time = urand(sPlayerbotAIConfig.minRandomBotChangeStrategyTime, sPlayerbotAIConfig.maxRandomBotChangeStrategyTime);
    SetEventValue(bot, "change_strategy", 1, time);
}

bool RandomPlayerbotMgr::AddRandomBot(uint32 bot)
{
    Player* player = GetPlayerBot(bot);
    if (player)
        return true;

    uint32 accountId = sObjectMgr.GetPlayerAccountIdByGUID(ObjectGuid(HIGHGUID_PLAYER, bot));

    if (!sPlayerbotAIConfig.IsInRandomAccountList(accountId))
    {
        sLog.outError("Bot #%d login fail: Not random bot!", bot);
        return false;
    }

    if (!GetEventValue(bot, "login"))
    {
        AddPlayerBot(bot, 0);
        SetEventValue(bot, "add", 1, urand(sPlayerbotAIConfig.minRandomBotInWorldTime, sPlayerbotAIConfig.maxRandomBotInWorldTime));
        SetEventValue(bot, "logout", 0, 0);
        SetEventValue(bot, "login", 1, -1);
        uint32 randomTime = urand(sPlayerbotAIConfig.minRandomBotReviveTime, sPlayerbotAIConfig.maxRandomBotReviveTime);
        SetEventValue(bot, "update", 1, randomTime);
        currentBots.push_back(bot);
        sLog.outDetail("Random bot added #%d", bot);
    }

    return true;
}

void RandomPlayerbotMgr::MovePlayerBot(uint32 guid, PlayerbotHolder* newHolder)
{
    if (!sPlayerbotAIConfig.enabled)
        return;

    players[guid] = this->GetPlayerBot(guid);
    PlayerbotHolder::MovePlayerBot(guid, newHolder);
}

bool RandomPlayerbotMgr::ProcessBot(uint32 bot)
{
    Player* player = GetPlayerBot(bot);
    if (player && sPlayerbotAIConfig.IsFreeAltBot(player))
    {
        return false;
    }

    PlayerbotAI* ai = player ? player->GetPlayerbotAI() : NULL;

#ifdef GenerateBotTests
    if (player && ai)
    {
        // Suppress the roam lifecycle (logout / randomize / strategy churn / grind teleports) for
        // scenario hosts AND their party members: a mid-run member logout leaves the group short a
        // slot and trips the "group size" abort monitor with everyone still alive in the instance.
        bool isTestProtected = false;
        AiObjectContext* ctx = ai->GetAiObjectContext();
        if (ctx && ctx->GetValue<bool>("manual bool", "is running test")->Get())
            isTestProtected = true;
        else if (Group* group = player->GetGroup())
        {
            Player* leader = sObjectMgr.GetPlayer(group->GetLeaderGuid());
            PlayerbotAI* leaderAi = leader ? leader->GetPlayerbotAI() : NULL;
            AiObjectContext* leaderCtx = leaderAi ? leaderAi->GetAiObjectContext() : NULL;
            if (leaderCtx && leaderCtx->GetValue<bool>("manual bool", "is running test")->Get())
                isTestProtected = true;
        }

        if (isTestProtected)
            return false;
    }
#endif

    bool botsAllowedInWorld = !sPlayerbotAIConfig.randomBotLoginWithPlayer || (!players.empty() && sWorld.GetActiveSessionCount() > 0);

    bool isValid = true;
   
    if (sPlayerbotAIConfig.randomBotTimedLogout && !GetEventValue(bot, "add") && !sPlayerbotAIConfig.asyncBotLogin) // RandomBotInWorldTime is expired.
        isValid = false;
    else if(!botsAllowedInWorld)                                               // Logout if all players logged out
        isValid = false;

    //Log out bot
    if (!isValid)
    {
        if (botsAllowedInWorld && player && (player->GetGroup() || player->GetGroupInvite() || player->InBattleGround() || player->InBattleGroundQueue()))
        {
            SetEventValue(bot, "add", 1, 120);                                 // Delay logout for 2 minutes while in group or BG.
            return false;
        }

        if (!player || !player->IsInWorld())
            sLog.outDetail("Bot #%d: log out", bot);
        else
            sLog.outDetail("Bot #%d %s:%d <%s>: log out", bot, IsAlliance(player->getRace()) ? "A" : "H", player->GetLevel(), player->GetName());

        currentBots.remove(bot);
        SetEventValue(bot, "add", 0, 0);

        if (!player)
        {
            return false;
        }    

        LogoutPlayerBot(bot);

        if (sPlayerbotAIConfig.randomBotTimedOffline)
        {
            uint32 logout = GetEventValue(bot, "logout");

            if (!logout)
                SetEventValue(bot, "logout", 1, urand(sPlayerbotAIConfig.minRandomBotInWorldTime, sPlayerbotAIConfig.maxRandomBotInWorldTime));
        }

        return false;
    }

    //Log in bot (Added in AddRandomBots)
    if (!player)
    {
        if (!botsAllowedInWorld)
            return false;

        if (GetEventValue(bot, "login"))
            return true;

        AddPlayerBot(bot, 0);

        SetEventValue(bot, "login", 1, -1); // This will be reset to 0 on server startup. Check RandomPlayerbotMgr constructor

        uint32 randomTime = urand(sPlayerbotAIConfig.minRandomBotReviveTime, sPlayerbotAIConfig.maxRandomBotReviveTime);
        SetEventValue(bot, "update", 1, randomTime);

        return true;
    }

    if (!player->IsInWorld() || player->IsBeingTeleported() || player->GetSession()->isLogingOut()) //Skip bots that are in limbo.
        return false;

    if(GetEventValue(bot, "login"))
        SetEventValue(bot, "login", 0, 0); //Bot is no longer loggin in.

    uint32 update = GetEventValue(bot, "update");
    //Update the bot
    if (!update)
    {
        //Clean up expired values
        if (ai && !ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT))
            ai->GetAiObjectContext()->ClearExpiredValues();

        //Randomize/teleport bot
        if (!sPlayerbotAIConfig.disableRandomLevels)
        {
            if (player->GetGroup() || player->IsTaxiFlying())
                return false;

            bool update = true;
            if (ai)
            {
                if (!sRandomPlayerbotMgr.IsRandomBot(player))
                    update = false;

                if (player->GetGroup() && ai->GetGroupMaster() && (!ai->GetGroupMaster()->GetPlayerbotAI() || ai->GetGroupMaster()->GetPlayerbotAI()->IsRealPlayer()))
                    update = false;

                if (ai->HasPlayerNearby())
                    update = false;
            }
            if (update)
                ProcessBot(player);
        }

        uint32 randomTime = urand(sPlayerbotAIConfig.minRandomBotReviveTime, sPlayerbotAIConfig.maxRandomBotReviveTime * 5);
        SetEventValue(bot, "update", 1, randomTime);
        return true;
    }

    return false;
}

bool RandomPlayerbotMgr::ProcessBot(Player* player)
{
    if (!player || !player->IsInWorld() || player->IsBeingTeleported() || player->GetSession()->isLogingOut())
        return false;

    uint32 bot = player->GetGUIDLow();

    if (player->InBattleGround())
        return false;

    if (player->InBattleGroundQueue())
        return false;

    // only teleport idle bots
    bool idleBot = false;
    TravelTarget* target = player->GetPlayerbotAI()->GetAiObjectContext()->GetValue<TravelTarget*>("travel target")->Get();
    if (target)
    {
        if (target->GetTravelState() == TravelState::TRAVEL_STATE_IDLE)
            idleBot = true;
    }
    else
        idleBot = true;

    if (idleBot)
    {
        uint32 randomize = GetEventValue(bot, "randomize");
        if (!randomize)
        {
            bool randomiser = true;
            if (player->GetGuildId())
            {
                Guild* guild = sGuildMgr.GetGuildById(player->GetGuildId());
                uint32 accountId = sObjectMgr.GetPlayerAccountIdByGUID(guild->GetLeaderGuid());
                if (!sPlayerbotAIConfig.IsInRandomAccountList(accountId))
                {
                    int32 rank = guild->GetRank(player->GetObjectGuid());
                    randomiser = rank < 4 ? false : true;
                }
            }

            if (randomiser)
            {
                Randomize(player);
                return true;
            }
        }

        uint32 changeStrategy = GetEventValue(bot, "change_strategy");
        if (!changeStrategy)
        {
            if (sPlayerbotAIConfig.enableRandomTeleports)
            {
                sLog.outDetail("Changing strategy for bot #%d %s:%d <%s>", bot, player->GetTeam() == ALLIANCE ? "A" : "H", player->GetLevel(), player->GetName());
                ChangeStrategy(player);
                ScheduleChangeStrategy(bot);
            }
            else
            {
                sLog.outDetail("Changing strategy for bot #%d %s:%d <%s> is supposed to happen, but enableRandomTeleports = false", bot, player->GetTeam() == ALLIANCE ? "A" : "H", player->GetLevel(), player->GetName());
            }
            return true;
        }

        uint32 teleport = GetEventValue(bot, "teleport");
        if (!teleport && players.size())
        {
            if (sPlayerbotAIConfig.enableRandomTeleports)
            {
                sLog.outDetail("Bot #%d %s:%d <%s>: sent to grind", bot, player->GetTeam() == ALLIANCE ? "A" : "H", player->GetLevel(), player->GetName());
                RandomTeleportForLevel(player, true);
                ScheduleTeleport(bot);
            }
            else
            {
                sLog.outDetail("Bot #%d %s:%d <%s>: supposed to be sent to grind, but enableRandomTeleports = false", bot, player->GetTeam() == ALLIANCE ? "A" : "H", player->GetLevel(), player->GetName());
            }
            return true;
        }
    }

    return false;
}

void RandomPlayerbotMgr::Revive(Player* player)
{
    uint32 bot = player->GetGUIDLow();

    //sLog.outString("Bot %d revived", bot);
    SetEventValue(bot, "dead", 0, 0);
    SetEventValue(bot, "revive", 0, 0);

    if (sServerFacade.GetDeathState(player) == CORPSE)
    {
        RandomTeleport(player);
    }
    else
    {
        RandomTeleportForLevel(player, false);
    }
}

void RandomPlayerbotMgr::RandomTeleport(Player* bot, std::vector<WorldLocation>& locs, bool hearth, bool activeOnly)
{
    if (bot->IsBeingTeleported())
        return;

    if (bot->InBattleGround())
        return;

    if (bot->InBattleGroundQueue())
        return;

    if (bot->GetLevel() < 5)
        return;

    if (bot->GetGroup() && !bot->GetGroup()->IsLeader(bot->GetObjectGuid()))
        return;

    if (bot->IsTaxiFlying() && bot->GetPlayerbotAI()->HasPlayerNearby())
        return;

    if (locs.empty())
    {
        sLog.outError("Cannot teleport bot %s - no locations available", bot->GetName());
        return;
    }

    std::vector<WorldPosition> tlocs;
    tlocs.reserve(locs.size());

    for (auto& loc : locs)
        tlocs.push_back(WorldPosition(loc));

    // Do not teleport to maps disabled in config.
    tlocs.erase(std::remove_if(tlocs.begin(), tlocs.end(), [](const WorldPosition& l)
    {
        return std::find(sPlayerbotAIConfig.randomBotMaps.begin(), sPlayerbotAIConfig.randomBotMaps.end(), l.getMapId()) == sPlayerbotAIConfig.randomBotMaps.end();
    }), tlocs.end());

    // Closer points are more likely to end up at the front. This does not touch terrain.
    tlocs = WorldPosition(bot).GetNextPoint(tlocs, 0);

    // Active-only used to call GetZoneId on every candidate, which loads map and mmap tiles.
    // Keep only points on a continent that is already created and has an active zone.
    // The specific zone is checked once, on the candidate actually teleported to.
    if (sPlayerbotAIConfig.randomBotTeleportNearPlayer && activeOnly)
    {
        tlocs.erase(std::remove_if(tlocs.begin(), tlocs.end(), [](const WorldPosition& l)
        {
            Map* tMap = sMapMgr.FindMap(l.getMapId(), 0);
            return !tMap || !tMap->IsContinent() || !tMap->HasActiveZones();
        }), tlocs.end());
    }

    if (tlocs.empty())
    {
        sLog.outError("Cannot teleport bot %s - no locations available", bot->GetName());
        return;
    }

    auto pmo = sPerformanceMonitor.start(PERF_MON_RNDBOT, "RandomTeleportByLocations");

    for (size_t i = 0; i < tlocs.size(); ++i)
    {
        for (int attemtps = 0; attemtps < 3; ++attemtps)
        {
            WorldLocation loc = tlocs[i];

#ifdef MANGOSBOT_ONE
            // Teleport to Dark Portal area if event is in progress
            if (sWorldState.GetExpansion() == EXPANSION_NONE && bot->GetLevel() > 54 && urand(0, 100) > 20)
            {
                if (urand(0, 1))
                    loc = WorldLocation(uint32(0), -11772.43f, -3272.84f, -17.9f, 3.32447f);
                else
                    loc = WorldLocation(uint32(0), -11741.70f, -3130.3f, -11.7936f, 3.32447f);
            }
#endif

            float x = loc.coord_x + (attemtps > 0 ? urand(0, sPlayerbotAIConfig.grindDistance) - sPlayerbotAIConfig.grindDistance / 2 : 0);
            float y = loc.coord_y + (attemtps > 0 ? urand(0, sPlayerbotAIConfig.grindDistance) - sPlayerbotAIConfig.grindDistance / 2 : 0);
            float z = loc.coord_z;

            Map* map = sMapMgr.FindMap(loc.mapid, 0);
            if (!map)
                continue;

            // One area lookup per attempt, and only after the map already exists.
            // GetZoneAndAreaId on the whole candidate list was the mmap dtAlloc path.
            uint32 zoneId = 0;
            uint32 areaId = 0;
            sTerrainMgr.GetZoneAndAreaId(zoneId, areaId, loc.mapid, x, y, z);
            AreaTableEntry const* area = GetAreaEntryByAreaID(areaId);
            if (!area)
                continue;

            if (activeOnly && sPlayerbotAIConfig.randomBotTeleportNearPlayer)
            {
                uint32 activeZoneId = zoneId ? zoneId : areaId;
                if (!map->HasActiveZone(activeZoneId))
                    continue;

                if (sPlayerbotAIConfig.randomBotTeleportNearPlayerMaxAmount > 0 && sPlayerbotAIConfig.randomBotTeleportNearPlayerMaxAmountRadius > 0.0f)
                {
                    uint32 botsNearTeleportPoint = 0;
                    WorldPosition dest(loc.mapid, x, y, z, 0.0f);
                    ForEachPlayerbot([&](Player* otherBot)
                    {
                        if (otherBot && otherBot->IsInWorld() && !otherBot->IsBeingTeleported() && activeZoneId == otherBot->GetZoneId())
                        {
                            if (dest.fDist(WorldPosition(otherBot)) <= sPlayerbotAIConfig.randomBotTeleportNearPlayerMaxAmountRadius)
                                botsNearTeleportPoint++;
                        }
                    });

                    if (botsNearTeleportPoint >= sPlayerbotAIConfig.randomBotTeleportNearPlayerMaxAmount)
                        continue;
                }
            }

            // Starter-zone and enemy-faction checks used to run on every stored location.
            if (zoneId && zoneId != areaId)
            {
                AreaTableEntry const* zone = GetAreaEntryByAreaID(zoneId);
                if (!zone)
                    continue;

                bool isEnemyZone = false;
                switch (zone->team)
                {
                case AREATEAM_ALLY:
                    isEnemyZone = bot->GetTeam() != ALLIANCE;
                    break;
                case AREATEAM_HORDE:
                    isEnemyZone = bot->GetTeam() != HORDE;
                    break;
                default:
                    break;
                }
                if (isEnemyZone && (bot->GetLevel() < 21 || (zone->flags & AREA_FLAG_CAPITAL)))
                    continue;

                if (bot->GetLevel() < 30)
                {
                    if ((zoneId == 12 || zoneId == 40) && bot->getRace() != RACE_HUMAN)
                        continue;
                    if ((zoneId == 1 || zoneId == 38) && bot->getRace() != RACE_DWARF)
                        continue;
                    if ((zoneId == 85 || zoneId == 130) && bot->getRace() != RACE_UNDEAD)
                        continue;
                    if ((zoneId == 141 || zoneId == 148) && bot->getRace() != RACE_NIGHTELF)
                        continue;
                    if ((zoneId == 14 || zoneId == 17) && !(bot->getRace() == RACE_ORC || bot->getRace() == RACE_TROLL))
                        continue;
                    if (zoneId == 215 && bot->getRace() != RACE_TAUREN)
                        continue;
                    if ((zoneId == 44 || zoneId == 10) && bot->GetTeam() != ALLIANCE)
                        continue;
#ifndef MANGOSBOT_ZERO
                    if ((zoneId == 3524 || zoneId == 3525) && bot->getRace() != RACE_DRAENEI)
                        continue;
                    if ((zoneId == 3430 || zoneId == 3433) && bot->getRace() != RACE_BLOODELF)
                        continue;
#endif
                }
            }

            bool isEnemyArea = false;
            switch (area->team)
            {
            case AREATEAM_ALLY:
                isEnemyArea = bot->GetTeam() != ALLIANCE;
                break;
            case AREATEAM_HORDE:
                isEnemyArea = bot->GetTeam() != HORDE;
                break;
            default:
                break;
            }
            if (isEnemyArea && bot->GetLevel() < 21)
                continue;

#ifndef MANGOSBOT_ZERO
            // Do not teleport to outland before portal opening (allow new races zones)
            if (sWorldState.GetExpansion() == EXPANSION_NONE && (loc.mapid == 571 || (loc.mapid == 530 && area->team != 2 && area->team != 4)))
                continue;
#endif

#ifdef MANGOSBOT_TWO
            float ground = map->GetHeight(bot->GetPhaseMask(), x, y, z + 0.5f);
#else
            float ground = map->GetHeight(x, y, z + 0.5f);
#endif
            if (ground <= INVALID_HEIGHT)
                continue;

            z = 0.05f + ground;
            sLog.outDetail("Random teleporting bot %s to %s %f,%f,%f (%u/%zu locations)",
                bot->GetName(), area->area_name[0], x, y, z, attemtps, tlocs.size());

            if (bot->IsTaxiFlying())
                bot->GetMotionMaster()->MovementExpired();

            if (hearth)
                bot->SetHomebindToLocation(loc, area->ID);

            bot->GetMotionMaster()->Clear();
            PlayerbotAI::TeleportSafe(bot, loc.mapid, x, y, z, 0);
            bot->SendHeartBeat();
            bot->GetPlayerbotAI()->Reset(true);

            if (bot->GetGroup())
            {
                for (GroupReference* gref = bot->GetGroup()->GetFirstMember(); gref; gref = gref->next())
                {
                    Player* member = gref->getSource();
                    if (!member || member == bot)
                        continue;

                    // A member in transfer is skipped: it can be without a map until it
                    // lands, and resetting its movement needs one.
                    if (!member->IsInWorld() || member->IsBeingTeleported())
                        continue;

                    // RandomTeleport is only reached from ProcessBot, which runs on the world
                    // thread with every map worker parked, so members can be touched directly
                    // even when they are on another map.
                    if (member->IsTaxiFlying())
                        member->GetMotionMaster()->MovementExpired();
                    if (hearth)
                        member->SetHomebindToLocation(loc, area->ID);

                    member->GetMotionMaster()->Clear();
                    PlayerbotAI::TeleportSafe(member, loc.mapid, x, y, z, 0);
                    member->SendHeartBeat();
                    if (PlayerbotAI* memberAi = member->GetPlayerbotAI())
                        memberAi->Reset(true);
                }
            }
            return;
        }
    }

    sLog.outError("Cannot teleport bot %s - no locations available", bot->GetName());
}

std::vector<std::pair<uint32, uint32>> RandomPlayerbotMgr::RpgLocationsNear(WorldLocation pos, const std::map<uint32, std::map<uint32, std::vector<std::string>>>& areaNames, uint32 radius)
{
    std::vector<std::pair<uint32, uint32>> results;
    float minDist = FLT_MAX;
    WorldPosition areaPos(pos);
    std::string hasZone = "-", wantZone = areaPos.getAreaName(true, true);

    for (uint32 level = 1; level < sPlayerbotAIConfig.randomBotMaxLevel + 1; level++)
    {
        for (uint32 r = 1; r < MAX_RACES; r++)
        {
            uint32 i = 0;
            for (auto p : rpgLocsCacheLevel[r][level])
            {
                std::string currentZone = areaNames.at(level).at(r)[i];
                i++;

                if (currentZone != wantZone && hasZone == wantZone) //If we already have the right id but this location isn't in the right id. Skip it.
                    continue;

                if (currentZone == wantZone && hasZone != wantZone) //If this is the first spot with a good area id use this now.
                    minDist = FLT_MAX;

                float dist = WorldPosition(pos).fDist(p);

                if (dist > radius || dist > minDist)
                    continue;

                if (dist < minDist)
                    results.clear();

                results.push_back(std::make_pair(r, level));

                hasZone = currentZone;

                minDist = dist;
            }
        }
    }

    return results;
}

void RandomPlayerbotMgr::PrepareTeleportCache()
{
    uint32 maxLevel = sPlayerbotAIConfig.randomBotMaxLevel;
    if (maxLevel > sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL))
        maxLevel = sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL);

    auto results = CharacterDatabase.PQuery("SELECT `map_id`, `x`, `y`, `z`, `level` FROM `ai_playerbot_tele_cache`");
    if (results)
    {
        sLog.outString("Loading random teleport caches for %d levels...", maxLevel);
        do
        {
            Field* fields = results->Fetch();
            uint16 mapId = fields[0].GetUInt16();
            float x = fields[1].GetFloat();
            float y = fields[2].GetFloat();
            float z = fields[3].GetFloat();
            uint16 level = fields[4].GetUInt16();
            WorldLocation loc(mapId, x, y, z, 0);
            locsPerLevelCache[level].push_back(loc);
        } while (results->NextRow());
    }
    else
    {
        sLog.outString("Preparing random teleport caches for %d levels...", maxLevel);
        BarGoLink bar(maxLevel);
        for (uint8 level = 1; level <= maxLevel; level++)
        {
            auto results = WorldDatabase.PQuery("SELECT `map`, `position_x`, `position_y`, `position_z` "
                "FROM (SELECT `map`, `position_x`, `position_y`, `position_z`, t.maxlevel, t.minlevel, "
                "%u - (t.maxlevel + t.minlevel) / 2 delta "
                "FROM creature c INNER JOIN creature_template t ON c.id = t.entry WHERE t.CreatureType != 8 AND t.NpcFlags = 0 AND t.Rank = 0 AND NOT (t.extraFlags & 1024 OR t.extraFlags & 65536 OR t.extraflags & 64 OR t.unitFlags & 256 OR t.unitFlags & 512) AND t.lootid != 0) q "
                "WHERE delta >= 0 AND delta <= %u AND map in (%s)",
                level,
                sPlayerbotAIConfig.randomBotTeleLevel,
                sPlayerbotAIConfig.randomBotMapsAsString.c_str()
            );
            if (results)
            {
                CharacterDatabase.BeginTransaction();
                do
                {
                    Field* fields = results->Fetch();
                    uint16 mapId = fields[0].GetUInt16();
                    float x = fields[1].GetFloat();
                    float y = fields[2].GetFloat();
                    float z = fields[3].GetFloat();
                    WorldLocation loc(mapId, x, y, z, 0);
                    locsPerLevelCache[level].push_back(loc);

                    CharacterDatabase.PExecute("INSERT INTO `ai_playerbot_tele_cache` (`level`, `map_id`, `x`, `y`, `z`) VALUES (%u, %u, %f, %f, %f)",
                        level, mapId, x, y, z);
                } while (results->NextRow());
                CharacterDatabase.CommitTransaction();
            }
            bar.step();
        }
    }

    sLog.outString("Preparing RPG teleport caches for %d factions...", sFactionTemplateStore.GetNumRows());

    results = WorldDatabase.PQuery("SELECT map, position_x, position_y, position_z, "
        "r.race, r.minl, r.maxl "
        "FROM creature c INNER JOIN ai_playerbot_rpg_races r ON c.id = r.entry "
        "WHERE r.race < 15");

    if (results)
    {
        do
        {
            for (uint32 level = 1; level < sPlayerbotAIConfig.randomBotMaxLevel + 1; level++)
            {
                Field* fields = results->Fetch();
                uint16 mapId = fields[0].GetUInt16();
                float x = fields[1].GetFloat();
                float y = fields[2].GetFloat();
                float z = fields[3].GetFloat();
                //uint32 faction = fields[4].GetUInt32();
                //string name = fields[5].GetCppString();
                uint32 race = fields[4].GetUInt32();
                uint32 minl = fields[5].GetUInt32();
                uint32 maxl = fields[6].GetUInt32();

                if (level > maxl || level < minl) continue;

                WorldLocation loc(mapId, x, y, z, 0);
                for (uint32 r = 1; r < MAX_RACES; r++)
                {
                    if (race == r || race == 0) rpgLocsCacheLevel[r][level].push_back(loc);
                }
            }
            //bar.step();
        } while (results->NextRow());
    }

    sLog.outString("Enhancing RPG teleport cache");

    std::map<uint32, std::map<uint32, std::vector<std::string>>> areaNames;

    for (uint32 level = 1; level < sPlayerbotAIConfig.randomBotMaxLevel + 1; level++)
    {
        for (uint32 r = 1; r < MAX_RACES; r++)
        {
            for (auto p : rpgLocsCacheLevel[r][level])
            {
                areaNames[level][r].push_back(WorldPosition(p).getAreaName(true, true));
            }
        }
    }

    std::vector<std::pair<std::pair<uint32, uint32>, WorldPosition>> newPoints;
    std::vector<std::pair<std::pair<uint32, uint32>, GuidPosition>> innPoints;

    //Static portals.
    for (auto& goData : WorldPosition().getGameObjectsNear(0, 0))
    {
        GuidPosition go(goData);

        auto data = sGOStorage.LookupEntry<GameObjectInfo>(go.GetEntry());

        if (!data)
            continue;

        if (data->type != GAMEOBJECT_TYPE_SPELLCASTER)
            continue;

        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(data->spellcaster.spellId);

        if (pSpellInfo->EffectTriggerSpell[0])
            pSpellInfo = sServerFacade.LookupSpellInfo(pSpellInfo->EffectTriggerSpell[0]);

        if (pSpellInfo->Effect[0] != SPELL_EFFECT_TELEPORT_UNITS && pSpellInfo->Effect[1] != SPELL_EFFECT_TELEPORT_UNITS && pSpellInfo->Effect[2] != SPELL_EFFECT_TELEPORT_UNITS)
            continue;

        SpellTargetPosition const* pos = sSpellMgr.GetSpellTargetPosition(pSpellInfo->Id);

        if (!pos)
            continue;

        std::vector<std::pair<uint32, uint32>> ranges = RpgLocationsNear(WorldPosition(pos), areaNames);

        for (auto& range : ranges)
            newPoints.push_back(std::make_pair(std::make_pair(range.first, range.second), pos));
    }

    //Creatures.
    for (auto& creatureData : WorldPosition().getCreaturesNear(0, 0))
    {
        CreatureInfo const* cInfo = ObjectMgr::GetCreatureTemplate(creatureData->second.id);

        if (!cInfo)
            continue;

        if (cInfo->ExtraFlags & CREATURE_EXTRA_FLAG_INVISIBLE)
            continue;

        std::vector<uint32> allowedNpcFlags;

        allowedNpcFlags.push_back(UNIT_NPC_FLAG_BATTLEMASTER);
        allowedNpcFlags.push_back(UNIT_NPC_FLAG_BANKER);
        allowedNpcFlags.push_back(UNIT_NPC_FLAG_AUCTIONEER);
        allowedNpcFlags.push_back(UNIT_NPC_FLAG_TRAINER);
        allowedNpcFlags.push_back(UNIT_NPC_FLAG_VENDOR);
        allowedNpcFlags.push_back(UNIT_NPC_FLAG_REPAIR);
        allowedNpcFlags.push_back(UNIT_NPC_FLAG_INNKEEPER);

        for (auto flag : allowedNpcFlags)
        {          
            if ((cInfo->NpcFlags & flag) != 0)
            {
                std::vector<std::pair<uint32, uint32>> ranges = RpgLocationsNear(WorldPosition(creatureData), areaNames);

                if (cInfo->NpcFlags & UNIT_NPC_FLAG_INNKEEPER)
                {
                    for (auto& range : ranges)
                        innPoints.push_back(std::make_pair(std::make_pair(range.first, range.second), creatureData));
                }
                else
                {
                    for (auto& range : ranges)
                        newPoints.push_back(std::make_pair(std::make_pair(range.first, range.second), creatureData));
                }
                break;
            }
        }
    }

    for (auto newPoint : newPoints)
        rpgLocsCacheLevel[newPoint.first.first][newPoint.first.second].push_back(newPoint.second);
    
    for (auto innPoint : innPoints)
        innCacheLevel[innPoint.first.first][innPoint.first.second].push_back(std::make_pair(innPoint.second, innPoint.second));
}

void RandomPlayerbotMgr::PrintTeleportCache()
{
    sPlayerbotAIConfig.openLog("telecache.csv", "w");

    for (auto& l : sRandomPlayerbotMgr.locsPerLevelCache)
    {
        uint32 level = l.first;
        for (auto& p : l.second)
        {
            std::ostringstream out;
            out << level << ",";
            WorldPosition(p).printWKT(out);
            out << "LEVEL" << ",0," << WorldPosition(p).getAreaName(true, true);
            sPlayerbotAIConfig.logRaw("telecache.csv", out.str());
        }
    }

    for (auto r : sRandomPlayerbotMgr.rpgLocsCacheLevel)
    {
        uint32 race =  r.first;
        for (auto& l : r.second)
        {
            uint32 level = l.first;
            for (auto& p : l.second)
            {
                std::ostringstream out;
                out << level << ",";
                WorldPosition(p).printWKT(out);
                out << "RPG" << "," << race << "," << WorldPosition(p).getAreaName(true, true);
                sPlayerbotAIConfig.logRaw("telecache.csv", out.str());
            }
        }
    }
}

void RandomPlayerbotMgr::RandomTeleportForLevel(Player* bot, bool activeOnly)
{
    if (bot->InBattleGround())
        return;

    sLog.outDetail("Preparing location to random teleporting bot %s for level %u", bot->GetName(), bot->GetLevel());
    RandomTeleport(bot, locsPerLevelCache[bot->GetLevel()], false, activeOnly);
    Refresh(bot);

    WorldPosition botPos(bot);

    ObjectGuid closestInn;
    float minDistance = -1.0f;
    for (auto& [innGuid, innPosition] : innCacheLevel[bot->getRace()][bot->GetLevel()])
    {
        float distance = botPos.sqDistance(innPosition);
        if (minDistance > 0 || distance >= minDistance)
            continue;

        minDistance = distance;
        closestInn = innGuid;
    }

    if (closestInn)
    {
        WorldPacket data(SMSG_TRAINER_BUY_SUCCEEDED, (8 + 4));
        data << closestInn;
        data << uint32(3286);                                   // Bind
        bot->GetSession()->SendPacket(data);
    }
}

void RandomPlayerbotMgr::RandomTeleport(Player* bot)
{
    if (bot->InBattleGround())
        return;

    if (bot->GetTransport() && bot->GetPlayerbotAI() && MovementAction::IsRiding(bot->GetPlayerbotAI()))
        return;

    auto pmo = sPerformanceMonitor.start(PERF_MON_RNDBOT, "RandomTeleport");

    RandomTeleportForLevel(bot, true);

    pmo.reset();

    Refresh(bot);
}

void RandomPlayerbotMgr::InstaRandomize(Player* bot)
{
    sRandomPlayerbotMgr.Randomize(bot);

    if(bot->GetLevel() > sWorld.getConfig(CONFIG_UINT32_START_PLAYER_LEVEL))
        sRandomPlayerbotMgr.RandomTeleportForLevel(bot, false);
}

void RandomPlayerbotMgr::Randomize(Player* bot)
{
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetSession()->isLogingOut())
        return;

    bool initialRandom = false;
    if (bot->GetLevel() <= sPlayerbotAIConfig.randombotStartingLevel)
        initialRandom = true;
#ifdef MANGOSBOT_TWO
    else if (bot->GetLevel() < 60 && bot->getClass() == CLASS_DEATH_KNIGHT)
        initialRandom = true;
#endif

    // give bot random level if is above or below level sync
    if (!initialRandom && players.size() && sPlayerbotAIConfig.syncLevelWithPlayers)
    {
        uint32 maxLevel = std::max(sPlayerbotAIConfig.randomBotMinLevel, std::min(playersLevel + sPlayerbotAIConfig.syncLevelMaxAbove, sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL)));
        if (bot->GetLevel() > maxLevel || (bot->GetLevel() + sPlayerbotAIConfig.syncLevelMaxAbove) < playersLevel)
            initialRandom = true;
    }

    if (initialRandom)
    {
        RandomizeFirst(bot);
        sLog.outDetail("Bot #%d %s:%d <%s>: gear/level randomised", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());
    }
    else if (sPlayerbotAIConfig.randomGearUpgradeEnabled)
    {
        UpdateGearSpells(bot);
        sLog.outDetail("Bot #%d %s:%d <%s>: gear upgraded", bot->GetGUIDLow(), bot->GetTeam() == ALLIANCE ? "A" : "H", bot->GetLevel(), bot->GetName());
    }
    else
    {
        // schedule randomise
        uint32 randomTime = urand(sPlayerbotAIConfig.minRandomBotRandomizeTime, sPlayerbotAIConfig.maxRandomBotRandomizeTime);
        SetEventValue(bot->GetGUIDLow(), "randomize", 1, randomTime);
    }

    //SetValue(bot, "version", MANGOSBOT_VERSION);
}

void RandomPlayerbotMgr::UpdateGearSpells(Player* bot)
{
    auto pmo = sPerformanceMonitor.start(PERF_MON_RNDBOT, "UpgradeGear");

    uint32 maxLevel = sPlayerbotAIConfig.randomBotMaxLevel;
    if (maxLevel > sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL))
        maxLevel = sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL);

    uint32 lastLevel = GetValue(bot, "level");
    uint32 level = bot->GetLevel();
    PlayerbotFactory factory(bot, level);
    factory.Randomize(true, false);

    if (lastLevel != level)
        SetValue(bot, "level", level);

    // schedule randomise
    uint32 randomTime = urand(sPlayerbotAIConfig.minRandomBotRandomizeTime, sPlayerbotAIConfig.maxRandomBotRandomizeTime);
    SetEventValue(bot->GetGUIDLow(), "randomize", 1, randomTime);
}

void RandomPlayerbotMgr::RandomizeFirst(Player* bot)
{
    uint32 maxLevel = sPlayerbotAIConfig.randomBotMaxLevel;
    if (maxLevel > sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL))
        maxLevel = sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL);

    // if lvl sync is enabled, max level is limited by online players lvl
    if (sPlayerbotAIConfig.syncLevelWithPlayers)
        maxLevel = std::max(sPlayerbotAIConfig.randomBotMinLevel, std::min(playersLevel+ sPlayerbotAIConfig.syncLevelMaxAbove, sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL)));

    auto pmo = sPerformanceMonitor.start(PERF_MON_RNDBOT, "RandomizeFirst");
    uint32 level = urand(std::max(uint32(sWorld.getConfig(CONFIG_UINT32_START_PLAYER_LEVEL)), sPlayerbotAIConfig.randomBotMinLevel), maxLevel);

#ifdef MANGOSBOT_TWO
    if (bot->getClass() == CLASS_DEATH_KNIGHT)
        level = urand(std::max(bot->GetLevel(), sWorld.getConfig(CONFIG_UINT32_START_HEROIC_PLAYER_LEVEL)), std::max(sWorld.getConfig(CONFIG_UINT32_START_HEROIC_PLAYER_LEVEL), maxLevel));
#endif

    if (urand(0, 100) < 100 * sPlayerbotAIConfig.randomBotMaxLevelChance && level < maxLevel)
        level = maxLevel;

#ifndef MANGOSBOT_ZERO
    if (sWorldState.GetExpansion() == EXPANSION_NONE && level > 60)
        level = 60;
#endif

#ifdef MANGOSBOT_TWO
    // do not allow level down death knights
    if (bot->getClass() == CLASS_DEATH_KNIGHT && level < sWorld.getConfig(CONFIG_UINT32_START_HEROIC_PLAYER_LEVEL))
        return;

    // only randomise death knights to min lvl 60
    if (bot->getClass() == CLASS_DEATH_KNIGHT && level < 60)
        level = 60;
#endif

    if (level == sWorld.getConfig(CONFIG_UINT32_START_PLAYER_LEVEL))
        return;

    SetValue(bot, "level", level);
    PlayerbotFactory factory(bot, level);
    factory.Randomize(false, false);

    // schedule randomise
    uint32 randomTime = urand(sPlayerbotAIConfig.minRandomBotRandomizeTime, sPlayerbotAIConfig.maxRandomBotRandomizeTime);
    SetEventValue(bot->GetGUIDLow(), "randomize", 1, randomTime);

    bool hasPlayer = bot->GetPlayerbotAI()->HasRealPlayerMaster();
    bot->GetPlayerbotAI()->Reset(!hasPlayer);

    if (bot->GetGroup() && !hasPlayer)
        bot->RemoveFromGroup();
}

uint32 RandomPlayerbotMgr::GetZoneLevel(uint16 mapId, float teleX, float teleY, float teleZ)
{
	uint32 maxLevel = sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL);

	uint32 level;
    auto results = WorldDatabase.PQuery("SELECT AVG(t.minlevel) minlevel, AVG(t.maxlevel) maxlevel FROM creature c "
            "INNER JOIN creature_template t ON c.id = t.entry "
            "WHERE map = '%u' AND minlevel > 1 AND abs(position_x - '%f') < '%u' AND abs(position_y - '%f') < '%u'",
            mapId, teleX, sPlayerbotAIConfig.randomBotTeleportDistance / 2, teleY, sPlayerbotAIConfig.randomBotTeleportDistance / 2);

    if (results)
    {
        Field* fields = results->Fetch();
        uint8 minLevel = fields[0].GetUInt8();
        uint8 maxLevel = fields[1].GetUInt8();
        level = urand(minLevel, maxLevel);
        if (level > maxLevel)
            level = maxLevel;
    }
    else
    {
        level = urand(1, maxLevel);
    }

    return level;
}

void RandomPlayerbotMgr::Refresh(Player* bot)
{
    if (bot->IsBeingTeleportedFar() || !bot->IsInWorld())
        return;

    if (sServerFacade.UnitIsDead(bot))
    {
        bot->ResurrectPlayer(1.0f);
        bot->SpawnCorpseBones();
        bot->GetPlayerbotAI()->ResetStrategies();
    }

    if (sPlayerbotAIConfig.disableRandomLevels)
        return;

    if (bot->InBattleGround())
        return;

    sLog.outDetail("Refreshing bot #%d <%s>", bot->GetGUIDLow(), bot->GetName());
    auto pmo = sPerformanceMonitor.start(PERF_MON_RNDBOT, "Refresh");

    bot->GetPlayerbotAI()->Reset();

    bot->DurabilityRepairAll(false, 1.0f
#ifndef MANGOSBOT_ZERO
        , false
#endif
    );
	bot->SetHealthPercent(100);
	bot->SetPvP(true);

    PlayerbotFactory factory(bot, bot->GetLevel());
    factory.Refresh();

    if (bot->GetMaxPower(POWER_MANA) > 0)
        bot->SetPower(POWER_MANA, bot->GetMaxPower(POWER_MANA));

    if (bot->GetMaxPower(POWER_ENERGY) > 0)
        bot->SetPower(POWER_ENERGY, bot->GetMaxPower(POWER_ENERGY));

    uint32 money = bot->GetMoney();
    bot->SetMoney(money + 500 * sqrt(urand(1, bot->GetLevel() * 5)));
}

bool RandomPlayerbotMgr::IsRandomBot(Player* bot)
{
    if (bot && bot->GetPlayerbotAI())
    {
        if (bot->GetPlayerbotAI()->IsRealPlayer())
            return false;
    }
    if (bot)
    {
        if (sPlayerbotAIConfig.IsInRandomAccountList(bot->GetSession()->GetAccountId()))
            return true;

        return IsRandomBot(bot->GetGUIDLow());
    }

    return false;
}

bool RandomPlayerbotMgr::IsRandomBot(uint32 bot)
{
    ObjectGuid guid = ObjectGuid(HIGHGUID_PLAYER, bot);
    if (sPlayerbotAIConfig.IsInRandomAccountList(sObjectMgr.GetPlayerAccountIdByGUID(guid)))
        return true;

    return GetEventValue(bot, "add");
}

std::list<uint32> RandomPlayerbotMgr::GetBots()
{
    if (!currentBots.empty()) return currentBots;

    auto results = CharacterDatabase.Query(
            "SELECT bot FROM ai_playerbot_random_bots WHERE owner = 0 AND event = 'add'");

    if (results)
    {
        do
        {
            Field* fields = results->Fetch();
            uint32 bot = fields[0].GetUInt32();
            currentBots.push_back(bot);
        } while (results->NextRow());
    }

    return currentBots;
}

std::list<uint32> RandomPlayerbotMgr::GetBgBots(uint32 bracket)
{
    //if (!currentBgBots.empty()) return currentBgBots;

    auto results = CharacterDatabase.PQuery(
        "SELECT bot FROM ai_playerbot_random_bots WHERE event = 'bg' AND value = '%d'", bracket);
    std::list<uint32> BgBots;
    if (results)
    {
        do
        {
            Field* fields = results->Fetch();
            uint32 bot = fields[0].GetUInt32();
            BgBots.push_back(bot);
        } while (results->NextRow());
    }

    return BgBots;
}

uint32 RandomPlayerbotMgr::GetEventValue(uint32 bot, std::string event)
{
    // load all events at once on first event load
    bool needLoad;
    {
        std::lock_guard<std::mutex> guard(eventCacheLock);
        auto botIt = eventCache.find(bot);
        needLoad = (botIt == eventCache.end() || botIt->second.empty());
    }

    if (needLoad)
    {
        if (ai::IsInParallelBotSense())
            throw ai::SenseDeferredException{};

        std::map<std::string, CachedEvent> loaded;

        auto results = CharacterDatabase.PQuery("SELECT `event`, `value`, `time`, validIn, `data` FROM ai_playerbot_random_bots WHERE owner = 0 AND bot = '%u'", bot);
        if (results)
        {
            do
            {
                Field* fields = results->Fetch();
                CachedEvent row;
                row.value = fields[1].GetUInt32();
                row.lastChangeTime = fields[2].GetUInt32();
                row.validIn = fields[3].GetUInt32();
                row.data = fields[4].GetString();
                loaded[fields[0].GetString()] = row;
            } while (results->NextRow());
        }

        std::lock_guard<std::mutex> guard(eventCacheLock);
        for (const auto& row : loaded)
        {
            auto& botEvents = eventCache[bot];
            if (botEvents.find(row.first) == botEvents.end())
                botEvents[row.first] = row.second;
        }
    }

    CachedEvent e;
    {
        std::lock_guard<std::mutex> guard(eventCacheLock);
        if (ai::IsInParallelBotSense())
        {
            auto botIt = eventCache.find(bot);
            if (botIt != eventCache.end())
            {
                auto evIt = botIt->second.find(event);
                if (evIt != botIt->second.end())
                    e = evIt->second;
            }
        }
        else
        {
            e = eventCache[bot][event];
        }
    }

    if ((time(0) - e.lastChangeTime) >= e.validIn && event != "specNo" && event != "specLink" && event != "init" && event != "current_time" && event != "always" && event != "selfbot")
        e.value = 0;

    return e.value;
}

int32 RandomPlayerbotMgr::GetValueValidTime(uint32 bot, std::string event)
{
    std::lock_guard<std::mutex> guard(eventCacheLock);

    auto botEvents = eventCache.find(bot);
    if (botEvents == eventCache.end())
        return 0;

    auto entry = botEvents->second.find(event);
    if (entry == botEvents->second.end())
        return 0;

    CachedEvent e = entry->second;

    return e.validIn-(time(0) - e.lastChangeTime);
}

std::string RandomPlayerbotMgr::GetEventData(uint32 bot, std::string event)
{
    if (!GetEventValue(bot, event))
        return "";

    std::lock_guard<std::mutex> guard(eventCacheLock);

    auto botEvents = eventCache.find(bot);
    if (botEvents == eventCache.end())
        return "";

    auto entry = botEvents->second.find(event);
    if (entry == botEvents->second.end())
        return "";

    return entry->second.data;
}

uint32 RandomPlayerbotMgr::SetEventValue(uint32 bot, std::string event, uint32 value, uint32 validIn, std::string data)
{
    if (ai::IsInParallelBotSense())
        throw ai::SenseDeferredException{};

    // data can come from chat (.bot create): escape copies for SQL, the cache keeps the text as given
    std::string sqlEvent = event;
    std::string sqlData = data;
    CharacterDatabase.escape_string(sqlEvent);
    CharacterDatabase.escape_string(sqlData);

    CharacterDatabase.PExecute("DELETE FROM ai_playerbot_random_bots WHERE owner = 0 AND bot = '%u' AND event = '%s'",
            bot, sqlEvent.c_str());
    if (value)
    {
        if (data != "")
        {
            CharacterDatabase.PExecute(
                "INSERT INTO ai_playerbot_random_bots (owner, bot, `time`, validIn, event, `value`, `data`) VALUES ('%u', '%u', '%u', '%u', '%s', '%u', '%s')",
                0, bot, (uint32)time(0), validIn, sqlEvent.c_str(), value, sqlData.c_str());
        }
        else
        {
            CharacterDatabase.PExecute(
                "INSERT INTO ai_playerbot_random_bots (owner, bot, `time`, validIn, event, `value`) VALUES ('%u', '%u', '%u', '%u', '%s', '%u')",
                0, bot, (uint32)time(0), validIn, sqlEvent.c_str(), value);
        }
    }

    CachedEvent e(value, (uint32)time(0), validIn, data);
    {
        std::lock_guard<std::mutex> guard(eventCacheLock);
        eventCache[bot][event] = e;
    }
    return value;
}

uint32 RandomPlayerbotMgr::GetValue(uint32 bot, std::string type)
{
    return GetEventValue(bot, type);
}

uint32 RandomPlayerbotMgr::GetValue(Player* bot, std::string type)
{
    return GetValue(bot->GetObjectGuid().GetCounter(), type);
}

std::string RandomPlayerbotMgr::GetData(uint32 bot, std::string type)
{
    return GetEventData(bot, type);
}

void RandomPlayerbotMgr::SetValue(uint32 bot, std::string type, uint32 value, std::string data, int32 validIn)
{
    SetEventValue(bot, type, value, validIn == -1 ? 15*24*3600 : validIn, data);
}

void RandomPlayerbotMgr::SetValue(Player* bot, std::string type, uint32 value, std::string data, int32 validIn)
{
    SetValue(bot->GetObjectGuid().GetCounter(), type, value, data, validIn);
}

bool RandomPlayerbotMgr::HandlePlayerbotConsoleCommand(ChatHandler* handler, char const* args)
{
    if (!sPlayerbotAIConfig.enabled)
    {
        sLog.outError("Playerbot system is currently disabled!");
        return false;
    }

    bool isRA = false;
    
    if (handler->GetSession()) //Client command
        isRA = true;
    else if (static_cast<CliHandler*>(handler) && static_cast<CliHandler*>(handler)->GetAccountId()) //RA call with account.
        isRA = true;

    if (!args || !*args)
    {
        sLog.outError("Usage: rndbot help/stats/update/reset/init/refresh/add/remove/more..");
        if (isRA)
            handler->SendSysMessage("Usage: rndbot help/stats/update/reset/init/refresh/add/remove/more..");

        std::list<std::string> messages = sRandomPlayerbotMgr.HandleHelp("");

        for (auto& msg : messages)
        {
            sLog.outString("%s", msg.c_str());
            if (isRA)
                handler->SendSysMessage(msg.c_str());
        }

        return true;
    }

    std::string cmd = args;

    std::map<std::string, ConsoleCommandHandler> handlers;
    handlers["help"] = &RandomPlayerbotMgr::HandleHelp;
    handlers["reset"] = &RandomPlayerbotMgr::HandleConsoleReset;
    handlers["stats"] = &RandomPlayerbotMgr::HandleConsoleStats;
    handlers["update"] = &RandomPlayerbotMgr::HandleConsoleUpdate;
    handlers["pid "] = &RandomPlayerbotMgr::HandleConsolePid;
    handlers["diff"] = &RandomPlayerbotMgr::HandleConsoleDiff;
    handlers["diff "] = &RandomPlayerbotMgr::HandleConsoleDiff;
    handlers["grid"] = &RandomPlayerbotMgr::HandleConsoleGrid;
    handlers["mem"] = &RandomPlayerbotMgr::HandleConsoleMem;
    handlers["sample"] = &RandomPlayerbotMgr::HandleConsoleSample;
    handlers["find"] = &RandomPlayerbotMgr::HandleConsoleFind;
    handlers["history"] = &RandomPlayerbotMgr::HandleConsoleHistory;
    handlers["clean map"] = &RandomPlayerbotMgr::HandleConsoleCleanMap;
    handlers["login debug"] = &RandomPlayerbotMgr::HandleConsoleLoginDebug;
    handlers["taxtest"] = &RandomPlayerbotMgr::HandleConsoleTaxTest;
    handlers["zoneupd"] = &RandomPlayerbotMgr::HandleConsoleZoneUpd;
#ifdef GenerateBotTests
    handlers["travelsample"] = &RandomPlayerbotMgr::HandleConsoleTravelSample;
    handlers["traveltrace"] = &RandomPlayerbotMgr::HandleConsoleTravelTrace;
#endif

    for (auto& [prefix, consoleHandler] : handlers)
    {
        if (cmd.find(prefix) != 0)
            continue;

        size_t prefixLen = prefix.size();
        std::string param = cmd.size() > prefixLen + 1 ? cmd.substr(prefixLen + 1) : "";

        if (prefix == "stats")
            param = handler->GetSession() ? std::to_string(handler->GetSession()->GetPlayer()->GetObjectGuid()) : "";

        std::list<std::string> messages = (sRandomPlayerbotMgr.*consoleHandler)(param);
        for (auto& msg : messages)
        {
            sLog.outString("%s", msg.c_str());
            if(isRA)
                handler->SendSysMessage(msg.c_str());      
        }

        if (!messages.empty() && (prefix != "help" || param != "commands"))
            return true;
    }

    std::map<std::string, ConsolePlayerCommandHandler> playerHandlers;
    playerHandlers["init"] = &RandomPlayerbotMgr::HandleRandomizeFirst;
    playerHandlers["upgrade"] = &RandomPlayerbotMgr::HandleUpdateGearSpells;
    playerHandlers["refresh"] = &RandomPlayerbotMgr::HandleRefresh;
    playerHandlers["teleport"] = &RandomPlayerbotMgr::HandleRandomTeleportForLevel;
    playerHandlers["rpg"] = &RandomPlayerbotMgr::HandleRandomTeleportForRpg;
    playerHandlers["revive"] = &RandomPlayerbotMgr::HandleRevive;
    playerHandlers["grind"] = &RandomPlayerbotMgr::HandleRandomTeleport;
    playerHandlers["change_strategy"] = &RandomPlayerbotMgr::HandleChangeStrategy;
    playerHandlers["remove"] = &RandomPlayerbotMgr::HandleRemove;

    for (auto& [prefix, playerHandler] : playerHandlers)
    {
        if (cmd.find(prefix) != 0)
            continue;

        size_t prefixLen = prefix.size();
        std::string nameAndParams = cmd.size() > prefixLen + 1 ? cmd.substr(prefixLen + 1) : "";

        std::string name = "%";
        std::string params = "";

        if (!nameAndParams.empty())
        {
            size_t spacePos = nameAndParams.find(' ');
            if (spacePos != std::string::npos)
            {
                name = nameAndParams.substr(0, spacePos);
                params = nameAndParams.substr(spacePos + 1);
            }
            else
            {
                name = nameAndParams;
            }
        }

        sRandomPlayerbotMgr.consoleCmdParams = params;

        bool hasRandomBotCommand = false;

        ConsolePlayerCommandHandler handler_copy = playerHandler;

        sRandomPlayerbotMgr.ForEachPlayerbot([&](Player* bot) {
            std::string botName = bot->GetName();
            if (botName.find(name) == 0)
            {

                std::list<std::string> messages = (sRandomPlayerbotMgr.*handler_copy)(bot);
                for (auto& msg : messages)
                {
                    sLog.outString("%s", msg.c_str());
                    if (isRA)
                        handler->SendSysMessage(msg.c_str());
                    hasRandomBotCommand = true;
                }
            }
        });

        if (hasRandomBotCommand)
            return true;
    }

    std::list<std::string> messages = sRandomPlayerbotMgr.HandlePlayerbotCommand(args, handler->GetSession() ? handler->GetSession()->GetPlayer():nullptr, static_cast<CliHandler*>(handler) ? static_cast<CliHandler*>(handler)->GetAccessLevel() : SEC_PLAYER);
    for (std::list<std::string>::iterator i = messages.begin(); i != messages.end(); ++i)
    {
        sLog.outString("%s", i->c_str());
        if (isRA)
            handler->SendSysMessage(i->c_str());
    }

    if (!messages.empty())
        return true;

    if (isRA)
        handler->SendSysMessage("usage: help/list/reload/more.. or add/init/remove/more.. PLAYERNAME");

    return true;
}

void RandomPlayerbotMgr::HandleCommand(uint32 type, const std::string& text, Player& fromPlayer, std::string channelName, Team team, uint32 lang)
{
    ForEachPlayerbot([&](Player* bot)
    {
        if (type == CHAT_MSG_SAY)
        {
            if (bot->GetMapId() != fromPlayer.GetMapId() || sServerFacade.GetDistance2d(bot, &fromPlayer) > 25)
            {
                return;
            }
        }

        if (type == CHAT_MSG_YELL)
        {
            if (bot->GetMapId() != fromPlayer.GetMapId() || sServerFacade.GetDistance2d(bot, &fromPlayer) > 300)
            {
                return;
            }
        }

        if (team != TEAM_BOTH_ALLOWED && bot->GetTeam() != team)
        {
            return;
        }

        if (type == CHAT_MSG_GUILD && bot->GetGuildId() != fromPlayer.GetGuildId())
        {
            return;
        }

        if (!channelName.empty())
        {
            if (ChannelMgr* cMgr = channelMgr(bot->GetTeam()))
            {
                Channel* chn = cMgr->GetChannel(channelName, bot);
                if (!chn)
                {
                    return;
                }
            }
        }

        bot->GetPlayerbotAI()->HandleCommand(type, text, fromPlayer, lang);
    });
}

void RandomPlayerbotMgr::OnPlayerLogout(Player* player)
{
    bool hadPlayerBot = GetPlayerBot(player->GetGUIDLow());

    DisablePlayerBot(player->GetGUIDLow());

    if (!hadPlayerBot && player->GetPlayerbotAI() && player->GetPlayerbotAI()->IsRealPlayer() && player->GetGroup() && sPlayerbotAIConfig.IsFreeAltBot(player))
        player->GetSession()->SetOffline(); //Prevent groupkick

    ForEachPlayerbot([&](Player* bot) {
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (player == ai->GetMaster())
        {
            ai->SetMaster(NULL);
            if (!bot->InBattleGround())
            {
                ai->ResetStrategies();
            }
        }
    });

    BGTactics::ClearBotObjective(player->GetGUIDLow());
    lastSeenHumanLevel.erase(player->GetGUIDLow());

    players.erase(player->GetGUIDLow());
}

void RandomPlayerbotMgr::OnBotLoginInternal(Player * const bot)
{
    sLog.outDetail("%u/%d Bot %s logged in", GetPlayerbotsAmount(), sRandomPlayerbotMgr.GetMaxAllowedBotCount(), bot->GetName());

    ApplyActionHistorySize(bot);
	//if (loginProgressBar && playerBots.size() < sRandomPlayerbotMgr.GetMaxAllowedBotCount()) { loginProgressBar->step(); }
	//if (loginProgressBar && playerBots.size() >= sRandomPlayerbotMgr.GetMaxAllowedBotCount() - 1) {
    //if (loginProgressBar && playerBots.size() + 1 >= sRandomPlayerbotMgr.GetMaxAllowedBotCount()) {
	//	sLog.outString("All bots logged in");
    //    delete loginProgressBar;
	//}
}

void RandomPlayerbotMgr::OnPlayerLogin(Player* player)
{
    if (!sPlayerbotAIConfig.enabled)
        return;

    ForEachPlayerbot([&](Player* bot)
    {
        if (player == bot)
            return;

        Group* group = bot->GetGroup();
        if (!group)
            return;

        for (GroupReference *gref = group->GetFirstMember(); gref; gref = gref->next())
        {
            Player* member = gref->getSource();
            PlayerbotAI* ai = bot->GetPlayerbotAI();
            if (member == player && (!ai->GetMaster() || ai->GetMaster()->GetPlayerbotAI()))
            {
                if (!bot->InBattleGround())
                {
                    ai->SetMaster(player);
                    ai->ResetStrategies();
                    ai->TellPlayer(ai->GetMaster(), BOT_TEXT("hello"));
                }
                break;
            }
        }
    });

    if (IsFreeBot(player))
    {
        uint32 guid = player->GetGUIDLow();
        if (!sPlayerbotAIConfig.IsFreeAltBot(player))
           SetEventValue(guid, "login", 0, 0);
    }
    else
    {
        players[player->GetGUIDLow()] = player;
        sLog.outDebug("Including non-random bot player %s into random bot update", player->GetName());
    }
}

void RandomPlayerbotMgr::OnPlayerLoginError(uint32 bot)
{
    SetEventValue(bot, "add", 0, 0);
    SetEventValue(bot, "login", 0, 0);
    currentBots.remove(bot);
}

Player* RandomPlayerbotMgr::GetRandomPlayer()
{
    if (players.empty())
        return NULL;

    uint32 index = urand(0, players.size() - 1);
    return players[index];
}

Player* RandomPlayerbotMgr::GetPlayer(uint32 playerGuid)
{
    PlayerBotMap::const_iterator it = players.find(playerGuid);
    return (it == players.end()) ? nullptr : it->second ? it->second : nullptr;
}

RandomPlayerbotMgr::BotStats RandomPlayerbotMgr::GatherBotStats()
{
    BotStats stats;

    ForEachPlayerbot([this, &stats](Player* bot)
    {
        PlayerbotAI* ai = bot->GetPlayerbotAI();
        if (!ai)
            return;

        stats.total++;

        if (IsAlliance(bot->getRace()))
            stats.alliance[bot->GetLevel() / 10]++;
        else
            stats.horde[bot->GetLevel() / 10]++;

        stats.perRace[bot->getRace()]++;
        stats.perClass[bot->getClass()]++;

        if (ai->AllowActivity())
            stats.active++;

        if (bot->IsTaxiFlying())
            stats.taxi++;

        bool isMoving = bot->IsMoving() && !bot->IsTaxiFlying() && !bot->IsFlying();
        if (isMoving)
            stats.moving++;

        if (bot->IsMounted() && !bot->IsTaxiFlying())
            stats.mounted++;

        if (bot->IsInCombat())
            stats.combat++;

        if (bot->isAFK())
            stats.afk++;

        if (sServerFacade.UnitIsDead(bot))
            stats.dead++;

        int spec = AiFactory::GetPlayerSpecTab(bot);
        switch (bot->getClass())
        {
        case CLASS_DRUID:
            if (spec == 2)
                stats.roleHeal++;
            else
                stats.roleDps++;
            break;
        case CLASS_PALADIN:
            if (spec == 1)
                stats.roleTank++;
            else if (spec == 0)
                stats.roleHeal++;
            else
                stats.roleDps++;
            break;
        case CLASS_PRIEST:
            if (spec != 2)
                stats.roleHeal++;
            else
                stats.roleDps++;
            break;
        case CLASS_SHAMAN:
            if (spec == 2)
                stats.roleHeal++;
            else
                stats.roleDps++;
            break;
        case CLASS_WARRIOR:
            if (spec == 2)
                stats.roleTank++;
            else
                stats.roleDps++;
            break;
#ifdef MANGOSBOT_TWO
        case CLASS_DEATH_KNIGHT:
            if (spec == 0)
                stats.roleTank++;
            else
                stats.roleDps++;
            break;
#endif
        default:
            stats.roleDps++;
            break;
        }

        stats.perState[(uint8)ai->GetState()]++;

        AiObjectContext* context = ai->GetAiObjectContext();

        TravelTarget* target = context->GetValue<TravelTarget*>("travel target")->Get();
        if (target)
            stats.perTravelState[(uint8)target->GetTravelState()]++;

        // Shared classification (also used by 'find'/'sample') so the definitions cannot drift.
        stats.activity[GetBotActivity(bot)]++;
        if (GetBotStuck(bot))
            stats.stuck++;

        // Only in-world bots have a map. GetZoneId() -> GetTerrain() asserts m_currMap, so a bot that
        // is mid-teleport / logging out aborts the whole process. Skip it (and count it separately).
        if (bot->IsInWorld())
            stats.perZone[bot->GetZoneId()]++;
        else
            stats.notInWorld++;
    });

    return stats;
}

std::list<std::string> RandomPlayerbotMgr::FormatBotStats(const BotStats& stats, bool includeAllZones)
{
    std::list<std::string> lines;

    auto pct = [&stats](uint32 n) -> std::string
    {
        if (!stats.total)
            return "0%";
        return std::to_string((uint32)((n * 100.0 / stats.total) + 0.5)) + "%";
    };

    lines.push_back("Playerbots: " + std::to_string(stats.total) + " online");

    // Bot state
    {
        static const std::pair<int, const char*> stateNames[] =
        {
            { (int)BotState::BOT_STATE_NON_COMBAT, "Non Combat" },
            { (int)BotState::BOT_STATE_COMBAT, "Combat" },
            { (int)BotState::BOT_STATE_DEAD, "Dead" },
            { (int)BotState::BOT_STATE_REACTION, "Reaction" },
        };

        std::ostringstream s;
        s << "  state:    ";
        bool first = true;
        for (auto& n : stateNames)
        {
            auto it = stats.perState.find((uint8)n.first);
            uint32 c = (it == stats.perState.end()) ? 0 : it->second;
            if (!c)
                continue;

            if (!first) s << ", ";
            s << n.second << " " << c << " (" << pct(c) << ")";
            first = false;
        }
        if (first) s << "none";
        lines.push_back(s.str());
    }

    // Activity
    {
        static const char* order[] = { "idle", "moving", "traveling", "combat" };
        std::ostringstream s;
        s << "  activity: ";
        for (int i = 0; i < 4; ++i)
        {
            auto it = stats.activity.find(order[i]);
            uint32 c = (it == stats.activity.end()) ? 0 : it->second;
            if (i) s << ", ";
            s << order[i] << " " << c;
        }
        lines.push_back(s.str());
    }

    lines.push_back("  stuck:    " + std::to_string(stats.stuck));

    // Bots counted in the total but excluded from the zone histogram because they have no map.
    if (stats.notInWorld)
        lines.push_back("  not in world: " + std::to_string(stats.notInWorld) + " (excluded from zone counts)");

    // Level bands
    {
        uint32 maxLevel = sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL);
        std::ostringstream s;
        s << "  level:    ";
        bool first = true;
        for (uint32 i = 0; i < 10; ++i)
        {
            if (!stats.alliance[i] && !stats.horde[i])
                continue;

            uint32 from = i * 10;
            uint32 to = std::min(from + 9, maxLevel);
            if (!from) from = 1;

            if (!first) s << ", ";
            s << from << ".." << to << " " << (stats.alliance[i] + stats.horde[i]) << " (" << stats.alliance[i] << "A/" << stats.horde[i] << "H)";
            first = false;
        }
        if (first) s << "none";
        lines.push_back(s.str());
    }

    // Zones (top N by count; group by zone id, resolve names only for the shown rows)
    {
        std::vector<std::pair<uint32, uint32>> zones(stats.perZone.begin(), stats.perZone.end());
        std::sort(zones.begin(), zones.end(), [](const std::pair<uint32, uint32>& a, const std::pair<uint32, uint32>& b) { return a.second > b.second; });

        uint32 total = 0, covered = 0;
        for (auto& z : zones)
            total += z.second;

        std::ostringstream s;
        s << "  zone:     ";
        size_t shown = 0;
        for (auto& z : zones)
        {
            if (!includeAllZones && shown >= 8)
                break;

            AreaTableEntry const* area = GetAreaEntryByAreaID(z.first);
            std::string name = area ? area->area_name[0] : ("zone " + std::to_string(z.first));

            if (shown) s << ", ";
            s << name << " " << z.second;
            covered += z.second;
            ++shown;
        }
        if (!includeAllZones && zones.size() > shown)
            s << ", other " << (total - covered);
        if (!shown) s << "none";
        lines.push_back(s.str());
    }

    // Misc counts
    {
        std::ostringstream s;
        s << "  counts:   dead " << stats.dead << ", combat " << stats.combat
          << ", mounted " << stats.mounted << ", taxi " << stats.taxi
          << ", afk " << stats.afk << ", active " << stats.active << ", moving " << stats.moving;
        lines.push_back(s.str());
    }

    // Class
    {
        std::ostringstream s;
        s << "  class:    ";
        bool first = true;
        for (auto& c : stats.perClass)
        {
            if (!first) s << ", ";
            s << ChatHelper::formatClass(c.first) << " " << c.second;
            first = false;
        }
        if (first) s << "none";
        lines.push_back(s.str());
    }

    // Race
    {
        std::ostringstream s;
        s << "  race:     ";
        bool first = true;
        for (auto& r : stats.perRace)
        {
            if (!first) s << ", ";
            s << ChatHelper::formatRace(r.first) << " " << r.second;
            first = false;
        }
        if (first) s << "none";
        lines.push_back(s.str());
    }

    // Role
    lines.push_back("  role:     tank " + std::to_string(stats.roleTank) + ", heal " + std::to_string(stats.roleHeal) + ", dps " + std::to_string(stats.roleDps));

    // Questing
    {
        auto sc = [&stats](TravelState st) -> uint32
        {
            auto it = stats.perTravelState.find((uint8)st);
            return (it == stats.perTravelState.end()) ? 0 : it->second;
        };

        uint32 pick = sc(TravelState::TRAVEL_STATE_TRAVEL_PICK_UP_QUEST) + sc(TravelState::TRAVEL_STATE_WORK_PICK_UP_QUEST);
        uint32 doing = sc(TravelState::TRAVEL_STATE_TRAVEL_DO_QUEST) + sc(TravelState::TRAVEL_STATE_WORK_DO_QUEST);
        uint32 handin = sc(TravelState::TRAVEL_STATE_TRAVEL_HAND_IN_QUEST) + sc(TravelState::TRAVEL_STATE_WORK_HAND_IN_QUEST);
        uint32 idle = sc(TravelState::TRAVEL_STATE_IDLE);

        lines.push_back("  questing: picking " + std::to_string(pick) + ", doing " + std::to_string(doing) + ", completing " + std::to_string(handin) + ", idling " + std::to_string(idle));
    }

    return lines;
}

namespace
{
    std::string BotTravelStatusText(int status)
    {
        switch ((TravelStatus)status)
        {
            case TravelStatus::TRAVEL_STATUS_NONE: return "none";
            case TravelStatus::TRAVEL_STATUS_PREPARE: return "prepare";
            case TravelStatus::TRAVEL_STATUS_WORK: return "work";
            case TravelStatus::TRAVEL_STATUS_TRAVEL: return "travel";
            case TravelStatus::TRAVEL_STATUS_READY: return "ready";
            case TravelStatus::TRAVEL_STATUS_EXPIRED: return "expired";
            case TravelStatus::TRAVEL_STATUS_COOLDOWN: return "cooldown";
            default: return "unknown";
        }
    }

    bool IsValidBotFilter(const std::string& filter)
    {
        static const char* valid[] =
        {
            "stuck", "idle", "moving", "traveling", "travel", "combat",
            "dead", "notarget", "nomove", "nofree", "group", "quest"
        };

        for (auto v : valid)
            if (filter == v)
                return true;

        return false;
    }

    std::string ValidBotFilters()
    {
        return "stuck, idle, moving, traveling, travel, combat, dead, notarget, nomove, nofree, group, quest";
    }
}

std::string RandomPlayerbotMgr::GetBotActivity(Player* bot)
{
    if (bot->IsInCombat())
        return "combat";

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return "idle";

    AiObjectContext* context = ai->GetAiObjectContext();
    TravelTarget* target = context->GetValue<TravelTarget*>("travel target")->Get();
    if (target && context->GetValue<bool>("travel target traveling")->Get())
        return "traveling";

    if (bot->IsMoving() && !bot->IsTaxiFlying() && !bot->IsFlying())
        return "moving";

    return "idle";
}

bool RandomPlayerbotMgr::GetBotStuck(Player* bot)
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();

    TravelTarget* target = context->GetValue<TravelTarget*>("travel target")->Get();
    if (!target)
        return false;

    if (!context->GetValue<bool>("travel target active")->Get())
        return false;

    if (target->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK &&
        target->GetDestination() &&
        target->GetDestination()->GetPurpose() == TravelDestinationPurpose::GatherFishing)
        return false;

    uint32 posLastChange = 0;
    if (MemoryCalculatedValue<WorldPosition>* pos = dynamic_cast<MemoryCalculatedValue<WorldPosition>*>(context->GetUntypedValue("current position")))
        posLastChange = pos->LastChangeDelay();

    return posLastChange > 60;
}

std::string RandomPlayerbotMgr::FormatBotLine(Player* bot)
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    BotState state = ai->GetState();
    AiObjectContext* context = ai->GetAiObjectContext();

    std::string zone = "unknown";

    // GetZoneId() -> GetTerrain() asserts m_currMap. A bot that is mid-teleport or logging out has no
    // map, and this runs for every bot over RA ('find'/'sample'), so guard before touching it.
    if (bot->IsInWorld())
    {
        if (AreaTableEntry const* area = GetAreaEntryByAreaID(bot->GetZoneId()))
            zone = area->area_name[0];
    }

    std::string lastExecuted = ai->GetLastExecutedActionName(state);
    if (lastExecuted.empty()) lastExecuted = "none";

    std::string decision = ai->GetLastActionDecision(state);

    // The engine tick log's final segment is usually "A:<action> - <RESULT>"; keep just the result.
    std::string decisionResult;
    size_t dash = decision.rfind(" - ");
    if (decision.compare(0, 2, "A:") == 0 && dash != std::string::npos)
        decisionResult = decision.substr(dash + 3);

    Unit* target = ai->GetUnit(context->GetValue<ObjectGuid>("current target")->Get());

    int selfHp = bot->GetMaxHealth() ? (int)((float)bot->GetHealth() / bot->GetMaxHealth() * 100) : 0;
    std::string hp = std::to_string(selfHp) + "%";
    if (target && target->GetMaxHealth())
        hp += "/" + std::to_string((int)((float)target->GetHealth() / target->GetMaxHealth() * 100)) + "%";

    std::ostringstream out;
    out << bot->GetName() << " lv" << (uint32)bot->GetLevel() << " " << ChatHelper::formatClass(bot->getClass())
        << " " << PlayerbotAI::BotStateToString(state)
        << " | zone=" << zone
        << " | act=" << lastExecuted;
    if (!decisionResult.empty())
        out << " (" << decisionResult << ")";
    out << " | tgt=" << (target ? target->GetName() : "none")
        << " | hp=" << hp;

    TravelTarget* travel = context->GetValue<TravelTarget*>("travel target")->Get();
    if (travel)
    {
        int travelStatus = (int)travel->GetStatus();
        out << " | travel=" << BotTravelStatusText(travelStatus);

        // Only show time/distance for a live target; NONE/EXPIRED carry stale position data.
        if (travelStatus != (int)TravelStatus::TRAVEL_STATUS_NONE && travelStatus != (int)TravelStatus::TRAVEL_STATUS_EXPIRED)
        {
            if (travel->GetTimeLeft() > 0)
                out << " " << (travel->GetTimeLeft() / 1000) << "s";
            if (travel->GetPosition())
            {
                WorldPosition botPos(bot);
                out << " " << (uint32)botPos.distance(*travel->GetPosition()) << "y";
            }
        }
    }
    else
    {
        out << " | travel=none";
    }

    out << " | stuck=" << (GetBotStuck(bot) ? "yes" : "no");

    return out.str();
}

bool RandomPlayerbotMgr::BotMatchesFilter(Player* bot, const std::string& filter)
{
    if (filter.empty())
        return true;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    if (!ai)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();

    for (auto& f : Qualified::getMultiQualifiers(filter, ","))
    {
        if (f == "stuck")
        {
            if (!GetBotStuck(bot)) return false;
        }
        else if (f == "idle" || f == "moving" || f == "traveling")
        {
            if (GetBotActivity(bot) != f) return false;
        }
        else if (f == "travel")
        {
            if (!context->GetValue<bool>("travel target active")->Get()) return false;
        }
        else if (f == "combat")
        {
            if (!bot->IsInCombat()) return false;
        }
        else if (f == "dead")
        {
            if (!sServerFacade.UnitIsDead(bot)) return false;
        }
        else if (f == "notarget")
        {
            if (ai->GetUnit(context->GetValue<ObjectGuid>("current target")->Get())) return false;
        }
        else if (f == "nomove")
        {
            if (context->GetValue<bool>("can move around")->Get()) return false;
        }
        else if (f == "nofree")
        {
            TravelTarget* target = context->GetValue<TravelTarget*>("travel target")->Get();
            if (!target) return false;
            if (context->GetValue<bool>("can free move", target->GetPosStr())->Get()) return false;
        }
        else if (f == "group")
        {
            if (!bot->GetGroup()) return false;
        }
        else if (f == "quest")
        {
            TravelTarget* target = context->GetValue<TravelTarget*>("travel target")->Get();
            if (!target) return false;

            switch (target->GetTravelState())
            {
                case TravelState::TRAVEL_STATE_TRAVEL_PICK_UP_QUEST:
                case TravelState::TRAVEL_STATE_WORK_PICK_UP_QUEST:
                case TravelState::TRAVEL_STATE_TRAVEL_DO_QUEST:
                case TravelState::TRAVEL_STATE_WORK_DO_QUEST:
                case TravelState::TRAVEL_STATE_TRAVEL_HAND_IN_QUEST:
                case TravelState::TRAVEL_STATE_WORK_HAND_IN_QUEST:
                    break;
                default:
                    return false;
            }
        }
        else
        {
            return false;
        }
    }

    return true;
}

std::list<std::string> RandomPlayerbotMgr::SampleBots(std::string param, bool exhaustive)
{
    int limit = -1;
    std::string filter;

    for (auto& token : Qualified::getMultiQualifiers(param, " "))
    {
        if (token.empty())
            continue;

        if (Qualified::isValidNumberString(token))
            limit = std::stoi(token);
        else
            filter = filter.empty() ? token : (filter + "," + token);
    }

    if (!filter.empty())
    {
        for (auto& f : Qualified::getMultiQualifiers(filter, ","))
        {
            if (!IsValidBotFilter(f))
            {
                std::list<std::string> messages;
                messages.push_back("Unknown filter: " + f);
                messages.push_back("Valid filters: " + ValidBotFilters());
                return messages;
            }
        }
    }

    int defaultLimit = exhaustive ? 100 : 10;
    int maxLimit = exhaustive ? 200 : 100;
    if (limit <= 0)
        limit = defaultLimit;
    if (limit > maxLimit)
        limit = maxLimit;

    std::list<std::string> lines;
    uint32 matched = 0;

    ForEachPlayerbot([&](Player* bot)
    {
        if (!bot->GetPlayerbotAI())
            return;

        if (!BotMatchesFilter(bot, filter))
            return;

        matched++;

        if ((int)lines.size() < limit)
            lines.push_back(FormatBotLine(bot));
    });

    std::ostringstream summary;
    summary << "showing " << lines.size() << " of " << matched << (filter.empty() ? " online" : " matches");
    if ((int)lines.size() < (int)matched)
        summary << " (truncated; raise N or narrow filter)";
    lines.push_back(summary.str());

    return lines;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleSample(std::string param)
{
    return SampleBots(param, false);
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleFind(std::string param)
{
    return SampleBots(param, true);
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleTaxTest(std::string param)
{
    std::list<std::string> messages;

    std::vector<std::string> parts = Qualified::getMultiQualifiers(param, " ");
    if (parts.size() < 2)
    {
        messages.push_back("usage: taxtest <bot> <node> [node...]");
        return messages;
    }

    Player* bot = sObjectAccessor.FindPlayerByName(parts[0].c_str());
    if (!bot || !bot->GetPlayerbotAI())
    {
        messages.push_back("taxtest: bot not found: " + parts[0]);
        return messages;
    }

    std::vector<uint32> nodes;
    for (size_t i = 1; i < parts.size(); ++i)
        nodes.push_back(uint32(atoi(parts[i].c_str())));

    TaxiNodesEntry const* start = sTaxiNodesStore.LookupEntry(nodes[0]);
    if (!start)
    {
        messages.push_back("taxtest: bad start node");
        return messages;
    }

    if (bot->GetMapId() != start->map_id)
    {
        PlayerbotAI::TeleportSafe(bot, start->map_id, start->x, start->y, start->z, bot->GetOrientation());
        messages.push_back("taxtest: teleported to start map; rerun the command");
        return messages;
    }

    bot->CombatStop(true);
    bot->GetMotionMaster()->Clear();
    bot->SetPosition(start->x, start->y, start->z, bot->GetOrientation(), true);

    bool ok = bot->ActivateTaxiPathTo(nodes, nullptr, 0);
    messages.push_back(std::string("taxtest ") + bot->GetName() + ": " + (ok ? "taxi started" : "ActivateTaxiPathTo FAILED"));
    return messages;
}

#ifdef GenerateBotTests
std::list<std::string> RandomPlayerbotMgr::HandleConsoleTravelSample(std::string param)
{
    std::list<std::string> messages;

    std::vector<std::string> parts = Qualified::getMultiQualifiers(param, " ");
    if (parts.empty())
    {
        messages.push_back("usage: travelsample <bot> <levels> <purposes> [runs]");
        return messages;
    }

    Player* bot = sObjectAccessor.FindPlayerByName(parts[0].c_str());
    if (!bot || !bot->GetPlayerbotAI())
    {
        messages.push_back("travelsample: bot not found: " + parts[0]);
        return messages;
    }

    size_t nameLen = parts[0].size();
    std::string rest = param.size() > nameLen + 1 ? param.substr(nameLen + 1) : "";
    return TravelProbe::HandleTravelSample(bot, rest);
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleTravelTrace(std::string param)
{
    return TravelProbe::HandleTravelTrace(param);
}
#endif

std::list<std::string> RandomPlayerbotMgr::HandleConsoleZoneUpd(std::string param)
{
    std::list<std::string> messages;

    std::vector<std::string> parts = Qualified::getMultiQualifiers(param, " ");
    if (parts.size() < 2)
    {
        messages.push_back("usage: zoneupd <bot> <zone>");
        return messages;
    }

    Player* bot = sObjectAccessor.FindPlayerByName(parts[0].c_str());
    if (!bot || !bot->GetSession())
    {
        messages.push_back("zoneupd: bot not found: " + parts[0]);
        return messages;
    }

    uint32 zone = uint32(atoi(parts[1].c_str()));
    WorldPacket data(CMSG_ZONEUPDATE, 4);
    data << zone;
    bot->GetSession()->HandleZoneUpdateOpcode(data);

    messages.push_back("zoneupd " + std::string(bot->GetName()) + ": sent CMSG_ZONEUPDATE " + std::to_string(zone));
    return messages;
}

void RandomPlayerbotMgr::PrintStats(uint32 requesterGuid)
{
    Player* requester = GetPlayer(requesterGuid);
    BotStats stats = GatherBotStats();

    auto emit = [requester](const std::string& line)
    {
        sLog.outString("%s", line.c_str());
        if (requester)
            requester->SendMessageToPlayer(line);
    };

    emit(std::to_string(stats.total) + " Random Bots online");

    emit("Bots level:");
    {
        uint32 maxLevel = sWorld.getConfig(CONFIG_UINT32_MAX_PLAYER_LEVEL);
        for (uint32 i = 0; i < 10; ++i)
        {
            if (!stats.alliance[i] && !stats.horde[i])
                continue;

            uint32 from = i * 10;
            uint32 to = std::min(from + 9, maxLevel);
            if (!from) from = 1;

            std::ostringstream ss;
            ss << "    " << from << ".." << to << ": " << stats.alliance[i] << " alliance, " << stats.horde[i] << " horde";
            emit(ss.str());
        }
    }

    emit("Bots race:");
    for (auto& r : stats.perRace)
    {
        std::ostringstream ss;
        ss << "    " << ChatHelper::formatRace(r.first) << ": " << r.second;
        emit(ss.str());
    }

    emit("Bots class:");
    for (auto& c : stats.perClass)
    {
        std::ostringstream ss;
        ss << "    " << ChatHelper::formatClass(c.first) << ": " << c.second;
        emit(ss.str());
    }

    emit("Bots role:");
    {
        std::ostringstream ss;
        ss << "    tank: " << stats.roleTank << ", heal: " << stats.roleHeal << ", dps: " << stats.roleDps;
        emit(ss.str());
    }

    emit("Bots status:");
    emit("    Active: " + std::to_string(stats.active));
    emit("    Moving: " + std::to_string(stats.moving));
    emit("    On taxi: " + std::to_string(stats.taxi));
    emit("    On mount: " + std::to_string(stats.mounted));
    emit("    In combat: " + std::to_string(stats.combat));
    emit("    Dead: " + std::to_string(stats.dead));
    emit("    AFK: " + std::to_string(stats.afk));

    emit("Bots questing:");
    {
        auto sc = [&stats](TravelState st) -> uint32
        {
            auto it = stats.perTravelState.find((uint8)st);
            return (it == stats.perTravelState.end()) ? 0 : it->second;
        };

        emit("    Picking quests: " + std::to_string(sc(TravelState::TRAVEL_STATE_TRAVEL_PICK_UP_QUEST) + sc(TravelState::TRAVEL_STATE_WORK_PICK_UP_QUEST)));
        emit("    Doing quests: " + std::to_string(sc(TravelState::TRAVEL_STATE_TRAVEL_DO_QUEST) + sc(TravelState::TRAVEL_STATE_WORK_DO_QUEST)));
        emit("    Completing quests: " + std::to_string(sc(TravelState::TRAVEL_STATE_TRAVEL_HAND_IN_QUEST) + sc(TravelState::TRAVEL_STATE_WORK_HAND_IN_QUEST)));
        emit("    Idling: " + std::to_string(sc(TravelState::TRAVEL_STATE_IDLE)));
    }
}

double RandomPlayerbotMgr::GetBuyMultiplier(Player* bot)
{
    uint32 id = bot->GetGUIDLow();
    uint32 value = GetEventValue(id, "buymultiplier");
    if (!value)
    {
        if (ai::IsInParallelBotSense())
            return 1.0;

        value = urand(50, 120);
        uint32 validIn = urand(sPlayerbotAIConfig.minRandomBotsPriceChangeInterval, sPlayerbotAIConfig.maxRandomBotsPriceChangeInterval);
        SetEventValue(id, "buymultiplier", value, validIn);
    }

    return (double)value / 100.0;
}

double RandomPlayerbotMgr::GetSellMultiplier(Player* bot)
{
    uint32 id = bot->GetGUIDLow();
    uint32 value = GetEventValue(id, "sellmultiplier");
    if (!value)
    {
        if (ai::IsInParallelBotSense())
            return 1.0;

        value = urand(80, 250);
        uint32 validIn = urand(sPlayerbotAIConfig.minRandomBotsPriceChangeInterval, sPlayerbotAIConfig.maxRandomBotsPriceChangeInterval);
        SetEventValue(id, "sellmultiplier", value, validIn);
    }

    return (double)value / 100.0;
}

void RandomPlayerbotMgr::AddTradeDiscount(Player* bot, Player* master, int32 value)
{
    if (!master) return;
    uint32 discount = GetTradeDiscount(bot, master);
    int32 result = (int32)discount + value;
    discount = (result < 0 ? 0 : result);

    SetTradeDiscount(bot, master, discount);
}

void RandomPlayerbotMgr::SetTradeDiscount(Player* bot, Player* master, uint32 value)
{
    if (!master) return;
    uint32 botId =  bot->GetGUIDLow();
    uint32 masterId =  master->GetGUIDLow();
    std::ostringstream name; name << "trade_discount_" << masterId;
    SetEventValue(botId, name.str(), value, sPlayerbotAIConfig.maxRandomBotInWorldTime);
}

uint32 RandomPlayerbotMgr::GetTradeDiscount(Player* bot, Player* master)
{
    if (!master) return 0;
    uint32 botId =  bot->GetGUIDLow();
    uint32 masterId = master->GetGUIDLow();
    std::ostringstream name; name << "trade_discount_" << masterId;
    return GetEventValue(botId, name.str());
}

std::string RandomPlayerbotMgr::HandleRemoteCommand(std::string request)
{
    std::string::iterator pos = find(request.begin(), request.end(), ',');
    if (pos == request.end())
    {
        std::ostringstream out; out << "invalid request: " << request;
        return out.str();
    }

    std::string command = std::string(request.begin(), pos);
    uint32 guid = std::atoi(std::string(pos + 1, request.end()).c_str());
    Player* bot = GetPlayerBot(guid);
    if (!bot)
        return "invalid guid";

    PlayerbotAI *ai = bot->GetPlayerbotAI();
    if (!ai)
        return "invalid guid";

    return ai->HandleRemoteCommand(command);
}

void RandomPlayerbotMgr::ChangeStrategy(Player* player)
{
    uint32 bot = player->GetGUIDLow();

    if (urand(0, 100) > 100 * sPlayerbotAIConfig.randomBotRpgChance) // select grind / pvp
    {
        sLog.outDetail("Bot #%d %s:%d <%s>: sent to grind spot", bot, player->GetTeam() == ALLIANCE ? "A" : "H", player->GetLevel(), player->GetName());
        // teleport in different places only if players are online
        RandomTeleportForLevel(player, players.size());
        ScheduleTeleport(bot);
    }
    else
    {
        sLog.outDetail("Bot #%d %s:%d <%s>: sent to inn", bot, player->GetTeam() == ALLIANCE ? "A" : "H", player->GetLevel(), player->GetName());
        RandomTeleportForRpg(player, players.size());
        ScheduleTeleport(bot);
    }
}

void RandomPlayerbotMgr::RandomTeleportForRpg(Player* bot, bool activeOnly)
{
    uint32 race = bot->getRace();
    uint32 level = bot->GetLevel();
    sLog.outDetail("Random teleporting bot %s for RPG (%zu locations available)", bot->GetName(), rpgLocsCacheLevel[race][level].size());
    RandomTeleport(bot, rpgLocsCacheLevel[race][level], true, activeOnly);
    Refresh(bot);

    //Travel cooldown for 10 minutes.
    if (bot->GetPlayerbotAI())
    {
        AiObjectContext* context = bot->GetPlayerbotAI()->GetAiObjectContext();
        TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");

        sTravelMgr.SetNullTravelTarget(travelTarget);
        travelTarget->SetStatus(TravelStatus::TRAVEL_STATUS_COOLDOWN);
        travelTarget->SetExpireIn(10 * MINUTE * IN_MILLISECONDS);
    }
}

void RandomPlayerbotMgr::Remove(Player* bot)
{
    uint32 owner = bot->GetGUIDLow();
    CharacterDatabase.PExecute("DELETE FROM ai_playerbot_random_bots WHERE owner = 0 AND bot = '%d'", owner);
    {
        std::lock_guard<std::mutex> guard(eventCacheLock);
        eventCache[owner].clear();
    }

    LogoutPlayerBot(owner);
}

const CreatureDataPair* RandomPlayerbotMgr::GetCreatureDataByEntry(uint32 entry)
{
    if (entry != 0 && ObjectMgr::GetCreatureTemplate(entry))
    {
        FindCreatureData worker(entry, NULL);
        sObjectMgr.DoCreatureData(worker);
        CreatureDataPair const* dataPair = worker.GetResult();
        return dataPair;
    }
    return NULL;
}

uint32 RandomPlayerbotMgr::GetCreatureGuidByEntry(uint32 entry)
{
    uint32 guid = 0;

    CreatureDataPair const* dataPair = sRandomPlayerbotMgr.GetCreatureDataByEntry(entry);
    guid = dataPair->first;

    return guid;
}

uint32 RandomPlayerbotMgr::GetBattleMasterEntry(Player* bot, BattleGroundTypeId bgTypeId, bool fake)
{
    Team team = bot->GetTeam();
    uint32 entry = 0;
    std::vector<uint32> Bms;

    for (auto i = begin(BattleMastersCache[team][bgTypeId]); i != end(BattleMastersCache[team][bgTypeId]); ++i)
    {
        Bms.insert(Bms.end(), *i);
    }

    for (auto i = begin(BattleMastersCache[TEAM_BOTH_ALLOWED][bgTypeId]); i != end(BattleMastersCache[TEAM_BOTH_ALLOWED][bgTypeId]); ++i)
    {
        Bms.insert(Bms.end(), *i);
    }

    if (Bms.empty())
        return entry;

    float dist1 = FLT_MAX;

    for (auto i = begin(Bms); i != end(Bms); ++i)
    {
        CreatureDataPair const* dataPair = sRandomPlayerbotMgr.GetCreatureDataByEntry(*i);
        if (!dataPair)
            continue;

        CreatureData const* data = &dataPair->second;

        Unit* Bm = sMapMgr.FindMap((uint32)data->mapid)->GetUnit(ObjectGuid(HIGHGUID_UNIT, *i, dataPair->first));
        if (!Bm)
            continue;

        if (bot->GetMapId() != Bm->GetMapId())
            continue;

        // return first available guid on map if queue from anywhere
        if (fake)
        {
            entry = *i;
            break;
        }

        AreaTableEntry const* area = GetAreaEntryByAreaID(sServerFacade.GetAreaId(Bm));
        if (!area)
            continue;

        if (area->team == 4 && bot->GetTeam() == ALLIANCE)
            continue;
        if (area->team == 2 && bot->GetTeam() == HORDE)
            continue;

        if (Bm->GetDeathState() == DEAD)
            continue;

        float dist2 = sServerFacade.GetDistance2d(bot, data->posX, data->posY);
        if (dist2 < dist1)
        {
            dist1 = dist2;
            entry = *i;
        }
    }

    return entry;
}

void RandomPlayerbotMgr::Hotfix(Player* bot, uint32 version)
{
    PlayerbotFactory factory(bot, bot->GetLevel());
    uint32 exp = bot->GetUInt32Value(PLAYER_XP);
    uint32 level = bot->GetLevel();
    uint32 id = bot->GetGUIDLow();

    for (int fix = version; fix <= MANGOSBOT_VERSION; fix++)
    {
        int count = 0;
        switch (fix)
        {
            case 1: // Apply class quests to previously made random bots

                if (level < 10)
                {
                    break;
                }

                for (std::list<uint32>::iterator i = factory.classQuestIds.begin(); i != factory.classQuestIds.end(); ++i)
                {
                    uint32 questId = *i;
                    Quest const *quest = sObjectMgr.GetQuestTemplate(questId);

                    if (!bot->SatisfyQuestClass(quest, false) ||
                        quest->GetMinLevel() > bot->GetLevel() ||
                        !bot->SatisfyQuestRace(quest, false) || bot->GetQuestStatus(questId) == QUEST_STATUS_COMPLETE)
                        continue;

                    bot->SetQuestStatus(questId, QUEST_STATUS_COMPLETE);
                    bot->RewardQuest(quest, 0, bot, false);
                    bot->SetLevel(level);
                    bot->SetUInt32Value(PLAYER_XP, exp);
                    sLog.outDetail("Bot %d rewarded quest %d",
                        bot->GetGUIDLow(), questId);
                    count++;
                }

                if (count > 0)
                {
                    sLog.outDetail("Bot %d hotfix (Class Quests), %d quests rewarded",
                        bot->GetGUIDLow(), count);
                    count = 0;
                }
                break;
            case 2: // Init Riding skill fix

                if (level < 20)
                {
                    break;
                }
                factory.InitSkills();
                sLog.outDetail("Bot %d hotfix (Riding Skill) applied",
                    bot->GetGUIDLow());
                break;

            default:
                break;
        }
    }
    SetValue(bot, "version", MANGOSBOT_VERSION);
    sLog.outDetail("Bot %d hotfix v%d applied",
        bot->GetGUIDLow(), MANGOSBOT_VERSION);
}

void RandomPlayerbotMgr::MirrorAh()
{
    sRandomPlayerbotMgr.m_ahActionMutex.lock();

    ahMirror.clear();

    std::vector<AuctionHouseType> houses = { (AuctionHouseType)0,(AuctionHouseType)1,(AuctionHouseType)2 };

    //Now loops over all houses. Can probably be faction specific later.
    for (auto house : houses)
    {
        AuctionHouseObject* auctionHouse = sAuctionMgr.GetAuctionsMap(house);

        AuctionHouseObject::AuctionEntryMap const& map = auctionHouse->GetAuctions();

        for (auto& auction : map)
        {
            if (!auction.second)
                continue;

            AuctionEntry auctionEntry = *auction.second;

            if (!auctionEntry.buyout)
                continue;

            if (!auctionEntry.itemCount)
                continue;

            ahMirror[auctionEntry.itemTemplate].push_back(auctionEntry);
        }
    }
    sRandomPlayerbotMgr.m_ahActionMutex.unlock();
}

typedef std::unordered_map <uint32, std::list<float>> botPerformanceMetric;
std::unordered_map<std::string, botPerformanceMetric> botPerformanceMetrics;

void RandomPlayerbotMgr::PushMetric(botPerformanceMetric& metric, const uint32 bot, const float value, uint32 maxNum) const
{
    metric[bot].push_back(value);

    if (metric[bot].size() > maxNum)
        metric[bot].pop_front();
}

float RandomPlayerbotMgr::GetMetricDelta(botPerformanceMetric& metric) const
{
    float deltaMetric = 0;
    for (auto& botMetric : metric)
    {
        std::list<float> values = botMetric.second;
        if (values.size() > 1)
            deltaMetric += (values.back() - values.front()) / values.size();
    }

    if (metric.empty())
        return 0;

    return deltaMetric / metric.size();
}

std::string RandomPlayerbotMgr::GetCommandTexts(const std::string& command)
{
    auto texts = GetCommandTexts();
    auto it = texts.find(command);
    if (it != texts.end())
        return it->second;
    return "";
}

std::unordered_map<std::string, std::string> RandomPlayerbotMgr::GetCommandTexts()
{
    return std::unordered_map<std::string, std::string>
    {
        {"init", "Randomize the first available bot.\nUsage: init"},
        {"upgrade", "Update gear and spells for all random bots.\nUsage: upgrade"},
        {"refresh", "Log out and log in all random bots to refresh their status.\nUsage: refresh"},
        {"teleport", "Teleport all random bots to a location suitable for their level.\nUsage: teleport"},
        {"rpg", "Teleport all random bots to a location for RPG activities.\nUsage: rpg"},
        {"revive", "Revive all dead random bots.\nUsage: revive"},
        {"grind", "Teleport all random bots to a grinding location.\nUsage: grind"},
        {"change_strategy", "Change the AI strategy for random bots.\nUsage: change_strategy <botname> <strategy>"},
        {"remove", "Remove a random bot from the server.\nUsage: remove <botname>"},
        {"reset", "Reset all random bots and clear event cache.\nUsage: reset"},
        {"diff", "Show server performance metrics.\nUsage: diff [player_diff] [empty_diff]"},
        {"stats", "Print bot statistics.\nUsage: stats"},
        {"sample", "Show a compact row for the first N bots.\nUsage: sample [N] [filter]"},
        {"find", "Show a compact row for every bot matching a filter.\nUsage: find [filter] [N]"},
        {"history", "Set per-bot action history size (0 = off).\nUsage: history <off|on|N> | history <botname> <off|on|N>"},
        {"update", "Trigger immediate bot AI update.\nUsage: update"},
        {"pid", "Adjust PID controller values.\nUsage: pid p i d"},
        {"clean map", "Unload and reload map files.\nUsage: clean map"},
        {"login debug", "Toggle login debug mode.\nUsage: login debug"},
        {"cmd", "Send command to a bot.\nUsage: cmd <botname> <command>"},
        {"help", "Show help for commands.\nUsage: help [command]"}
    };
}

std::list<std::string> RandomPlayerbotMgr::HandleHelp(std::string param)
{
    std::list<std::string> messages;
        
    if (param.empty())
    {
        messages.push_back("Type 'help commands for all available commands.");
        messages.push_back("Type 'help <command>' for more information on a specific command.");
        return messages;
    }

    if (param == "commands")
    {
        std::string commands = "Commands: ";
        for (auto& [command, help] : GetCommandTexts())
        {
            commands += command + ", ";
        }

        commands = commands.substr(0, commands.size() - 2);
        messages.push_back(commands);
        return messages;
    }
    
    
    std::string helpText = GetCommandTexts(param);
    if (!helpText.empty())
    {
        messages.push_back(helpText);
    }  
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleRandomizeFirst(Player* bot)
{
    std::list<std::string> messages;
    if (!bot)
    {
        messages.push_back("Bot not found");
        return messages;
    }
    RandomizeFirst(bot);
    messages.push_back("init applied to " + std::string(bot->GetName()));
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleUpdateGearSpells(Player* bot)
{
    std::list<std::string> messages;
    if (!bot)
    {
        messages.push_back("Bot not found");
        return messages;
    }
    UpdateGearSpells(bot);
    messages.push_back("upgrade applied to " + std::string(bot->GetName()));
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleRefresh(Player* bot)
{
    std::list<std::string> messages;
    if (!bot)
    {
        messages.push_back("Bot not found");
        return messages;
    }
    Refresh(bot);
    messages.push_back("refresh applied to " + std::string(bot->GetName()));
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleRandomTeleportForLevel(Player* bot)
{
    std::list<std::string> messages;
    if (!bot)
    {
        messages.push_back("Bot not found");
        return messages;
    }
    RandomTeleportForLevel(bot);
    messages.push_back("teleport applied to " + std::string(bot->GetName()));
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleRandomTeleportForRpg(Player* bot)
{
    std::list<std::string> messages;
    if (!bot)
    {
        messages.push_back("Bot not found");
        return messages;
    }
    RandomTeleportForRpg(bot);
    messages.push_back("rpg applied to " + std::string(bot->GetName()));
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleRevive(Player* bot)
{
    std::list<std::string> messages;
    if (!bot)
    {
        messages.push_back("Bot not found");
        return messages;
    }
    Revive(bot);
    messages.push_back("revive applied to " + std::string(bot->GetName()));
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleRandomTeleport(Player* bot)
{
    std::list<std::string> messages;
    if (!bot)
    {
        messages.push_back("Bot not found");
        return messages;
    }
    RandomTeleport(bot);
    messages.push_back("grind applied to " + std::string(bot->GetName()));
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleChangeStrategy(Player* bot)
{
    std::list<std::string> messages;
    if (!bot)
    {
        messages.push_back("Bot not found");
        return messages;
    }
    ChangeStrategy(bot);
    messages.push_back("change_strategy applied to " + std::string(bot->GetName()));
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleRemove(Player* bot)
{
    std::list<std::string> messages;
    if (!bot)
    {
        messages.push_back("Bot not found");
        return messages;
    }
    Remove(bot);
    messages.push_back("remove applied to " + std::string(bot->GetName()));
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleReset(std::string param)
{
    std::list<std::string> messages;
    CharacterDatabase.PExecute("delete from ai_playerbot_random_bots where event not in ('temporary')");
    {
        std::lock_guard<std::mutex> guard(eventCacheLock);
        eventCache.clear();
    }
    std::string msg = "Random bots were reset for all players. Please restart the Server.";
    messages.push_back(msg);
    return messages;
}

uint32 RandomPlayerbotMgr::ResolveActionHistorySize(Player* bot)
{
    // Stored as size + 1, so 0 means "inherit the global setting" and >=1 is explicit.
    uint32 stored = GetEventValue(bot->GetGUIDLow(), "action_history");
    if (!stored)
        return sPlayerbotAIConfig.actionHistorySize;

    return stored - 1;
}

void RandomPlayerbotMgr::ApplyActionHistorySize(Player* bot)
{
    if (PlayerbotAI* ai = bot->GetPlayerbotAI())
        ai->SetActionHistorySize(ResolveActionHistorySize(bot));
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleHistory(std::string param)
{
    std::list<std::string> messages;

    std::vector<std::string> tokens;
    for (auto& token : Qualified::getMultiQualifiers(param, " "))
        if (!token.empty())
            tokens.push_back(token);

    if (tokens.empty() || tokens.size() > 2)
    {
        uint32 on = 0, total = 0;
        ForEachPlayerbot([&](Player* bot)
        {
            total++;
            if (bot->GetPlayerbotAI() && bot->GetPlayerbotAI()->GetActionHistorySize())
                on++;
        });

        messages.push_back("Usage: history <off|on|N> | history <botname> <off|on|N>");
        messages.push_back("Action history enabled on " + std::to_string(on) + " / " + std::to_string(total) + " bots (global default " + std::to_string(sPlayerbotAIConfig.actionHistorySize) + ").");
        return messages;
    }

    std::string name = "%";
    std::string setting = tokens[0];
    if (tokens.size() == 2)
    {
        name = tokens[0];
        setting = tokens[1];
    }

    int size = -1;
    if (setting == "off")
        size = 0;
    else if (setting == "on")
        size = sPlayerbotAIConfig.actionHistorySize ? (int)sPlayerbotAIConfig.actionHistorySize : 64;
    else if (Qualified::isValidNumberString(setting))
        size = std::stoi(setting);
    else
    {
        messages.push_back("Unknown setting: " + setting);
        messages.push_back("Usage: history <off|on|N> | history <botname> <off|on|N>");
        return messages;
    }

    if (size < 0)
        size = 0;

    uint32 stored = (uint32)size + 1;
    uint32 applied = 0;

    ForEachPlayerbot([&](Player* bot)
    {
        const char* botName = bot->GetName();
        if (name != "%" && (!botName || std::string(botName).find(name) != 0))
            return;

        // validIn must be huge: GetEventValue() expires any event where (now - lastChange) >= validIn,
        // and validIn == 0 would therefore read back as 0 immediately.
        SetEventValue(bot->GetGUIDLow(), "action_history", stored, 0xFFFFFFFF);
        if (PlayerbotAI* ai = bot->GetPlayerbotAI())
            ai->SetActionHistorySize((uint32)size);

        applied++;
    });

    messages.push_back("Action history = " + std::to_string(size) + " for " + std::to_string(applied) + " bot(s).");
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleStats(std::string param)
{
    // In-game callers pass their player guid (set by HandlePlayerbotConsoleCommand).
    // The RA console has no session, so param is empty -> build the histogram
    // synchronously and return it. RA commands run on the world thread
    // (World::ProcessCliCommands), so this pass is safe.
    if (!Qualified::isValidNumberString(param))
    {
        return FormatBotStats(GatherBotStats());
    }

    std::list<std::string> messages;
    std::string msg = "Stats requested.";
    messages.push_back(msg);

    ObjectGuid guid = ObjectGuid(uint64(std::stoull(param)));
    activatePrintStatsThread(guid);
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleReload(std::string param)
{
    std::list<std::string> messages;
    sPlayerbotAIConfig.Initialize();
    std::string msg = "Playerbot config reloaded.";
    messages.push_back(msg);
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleUpdate(std::string param)
{
    std::list<std::string> messages;
    sRandomPlayerbotMgr.UpdateAIInternal(0);
    std::string msg = "Playerbot update triggered.";
    messages.push_back(msg);
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsolePid(std::string param)
{
    std::list<std::string> messages;
    std::string pids = param.substr(4);
    std::vector<std::string> pid = Qualified::getMultiQualifiers(pids, " ");

    if (pid.size() == 0)
        pid.push_back("0");
    if (pid.size() == 1)
        pid.push_back("0");
    if (pid.size() == 2)
        pid.push_back("0");
    sRandomPlayerbotMgr.pid.adjust(stof(pid[0]), stof(pid[1]), stof(pid[2]));

    std::string msg = "Pid set to p:" + std::to_string(stof(pid[0])) + " i:" + std::to_string(stof(pid[1])) + " d:" + std::to_string(stof(pid[2]));
    messages.push_back(msg);
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleDiff(std::string param)
{
    std::list<std::string> messages;
    if (param.empty())
    {
        std::stringstream ss;
        ss << "Avg diff: " << sWorld.GetAverageDiff() << "\n";
        ss << "Max diff: " << sWorld.GetMaxDiff() << "\n";
        ss << "char db ping: " << sRandomPlayerbotMgr.GetDatabaseDelay("CharacterDatabase") << "\n";
        ss << "Sessions online: " << sWorld.GetActiveSessionCount() << "\n";
        ss << "Bots online: " << sRandomPlayerbotMgr.botCount << " (active: " << sRandomPlayerbotMgr.activeBots << ")";

        messages.push_back(ss.str());
        return messages;
    }
    else if (param.find(" ") != std::string::npos)
    {
        std::vector<std::string> diff = Qualified::getMultiQualifiers(param, " ");
        if (diff.size() == 0)
            diff.push_back("100");
        if (diff.size() == 1)
            diff.push_back(diff[0]);
        sPlayerbotAIConfig.diffWithPlayer = stoi(diff[0]);
        sPlayerbotAIConfig.diffEmpty = stoi(diff[1]);

        std::string msg = "Diff set to " + std::to_string(stoi(diff[0])) + " (player), " + std::to_string(stoi(diff[1])) + " (empty)";
        messages.push_back(msg);
        return messages;
    }
    return messages;
}

static std::string GridWatchCounters(char const* label)
{
    std::ostringstream out;
    out << label << ": creature=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_CREATURE_GENERIC)
        << " pet=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_CREATURE_PET)
        << " totem=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_CREATURE_TOTEM)
        << " temp=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_CREATURE_TEMP_SUMMON)
        << " gameobject=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_GAMEOBJECT)
        << " gridmap=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_GRIDMAP)
        << " private=" << (sMemoryMonitor.GetPrivateUsage() / 1048576) << "MB";
    return out.str();
}

static float GridWatchWorld(uint32 grid)
{
    return ((float)grid - CENTER_GRID_ID) * SIZE_OF_GRIDS + CENTER_GRID_OFFSET;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleGrid(std::string param)
{
    std::list<std::string> messages;

    std::vector<std::string> args;
    for (auto& arg : Qualified::getMultiQualifiers(param, " "))
        if (!arg.empty())
            args.push_back(arg);

    if (args.empty() || args[0] == "status")
    {
        messages.push_back(GridWatchCounters("grid status"));
        uint32 mapId = args.size() > 1 ? (uint32)atoi(args[1].c_str()) : 0;
        if (Map* map = sMapMgr.FindMap(mapId, 0))
        {
            uint32 loaded = 0;
            uint32 minX = MAX_NUMBER_OF_GRIDS, maxX = 0, minY = MAX_NUMBER_OF_GRIDS, maxY = 0;
            for (uint32 gx = 0; gx < MAX_NUMBER_OF_GRIDS; ++gx)
                for (uint32 gy = 0; gy < MAX_NUMBER_OF_GRIDS; ++gy)
                    if (map->IsLoaded(GridWatchWorld(gx), GridWatchWorld(gy)))
                    {
                        ++loaded;
                        minX = std::min(minX, gx);
                        maxX = std::max(maxX, gx);
                        minY = std::min(minY, gy);
                        maxY = std::max(maxY, gy);
                    }
            messages.push_back("grid status: map " + std::to_string(mapId) + " loaded grids=" + std::to_string(loaded) +
                (loaded ? " X " + std::to_string(minX) + "-" + std::to_string(maxX) + " Y " + std::to_string(minY) + "-" + std::to_string(maxY) : ""));
        }
        else
            messages.push_back("grid status: map " + std::to_string(mapId) + " not found");
        return messages;
    }

    if (args.size() < 4 || (args[0] != "load" && args[0] != "unload" && args[0] != "cycle"))
    {
        messages.push_back("Usage: grid status [map] | grid load <map> <gx> <gy> [n] | grid unload <map> <gx> <gy> [n] | grid cycle <map> <gx> <gy> [n]");
        return messages;
    }

    uint32 mapId = (uint32)atoi(args[1].c_str());
    uint32 startX = (uint32)atoi(args[2].c_str());
    uint32 startY = (uint32)atoi(args[3].c_str());
    uint32 count = args.size() > 4 ? (uint32)atoi(args[4].c_str()) : 1;
    if (!count)
        count = 1;
    if (count > MAX_NUMBER_OF_GRIDS)
        count = MAX_NUMBER_OF_GRIDS;

    Map* map = sMapMgr.FindMap(mapId, 0);
    if (!map)
    {
        messages.push_back("grid: map " + std::to_string(mapId) + " not found");
        return messages;
    }

    messages.push_back("grid " + args[0] + ": map " + std::to_string(mapId) + " from " + std::to_string(startX) + "," + std::to_string(startY) + " n=" + std::to_string(count));
    messages.push_back(GridWatchCounters("grid start"));

    if (args[0] == "load" || args[0] == "cycle")
    {
        uint32 loaded = 0;
        for (uint32 i = 0; i < count; ++i)
        {
            uint32 gx = startX + (i % 8);
            uint32 gy = startY + (i / 8);
            if (gx >= MAX_NUMBER_OF_GRIDS || gy >= MAX_NUMBER_OF_GRIDS)
                break;
            if (map->IsLoaded(GridWatchWorld(gx), GridWatchWorld(gy)))
                continue;
            map->ForceLoadGrid(GridWatchWorld(gx), GridWatchWorld(gy));
            ++loaded;
        }
        messages.push_back("grid load: loaded " + std::to_string(loaded));
        messages.push_back(GridWatchCounters("grid after load"));
    }

    if (args[0] == "unload" || args[0] == "cycle")
    {
        uint32 unloaded = 0;
        for (uint32 i = 0; i < count; ++i)
        {
            uint32 gx = startX + (i % 8);
            uint32 gy = startY + (i / 8);
            if (gx >= MAX_NUMBER_OF_GRIDS || gy >= MAX_NUMBER_OF_GRIDS)
                break;

            float wx = GridWatchWorld(gx);
            float wy = GridWatchWorld(gy);
            if (!map->IsLoaded(wx, wy))
                continue;

            Cell cell(MaNGOS::ComputeCellPair(wx, wy));
            if (map->UnloadGrid(cell.GridX(), cell.GridY(), false))
                ++unloaded;
        }
        messages.push_back("grid unload: unloaded " + std::to_string(unloaded));
        messages.push_back(GridWatchCounters("grid after unload"));
    }

    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleMem(std::string param)
{
    std::list<std::string> messages;
    std::ostringstream out;

    out << "mem counters: creature=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_CREATURE_GENERIC)
        << " pet=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_CREATURE_PET)
        << " totem=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_CREATURE_TOTEM)
        << " temp=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_CREATURE_TEMP_SUMMON)
        << " gameobject=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_GAMEOBJECT)
        << " gridmap=" << sMemoryMonitor.GetCount(OBJECT_COUNTER_GRIDMAP);
    messages.push_back(out.str());

    uint64 privateBytes = sMemoryMonitor.GetPrivateUsage();
    uint32 regions = 0;
    uint64 regionBytes = 0;
#if PLATFORM == PLATFORM_WINDOWS
    SYSTEM_INFO systemInfo;
    GetSystemInfo(&systemInfo);
    uintptr_t address = (uintptr_t)systemInfo.lpMinimumApplicationAddress;
    uintptr_t maxAddress = (uintptr_t)systemInfo.lpMaximumApplicationAddress;
    MEMORY_BASIC_INFORMATION memoryInfo;
    while (address < maxAddress)
    {
        if (!VirtualQuery((LPCVOID)address, &memoryInfo, sizeof(memoryInfo)))
            break;

        if (memoryInfo.State == MEM_COMMIT && memoryInfo.Type == MEM_PRIVATE)
        {
            ++regions;
            regionBytes += memoryInfo.RegionSize;
        }

        address += (uintptr_t)memoryInfo.RegionSize;
    }
#endif

    out.str("");
    out << "mem heap: private=" << (privateBytes / 1048576) << "MB regions=" << regions
        << " regionMB=" << (regionBytes / 1048576)
        << " avgRegionKB=" << (regions ? (regionBytes / regions / 1024) : 0);
    messages.push_back(out.str());

    MMAP::MMapManager* mmapManager = MMAP::MMapFactory::createOrGetMMapManager();
    VMAP::VMapManager2* vmapManager = dynamic_cast<VMAP::VMapManager2*>(VMAP::VMapFactory::createOrGetVMapManager());

    uint32 vmapTiles = 0;
    if (vmapManager)
    {
        for (uint32 mapId : { 0, 1, 530, 571, 609 })
            for (uint32 gx = 0; gx < MAX_NUMBER_OF_GRIDS; ++gx)
                for (uint32 gy = 0; gy < MAX_NUMBER_OF_GRIDS; ++gy)
                    if (vmapManager->IsTileLoaded(mapId, gx, gy))
                        ++vmapTiles;
    }

    // Loaded model/map counters need core-side accessors that only exist on wotlk;
    // vanilla/tbc report 0 so the output format stays identical across cores.
    uint32 mmapModels = 0;
    uint32 vmapMaps = 0;
    uint32 vmapModels = 0;

    out.str("");
    out << "mem engine: mmapMaps=" << (mmapManager ? mmapManager->getLoadedMapsCount() : 0)
        << " mmapTiles=" << (mmapManager ? mmapManager->getLoadedTilesCount() : 0)
        << " mmapModels=" << mmapModels
        << " vmapMaps=" << vmapMaps
        << " vmapModels=" << vmapModels
        << " vmapTiles=" << vmapTiles;
    messages.push_back(out.str());

    messages.push_back(sTravelMgr.GetCacheCensus());

    uint32 eventBots = 0;
    uint32 events = 0;
    std::map<uint32, std::map<std::string, CachedEvent> > eventCacheSnapshot;
    {
        std::lock_guard<std::mutex> guard(eventCacheLock);
        eventCacheSnapshot = eventCache;
    }
    for (auto& botEvents : eventCacheSnapshot)
    {
        ++eventBots;
        events += botEvents.second.size();
    }

    out.str("");
    out << "mem module: eventBots=" << eventBots << " events=" << events
        << " ahMirror=" << ahMirror.size()
        << " locsPerLevel=" << locsPerLevelCache.size()
        << " rpgLocs=" << rpgLocsCache.size()
        << " rpgLocsLevel=" << rpgLocsCacheLevel.size()
        << " battleMasters=" << BattleMastersCache.size()
        << " lfg=" << LfgDungeons.size()
        << " dbDelay=" << databaseDelay.size()
        << " needBots=" << NeedBots.size()
        << " bgBots=" << BgBots.size()
        << " visualBots=" << VisualBots.size()
        << " bgPlayers=" << BgPlayers.size()
        << " arenaBots=" << ArenaBots.size()
        << " rating=" << Rating.size()
        << " supporters=" << Supporters.size();
    messages.push_back(out.str());

    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleCleanMap(std::string param)
{
    std::list<std::string> messages;
    for (uint32 i = 0; i < sMapStore.GetNumRows(); ++i)
    {
        if (!sMapStore.LookupEntry(i))
            continue;

        uint32 mapId = sMapStore.LookupEntry(i)->MapID;
        boost::thread t([mapId]() {WorldPosition::unloadMapAndVMaps(mapId); });
        t.detach();
    }

    std::string msg = "Map cleaning initiated.";
    messages.push_back(msg);
    return messages;
}

std::list<std::string> RandomPlayerbotMgr::HandleConsoleLoginDebug(std::string param)
{
    std::list<std::string> messages;
    sPlayerBotLoginMgr.ToggleDebug();
    std::string msg = "Login debug toggled.";
    messages.push_back(msg);
    return messages;
}

uint32 RandomPlayerbotMgr::GetOrCreateAccount(Player* master, std::string& error)
{
    uint32 maxCharsPerAccount = 9;
#ifdef MANGOSBOT_TWO
    maxCharsPerAccount = 10;
#endif

    auto accountNrQr = LoginDatabase.PQuery("SELECT max(replace(lower(username), lower('%s'), '') + 1 - 1) maxAccountNr FROM account WHERE replace(lower(username), lower('%s'), '') != 0", sPlayerbotAIConfig.randomBotAccountPrefix.c_str(), sPlayerbotAIConfig.randomBotAccountPrefix.c_str());

    if (!accountNrQr)
    {
        error = "Failed to find last " + sPlayerbotAIConfig.randomBotAccountPrefix + " account nr.";
        return 0;
    }

    Field* fields = accountNrQr->Fetch();
    uint32 accountNumber = 0;
    uint32 maxAccountNum = fields[0].GetUInt32();

    for (uint32 i = 0; i < 10000; i++)
    {
        std::ostringstream accountNameStr;
        accountNameStr << sPlayerbotAIConfig.randomBotAccountPrefix << accountNumber;
        std::string accountName = accountNameStr.str();

        uint32 accountId = sAccountMgr.GetId(accountName);

        if (!accountId)
        {
            std::string password;
            if (sPlayerbotAIConfig.randomBotRandomPassword)
            {
                for (int i = 0; i < 10; i++)
                    password += (char)urand('!', 'z');
            }
            else
                password = accountName;

            LoginDatabase.BeginTransaction();
#ifndef MANGOSBOT_ZERO
            uint8 max_expansion = MAX_EXPANSION;
            AccountOpResult result = sAccountMgr.CreateAccount(accountName, password, max_expansion);
#else
            AccountOpResult result = sAccountMgr.CreateAccount(accountName, password);
#endif
            LoginDatabase.CommitTransactionDirect();

            if (result == AOR_OK)
            {
                uint32 accountId = sAccountMgr.GetId(accountName);
                if (accountId)
                {
                    sPlayerbotAIConfig.randomBotAccounts.push_back(accountId);
                    return accountId;
                }
            }

            error = "Failed to create account";
            return 0;        
        }

        uint32 charCount = sAccountMgr.GetCharactersCount(accountId);

        if (charCount < maxCharsPerAccount)
        {
            if (!sPlayerbotAIConfig.IsInRandomAccountList(accountId))
            {
                sPlayerbotAIConfig.randomBotAccounts.push_back(accountId);
            }
            return accountId;
        }

        accountNumber++;
    }

    error = "Failed to find a suitable account.";
    return 0;
}

void RandomPlayerbotMgr::OnBotDeleted(uint32 botGuid, uint32 accountId)
{
    if (accountId > 0 && sPlayerbotAIConfig.IsInRandomAccountList(accountId))
    {
        uint32 maxCharsPerAccount = 9;
    #ifdef MANGOSBOT_TWO
        maxCharsPerAccount = 10;
    #endif
    
        if (sAccountMgr.GetCharactersCount(accountId) == 0)
        {
            std::ostringstream prefix;
            prefix << sPlayerbotAIConfig.randomBotAccountPrefix;
            size_t prefixLen = prefix.str().length();
            
            auto result = LoginDatabase.PQuery("SELECT username FROM account WHERE id = '%u'", accountId);
            if (result)
            {
                std::string username = result->Fetch()[0].GetString();
                if (username.substr(0, prefixLen) == prefix.str())
                {
                    uint32 accountNum = std::stoul(username.substr(prefixLen));
                    if (accountNum >= sPlayerbotAIConfig.randomBotAccountCount)
                    {
                        sAccountMgr.DeleteAccount(accountId);
                        sLog.outString("Deleted empty random bot account: %s (id: %u)", username.c_str(), accountId);
                    }
                }
            }
        }
    }
}