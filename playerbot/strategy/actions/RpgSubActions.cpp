
#include "playerbot/playerbot.h"
#include "RpgSubActions.h"
#include "ChooseRpgTargetAction.h"
#include "playerbot/strategy/Trigger.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/strategy/values/CraftValues.h"
#include "playerbot/strategy/values/QuestValues.h"
#include "playerbot/strategy/values/PossibleRpgTargetsValue.h"
#include "playerbot/strategy/values/Formations.h"
#include "playerbot/strategy/values/SharedValueContext.h"
#include "EmoteAction.h"
#include "Entities/GossipDef.h"
#include "GuildCreateActions.h"
#include "Social/SocialMgr.h"
#include "playerbot/TravelMgr.h"
#include "SayAction.h"
#include "playerbot/PlayerbotLLMInterface.h"
#include "playerbot/RandomItemMgr.h"
#include "BankAction.h"
#include "Maps/GridMap.h"
#include <shared_mutex>
#include <unordered_map>


using namespace ai;

void RpgHelper::BeforeExecute()
{
    GuidPosition gp = guidP();
    if (gp.IsUnit())
    {
        if (Unit* u = gp.GetUnit(bot->GetInstanceId()))
        {
            if (PossibleTargetsValue::IsHiddenFrom(u, bot))
                return;
        }
    }

    bot->SetSelectionGuid(gp);

    setFacingTo(gp);

    setFacing(gp);
}

namespace
{
    bool HasPendingRpgServiceTrigger(PlayerbotAI* ai)
    {
        if (!ai || !ai->GetAiObjectContext())
            return false;

        AiObjectContext* context = ai->GetAiObjectContext();
        static constexpr const char* kPendingServiceTriggers[] = {
            "rpg sell", "rpg repair", "rpg buy",
            "rpg ah sell", "rpg ah buy", "rpg get mail",
            "rpg train", "rpg start quest", "rpg end quest",
            "rpg home bind", "rpg bank deposit", "rpg bank withdraw",
            "rpg craft", "rpg discover"
        };

        for (const char* trigName : kPendingServiceTriggers)
        {
            if (Trigger* trigger = context->GetTrigger(trigName))
            {
                if (trigger->IsActive())
                    return true;
            }
        }

        return false;
    }
}

void RpgHelper::AfterExecute(bool doDelay, bool waitForGroup, std::string nextAction)
{
    uint32 goToDifferentTargetChance = 10;
    if (ai->HasRealPlayerMaster() || bot->GetGroup())
        goToDifferentTargetChance = 30;

    bool const hasActiveTownPlan = ai->GetTownErrandPlan().IsActive();

    if ((sPlayerbotAIConfig.livingEconomyOverhaul || hasActiveTownPlan) && (nextAction == "rpg" || nextAction.empty()))
    {
        if (waitForGroup)
        {
            // Refresh 2s-cached maintenance values so follow-up service steps (e.g. sell -> repair -> buy,
            // ah sell -> ah buy, bank deposit -> bank withdraw) evaluate fresh post-action state immediately.
            RESET_AI_VALUE(uint8, "bag space");
            RESET_AI_VALUE(uint8, "durability");
            RESET_AI_VALUE(uint8, "lowest durability");
            RESET_AI_VALUE(bool, "can sell");
            RESET_AI_VALUE(bool, "should sell");
            RESET_AI_VALUE(bool, "can repair");
            RESET_AI_VALUE(bool, "should repair");
            RESET_AI_VALUE(bool, "can buy");
            RESET_AI_VALUE(bool, "can ah sell");
            RESET_AI_VALUE(bool, "should ah sell");
            RESET_AI_VALUE(bool, "can ah buy");
            RESET_AI_VALUE(bool, "can get mail");
            RESET_AI_VALUE(bool, "should get mail");
            RESET_AI_VALUE(bool, "should bank deposit");
            RESET_AI_VALUE(bool, "should bank withdraw");
            RESET_AI_VALUE2(bool, "should travel named", "trainer class");
            RESET_AI_VALUE2(bool, "should travel named", "trainer trade");

            GuidPosition const curTarget = guidP();
            if (curTarget.IsCreature())
                RESET_AI_VALUE2(bool, "vendor has useful item", curTarget.GetEntry());
            context->ClearValues("item usage");
            context->ClearValues("free money for");
            context->ClearValues("money needed for");

            std::string const curTargetKey = std::to_string(curTarget.GetRawValue());
            std::string const prevTargetKey = AI_VALUE2(std::string, "manual string", "rpg service chain target");
            int32 chainCount = (prevTargetKey == curTargetKey)
                ? AI_VALUE2(int32, "manual int", "rpg service chain count")
                : 0;

            if (hasActiveTownPlan)
            {
                TownErrandPlan& plan = ai->GetTownErrandPlan();
                uint32 const nowSec = ai::NowGoalLeaseSec();

                // Rogue organic poison brewing: right after buying poison reagents at a vendor,
                // immediately brew poisons in place before leaving/advancing the VendorBuy step.
                if (doDelay && chainCount < 4 &&
                    bot->getClass() == CLASS_ROGUE &&
                    !sPlayerbotAIConfig.cheatFreePoisons &&
                    ai->NeedsPoisonRestock() &&
                    plan.IsActive(nowSec) &&
                    plan.CurrentStep() == TownErrandStep::VendorBuy)
                {
                    if (Trigger* craftTrig = context->GetTrigger("rpg craft"))
                    {
                        if (craftTrig->IsActive())
                        {
                            ++chainCount;
                            SET_AI_VALUE2(std::string, "manual string", "rpg service chain target", curTargetKey);
                            SET_AI_VALUE2(int32, "manual int", "rpg service chain count", chainCount);
                            SET_AI_VALUE(std::string, "next rpg action", "rpg craft");
                            setDelay(waitForGroup);
                            return;
                        }
                    }
                }

                while (plan.IsActive(nowSec) && ChooseRpgTargetAction::IsTownErrandStepSatisfied(ai, plan.CurrentStep()))
                    plan.AdvanceStep(nowSec);

                if (!plan.IsActive(nowSec))
                {
                    ChooseRpgTargetAction::CompleteTownErrandPlan(ai, true);
                    if (doDelay)
                        setDelay(waitForGroup);
                    return;
                }

                if (!doDelay)
                {
                    SET_AI_VALUE2(int32, "manual int", "rpg service chain count", 0);
                    // For VendorBuy, allow visiting another vendor in town (e.g. Innkeeper -> Bowyer/Poison Vendor)
                    // up to the bounded visit cap (3) instead of aborting the whole step on one vendor.
                    bool const deferVendorSkip = (plan.CurrentStep() == TownErrandStep::VendorBuy &&
                        AI_VALUE2_EXISTS(int32, "manual int", "town plan vendor visits", 0) + 1 < 3);
                    if (!deferVendorSkip)
                    {
                        plan.SkipStep(nowSec);
                        if (!plan.IsActive(nowSec))
                        {
                            ChooseRpgTargetAction::CompleteTownErrandPlan(ai, true);
                            return;
                        }
                    }
                    nextAction = "rpg cancel";
                }
                else
                {
                    ++chainCount;
                    SET_AI_VALUE2(std::string, "manual string", "rpg service chain target", curTargetKey);
                    SET_AI_VALUE2(int32, "manual int", "rpg service chain count", chainCount);

                    if (chainCount < 4 &&
                        ChooseRpgTargetAction::DoesTargetMatchTownErrandStep(ai, curTarget, plan.CurrentStep()) &&
                        HasPendingRpgServiceTrigger(ai))
                    {
                        nextAction.clear();
                    }
                    else
                    {
                        SET_AI_VALUE2(int32, "manual int", "rpg service chain count", 0);
                        if (chainCount >= 4)
                        {
                            plan.SkipStep(nowSec);
                            if (!plan.IsActive(nowSec))
                            {
                                ChooseRpgTargetAction::CompleteTownErrandPlan(ai, true);
                                setDelay(waitForGroup);
                                return;
                            }
                        }
                        nextAction = "rpg cancel";
                    }
                }
            }
            else if (!doDelay)
            {
                // Service action returned false (no progress made): cancel cleanly so it cannot loop.
                SET_AI_VALUE2(int32, "manual int", "rpg service chain count", 0);
                nextAction = "rpg cancel";
            }
            else
            {
                ++chainCount;
                SET_AI_VALUE2(std::string, "manual string", "rpg service chain target", curTargetKey);
                SET_AI_VALUE2(int32, "manual int", "rpg service chain count", chainCount);

                if (chainCount < 8 && HasPendingRpgServiceTrigger(ai))
                {
                    // More service actions remain on this NPC/GO (e.g. buy after sell, repair after sell, ah buy after ah sell).
                    nextAction.clear();
                }
                else
                {
                    SET_AI_VALUE2(int32, "manual int", "rpg service chain count", 0);
                    TravelTarget* tt = AI_VALUE(TravelTarget*, "travel target");
                    int32 const curEntry = curTarget.IsGameObject()
                        ? -static_cast<int32>(curTarget.GetEntry())
                        : static_cast<int32>(curTarget.GetEntry());
                    bool const isActiveTravelStop = tt && tt->IsActive() && tt->GetEntry() != 0 && tt->GetEntry() == curEntry;
                    if (isActiveTravelStop || chainCount >= 8 || urand(0, 100) < goToDifferentTargetChance)
                        nextAction = "rpg cancel";
                    else
                        nextAction.clear();
                }
            }
        }
        else if (nextAction == "rpg")
        {
            nextAction = (hasActiveTownPlan || urand(0, 100) < goToDifferentTargetChance) ? "rpg cancel" : "";
        }
    }
    else if (nextAction == "rpg" && urand(0, 100) < goToDifferentTargetChance)
    {
        nextAction = "rpg cancel";
    }
    
    SET_AI_VALUE(std::string, "next rpg action", nextAction);

    if(doDelay)
        setDelay(waitForGroup);
}

void RpgHelper::setFacingTo(GuidPosition guidPosition)
{
    if (!sPlayerbotAIConfig.turnInRpg)
        return;

    //sServerFacade.SetFacingTo(bot, guidPosition.GetWorldObject());
    MotionMaster& mm = *bot->GetMotionMaster();
    bot->SetFacingTo(bot->GetAngle(guidPosition.GetWorldObject(bot->GetInstanceId())));
    bot->m_movementInfo.RemoveMovementFlag(MovementFlags(MOVEFLAG_SPLINE_ENABLED | MOVEFLAG_FORWARD));
}

void RpgHelper::setFacing(GuidPosition guidPosition)
{
    if (!sPlayerbotAIConfig.turnInRpg)
        return;

    if (!guidPosition.IsUnit())
        return;

    if (guidPosition.IsPlayer())
        return;


    Unit* unit = guidPosition.GetUnit(bot->GetInstanceId());

    if (unit->IsMoving())
        return;

    MotionMaster& mm = *unit->GetMotionMaster();
    unit->SetFacingTo(unit->GetAngle(bot));
    unit->m_movementInfo.RemoveMovementFlag(MovementFlags(MOVEFLAG_SPLINE_ENABLED | MOVEFLAG_FORWARD));
}

void RpgHelper::resetFacing(GuidPosition guidPosition)
{
    if (!sPlayerbotAIConfig.turnInRpg)
        return;

    if (!guidPosition.IsCreature())
        return;

    Creature* unit = guidPosition.GetCreature(bot->GetInstanceId());

    if (unit->IsMoving())
        return;

    CreatureData* data = guidPosition.GetCreatureData();

    if (data)
    {
        unit->SetFacingTo(data->orientation);
        sRandomPlayerbotMgr.AddFacingFix(bot->GetMapId(),bot->GetInstanceId(), guidPosition);
    }
}

void RpgHelper::setDelay(bool waitForGroup)
{
    if ((!ai->HasRealPlayerMaster() && !bot->GetGroup()) || (bot->GetGroup() && bot->GetGroup()->IsLeader(bot->GetObjectGuid()) && waitForGroup))
        ai->SetActionDuration(sPlayerbotAIConfig.rpgDelay);       
    else
        ai->SetActionDuration(sPlayerbotAIConfig.rpgDelay / 5);
}

bool RpgEmoteAction::Execute(Event& event)
{
    rpg->BeforeExecute();

    Unit* unit = rpg->guidP().GetUnit(bot->GetInstanceId());

    uint32 type;

    if (unit && unit->GetEntry() == 620)
    {
        type = TEXTEMOTE_CHICKEN;
        WorldPacket data(SMSG_TEXT_EMOTE);
        data << type;
        data << 1;
        data << rpg->guidP();
        bot->GetSession()->HandleTextEmoteOpcode(data);
    }
    else
        type = TalkAction::GetRandomEmote(rpg->guidP().GetUnit(bot->GetInstanceId()));

    WorldPacket p1;
    p1 << rpg->guid();
    bot->GetSession()->HandleGossipHelloOpcode(p1);

    bot->HandleEmoteCommand(type);

    if (type != TEXTEMOTE_CHICKEN)
        rpg->AfterExecute();
    else if(unit && !bot->GetNPCIfCanInteractWith(rpg->guidP(), UNIT_NPC_FLAG_QUESTGIVER) && AI_VALUE(TravelTarget*, "travel target")->GetEntry() == 620)
        rpg->AfterExecute(true,false, "rpg emote");

    DoDelay();

    return true;
}

bool RpgCancelAction::Execute(Event& event)
{
    rpg->OnCancel();  

    GuidPosition const cancelledTarget = AI_VALUE(GuidPosition, "rpg target");
    bool const hasActiveTownPlan = ai->GetTownErrandPlan().IsActive();
    bool const completedAllServices = sPlayerbotAIConfig.livingEconomyOverhaul && !HasPendingRpgServiceTrigger(ai);

    SET_AI_VALUE2(int32, "manual int", "rpg service chain count", 0);
    RESET_AI_VALUE(GuidPosition, "rpg target");
    RESET_AI_VALUE2(int32, "manual int", "rpg ai chat line");
    RESET_AI_VALUE2(std::string, "manual string", "llmcontext rpg");

    if (hasActiveTownPlan)
    {
        TownErrandPlan& plan = ai->GetTownErrandPlan();
        uint32 const nowSec = ai::NowGoalLeaseSec();
        if (plan.currentTargetGuid == (ObjectGuid)cancelledTarget)
            plan.currentTargetGuid.Clear();
        while (plan.IsActive(nowSec) && ChooseRpgTargetAction::IsTownErrandStepSatisfied(ai, plan.CurrentStep()))
            plan.AdvanceStep(nowSec);

        // Only ignore cancelledTarget if the plan is done or this NPC still matches the active step
        // (failed/stalled), so a small-town blacksmith left for Mail stays eligible for VendorBuy later.
        if (cancelledTarget && (!plan.IsActive(nowSec) || ChooseRpgTargetAction::DoesTargetMatchTownErrandStep(ai, cancelledTarget, plan.CurrentStep())))
        {
            AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target").insert(cancelledTarget);
            if (plan.IsActive(nowSec) && plan.CurrentStep() == TownErrandStep::VendorBuy)
            {
                int32 const visits = AI_VALUE2_EXISTS(int32, "manual int", "town plan vendor visits", 0) + 1;
                SET_AI_VALUE2(int32, "manual int", "town plan vendor visits", visits);
                if (visits >= 3)
                    plan.SkipStep(nowSec);
            }
        }

        if (!plan.IsActive(nowSec))
        {
            ChooseRpgTargetAction::CompleteTownErrandPlan(ai, true);
            DoDelay();
            return true;
        }
    }
    else if (cancelledTarget && (completedAllServices || !urand(0,3) || cancelledTarget.GetEntry() != AI_VALUE(TravelTarget*, "travel target")->GetEntry() || AI_VALUE(TravelTarget*, "travel target")->GetStatus() != TravelStatus::TRAVEL_STATUS_WORK)) //1 out of 4 to ignore current travel target after cancel unless all service actions are finished.
    {
        AI_VALUE(std::set<ObjectGuid>&, "ignore rpg target").insert(cancelledTarget);
    }

    rpg->AfterExecute(false, false, "");
    DoDelay();
    
    return true;
};

bool RpgTrainAction::Execute(Event& event)
{
    rpg->BeforeExecute();
    CreatureInfo const* cInfo = rpg->guidP().GetCreatureTemplate();
    bool const doAction = ai->DoSpecificAction(ActionName(), ActionEvent(event), true);

    if (cInfo)
    {
        if (cInfo->TrainerType == TRAINER_TYPE_CLASS)
        {
            if (WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL))
                SET_AI_VALUE2(time_t, "manual time", "last capital class trainer", time(nullptr));
            RESET_AI_VALUE2(bool, "should travel named", "trainer class");
            RESET_AI_VALUE2(uint32, "train cost", TRAINER_TYPE_CLASS);
        }
        else if (cInfo->TrainerType == TRAINER_TYPE_TRADESKILLS)
        {
            if (WorldPosition(bot).HasAreaFlag(AREA_FLAG_CAPITAL))
                SET_AI_VALUE2(time_t, "manual time", "last capital trade trainer", time(nullptr));
            RESET_AI_VALUE2(bool, "should travel named", "trainer trade");
            RESET_AI_VALUE2(uint32, "train cost", TRAINER_TYPE_TRADESKILLS);
        }
    }

    rpg->AfterExecute(doAction, true);
    DoDelay();
    return doAction;
}

bool RpgTaxiAction::IsSafeTaxiDestination(TaxiNodesEntry const* nodeTo, Player const* bot)
{
    if (!nodeTo || !bot)
        return false;

    if (nodeTo->map_id != bot->GetMapId())
        return false;

    MapEntry const* destMap = sMapStore.LookupEntry(nodeTo->map_id);
    if (!destMap || destMap->Instanceable())
        return false;

    if (!nodeTo->MountCreatureID[bot->GetTeam() == ALLIANCE ? 1 : 0])
        return false;

    struct TaxiNodeAreaMeta
    {
        uint32 areaId = 0;
        int32 areaLevel = 0;
    };

    static std::shared_mutex s_taxiNodeAreaMutex;
    static std::unordered_map<uint32, TaxiNodeAreaMeta> s_taxiNodeAreaCache;

    TaxiNodeAreaMeta meta;
    bool found = false;
    {
        std::shared_lock<std::shared_mutex> readLock(s_taxiNodeAreaMutex);
        auto it = s_taxiNodeAreaCache.find(nodeTo->ID);
        if (it != s_taxiNodeAreaCache.end())
        {
            meta = it->second;
            found = true;
        }
    }

    if (!found)
    {
        std::unique_lock<std::shared_mutex> writeLock(s_taxiNodeAreaMutex);
        auto it = s_taxiNodeAreaCache.find(nodeTo->ID);
        if (it != s_taxiNodeAreaCache.end())
        {
            meta = it->second;
        }
        else
        {
            if (MaNGOS::IsValidMapCoord(nodeTo->x, nodeTo->y, nodeTo->z) && sMapStore.LookupEntry(nodeTo->map_id))
            {
                uint16 const areaFlag = sTerrainMgr.GetAreaFlag(nodeTo->map_id, nodeTo->x, nodeTo->y, nodeTo->z);
                if (AreaTableEntry const* area = GetAreaEntryByAreaFlagAndMap(areaFlag, nodeTo->map_id))
                {
                    meta.areaId = area->ID;
                    int32 resolvedLevel = sTravelMgr.GetAreaLevel(area->ID);
                    if (resolvedLevel <= 0 && area->zone)
                        resolvedLevel = sTravelMgr.GetAreaLevel(area->zone);
                    if (resolvedLevel > 0)
                        meta.areaLevel = resolvedLevel;
                }
            }
            s_taxiNodeAreaCache.emplace(nodeTo->ID, meta);
        }
    }

    if (meta.areaLevel > static_cast<int32>(bot->GetLevel()) + 5)
        return false;

    if (sPlayerbotAIConfig.avoidOppositeFactionHomeZones &&
        meta.areaId != 0 &&
        TravelMgr::IsOppositeFactionHomeZone(meta.areaId, bot->GetTeam()))
        return false;

    return true;
}

bool RpgTaxiAction::Execute(Event& event)
{
    if (bot->IsTaxiFlying() || bot->IsInCombat() || bot->hasUnitState(UNIT_STAT_CAN_NOT_REACT_OR_LOST_CONTROL))
        return false;

    rpg->BeforeExecute();

    GuidPosition guidP = rpg->guidP();

    uint32 node = sObjectMgr.GetNearestTaxiNode(guidP.getX(), guidP.getY(), guidP.getZ(), guidP.getMapId(), bot->GetTeam());
    if (!node)
        return false;

    const bool freeTaxi = ai->HasCheat(BotCheatMask::gold) || ai->HasCheat(BotCheatMask::taxi);
    const uint32 teamIdx = (bot->GetTeam() == ALLIANCE ? 1 : 0);

    std::vector<uint32> nodes;
    for (uint32 i = 0; i < sTaxiPathStore.GetNumRows(); ++i)
    {
        TaxiPathEntry const* entry = sTaxiPathStore.LookupEntry(i);
        if (!entry || entry->from != node || !entry->to)
            continue;

        if ((entry->to - 1) / 32 >= TaxiMaskSize)
            continue;

        if (!bot->isTaxiCheater() && !bot->m_taxi.IsTaximaskNodeKnown(entry->to))
            continue;

        TaxiNodesEntry const* nodeTo = sTaxiNodesStore.LookupEntry(entry->to);
        if (!nodeTo || nodeTo->map_id != bot->GetMapId())
            continue;

        MapEntry const* destMap = sMapStore.LookupEntry(nodeTo->map_id);
        if (!destMap || destMap->Instanceable())
            continue;

        if (!nodeTo->MountCreatureID[teamIdx])
            continue;

        if (!freeTaxi && bot->GetMoney() < entry->price)
            continue;

        if (sPlayerbotAIConfig.safeTravelAndGraduation && bot->GetLevel() < DEFAULT_MAX_LEVEL)
        {
            if (!IsSafeTaxiDestination(nodeTo, bot))
                continue;
        }

        nodes.push_back(i);
    }

    if (nodes.empty())
    {
        sLog.outDetail("Bot %s - No flight paths available", bot->GetName());
        rpg->AfterExecute(false, false, "rpg cancel");
        return false;
    }

    uint32 path = nodes[urand(0, uint32(nodes.size() - 1))];

    TaxiPathEntry const* entry = sTaxiPathStore.LookupEntry(path);
    if (!entry)
        return false;

    TaxiNodesEntry const* nodeFrom = sTaxiNodesStore.LookupEntry(entry->from);
    TaxiNodesEntry const* nodeTo = sTaxiNodesStore.LookupEntry(entry->to);
    if (!nodeFrom || !nodeTo)
        return false;

    if (bot->IsMoving())
        ai->StopMoving();

    if (!bot->IsTaxiFlying())
        bot->OnTaxiFlightEject(true);

    ai->Unmount();
    ai->RemoveShapeshift();

    Creature* flightMaster = bot->GetNPCIfCanInteractWith(guidP, UNIT_NPC_FLAG_FLIGHTMASTER);
    if (!flightMaster)
    {
        sLog.outDetail("Bot %s cannot talk to flightmaster (%zu location available)", bot->GetName(), nodes.size());
        rpg->AfterExecute(false, false, "rpg cancel");
        return false;
    }

    bool flew = bot->ActivateTaxiPathTo({ entry->from, entry->to }, flightMaster, 0, freeTaxi);

    if (!flew)
    {
        sLog.outDetail("Bot %s cannot fly %u (%zu location available)", bot->GetName(), path, nodes.size());
        rpg->AfterExecute(false, false, "rpg cancel");
        return false;
    }


    sLog.outDetail("Bot #%d <%s> is flying from %s to %s (%zu location available)", bot->GetGUIDLow(), bot->GetName(), nodeFrom->name[0], nodeTo->name[0], nodes.size());

    rpg->AfterExecute();

    DoDelay();

    return true;
}

bool RpgDiscoverAction::Execute(Event& event)
{
    if (bot->IsTaxiFlying() || bot->IsInCombat() || bot->hasUnitState(UNIT_STAT_CAN_NOT_REACT_OR_LOST_CONTROL))
        return false;

    rpg->BeforeExecute();

    GuidPosition guidP = rpg->guidP();

    uint32 node = sObjectMgr.GetNearestTaxiNode(guidP.getX(), guidP.getY(), guidP.getZ(), guidP.getMapId(), bot->GetTeam());

    if (!node)
        return false;

    if (bot->IsMoving())
        ai->StopMoving();

    ai->Unmount();
    ai->RemoveShapeshift();

    Creature* flightMaster = bot->GetNPCIfCanInteractWith(guidP, UNIT_NPC_FLAG_FLIGHTMASTER);

    if (!flightMaster)
    {
        rpg->AfterExecute(false, false, "rpg cancel");
        return false;
    }

    rpg->AfterExecute(true, true);

    DoDelay();

    return bot->GetSession()->SendLearnNewTaxiNode(flightMaster);    
}

bool RpgHealAction::Execute(Event& event)
{
    bool retVal = false;

    rpg->BeforeExecute();
    
    switch (bot->getClass())
    {
    case CLASS_PRIEST:
        retVal = ai->DoSpecificAction("lesser heal on party", Event(), true);
        break;
    case CLASS_DRUID:
        retVal=ai->DoSpecificAction("healing touch on party", Event(), true);
        break;
    case CLASS_PALADIN:
        retVal=ai->DoSpecificAction("holy light on party", Event(), true);
        break;
    case CLASS_SHAMAN:
        retVal=ai->DoSpecificAction("healing wave on party", Event(), true);
        break;
    }

    rpg->AfterExecute(true, false);

    DoDelay();

    return retVal;
}

bool RpgUseAction::isUseful()
{
    GuidPosition guidP = rpg->guidP();

    switch (guidP.GetEntry())
    {
        case 190767: {

            //Do not get in cart if miner is moving some other bot. (This is a core bug, minecart will head to other more distant miner if it exists).
            Creature* creature = nullptr;
            MaNGOS::NearestCreatureEntryWithLiveStateInObjectRangeCheck creature_check(*bot, 28841, true, false, 500.0f, true);
            MaNGOS::CreatureLastSearcher<MaNGOS::NearestCreatureEntryWithLiveStateInObjectRangeCheck> searcher(creature, creature_check);
            Cell::VisitGridObjects(bot, searcher, 500.0f);

            if (!creature || guidP.distance(creature) > 300.0f)
                return true;

            return false;
        }            
    }

    return true;
}


bool RpgAIChatAction::isUseful()
{
    GuidPosition guidP = rpg->guidP();

    if (!guidP.IsUnit())
        return false;

    return true;
}

bool RpgAIChatAction::SpeakLine()
{
    if (packets.empty())
        return false;

    delayedPacket delPacket = packets.front();
    WorldPacket packet = delPacket.first;
    uint32 delay = delPacket.second;
    uint8 type, chatTag;
    uint32 lang, senderNameLength, messageLength;
    ObjectGuid senderGuid, targetGuid;
    std::string senderName, message;

    packet.rpos(0);
    packet >> type;
    packet >> lang;

    switch (type)
    {
    case CHAT_MSG_MONSTER_WHISPER:
    case CHAT_MSG_RAID_BOSS_WHISPER:
    case CHAT_MSG_RAID_BOSS_EMOTE:
    case CHAT_MSG_MONSTER_EMOTE:
        packet >> senderGuid; //Deviation from standards. To support emotes.
        packet >> senderNameLength;
        packet >> senderName;
        packet >> targetGuid;
        break;

    case CHAT_MSG_SAY:
    case CHAT_MSG_PARTY:
    case CHAT_MSG_YELL:
        packet >> senderGuid;
        packet >> senderGuid;
        break;

    case CHAT_MSG_MONSTER_SAY:
    case CHAT_MSG_MONSTER_YELL:
        packet >> senderGuid;
        packet >> senderNameLength;
        packet >> senderName;
        packet >> targetGuid;
        break;
    default:
        packet >> senderGuid;
        break;
    }

    packet >> messageLength;
    packet >> message;

    packet >> chatTag;

    if (bot->GetObjectGuid() == senderGuid)
    {
        if (type == CHAT_MSG_EMOTE)
            bot->TextEmote(message.c_str());
        else
            bot->Say(message.c_str(), lang);
        message = bot->GetName() + std::string(": ") + message;
    }
    else
    {
        Unit* unit = ai->GetUnit(senderGuid);

        if (unit)
        {
            if (type == CHAT_MSG_MONSTER_EMOTE)
            {
                std::string emote = unit->GetName() + std::string(" ") + message;
                unit->MonsterTextEmote(emote.c_str(), bot);
            }
            else
            {
                unit->MonsterSay(message.c_str(), lang, bot);               
            }
            
            message = unit->GetName() + std::string(": ") + message;
        }
    }

    if (message.find("d:") == std::string::npos)
    {
        std::string llmContext = AI_VALUE(std::string, "manual string::llmcontext rpg");
        llmContext = llmContext + " " + message;
        PlayerbotLLMInterface::LimitContext(llmContext, llmContext.size());
        SET_AI_VALUE(std::string, "manual string::llmcontext rpg", llmContext);
    }

    packets.pop();

    this->SetDuration(uint32(delay/1000.0f));

    return true;
}

bool RpgAIChatAction::WaitForLines()
{
    if (!futPackets.valid())
        return false;

    if (futPackets.wait_for(std::chrono::seconds(0)) == std::future_status::timeout)
        return true;

    for (auto delayedReply : futPackets.get())
        packets.push(delayedReply);

    return false;
}

bool RpgAIChatAction::RequestNewLines()
{
    if (packets.size())
        return false;

    if (futPackets.valid())
        return false;

    int32 chatLine = AI_VALUE2(int32, "manual int", "rpg ai chat line");

    if (chatLine == -1)
        return false;

    if (chatLine == 0)
        chatLine = sPlayerbotAIConfig.llmPersonasEnabled ? urand(2, 4) : urand(5, 11);

    bool botIstalking = (chatLine % 2 == 0);

    GuidPosition guidP = rpg->guidP();

    std::string llmContext = AI_VALUE2(std::string, "manual string", "llmcontext rpg");

    Unit* unit = guidP.GetUnit(bot->GetInstanceId());

    std::map<std::string, std::string> placeholders;
    if(botIstalking)
        ChatReplyAction::GetAIChatPlaceholders(placeholders, bot, unit);
    else
        ChatReplyAction::GetAIChatPlaceholders(placeholders, unit, bot);
    ChatReplyAction::GetAIChatPlaceholders(placeholders, bot, "bot");
    ChatReplyAction::GetAIChatPlaceholders(placeholders, unit, "unit", bot);

    std::string prePrompt;
    std::string userPrompt;

    if (sPlayerbotAIConfig.llmPersonasEnabled)
    {
        if (botIstalking)
        {
            prePrompt = sPlayerbotAIConfig.llmPreRpgPrompt + " " + PlayerbotLLMInterface::BuildBotPersonaPrompt(bot->GetGUIDLow(), bot->getRace(), bot->getClass(), bot->GetLevel(), true);

            if (AI_VALUE2(bool, "trigger active", "rpg start quest"))
                prePrompt += " <unit name> can offer <bot name> a new quest.";
            else if (AI_VALUE2(bool, "trigger active", "rpg end quest"))
                prePrompt += " <bot name> has just finished a quest for <unit name>.";

            if (AI_VALUE2(bool, "trigger active", "rpg repair"))
                prePrompt += " <bot name> needs repairs from <unit name>.";
            else if (AI_VALUE2(bool, "trigger active", "rpg sell"))
                prePrompt += " <bot name> is unloading loot to <unit name>.";
            else if (AI_VALUE2(bool, "trigger active", "rpg buy"))
                prePrompt += " <bot name> is checking supplies from <unit name>.";

            if (!placeholders["<unit gossip>"].empty())
                prePrompt += " <unit name>: <unit gossip>";

            switch (urand(0, 11))
            {
            case 0:  prePrompt += " Mention needing repairs or how battered your gear got."; break;
            case 1:  prePrompt += " Mention dumping vendor trash or running out of bag space."; break;
            case 2:  prePrompt += " Ask about local mobs or good grinding spots nearby."; break;
            case 3:  prePrompt += " Mention taking a quick breather in town before heading back out."; break;
            case 4:  prePrompt += " Mention looking for trainers, skills, or upgrades."; break;
            case 5:  prePrompt += " Comment casually on the zone weather, scenery, or vibe."; break;
            case 6:  prePrompt += " Mention heading out toward the next quest hub soon."; break;
            case 7:  prePrompt += " Joke briefly about a sketchy pull or close fight earlier."; break;
            case 8:  prePrompt += " Grumble lightly about saving silver for skills or a mount."; break;
            case 9:  prePrompt += " Ask if the area has been quiet or busy lately."; break;
            case 10: prePrompt += " Make a brief remark about quest drop rates."; break;
            default: prePrompt += " Greet <unit name> casually in passing."; break;
            }

            userPrompt = llmContext.empty() ? "Say one brief casual line to <unit name>." : "Reply briefly to <unit name>'s last line.";
        }
        else
        {
            prePrompt = "You are the Warcraft NPC <unit name> (<unit subname>) in <bot subzone>, <bot zone>. Reply in-character to <bot name> (a level <bot level> <bot race> <bot class>) in 1 short sentence under 120 characters. No quotes, no asterisks, no name prefix.";
            if (!placeholders["<unit gossip>"].empty())
                prePrompt += " <unit gossip>";

            userPrompt = llmContext.empty() ? "Greet <bot name> briefly in-character." : "Reply briefly in-character to <bot name>'s last line.";
        }
    }
    else
    {
        prePrompt = sPlayerbotAIConfig.llmPreRpgPrompt;

        if (AI_VALUE2(bool, "trigger active", "rpg start quest"))
            prePrompt += " <unit name> can offer <bot name> a new quest.";
        else if (AI_VALUE2(bool, "trigger active", "rpg end quest"))
            prePrompt += " <bot name> has just finished a quest for <unit name>.";

        if (AI_VALUE2(bool, "trigger active", "rpg repair"))
            prePrompt += " <unit name> can repair <bot name>'s broken equipment.";
        else if (AI_VALUE2(bool, "trigger active", "rpg sell"))
            prePrompt += " <bot name> has items <unit name> will buy.";
        else if (AI_VALUE2(bool, "trigger active", "rpg buy"))
            prePrompt += " <unit name> has items <bot name> wants to buy.";

        if (!placeholders["<unit gossip>"].empty())
            prePrompt += " <unit name>: <unit gossip>";

        switch (urand(0, 10))
        {
        case 0:
            prePrompt += " <bot name> wants to ask <unit name> about the zone.";
            break;
        case 1:
            prePrompt += " <bot name> wants to ask <unit name> about lore they know about.";
            break;
        case 2:
            prePrompt += " <bot name> wants to ask <unit name> about recent events.";
            break;
        case 3:
            prePrompt += " <bot name> wants to ask <unit name> about nearby npcs.";
            break;
        default:
            prePrompt += " <bot name> wants to ask have a chat with <unit name>.";
            break;
        }
    }

    std::string postPompt;

    if (chatLine == 2)
        postPompt = "[<bot name> has to go. Say goodbye.]";

    postPompt += sPlayerbotAIConfig.llmPostPrompt;

    std::map<std::string, std::string> jsonFill;
    jsonFill["<pre prompt>"] = prePrompt;
    jsonFill["<prompt>"] = userPrompt;
    jsonFill["<post prompt>"] = postPompt;

    for (auto& prompt : jsonFill)
    {
        prompt.second = BOT_TEXT2(prompt.second, placeholders);
    }

    std::string formattedContext = llmContext.empty() ? "" : (sPlayerbotAIConfig.llmPersonasEnabled ? ("Recent dialogue: " + llmContext) : llmContext);
    uint32 currentLength = jsonFill["<pre prompt>"].size() + formattedContext.size() + jsonFill["<prompt>"].size();
    PlayerbotLLMInterface::LimitContext(formattedContext, currentLength);
    jsonFill["<context>"] = formattedContext;

    for (auto& prompt : jsonFill)
    {
        prompt.second = PlayerbotLLMInterface::SanitizeForJson(prompt.second);
    }

    for (auto& prompt : placeholders) //Sanitize now instead of earlier to prevent double Sanitation
    {
        prompt.second = PlayerbotLLMInterface::SanitizeForJson(prompt.second);
    }

    std::string startPattern, endPattern, deletePattern, splitPattern;
    startPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseStartPattern, placeholders);
    endPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseEndPattern, placeholders);
    deletePattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseDeletePattern, placeholders);
    splitPattern = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmResponseSplitPattern, placeholders);

    std::string json = PlayerbotTextMgr::GetReplacePlaceholders(sPlayerbotAIConfig.llmApiJson, jsonFill);

    json = PlayerbotTextMgr::GetReplacePlaceholders(json, placeholders);

    WorldSession* session = bot->GetSession();

    bool debug = bot->GetPlayerbotAI()->HasStrategy("debug llm", BotState::BOT_STATE_NON_COMBAT);

    uint32 lang = bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH;

    WorldPacket chatTemplate, emoteTemplate, systemTemplate = ChatReplyAction::GetPacketTemplate(SMSG_CHAT_RESTRICTED, CHAT_MSG_MONSTER_WHISPER, bot, GetMaster());
    if (botIstalking)
    {
        chatTemplate = ChatReplyAction::GetPacketTemplate(SMSG_CHAT_RESTRICTED, CHAT_MSG_SAY, bot, nullptr);
        emoteTemplate = ChatReplyAction::GetPacketTemplate(SMSG_CHAT_RESTRICTED, CHAT_MSG_EMOTE, bot, nullptr);
    }
    else
    {
        chatTemplate = ChatReplyAction::GetPacketTemplate(SMSG_CHAT_RESTRICTED, CHAT_MSG_MONSTER_SAY, unit, bot);
        emoteTemplate = ChatReplyAction::GetPacketTemplate(SMSG_CHAT_RESTRICTED, CHAT_MSG_MONSTER_EMOTE, unit, bot);
    }

    futPackets = std::async(std::launch::async, ChatReplyAction::GenerateResponsePackets, json, chatTemplate, emoteTemplate, systemTemplate, startPattern, endPattern, deletePattern, splitPattern, debug, 0u);

    if (!urand(0, 10))
        chatLine += urand(-2, 2) * 2;
    chatLine--;

    if (chatLine == 0)
        chatLine = -1;
    else
    {
        SET_AI_VALUE(std::string, "next rpg action", "rpg ai chat");
    }

    SET_AI_VALUE2(int32, "manual int", "rpg ai chat line", chatLine);

    return true;
}

bool RpgAIChatAction::Execute(Event& event)
{
    if (WaitForLines())
        return true;

    if (SpeakLine())
        return true;

    if (RequestNewLines())
        return true;

    return false;
}

void RpgAIChatAction::ManualChat(GuidPosition target, const std::string& line)
{  
    SET_AI_VALUE(GuidPosition, "rpg target", target);

    std::string llmContext = GAI_VALUE2(std::string, "global string", "llmcontext manual" + std::to_string(target.GetCounter()));

    if (line == "clear")
    {
        llmContext.clear();
        SET_GAI_VALUE2(std::string, "global string", "llmcontext manual" + std::to_string(target.GetCounter()), llmContext);
        bot->SendMessageToPlayer("<conversation restarted>");
        return;
    }
    else if (line == "undo")
    {
        Unit* unit = target.GetUnit(bot->GetInstanceId());
        uint32 lastBot = llmContext.rfind(bot->GetName() + std::string(":"));
        uint32 lastUnit = llmContext.rfind(unit->GetName() + std::string(":"));

        llmContext = llmContext.substr(0, std::max(lastBot,lastUnit));
        SET_GAI_VALUE2(std::string, "global string", "llmcontext manual" + std::to_string(target.GetCounter()), llmContext);
        bot->SendMessageToPlayer("<last message remove>");
        return;
    }
    else if (line == "impersonate")
    {
        SET_AI_VALUE2(int32, "manual int", "rpg ai chat line", 10);

        Unit* unit = target.GetUnit(bot->GetInstanceId());

        std::string unitLine = line.substr(12);

        if (line.find("*") == 0)
            unit->MonsterTextEmote(unitLine.c_str(), bot);
        else
            unit->MonsterSay(unitLine.c_str(), LANG_UNIVERSAL, bot);

        llmContext += std::string(" ") + bot->GetName() + std::string(":") + line;
        SET_GAI_VALUE2(std::string, "global string", "llmcontext manual" + std::to_string(target.GetCounter()), llmContext);
        return;
    }
    else if (line == "continue")
    {
        Unit* unit = target.GetUnit(bot->GetInstanceId());
        uint32 lastBot = llmContext.rfind(bot->GetName() + std::string(":"));
        uint32 lastUnit = llmContext.rfind(unit->GetName() + std::string(":"));

        if(lastBot < lastUnit)
            SET_AI_VALUE2(int32, "manual int", "rpg ai chat line", 11);
        else
            SET_AI_VALUE2(int32, "manual int", "rpg ai chat line", 12);
    }
    else
    {
        SET_AI_VALUE2(int32, "manual int", "rpg ai chat line", 11);

        if (line.find("*") == 0)
            bot->TextEmote(line);
        else
            bot->Say(line, LANG_UNIVERSAL);

        llmContext += std::string(" ") + bot->GetName() + std::string(":") + line;
    }

    SET_AI_VALUE(std::string, "manual string::llmcontext rpg", llmContext);
        

    RequestNewLines();

    futPackets.wait();

    WaitForLines();

    while (packets.size())
    {
        uint32 delay = packets.front().second;
        SpeakLine();

        if(packets.size())
            std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    }

    llmContext = AI_VALUE(std::string, "manual string::llmcontext rpg");
    SET_GAI_VALUE2(std::string, "global string", "llmcontext manual" + std::to_string(target.GetCounter()), llmContext);
}

bool RpgCraftAction::isUseful()
{
    if (rpg->InRange())
        return true;

    if (sPlayerbotAIConfig.livingEconomyOverhaul || sPlayerbotAIConfig.endgameEconomyAndResistance)
    {
        GuidPosition guidP = rpg->guidP();
        if (guidP.IsGameObject())
        {
            GameObject* go = guidP.GetGameObject(bot->GetInstanceId());
            GameObjectInfo const* goInfo = go ? go->GetGOInfo() : nullptr;
            if (go && goInfo && goInfo->type == GAMEOBJECT_TYPE_SPELL_FOCUS && goInfo->spellFocus.dist > 0)
                return go->IsWithinDistInMap(bot, static_cast<float>(goInfo->spellFocus.dist));
        }
    }

    return false;
}

bool RpgCraftAction::Execute(Event& event)
{
    rpg->BeforeExecute();

    constexpr uint32 COOKING_FIRE_FOCUS_ID = 4; // SpellFocusObject.dbc: 4 = Cooking Fire
    constexpr uint32 BASIC_CAMPFIRE_SPELL_ID = 818;

    GuidPosition targetGuidP = rpg->guidP();
    uint32 targetFocusId = 0;
    if (targetGuidP.IsGameObject())
    {
        if (GameObjectInfo const* goInfo = targetGuidP.GetGameObjectInfo())
        {
            if (goInfo->type == GAMEOBJECT_TYPE_SPELL_FOCUS)
                targetFocusId = goInfo->spellFocus.focusId;
        }
    }

    bool needsCookingFire = false;
    bool matchesTargetFocus = false;
    bool wantsForge = false;
    bool wantsAnvil = false;
    bool wantsTier1Anvil = false;
    bool wantsAlchemyLab = false;
    bool wantsMoonwell = false;
    for (uint32 spellId : AI_VALUE(std::vector<uint32>, "craft spells"))
    {
        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo || !pSpellInfo->RequiresSpellFocus)
            continue;

        if (!AI_VALUE2(bool, "can craft spell", spellId) || !AI_VALUE2(bool, "should craft spell", spellId))
            continue;

        if (targetFocusId && pSpellInfo->RequiresSpellFocus == targetFocusId)
            matchesTargetFocus = true;

        if (pSpellInfo->RequiresSpellFocus == COOKING_FIRE_FOCUS_ID)
            needsCookingFire = true;
        else
        {
            if (sPlayerbotAIConfig.endgameEconomyAndResistance)
            {
                if (pSpellInfo->RequiresSpellFocus == 663)
                    wantsAlchemyLab = true;
                else if (pSpellInfo->RequiresSpellFocus == 883)
                    wantsMoonwell = true;
            }
            if (sPlayerbotAIConfig.livingEconomyOverhaul)
            {
                if (pSpellInfo->RequiresSpellFocus == 3)
                    wantsForge = true;
                else if (pSpellInfo->RequiresSpellFocus == 1)
                {
                    wantsAnvil = true;
                    if (CraftSpellsValue::GetCraftMarketTier(spellId, bot) == 1u)
                        wantsTier1Anvil = true;
                }
            }
        }
    }

    GameObject* cookingFire = nullptr;
    if (needsCookingFire && bot->IsInWorld() && bot->GetMap())
    {
        MaNGOS::GameObjectFocusCheck goCheck(bot, COOKING_FIRE_FOCUS_ID);
        MaNGOS::GameObjectSearcher<MaNGOS::GameObjectFocusCheck> searcher(cookingFire, goCheck);
        Cell::VisitGridObjects(bot, searcher, bot->GetMap()->GetVisibilityDistance());

        if (!cookingFire && ai->HasSpell(BASIC_CAMPFIRE_SPELL_ID) &&
            (ai->HasCheat(BotCheatMask::item) || AI_VALUE2(uint32, "has reagents for", BASIC_CAMPFIRE_SPELL_ID) > 0))
        {
            if (bot->IsMoving())
                ai->StopMoving();

            if (!bot->IsStandState())
                bot->SetStandState(UNIT_STAND_STATE_STAND);

            if (ai->CanCastSpell(BASIC_CAMPFIRE_SPELL_ID, bot, 0))
            {
                uint32 duration = sPlayerbotAIConfig.globalCoolDown;
                if (ai->CastSpell(BASIC_CAMPFIRE_SPELL_ID, bot, nullptr, false, &duration))
                {
                    SetDuration(duration);
                    rpg->AfterExecute(true, true, "rpg craft");
                    return true;
                }
            }
        }
    }

    GameObject* nearbyStationGo = nullptr;
    if (!matchesTargetFocus && !cookingFire &&
        ((sPlayerbotAIConfig.livingEconomyOverhaul && (wantsForge || wantsAnvil)) ||
         (sPlayerbotAIConfig.endgameEconomyAndResistance && (wantsAlchemyLab || wantsMoonwell))) &&
        bot->IsInWorld() && bot->GetMap())
    {
        auto findNearbyFocus = [&](uint32 focusId) -> GameObject*
        {
            GameObject* go = nullptr;
            MaNGOS::GameObjectFocusCheck goCheck(bot, focusId);
            MaNGOS::GameObjectSearcher<MaNGOS::GameObjectFocusCheck> searcher(go, goCheck);
            Cell::VisitGridObjects(bot, searcher, bot->GetMap()->GetVisibilityDistance());
            return go;
        };

        if (wantsAlchemyLab)
            nearbyStationGo = findNearbyFocus(663);
        if (!nearbyStationGo && wantsMoonwell)
            nearbyStationGo = findNearbyFocus(883);
        if (!nearbyStationGo && wantsTier1Anvil)
            nearbyStationGo = findNearbyFocus(1);
        if (!nearbyStationGo && wantsForge)
            nearbyStationGo = findNearbyFocus(3);
        if (!nearbyStationGo && wantsAnvil)
            nearbyStationGo = findNearbyFocus(1);
    }

    Event craftEvent = (!matchesTargetFocus && cookingFire)
        ? Event("rpg action", chat->formatWorldobject(cookingFire))
        : ((!matchesTargetFocus && nearbyStationGo)
            ? Event("rpg action", chat->formatWorldobject(nearbyStationGo))
            : ActionEvent(event));

    bool const roguePoisonChain = (bot->getClass() == CLASS_ROGUE &&
        !sPlayerbotAIConfig.cheatFreePoisons &&
        ai->NeedsPoisonRestock());
    bool doAction = ai->DoSpecificAction(ActionName(), craftEvent, true);
    if (doAction &&
        (((sPlayerbotAIConfig.livingEconomyOverhaul || sPlayerbotAIConfig.endgameEconomyAndResistance) &&
          (matchesTargetFocus || nearbyStationGo != nullptr)) ||
         (roguePoisonChain && ai->NeedsPoisonRestock())))
    {
        ObjectGuid const curTarget = targetGuidP;
        if (curTarget != lastCraftTarget)
        {
            lastCraftTarget = curTarget;
            craftChainCount = 0;
        }

        uint8 const maxCraftChain = (matchesTargetFocus || nearbyStationGo != nullptr) ? 8u : 6u;
        if (craftChainCount < maxCraftChain)
        {
            ++craftChainCount;
            rpg->AfterExecute(doAction, true, "rpg craft");
        }
        else
        {
            craftChainCount = 0;
            rpg->AfterExecute(doAction, true);
        }
    }
    else
    {
        craftChainCount = 0;
        rpg->AfterExecute(doAction, true);
    }
    DoDelay();
    return doAction;
}

bool RpgTradeUsefulAction::IsTradingItem(uint32 entry)
{
    TradeData* trade = bot->GetTradeData();

    if (!trade)
        return false;

    for (uint8 i = 0; i < TRADE_SLOT_TRADED_COUNT; i++)
    {
        Item* tradeItem = trade->GetItem(TradeSlots(i));

        if (tradeItem && tradeItem->GetEntry() == entry)
            return true;;
    }

    return false;
}

bool RpgTradeUsefulAction::Execute(Event& event)
{
    rpg->BeforeExecute();

    GuidPosition guidP = AI_VALUE(GuidPosition, "rpg target");

    Player* player = guidP.GetPlayer();

    if (!player)
        return false;

    std::list<Item*> items = AI_VALUE(std::list<Item*>, "items useful to give");

    if (items.empty())
        return false;

    Item* item = items.front();

    std::ostringstream param;

    param << chat->formatWorldobject(player);
    param << " ";
    param << chat->formatItem(item);

    if (ai->IsRealPlayer() && !bot->GetTradeData()) //Start the trade from the other side to open the window
    {
        WorldPacket packet(CMSG_INITIATE_TRADE);
        packet << bot->GetObjectGuid();
        player->GetSession()->HandleInitiateTradeOpcode(packet);
    }

    if (!IsTradingItem(item->GetEntry()))
        ai->DoSpecificAction("trade", Event("rpg action", param.str().c_str()), true);

    bool isTrading = bot->GetTradeData();

    if (isTrading)
    {
        if (IsTradingItem(item->GetEntry())) //Did we manage to add the item to the trade?
        {
            if (bot->GetGroup() && bot->GetGroup()->IsMember(guidP))
                ai->TellPlayerNoFacing(GetMaster(), "You can use this " + chat->formatItem(item) + " better than me, " + player->GetName() + ".", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
            else
                bot->Say("You can use this " + chat->formatItem(item) + " better than me, " + player->GetName() + ".", (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));

            if (!urand(0, 4) || items.size() < 2) //Complete the trade if we have no more items to trade.
            {
                //bot->Say("End trade with" + chat->formatWorldobject(player), (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));
                WorldPacket p(CMSG_ACCEPT_TRADE, 4);
                p << uint32(bot->GetTradeData()->GetTraderData()->GetServerStateIndex()); // the version of the trader's offer the bot accepts
                bot->GetSession()->HandleAcceptTradeOpcode(p);
            }
        }
        //else
        //   bot->Say("Start trade with" + chat->formatWorldobject(player), (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));

        ai->SetActionDuration(sPlayerbotAIConfig.rpgDelay);
    }

    rpg->AfterExecute(isTrading, true, isTrading ? "rpg trade useful" : "rpg");

    DoDelay();

    return isTrading;
}

bool RpgEnchantAction::Execute(Event& event)
{
    rpg->BeforeExecute();

    GuidPosition guidP = AI_VALUE(GuidPosition, "rpg target");

    Player* player = guidP.GetPlayer();

    if (!player)
        return false;

    if (!ai->IsSafe(player))
        return false;

    std::list<Item*> items = AI_VALUE(std::list<Item*>, "items useful to enchant");

    if (items.empty())
        return false;

    std::vector<uint32> enchantSpells = AI_VALUE(std::vector<uint32>, "enchant spells");
    std::shuffle(enchantSpells.begin(), enchantSpells.end(), *GetRandomGenerator());

    uint32 targetSpecId = sRandomItemMgr.GetPlayerSpecId(player);
    Item* currentTradeItem = player->GetTradeData() ? player->GetTradeData()->GetItem(TRADE_SLOT_NONTRADED) : nullptr;

    struct EnchantCandidate
    {
        uint32 spellId;
        const SpellEntry* spellInfo;
        Item* item;
        uint32 gain;
        bool alreadyInTrade;
    };

    std::vector<EnchantCandidate> candidates;
    for (auto& spellId : enchantSpells)
    {
        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (!pSpellInfo)
            continue;

        if (sPlayerbotAIConfig.professionProgressionFixes)
        {
            if (!AI_VALUE2(bool, "can craft spell", spellId))
                continue;
        }
        else if (!AI_VALUE2(uint32, "has reagents for", spellId))
            continue;

        Item* item = PAI_VALUE2(Item*, "item for spell", spellId);
        if (!item || std::find(items.begin(), items.end(), item) == items.end())
            continue;

        uint32 enchant_id = pSpellInfo->EffectMiscValue[0];
        uint32 currentEnchantWeight = 0;
        if (item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT))
            currentEnchantWeight = sRandomItemMgr.CalculateEnchantWeight(player->getClass(), targetSpecId, item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT));

        uint32 newEnchantWeight = sRandomItemMgr.CalculateEnchantWeight(player->getClass(), targetSpecId, enchant_id);
        if (currentEnchantWeight >= newEnchantWeight)
            continue;

        candidates.push_back({ spellId, pSpellInfo, item, newEnchantWeight - currentEnchantWeight, item == currentTradeItem });
    }

    std::stable_sort(candidates.begin(), candidates.end(), [](const EnchantCandidate& a, const EnchantCandidate& b)
    {
        if (a.alreadyInTrade != b.alreadyInTrade)
            return a.alreadyInTrade > b.alreadyInTrade;
        return a.gain > b.gain;
    });

    for (const auto& candidate : candidates)
    {
        uint32 spellId = candidate.spellId;
        const SpellEntry* pSpellInfo = candidate.spellInfo;
        Item* item = candidate.item;

        std::ostringstream param;

        param << chat->formatWorldobject(bot);
        param << " ";
        param << chat->formatItem(item);

        ai->TellDebug(ai->GetMaster(), "enchanting" + param.str(), "debug rpg");

        if (player->isRealPlayer() && !player->GetTradeData()) //Start the trade from the other side to open the window
        {
            ai->TellDebug(ai->GetMaster(), "open trade window", "debug rpg");
            WorldPacket packet(CMSG_INITIATE_TRADE);
            packet << player->GetObjectGuid();
            bot->GetSession()->HandleInitiateTradeOpcode(packet);
        }

        if (!player->GetTradeData() || !player->GetTradeData()->HasItem(item->GetObjectGuid()))
        {
            if (player->GetPlayerbotAI())
            {
                ai->TellDebug(ai->GetMaster(), "starting trade", "debug rpg");
                player->GetPlayerbotAI()->DoSpecificAction("trade", Event("rpg action", param.str().c_str()), true);
            }
        }

        bool isTrading = bot->GetTradeData() != nullptr;

        if (isTrading)
        {
            if (player->GetTradeData() && player->GetTradeData()->GetItem(TRADE_SLOT_NONTRADED) == item) //Did we manage to add the item to the trade?
            {
                if (bot->IsMoving())
                    ai->StopMoving();

                ai->TellDebug(ai->GetMaster(), "set enchant spell", "debug rpg");
                Spell* spell = new Spell(bot, pSpellInfo, false);
                SpellCastTargets targets;
                targets.setTradeItemTarget(bot);

                SpellCastResult result = spell->SpellStart(&targets);
                bool didCast = (result == SPELL_CAST_OK || (result == SPELL_FAILED_DONT_REPORT && (targets.m_targetMask & TARGET_FLAG_TRADE_ITEM)))
                    && bot->GetTradeData() && bot->GetTradeData()->GetSpell() == spellId;

                if (!didCast)
                    continue;

                ai->TellDebug(ai->GetMaster(), "accept trade", "debug rpg");
                if (bot->GetGroup() && bot->GetGroup()->IsMember(guidP))
                    ai->TellPlayerNoFacing(GetMaster(), "Let me enchant this " + chat->formatItem(item) + " with " + chat->formatSpell(spellId) + " for you " + player->GetName() + ".", PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
                else
                    bot->Say("Let me enchant this " + chat->formatItem(item) + " with " + chat->formatSpell(spellId) + " for you " + player->GetName() + ".", (bot->GetTeam() == ALLIANCE ? LANG_COMMON : LANG_ORCISH));

                if (bot->GetTradeData() && bot->GetTradeData()->GetTraderData())
                {
                    WorldPacket p(CMSG_ACCEPT_TRADE, 4);
                    p << uint32(bot->GetTradeData()->GetTraderData()->GetServerStateIndex()); // the version of the trader's offer the bot accepts
                    bot->GetSession()->HandleAcceptTradeOpcode(p);
                }
            }

            ai->SetActionDuration(sPlayerbotAIConfig.rpgDelay);
        }

        rpg->AfterExecute(isTrading, true, isTrading ? "rpg enchant" : "rpg");

        DoDelay();

        return isTrading;
    }

    return false;
}

bool RpgDuelAction::isUseful()
{
    // do not offer duel in non pvp areas
    if (sPlayerbotAIConfig.IsInPvpProhibitedZone(sServerFacade.GetAreaId(bot)))
        return false;

    // Players can only fight a duel with each other outside (=not inside dungeons and not in capital cities)
    AreaTableEntry const* casterAreaEntry = GetAreaEntryByAreaID(sServerFacade.GetAreaId(bot));
    if (casterAreaEntry && !(casterAreaEntry->flags & AREA_FLAG_DUEL))
    {
        // Dueling isn't allowed here
        return false;
    }

    return true;
}

namespace
{
    std::mutex s_duelPairCooldownMutex;
    std::unordered_map<uint64, time_t> s_duelPairCooldownUntil;

    uint64 MakeDuelPairKey(uint32 a, uint32 b)
    {
        uint32 lo = std::min(a, b);
        uint32 hi = std::max(a, b);
        return (static_cast<uint64>(lo) << 32) | static_cast<uint64>(hi);
    }
}

bool RpgDuelAction::IsDuelPairOnCooldown(uint32 guidA, uint32 guidB)
{
    std::lock_guard<std::mutex> lock(s_duelPairCooldownMutex);
    auto it = s_duelPairCooldownUntil.find(MakeDuelPairKey(guidA, guidB));
    if (it == s_duelPairCooldownUntil.end())
        return false;
    return time(nullptr) < it->second;
}

void RpgDuelAction::MarkDuelPairCooldown(uint32 guidA, uint32 guidB, uint32 cooldownSec)
{
    std::lock_guard<std::mutex> lock(s_duelPairCooldownMutex);
    time_t const now = time(nullptr);
    if (s_duelPairCooldownUntil.size() > 512)
    {
        for (auto it = s_duelPairCooldownUntil.begin(); it != s_duelPairCooldownUntil.end(); )
        {
            if (it->second <= now)
                it = s_duelPairCooldownUntil.erase(it);
            else
                ++it;
        }
    }
    s_duelPairCooldownUntil[MakeDuelPairKey(guidA, guidB)] = now + static_cast<time_t>(cooldownSec);
}

bool RpgDuelAction::Execute(Event& event)
{
    GuidPosition guidP = AI_VALUE(GuidPosition, "rpg target");

    Player* player = guidP.GetPlayer();

    if (!player || bot->duel || player->duel || PossibleTargetsValue::IsHiddenFrom(player, bot))
        return false;

    if (IsDuelPairOnCooldown(bot->GetGUIDLow(), player->GetGUIDLow()))
        return false;

    bool started = ai->DoSpecificAction("cast", Event("rpg action", chat->formatWorldobject(player) + " 7266"), true);
    if (started)
        MarkDuelPairCooldown(bot->GetGUIDLow(), player->GetGUIDLow(), 120);
    return started;
}

bool RpgItemAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    GuidPosition guidP = AI_VALUE(GuidPosition, "rpg target"), objectGuidP;

    if (sServerFacade.isMoving(bot))
    {
        ai->StopMoving();
        rpg->AfterExecute(true, false, "rpg item");
        return true;
    }

    GameObject* gameObjectTarget = nullptr;
    Unit* unitTarget = nullptr;
    if (guidP.IsUnit())
    {
        unitTarget = guidP.GetUnit(bot->GetInstanceId());
    }
    else if (guidP.IsGameObject())
    {
        gameObjectTarget = guidP.GetGameObject(bot->GetInstanceId());
    }

    std::list<Item*> questItems = AI_VALUE2(std::list<Item*>, "inventory items", "quest");

    bool used = false;
    for (Item* item : questItems)
    {
        if (CanUseItemOn::CanUse(ai, item->GetProto()->ItemId, guidP))
        {
            if (gameObjectTarget)
            {
                used = UseItem(requester, item->GetEntry(), gameObjectTarget);
            }
            else
            {
                used = UseItem(requester, item->GetEntry(), unitTarget);
            }
        }
    }

    if (used && !GetDuration())
    {
        SetDuration(sPlayerbotAIConfig.globalCoolDown);
    }

    return used;
}

bool RpgSpellClickAction::Execute(Event& event)
{
    rpg->BeforeExecute();

    GuidPosition guidP = rpg->guidP();

        return false;
   
    bool result = ai->HandleSpellClick(guidP);
    
    rpg->AfterExecute(result);
    DoDelay();
    
    return result;
}

bool RpgBankDepositAction::Execute(Event& event)
{
    rpg->BeforeExecute();

    BankAction bankAction(ai);
    bool result = bankAction.AutoDeposit();

    rpg->AfterExecute(result, true);
    DoDelay();
    return result;
}

bool RpgBankWithdrawAction::Execute(Event& event)
{
    rpg->BeforeExecute();

    BankAction bankAction(ai);
    bool result = bankAction.AutoWithdraw();

    if (result)
        ai->DoSpecificAction("equip upgrades", event, true);

    rpg->AfterExecute(result, true);
    DoDelay();
    return result;
}

