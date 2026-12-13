#pragma once

#include <chrono>
#include <cstdint>

namespace MapProf
{
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    inline uint64_t ElapsedUs(TimePoint start, TimePoint end)
    {
        auto const d = std::chrono::duration_cast<std::chrono::microseconds>(end - start).count();
        return d > 0 ? static_cast<uint64_t>(d) : 0ULL;
    }

    // Per-job zero-contention Stage A accumulator folded serially into ContinentStats
    // during ApplySenseResult (never touches ContinentStats from worker threads).
    struct SenseProfDelta
    {
        uint64_t aiTotalUs = 0;
        uint64_t reactWallUs = 0;
        uint64_t aiInternalWallUs = 0;
        uint64_t engTotalUs = 0;
        uint64_t engCtxUpdateUs = 0;
        uint64_t engTriggersUs = 0;
        uint64_t engPushDefUs = 0;
        uint64_t engIsUsefulUs = 0;
        uint64_t engMultipliersUs = 0;
        uint64_t engScoringRestUs = 0;
        uint64_t engIsUsefulCalls = 0;
        uint64_t reactTriggersUs = 0;
        uint64_t reactScoringUs = 0;
        uint64_t reactFindCalls = 0;
    };

    // Per-continent (Map 0 EK, Map 1 Kalimdor) zero-contention profiler accumulators.
    // Each continent runs sequentially on a single MapUpdater thread per tick; cache-line padding
    // eliminates false sharing between Map 0 and Map 1 running concurrently.
    struct alignas(64) ContinentStats
    {
        bool initialized = false;
        TimePoint windowStart{};
        uint64_t ticks = 0;

        // Top-level Map::Update breakdown (microseconds)
        uint64_t totalMapUs = 0;
        uint64_t maxTickUs = 0;
        uint64_t preSetupUs = 0;         // dyn_tree, messager, spawnMgr, transports, activeZones
        uint64_t sessionsUs = 0;         // m_mapRefManager pSession->UpdateMap
        uint64_t playerUpdateUs = 0;     // (a1) plr->Update(t_diff)
        uint64_t playerUpdateAIUs = 0;   // (a2) plr->UpdateAI(t_diff, ...)
        uint64_t playerLoopOvhUs = 0;    // (a3) shouldUpdateBot checks + loop overhead
        uint64_t cellVisitGridUs = 0;    // (b1) m_mapRefManager EnsureGridLoaded / VisitNearbyCellsOf
        uint64_t activeNonPlrUs = 0;     // (b2) m_activeNonPlayers + specials + followers
        uint64_t respawnLootUs = 0;      // UpdateRollingLoots + CollectPendingBotRespawns
        uint64_t performObjUs = 0;       // (c) PerformObjectUpdate
        uint64_t remoteCombatUs = 0;     // (d) UpdateRemoteBotCombatUnits
        uint64_t scriptsInstUs = 0;      // ScriptsProcess + i_data->Update
        uint64_t sendObjUs = 0;          // (e1) SendObjectUpdates
        uint64_t gridStateUs = 0;        // (e2) UpdateGridState loop
        uint64_t weatherUs = 0;          // m_weatherSystem->UpdateWeathers

        // Option 1B Parallel Sense phase wall-clock breakdown (microseconds & job count)
        uint64_t sensePreUs = 0;         // Stage 0 serial pre-sense
        uint64_t senseWallUs = 0;        // Stage A parallel barriered sense wall time
        uint64_t senseApplyUs = 0;       // Stage B serial apply/execute
        uint64_t senseJobs = 0;          // Total ready BotSenseJobs dispatched

        // Map counters
        uint64_t playersSum = 0;
        uint64_t activeFlagSum = 0;
        uint64_t performObjCount = 0;
        uint64_t sendObjTicks = 0;

        // PlayerbotAI::UpdateAI / Engine / ReactionEngine breakdown (microseconds)
        uint64_t aiTotalUs = 0;          // Total PlayerbotAI::UpdateAI wall/CPU time
        uint64_t aiPreEngineUs = 0;      // Preamble before UpdateAIReaction
        uint64_t aiReactionWallUs = 0;   // Total UpdateAIReaction wall/CPU time
        uint64_t aiInternalWallUs = 0;   // Total spell-check + UpdateAIInternal + YieldAIInternalThread time
        uint64_t aiMountGroupUs = 0;     // TryMountWithGroupMaster wall time

        // Main Engine::DoNextAction breakdown
        uint64_t engTotalUs = 0;         // Total Engine::DoNextAction time
        uint64_t engCtxUpdateUs = 0;     // aiObjectContext->Update()
        uint64_t engTriggersUs = 0;      // Engine::ProcessTriggers(minimal)
        uint64_t engPushDefUs = 0;       // Engine::PushDefaultActions()
        uint64_t engIsUsefulUs = 0;      // action->isUseful()
        uint64_t engMultipliersUs = 0;   // multipliers loop
        uint64_t engIsPossibleUs = 0;    // action->isPossible()
        uint64_t engExecuteUs = 0;       // ListenAndExecute(action, event)
        uint64_t engScoringRestUs = 0;   // queue Peek/Pop, InitializeAction, prereqs, alts/conts, TrackLoop, RemoveExpired

        // ReactionEngine breakdown
        uint64_t reactTriggersUs = 0;    // ProcessTriggers inside ReactionEngine::FindReaction
        uint64_t reactScoringUs = 0;     // ctxUpdate + HandleCommands + candidate loop inside FindReaction
        uint64_t reactExecuteUs = 0;     // StartReaction -> ListenAndExecute

        // AI counters
        uint64_t aiCalls = 0;
        uint64_t aiInternalCalls = 0;
        uint64_t doNextCalls = 0;
        uint64_t doNextMinimalCalls = 0;
        uint64_t reactFindCalls = 0;
        uint64_t reactStartCalls = 0;
        uint64_t engIsUsefulCalls = 0;
        uint64_t engIsPossibleCalls = 0;
        uint64_t engExecCalls = 0;
        uint64_t engExecOk = 0;
        uint64_t reactExecCalls = 0;
        uint64_t reactExecOk = 0;

        // Re-entrancy guards (never reset mid-tick)
        uint32_t aiDepth = 0;
        uint32_t doNextDepth = 0;
        uint32_t execDepth = 0;

        void AddSensePhase(uint64_t preUs, uint64_t wallUs, uint64_t applyUs, uint64_t jobs)
        {
            sensePreUs += preUs;
            senseWallUs += wallUs;
            senseApplyUs += applyUs;
            senseJobs += jobs;
        }

        void FoldSenseProfDelta(SenseProfDelta const& delta)
        {
            aiTotalUs += delta.aiTotalUs;
            aiReactionWallUs += delta.reactWallUs;
            aiInternalWallUs += delta.aiInternalWallUs;
            engTotalUs += delta.engTotalUs;
            engCtxUpdateUs += delta.engCtxUpdateUs;
            engTriggersUs += delta.engTriggersUs;
            engPushDefUs += delta.engPushDefUs;
            engIsUsefulUs += delta.engIsUsefulUs;
            engMultipliersUs += delta.engMultipliersUs;
            engScoringRestUs += delta.engScoringRestUs;
            engIsUsefulCalls += delta.engIsUsefulCalls;
            reactTriggersUs += delta.reactTriggersUs;
            reactScoringUs += delta.reactScoringUs;
            reactFindCalls += delta.reactFindCalls;
        }

        void ResetWindow(TimePoint now)
        {
            initialized = true;
            windowStart = now;
            ticks = 0;
            totalMapUs = maxTickUs = preSetupUs = sessionsUs = 0;
            playerUpdateUs = playerUpdateAIUs = playerLoopOvhUs = 0;
            cellVisitGridUs = activeNonPlrUs = respawnLootUs = 0;
            performObjUs = remoteCombatUs = scriptsInstUs = 0;
            sendObjUs = gridStateUs = weatherUs = 0;
            sensePreUs = senseWallUs = senseApplyUs = senseJobs = 0;
            playersSum = activeFlagSum = performObjCount = sendObjTicks = 0;
            aiTotalUs = aiPreEngineUs = aiReactionWallUs = aiInternalWallUs = aiMountGroupUs = 0;
            engTotalUs = engCtxUpdateUs = engTriggersUs = engPushDefUs = 0;
            engIsUsefulUs = engMultipliersUs = engIsPossibleUs = engExecuteUs = engScoringRestUs = 0;
            reactTriggersUs = reactScoringUs = reactExecuteUs = 0;
            aiCalls = aiInternalCalls = doNextCalls = doNextMinimalCalls = 0;
            reactFindCalls = reactStartCalls = 0;
            engIsUsefulCalls = engIsPossibleCalls = engExecCalls = engExecOk = 0;
            reactExecCalls = reactExecOk = 0;
        }
    };

    ContinentStats* GetContinentStats(uint32_t mapId);
    ContinentStats* GetActiveProfiler();
    void SetActiveProfiler(ContinentStats* prof);

    inline void AddSensePhase(ContinentStats* prof, uint64_t preUs, uint64_t wallUs, uint64_t applyUs, uint64_t jobs)
    {
        if (prof)
            prof->AddSensePhase(preUs, wallUs, applyUs, jobs);
    }

    inline void AddSensePhase(uint64_t preUs, uint64_t wallUs, uint64_t applyUs, uint64_t jobs)
    {
        if (ContinentStats* prof = GetActiveProfiler())
            prof->AddSensePhase(preUs, wallUs, applyUs, jobs);
    }

    struct ActiveScope
    {
        ContinentStats* prev;
        explicit ActiveScope(ContinentStats* next) : prev(GetActiveProfiler())
        {
            SetActiveProfiler(next);
        }
        ~ActiveScope()
        {
            SetActiveProfiler(prev);
        }
    };
}
