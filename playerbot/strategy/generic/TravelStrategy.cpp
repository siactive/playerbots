
#include "playerbot/playerbot.h"
#include "TravelStrategy.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Maps/InstanceData.h"

using namespace ai;

namespace
{
    struct TravelCreatureEntryRangeCheck
    {
        WorldObject const* center;
        uint32 entry;
        float range;
        bool aliveOnly;

        bool operator()(Creature* creature) const
        {
            if (!creature || creature->GetEntry() != entry)
                return false;

            if (aliveOnly && !creature->IsAlive())
                return false;

            return center->IsWithinDistInMap(creature, range);
        }
    };

    bool HasCreatureEntryNearby(Player const* bot, uint32 entry, float range, bool aliveOnly)
    {
        if (!bot || !entry)
            return false;

        CreatureList result;
        TravelCreatureEntryRangeCheck check{ bot, entry, range, aliveOnly };
        MaNGOS::CreatureListSearcher<TravelCreatureEntryRangeCheck> searcher(result, check);
        Cell::VisitAllObjects(bot, searcher, range);
        return !result.empty();
    }
}

float TravelActionMultiplier::GetValue(Action* action)
{
    if (action == NULL) return 1.0f;

    bool hasTarget = AI_VALUE(bool, "travel target active");
    std::string name = action->getName();

    if (hasTarget && name.find("request") == 0)
    {
        if (name.find("guild meeting") != std::string::npos)
            return 1.0f;
        if (name.find("pvp defense") != std::string::npos)
            return 1.0f;
        if (name.find("reagent vendor") != std::string::npos)
            return 1.0f;
        if (name.find("guild order") != std::string::npos)
            return 1.0f;
        if (name.find("dungeon lfm") != std::string::npos)
            return 1.0f;

        return 0.0f;
    }

    // Keep Wailing Caverns squads inside the instance while the Disciple of Naralex escort is ready or active.
    if (Player* bot = ai->GetBot())
    {
        if (bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 43)
        {
            if (InstanceData* inst = bot->GetMap()->GetInstanceData())
            {
                uint32 const discipleState = inst->GetData(4);
                uint32 const mutanusState = inst->GetData(5);
                if ((discipleState == 4 /* SPECIAL */ || discipleState == 1 /* IN_PROGRESS */) &&
                    mutanusState != 3 /* DONE */)
                {
                    bool const skipForVerdan = (discipleState == 4 /* SPECIAL */) &&
                        bot->GetPositionZ() > -45.0f &&
                        HasCreatureEntryNearby(bot, 5775 /* Verdan the Everliving */, 120.0f, true);
                    bool const deadDisciplePresent = (discipleState == 1 /* IN_PROGRESS */) &&
                        !HasCreatureEntryNearby(bot, 3678 /* Disciple of Naralex */, 200.0f, true) &&
                        HasCreatureEntryNearby(bot, 3678 /* Disciple of Naralex */, 200.0f, false);

                    if (!skipForVerdan && !deadDisciplePresent)
                    {
                        if (name.find("request") == 0 ||
                            name == "choose travel target" ||
                            name == "choose group travel target" ||
                            name == "refresh travel target" ||
                            name == "travel" ||
                            name == "move to travel target")
                        {
                            return 0.0f;
                        }
                    }
                }
            }
        }
        else if (bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 33)
        {
            // Hold Shadowfang Keep travel while prisoner courtyard-door unlock or Fenrus Voidwalker spawn is pending.
            if (InstanceData* inst = bot->GetMap()->GetInstanceData())
            {
                bool const holdForPrisoner = (inst->GetData(2 /* TYPE_RETHILGORE */) == 3 /* DONE */ &&
                    inst->GetData(1 /* TYPE_FREE_NPC */) != 3 /* DONE */);
                bool const holdForVoidwalkers = (inst->GetData(3 /* TYPE_FENRUS */) == 3 /* DONE */ &&
                    inst->GetData(6 /* TYPE_VOIDWALKER */) < 4);

                if (holdForPrisoner || holdForVoidwalkers)
                {
                    if (name.find("request") == 0 ||
                        name == "choose travel target" ||
                        name == "choose group travel target" ||
                        name == "refresh travel target" ||
                        name == "travel" ||
                        name == "move to travel target")
                    {
                        return 0.0f;
                    }
                }
            }
        }
    }

    // While inside a dungeon with boss fighting enabled, try Boss before any overworld errands
    // or non-boss group/refresh fallbacks until Boss lookup explicitly marks "no active travel destinations".
    if (!hasTarget && AI_VALUE(bool, "in dungeon") && AI_VALUE(bool, "can fight boss"))
    {
        const std::string bossPurpose = std::to_string((uint32)TravelDestinationPurpose::Boss);
        if (!AI_VALUE2(bool, "no active travel destinations", bossPurpose))
        {
            Qualified* qualified = dynamic_cast<Qualified*>(action);
            const bool isBossRequest = (name == "request travel target") && qualified && qualified->getQualifier() == bossPurpose;
            if ((name.find("request") == 0 && !isBossRequest) ||
                name == "choose group travel target" ||
                name == "refresh travel target")
                return 0.0f;

            // Avoid spurious 60s NullTravelDestination cooldown before Boss lookup resolves.
            if (name == "reset travel target" &&
                AI_VALUE(TravelTarget*, "travel target")->GetStatus() != TravelStatus::TRAVEL_STATUS_PREPARE)
            {
                return 0.0f;
            }
        }
    }

    return 1.0f;
}

void TravelStrategy::InitNonCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new TravelActionMultiplier(ai));
}

NextAction** TravelStrategy::GetDefaultNonCombatActions()
{
    return NextAction::array(0, new NextAction("travel", 1.0f), NULL);
}

void TravelStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    //The way these actions work:
    //One of these request target actions will trigger and start fetching destinations. 
    //While fetching no other travel action will be usefull except choose travel target.
    //Choose travel target will wait for the fetching to complete and then set a new target.
    //If no target was found the request action is marked as no targets found and can no longer trigger until reset.
    //The next request action will then trigger until a good target is found.
    //If no targets are found reset will clear all actions and start from the top.

    //All the standard choose travel target actions using either a specific val trigger or a generic purpose trigger.
    const std::vector<std::tuple<std::string, TravelDestinationPurpose, float>> PurposeActions =
    {
        {"val::and::{in dungeon,need travel purpose::" + std::to_string((uint32)TravelDestinationPurpose::Boss) + "}", TravelDestinationPurpose::Boss, 6.96f},
        {"",TravelDestinationPurpose::AH, 6.95f},                                                //See isAllowed  90%
        {"",TravelDestinationPurpose::Vendor, 6.94f},                                                          // 90%
        {"",TravelDestinationPurpose::Repair, 6.93f},                                                          // 90%
        {"val::and::{should get money,can get mail,should get mail}", TravelDestinationPurpose::Mail, 6.79f},  //100%
        {sPlayerbotAIConfig.livingEconomyOverhaul ? "" : "val::or::{should bank deposit,should bank withdraw}", TravelDestinationPurpose::Bank, 6.78f},    //100%
        {"val::should get money", TravelDestinationPurpose::Grind, 6.77f},                                     // 90%
        {"",TravelDestinationPurpose::Mail, 6.6f},                                                             // 30%
        {"",TravelDestinationPurpose::GatherMining, (sPlayerbotAIConfig.livingEconomyOverhaul && sPlayerbotAIConfig.safeTravelAndGraduation) ? 6.58f : 6.5f},                                                     // 90%/40% in group
        {"",TravelDestinationPurpose::GatherSkinning, 6.5f},                                                   // 90%/40% in group
        {"",TravelDestinationPurpose::GatherHerbalism, (sPlayerbotAIConfig.livingEconomyOverhaul && sPlayerbotAIConfig.safeTravelAndGraduation) ? 6.58f : 6.5f},                                                  // 90%/40% in group
        {"",TravelDestinationPurpose::GatherFishing, 6.5f},                                                    // 90%/40% in group
        {"",TravelDestinationPurpose::Boss, 6.4f},                                                             // 50%
        {"",TravelDestinationPurpose::Explore, 6.29f},                                                         // 10%
        {"",TravelDestinationPurpose::GenericRpg, 6.28f},                                                      // 50%
        {"",TravelDestinationPurpose::Grind, 6.27f},                                                           // 100%
    };

    for (auto& [condition, purpose, relevance] : PurposeActions)
    {
        std::string trigger = condition.empty() ? "val::need travel purpose::" + std::to_string((uint32)purpose) : condition;
        triggers.push_back(new TriggerNode(
            trigger,
            NextAction::array(0, new NextAction("request travel target::" + std::to_string((uint32)purpose), relevance), NULL)));
    }

    //Specific named exceptions
    const std::vector<std::tuple<std::string, std::string, float>> StringActions =
    {
        {"val::should travel named::trainer class","request named travel target::trainer class", 6.89f},      // See isAllowed   25%
        //{"val::should travel named::trainer pet","request named travel target::trainer pet", 6.88f},        // 25%
        {"val::should travel named::trainer mount","request named travel target::trainer mount", 6.87f},      // 25%
        {"val::should travel named::mount","request named travel target::mount", 6.86f},                      // 25%
        {"val::should travel named::pvp vendor","request named travel target::pvp vendor", 6.855f},           // PvP Honor/BG gear upgrade
        {"val::should travel named::city","request named travel target::city", 6.85f},                        // 10%
        {"val::and::{has strategy::rpg quest,has focus travel target}","request quest travel target", 6.84f}, //100%
        {"val::should travel named::pvp","request named travel target::pvp", 6.83f},                          // WorldPvp.RollChance
        {"val::should travel named::pvp defense","request named travel target::pvp defense", 6.97f},        //100% (defense response)
        {"val::should travel named::guild meeting","request named travel target::guild meeting", 6.96f},      //100%
        {"val::should travel named::reagent vendor","request named travel target::reagent vendor", 6.955f},   //100%
        {"val::should travel named::guild order","request named travel target::guild order", 6.95f},          //100%
        {"val::should travel named::dungeon lfm","request named travel target::dungeon lfm", 6.958f},          //100% (Capital-City LFM squad dispatch)
        {"val::and::{has strategy::rpg quest,should get money}", "request quest travel target", 6.78f},       // 90%
        {"val::not::travel target active","refresh travel target", 6.7f},                                     // 90%
        {"val::not::travel target active","choose group travel target", 6.65f},                               // 50%
        {"val::should travel named::bg mark turnin","request named travel target::bg mark turnin", 6.81f},
        {"val::should travel named::trainer trade","request named travel target::trainer trade", sPlayerbotAIConfig.livingEconomyOverhaul ? 6.80f : 6.51f},      // 25%
        {"val::should travel named::skill book vendor","request named travel target::skill book vendor", 6.79f},
        {"val::should travel named::craft station","request named travel target::craft station", 6.75f},
        {"val::has strategy::rpg quest", "request quest travel target", sPlayerbotAIConfig.safeTravelAndGraduation ? 6.55f : 6.3f}                                 // 95%
    };

    for (auto& [trigger, action, relevance] : StringActions)
    {
        triggers.push_back(new TriggerNode(
            trigger,
            NextAction::array(0, new NextAction(action, relevance), NULL)));
    }

    triggers.push_back(new TriggerNode(
        "val::not::travel target active",
        NextAction::array(0, new NextAction("choose travel target", 6.98f), NULL)));

    triggers.push_back(new TriggerNode(
        "val::not::travel target active",
        NextAction::array(0, new NextAction("reset travel target", 6.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "has nearby quest taker",
        NextAction::array(0, new NextAction("reset travel target", 6.99f), NULL)));

    triggers.push_back(new TriggerNode(
        "val::travel target ready",
        NextAction::array(0, new NextAction("check mount state", 1), new NextAction("move to travel target", 1), NULL)));

    triggers.push_back(new TriggerNode(
        "val::travel target traveling",
        NextAction::array(0, new NextAction("check mount state", 1), new NextAction("move to travel target", 1), NULL)));

    triggers.push_back(new TriggerNode(
        "often",
        NextAction::array(0, new NextAction("travel", 1), NULL)));
}

void TravelOnceStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{   
    triggers.push_back(new TriggerNode(
        "val::travel target traveling",
        NextAction::array(0, new NextAction("check mount state", 1), new NextAction("move to travel target", 1), NULL)));
}