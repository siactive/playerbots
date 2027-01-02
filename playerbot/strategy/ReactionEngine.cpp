
#include "playerbot/playerbot.h"

#include "ReactionEngine.h"
#include "Maps/BotSenseState.h"
#include "playerbot/MapTickProfiler.h"
#include <algorithm>
#include <iomanip>

using namespace ai;

void Reaction::SetAction(Action* inAction)
{
    if (inAction)
    {
        SetDuration(inAction->GetDuration());
        action = inAction;
    }
}

bool Reaction::Update(uint32 elapsed)
{
    // Update remaining duration
    duration = duration > elapsed ? duration - elapsed : 0;

    // TO DO: Check if the reaction got interrupted (stun, knockback, ...)
    // ...

    // Return true when the reaction has finished
    return !IsActive();
}

ReactionEngine::ReactionEngine(PlayerbotAI* ai, AiObjectContext* factory, BotState engineState) 
: Engine(ai, factory, engineState)
, aiReactionUpdateDelay(0U)
{
    
}

bool ReactionEngine::FindReaction(bool isStunned, bool minimal)
{
    // Don't find a new reaction if the previous reaction is still running
    if(!IsReacting())
    {
        const bool effectiveMinimal = sPlayerbotAIConfig.disableBotOptimizations ? false : minimal;
        MapProf::ContinentStats* const mapProf = MapProf::GetActiveProfiler();
        const bool profActive = (mapProf && mapProf->execDepth == 0);
        const MapProf::TimePoint rt0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};

        aiObjectContext->Update();

        ai->HandleCommands();

        AiObjectContext::ScopedTickValueCache tickValueCache(aiObjectContext);

        // This will populate the queue to be processed with the reactions that can be triggered
        const MapProf::TimePoint rt1 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
        ProcessTriggers(effectiveMinimal);
        const MapProf::TimePoint rt2 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};

        ActionBasket* reactionItem = NULL;

        // Look for the best reaction (if any available)
        int iterations = 0;
        int iterationsPerTick = queue.Size() * (effectiveMinimal ? (uint32)(sPlayerbotAIConfig.iterationsPerTick / 2) : sPlayerbotAIConfig.iterationsPerTick);
        do 
        {
            // Get the best reaction in the queue (sorted by relevance)
            reactionItem = queue.Peek();
            if (reactionItem)
            {
                const bool skipReactionPrerequisites = reactionItem->isSkipPrerequisites();
                float reactionRelevance = reactionItem->getRelevance();
                if (effectiveMinimal && reactionRelevance < 100.0f)
                    break;
                const Event& reactionEvent = reactionItem->getEvent();

                // Extract the reaction from the queue (removed)
                ActionNode* reactionNode = queue.Pop(reactionItem);

                // Pairs with Engine::ProcessTriggers(): a reaction that consumed an external packet
                // event must hand its trigger back, or the armed trigger would suppress every later
                // packet of the same opcode (there is no other release path on this engine).
                ReleaseExternalEvent(reactionEvent.getSource());
                if (reactionNode)
                {
                    Action* reaction = InitializeAction(reactionNode);
                    if (reaction)
                    {
                        // Update the reaction relevance
                        reaction->setRelevance(reactionRelevance);

                        // Check if the reaction is useful
                        if (reaction->isUseful() && (!isStunned || reaction->isUsefulWhenStunned()))
                        {
                            // Process the multipliers
                            for (std::list<Multiplier*>::iterator i = multipliers.begin(); i != multipliers.end(); i++)
                            {
                                reactionRelevance *= (*i)->GetValue(reaction);
                                reaction->setRelevance(reactionRelevance);
                                if (reactionRelevance <= 0.0f)
                                {
                                    // Multiplier made reaction useless
                                    break;
                                }
                            }

                            // Process prerequisites
                            if (!skipReactionPrerequisites)
                            {
                                // Add the prerequisites to the queue with a slight higher relevance than this action to be processed in the next iteration
                                if (MultiplyAndPush(reactionNode->getPrerequisites(), reactionRelevance + 0.02, false, reactionEvent, "prereq"))
                                {
                                    // Add this reaction to the queue again to be processed after the prerequisite
                                    PushAgain(reactionNode, reactionRelevance + 0.01, reactionEvent);
                                    continue;
                                }
                            }

                            // Check if the reaction is possible
                            if ((reactionRelevance > 0.0f) && reaction->isPossible())
                            {
                                // Reaction found
                                incomingReaction.SetAction(reaction);
                                incomingReaction.SetEvent(reactionEvent);
                                delete reactionNode;
                                break;
                            }
                            else
                            {
                                // Add the alternative reactions to the queue
                                MultiplyAndPush(reactionNode->getAlternatives(), reactionRelevance + 0.03, false, reactionEvent, "alt");
                            }
                        }
                    }

                    // Delete the reaction node
                    delete reactionNode;
                }
            }
        }
        while (reactionItem && ++iterations <= iterationsPerTick);

        // Remove the expired reactions
        queue.RemoveExpired();

        if (profActive)
        {
            const MapProf::TimePoint rt3 = MapProf::Clock::now();
            ++mapProf->reactFindCalls;
            mapProf->reactTriggersUs += MapProf::ElapsedUs(rt1, rt2);
            mapProf->reactScoringUs += MapProf::ElapsedUs(rt0, rt1) + MapProf::ElapsedUs(rt2, rt3);
        }

        return incomingReaction.IsValid();
    }

    return false;
}

bool ReactionEngine::StartReaction()
{
    bool reactionExecuted = false;
    if (incomingReaction.IsValid())
    {
        // Interrupt prior cast / movement BEFORE starting the new reaction so the reaction's own
        // cast or movement is never cancelled when executing on the same tick (1-tick latency).
        if (incomingReaction.ShouldInterruptCast())
            ai->InterruptSpell();
        if (incomingReaction.ShouldInterruptMovement())
            ai->StopMoving();

        MapProf::ContinentStats* const mapProf = MapProf::GetActiveProfiler();
        const bool profActive = (mapProf && mapProf->execDepth == 0);
        const MapProf::TimePoint rt0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
        if (mapProf)
            ++mapProf->execDepth;

        // Execute the incoming reaction
        reactionExecuted = ListenAndExecute(incomingReaction.GetAction(), incomingReaction.GetEvent());
        if (mapProf)
            --mapProf->execDepth;
        if (profActive)
        {
            ++mapProf->reactStartCalls;
            ++mapProf->reactExecCalls;
            if (reactionExecuted)
                ++mapProf->reactExecOk;
            mapProf->reactExecuteUs += MapProf::ElapsedUs(rt0, MapProf::Clock::now());
        }
        if (reactionExecuted)
        {
            // Move the incoming reaction to the ongoing reaction
            ongoingReaction = incomingReaction;
        }

        // Remove the incoming reaction
        incomingReaction.Reset();
    }

    return reactionExecuted;
}

void ReactionEngine::StopReaction()
{
    ongoingReaction.Reset();
    aiReactionUpdateDelay = 0U;

    // TO DO: Interrupt if the action is still running
    // ...
}

bool ReactionEngine::Update(uint32 elapsed, bool minimal, bool isStunned, bool& reactionFound)
{
    aiReactionUpdateDelay = aiReactionUpdateDelay > elapsed ? aiReactionUpdateDelay - elapsed : 0U;

    reactionFound = false;
    bool reactionFinished = false;

    // Can update reaction?
    if (CanUpdateAIReaction())
    {
        if (IsReacting())
        {
            if (ongoingReaction.Update(elapsed))
            {
                StopReaction();
                reactionFinished = true;
            }
        }
        else
            reactionFinished = true;

        if(reactionFinished)
        {
            if (HasIncomingReaction())
            {
                // Start the incoming reaction
                StartReaction();
            }
            else
            {
                // Look for an available reaction and start it immediately on the same tick (1-tick latency)
                if (FindReaction(isStunned, minimal))
                {
                    reactionFound = true;
                    StartReaction();
                }
            }
        }

        // Only add a reaction update delay if no reaction is pending or currently running
        if (!HasIncomingReaction() && !IsReacting())
        {
            FinalizeNoReactionDelay(minimal);
        }
    }

    // Return true if a reaction ran, is pending, or is currently running
    return reactionFound || HasIncomingReaction() || IsReacting();
}

void ReactionEngine::FinalizeNoReactionDelay(bool minimal)
{
    if (!HasIncomingReaction() && !IsReacting())
    {
        if (aiReactionUpdateDelay < sPlayerbotAIConfig.reactDelay)
            aiReactionUpdateDelay = minimal ? sPlayerbotAIConfig.reactDelay * 10 : sPlayerbotAIConfig.reactDelay;
    }
}

bool ReactionEngine::UpdatePreSense(uint32 elapsed, bool minimal, bool& outNeedFind)
{
    outNeedFind = false;
    aiReactionUpdateDelay = aiReactionUpdateDelay > elapsed ? aiReactionUpdateDelay - elapsed : 0U;

    bool reactionFinished = false;

    if (CanUpdateAIReaction())
    {
        if (IsReacting())
        {
            if (ongoingReaction.Update(elapsed))
            {
                StopReaction();
                reactionFinished = true;
            }
        }
        else
            reactionFinished = true;

        if (reactionFinished)
        {
            if (HasIncomingReaction())
            {
                // Start the incoming reaction serially (may call ChangeEngine).
                StartReaction();
            }
            else
            {
                // Drain chat commands serially before parallel Stage A trigger evaluation.
                ai->HandleCommands();
                parallelMinimal = sPlayerbotAIConfig.disableBotOptimizations ? false : minimal;
                outNeedFind = true;
                return false;
            }
        }

        FinalizeNoReactionDelay(minimal);
    }

    return HasIncomingReaction() || IsReacting();
}

void ReactionEngine::FindReactionParallel(bool isStunned, std::vector<TriggerNode*>& outDeferred, bool& outFound, MapProf::SenseProfDelta* profDelta)
{
    outFound = false;
    outDeferred.clear();
    parallelReactionPlan.Reset();
    parallelSenseGeneration = resetGeneration;
    parallelInitialQueueSize = 0;
    parallelIterationsUsed = 0;
    parallelReactionPlanned = false;

    if (IsReacting())
        return;

    parallelReactionPlanned = true;

    const bool effectiveMinimal = sPlayerbotAIConfig.disableBotOptimizations ? false : parallelMinimal;

    const MapProf::TimePoint rt0 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};

    AiObjectContext::ScopedTickValueCache tickValueCache(aiObjectContext);

    aiObjectContext->Update();

    // Note: ai->HandleCommands() already ran serially in UpdatePreSense.
    const MapProf::TimePoint rt1 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};
    ProcessTriggersParallel(effectiveMinimal, outDeferred);
    const MapProf::TimePoint rt2 = profDelta ? MapProf::Clock::now() : MapProf::TimePoint{};

    ActionBasket* reactionItem = nullptr;

    int iterations = 0;
    parallelInitialQueueSize = queue.Size();
    int iterationsPerTick = parallelInitialQueueSize * (effectiveMinimal ? (uint32)(sPlayerbotAIConfig.iterationsPerTick / 2) : sPlayerbotAIConfig.iterationsPerTick);

    do
    {
        reactionItem = queue.Peek();
        if (!reactionItem)
            break;

        const bool skipReactionPrerequisites = reactionItem->isSkipPrerequisites();
        float reactionRelevance = reactionItem->getRelevance();
        if (effectiveMinimal && reactionRelevance < 100.0f)
            break;
        const float origRelevance = reactionRelevance;
        Event reactionEvent = reactionItem->getEvent();

        ActionNode* reactionNode = queue.Pop(reactionItem);
        if (!reactionNode)
            continue;

        Action* reaction = nullptr;
        try
        {
            reaction = InitializeAction(reactionNode);
        }
        catch (const ai::SenseDeferredException&)
        {
            queue.Push(reactionNode, origRelevance, skipReactionPrerequisites, reactionEvent);
            break;
        }

        if (!reaction)
        {
            ReleaseExternalEvent(reactionEvent.getSource());
            delete reactionNode;
            continue;
        }

        // Unsafe action for parallel sense: push back untouched so Stage B evaluates in order.
        if (!reaction->IsThreadSafeSense())
        {
            queue.Push(reactionNode, origRelevance, skipReactionPrerequisites, reactionEvent);
            break;
        }

        reaction->setRelevance(reactionRelevance);

        bool isUseful = false;
        bool deferred = false;
        if (!isStunned || reaction->isUsefulWhenStunned())
        {
            try
            {
                isUseful = reaction->isUseful();
            }
            catch (const ai::SenseDeferredException&)
            {
                deferred = true;
            }
        }

        if (deferred)
        {
            queue.Push(reactionNode, origRelevance, skipReactionPrerequisites, reactionEvent);
            break;
        }

        if (isUseful)
        {
            try
            {
                for (std::list<Multiplier*>::iterator i = multipliers.begin(); i != multipliers.end(); i++)
                {
                    reactionRelevance *= (*i)->GetValue(reaction);
                    reaction->setRelevance(reactionRelevance);
                    if (reactionRelevance <= 0.0f)
                        break;
                }
            }
            catch (const ai::SenseDeferredException&)
            {
                deferred = true;
            }

            if (deferred)
            {
                reaction->setRelevance(origRelevance);
                queue.Push(reactionNode, origRelevance, skipReactionPrerequisites, reactionEvent);
                break;
            }

            if (!skipReactionPrerequisites)
            {
                NextAction** prereqs = nullptr;
                try
                {
                    prereqs = reactionNode->getPrerequisites();
                }
                catch (const ai::SenseDeferredException&)
                {
                    deferred = true;
                }
                if (deferred)
                {
                    reaction->setRelevance(origRelevance);
                    queue.Push(reactionNode, origRelevance, skipReactionPrerequisites, reactionEvent);
                    break;
                }

                try
                {
                    if (MultiplyAndPush(prereqs, reactionRelevance + 0.02f, false, reactionEvent, "prereq"))
                    {
                        ReleaseExternalEvent(reactionEvent.getSource());
                        PushAgain(reactionNode, reactionRelevance + 0.01f, reactionEvent);
                        continue;
                    }
                }
                catch (const ai::SenseDeferredException&)
                {
                    reaction->setRelevance(origRelevance);
                    queue.Push(reactionNode, origRelevance, skipReactionPrerequisites, reactionEvent);
                    break;
                }
            }

            if (reactionRelevance > 0.0f)
            {
                // Defer isPossible() to serial ApplyReactionSense!
                PlannedCandidate candidate;
                candidate.actionNode.reset(reactionNode);
                candidate.action = reaction;
                candidate.event = reactionEvent;
                candidate.relevance = reactionRelevance;
                candidate.skipPrerequisites = true;
                parallelReactionPlan.candidates.push_back(std::move(candidate));
                parallelIterationsUsed = iterations + 1;
                outFound = true;
                break;
            }
            else
            {
                ReleaseExternalEvent(reactionEvent.getSource());
                try
                {
                    MultiplyAndPush(reactionNode->getAlternatives(), reactionRelevance + 0.03f, false, reactionEvent, "alt");
                }
                catch (const ai::SenseDeferredException&)
                {
                    delete reactionNode;
                    break;
                }
            }
        }
        else
        {
            ReleaseExternalEvent(reactionEvent.getSource());
        }

        delete reactionNode;
    }
    while (reactionItem && ++iterations <= iterationsPerTick);

    if (!outFound)
        parallelIterationsUsed = iterations;

    if (profDelta)
    {
        const MapProf::TimePoint rt3 = MapProf::Clock::now();
        ++profDelta->reactFindCalls;
        profDelta->reactTriggersUs += MapProf::ElapsedUs(rt1, rt2);
        profDelta->reactScoringUs += MapProf::ElapsedUs(rt0, rt1) + MapProf::ElapsedUs(rt2, rt3);
    }
}

bool ReactionEngine::ApplyReactionSense(bool minimal, bool isStunned, std::vector<TriggerNode*>& deferred, bool parallelFound, bool& outReactionFound)
{
    outReactionFound = false;
    const bool effectiveMinimal = sPlayerbotAIConfig.disableBotOptimizations ? false : minimal;

    if (IsReacting())
    {
        parallelReactionPlan.Reset();
        deferred.clear();
        parallelReactionPlanned = false;
        parallelMinimal = false;
        return true;
    }

    // Safety fallback if ReactionEngine was Reset()/Init()'d between Stage A and Stage B.
    if (!parallelReactionPlanned || parallelSenseGeneration != resetGeneration)
    {
        parallelReactionPlan.Reset();
        deferred.clear();
        parallelReactionPlanned = false;
        parallelMinimal = false;
        if (FindReaction(isStunned, effectiveMinimal))
        {
            outReactionFound = true;
            StartReaction();
        }
        FinalizeNoReactionDelay(minimal);
        return outReactionFound || HasIncomingReaction() || IsReacting();
    }

    MapProf::ContinentStats* const mapProf = MapProf::GetActiveProfiler();
    const bool profActive = (mapProf && mapProf->execDepth == 0);
    const MapProf::TimePoint rt0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};

    AiObjectContext::ScopedTickValueCache tickValueCache(aiObjectContext);

    uint64_t deferredTrigUs = 0;
    if (!deferred.empty())
    {
        const MapProf::TimePoint td0 = profActive ? MapProf::Clock::now() : MapProf::TimePoint{};
        ProcessDeferredTriggers(effectiveMinimal, deferred);
        if (profActive)
            deferredTrigUs = MapProf::ElapsedUs(td0, MapProf::Clock::now());
    }

    // Check planned candidate from Stage A against any higher-priority deferred trigger.
    if (parallelFound && parallelReactionPlan.hasPlan())
    {
        PlannedCandidate& cand = parallelReactionPlan.candidates.front();
        ActionBasket* topBasket = queue.Peek();
        if ((topBasket && topBasket->getRelevance() > cand.relevance) || (effectiveMinimal && cand.relevance < 100.0f))
        {
            ActionNode* retry = CreateActionNode(cand.actionNode->getName());
            InitializeAction(retry);
            queue.Push(retry, cand.relevance, true, cand.event);
            parallelReactionPlan.Reset();
        }
        else
        {
            std::shared_ptr<ActionNode> reactionNode = std::move(cand.actionNode);
            Action* reaction = cand.action;
            Event reactionEvent = cand.event;
            float reactionRelevance = cand.relevance;
            parallelReactionPlan.Reset();

            ReleaseExternalEvent(reactionEvent.getSource());
            reaction->setRelevance(reactionRelevance);

            if ((reactionRelevance > 0.0f) && reaction->isPossible())
            {
                incomingReaction.SetAction(reaction);
                incomingReaction.SetEvent(reactionEvent);
            }
            else
            {
                MultiplyAndPush(reactionNode->getAlternatives(), reactionRelevance + 0.03f, false, reactionEvent, "alt");
            }
        }
    }

    // Continue serial reaction queue loop if no reaction accepted yet.
    if (!incomingReaction.IsValid())
    {
        int iterations = parallelIterationsUsed;
        const int baseQueueSize = std::max(parallelInitialQueueSize, queue.Size());
        const int iterationsPerTick = baseQueueSize * (effectiveMinimal ? (uint32)(sPlayerbotAIConfig.iterationsPerTick / 2) : sPlayerbotAIConfig.iterationsPerTick);

        ActionBasket* reactionItem = nullptr;
        while (iterations <= iterationsPerTick)
        {
            reactionItem = queue.Peek();
            if (!reactionItem)
                break;

            const bool skipReactionPrerequisites = reactionItem->isSkipPrerequisites();
            float reactionRelevance = reactionItem->getRelevance();
            if (effectiveMinimal && reactionRelevance < 100.0f)
                break;
            Event reactionEvent = reactionItem->getEvent();

            ActionNode* reactionNode = queue.Pop(reactionItem);
            ReleaseExternalEvent(reactionEvent.getSource());
            if (reactionNode)
            {
                Action* reaction = InitializeAction(reactionNode);
                if (reaction)
                {
                    reaction->setRelevance(reactionRelevance);

                    if ((!isStunned || reaction->isUsefulWhenStunned()) && reaction->isUseful())
                    {
                        for (std::list<Multiplier*>::iterator i = multipliers.begin(); i != multipliers.end(); i++)
                        {
                            reactionRelevance *= (*i)->GetValue(reaction);
                            reaction->setRelevance(reactionRelevance);
                            if (reactionRelevance <= 0.0f)
                                break;
                        }

                        if (!skipReactionPrerequisites)
                        {
                            if (MultiplyAndPush(reactionNode->getPrerequisites(), reactionRelevance + 0.02f, false, reactionEvent, "prereq"))
                            {
                                PushAgain(reactionNode, reactionRelevance + 0.01f, reactionEvent);
                                ++iterations;
                                continue;
                            }
                        }

                        if ((reactionRelevance > 0.0f) && reaction->isPossible())
                        {
                            incomingReaction.SetAction(reaction);
                            incomingReaction.SetEvent(reactionEvent);
                            delete reactionNode;
                            break;
                        }
                        else
                        {
                            MultiplyAndPush(reactionNode->getAlternatives(), reactionRelevance + 0.03f, false, reactionEvent, "alt");
                        }
                    }
                }

                delete reactionNode;
            }
            ++iterations;
        }
    }

    queue.RemoveExpired();
    parallelReactionPlan.Reset();
    parallelReactionPlanned = false;
    parallelMinimal = false;

    if (profActive)
    {
        const uint64_t totalSerialUs = MapProf::ElapsedUs(rt0, MapProf::Clock::now());
        mapProf->reactTriggersUs += deferredTrigUs;
        mapProf->reactScoringUs += (totalSerialUs > deferredTrigUs ? (totalSerialUs - deferredTrigUs) : 0ULL);
    }

    outReactionFound = incomingReaction.IsValid();
    if (outReactionFound)
        StartReaction();
    FinalizeNoReactionDelay(minimal);
    return outReactionFound || HasIncomingReaction() || IsReacting();
}

bool ReactionEngine::ListenAndExecute(Action* action, Event& event)
{
    AiObjectContext::ScopedPauseTickValueCache pauseValueCache(aiObjectContext);

    bool actionExecuted = false;
    if (actionExecutionListeners.Before(action, event))
    {
        actionExecuted = actionExecutionListeners.AllowExecution(action, event) ? action->Execute(event) : true;
        if (actionExecuted)
        {
            if (!incomingReaction.GetAction()) //Prevent reset during action.
                incomingReaction.SetAction(action);
            ai->SetActionDuration(action);
        }
    }

    if (ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT))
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

        if (!event.getSource().empty())
            out << " [" << event.getSource() << "]";

        out << " [reaction]";

        if(actionExecuted)
            out << " (duration: " << ((float)incomingReaction.GetDuration() / static_cast<float>(IN_MILLISECONDS)) << "s)";

        ai->TellPlayerNoFacing(ai->GetMaster(), out);
    }

    actionExecuted = actionExecutionListeners.OverrideResult(action, actionExecuted, event);
    actionExecutionListeners.After(action, actionExecuted, event);
    return actionExecuted;
}

ai::Action* ReactionEngine::InitializeAction(ActionNode* actionNode)
{
    Action* action = actionNode->getAction();
    if (!action)
    {
        action = aiObjectContext->GetAction(actionNode->getName());
        actionNode->setAction(action);
    }

    if (action)
    {
        action->SetReaction(true);
    }

    return action;
}

void ReactionEngine::SetReactionDuration(const Action* action)
{
    if (action && (IsReacting() || HasIncomingReaction()))
    {
        if (ongoingReaction.GetAction() == action)
        {
            ongoingReaction.SetDuration(action->GetDuration());
        }
        else if (incomingReaction.GetAction() == action)
        {
            incomingReaction.SetDuration(action->GetDuration());
        }
    }
}

void ReactionEngine::Reset()
{
    ++resetGeneration;
    ongoingReaction.Reset();
    incomingReaction.Reset();
    parallelReactionPlan.Reset();
    parallelReactionPlanned = false;
    parallelMinimal = false;
    aiReactionUpdateDelay = 0U;
}

bool ReactionEngine::CanUpdateAIReaction() const
{
    Player* bot = ai->GetBot();
    return (aiReactionUpdateDelay < 100U) && 
            bot->IsInWorld() &&
           !bot->IsBeingTeleported();
}

const Reaction* ReactionEngine::GetReaction() const
{
    const Reaction* reaction = nullptr;
    if (ongoingReaction.IsValid())
    {
        reaction = &ongoingReaction;
    }
    else if (incomingReaction.IsValid())
    {
        reaction = &incomingReaction;
    }

    return reaction;
}