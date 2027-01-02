
#include "playerbot/playerbot.h"
#include <stdarg.h>
#include <iomanip>

#include "Engine.h"
#include "Maps/BotSenseState.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/PerformanceMonitor.h"
#include "playerbot/MapTickProfiler.h"
#include <algorithm>

#ifdef BUILD_ELUNA
#include "LuaEngine/LuaEngine.h"
#endif

using namespace ai;

namespace
{
    struct CombatChannelBudget
    {
        bool enabled = false;
        bool usedPrimaryGcd = false;
        bool usedLocomotion = false;
        bool usedOffGcd = false;
        bool primaryBlockedMovement = false;
        uint8 actionsExecuted = 0;
        Action* executedActions[3] = { nullptr, nullptr, nullptr };

        static constexpr uint8 kMaxActionsPerTick = 3;
        static constexpr int kMaxExtraSerialScans = 8;

        bool IsDone() const
        {
            if (!enabled)
                return actionsExecuted > 0;
            if (actionsExecuted >= kMaxActionsPerTick)
                return true;
            if (usedPrimaryGcd && usedOffGcd && (usedLocomotion || primaryBlockedMovement))
                return true;
            return false;
        }

        bool HasExecutedAction(Action const* action) const
        {
            for (uint8 i = 0; i < actionsExecuted; ++i)
            {
                if (executedActions[i] == action)
                    return true;
            }
            return false;
        }

        bool CanTryAction(Action const* action, Player const* bot) const
        {
            if (!enabled)
                return actionsExecuted == 0;
            if (!action || actionsExecuted >= kMaxActionsPerTick || HasExecutedAction(action))
                return false;

            switch (action->GetActionChannel())
            {
            case ActionChannel::PrimaryGcd:
                if (usedPrimaryGcd)
                    return false;
                // Strict cast-safety: never start a cast-time/channeled spell in the same tick after Locomotion.
                if (usedLocomotion && action->BlocksConcurrentMovement())
                    return false;
                return true;

            case ActionChannel::Locomotion:
                if (usedLocomotion)
                    return false;
                // Strict cast-safety: never issue Locomotion while casting/channeling or after a cast-time PrimaryGcd.
                if (usedPrimaryGcd && primaryBlockedMovement)
                    return false;
                if (bot && bot->IsNonMeleeSpellCasted(false, false, true))
                    return false;
                return true;

            case ActionChannel::OffGcd:
                return !usedOffGcd;
            }
            return false;
        }

        void RecordExecuted(Action* action, Player const* bot)
        {
            if (actionsExecuted < kMaxActionsPerTick)
                executedActions[actionsExecuted] = action;
            ++actionsExecuted;

            if (!enabled || !action)
                return;

            switch (action->GetActionChannel())
            {
            case ActionChannel::PrimaryGcd:
                usedPrimaryGcd = true;
                if (action->BlocksConcurrentMovement() || (bot && bot->IsNonMeleeSpellCasted(false, false, true)))
                    primaryBlockedMovement = true;
                break;

            case ActionChannel::Locomotion:
                usedLocomotion = true;
                break;

            case ActionChannel::OffGcd:
                usedOffGcd = true;
                break;
            }
        }
    };

    struct DeferredExternalNode
    {
        ActionNode* node = nullptr;
        float relevance = 0.0f;
        bool skipPrerequisites = false;
        Event event;
    };
}

Engine::Engine(PlayerbotAI* ai, AiObjectContext *factory, BotState state) : PlayerbotAIAware(ai), aiObjectContext(factory), state(state)
{
    lastRelevance = 0.0f;
    testMode = false;
    lastExecutedAction = nullptr;
}

bool ActionExecutionListeners::Before(Action* action, const Event& event)
{
    bool result = true;
    for (std::list<ActionExecutionListener*>::iterator i = listeners.begin(); i!=listeners.end(); i++)
    {
        result &= (*i)->Before(action, event);
    }
    return result;
}

void ActionExecutionListeners::After(Action* action, bool executed, const Event& event)
{
    for (std::list<ActionExecutionListener*>::iterator i = listeners.begin(); i!=listeners.end(); i++)
    {
        (*i)->After(action, executed, event);
    }
}

bool ActionExecutionListeners::OverrideResult(Action* action, bool executed, const Event& event)
{
    bool result = executed;
    for (std::list<ActionExecutionListener*>::iterator i = listeners.begin(); i!=listeners.end(); i++)
    {
        result = (*i)->OverrideResult(action, result, event);
    }
    return result;
}

bool ActionExecutionListeners::AllowExecution(Action* action, const Event& event)
{
    bool result = true;
    for (std::list<ActionExecutionListener*>::iterator i = listeners.begin(); i!=listeners.end(); i++)
    {
        result &= (*i)->AllowExecution(action, event);
    }
    return result;
}

ActionExecutionListeners::~ActionExecutionListeners()
{
    for (std::list<ActionExecutionListener*>::iterator i = listeners.begin(); i!=listeners.end(); i++)
    {
        delete *i;
    }
    listeners.clear();
}


Engine::~Engine(void)
{
    Reset();

    strategies.clear();
}

void Engine::ClearQueue()
{
    ++resetGeneration;
    queue.Clear();
}

void Engine::Reset()
{
    ++resetGeneration;
    queue.Clear();

    // Swap the lists out before deleting. A strategy lifecycle hook can call
    // ChangeStrategy -> Init() -> Reset() while this loop runs; the nested
    // Reset then sees empty lists instead of pointers this call already freed.
    std::list<TriggerNode*> triggersToFree;
    std::list<Multiplier*> multipliersToFree;
    triggers.swap(triggersToFree);
    multipliers.swap(multipliersToFree);

    for (TriggerNode* trigger : triggersToFree)
    {
        delete trigger;
    }

    for (Multiplier* multiplier : multipliersToFree)
    {
        delete multiplier;
    }
}

void Engine::Init()
{
    Reset();

    for (std::map<std::string, Strategy*>::iterator i = strategies.begin(); i != strategies.end(); i++)
    {
        Strategy* strategy = i->second;
        strategy->InitMultipliers(multipliers, state);
        strategy->InitTriggers(triggers, state);
        MultiplyAndPush(strategy->getDefaultActions(state), 0.0f, false, Event(), "default");
    }

    PruneUnhandledExternalEvents();

	if (testMode)
	{
        FILE* file = fopen("test.log", "w");
        fprintf(file, "\n");
        fclose(file);
	}
}

bool Engine::DoNextAction(Unit* unit, int depth, bool minimal, bool isStunned)
{
    MapProf::ContinentStats* const mapProf = MapProf::GetActiveProfiler();
    const bool profActive = (mapProf && mapProf->doNextDepth == 0 && mapProf->execDepth == 0);
    struct DoNextDepthGuard
    {
        MapProf::ContinentStats* prof;
        explicit DoNextDepthGuard(MapProf::ContinentStats* p) : prof(p)
        {
            if (prof)
                ++prof->doNextDepth;
        }
        ~DoNextDepthGuard()
        {
            if (prof)
                --prof->doNextDepth;
        }
    } doNextDepthGuard(mapProf);
    const MapProf::TimePoint engT0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
    if (profActive)
    {
        ++mapProf->doNextCalls;
        if (minimal)
            ++mapProf->doNextMinimalCalls;
    }

    LogAction("--- AI Tick ---");
    if (sPlayerbotAIConfig.logValuesPerTick)
        LogValues();

    AiObjectContext::ScopedTickValueCache tickValueCache(aiObjectContext);

    bool actionExecuted = false;
    ActionBasket* basket = NULL;

    time_t currentTime = time(0);
    const MapProf::TimePoint engT1 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
    aiObjectContext->Update();
    const MapProf::TimePoint engT2 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
    ProcessTriggers(minimal);
    const MapProf::TimePoint engT3 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
    if (!minimal)
        PushDefaultActions();
    const MapProf::TimePoint engT4 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
    if (profActive)
    {
        mapProf->engCtxUpdateUs += MapProf::ElapsedUs(engT1, engT2);
        mapProf->engTriggersUs += MapProf::ElapsedUs(engT2, engT3);
        mapProf->engPushDefUs += MapProf::ElapsedUs(engT3, engT4);
    }

    uint64_t callUsefulUs = 0;
    uint64_t callMultUs = 0;
    uint64_t callPossUs = 0;
    uint64_t callExecUs = 0;

    std::vector<Action*> modifiedActions;
    std::vector<DeferredExternalNode> deferredExternalNodes;

    Player* const bot = ai ? ai->GetBot() : nullptr;
    CombatChannelBudget budget;
    budget.enabled = !minimal && state == BotState::BOT_STATE_COMBAT && ai && ai->IsHighFidelityCombat();
    uint64_t const startGen = resetGeneration;
    int extraSerialScans = 0;

    int iterations = 0;
    int iterationsPerTick = queue.Size() * (minimal ? (uint32)(sPlayerbotAIConfig.iterationsPerTick / 2) : sPlayerbotAIConfig.iterationsPerTick);
    do 
    {
        if (budget.IsDone())
            break;
        if (budget.enabled && budget.actionsExecuted > 0 && extraSerialScans >= CombatChannelBudget::kMaxExtraSerialScans)
            break;

        basket = queue.Peek();
        if (basket) 
        {
            float relevance = basket->getRelevance(), oldRelevance = relevance; // just for reference
            if (minimal && relevance < 100.0f)
                break;

            bool skipPrerequisites = basket->isSkipPrerequisites();
            Event event = basket->getEvent();
            // NOTE: queue.Pop() deletes basket
            ActionNode* actionNode = queue.Pop(basket);
            Action* action = InitializeAction(actionNode);

            if (budget.enabled && action && !budget.CanTryAction(action, bot))
            {
                if (!event.getSource().empty() && unhandledExternalEvents.find(event.getSource()) != unhandledExternalEvents.end())
                    deferredExternalNodes.push_back({ actionNode, relevance, skipPrerequisites, event });
                else
                    delete actionNode;
                if (budget.actionsExecuted > 0)
                    ++extraSerialScans;
                continue;
            }

            // The event has had its turn now, so the trigger can be handed back - even if the action
            // turns out to be unknown/useless/impossible, or deliberately does nothing with the
            // packet (e.g. an already-alive bot declining a resurrect). Leaving it armed would have
            // the same packet re-queued on every subsequent tick.
            ReleaseExternalEvent(event.getSource());

            if (budget.enabled && budget.actionsExecuted > 0)
                ++extraSerialScans;

            std::string actionName = (action ? action->getName() : "unknown");
            if (!event.getSource().empty())
                actionName += " <" + event.getSource() + ">";
            
            auto pmo1 = sPerformanceMonitor.start(PERF_MON_ACTION, actionName, ai);

            if(action)
                action->setRelevance(relevance);

            if (!action)
            {
                if (sPlayerbotAIConfig.CanLogAction(ai, actionNode->getName(), false, ""))
                {
                    std::ostringstream out;
                    out << "try: ";
                    out << actionNode->getName();
                    out << " unknown (";

                    out << std::fixed << std::setprecision(3);
                    out << relevance << ")";

                    if (!event.getSource().empty())
                        out << " [" << event.getSource() << "]";

                    ai->TellPlayerNoFacing(ai->GetMaster() ? ai->GetMaster() : ai->GetBot(), out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

                    if (sPlayerbotAIConfig.hasLog("bot_events.csv"))
                        sPlayerbotAIConfig.logEvent(ai, "try", actionNode->getName(), "unknown r=" + std::to_string(relevance));
                }
                LogAction("A:%s - UNKNOWN", actionNode->getName().c_str());
            }
            else
            {
                bool isUseful = false;
                if (!isStunned || action->isUsefulWhenStunned())
                {
                    auto pmo2 = sPerformanceMonitor.start(PERF_MON_ACTION, "isUseful", ai);
                    const MapProf::TimePoint tu0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
                    isUseful = action->isUseful();
                    if (profActive)
                    {
                        callUsefulUs += MapProf::ElapsedUs(tu0, MapProf::Clock::now());
                        ++mapProf->engIsUsefulCalls;
                    }
                    pmo2.reset();
                }

                if (isUseful)
                {
                    if (std::find(modifiedActions.begin(), modifiedActions.end(), action) == modifiedActions.end())
                    {
                        const MapProf::TimePoint tm0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
                        for (std::list<Multiplier*>::iterator i = multipliers.begin(); i != multipliers.end(); i++)
                        {
                            Multiplier* multiplier = *i;
                            relevance *= multiplier->GetValue(action);

                            action->setRelevance(relevance);
                            if (!relevance)
                            {
                                LogAction("Multiplier %s made action %s useless", multiplier->getName().c_str(), action->getName().c_str());
                                break;
                            }
                        }
                        if (profActive)
                            callMultUs += MapProf::ElapsedUs(tm0, MapProf::Clock::now());
                    }

                    if (relevance < oldRelevance) //Relevance changed. Try again.
                    {
                        ActionBasket* peekAction = queue.Peek();
                        if (peekAction && peekAction->getRelevance() > relevance)
                        {
                            modifiedActions.push_back(action);
                            PushAgain(actionNode, relevance, event);
                            continue;
                        }
                    }

                    if (!skipPrerequisites)
                    {
                        LogAction("A:%s - PREREQ", action->getName().c_str());
                        if (MultiplyAndPush(actionNode->getPrerequisites(), relevance + 0.02, false, event, "prereq"))
                        {
                            PushAgain(actionNode, relevance + 0.01, event);
                            continue;
                        }
                    }

                    auto pmo3 = sPerformanceMonitor.start(PERF_MON_ACTION, "isPossible", ai);
                    const MapProf::TimePoint tp0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
                    bool isPossible = action->isPossible();
                    if (profActive)
                    {
                        callPossUs += MapProf::ElapsedUs(tp0, MapProf::Clock::now());
                        ++mapProf->engIsPossibleCalls;
                    }
                    pmo3.reset();

                    if (isPossible && relevance)
                    {
                        auto pmo4 = sPerformanceMonitor.start(PERF_MON_ACTION, "Execute", ai);
                        uint32 reactionStart = WorldTimer::getMSTime();
                        uint32 const prevDelay = (budget.enabled && budget.actionsExecuted > 0) ? ai->GetAIInternalUpdateDelay() : 0U;
                        const MapProf::TimePoint te0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
                        if (mapProf)
                            ++mapProf->execDepth;
                        bool const stepExecuted = ListenAndExecute(action, event);
                        if (mapProf)
                            --mapProf->execDepth;
                        if (profActive)
                        {
                            callExecUs += MapProf::ElapsedUs(te0, MapProf::Clock::now());
                            ++mapProf->engExecCalls;
                            if (stepExecuted)
                                ++mapProf->engExecOk;
                        }
                        uint32 reactionElapsed = WorldTimer::getMSTimeDiff(reactionStart, WorldTimer::getMSTime());
                        pmo4.reset();

                        if (stepExecuted && sPlayerbotAIConfig.hasLog("bot_reactions.csv") && ai->HasStrategy("debug reactions", BotState::BOT_STATE_NON_COMBAT))
                        {
                            std::ostringstream out;
                            out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
                            out << ai->GetBot()->GetName() << ",";
                            out << (event.getSource().empty() ? "default" : event.getSource()) << ",";
                            out << std::fixed << std::setprecision(2) << relevance << ",";
                            out << actionName << ",";
                            out << reactionElapsed << ",";
                            out << (ai->GetBot()->IsInCombat() ? "combat" : "non-combat") << ",";
                            WorldPosition(ai->GetBot()).printWKT(out);

                            sPlayerbotAIConfig.logRaw("bot_reactions.csv", out.str());
                        }

#ifdef PLAYERBOT_ELUNA
                        // used by eluna    
                        if (Eluna* e = ai->GetBot()->GetEluna())
                            e->OnActionExecute(ai, action->getName(), stepExecuted);
#endif

                        if (stepExecuted)
                        {
                            if (budget.enabled && budget.actionsExecuted > 0 && ai->GetAIInternalUpdateDelay() < prevDelay)
                                ai->SetActionDuration(prevDelay);

                            actionExecuted = true;
                            if (budget.actionsExecuted == 0)
                                lastRelevance = relevance;
                            budget.RecordExecuted(action, bot);

                            TrackLoop(action);

                            LogAction("A:%s - OK", action->getName().c_str());
                            MultiplyAndPush(actionNode->getContinuers(), 0, false, event, "cont");
                            delete actionNode;
                            if (budget.IsDone() || resetGeneration != startGen || !bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsBeingTeleported() || !ai->IsStateActive(state))
                                break;
                            continue;
                        }
                        else
                        {
                            LogAction("A:%s - FAILED", action->getName().c_str());
                            MultiplyAndPush(actionNode->getAlternatives(), relevance + 0.03, false, event, "alt");
                        }
                    }
                    else
                    {
                        if (sPlayerbotAIConfig.CanLogAction(ai, actionNode->getName(), false, ""))
                        {
                            std::ostringstream out;
                            out << "try: ";
                            out << action->getName();
                            out << " impossible (";

                            out << std::fixed << std::setprecision(3);
                            out << action->getRelevance() << ")";

                            if (!event.getSource().empty())
                                out << " [" << event.getSource() << "]";

                            ai->TellPlayerNoFacing(ai->GetMaster() ? ai->GetMaster() : ai->GetBot(), out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

                            if (sPlayerbotAIConfig.hasLog("bot_events.csv"))
                                sPlayerbotAIConfig.logEvent(ai, "try", action->getName(), "impossible r=" + std::to_string(action->getRelevance()));
                        }
                        LogAction("A:%s - IMPOSSIBLE", action->getName().c_str());
                        MultiplyAndPush(actionNode->getAlternatives(), relevance + 0.03, false, event, "alt");
                    }
                }
                else
                {
                    if (sPlayerbotAIConfig.CanLogAction(ai, actionNode->getName(), false, ""))
                    {
                        std::ostringstream out;
                        out << "try: ";
                        out << action->getName();
                        out << " useless (";

                        out << std::fixed << std::setprecision(3);
                        out << action->getRelevance() << ")";

                        if (!event.getSource().empty())
                            out << " [" << event.getSource() << "]";

                        ai->TellPlayerNoFacing(ai->GetMaster() ? ai->GetMaster() : ai->GetBot(), out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

                        if (sPlayerbotAIConfig.hasLog("bot_events.csv"))
                            sPlayerbotAIConfig.logEvent(ai, "try", action->getName(), "useless r=" + std::to_string(action->getRelevance()));
                    }
                    lastRelevance = relevance;
                    LogAction("A:%s - USELESS", action->getName().c_str());
                }
            }
            delete actionNode;
        }
    }
    while (basket && ++iterations <= iterationsPerTick);

    for (DeferredExternalNode const& d : deferredExternalNodes)
    {
        if (resetGeneration == startGen)
            queue.Push(d.node, d.relevance, d.skipPrerequisites, d.event);
        else
            delete d.node;
    }

    /*
    if (!basket)
    {
        lastRelevance = 0.0f;
        PushDefaultActions();
        if (queue.Peek() && depth < 2)
            return DoNextAction(unit, depth + 1, minimal, isStunned);
    }
    */

    // MEMORY FIX TEST
 /*   do {
        basket = queue.Peek();
        if (basket) {
            // NOTE: queue.Pop() deletes basket
            delete queue.Pop(basket);
        }
    } while (basket);*/

    if (time(0) - currentTime > 1) {
        LogAction("too long execution");
    }

    if (!actionExecuted)
        LogAction("no actions executed");

    queue.RemoveExpired();
    if (profActive)
    {
        const MapProf::TimePoint engT5 = MapProf::Clock::now();
        const uint64_t totalCall = MapProf::ElapsedUs(engT0, engT5);
        const uint64_t preCall = MapProf::ElapsedUs(engT0, engT1);
        const uint64_t loopCall = MapProf::ElapsedUs(engT4, engT5);
        const uint64_t subMeasured = callUsefulUs + callMultUs + callPossUs + callExecUs;
        mapProf->engTotalUs += totalCall;
        mapProf->engIsUsefulUs += callUsefulUs;
        mapProf->engMultipliersUs += callMultUs;
        mapProf->engIsPossibleUs += callPossUs;
        mapProf->engExecuteUs += callExecUs;
        mapProf->engScoringRestUs += preCall + (loopCall > subMeasured ? (loopCall - subMeasured) : 0ULL);
    }
    return actionExecuted;
}

void Engine::ReleaseExternalEvent(const std::string& source)
{
    auto it = unhandledExternalEvents.find(source);
    if (it == unhandledExternalEvents.end())
        return;

    it->second->Reset();
    unhandledExternalEvents.erase(it);
}

void Engine::PruneUnhandledExternalEvents()
{
    for (auto it = unhandledExternalEvents.begin(); it != unhandledExternalEvents.end();)
    {
        bool held = false;
        for (std::list<TriggerNode*>::iterator i = triggers.begin(); i != triggers.end(); i++)
        {
            if (!*i)
                continue;

            if ((*i)->getName() == it->first)
            {
                held = true;
                break;
            }
        }

        // Its node is gone (strategy teardown), so nothing can ever release it again - hand the
        // trigger back rather than let the armed state suppress later packets of the same opcode.
        if (!held)
        {
            it->second->Reset();
            it = unhandledExternalEvents.erase(it);
        }
        else
            ++it;
    }
}

ActionNode* Engine::CreateActionNode(const std::string& name)
{
    ActionNode* actionNode = nullptr;
    for (std::map<std::string, Strategy*>::iterator i = strategies.begin(); i != strategies.end(); i++)
    {
        Strategy* strategy = i->second;
        actionNode = strategy->GetAction(name);
        if (actionNode)
        {
            break;
        }
    }

    if (!actionNode)
    {
        actionNode = new ActionNode(name);
    }

    return actionNode;
}

bool Engine::MultiplyAndPush(NextAction** actions, float forceRelevance, bool skipPrerequisites, const Event& event, const char* pushType)
{
    bool pushed = false;
    if (actions)
    {
        for (int j=0; actions[j]; j++)
        {
            NextAction* nextAction = actions[j];
            if (nextAction)
            {
                ActionNode* actionNode = nullptr;
                try
                {
                    actionNode = CreateActionNode(nextAction->getName());
                    InitializeAction(actionNode);
                }
                catch (...)
                {
                    delete actionNode;
                    for (int k = j; actions[k]; ++k)
                        delete actions[k];
                    delete[] actions;
                    throw;
                }

                bool shouldPush = false;
                float k = nextAction->getRelevance();
                if (forceRelevance > 0.0f)
                {
                    k = forceRelevance;
                }
                else if (strcmp(pushType, "default") == 0)
                {
                    k -= 200.0f;
                    shouldPush = true;
                }
                else if (strcmp(pushType, "prereq") == 0 || strcmp(pushType, "alt") == 0)
                {
                    k = forceRelevance;
                    shouldPush = true;
                }

                if (!shouldPush)
                {
                    shouldPush = k > 0.0f;
                }

                if (shouldPush)
                {
                    LogAction("PUSH:%s - %f (%s)", actionNode->getName().c_str(), k, pushType);
                    queue.Push(actionNode, k, skipPrerequisites, event);
                    pushed = true;
                }
                else
                {
                    delete actionNode;
                }

                delete nextAction;
            }
            else
                break;
        }
        delete[] actions;
    }
    return pushed;
}

ActionResult Engine::ExecuteAction(const std::string& name, Event& event)
{
    ActionResult actionResult = ACTION_RESULT_UNKNOWN;
    ActionNode* actionNode = CreateActionNode(name);
    if (actionNode)
    {
        auto pmo1 = sPerformanceMonitor.start(PERF_MON_ACTION, name, ai);
        Action* action = InitializeAction(actionNode);
        if (action)
        {
            auto pmo2 = sPerformanceMonitor.start(PERF_MON_ACTION, "isUseful", ai);
            bool isUseful = action->isUseful();
            pmo2.reset();
            
            if (isUseful)
            {
                auto pmo3 = sPerformanceMonitor.start(PERF_MON_ACTION, "isPossible", ai);
                bool isPossible = action->isPossible();
                pmo3.reset();

                if (isPossible)
                {
                    action->MakeVerbose(event.getOwner() != nullptr);
                    auto pmo4 = sPerformanceMonitor.start(PERF_MON_ACTION, "Execute", ai);
                    bool executionResult = ListenAndExecute(action, event);
                    pmo4.reset();

                    MultiplyAndPush(action->getContinuers(), 0.0f, false, event, "default");
                    actionResult = executionResult ? ACTION_RESULT_OK : ACTION_RESULT_FAILED;
                }
                else
                {
                    actionResult = ACTION_RESULT_IMPOSSIBLE;
                }
            }
            else
            {
                actionResult = ACTION_RESULT_USELESS;
            }
        }
        delete actionNode;
    }

    return actionResult;
}

bool Engine::CanExecuteAction(const std::string& name, bool isUseful, bool isPossible)
{
    bool result = true;
    ActionNode* actionNode = CreateActionNode(name);
    if (actionNode)
    {
        Action* action = InitializeAction(actionNode);
        if (action)
        {
            if (isUseful)
            {
                result &= action->isUseful();
            }

            if (isPossible)
            {
                result &= action->isPossible();
            }
        }

        delete actionNode;
    }

    return result;
}

static bool IsDebugActionLogStrategyName(const std::string& name)
{
    return name == "debug" || name == "debug action" || name.rfind("test::", 0) == 0;
}

void Engine::addStrategy(const std::string& name)
{
    removeStrategy(name, false);

    Strategy* strategy = aiObjectContext->GetStrategy(name);
    if (strategy)
    {
        std::set<std::string> siblings = aiObjectContext->GetSiblingStrategy(name);
        for (std::set<std::string>::iterator i = siblings.begin(); i != siblings.end(); i++)
        {
            removeStrategy(*i, false);
        }

        const std::string stratName = strategy->getName();
        LogAction("S:+%s", stratName.c_str());
        strategies[stratName] = strategy;
        if (!m_hasDebugActionLogStrategy && IsDebugActionLogStrategyName(stratName))
        {
            m_hasDebugActionLogStrategy = true;
            if (ai)
                ai->RefreshDebugActionLogging();
        }
        strategy->OnStrategyAdded(state);
    }

    if(!initMode)
    {
        Init();
    }
}

void Engine::addStrategies(std::string first, ...)
{
    const bool prevInitMode = initMode;
    initMode = true;

	addStrategy(first);

	va_list vl;
	va_start(vl, first);

	const char* cur;
	do
	{
		cur = va_arg(vl, const char*);
		if (cur)
			addStrategy(cur);
	}
	while (cur);

	va_end(vl);

    initMode = prevInitMode;
    if (!initMode)
        Init();
}

bool Engine::removeStrategy(const std::string& name, bool init)
{
    std::map<std::string, Strategy*>::iterator i = strategies.find(name);
    if (i == strategies.end())
        return false;

    LogAction("S:-%s", name.c_str());
    i->second->OnStrategyRemoved(state);
    strategies.erase(i);

    if (m_hasDebugActionLogStrategy && IsDebugActionLogStrategyName(name))
    {
        m_hasDebugActionLogStrategy = false;
        for (const auto& entry : strategies)
        {
            if (IsDebugActionLogStrategyName(entry.first))
            {
                m_hasDebugActionLogStrategy = true;
                break;
            }
        }
        if (ai)
            ai->RefreshDebugActionLogging();
    }

    if (init && !initMode)
    {
        Init();
    }
    
    return true;
}

void Engine::removeAllStrategies()
{
    strategies.clear();
    if (m_hasDebugActionLogStrategy)
    {
        m_hasDebugActionLogStrategy = false;
        if (ai)
            ai->RefreshDebugActionLogging();
    }
    if (!initMode)
        Init();
    else
        Reset();
}

void Engine::toggleStrategy(const std::string& name)
{
    if (!removeStrategy(name, !initMode))
        addStrategy(name);
}

bool Engine::HasStrategy(const std::string& name)
{
    return strategies.find(name) != strategies.end();
}

Strategy* Engine::GetStrategy(const std::string& name) const
{
    auto i = strategies.find(name);
    if (i != strategies.end())
    {
        return i->second;
    }

    return nullptr;
}

void Engine::ProcessTriggers(bool minimal)
{
    const bool hasExternalEvents = !unhandledExternalEvents.empty();
    const bool shortCircuitExternal = !testMode && !sPlayerbotAIConfig.disableBotOptimizations;

    for (std::list<TriggerNode*>::iterator i = triggers.begin(); i != triggers.end(); i++)
    {
        TriggerNode* node = *i;
        if (!node)
            continue;

        if (minimal && node->getFirstRelevance() < 100)
            continue;

        Trigger* trigger = node->getTrigger();
        if (!trigger)
        {
            trigger = aiObjectContext->GetTrigger(node->getName());
            node->setTrigger(trigger);
        }
        if (!trigger)
            continue;

        if (shortCircuitExternal && trigger->IsExternalEventOnly() && !trigger->IsAlreadyTriggered() &&
            (!hasExternalEvents || unhandledExternalEvents.find(trigger->getName()) == unhandledExternalEvents.end()))
            continue;

        if (testMode || trigger->IsAlreadyTriggered() || trigger->needCheck())
        {
            auto pmo = sPerformanceMonitor.start(PERF_MON_TRIGGER, trigger->getName(), ai);
            Event event = trigger->Check();

#ifdef PLAYERBOT_ELUNA
            // used by eluna    
            if (Eluna* e = ai->GetBot()->GetEluna())
                e->OnTriggerCheck(ai, trigger->getName(), !event ? false : true);
#endif

            if (!event)
                continue;

            // An external (packet) event is a one-shot obligation: keep the trigger armed until its
            // action has had its turn, so a basket that loses this tick or is dropped from the queue
            // is re-pushed instead of being silently lost. Only arm it when the event actually made
            // it into the queue - a handler list with nothing pushable must not leave it armed.
            if (MultiplyAndPush(node->getHandlers(), 0.0f, false, event, "trigger") && trigger->IsExternalEvent())
                unhandledExternalEvents[trigger->getName()] = trigger;

            LogAction("T:%s - %f", trigger->getName().c_str(), node->getFirstRelevance());
        }
    }

    for (std::list<TriggerNode*>::iterator i = triggers.begin(); i != triggers.end(); i++)
    {
        TriggerNode* node = *i;
        if (!node)
            continue;

        Trigger* trigger = node->getTrigger();
        if (!trigger)
            continue;

        // Deliberately left armed: its event has not reached an action yet (see above).
        if (!unhandledExternalEvents.empty() && unhandledExternalEvents.find(trigger->getName()) != unhandledExternalEvents.end())
            continue;

        if (shortCircuitExternal && trigger->IsExternalEventOnly() && !trigger->IsAlreadyTriggered())
            continue;

        trigger->Reset();
    }
}

void Engine::ProcessTriggersParallel(bool minimal, std::vector<TriggerNode*>& outDeferred)
{
    outDeferred.clear();
    const bool hasExternalEvents = !unhandledExternalEvents.empty();
    const bool shortCircuitExternal = !testMode && !sPlayerbotAIConfig.disableBotOptimizations;

    for (std::list<TriggerNode*>::iterator i = triggers.begin(); i != triggers.end(); i++)
    {
        TriggerNode* node = *i;
        if (!node)
            continue;

        if (minimal && node->getFirstRelevance() < 100)
            continue;

        Trigger* trigger = node->getTrigger();
        if (!trigger)
        {
            try
            {
                trigger = aiObjectContext->GetTrigger(node->getName());
                node->setTrigger(trigger);
            }
            catch (const ai::SenseDeferredException&)
            {
                outDeferred.push_back(node);
                continue;
            }
        }
        if (!trigger)
            continue;

        if (shortCircuitExternal && trigger->IsExternalEventOnly() && !trigger->IsAlreadyTriggered() &&
            (!hasExternalEvents || unhandledExternalEvents.find(trigger->getName()) == unhandledExternalEvents.end()))
            continue;

        if (testMode || trigger->IsAlreadyTriggered() || trigger->needCheck())
        {
            if (!trigger->IsThreadSafeSense())
            {
                outDeferred.push_back(node);
                continue;
            }

            try
            {
                Event event = trigger->Check();

                if (!event)
                    continue;

                NextAction** handlers = node->getHandlers();
                if (MultiplyAndPush(handlers, 0.0f, false, event, "trigger") && trigger->IsExternalEvent())
                    unhandledExternalEvents[trigger->getName()] = trigger;

                LogAction("T:%s - %f", trigger->getName().c_str(), node->getFirstRelevance());
            }
            catch (const ai::SenseDeferredException&)
            {
                outDeferred.push_back(node);
                continue;
            }
        }
    }

    for (std::list<TriggerNode*>::iterator i = triggers.begin(); i != triggers.end(); i++)
    {
        TriggerNode* node = *i;
        if (!node)
            continue;

        // Keep deferred triggers intact until serial Phase B processes them.
        if (!outDeferred.empty() && std::find(outDeferred.begin(), outDeferred.end(), node) != outDeferred.end())
            continue;

        Trigger* trigger = node->getTrigger();
        if (!trigger)
            continue;

        // Deliberately left armed: its event has not reached an action yet.
        if (!unhandledExternalEvents.empty() && unhandledExternalEvents.find(trigger->getName()) != unhandledExternalEvents.end())
            continue;

        if (shortCircuitExternal && trigger->IsExternalEventOnly() && !trigger->IsAlreadyTriggered())
            continue;

        trigger->Reset();
    }
}

bool Engine::ProcessDeferredTriggers(bool minimal, std::vector<TriggerNode*>& deferred)
{
    bool anyPushed = false;
    if (deferred.empty())
        return false;

    for (TriggerNode* node : deferred)
    {
        if (!node)
            continue;

        Trigger* trigger = node->getTrigger();
        bool wasResolved = (trigger != nullptr);
        if (!trigger)
        {
            trigger = aiObjectContext->GetTrigger(node->getName());
            node->setTrigger(trigger);
        }
        if (!trigger)
            continue;

        // Triggers already resolved in Stage A already passed needCheck() & minimal gate.
        // Only unresolved triggers (GetTrigger threw) still need the needCheck() gate.
        if (!wasResolved && !(testMode || trigger->IsAlreadyTriggered() || trigger->needCheck()))
            continue;

        if (minimal && node->getFirstRelevance() < 100)
            continue;

        auto pmo = sPerformanceMonitor.start(PERF_MON_TRIGGER, trigger->getName(), ai);
        Event event = trigger->Check();

#ifdef PLAYERBOT_ELUNA
        if (Eluna* e = ai->GetBot()->GetEluna())
            e->OnTriggerCheck(ai, trigger->getName(), !event ? false : true);
#endif

        if (!event)
            continue;

        if (MultiplyAndPush(node->getHandlers(), 0.0f, false, event, "trigger"))
        {
            anyPushed = true;
            if (trigger->IsExternalEvent())
                unhandledExternalEvents[trigger->getName()] = trigger;
        }

        LogAction("T:%s - %f", trigger->getName().c_str(), node->getFirstRelevance());
    }

    for (TriggerNode* node : deferred)
    {
        if (!node)
            continue;

        Trigger* trigger = node->getTrigger();
        if (!trigger)
            continue;

        if (unhandledExternalEvents.find(trigger->getName()) != unhandledExternalEvents.end())
            continue;

        trigger->Reset();
    }

    deferred.clear();
    return anyPushed;
}

void Engine::PlanNextActionParallel(bool minimal, bool isStunned, PlannedAction& outPlan, MapProf::SenseProfDelta* profDelta)
{
    outPlan.Reset();
    outPlan.wasPlanned = true;
    outPlan.plannedEngine = this;
    outPlan.engineGeneration = resetGeneration;

    LogAction("--- AI Tick ---");

    AiObjectContext::ScopedTickValueCache tickValueCache(aiObjectContext);

    const MapProf::TimePoint engT1 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};
    aiObjectContext->Update();
    const MapProf::TimePoint engT2 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};
    ProcessTriggersParallel(minimal, outPlan.deferredTriggers);
    const MapProf::TimePoint engT3 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};
    if (!minimal)
    {
        try
        {
            PushDefaultActions();
        }
        catch (const ai::SenseDeferredException&)
        {
            outPlan.stoppedEarly = true;
        }
    }
    const MapProf::TimePoint engT4 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};
    if (profDelta)
    {
        profDelta->engCtxUpdateUs += MapProf::ElapsedUs(engT1, engT2);
        profDelta->engTriggersUs += MapProf::ElapsedUs(engT2, engT3);
        profDelta->engPushDefUs += MapProf::ElapsedUs(engT3, engT4);
    }

    uint64_t callUsefulUs = 0;
    uint64_t callMultUs = 0;
    uint64_t callUsefulCalls = 0;

    bool const highFidelityCombat = !minimal && state == BotState::BOT_STATE_COMBAT && ai && ai->IsHighFidelityCombat();
    size_t const maxCandidates = highFidelityCombat ? PlannedAction::kMaxCandidates : 4U;
    outPlan.candidates.reserve(maxCandidates);

    ActionBasket* basket = nullptr;
    int iterations = 0;
    outPlan.initialQueueSize = queue.Size();
    int iterationsPerTick = outPlan.initialQueueSize * (minimal ? (uint32)(sPlayerbotAIConfig.iterationsPerTick / 2) : sPlayerbotAIConfig.iterationsPerTick);

    do
    {
        basket = queue.Peek();
        if (!basket)
            break;

        float relevance = basket->getRelevance();
        const float oldRelevance = relevance;
        if (minimal && relevance < 100.0f)
            break;

        const bool skipPrerequisites = basket->isSkipPrerequisites();
        Event event = basket->getEvent();
        ActionNode* actionNode = queue.Pop(basket);
        if (!actionNode)
            continue;

        Action* action = nullptr;
        try
        {
            action = InitializeAction(actionNode);
        }
        catch (const ai::SenseDeferredException&)
        {
            queue.Push(actionNode, oldRelevance, skipPrerequisites, event);
            outPlan.stoppedEarly = true;
            break;
        }

        if (!action)
        {
            ReleaseExternalEvent(event.getSource());
            LogAction("A:%s - UNKNOWN", actionNode->getName().c_str());
            delete actionNode;
            continue;
        }

        // Unsafe action for parallel sense: return to queue untouched so serial Stage B
        // evaluates it in exact priority order.
        if (!action->IsThreadSafeSense())
        {
            queue.Push(actionNode, oldRelevance, skipPrerequisites, event);
            outPlan.stoppedEarly = true;
            break;
        }

        action->setRelevance(relevance);

        bool isUseful = false;
        bool deferred = false;
        if (!isStunned || action->isUsefulWhenStunned())
        {
            const MapProf::TimePoint tu0 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};
            try
            {
                isUseful = action->isUseful();
            }
            catch (const ai::SenseDeferredException&)
            {
                deferred = true;
            }
            if (profDelta)
            {
                callUsefulUs += MapProf::ElapsedUs(tu0, MapProf::Clock::now());
                ++callUsefulCalls;
            }
        }

        if (deferred)
        {
            queue.Push(actionNode, oldRelevance, skipPrerequisites, event);
            outPlan.stoppedEarly = true;
            break;
        }

        if (isUseful)
        {
            if (std::find(outPlan.modifiedActions.begin(), outPlan.modifiedActions.end(), action) == outPlan.modifiedActions.end())
            {
                const MapProf::TimePoint tm0 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};
                try
                {
                    for (std::list<Multiplier*>::iterator i = multipliers.begin(); i != multipliers.end(); i++)
                    {
                        Multiplier* multiplier = *i;
                        relevance *= multiplier->GetValue(action);

                        action->setRelevance(relevance);
                        if (!relevance)
                        {
                            LogAction("Multiplier %s made action %s useless", multiplier->getName().c_str(), action->getName().c_str());
                            break;
                        }
                    }
                }
                catch (const ai::SenseDeferredException&)
                {
                    deferred = true;
                }
                if (profDelta)
                    callMultUs += MapProf::ElapsedUs(tm0, MapProf::Clock::now());

                if (deferred)
                {
                    action->setRelevance(oldRelevance);
                    queue.Push(actionNode, oldRelevance, skipPrerequisites, event);
                    outPlan.stoppedEarly = true;
                    break;
                }
            }

            if (relevance < oldRelevance)
            {
                ActionBasket* peekAction = queue.Peek();
                if (peekAction && peekAction->getRelevance() > relevance)
                {
                    ReleaseExternalEvent(event.getSource());
                    outPlan.modifiedActions.push_back(action);
                    PushAgain(actionNode, relevance, event);
                    continue;
                }
            }

            if (!skipPrerequisites)
            {
                LogAction("A:%s - PREREQ", action->getName().c_str());
                NextAction** prereqs = nullptr;
                try
                {
                    prereqs = actionNode->getPrerequisites();
                }
                catch (const ai::SenseDeferredException&)
                {
                    deferred = true;
                }
                if (deferred)
                {
                    action->setRelevance(oldRelevance);
                    queue.Push(actionNode, oldRelevance, skipPrerequisites, event);
                    outPlan.stoppedEarly = true;
                    break;
                }

                try
                {
                    if (MultiplyAndPush(prereqs, relevance + 0.02f, false, event, "prereq"))
                    {
                        ReleaseExternalEvent(event.getSource());
                        PushAgain(actionNode, relevance + 0.01f, event);
                        continue;
                    }
                }
                catch (const ai::SenseDeferredException&)
                {
                    action->setRelevance(oldRelevance);
                    queue.Push(actionNode, oldRelevance, skipPrerequisites, event);
                    outPlan.stoppedEarly = true;
                    break;
                }
            }

            // Collect up to top-K (K = 4 normally, 6 in high-fidelity combat) candidates that pass isUseful/multipliers/prereqs.
            // Keep isPossible() (Spell::CheckCast) and ListenAndExecute() strictly serial in Stage B!
            PlannedCandidate candidate;
            candidate.actionNode.reset(actionNode);
            candidate.action = action;
            candidate.event = event;
            candidate.relevance = relevance;
            candidate.skipPrerequisites = true;
            outPlan.candidates.push_back(std::move(candidate));
            outPlan.iterationsUsed = iterations + 1;
            if (outPlan.candidates.size() >= maxCandidates || sPlayerbotAIConfig.disableBotOptimizations)
                break;
            continue;
        }
        else
        {
            ReleaseExternalEvent(event.getSource());
            lastRelevance = relevance;
            LogAction("A:%s - USELESS", action->getName().c_str());
            delete actionNode;
        }
    }
    while (basket && ++iterations <= iterationsPerTick);

    outPlan.iterationsUsed = std::max(outPlan.iterationsUsed, iterations);

    if (profDelta)
    {
        const MapProf::TimePoint engT5 = MapProf::Clock::now();
        const uint64_t loopCall = MapProf::ElapsedUs(engT4, engT5);
        const uint64_t subMeasured = callUsefulUs + callMultUs;
        profDelta->engIsUsefulUs += callUsefulUs;
        profDelta->engMultipliersUs += callMultUs;
        profDelta->engIsUsefulCalls += callUsefulCalls;
        profDelta->engScoringRestUs += (loopCall > subMeasured ? (loopCall - subMeasured) : 0ULL);
    }
}

void Engine::CancelPlannedAction(PlannedAction& plan)
{
    if (plan.hasPlan() && plan.plannedEngine == this && plan.engineGeneration == resetGeneration)
    {
        for (PlannedCandidate const& cand : plan.candidates)
        {
            if (!cand.actionNode)
                continue;
            ActionNode* retry = CreateActionNode(cand.actionNode->getName());
            InitializeAction(retry);
            queue.Push(retry, cand.relevance, true, cand.event);
        }
    }
    plan.Reset();
}

bool Engine::ExecutePlannedAction(PlannedAction& plan, bool minimal, bool isStunned)
{
    // Safety guard: if engine changed or was Reset()/Init()'d since Stage A, discard stale plan
    // (avoiding any dangling TriggerNode* dereference) and fall back cleanly to serial DoNextAction.
    if (!plan.wasPlanned || plan.plannedEngine != this || plan.engineGeneration != resetGeneration)
    {
        plan.Reset();
        return DoNextAction(nullptr, 0, minimal, isStunned);
    }

    MapProf::ContinentStats* const mapProf = MapProf::GetActiveProfiler();
    const bool profActive = (mapProf && mapProf->doNextDepth == 0 && mapProf->execDepth == 0);
    struct DoNextDepthGuard
    {
        MapProf::ContinentStats* prof;
        explicit DoNextDepthGuard(MapProf::ContinentStats* p) : prof(p)
        {
            if (prof)
                ++prof->doNextDepth;
        }
        ~DoNextDepthGuard()
        {
            if (prof)
                --prof->doNextDepth;
        }
    } doNextDepthGuard(mapProf);

    const MapProf::TimePoint engT0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
    if (profActive)
    {
        ++mapProf->doNextCalls;
        if (minimal)
            ++mapProf->doNextMinimalCalls;
    }

    if (sPlayerbotAIConfig.logValuesPerTick)
        LogValues();

    AiObjectContext::ScopedTickValueCache tickValueCache(aiObjectContext);

    bool actionExecuted = false;
    time_t currentTime = time(0);

    uint64_t callDeferredTrigUs = 0;
    uint64_t callUsefulUs = 0;
    uint64_t callMultUs = 0;
    uint64_t callPossUs = 0;
    uint64_t callExecUs = 0;

    // 1. Evaluate any triggers deferred from Stage A serially.
    if (!plan.deferredTriggers.empty())
    {
        const MapProf::TimePoint td0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
        ProcessDeferredTriggers(minimal, plan.deferredTriggers);
        if (profActive)
            callDeferredTrigUs = MapProf::ElapsedUs(td0, MapProf::Clock::now());
    }

    // 2 & 3. Try planned top-K candidates sequentially (isPossible + ListenAndExecute) while
    //        preserving strict priority ordering against any deferred triggers or pushed alternatives.
    Player* const bot = ai ? ai->GetBot() : nullptr;
    CombatChannelBudget budget;
    budget.enabled = !minimal && state == BotState::BOT_STATE_COMBAT && ai && ai->IsHighFidelityCombat();
    uint64_t const startGen = resetGeneration;
    bool stateChangedMidTick = false;
    std::vector<DeferredExternalNode> deferredExternalNodes;

    auto requeueRemainingCandidates = [&](size_t startIdx)
    {
        if (resetGeneration != startGen)
            return;
        for (size_t rem = startIdx; rem < plan.candidates.size(); ++rem)
        {
            PlannedCandidate& remCand = plan.candidates[rem];
            if (!remCand.actionNode || !remCand.action)
                continue;
            ActionNode* retry = CreateActionNode(remCand.actionNode->getName());
            InitializeAction(retry);
            queue.Push(retry, remCand.relevance, true, remCand.event);
            if (std::find(plan.modifiedActions.begin(), plan.modifiedActions.end(), remCand.action) == plan.modifiedActions.end())
                plan.modifiedActions.push_back(remCand.action);
            remCand.actionNode.reset();
            remCand.action = nullptr;
        }
    };

    for (size_t idx = 0; idx < plan.candidates.size(); ++idx)
    {
        if (budget.IsDone() || stateChangedMidTick)
        {
            requeueRemainingCandidates(idx);
            break;
        }

        PlannedCandidate& cand = plan.candidates[idx];
        if (!cand.actionNode || !cand.action)
            continue;

        ActionBasket* topBasket = queue.Peek();
        if ((topBasket && topBasket->getRelevance() > cand.relevance) || (minimal && cand.relevance < 100.0f))
        {
            requeueRemainingCandidates(idx);
            break;
        }

        if (budget.enabled && !budget.CanTryAction(cand.action, bot))
        {
            if (!cand.event.getSource().empty() && unhandledExternalEvents.find(cand.event.getSource()) != unhandledExternalEvents.end())
            {
                ActionNode* retry = CreateActionNode(cand.actionNode->getName());
                InitializeAction(retry);
                deferredExternalNodes.push_back({ retry, cand.relevance, true, cand.event });
            }
            cand.actionNode.reset();
            cand.action = nullptr;
            continue;
        }

        std::shared_ptr<ActionNode> actionNode = std::move(cand.actionNode);
        Action* action = cand.action;
        Event event = cand.event;
        float relevance = cand.relevance;
        cand.action = nullptr;

        ReleaseExternalEvent(event.getSource());
        action->setRelevance(relevance);

        // If an earlier channel action already mutated state this tick (e.g. target switch or movement),
        // re-verify isUseful() so stale Stage A assumptions never fire.
        if (budget.enabled && budget.actionsExecuted > 0)
        {
            bool stillUseful = false;
            if (!isStunned || action->isUsefulWhenStunned())
            {
                const MapProf::TimePoint tu0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
                stillUseful = action->isUseful();
                if (profActive)
                {
                    callUsefulUs += MapProf::ElapsedUs(tu0, MapProf::Clock::now());
                    ++mapProf->engIsUsefulCalls;
                }
            }
            if (!stillUseful)
            {
                LogAction("A:%s - USELESS", action->getName().c_str());
                continue;
            }
        }

        std::string actionName = action->getName();
        if (!event.getSource().empty())
            actionName += " <" + event.getSource() + ">";

        auto pmo1 = sPerformanceMonitor.start(PERF_MON_ACTION, actionName, ai);

        auto pmo3 = sPerformanceMonitor.start(PERF_MON_ACTION, "isPossible", ai);
        const MapProf::TimePoint tp0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
        bool isPossible = action->isPossible();
        if (profActive)
        {
            callPossUs += MapProf::ElapsedUs(tp0, MapProf::Clock::now());
            ++mapProf->engIsPossibleCalls;
        }
        pmo3.reset();

        if (isPossible && relevance)
        {
            auto pmo4 = sPerformanceMonitor.start(PERF_MON_ACTION, "Execute", ai);
            uint32 reactionStart = WorldTimer::getMSTime();
            uint32 const prevDelay = (budget.enabled && budget.actionsExecuted > 0) ? ai->GetAIInternalUpdateDelay() : 0U;
            const MapProf::TimePoint te0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
            if (mapProf)
                ++mapProf->execDepth;
            bool const stepExecuted = ListenAndExecute(action, event);
            if (mapProf)
                --mapProf->execDepth;
            if (profActive)
            {
                callExecUs += MapProf::ElapsedUs(te0, MapProf::Clock::now());
                ++mapProf->engExecCalls;
                if (stepExecuted)
                    ++mapProf->engExecOk;
            }
            uint32 reactionElapsed = WorldTimer::getMSTimeDiff(reactionStart, WorldTimer::getMSTime());
            pmo4.reset();

            if (stepExecuted && sPlayerbotAIConfig.hasLog("bot_reactions.csv") && ai->HasStrategy("debug reactions", BotState::BOT_STATE_NON_COMBAT))
            {
                std::ostringstream out;
                out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
                out << ai->GetBot()->GetName() << ",";
                out << (event.getSource().empty() ? "default" : event.getSource()) << ",";
                out << std::fixed << std::setprecision(2) << relevance << ",";
                out << actionName << ",";
                out << reactionElapsed << ",";
                out << (ai->GetBot()->IsInCombat() ? "combat" : "non-combat") << ",";
                WorldPosition(ai->GetBot()).printWKT(out);

                sPlayerbotAIConfig.logRaw("bot_reactions.csv", out.str());
            }

#ifdef PLAYERBOT_ELUNA
            if (Eluna* e = ai->GetBot()->GetEluna())
                e->OnActionExecute(ai, action->getName(), stepExecuted);
#endif

            if (stepExecuted)
            {
                if (budget.enabled && budget.actionsExecuted > 0 && ai->GetAIInternalUpdateDelay() < prevDelay)
                    ai->SetActionDuration(prevDelay);

                actionExecuted = true;
                if (budget.actionsExecuted == 0)
                    lastRelevance = relevance;
                budget.RecordExecuted(action, bot);

                TrackLoop(action);

                LogAction("A:%s - OK", action->getName().c_str());
                MultiplyAndPush(actionNode->getContinuers(), 0, false, event, "cont");

                if (resetGeneration != startGen || !bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsBeingTeleported() || !ai->IsStateActive(state))
                    stateChangedMidTick = true;

                if (budget.IsDone() || stateChangedMidTick)
                {
                    requeueRemainingCandidates(idx + 1);
                    break;
                }
            }
            else
            {
                LogAction("A:%s - FAILED", action->getName().c_str());
                MultiplyAndPush(actionNode->getAlternatives(), relevance + 0.03f, false, event, "alt");
            }
        }
        else
        {
            if (sPlayerbotAIConfig.CanLogAction(ai, actionNode->getName(), false, ""))
            {
                std::ostringstream out;
                out << "try: ";
                out << action->getName();
                out << " impossible (";

                out << std::fixed << std::setprecision(3);
                out << action->getRelevance() << ")";

                if (!event.getSource().empty())
                    out << " [" << event.getSource() << "]";

                ai->TellPlayerNoFacing(ai->GetMaster() ? ai->GetMaster() : ai->GetBot(), out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

                if (sPlayerbotAIConfig.hasLog("bot_events.csv"))
                    sPlayerbotAIConfig.logEvent(ai, "try", action->getName(), "impossible r=" + std::to_string(action->getRelevance()));
            }
            LogAction("A:%s - IMPOSSIBLE", action->getName().c_str());
            MultiplyAndPush(actionNode->getAlternatives(), relevance + 0.03f, false, event, "alt");
        }
    }

    // 4. If not yet done (plan failed isPossible/Execute, deferred trigger preempted, Stage A stopped early,
    //    or high-fidelity combat still has a free complementary channel), continue the bounded serial queue loop.
    if (!stateChangedMidTick && !budget.IsDone())
    {
        std::vector<Action*>& modifiedActions = plan.modifiedActions;
        int iterations = plan.iterationsUsed;
        const int baseQueueSize = std::max(plan.initialQueueSize, queue.Size());
        const int iterationsPerTick = baseQueueSize * (minimal ? (uint32)(sPlayerbotAIConfig.iterationsPerTick / 2) : sPlayerbotAIConfig.iterationsPerTick);
        int extraSerialScans = 0;

        ActionBasket* basket = nullptr;
        while (iterations <= iterationsPerTick)
        {
            if (budget.IsDone() || stateChangedMidTick)
                break;
            if (budget.enabled && budget.actionsExecuted > 0 && extraSerialScans >= CombatChannelBudget::kMaxExtraSerialScans)
                break;

            basket = queue.Peek();
            if (!basket)
                break;

            float relevance = basket->getRelevance(), oldRelevance = relevance;
            if (minimal && relevance < 100.0f)
                break;

            bool skipPrerequisites = basket->isSkipPrerequisites();
            Event event = basket->getEvent();
            ActionNode* actionNode = queue.Pop(basket);
            Action* action = InitializeAction(actionNode);

            if (budget.enabled && action && !budget.CanTryAction(action, bot))
            {
                if (!event.getSource().empty() && unhandledExternalEvents.find(event.getSource()) != unhandledExternalEvents.end())
                    deferredExternalNodes.push_back({ actionNode, relevance, skipPrerequisites, event });
                else
                    delete actionNode;
                ++iterations;
                if (budget.actionsExecuted > 0)
                    ++extraSerialScans;
                continue;
            }

            ReleaseExternalEvent(event.getSource());
            if (budget.enabled && budget.actionsExecuted > 0)
                ++extraSerialScans;

            std::string actionName = (action ? action->getName() : "unknown");
            if (!event.getSource().empty())
                actionName += " <" + event.getSource() + ">";

            auto pmo1 = sPerformanceMonitor.start(PERF_MON_ACTION, actionName, ai);

            if (action)
                action->setRelevance(relevance);

            if (!action)
            {
                if (sPlayerbotAIConfig.CanLogAction(ai, actionNode->getName(), false, ""))
                {
                    std::ostringstream out;
                    out << "try: ";
                    out << actionNode->getName();
                    out << " unknown (";

                    out << std::fixed << std::setprecision(3);
                    out << relevance << ")";

                    if (!event.getSource().empty())
                        out << " [" << event.getSource() << "]";

                    ai->TellPlayerNoFacing(ai->GetMaster() ? ai->GetMaster() : ai->GetBot(), out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

                    if (sPlayerbotAIConfig.hasLog("bot_events.csv"))
                        sPlayerbotAIConfig.logEvent(ai, "try", actionNode->getName(), "unknown r=" + std::to_string(relevance));
                }
                LogAction("A:%s - UNKNOWN", actionNode->getName().c_str());
            }
            else
            {
                bool isUseful = false;
                if (!isStunned || action->isUsefulWhenStunned())
                {
                    auto pmo2 = sPerformanceMonitor.start(PERF_MON_ACTION, "isUseful", ai);
                    const MapProf::TimePoint tu0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
                    isUseful = action->isUseful();
                    if (profActive)
                    {
                        callUsefulUs += MapProf::ElapsedUs(tu0, MapProf::Clock::now());
                        ++mapProf->engIsUsefulCalls;
                    }
                    pmo2.reset();
                }

                if (isUseful)
                {
                    if (std::find(modifiedActions.begin(), modifiedActions.end(), action) == modifiedActions.end())
                    {
                        const MapProf::TimePoint tm0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
                        for (std::list<Multiplier*>::iterator i = multipliers.begin(); i != multipliers.end(); i++)
                        {
                            Multiplier* multiplier = *i;
                            relevance *= multiplier->GetValue(action);

                            action->setRelevance(relevance);
                            if (!relevance)
                            {
                                LogAction("Multiplier %s made action %s useless", multiplier->getName().c_str(), action->getName().c_str());
                                break;
                            }
                        }
                        if (profActive)
                            callMultUs += MapProf::ElapsedUs(tm0, MapProf::Clock::now());
                    }

                    if (relevance < oldRelevance)
                    {
                        ActionBasket* peekAction = queue.Peek();
                        if (peekAction && peekAction->getRelevance() > relevance)
                        {
                            modifiedActions.push_back(action);
                            PushAgain(actionNode, relevance, event);
                            ++iterations;
                            continue;
                        }
                    }

                    if (!skipPrerequisites)
                    {
                        LogAction("A:%s - PREREQ", action->getName().c_str());
                        if (MultiplyAndPush(actionNode->getPrerequisites(), relevance + 0.02f, false, event, "prereq"))
                        {
                            PushAgain(actionNode, relevance + 0.01f, event);
                            ++iterations;
                            continue;
                        }
                    }

                    auto pmo3 = sPerformanceMonitor.start(PERF_MON_ACTION, "isPossible", ai);
                    const MapProf::TimePoint tp0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
                    bool isPossible = action->isPossible();
                    if (profActive)
                    {
                        callPossUs += MapProf::ElapsedUs(tp0, MapProf::Clock::now());
                        ++mapProf->engIsPossibleCalls;
                    }
                    pmo3.reset();

                    if (isPossible && relevance)
                    {
                        auto pmo4 = sPerformanceMonitor.start(PERF_MON_ACTION, "Execute", ai);
                        uint32 reactionStart = WorldTimer::getMSTime();
                        uint32 const prevDelay = (budget.enabled && budget.actionsExecuted > 0) ? ai->GetAIInternalUpdateDelay() : 0U;
                        const MapProf::TimePoint te0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
                        if (mapProf)
                            ++mapProf->execDepth;
                        bool const stepExecuted = ListenAndExecute(action, event);
                        if (mapProf)
                            --mapProf->execDepth;
                        if (profActive)
                        {
                            callExecUs += MapProf::ElapsedUs(te0, MapProf::Clock::now());
                            ++mapProf->engExecCalls;
                            if (stepExecuted)
                                ++mapProf->engExecOk;
                        }
                        uint32 reactionElapsed = WorldTimer::getMSTimeDiff(reactionStart, WorldTimer::getMSTime());
                        pmo4.reset();

                        if (stepExecuted && sPlayerbotAIConfig.hasLog("bot_reactions.csv") && ai->HasStrategy("debug reactions", BotState::BOT_STATE_NON_COMBAT))
                        {
                            std::ostringstream out;
                            out << sPlayerbotAIConfig.GetTimestampStr() << "+00,";
                            out << ai->GetBot()->GetName() << ",";
                            out << (event.getSource().empty() ? "default" : event.getSource()) << ",";
                            out << std::fixed << std::setprecision(2) << relevance << ",";
                            out << actionName << ",";
                            out << reactionElapsed << ",";
                            out << (ai->GetBot()->IsInCombat() ? "combat" : "non-combat") << ",";
                            WorldPosition(ai->GetBot()).printWKT(out);

                            sPlayerbotAIConfig.logRaw("bot_reactions.csv", out.str());
                        }

#ifdef PLAYERBOT_ELUNA
                        if (Eluna* e = ai->GetBot()->GetEluna())
                            e->OnActionExecute(ai, action->getName(), stepExecuted);
#endif

                        if (stepExecuted)
                        {
                            if (budget.enabled && budget.actionsExecuted > 0 && ai->GetAIInternalUpdateDelay() < prevDelay)
                                ai->SetActionDuration(prevDelay);

                            actionExecuted = true;
                            if (budget.actionsExecuted == 0)
                                lastRelevance = relevance;
                            budget.RecordExecuted(action, bot);

                            TrackLoop(action);

                            LogAction("A:%s - OK", action->getName().c_str());
                            MultiplyAndPush(actionNode->getContinuers(), 0, false, event, "cont");
                            delete actionNode;
                            ++iterations;

                            if (resetGeneration != startGen || !bot || !bot->IsInWorld() || !bot->IsAlive() || bot->IsBeingTeleported() || !ai->IsStateActive(state))
                                stateChangedMidTick = true;

                            if (budget.IsDone() || stateChangedMidTick)
                                break;
                            continue;
                        }
                        else
                        {
                            LogAction("A:%s - FAILED", action->getName().c_str());
                            MultiplyAndPush(actionNode->getAlternatives(), relevance + 0.03f, false, event, "alt");
                        }
                    }
                    else
                    {
                        if (sPlayerbotAIConfig.CanLogAction(ai, actionNode->getName(), false, ""))
                        {
                            std::ostringstream out;
                            out << "try: ";
                            out << action->getName();
                            out << " impossible (";

                            out << std::fixed << std::setprecision(3);
                            out << action->getRelevance() << ")";

                            if (!event.getSource().empty())
                                out << " [" << event.getSource() << "]";

                            ai->TellPlayerNoFacing(ai->GetMaster() ? ai->GetMaster() : ai->GetBot(), out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

                            if (sPlayerbotAIConfig.hasLog("bot_events.csv"))
                                sPlayerbotAIConfig.logEvent(ai, "try", action->getName(), "impossible r=" + std::to_string(action->getRelevance()));
                        }
                        LogAction("A:%s - IMPOSSIBLE", action->getName().c_str());
                        MultiplyAndPush(actionNode->getAlternatives(), relevance + 0.03f, false, event, "alt");
                    }
                }
                else
                {
                    if (sPlayerbotAIConfig.CanLogAction(ai, actionNode->getName(), false, ""))
                    {
                        std::ostringstream out;
                        out << "try: ";
                        out << action->getName();
                        out << " useless (";

                        out << std::fixed << std::setprecision(3);
                        out << action->getRelevance() << ")";

                        if (!event.getSource().empty())
                            out << " [" << event.getSource() << "]";

                        ai->TellPlayerNoFacing(ai->GetMaster() ? ai->GetMaster() : ai->GetBot(), out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

                        if (sPlayerbotAIConfig.hasLog("bot_events.csv"))
                            sPlayerbotAIConfig.logEvent(ai, "try", action->getName(), "useless r=" + std::to_string(action->getRelevance()));
                    }
                    lastRelevance = relevance;
                    LogAction("A:%s - USELESS", action->getName().c_str());
                }
            }
            delete actionNode;
            ++iterations;
        }
    }

    for (DeferredExternalNode const& d : deferredExternalNodes)
    {
        if (resetGeneration == startGen)
            queue.Push(d.node, d.relevance, d.skipPrerequisites, d.event);
        else
            delete d.node;
    }

    if (time(0) - currentTime > 1)
    {
        LogAction("too long execution");
    }

    if (!actionExecuted)
        LogAction("no actions executed");

    queue.RemoveExpired();
    plan.Reset();

    if (profActive)
    {
        const MapProf::TimePoint engT5 = MapProf::Clock::now();
        const uint64_t totalCall = MapProf::ElapsedUs(engT0, engT5);
        const uint64_t subMeasured = callDeferredTrigUs + callUsefulUs + callMultUs + callPossUs + callExecUs;
        mapProf->engTotalUs += totalCall;
        mapProf->engTriggersUs += callDeferredTrigUs;
        mapProf->engIsUsefulUs += callUsefulUs;
        mapProf->engMultipliersUs += callMultUs;
        mapProf->engIsPossibleUs += callPossUs;
        mapProf->engExecuteUs += callExecUs;
        mapProf->engScoringRestUs += (totalCall > subMeasured ? (totalCall - subMeasured) : 0ULL);
    }
    return actionExecuted;
}

void Engine::PushDefaultActions()
{
    for (std::map<std::string, Strategy*>::iterator i = strategies.begin(); i != strategies.end(); i++)
    {
        Strategy* strategy = i->second;
        MultiplyAndPush(strategy->getDefaultActions(state), 0.0f, false, Event(), "default");
    }
}

std::string Engine::ListStrategies()
{   
    std::string s;
    if (strategies.empty())
        return s;

    for (std::map<std::string, Strategy*>::iterator i = strategies.begin(); i != strategies.end(); i++)
    {
        s.append(i->first);
        s.append(", ");
    }
    return s.substr(0, s.length() - 2);
}

std::list<std::string_view> Engine::GetStrategies()
{
    std::list<std::string_view> result;
    for (const auto& strategy : strategies)
    {
        result.push_back(strategy.first);
    }
    return result;
}

void Engine::PushAgain(ActionNode* actionNode, float relevance, const Event& event)
{
    ActionNode* retry = CreateActionNode(actionNode->getName());
    InitializeAction(retry);
    LogAction("PUSH:%s - %f (%s)", retry->getName().c_str(), relevance, "again");
    queue.Push(retry, relevance, true, event);
    delete actionNode;
}

bool Engine::ContainsStrategy(StrategyType type)
{
	for (std::map<std::string, Strategy*>::iterator i = strategies.begin(); i != strategies.end(); i++)
	{
		Strategy* strategy = i->second;
		if (strategy->GetType() & type)
			return true;
	}
	return false;
}

Action* Engine::InitializeAction(ActionNode* actionNode)
{
    Action* action = actionNode->getAction();
    if (!action)
    {
        action = aiObjectContext->GetAction(actionNode->getName());
        actionNode->setAction(action);
    }

    if (action)
    {
        action->SetReaction(false);
    }

    return action;
}

bool Engine::ListenAndExecute(Action* action, Event& event)
{
    AiObjectContext::ScopedPauseTickValueCache pauseValueCache(aiObjectContext);

    bool actionExecuted = false;
    Action* prevExecutedAction = lastExecutedAction;
    if (actionExecutionListeners.Before(action, event))
    {
        ai->SetLastEvent(event);
        actionExecuted = actionExecutionListeners.AllowExecution(action, event) ? action->Execute(event) : true;
        if (actionExecuted)
        {
            ai->SetActionDuration(action);
            lastExecutedAction = action;
        }
    }

    std::string lastActionName = prevExecutedAction ? prevExecutedAction->getName() : "";
    if (sPlayerbotAIConfig.CanLogAction(ai, action->getName(), true, lastActionName))
    {
        std::ostringstream out;
        out << "do: ";
        out << action->getName();
        if (actionExecuted)
            out << " 1 (";
        else
            out << " 0 (";

        out << std::fixed << std::setprecision(2);
        out << action->getRelevance() << ")";

        if(!event.getSource().empty())
            out << " [" << event.getSource() << "]";

        if (actionExecuted)
        {
            const uint32 actionDuration = action->GetDuration();
            if (actionDuration > 0)
            {
                out << " (duration: " << ((float)actionDuration / static_cast<float>(IN_MILLISECONDS)) << "s)";
            }
        }

        ai->TellPlayerNoFacing(ai->GetMaster() ? ai->GetMaster() : ai->GetBot(), out, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, false);

        if (sPlayerbotAIConfig.hasLog("bot_events.csv"))
        {
            std::ostringstream info;
            info << "r=" << std::fixed << std::setprecision(2) << action->getRelevance();
            if (!event.getSource().empty())
                info << " [" << event.getSource() << "]";
            const uint32 actionDuration = action->GetDuration();
            if (actionDuration > 0)
                info << " dur=" << ((float)actionDuration / static_cast<float>(IN_MILLISECONDS)) << "s";
            if (!actionExecuted)
                info << " (not executed)";

            sPlayerbotAIConfig.logEvent(ai, "do", action->getName(), info.str());
        }
    }

    if (ai->HasStrategy("debug threat", BotState::BOT_STATE_NON_COMBAT))
    {
        std::ostringstream out;
        AiObjectContext* context = ai->GetAiObjectContext();

        float deltaThreat = LOG_AI_VALUE(float, "my threat::current target")->GetDelta(5.0f);

        float currentThreat = AI_VALUE2(float, "my threat", "current target");
        float tankThreat = AI_VALUE2(float, "tank threat", "current target");
        float relThreat = AI_VALUE2(uint8, "threat", "current target");

        out << "threat: " << int32(currentThreat)<< "+" << int32(deltaThreat) << " / " << int32(tankThreat) << " ||| " << relThreat;

        ai->TellPlayerNoFacing(ai->GetMaster() ? ai->GetMaster() : ai->GetBot(), out);
    }

    actionExecuted = actionExecutionListeners.OverrideResult(action, actionExecuted, event);
    actionExecutionListeners.After(action, actionExecuted, event);
    return actionExecuted;
}

void Engine::LogAction(const char* format, ...)
{
    const bool detailLog = !testMode && sLog.HasLogLevelOrHigher(LOG_LVL_DETAIL);
    const bool debugStrat = ai && ai->IsDebugActionLoggingEnabled();
    if (!testMode && !detailLog && !debugStrat)
        return;

    char buf[1024];

    va_list ap;
    va_start(ap, format);
    vsnprintf(buf, sizeof(buf), format, ap);
    va_end(ap);
    lastAction += "|";
    lastAction += buf;
    if (lastAction.size() > 512)
    {
        lastAction = lastAction.substr(512);
        size_t pos = lastAction.find("|");
        lastAction = (pos == std::string::npos ? "" : lastAction.substr(pos));
    }

    if (testMode && !ai::IsInParallelBotSense())
    {
        FILE* file = fopen("test.log", "a");
        if (file)
        {
            fprintf(file, "%s\n", buf);
            fclose(file);
        }
    }
    else if (detailLog)
    {
        Player* bot = ai->GetBot();
        if (sPlayerbotAIConfig.logInGroupOnly && !bot->GetGroup())
            return;

        sLog.outDetail( "%s %s", bot->GetName(), buf);
    }
}

void Engine::ChangeStrategy(const std::string& names)
{
    std::vector<std::string> splitted = split(names, ',');
    if (splitted.empty())
        return;

    const bool prevInitMode = initMode;
    initMode = true;
    bool touched = false;
    for (std::vector<std::string>::iterator i = splitted.begin(); i != splitted.end(); i++)
    {
        if (i->empty())
            continue;

        const char* name = i->c_str();
        switch (name[0])
        {
            case '+':
            {
                addStrategy(name+1);
                touched = true;
                break;
            }
            case '-':
            {
                if (removeStrategy(name+1, false))
                    touched = true;
                break;
            }
            case '~':
            {
                toggleStrategy(name+1);
                touched = true;
                break;
            }
        }
    }
    initMode = prevInitMode;
    if (!initMode && touched)
        Init();
}

void Engine::PrintStrategies(Player* requester, const std::string& engineType)
{
    std::string engineStrategies = engineType;
    engineStrategies.append(" Strategies: ");
    engineStrategies.append(ListStrategies());
    ai->TellPlayer(requester, engineStrategies, PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, true, true);
}

void Engine::LogValues()
{
    if (testMode)
        return;

    Player* bot = ai->GetBot();
    if (sPlayerbotAIConfig.logInGroupOnly && !bot->GetGroup())
        return;

    std::string text = ai->GetAiObjectContext()->FormatValues();
    sLog.outDebug( "Values for %s: %s", bot->GetName(), text.c_str());
}
void Engine::TrackLoop(Action* action)
{
    Player* bot = ai->GetBot();
    if (!bot || !action)
        return;

    AiObjectContext* context = aiObjectContext;
    WorldPosition pos(bot);

    if (!action->IsMovement() || action->getName() != lastLoopAction || !pos.isFinite())
    {
        lastLoopAction = action->getName();
        lastLoopStart = time(0);
        lastLoopMap = pos.mapid;
        lastLoopX = pos.coord_x;
        lastLoopY = pos.coord_y;
        lastLoopHealth = bot->GetHealth();
        lastLoopTarget = AI_VALUE(ObjectGuid, "current target");
        Unit* startTarget = ai->GetUnit(lastLoopTarget);
        lastLoopTargetHealth = startTarget ? startTarget->GetHealth() : 0;
        loopStartTarget = lastLoopTarget;
        loopStartTargetHealth = lastLoopTargetHealth;
        SET_AI_VALUE(int, "movement loop age", 0);
        return;
    }

    float moved = lastLoopMap == pos.mapid
        ? sqrt((pos.coord_x - lastLoopX) * (pos.coord_x - lastLoopX) + (pos.coord_y - lastLoopY) * (pos.coord_y - lastLoopY))
        : 1000000.0f;

    ObjectGuid currentTargetGuid = AI_VALUE(ObjectGuid, "current target");
    Unit* currentTarget = ai->GetUnit(currentTargetGuid);
    uint32 currentTargetHealth = currentTarget ? currentTarget->GetHealth() : 0;
    bool targetDamaged = currentTargetGuid && currentTargetGuid == lastLoopTarget && currentTargetHealth < lastLoopTargetHealth;
    bool loopTargetDamaged = currentTargetGuid && currentTargetGuid == loopStartTarget && currentTargetHealth < loopStartTargetHealth;
    bool hasLife = moved > 5.0f || (bot->IsInCombat() && (bot->GetHealth() != lastLoopHealth || targetDamaged || loopTargetDamaged));

    if (hasLife)
    {
        lastLoopStart = time(0);
        lastLoopMap = pos.mapid;
        lastLoopX = pos.coord_x;
        lastLoopY = pos.coord_y;
        lastLoopHealth = bot->GetHealth();
        lastLoopTarget = currentTargetGuid;
        lastLoopTargetHealth = currentTargetHealth;
        loopStartTarget = currentTargetGuid;
        loopStartTargetHealth = currentTargetHealth;
        SET_AI_VALUE(int, "movement loop age", 0);
        return;
    }

    lastLoopTarget = currentTargetGuid;
    lastLoopTargetHealth = currentTargetHealth;

    int age = int(time(0) - lastLoopStart);
    SET_AI_VALUE(int, "movement loop age", age);

    if (age >= int(sPlayerbotAIConfig.motionlessGiveUpSec))
        lastLoopStart = time(0);
}
