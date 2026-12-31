#pragma once

#include "MovementActions.h"
#include "AttackAction.h"
#include "BattleGround/BattleGround.h"
#include "BattleGround/BattleGroundMgr.h"
#include "BattleGround/BattleGroundWS.h"
#include "BattleGround/BattleGroundAB.h"
#ifndef MANGOSBOT_ZERO
#include "BattleGround/BattleGroundEY.h"
#endif
#ifdef MANGOSBOT_TWO
#include "BattleGround/BattleGroundIC.h"
#include "BattleGround/BattleGroundSA.h"
#endif
#include "CheckMountStateAction.h"

using namespace ai;

#define SPELL_CAPTURE_BANNER 21651

typedef void(*BattleBotWaypointFunc) ();

// from vmangos
struct BattleBotWaypoint
{
    BattleBotWaypoint(float x_, float y_, float z_, BattleBotWaypointFunc func) :
        x(x_), y(y_), z(z_), pFunc(func) {};
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    BattleBotWaypointFunc pFunc = nullptr;
};

typedef std::vector<BattleBotWaypoint> BattleBotPath;

extern std::vector<BattleBotPath*> const vPaths_WS;
extern std::vector<BattleBotPath*> const vPaths_AB;
extern std::vector<BattleBotPath*> const vPaths_AV;
extern std::vector<BattleBotPath*> const vPaths_EY;
extern std::vector<BattleBotPath*> const vPaths_IC;

class BGTactics : public MovementAction
{
public:
    BGTactics(PlayerbotAI* ai, std::string name = "bg tactics") : MovementAction(ai, name) {}

#ifdef GenerateBotHelp
        virtual std::string GetHelpName() { return "bg tactics"; }
        virtual std::string GetHelpDescription()
        {
            return "This action handles the bot's tactical movement in battlegrounds.\n"
                   "It includes pathfinding for objectives, flag handling, and strategic positioning.\n"
                   "Supports WSG, AB, AV, EY, and IC battlegrounds with specialized waypoints.";
        }
        virtual std::vector<std::string> GetUsedActions() { return {}; }
        virtual std::vector<std::string> GetUsedValues() { return {}; }
#endif 
    virtual bool Execute(Event& event) override;
    static void ClearBotObjective(uint32 botGuidLow);
private:
    bool SelectAvObjectiveAlliance(WorldLocation& objectiveLocation);
    bool SelectAvObjectiveHorde(WorldLocation& objectiveLocation);
    bool SelectAvNearbyDefendObjective(WorldLocation& objectiveLocation);
    bool SelectAvElementalObjective(WorldLocation& objectiveLocation);
    bool SelectAvWarMachineObjective(WorldLocation& objectiveLocation);
    bool SetAvNearbyDefendObjective(WorldLocation const& defendLocation);
    bool moveToStart(bool force = false);
    bool selectObjective(bool reset = false);
    bool moveToObjective();
    bool selectObjectiveWp(std::vector<BattleBotPath*> const& vPaths);
    bool moveToObjectiveWp(BattleBotPath* const& currentPath, uint32 currentPoint, bool reverse = false);
    bool startNewPathBegin(std::vector<BattleBotPath*> const& vPaths);
    bool startNewPathFree(std::vector<BattleBotPath*> const& vPaths);
    bool resetObjective();
    bool wsgPaths();
    bool wsgRoofJump();
    bool eotsJump();
    bool atFlag(std::vector<BattleBotPath*> const& vPaths, std::vector<uint32> const& vFlagIds);
    bool CheckFlagAv();
    bool flagTaken();
    bool teamFlagTaken();
    bool canWsgPusherCombatAdvance();
    bool shouldWsgEscortFc(BattleGroundWS* wsBg, Player* teamFC, Player* enemyFC) const;
    bool protectFC();
    bool useBuff();
    uint32 getDefendersCount(Position point, float range, bool combat = true);
    bool IsLockedInsideKeep();
};

class ArenaTactics : public MovementAction
{
public:
    ArenaTactics(PlayerbotAI* ai, std::string name = "arena tactics") : MovementAction(ai, name) {}

#ifdef GenerateBotHelp
        virtual std::string GetHelpName() { return "arena tactics"; }
        virtual std::string GetHelpDescription()
        {
            return "This action handles the bot's movement strategy in arenas.\n"
                   "Focuses on controlling the center of the arena and maintaining optimal positioning.";
        }
        virtual std::vector<std::string> GetUsedActions() { return {}; }
        virtual std::vector<std::string> GetUsedValues() { return {}; }
#endif 
    virtual bool Execute(Event& event) override;
private:
    bool moveToCenter(BattleGround *bg);
};

namespace ai
{
    class AvLootInsigniaAction : public MovementAction
    {
    public:
        AvLootInsigniaAction(PlayerbotAI* ai) : MovementAction(ai, "av loot insignia") {}
        virtual bool Execute(Event& event) override;
    };

    class AvLootMineCrateAction : public MovementAction
    {
    public:
        AvLootMineCrateAction(PlayerbotAI* ai) : MovementAction(ai, "av loot mine") {}
        virtual bool Execute(Event& event) override;
    };

    class AvTurnInAction : public MovementAction
    {
    public:
        AvTurnInAction(PlayerbotAI* ai) : MovementAction(ai, "av turnin") {}
        virtual bool Execute(Event& event) override;
    };

    class AvRecallTrinketAction : public Action
    {
    public:
        AvRecallTrinketAction(PlayerbotAI* ai) : Action(ai, "av recall trinket") {}
        virtual bool Execute(Event& event) override;
    };

    class AvElementalRitualHoldAction : public Action
    {
    public:
        AvElementalRitualHoldAction(PlayerbotAI* ai) : Action(ai, "av elemental ritual hold") {}
        virtual bool Execute(Event& event) override;
        virtual bool isPossible() override { return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST); }
    };

    class AvElementalRitualAction : public MovementAction
    {
    public:
        AvElementalRitualAction(PlayerbotAI* ai) : MovementAction(ai, "av elemental ritual") {}
        virtual bool Execute(Event& event) override;
        virtual bool isPossible() override { return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST); }
    };

    class AvElementalEngageAction : public AttackAction
    {
    public:
        AvElementalEngageAction(PlayerbotAI* ai) : AttackAction(ai, "av elemental engage") {}
        virtual bool Execute(Event& event) override;
    };

    class AvBeaconAction : public MovementAction
    {
    public:
        AvBeaconAction(PlayerbotAI* ai) : MovementAction(ai, "av beacon") {}
        virtual bool Execute(Event& event) override;
        virtual bool isPossible() override { return !bot->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_CLIENT_CONTROL_LOST); }
    };

    class AvWcRescueAction : public MovementAction
    {
    public:
        AvWcRescueAction(PlayerbotAI* ai) : MovementAction(ai, "av wc rescue") {}
        virtual bool Execute(Event& event) override;
    };

    class AvCavalryTameAction : public MovementAction
    {
    public:
        AvCavalryTameAction(PlayerbotAI* ai) : MovementAction(ai, "av cavalry tame") {}
        virtual bool Execute(Event& event) override;
    };
}
