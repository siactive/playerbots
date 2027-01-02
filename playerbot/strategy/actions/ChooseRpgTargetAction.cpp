
#include "playerbot/playerbot.h"
#include "ChooseRpgTargetAction.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/BotBudgetPlanner.h"
#include "playerbot/strategy/values/PossibleRpgTargetsValue.h"
#include "playerbot/strategy/values/PossibleTargetsValue.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/strategy/values/BudgetValues.h"
#include "playerbot/strategy/values/GuildValues.h"
#include "GuildCreateActions.h"
#include "RpgSubActions.h"
#include "playerbot/strategy/values/ItemUsageValue.h"
#include "playerbot/strategy/values/PositionValue.h"
#include "playerbot/strategy/values/TravelValues.h"
#include "playerbot/strategy/values/FreeMoveValues.h"
#include "playerbot/strategy/values/CraftValues.h"
#include "playerbot/strategy/triggers/RpgTriggers.h"
#include "Maps/BotSenseState.h"
#include <iomanip>
#include <limits>

using namespace ai;

bool ChooseRpgTargetAction::HasSameTarget(ObjectGuid guid, uint32 max, std::list<ObjectGuid>& nearGuids)
{
    if (ai->HasRealPlayerMaster())
        return false;

    uint32 num = 0;

    for (auto& i : nearGuids)
    {
        Player* player = sObjectMgr.GetPlayer(i);

        if (!player)
            continue;

        if (!ai->IsSafe(player))
            continue;

        PlayerbotAI* ai = player->GetPlayerbotAI();

        if (!ai)
            continue;

        if (!ai->AllowActivity(GRIND_ACTIVITY))
            continue;

        if (PAI_VALUE(GuidPosition,"rpg target") != guid)
            continue;

        num++;

        if (num >= max)
            return true;
    }

    return false;
}

void ChooseRpgTargetAction::PruneIgnoreList(std::set<ObjectGuid>& ignoreList, int32 activeWorkEntry, bool clearNonTravel)
{
    static constexpr time_t kIgnoreRpgTargetTtlSec = 90;
    static constexpr size_t kMaxIgnoredRpgTargets = 64;

    time_t const now = time(nullptr);

    auto isProtectedTravelWork = [activeWorkEntry](ObjectGuid const& g) -> bool
    {
        if (activeWorkEntry == 0)
            return false;
        int32 const ignoredEntry = g.IsGameObject() ? -static_cast<int32>(g.GetEntry()) : static_cast<int32>(g.GetEntry());
        return ignoredEntry == activeWorkEntry;
    };

    // Assign bounded TTLs to any newly inserted GUIDs (e.g., from RpgCancelAction / MoveToRpgTargetAction).
    for (ObjectGuid const& g : ignoreList)
    {
        if (ignoreExpiry.find(g) == ignoreExpiry.end())
            ignoreExpiry[g] = now + kIgnoreRpgTargetTtlSec;
    }

    // Drop timestamps for GUIDs removed externally (e.g., ChooseTravelTargetAction / Reset).
    for (auto it = ignoreExpiry.begin(); it != ignoreExpiry.end(); )
    {
        if (ignoreList.find(it->first) == ignoreList.end())
            it = ignoreExpiry.erase(it);
        else
            ++it;
    }

    // Expire aged entries (or recycle all non-travel-work entries when exhausted), always preserving
    // any completed active TRAVEL_STATUS_WORK destination GUID until TravelAction checks it.
    for (auto it = ignoreList.begin(); it != ignoreList.end(); )
    {
        if (isProtectedTravelWork(*it))
        {
            ++it;
            continue;
        }

        auto expIt = ignoreExpiry.find(*it);
        if (clearNonTravel || expIt == ignoreExpiry.end() || now >= expIt->second)
        {
            if (expIt != ignoreExpiry.end())
                ignoreExpiry.erase(expIt);
            it = ignoreList.erase(it);
        }
        else
        {
            ++it;
        }
    }

    // Hard cap on ignore list size: evict oldest non-travel-work entries first.
    while (ignoreList.size() > kMaxIgnoredRpgTargets)
    {
        auto oldestIt = ignoreList.end();
        time_t oldestExpiry = std::numeric_limits<time_t>::max();
        for (auto it = ignoreList.begin(); it != ignoreList.end(); ++it)
        {
            if (isProtectedTravelWork(*it))
                continue;
            auto expIt = ignoreExpiry.find(*it);
            time_t const exp = (expIt != ignoreExpiry.end()) ? expIt->second : 0;
            if (oldestIt == ignoreList.end() || exp < oldestExpiry)
            {
                oldestExpiry = exp;
                oldestIt = it;
            }
        }
        if (oldestIt == ignoreList.end())
            break;
        ignoreExpiry.erase(*oldestIt);
        ignoreList.erase(oldestIt);
    }
}

#define SkipRpgTarget(reason){ if(debug) debugTargets[guidP] = reason; continue;}

std::unordered_map<ObjectGuid, float> ChooseRpgTargetAction::GetTargets(Player* requester, bool debug)
{
    TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
    focusQuestTravelList focusList = AI_VALUE(focusQuestTravelList, "focus travel target");

    int32 leaderTravelEntry = 0;
    if (sPlayerbotAIConfig.safeTravelAndGraduation && bot->GetGroup() && !ai->IsGroupLeader())
    {
        Player* leader = ai->GetGroupMaster();
        if (leader && leader != bot && ai->IsSafe(leader) && leader->GetPlayerbotAI() && leader->GetPlayerbotAI()->GetAiObjectContext())
        {
            if (auto* leaderTargetVal = leader->GetPlayerbotAI()->GetAiObjectContext()->GetValue<TravelTarget*>("travel target"))
            {
                if (TravelTarget* leaderTarget = leaderTargetVal->Get())
                    if (leaderTarget->IsActive())
                        leaderTravelEntry = leaderTarget->GetEntry();
            }
        }
    }

    GuidPosition masterRpgTarget;
    if (requester && ai->IsSafe(requester) && requester->GetPlayerbotAI())
    {
        Player* player = requester;
        masterRpgTarget = PAI_VALUE(GuidPosition, "rpg target");
    }

    std::unordered_map<ObjectGuid, float> targets;
    std::vector<ObjectGuid> targetList;

    //Gather all nearby npc's (+some creatures), game objects and players.
    std::list<ObjectGuid> possibleTargets = AI_VALUE(std::list<ObjectGuid>, "possible rpg targets");
    std::list<ObjectGuid> possibleObjects = bot->GetMap()->IsDungeon() ? AI_VALUE(std::list<ObjectGuid>, "nearest game objects") : AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los");
    std::list<ObjectGuid> possiblePlayers = AI_VALUE(std::list<ObjectGuid>, "nearest friendly players");

    //List of targets that we rpg'ed with before and should be ignored.
    std::set<ObjectGuid>& ignoreList = AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target");
    int32 const activeWorkEntry = (travelTarget && travelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK)
        ? travelTarget->GetEntry() : 0;
    PruneIgnoreList(ignoreList, activeWorkEntry, false);

    //Add all targets with an initial priority of 0.
    for (auto target : possibleTargets)
        targets[target] = -1.0f;

    for (auto target : possibleObjects)
        targets[target] = -1.0f;

    //Add up to 5 random players (12 at capital duel gates so duelists spot each other and humans).
    uint32 const maxPlayerSamples = (sPlayerbotAIConfig.capitalGateDuelsEnabled && RandomPlayerbotMgr::IsAtCapitalDuelGate(bot)) ? 12u : 5u;
    for (uint32 i = 0; i < maxPlayerSamples && possiblePlayers.size(); i++)
    {
        auto p = possiblePlayers.begin();
        std::advance(p, urand(0, possiblePlayers.size() - 1));
        if (ignoreList.find(*p) != ignoreList.end())
            continue;

        targets[*p] = -1.0f;
        possiblePlayers.erase(p);
    }

    if (targets.empty())
        return targets;

    uint32 ignored = 0;

    // 1 in 10 chance to skip non-travel-work ignores; always honor completed travel-work ignores
    // so bots don't re-engage a finished RpgTravelDestination before TravelAction runs.
    bool const skipNonTravelIgnores = !urand(0, 9);
    for (auto const& target : ignoreList)
    {
        int32 const ignoredEntry = target.IsGameObject() ? -static_cast<int32>(target.GetEntry()) : static_cast<int32>(target.GetEntry());
        if (!skipNonTravelIgnores || (activeWorkEntry != 0 && ignoredEntry == activeWorkEntry))
        {
            if (targets.erase(target))
                ignored++;
        }
    }

    if (debug || ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
    {
        std::ostringstream out;
        out << "Rpg: found ";
        out << std::to_string(possibleTargets.size()) + " targets,";
        out << std::to_string(possibleObjects.size()) + " objects,";
        out << std::to_string(possiblePlayers.size()) + " players.";
        out << " Of which " + std::to_string(ignored) + " are ignored.";
        ai->TellPlayerNoFacing(requester, out);
    }

    //Force RpgTrigger to be active even if we aren't currently close to the rpg target.
    SET_AI_VALUE(std::string, "next rpg action", this->getName());

    bool hasGoodRelevance = false;
    rgpActionReason.clear();

    //Shuffle the target list to randomly process it each time.
    for (auto& target : targets)
        targetList.push_back(target.first);

    std::shuffle(targetList.begin(), targetList.end(), *GetRandomGenerator());

    //Only check up to 50 targets. Selfbots and bots with a real master can check more.
    uint16 checked = 0, sametarget = 0, maxCheck = 50;
    if (ai->HasRealPlayerMaster())
        maxCheck = 500;

    bool const livingEco = sPlayerbotAIConfig.livingEconomyOverhaul;
    bool const wantsRepair = AI_VALUE(bool, "can repair") && AI_VALUE(bool, "should repair");
    bool const wantsUrgentRepair = wantsRepair && livingEco && !AI_VALUE(bool, "can fight equal");
    bool const wantsMail = livingEco && AI_VALUE(bool, "can get mail");
    time_t const lastAhShop = AI_VALUE2_EXISTS(time_t, "manual time", "last capital ah shop", 0);
    bool const canShopAhNow = AI_VALUE(bool, "can ah buy") &&
        (!livingEco || ai->HasRealPlayerMaster() || !lastAhShop || (time(nullptr) - lastAhShop) >= 300);
    bool const wantsAh = livingEco && (AI_VALUE(bool, "can ah sell") || canShopAhNow);
    bool const wantsBank = livingEco && (AI_VALUE(bool, "should bank deposit") || AI_VALUE(bool, "should bank withdraw"));
    bool const wantsTradeTrain = livingEco && AI_VALUE2(bool, "should travel named", "trainer trade");
    bool const wantsBgMarkTurnin = livingEco && AI_VALUE2(bool, "should travel named", "bg mark turnin");
    uint32 const skillBookBudget = (livingEco && AI_VALUE(bool, "can buy") && AI_VALUE(uint8, "bag space") < 90)
        ? NeedsProfessionReagentsValue::GetSecondarySkillBookBudget(ai)
        : 0u;
    Player* curBot = bot;
    auto isNeededSkillBookVendor = [curBot, skillBookBudget](uint32 entry) -> bool
    {
        if (!skillBookBudget || !curBot)
            return false;
        auto needsBook = [curBot, skillBookBudget](uint32 itemId, uint16 skillId, uint32 spellId, uint16 minSkill, bool reqMax150, uint32 price) -> bool
        {
            if (skillBookBudget < price || !curBot->HasSkill(skillId))
                return false;
            uint16 const cur = curBot->GetSkillValuePure(skillId);
            uint16 const mx = curBot->GetSkillMaxPure(skillId);
            if (cur < minSkill || (reqMax150 && mx != 150))
                return false;
            return !curBot->HasSpell(spellId) && !curBot->HasItemCount(itemId, 1, true);
        };
        switch (entry)
        {
            case 2626:  return curBot->GetLevel() >= 20 && needsBook(16083, SKILL_FISHING, 7732, 140, true, 10000u);
            case 3955:
            case 12033: return needsBook(16072, SKILL_COOKING, 3413, 140, true, 10000u);
            case 2805:
            case 13476:
                return needsBook(16084, SKILL_FIRST_AID, 7924, 140, true, 10000u) ||
                       needsBook(16112, SKILL_FIRST_AID, 7929, 180, false, 2200u) ||
                       needsBook(16113, SKILL_FIRST_AID, 10840, 210, false, 5000u);
            default:
                return false;
        }
    };
    bool const wantsHomeBind = sPlayerbotAIConfig.safeTravelAndGraduation && !ai->HasRealPlayerMaster() &&
        RpgHomeBindTrigger::IsCurrentHomeBindStale(bot);
    std::set<int32> tradeTrainerEntries;
    if (wantsTradeTrain)
    {
        for (int32 entry : AI_VALUE2(std::vector<int32>, "available trainers", TRAINER_TYPE_TRADESKILLS))
            tradeTrainerEntries.insert(entry);
    }
    uint32 const neededFocus = (livingEco || sPlayerbotAIConfig.endgameEconomyAndResistance) ? CraftSpellsValue::GetNeededSpellFocus(ai, true) : 0;
    std::set<ObjectGuid> neededFocusGos;

    std::unordered_map<ObjectGuid, std::string> debugTargets;

    for (auto& guid : targetList)
    {
        GuidPosition guidP(guid, bot->GetMapId(), bot->GetInstanceId());        

        if (!guidP)
            SkipRpgTarget("not found on map/instance.");       

        int32 travelEntry = guidP.IsGameObject() ? -(int32)guidP.GetEntry() : (int32)guidP.GetEntry();
        bool isTravelTarget = (travelEntry == travelTarget->GetEntry());
        bool const isLeaderTravelTarget = (leaderTravelEntry != 0 && travelEntry == leaderTravelEntry);
        bool const isEffectiveTravelTarget = isTravelTarget || isLeaderTravelTarget;
        bool const isNeededFocusGo =
            guidP.IsGameObject() &&
            guidP.GetGameObjectInfo() &&
            guidP.GetGameObjectInfo()->type == GAMEOBJECT_TYPE_SPELL_FOCUS &&
            ((neededFocus != 0 && guidP.GetGameObjectInfo()->spellFocus.focusId == neededFocus) ||
             (sPlayerbotAIConfig.endgameEconomyAndResistance &&
              (guidP.GetGameObjectInfo()->spellFocus.focusId == 663 || guidP.GetGameObjectInfo()->spellFocus.focusId == 883) &&
              CraftSpellsValue::HasReadySpellForFocus(ai, guidP.GetGameObjectInfo()->spellFocus.focusId)));
        bool const isNeededTradeTrainer = wantsTradeTrain &&
            guidP.HasNpcFlag(UNIT_NPC_FLAG_TRAINER) &&
            tradeTrainerEntries.count(int32(guidP.GetEntry())) > 0;
        bool const isNeededServiceHub = (wantsRepair && guidP.HasNpcFlag(UNIT_NPC_FLAG_REPAIR)) ||
            (livingEco && (
            (wantsMail && guidP.isGoType(GAMEOBJECT_TYPE_MAILBOX)) ||
            (wantsAh && guidP.HasNpcFlag(UNIT_NPC_FLAG_AUCTIONEER)) ||
            (wantsBank && guidP.HasNpcFlag(UNIT_NPC_FLAG_BANKER)) ||
            (wantsBgMarkTurnin && (guidP.GetEntry() == 15351 || guidP.GetEntry() == 15350)) ||
            (!guidP.IsGameObject() && guidP.HasNpcFlag(UNIT_NPC_FLAG_VENDOR) && isNeededSkillBookVendor(guidP.GetEntry())) ||
            isNeededTradeTrainer ||
            isNeededFocusGo)) ||
            (sPlayerbotAIConfig.endgameEconomyAndResistance && isNeededFocusGo) ||
            (wantsHomeBind && guidP.HasNpcFlag(UNIT_NPC_FLAG_INNKEEPER));

        //Stop to save peformance.
        if (checked >= maxCheck && !isEffectiveTravelTarget && !isNeededServiceHub)
            continue;

        //Check if we are allowed to move to this position. This is based on movement strategies follow, free, guard, stay. Bots are limited to finding targets near the center of those movement strategies.
        //For bots with real players they are also slightly limited in range unless the player stands still for a while. See free move values.
        if (guidP.GetWorldObject(bot->GetInstanceId()) && !CanFreeMoveValue::CanFreeMoveTo(ai, guidP))
            SkipRpgTarget("Can not free move to.");

        if (guidP.IsGameObject())
        {
            //Ignore game objects that are not spawned or being used by others.
            GameObject* go = guidP.GetGameObject(bot->GetInstanceId());
            if (!go || !sServerFacade.isSpawned(go)
                || go->IsInUse()
                || go->GetGoState() != GO_STATE_READY)
                SkipRpgTarget("Go is not spawned, ready or is in use.");

            //Ignore objects that are too high or low compared to the bot.
            if (fabs(go->GetPositionZ() - bot->GetPositionZ()) > 20.f)
                SkipRpgTarget("Go is too high/low compared to bot.");
        }
        else if (guidP.IsPlayer())
        {
            Player* player = guidP.GetPlayer();

            //Ignore players that can not be found.
            if (!player)
                SkipRpgTarget("Can not find player.");

            //Ignore yourself.
            if (player == bot)
                SkipRpgTarget("Player is bot.");

            if (!ai->IsSafe(player))
                SkipRpgTarget("Player is not safe.");

            if (PossibleTargetsValue::IsHiddenFrom(player, bot))
                SkipRpgTarget("Player is hidden.");

            if (player->GetPlayerbotAI())
            {
                GuidPosition guidPP = PAI_VALUE(GuidPosition, "rpg target");

                //Ignore bots that are rpg'ing with another player. This is to prevent two bots rpg-ing with eachother.
                if (guidPP.IsPlayer())
                    SkipRpgTarget("Player has bot as rpg target.");

                //Leaders are not allowed to rpg with groupmembers to prevent follow from making members run away.
                if (bot->GetGroup() && player->GetGroup() == bot->GetGroup() && bot->GetGroup()->IsLeader(bot->GetObjectGuid()))
                    SkipRpgTarget("Player is group member and I am leader of same group.");
            }
        }

        //Limit the amount of bots that can rpg with 1 target. Only if the calculation doesn't involve checking 200+ players.
        bool const bypassCrowdCap = isNeededServiceHub || ((livingEco || sPlayerbotAIConfig.safeTravelAndGraduation) && isEffectiveTravelTarget);
        if (!bypassCrowdCap && possiblePlayers.size() < 200 && HasSameTarget(guidP, urand(5, 15), possiblePlayers))
        {
            sametarget++;
            SkipRpgTarget("Too many bots are rpging with this npc.");
        }

        //For all rpg actions that are triggered/possible for this target get the highest relevance.
        float relevance = getMaxRelevance(guidP);

        bool travelHasQuest = false;
        if (isEffectiveTravelTarget && guidP.GetEntry())
        {
            int32 qEntry = guidP.IsGameObject() ? -(int32)guidP.GetEntry() : (int32)guidP.GetEntry();
            travelHasQuest = AI_VALUE2(bool, "can accept quest npc", qEntry)
                || AI_VALUE2(bool, "can accept quest low level npc", qEntry)
                || AI_VALUE2(bool, "can turn in quest npc", qEntry);
        }

        //If this rpg target is our travel target increase the relevance by 50% to make it more likely to be picked.
        bool const isUrgentRepairNpc = wantsUrgentRepair && guidP.HasNpcFlag(UNIT_NPC_FLAG_REPAIR);
        if (isEffectiveTravelTarget)
        {
            if (focusList.empty() && !travelHasQuest)
                relevance *= (isUrgentRepairNpc ? 4.0f : 1.5f);
            else
                relevance *= 10.0f;
        }
        else if (isUrgentRepairNpc)
        {
            relevance *= 4.0f;
        }

        //If we already had a different target with a relevance above 1 and this only has 1 (trivial) skip this target.
        if (!hasGoodRelevance || relevance > 1.0f)
        {
            float newRelevance = relevance;

            //Scale relevance based on distance
            hasGoodRelevance = true;

            bool skipDistanceScaling = isUrgentRepairNpc || (isEffectiveTravelTarget && (!focusList.empty() || travelHasQuest));
            if (!skipDistanceScaling)
            {
                newRelevance = newRelevance / (1 + sqrt(guidP.sqDistance(bot)) / 30);

                if (relevance > 1.0f && newRelevance <= 1.0f)
                    newRelevance = 1.01f;
            }

            targets[guidP] = newRelevance;
            if (isNeededFocusGo && newRelevance > 1.0f)
                neededFocusGos.insert(guidP);
        }

        checked++;
    }

    if ((livingEco || sPlayerbotAIConfig.endgameEconomyAndResistance) && !neededFocusGos.empty())
    {
        for (auto& [tGuid, tRel] : targets)
        {
            if (tRel <= 1.0f || neededFocusGos.count(tGuid))
                continue;

            auto reasonIt = rgpActionReason.find(tGuid);
            if (reasonIt != rgpActionReason.end() &&
                (reasonIt->second == "crafting an item near" || reasonIt->second == "crafting an item at"))
            {
                tRel = 1.0f;
            }
        }
    }

    if (debug)
    {
        std::sort(targetList.begin(), targetList.end(), [targets](ObjectGuid i, ObjectGuid j) {return targets.at(i) < targets.at(j); });

        for (auto& target : targetList)
        {
            GuidPosition guidP(target, bot->GetMapId(), bot->GetInstanceId());
            std::ostringstream out;
            out << chat->formatGuidPosition(guidP, bot) << " " << targets.at(target) << " ";

            if (debugTargets[target].empty())
                out << rgpActionReason[target];
            else
                out << debugTargets[target];

            ai->TellPlayerNoFacing(requester, out);
        }
    }

    return targets;
}

//This method will temporary set the rpg target and finds the highest rpg action relevance that 'could' be triggered when near the target.
float ChooseRpgTargetAction::getMaxRelevance(GuidPosition guidP)
{
    GuidPosition currentRpgTarget = AI_VALUE(GuidPosition, "rpg target");
    SET_AI_VALUE(GuidPosition, "rpg target", guidP);

    Strategy* rpgStrategy;

    std::list<TriggerNode*> triggerNodes;

    float maxRelevance = 0.0f;

    //Loop over all strategies containing rpg that are enabled.
    std::set<std::string> strategies;
    ai->GetAiObjectContext()->GetSupportedStrategies(strategies);
    for (auto& strategy : strategies)
    {
        if (strategy.find("rpg") == std::string::npos)
            continue;

        if (!ai->HasStrategy(strategy, BotState::BOT_STATE_NON_COMBAT))
            continue;

        rpgStrategy = ai->GetAiObjectContext()->GetStrategy(strategy);

        rpgStrategy->InitTriggers(triggerNodes, BotState::BOT_STATE_NON_COMBAT);

        //Loop over all triggers of this strategy.
        for (auto& triggerNode : triggerNodes)
        {
            Trigger* trigger = context->GetTrigger(triggerNode->getName());

            if (trigger)
            {
                triggerNode->setTrigger(trigger);

                if (triggerNode->getFirstRelevance() < maxRelevance || triggerNode->getFirstRelevance() > 2.0f)
                    continue;

                Trigger* trigger = triggerNode->getTrigger();

                if (!trigger->IsActive())
                    continue;

                NextAction** nextActions = triggerNode->getHandlers();

                bool isRpg = false;

                //Loop over all actions triggered by this trigger and check if any is an 'rpg action'.
                for (int32 i = 0; i < NextAction::size(nextActions); i++)
                {
                    NextAction* nextAction = nextActions[i];

                    Action* action = ai->GetAiObjectContext()->GetAction(nextAction->getName());

                    if (dynamic_cast<RpgEnabled*>(action))
                        isRpg = true;

                    RpgSubAction* subAction = dynamic_cast<RpgSubAction*>(action);

                    if (subAction)
                        rgpActionReason[guidP] = subAction->GetRpgActionName();
                }
                NextAction::destroy(nextActions);

                //Note the highest relevance of this node and the reason it triggers.
                if (isRpg)
                {
                    maxRelevance = triggerNode->getFirstRelevance();
                    if (rgpActionReason[guidP].empty())
                        rgpActionReason[guidP] = triggerNode->getName();
                }
            }
        }

        for (std::list<TriggerNode*>::iterator i = triggerNodes.begin(); i != triggerNodes.end(); i++)
        {
            TriggerNode* trigger = *i;
            delete trigger;
        }

        triggerNodes.clear();
    }

    SET_AI_VALUE(GuidPosition,"rpg target", currentRpgTarget);

    if (!maxRelevance)
        return 0.0;

    //Normalize the relevances from normal engine level to rpg level for better comparison with distance.
    //Ie. trivial actions have 1.001f => 1, normal actions have 1.050f => 50.
    return floor((maxRelevance - 1.0) * 1000.0f);
}

bool ChooseRpgTargetAction::IsTownMaintenanceTravelTarget(PlayerbotAI* ai, TravelTarget const* target)
{
    if (!ai || !target || !target->GetDestination())
        return false;

    for (std::string const& cond : target->GetConditions())
    {
        if (cond == "should travel named::world event" ||
            cond == "should travel named::duel gate" ||
            cond == "should travel named::living crowd" ||
            cond == "should travel named::dock crowd" ||
            cond == "should travel named::pvp" ||
            cond == "should travel named::pvp defense" ||
            cond == "should travel named::guild meeting" ||
            cond == "should travel named::guild order" ||
            cond == "should travel named::dungeon lfm" ||
            cond == "should travel named::raid lfm" ||
            cond == "should travel named::city" ||
            cond == "should travel named::reagent vendor" ||
            cond == "should travel named::skill book vendor" ||
            cond == "should travel named::mount" ||
            cond == "should travel named::trainer mount" ||
            cond == "should travel named::pvp vendor" ||
            cond == "should travel named::bg mark turnin")
            return false;

        if (cond == "should travel named::trainer class" ||
            cond == "should travel named::trainer trade" ||
            cond == "should travel named::craft station")
            return true;
    }

    switch (target->GetDestination()->GetPurpose())
    {
        case TravelDestinationPurpose::Repair:
        case TravelDestinationPurpose::Vendor:
        case TravelDestinationPurpose::AH:
        case TravelDestinationPurpose::Mail:
        case TravelDestinationPurpose::Bank:
        case TravelDestinationPurpose::Trainer:
            return true;
        default:
            return false;
    }
}

uint32 ChooseRpgTargetAction::GetMinAmmoRestockCopper(uint8 level)
{
    if (level < 10)
        return 10u;
    if (level < 25)
        return 50u;
    if (level < 40)
        return 200u;
    return 500u;
}

uint32 ChooseRpgTargetAction::GetMinSustenanceRestockCopper(uint8 level)
{
    if (level < 5)
        return 25u;
    if (level < 15)
        return 50u;
    if (level < 25)
        return 200u;
    if (level < 35)
        return 500u;
    if (level < 45)
        return 1000u;
    return 2000u;
}

uint32 ChooseRpgTargetAction::GetMinPoisonRestockCopper(uint8 level)
{
    return level < 20 ? 0xFFFFFFFFu : 500u;
}

bool ChooseRpgTargetAction::NeedsAffordableAmmoRestock(PlayerbotAI* ai, uint32 threshold)
{
    if (!ai || !ai->GetBot() || sPlayerbotAIConfig.cheatFreeAmmo)
        return false;

    if (!ai->NeedsAmmoRestock(threshold))
        return false;

    if (ai->HasCheat(BotCheatMask::gold))
        return true;

    Player* bot = ai->GetBot();
    return BotBudgetPlanner::GetFreeMoneyFor(ai, BudgetCategory::Ammo) >= GetMinAmmoRestockCopper(bot->GetLevel());
}

bool ChooseRpgTargetAction::NeedsAffordableSustenanceRestock(PlayerbotAI* ai)
{
    if (!ai || !ai->GetBot() || sPlayerbotAIConfig.cheatFreeFoodAndWater)
        return false;

    if (!ai->NeedsFoodOrWaterRestock())
        return false;

    if (ai->HasCheat(BotCheatMask::gold))
        return true;

    Player* bot = ai->GetBot();
    return BotBudgetPlanner::GetFreeMoneyFor(ai, BudgetCategory::Sustenance) >= GetMinSustenanceRestockCopper(bot->GetLevel());
}

bool ChooseRpgTargetAction::NeedsAffordablePoisonRestock(PlayerbotAI* ai)
{
    if (!ai || !ai->GetBot() || sPlayerbotAIConfig.cheatFreePoisons)
        return false;

    Player* bot = ai->GetBot();
    if (bot->getClass() != CLASS_ROGUE || bot->GetLevel() < 20)
        return false;

    if (!ai->NeedsPoisonRestock())
        return false;

    if (ai->HasCheat(BotCheatMask::gold))
        return true;

    return BotBudgetPlanner::GetFreeMoneyFor(ai, BudgetCategory::Poisons) >= GetMinPoisonRestockCopper(bot->GetLevel());
}

bool ChooseRpgTargetAction::HasAffordableOrganicRestockNeed(PlayerbotAI* ai, uint32 ammoThreshold)
{
    return NeedsAffordableAmmoRestock(ai, ammoThreshold) ||
        NeedsAffordableSustenanceRestock(ai) ||
        NeedsAffordablePoisonRestock(ai);
}

bool ChooseRpgTargetAction::IsTownErrandStepSatisfied(PlayerbotAI* ai, TownErrandStep step)
{
    if (!ai)
        return true;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context)
        return true;

    bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
    time_t const now = time(nullptr);

    switch (step)
    {
        case TownErrandStep::Repair:
            return !AI_VALUE(bool, "can repair") ||
                (AI_VALUE(uint8, "durability") >= 95 && AI_VALUE(bool, "can fight equal"));
        case TownErrandStep::VendorSell:
            return !AI_VALUE(bool, "can sell");
        case TownErrandStep::Mail:
            return !AI_VALUE(bool, "can get mail");
        case TownErrandStep::AhSell:
            return !AI_VALUE(bool, "can ah sell");
        case TownErrandStep::AhBuy:
        {
            if (!AI_VALUE(bool, "can ah buy"))
                return true;
            if (sPlayerbotAIConfig.livingEconomyOverhaul && !ai->HasRealPlayerMaster())
            {
                time_t const lastAhShop = AI_VALUE2_EXISTS(time_t, "manual time", "last capital ah shop", 0);
                if (lastAhShop != 0 && (now - lastAhShop) < 300)
                    return true;
            }
            return false;
        }
        case TownErrandStep::Bank:
            return !AI_VALUE(bool, "should bank deposit") && !AI_VALUE(bool, "should bank withdraw");
        case TownErrandStep::VendorBuy:
        {
            if (!ai->HasStrategy("rpg vendor", BotState::BOT_STATE_NON_COMBAT))
                return true;
            if (AI_VALUE2_EXISTS(int32, "manual int", "town plan vendor visits", 0) >= 3)
                return true;
            uint8 const bagSpace = AI_VALUE(uint8, "bag space");
            if (AI_VALUE(bool, "can buy") && bagSpace < 95)
                return false;
            if (!AI_VALUE(bool, "should repair"))
            {
                if (NeedsAffordableAmmoRestock(ai, 1000u))
                    return false;
                if (bagSpace < 98 && (NeedsAffordableSustenanceRestock(ai) || NeedsAffordablePoisonRestock(ai)))
                    return false;
            }
            return true;
        }
        case TownErrandStep::ClassTrainer:
        {
            if (inCapital)
            {
                time_t const lastTrain = AI_VALUE2_EXISTS(time_t, "manual time", "last capital class trainer", 0);
                if (lastTrain != 0 && (now - lastTrain) < 900)
                    return true;
            }
            return !AI_VALUE2(bool, "should travel named", "trainer class");
        }
        case TownErrandStep::TradeTrainer:
        {
            if (inCapital)
            {
                time_t const lastTrain = AI_VALUE2_EXISTS(time_t, "manual time", "last capital trade trainer", 0);
                if (lastTrain != 0 && (now - lastTrain) < 900)
                    return true;
            }
            return !AI_VALUE2(bool, "should travel named", "trainer trade");
        }
        case TownErrandStep::CraftStation:
            return CraftSpellsValue::GetNeededSpellFocus(ai, inCapital) == 0;
        default:
            return true;
    }
}

bool ChooseRpgTargetAction::DoesTargetMatchTownErrandStep(PlayerbotAI* ai, GuidPosition guidP, TownErrandStep step)
{
    if (!ai || !guidP)
        return false;

    Player* bot = ai->GetBot();
    if (!bot)
        return false;

    switch (step)
    {
        case TownErrandStep::Repair:
            return guidP.IsCreature() && guidP.HasNpcFlag(UNIT_NPC_FLAG_REPAIR);
        case TownErrandStep::VendorSell:
        case TownErrandStep::VendorBuy:
            return guidP.IsCreature() && guidP.HasNpcFlag(UNIT_NPC_FLAG_VENDOR);
        case TownErrandStep::Mail:
            return guidP.IsGameObject() && guidP.GetGameObjectInfo() &&
                guidP.GetGameObjectInfo()->type == GAMEOBJECT_TYPE_MAILBOX;
        case TownErrandStep::AhSell:
        case TownErrandStep::AhBuy:
            return guidP.IsCreature() && guidP.HasNpcFlag(UNIT_NPC_FLAG_AUCTIONEER);
        case TownErrandStep::Bank:
            return guidP.IsCreature() && guidP.HasNpcFlag(UNIT_NPC_FLAG_BANKER);
        case TownErrandStep::ClassTrainer:
            return guidP.IsCreature() && guidP.HasNpcFlag(UNIT_NPC_FLAG_TRAINER) &&
                guidP.GetCreatureTemplate() && guidP.GetCreatureTemplate()->TrainerType == TRAINER_TYPE_CLASS;
        case TownErrandStep::TradeTrainer:
            return guidP.IsCreature() && guidP.HasNpcFlag(UNIT_NPC_FLAG_TRAINER) &&
                guidP.GetCreatureTemplate() && guidP.GetCreatureTemplate()->TrainerType == TRAINER_TYPE_TRADESKILLS;
        case TownErrandStep::CraftStation:
        {
            if (!guidP.IsGameObject() || !guidP.GetGameObjectInfo())
                return false;
            GameObjectInfo const* goInfo = guidP.GetGameObjectInfo();
            if (goInfo->type != GAMEOBJECT_TYPE_SPELL_FOCUS)
                return false;
            uint32 const neededFocus = CraftSpellsValue::GetNeededSpellFocus(ai, WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL));
            return neededFocus != 0 && goInfo->spellFocus.focusId == neededFocus;
        }
        default:
            return false;
    }
}

void ChooseRpgTargetAction::CompleteTownErrandPlan(PlayerbotAI* ai, bool expireTravelTarget)
{
    if (!ai || ai::IsInParallelBotSense())
        return;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context)
        return;

    ai->GetTownErrandPlan().Clear();

    time_t const now = time(nullptr);
    SET_AI_VALUE2(time_t, "manual time", "last town plan completed", now);
    SET_AI_VALUE2(int32, "manual int", "town plan vendor visits", 0);

    if (HasAffordableOrganicRestockNeed(ai, 400u))
        SET_AI_VALUE2(time_t, "manual time", "last organic restock trip", now);

    TravelTarget* tt = AI_VALUE(TravelTarget*, "travel target");

    if (WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL) &&
        !ai->HasRealPlayerMaster() && (!bot->GetGroup() || ai->IsGroupLeader()))
    {
        if (sPlayerbotAIConfig.safeTravelAndGraduation)
        {
            if (!AI_VALUE(bool, "should repair") ||
                (tt && tt->GetDestination() && tt->GetDestination()->GetPurpose() == TravelDestinationPurpose::Repair))
                SET_AI_VALUE2(time_t, "manual time", "last group capital repair", now);

            if (!AI_VALUE(bool, "should sell") ||
                (tt && tt->GetDestination() && tt->GetDestination()->GetPurpose() == TravelDestinationPurpose::Vendor))
                SET_AI_VALUE2(time_t, "manual time", "last group capital vendor", now);

            if (!AI_VALUE(bool, "should ah sell") ||
                (tt && tt->GetDestination() && tt->GetDestination()->GetPurpose() == TravelDestinationPurpose::AH))
                SET_AI_VALUE2(time_t, "manual time", "last group capital ah", now);
        }

        if (sPlayerbotAIConfig.livingEconomyOverhaul)
        {
            if ((!AI_VALUE(bool, "should bank deposit") && !AI_VALUE(bool, "should bank withdraw")) ||
                (tt && tt->GetDestination() && tt->GetDestination()->GetPurpose() == TravelDestinationPurpose::Bank))
                SET_AI_VALUE2(time_t, "manual time", "last group capital bank", now);
        }
    }

    if (ai->HasGoalLease(GoalKind::TownErrandPlan))
        ai->ReleaseGoalLeaseByKind(GoalKind::TownErrandPlan);
    if (ai->HasGoalLease(GoalKind::UrgentRepair) && !TravelMgr::IsUrgentRepairNeeded(ai))
        ai->ReleaseGoalLeaseByKind(GoalKind::UrgentRepair);

    RESET_AI_VALUE(GuidPosition, "rpg target");
    SET_AI_VALUE(std::string, "next rpg action", "");
    SET_AI_VALUE2(int32, "manual int", "rpg service chain count", 0);

    if (expireTravelTarget && tt && IsTownMaintenanceTravelTarget(ai, tt) &&
        (tt->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK || tt->GetStatus() == TravelStatus::TRAVEL_STATUS_COOLDOWN))
    {
        tt->SetForced(false);
        tt->SetStatus(TravelStatus::TRAVEL_STATUS_EXPIRED);
        RESET_AI_VALUE(bool, "travel target active");
        RESET_AI_VALUE(bool, "travel target working");
        context->ClearValues("no active travel destinations");
    }
}

bool ChooseRpgTargetAction::BuildOrRefreshTownErrandPlan(PlayerbotAI* ai, TravelTarget const* target)
{
    if (!ai || ai::IsInParallelBotSense())
        return false;

    Player* bot = ai->GetBot();
    AiObjectContext* context = ai->GetAiObjectContext();
    if (!bot || !context || ai->HasRealPlayerMaster() || bot->InBattleGround())
        return false;

    uint32 const nowSec = ai::NowGoalLeaseSec();
    TownErrandPlan& plan = ai->GetTownErrandPlan();

    if (!plan.IsEmpty())
    {
        if (!plan.IsActive(nowSec) || plan.mapId != bot->GetMapId())
        {
            CompleteTownErrandPlan(ai, true);
            return false;
        }

        static constexpr uint32 kTownErrandStepTimeoutSec = 45u;
        if (plan.stepStartedAtSec != 0 && nowSec >= plan.stepStartedAtSec + kTownErrandStepTimeoutSec)
            plan.SkipStep(nowSec);

        while (plan.IsActive(nowSec) && IsTownErrandStepSatisfied(ai, plan.CurrentStep()))
            plan.AdvanceStep(nowSec);

        if (!plan.IsActive(nowSec))
        {
            CompleteTownErrandPlan(ai, true);
            return false;
        }

        return true;
    }

    if (!target || target->GetStatus() != TravelStatus::TRAVEL_STATUS_WORK || !IsTownMaintenanceTravelTarget(ai, target))
        return false;

    bool const isUrgent = ai->HasGoalLease(GoalKind::UrgentRepair) ||
        (AI_VALUE(bool, "can repair") && TravelMgr::IsUrgentRepairNeeded(ai));
    bool const isUrgentAmmo = (bot->getClass() == CLASS_HUNTER) && NeedsAffordableAmmoRestock(ai, 150u);

    time_t const now = time(nullptr);
    time_t const lastPlanDone = AI_VALUE2_EXISTS(time_t, "manual time", "last town plan completed", 0);
    if (!isUrgent && !isUrgentAmmo && lastPlanDone != 0 && (now - lastPlanDone) < 60)
    {
        CompleteTownErrandPlan(ai, true);
        return false;
    }

    if (!isUrgent && !ai->CanAcquireGoalLease(GoalTier::TownErrand, GoalKind::TownErrandPlan))
        return false;

    SET_AI_VALUE2(int32, "manual int", "town plan vendor visits", 0);

    bool const inCapital = WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL);
    TravelDestinationPurpose const triggerPurpose = target->GetDestination()
        ? target->GetDestination()->GetPurpose()
        : TravelDestinationPurpose::None;

    std::vector<TownErrandStep> steps;
    steps.reserve(10);

    if (AI_VALUE(bool, "can repair") &&
        (isUrgent || triggerPurpose == TravelDestinationPurpose::Repair ||
         AI_VALUE(bool, "should repair") || AI_VALUE(uint8, "durability") < 80))
    {
        steps.push_back(TownErrandStep::Repair);
    }

    if (AI_VALUE(bool, "can sell") &&
        (triggerPurpose == TravelDestinationPurpose::Vendor ||
         AI_VALUE(bool, "should sell") || AI_VALUE(uint8, "bag space") >= 65))
    {
        steps.push_back(TownErrandStep::VendorSell);
    }

    if (AI_VALUE(bool, "can get mail") &&
        (triggerPurpose == TravelDestinationPurpose::Mail ||
         AI_VALUE(bool, "should get mail") || AI_VALUE(bool, "should get money")))
    {
        steps.push_back(TownErrandStep::Mail);
    }

    if (AI_VALUE(bool, "can ah sell") &&
        (triggerPurpose == TravelDestinationPurpose::AH || AI_VALUE(bool, "should ah sell")))
    {
        steps.push_back(TownErrandStep::AhSell);
    }

    bool const hasPriorCleanup = !steps.empty();
    bool const hasVendorStrategy = ai->HasStrategy("rpg vendor", BotState::BOT_STATE_NON_COMBAT);

    if (!IsTownErrandStepSatisfied(ai, TownErrandStep::AhBuy))
    {
        steps.push_back(TownErrandStep::AhBuy);
    }
    else if (inCapital && hasPriorCleanup && hasVendorStrategy &&
             !(sPlayerbotAIConfig.livingEconomyOverhaul &&
               AI_VALUE2_EXISTS(time_t, "manual time", "last capital ah shop", 0) != 0 &&
               (now - AI_VALUE2_EXISTS(time_t, "manual time", "last capital ah shop", 0)) < 300) &&
             (BotBudgetPlanner::GetFreeMoneyFor(ai, BudgetCategory::AhTradeGoods) > 0 ||
              BotBudgetPlanner::GetFreeMoneyFor(ai, BudgetCategory::GearUpgrade) > 0 ||
              HasAffordableOrganicRestockNeed(ai, 1000u)))
    {
        steps.push_back(TownErrandStep::AhBuy);
    }

    if ((sPlayerbotAIConfig.livingEconomyOverhaul || triggerPurpose == TravelDestinationPurpose::Bank) &&
        (AI_VALUE(bool, "should bank deposit") || AI_VALUE(bool, "should bank withdraw")))
    {
        steps.push_back(TownErrandStep::Bank);
    }

    bool const hasPriorAny = !steps.empty();
    bool const rawRestockNeed =
        (!sPlayerbotAIConfig.cheatFreeAmmo && ai->NeedsAmmoRestock(1000u)) ||
        (!sPlayerbotAIConfig.cheatFreeFoodAndWater && ai->NeedsFoodOrWaterRestock()) ||
        (!sPlayerbotAIConfig.cheatFreePoisons && bot->getClass() == CLASS_ROGUE && bot->GetLevel() >= 20 && ai->NeedsPoisonRestock());

    if (hasVendorStrategy &&
        (!IsTownErrandStepSatisfied(ai, TownErrandStep::VendorBuy) ||
         (hasPriorAny && (rawRestockNeed || AI_VALUE(bool, "can buy")))))
    {
        steps.push_back(TownErrandStep::VendorBuy);
    }

    if (!IsTownErrandStepSatisfied(ai, TownErrandStep::ClassTrainer))
    {
        steps.push_back(TownErrandStep::ClassTrainer);
    }

    if (!IsTownErrandStepSatisfied(ai, TownErrandStep::TradeTrainer))
    {
        steps.push_back(TownErrandStep::TradeTrainer);
    }

    if ((sPlayerbotAIConfig.livingEconomyOverhaul || sPlayerbotAIConfig.endgameEconomyAndResistance) &&
        CraftSpellsValue::GetNeededSpellFocus(ai, inCapital) != 0)
    {
        steps.push_back(TownErrandStep::CraftStation);
    }

    if (steps.empty())
    {
        CompleteTownErrandPlan(ai, true);
        return false;
    }

    static constexpr uint32 kTownErrandPlanTtlSec = 180u;
    uint32 const hubAreaId = bot->GetZoneId() ? bot->GetZoneId() : bot->GetAreaId();

    // Acquire/renew GoalLease BEFORE populating plan so TryAcquireGoalLease(UrgentRepair)
    // does not clear a newly built m_townPlan when replacing None/TownErrandPlan.
    uint64 const token = isUrgent
        ? ai->TryAcquireGoalLease(GoalKind::UrgentRepair, GoalTier::UrgentRepair, kTownErrandPlanTtlSec, bot->GetMapId(), target->GetEntry(), hubAreaId)
        : ai->TryAcquireGoalLease(GoalKind::TownErrandPlan, GoalTier::TownErrand, kTownErrandPlanTtlSec, bot->GetMapId(), target->GetEntry(), hubAreaId);

    if (!token)
        return false;

    plan.Clear();
    plan.steps = std::move(steps);
    plan.currentIndex = 0;
    plan.hubAreaId = hubAreaId;
    plan.mapId = bot->GetMapId();
    plan.currentTargetGuid.Clear();
    plan.startedAtSec = nowSec;
    plan.stepStartedAtSec = nowSec;
    plan.expiresAtSec = nowSec + kTownErrandPlanTtlSec;

    return true;
}

bool ChooseRpgTargetAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    TravelTarget* activeTravelTarget = AI_VALUE(TravelTarget*, "travel target");

    // Bounded TownErrandPlan execution for autonomous solo bots and group leaders during town maintenance stops.
    if (!ai->HasRealPlayerMaster() && (!bot->GetGroup() || ai->IsGroupLeader()) &&
        !bot->InBattleGround() && WorldPosition(bot).isOverworld())
    {
        if (!ai->GetTownErrandPlan().IsEmpty() ||
            (activeTravelTarget && activeTravelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK &&
             IsTownMaintenanceTravelTarget(ai, activeTravelTarget)))
        {
            if (!BuildOrRefreshTownErrandPlan(ai, activeTravelTarget))
                return false;

            TownErrandPlan& plan = ai->GetTownErrandPlan();
            std::set<ObjectGuid>& ignoreList = AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target");
            int32 const activeWorkEntry = (activeTravelTarget && activeTravelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK)
                ? activeTravelTarget->GetEntry() : 0;
            PruneIgnoreList(ignoreList, activeWorkEntry, false);

            std::list<ObjectGuid> const possibleTargets = AI_VALUE(std::list<ObjectGuid>, "possible rpg targets");
            std::list<ObjectGuid> const possibleObjects = bot->GetMap()->IsDungeon()
                ? AI_VALUE(std::list<ObjectGuid>, "nearest game objects")
                : AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los");

            GuidPosition const savedRpgTarget = AI_VALUE(GuidPosition, "rpg target");
            SET_AI_VALUE(std::string, "next rpg action", this->getName());

            auto checkTrigger = [this](const char* trigName) -> bool
            {
                Trigger* trigger = context->GetTrigger(trigName);
                return trigger && trigger->IsActive();
            };

            auto isStepTriggerActive = [&checkTrigger](TownErrandStep step) -> bool
            {
                switch (step)
                {
                    case TownErrandStep::Repair:       return checkTrigger("rpg repair");
                    case TownErrandStep::VendorSell:   return checkTrigger("rpg sell");
                    case TownErrandStep::Mail:         return checkTrigger("rpg get mail");
                    case TownErrandStep::AhSell:       return checkTrigger("rpg ah sell");
                    case TownErrandStep::AhBuy:        return checkTrigger("rpg ah buy");
                    case TownErrandStep::Bank:
                        return checkTrigger("rpg bank deposit") || checkTrigger("rpg bank withdraw");
                    case TownErrandStep::VendorBuy:    return checkTrigger("rpg buy");
                    case TownErrandStep::ClassTrainer: return checkTrigger("rpg train");
                    case TownErrandStep::TradeTrainer: return checkTrigger("rpg train");
                    case TownErrandStep::CraftStation: return checkTrigger("rpg craft");
                    default:                           return false;
                }
            };

            uint32 const nowSec = ai::NowGoalLeaseSec();
            while (plan.IsActive(nowSec))
            {
                TownErrandStep const step = plan.CurrentStep();
                if (IsTownErrandStepSatisfied(ai, step))
                {
                    plan.AdvanceStep(nowSec);
                    continue;
                }

                bool const isGoStep = (step == TownErrandStep::Mail || step == TownErrandStep::CraftStation);
                std::list<ObjectGuid> const& pool = isGoStep ? possibleObjects : possibleTargets;

                GuidPosition bestGuidP;
                float bestScoreDist = std::numeric_limits<float>::max();

                for (ObjectGuid const& candGuid : pool)
                {
                    if (ignoreList.find(candGuid) != ignoreList.end())
                        continue;

                    GuidPosition candGuidP(candGuid, bot->GetMapId(), bot->GetInstanceId());
                    if (!DoesTargetMatchTownErrandStep(ai, candGuidP, step))
                        continue;

                    WorldObject* wo = candGuidP.GetWorldObject(bot->GetInstanceId());
                    if (!wo)
                        continue;

                    if (isGoStep)
                    {
                        GameObject* go = candGuidP.GetGameObject(bot->GetInstanceId());
                        if (!go || !sServerFacade.isSpawned(go) || go->IsInUse() || go->GetGoState() != GO_STATE_READY)
                            continue;
                    }
                    else
                    {
                        Unit* unit = candGuidP.GetUnit(bot->GetInstanceId());
                        if (!unit || !unit->IsAlive() || sServerFacade.IsHostileTo(unit, bot))
                            continue;
                    }

                    if (!CanFreeMoveValue::CanFreeMoveTo(ai, wo))
                        continue;

                    float const dist = bot->GetDistance(wo);
                    if (dist > sPlayerbotAIConfig.rpgDistance)
                        continue;

                    int32 const candEntry = candGuidP.IsGameObject()
                        ? -static_cast<int32>(candGuidP.GetEntry())
                        : static_cast<int32>(candGuidP.GetEntry());
                    float const scoreDist = (activeWorkEntry != 0 && candEntry == activeWorkEntry && dist <= 45.0f)
                        ? (dist * 0.25f)
                        : dist;
                    if (scoreDist >= bestScoreDist)
                        continue;

                    SET_AI_VALUE(GuidPosition, "rpg target", candGuidP);
                    if (!isStepTriggerActive(step))
                        continue;

                    bestScoreDist = scoreDist;
                    bestGuidP = candGuidP;
                }

                if (bestGuidP)
                {
                    SET_AI_VALUE(std::string, "next rpg action", "");
                    SET_AI_VALUE(GuidPosition, "rpg target", bestGuidP);
                    plan.currentTargetGuid = (ObjectGuid)bestGuidP;
                    return true;
                }

                // No valid matching NPC/GO in range for this step: fast-skip cleanly.
                plan.SkipStep(nowSec);
            }

            SET_AI_VALUE(GuidPosition, "rpg target", savedRpgTarget);
            SET_AI_VALUE(std::string, "next rpg action", "");
            CompleteTownErrandPlan(ai, true);
            return false;
        }
    }

    std::unordered_map<ObjectGuid, float> targets = GetTargets(requester);

    if (targets.empty())
        return false;

    GuidPosition masterRpgTarget;
    if (requester && ai->IsSafe(requester) && requester->GetPlayerbotAI())
    {
        Player* player = requester;
        masterRpgTarget = PAI_VALUE(GuidPosition, "rpg target");
    }

    //Enable range check for rpg triggers.
    SET_AI_VALUE(std::string, "next rpg action", "");

    bool hasGoodRelevance = false;
    for (auto& [target, relevance] : targets)
    {
        if (relevance > 1.0f)
        {
            hasGoodRelevance = true;
            break;
        }
    }

    uint32 checked = 0;
    for (auto it = begin(targets); it != end(targets);)
    {        
        if (it->second >= 0)
            checked++;

        bool shouldErase = false;
        if (it->second <= 0) //Remove empty targets.
            shouldErase = true;
        else if (hasGoodRelevance && it->second <= 1.0)  //Remove useless targets if there's any good ones.
            shouldErase = true;
        else if (!hasGoodRelevance && requester && requester != bot && (!masterRpgTarget || it->first != masterRpgTarget)) //Remove useless targets if it's not masters target. This prevents group members running all over the place to emote with random npc's which aren't near the master.
            shouldErase = true;

        if (shouldErase)
            it = targets.erase(it);
        else
            ++it;
    }

    TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
    int32 const activeWorkEntry = (travelTarget && travelTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_WORK)
        ? travelTarget->GetEntry() : 0;
    std::set<ObjectGuid>& ignoreList = AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target");

    //We have no targets. Quit.
    if (targets.empty())
    {
        if (ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
        {
            std::ostringstream out;
            out << "found: no targets, " << checked << " checked.";
            ai->TellPlayerNoFacing(requester, out);
        }
        PruneIgnoreList(ignoreList, activeWorkEntry, true);
        RESET_AI_VALUE(GuidPosition, "rpg target");
        return false;
    }

    //Report the list of potential targets and their relevance and reason for interaction.
    if (ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT))
    {
        std::vector<std::pair<ObjectGuid, float>> sortedTargets(targets.begin(), targets.end());

        std::sort(sortedTargets.begin(), sortedTargets.end(), [](std::pair<ObjectGuid, float>i, std::pair<ObjectGuid, float> j) {return i.second > j.second; });

        ai->TellPlayerNoFacing(requester, "------" + std::to_string(targets.size()) + "------");

        uint32 checked = 0;

        for (auto target : sortedTargets)
        {
            GuidPosition guidP(target.first, bot->GetMapId(), bot->GetInstanceId());

            if (!guidP.GetWorldObject(bot->GetInstanceId()))
                continue;

            std::ostringstream out;
            out << chat->formatWorldobject(guidP.GetWorldObject(bot->GetInstanceId()));

            out << std::fixed << std::setprecision(2);
            out << " " << rgpActionReason[guidP] << " " << target.second;

            ai->TellPlayerNoFacing(requester, out);

            checked++;

            if (checked >= 10)
            {
                std::ostringstream out;
                out << "and " << (sortedTargets.size()-checked) << " more...";
                ai->TellPlayerNoFacing(requester, out);
                break;
            }
        }
    }

    std::vector<ObjectGuid> guidps;
    std::vector<float> relevances;

    for (auto& target : targets)
    {
        if (!target.second || target.second < 0)
            continue;

        guidps.push_back(target.first);
        relevances.push_back(target.second);
    }

    //If we can't find a target recycle non-travel ignores and try again later.
    if (guidps.empty())
    {
        PruneIgnoreList(ignoreList, activeWorkEntry, true);
        RESET_AI_VALUE(GuidPosition, "rpg target");
        return false;
    }

    //We pick a random target from the list with targets having a higher relevance of being picked.
    WeightedShuffle(guidps.begin(), guidps.end(), relevances.begin(), relevances.end(), *GetRandomGenerator());
    GuidPosition guidP(guidps.front(),bot->GetMapId(), bot->GetInstanceId());

    //If we can't find a target recycle non-travel ignores and try again later.
    if (!guidP)
    {
        PruneIgnoreList(ignoreList, activeWorkEntry, true);
        RESET_AI_VALUE(GuidPosition, "rpg target");
        return false;
    }

    //Report the target that was found.
    if ((ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT) || ai->HasStrategy("debug rpg", BotState::BOT_STATE_NON_COMBAT)) && guidP.GetWorldObject(bot->GetInstanceId()))
    {
        std::ostringstream out;
        out << "found: ";
        out << chat->formatWorldobject(guidP.GetWorldObject(bot->GetInstanceId()));

        out << std::fixed << std::setprecision(2);
        out << " " << rgpActionReason[guidP] << " " << targets[guidP];

        ai->TellPlayerNoFacing(requester, out);
    }

    //Save the current rpg target while retaining bounded ignores (never wipe a finished travel target before TravelAction checks it).
    SET_AI_VALUE(GuidPosition, "rpg target", guidP);
    PruneIgnoreList(ignoreList, activeWorkEntry, false);

    return true;
}

bool ChooseRpgTargetAction::isUseful()
{
    if (!ai->AllowActivity(RPG_ACTIVITY))
        return false;

    GuidPosition guidP = AI_VALUE(GuidPosition, "rpg target");

    if (guidP && guidP.distance(bot) < sPlayerbotAIConfig.reactDistance * 2)
        return false;

    bool hasNearbyUrgentArmorer = false;
    if (sPlayerbotAIConfig.livingEconomyOverhaul &&
        !ai->HasRealPlayerMaster() &&
        (!bot->GetGroup() || ai->IsGroupLeader()) &&
        !AI_VALUE(bool, "can fight equal") &&
        AI_VALUE(bool, "can repair"))
    {
        for (ObjectGuid const& candGuid : AI_VALUE(std::list<ObjectGuid>, "possible rpg targets"))
        {
            Unit* cand = ai->GetUnit(candGuid);
            if (cand && cand->IsAlive() &&
                cand->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_REPAIR) &&
                !sServerFacade.IsHostileTo(cand, bot) &&
                sServerFacade.GetDistance2d(bot, cand) <= 50.0f &&
                fabs(cand->GetPositionZ() - bot->GetPositionZ()) <= 12.0f)
            {
                hasNearbyUrgentArmorer = true;
                break;
            }
        }
    }

    if (!hasNearbyUrgentArmorer)
    {
        if (AI_VALUE(bool, "travel target traveling") || AI_VALUE(bool, "travel target ready"))
            return false;

        if (!ai->HasRealPlayerMaster() && (!bot->GetMap() || !bot->GetMap()->IsDungeon()) &&
            ai->GetActiveGoalTier() == ai::GoalTier::DungeonOrRaid)
            return false;

        if (!bot->GetGroup() || ai->IsGroupLeader())
        {
            if (TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target"))
            {
                TravelStatus const st = travelTarget->GetStatus();
                if (st == TravelStatus::TRAVEL_STATUS_PREPARE ||
                    st == TravelStatus::TRAVEL_STATUS_READY ||
                    st == TravelStatus::TRAVEL_STATUS_TRAVEL)
                    return false;
            }
        }
        else
        {
            Player* leader = ai->GetGroupMaster();
            if (leader && leader != bot && leader->GetMapId() != bot->GetMapId())
                return false;

            if (sPlayerbotAIConfig.capitalDungeonLfmEnabled &&
                bot->GetMap() && !bot->GetMap()->IsDungeon() &&
                sRandomPlayerbotMgr.GetCapitalDungeonLfmMgr().HasActiveDungeonCommitment(bot))
                return false;

            if (sPlayerbotAIConfig.capitalRaidLfmEnabled &&
                bot->GetMap() && !bot->GetMap()->IsDungeon() &&
                sRandomPlayerbotMgr.GetCapitalRaidLfmMgr().HasActiveRaidCommitment(bot))
                return false;

            if (leader && leader != bot && ai->IsSafe(leader) && leader->GetPlayerbotAI() && leader->GetPlayerbotAI()->GetAiObjectContext())
            {
                if (auto* leaderTargetVal = leader->GetPlayerbotAI()->GetAiObjectContext()->GetValue<TravelTarget*>("travel target"))
                {
                    if (TravelTarget* leaderTarget = leaderTargetVal->Get())
                    {
                        TravelStatus const st = leaderTarget->GetStatus();
                        if (st == TravelStatus::TRAVEL_STATUS_PREPARE ||
                            st == TravelStatus::TRAVEL_STATUS_READY ||
                            st == TravelStatus::TRAVEL_STATUS_TRAVEL)
                            return false;
                    }
                }
            }
        }
    }

    if (AI_VALUE(std::list<ObjectGuid>, "possible rpg targets").empty() &&
        AI_VALUE(std::list<ObjectGuid>, "nearest friendly players").empty())
    {
        TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
        const int32 travelEntry = travelTarget ? travelTarget->GetEntry() : 0;
        const std::list<ObjectGuid> possibleObjects = bot->GetMap()->IsDungeon()
            ? AI_VALUE(std::list<ObjectGuid>, "nearest game objects")
            : AI_VALUE(std::list<ObjectGuid>, "nearest game objects no los");

        bool hasRpgObject = false;
        for (ObjectGuid const& guid : possibleObjects)
        {
            GameObject* go = ai->GetGameObject(guid);
            if (!go || !sServerFacade.isSpawned(go) || go->IsInUse() || go->GetGoState() != GO_STATE_READY)
                continue;

            if (travelEntry < 0 && static_cast<int32>(go->GetEntry()) == -travelEntry)
            {
                hasRpgObject = true;
                break;
            }

            GameObjectInfo const* goInfo = go->GetGOInfo();
            if (!goInfo)
                continue;

            if (goInfo->type == GAMEOBJECT_TYPE_MAILBOX ||
                goInfo->type == GAMEOBJECT_TYPE_QUESTGIVER ||
                goInfo->type == GAMEOBJECT_TYPE_GOOBER ||
                (goInfo->type == GAMEOBJECT_TYPE_SPELL_FOCUS && !goInfo->spellFocus.serverOnly))
            {
                hasRpgObject = true;
                break;
            }
        }

        if (!hasRpgObject)
            return false;
    }

    //Not stay, not guard, not combat, not trading and group ready.
    if (!AI_VALUE(bool, "can move around"))
        return false;

    //Check if nearby rpg targets (max rpg distance) can be inside the free move range at al.
    float range = AI_VALUE(float, "free move range");
    if(range)
    {
        GuidPosition center(AI_VALUE(GuidPosition, "free move center"));

        if (center.getMapId() != bot->GetMapId())
            return false;

        if (center.sqDistance2d(bot) > range * range + sPlayerbotAIConfig.rpgDistance * sPlayerbotAIConfig.rpgDistance)
            return false;
    }

    return true;
}