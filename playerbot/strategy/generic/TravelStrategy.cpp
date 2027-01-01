
#include "playerbot/playerbot.h"
#include "TravelStrategy.h"
#include "playerbot/CapitalDungeonLfmMgr.h"
#include "playerbot/strategy/generic/RuinsOfAhnqirajDungeonStrategies.h"
#include "playerbot/TravelMgr.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Maps/BotSenseState.h"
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
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        return !result.empty();
    }

    struct TravelGoEntryRangeCheck
    {
        WorldObject const* center;
        uint32 entry;
        float range;
        bool closedOnly;

        bool operator()(GameObject* go) const
        {
            if (!go || go->GetEntry() != entry || !sServerFacade.isSpawned(go))
                return false;

            if (closedOnly && go->GetGoState() == GO_STATE_ACTIVE)
                return false;

            return center->IsWithinDistInMap(go, range);
        }
    };

    bool HasGameObjectEntryNearby(Player const* bot, uint32 entry, float range, bool closedOnly)
    {
        if (!bot || !entry)
            return false;

        GameObjectList result;
        TravelGoEntryRangeCheck check{ bot, entry, range, closedOnly };
        MaNGOS::GameObjectListSearcher<TravelGoEntryRangeCheck> searcher(result, check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        return !result.empty();
    }

    bool ShouldHoldDungeonTravelForEvent(Player* bot)
    {
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || !bot->GetMap() || !bot->GetMap()->IsDungeon())
            return false;

        InstanceData* inst = bot->GetMap()->GetInstanceData();
        if (!inst)
            return false;

        constexpr uint32 kEncNotStarted = 0;
        constexpr uint32 kEncInProgress = 1;
        constexpr uint32 kEncDone = 3;
        constexpr uint32 kEncSpecial = 4;

        switch (bot->GetMapId())
        {
            case 43: // Wailing Caverns: Disciple of Naralex escort
            {
                uint32 const discipleState = inst->GetData(4);
                uint32 const mutanusState = inst->GetData(5);
                if ((discipleState == kEncSpecial || discipleState == kEncInProgress) &&
                    mutanusState != kEncDone)
                {
                    bool const skipForVerdan = (discipleState == kEncSpecial) &&
                        bot->GetPositionZ() > -45.0f &&
                        HasCreatureEntryNearby(bot, 5775 /* Verdan the Everliving */, 120.0f, true);
                    bool const deadDisciplePresent = (discipleState == kEncInProgress) &&
                        !HasCreatureEntryNearby(bot, 3678 /* Disciple of Naralex */, 200.0f, true) &&
                        HasCreatureEntryNearby(bot, 3678 /* Disciple of Naralex */, 200.0f, false);
                    return !skipForVerdan && !deadDisciplePresent;
                }
                return false;
            }
            case 33: // Shadowfang Keep: Prisoner door unlock / Fenrus Voidwalker spawn
            {
                bool const holdForPrisoner = (inst->GetData(2 /* TYPE_RETHILGORE */) == kEncDone &&
                    inst->GetData(1 /* TYPE_FREE_NPC */) != kEncDone);
                bool const holdForVoidwalkers = (inst->GetData(3 /* TYPE_FENRUS */) == kEncDone &&
                    inst->GetData(6 /* TYPE_VOIDWALKER */) < 4);
                return holdForPrisoner || holdForVoidwalkers;
            }
            case 36: // The Deadmines: Sneed eject (642 -> 643) & post-Gilnid Gunpowder/Cannon blast
            {
                if (inst->GetData(0 /* TYPE_RHAHKZOR */) == kEncDone &&
                    inst->GetData(1 /* TYPE_SNEED */) != kEncDone)
                {
                    bool const shredderDeadNear =
                        !HasCreatureEntryNearby(bot, 642 /* Sneed's Shredder */, 45.0f, true) &&
                        HasCreatureEntryNearby(bot, 642 /* Sneed's Shredder */, 45.0f, false);
                    bool const sneedAlive = HasCreatureEntryNearby(bot, 643 /* Sneed */, 250.0f, true);
                    if (shredderDeadNear || sneedAlive)
                        return true;
                }
                if (inst->GetData(2 /* TYPE_GILNID */) == kEncDone &&
                    inst->GetData(3 /* TYPE_IRON_CLAD_DOOR */) != kEncDone)
                {
                    return true;
                }
                return false;
            }
            case 48: // Blackfathom Deeps: 4-shrine Aku'mai wave event after Kelris
                return inst->GetData(1 /* TYPE_KELRIS */) == kEncDone &&
                       inst->GetData(2 /* TYPE_SHRINE */) != kEncDone;
            case 90: // Gnomeregan: Blastmaster Emi Shortfuse Grubbis escort
                return inst->GetData(1 /* TYPE_GRUBBIS */) == kEncInProgress;
            case 129: // Razorfen Downs: Tuten'kash 3-wave gong event
                return inst->GetData(0 /* TYPE_TUTEN_KASH */) == kEncInProgress;
            case 70: // Uldaman: Stone Keepers & Archaedas awakening events
                return inst->GetData(1 /* TYPE_ALTAR_EVENT */) == kEncInProgress ||
                       inst->GetData(2 /* TYPE_ARCHAEDAS */) == kEncInProgress ||
                       inst->GetData(2 /* TYPE_ARCHAEDAS */) == kEncSpecial;
            case 189: // Scarlet Monastery: hold Cathedral wing during Mograine & Whitemane event
                return CapitalDungeonLfmMgr::InferPhysicalDungeonWing(189, bot->GetPositionX(), bot->GetPositionY()) == 4 &&
                       (inst->GetData(1 /* TYPE_MOGRAINE_AND_WHITE_EVENT */) == kEncInProgress ||
                        inst->GetData(1 /* TYPE_MOGRAINE_AND_WHITE_EVENT */) == kEncSpecial);
            case 209: // Zul'Farrak: Pyramid defense & Weegli blasting GO_END_DOOR
            {
                uint32 const pyramid = inst->GetData(8 /* TYPE_PYRAMID_EVENT */);
                if (pyramid == kEncInProgress)
                    return true;
                if (pyramid == kEncDone &&
                    HasGameObjectEntryNearby(bot, 146084 /* GO_END_DOOR */, 250.0f, true) &&
                    HasCreatureEntryNearby(bot, 7607 /* Weegli Blastfuse */, 250.0f, true))
                    return true;
                return false;
            }
            case 109: // Sunken Temple: mid-sequence Atal'alarion lower statue ring
                return inst->GetData(0 /* TYPE_ATALARION */) == kEncNotStarted &&
                       bot->GetPositionZ() < -140.0f &&
                       HasGameObjectEntryNearby(bot, 148883 /* GO_ATALAI_LIGHT */, 110.0f, false);
            case 230: // Blackrock Depths: Ring of Law / Tomb of the Seven
                return inst->GetData(1 /* TYPE_RING_OF_LAW */) == kEncInProgress ||
                       inst->GetData(4 /* TYPE_TOMB_OF_SEVEN */) == kEncInProgress;
            case 229: // Blackrock Spire: Solakar Flamewreath / Rend Stadium
                return inst->GetData(2 /* TYPE_FLAMEWREATH */) == kEncInProgress ||
                       inst->GetData(3 /* TYPE_STADIUM */) == kEncInProgress;
            case 429: // Dire Maul East: Ironbark walking to open Conservatory Door
                return bot->GetPositionY() < -100.0f &&
                       inst->GetData(1 /* TYPE_ZEVRIM */) == kEncDone &&
                       inst->GetData(2 /* TYPE_IRONBARK */) != kEncDone;
            case 289: // Scholomance: Gandling spawned after all 6 room bosses die
                return inst->GetData(3 /* TYPE_MALICIA */) == kEncDone &&
                       inst->GetData(4 /* TYPE_THEOLEN */) == kEncDone &&
                       inst->GetData(5 /* TYPE_POLKELT */) == kEncDone &&
                       inst->GetData(6 /* TYPE_RAVENIAN */) == kEncDone &&
                       inst->GetData(7 /* TYPE_ALEXEI_BAROV */) == kEncDone &&
                       inst->GetData(8 /* TYPE_ILLUCIA_BAROV */) == kEncDone &&
                       inst->GetData(9 /* TYPE_GANDLING */) != kEncDone;
            case 329: // Stratholme: Slaughter Square Ramstein / Undead / 60s Black Guards wave
            {
                uint32 const ramstein = inst->GetData(4 /* TYPE_RAMSTEIN */);
                return ramstein == kEncInProgress ||
                       ramstein == kEncSpecial ||
                       (ramstein == kEncDone && inst->GetData(8 /* TYPE_BLACK_GUARDS */) != kEncDone);
            }
            case 469: // Blackwing Lair: Vaelastrasz 36s speech & Nefarian Phase 1 (42 Drakonids + 5s landing)
            {
                if (!sPlayerbotAIConfig.classicRaidMechanics)
                    return false;
                if (inst->GetData(7 /* TYPE_NEFARIAN */) == kEncInProgress)
                    return true;
                if (inst->GetData(0 /* TYPE_RAZORGORE */) == kEncDone &&
                    inst->GetData(1 /* TYPE_VAELASTRASZ */) != kEncDone)
                {
                    uint32 const vaelState = inst->GetData(1 /* TYPE_VAELASTRASZ */);
                    if (vaelState == kEncInProgress)
                        return true;
                    CreatureList vaels;
                    TravelCreatureEntryRangeCheck check{ bot, 13020, 60.0f, true };
                    MaNGOS::CreatureListSearcher<TravelCreatureEntryRangeCheck> searcher(vaels, check);
                    Cell::VisitAllObjects(bot, searcher, 60.0f, ai::IsInParallelBotSense());
                    for (Creature* vael : vaels)
                    {
                        if (vael && !sServerFacade.IsHostileTo(vael, bot) &&
                            (vaelState == kEncSpecial || bot->IsWithinDistInMap(vael, 40.0f)))
                            return true;
                    }
                }
                return false;
            }
            case 309: // Zul'Gurub: Arlokk stealth / vanish / gong event & Mandokir speaker event
            {
                if (!sPlayerbotAIConfig.classicRaidMechanics)
                    return false;
                return inst->GetData(4 /* TYPE_ARLOKK */) == kEncInProgress ||
                       inst->GetData(6 /* TYPE_MANDOKIR */) == kEncInProgress;
            }
            case 509: // Ruins of Ahn'Qiraj: Rajaxx 8-wave gauntlet & Andorov intro march
                return ai::RuinsOfAhnqiraj::ShouldHoldDungeonTravelForAq20Event(bot);
            case 531: // Temple of Ahn'Qiraj: Twin Emperors intro & C'Thun P1->P2 transition / active fight
            {
                if (!sPlayerbotAIConfig.classicRaidMechanics)
                    return false;
                return inst->GetData(9 /* TYPE_TWINS_INTRO */) == kEncInProgress ||
                       inst->GetData(8 /* TYPE_CTHUN */) == kEncInProgress;
            }
            case 533: // Naxxramas: Sapphiron 22s spawn & Kel'Thuzad Phase 1 (325s while 15990 uninteractible/immune)
            {
                if (!sPlayerbotAIConfig.classicRaidMechanics)
                    return false;
                if (inst->GetData(13 /* TYPE_SAPPHIRON */) == kEncSpecial)
                    return true;
                if (inst->GetData(14 /* TYPE_KELTHUZAD */) == kEncInProgress)
                {
                    CreatureList kts;
                    TravelCreatureEntryRangeCheck check{ bot, 15990, 150.0f, true };
                    MaNGOS::CreatureListSearcher<TravelCreatureEntryRangeCheck> searcher(kts, check);
                    Cell::VisitAllObjects(bot, searcher, 150.0f, ai::IsInParallelBotSense());
                    for (Creature* kt : kts)
                    {
                        if (kt && kt->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE_TO_PLAYER))
                            return true;
                    }
                }
                return false;
            }
            default:
                return false;
        }
    }
}

float TravelActionMultiplier::GetValue(Action* action)
{
    if (action == NULL) return 1.0f;

    bool hasTarget = AI_VALUE(bool, "travel target active");
    std::string name = action->getName();

    if (name.find("request") == 0)
    {
        std::string qualifier;
        if (Qualified* qualified = dynamic_cast<Qualified*>(action))
            qualifier = qualified->getQualifier();

        GoalKind candKind = GoalKind::None;
        GoalTier candTier = GoalTier::IdleOrWander;
        TravelMgr::ClassifyTravelRequestGoal(ai, name, qualifier, candKind, candTier);

        if (hasTarget)
        {
            if (candTier < GoalTier::SkillBookOrMount)
                return 0.0f;

            if (TravelTarget* curTarget = AI_VALUE(TravelTarget*, "travel target"))
            {
                if (curTarget->GetStatus() == TravelStatus::TRAVEL_STATUS_PREPARE)
                    return 0.0f;

                GoalKind curKind = GoalKind::None;
                GoalTier curTier = GoalTier::IdleOrWander;
                TravelMgr::ClassifyTravelTargetGoal(ai, curTarget, curKind, curTier);
                if (curKind == candKind && curTier >= candTier)
                    return 0.0f;
            }

            if (!ai->CanAcquireGoalLease(candTier, candKind))
                return 0.0f;

            GoalTier const activeTier = ai->GetActiveGoalTier();
            if (candTier > activeTier || ai->HasGoalLease(candKind))
                return 1.0f;

            return 0.0f;
        }
        else if (!ai->HasRealPlayerMaster())
        {
            if (!ai->CanAcquireGoalLease(candTier, candKind))
                return 0.0f;
        }
    }

    // Keep dungeon squads inside/in-place during active Classic progression events, escorts, and wave timers.
    if (ShouldHoldDungeonTravelForEvent(ai->GetBot()))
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
        {sPlayerbotAIConfig.livingEconomyOverhaul
            ? ("val::and::{need travel purpose::" + std::to_string((uint32)TravelDestinationPurpose::Repair) + ",not::group and::can fight equal}")
            : "val::manual bool::never_urgent_repair", TravelDestinationPurpose::Repair, 6.962f},
        {"",TravelDestinationPurpose::AH, 6.95f},                                                //See isAllowed  90%
        {"",TravelDestinationPurpose::Vendor, 6.94f},                                                          // 90%
        {"",TravelDestinationPurpose::Repair, 6.93f},                                                          // 90%
        {"val::and::{should get money,can get mail,should get mail}", TravelDestinationPurpose::Mail, 6.79f},  //100%
        {sPlayerbotAIConfig.livingEconomyOverhaul ? "" : "val::or::{should bank deposit,should bank withdraw}", TravelDestinationPurpose::Bank, 6.78f},    //100%
        {"val::should get money", TravelDestinationPurpose::Grind, 6.77f},                                     // 90%
        {"",TravelDestinationPurpose::Mail, sPlayerbotAIConfig.livingEconomyOverhaul ? 6.82f : 6.6f},          // 85% under LivingEconomyOverhaul (30% upstream)
        {"",TravelDestinationPurpose::GatherMining, (sPlayerbotAIConfig.livingEconomyOverhaul && sPlayerbotAIConfig.safeTravelAndGraduation) ? 6.58f : 6.5f},                                                     // 90%/40% in group
        {"",TravelDestinationPurpose::GatherSkinning, 6.5f},                                                   // 90%/40% in group
        {"",TravelDestinationPurpose::GatherHerbalism, (sPlayerbotAIConfig.livingEconomyOverhaul && sPlayerbotAIConfig.safeTravelAndGraduation) ? 6.58f : 6.5f},                                                  // 90%/40% in group
        {"",TravelDestinationPurpose::GatherFishing, (sPlayerbotAIConfig.livingEconomyOverhaul && sPlayerbotAIConfig.safeTravelAndGraduation) ? 6.57f : 6.5f},                                                    // 90%/40% in group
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
        {"val::should travel named::raid lfm","request named travel target::raid lfm", 6.965f},            //100% (Autonomous Raid LFM dispatch)
        {"val::should travel named::dungeon lfm","request named travel target::dungeon lfm", 6.958f},          //100% (Capital-City LFM squad dispatch)
        {"val::and::{has strategy::rpg quest,should get money}", "request quest travel target", 6.78f},       // 90%
        {"val::not::travel target active","refresh travel target", 6.7f},                                     // 90%
        {"val::not::travel target active","choose group travel target", 6.65f},                               // 50%
        {"val::should travel named::bg mark turnin","request named travel target::bg mark turnin", 6.81f},
        {"val::should travel named::trainer trade","request named travel target::trainer trade", sPlayerbotAIConfig.livingEconomyOverhaul ? 6.80f : 6.51f},      // 25%
        {"val::should travel named::skill book vendor","request named travel target::skill book vendor", sPlayerbotAIConfig.livingEconomyOverhaul ? 6.91f : 6.79f},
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