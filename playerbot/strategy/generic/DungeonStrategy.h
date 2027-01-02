#pragma once
#include "playerbot/strategy/Strategy.h"
#include "playerbot/strategy/Trigger.h"
#include "playerbot/strategy/actions/MovementActions.h"

namespace ai
{
    struct ClassicDungeonProgressTarget
    {
        GameObject* go = nullptr;
        Creature* creature = nullptr;
        uint32 areaTriggerId = 0;
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        uint32 cooldownSeconds = 10;
        bool moveOnly = false;
        bool holdInPlace = false;

        bool IsValid() const { return go != nullptr || creature != nullptr || areaTriggerId != 0 || moveOnly || holdInPlace; }
    };

    struct ClassicDungeonCombatTarget
    {
        GameObject* go = nullptr;
        Creature* attackTarget = nullptr;
        uint32 cooldownSeconds = 6;

        bool IsValid() const { return go != nullptr || attackTarget != nullptr; }
    };

    class ClassicDungeonProgressTrigger : public Trigger
    {
    public:
        ClassicDungeonProgressTrigger(PlayerbotAI* ai) : Trigger(ai, "classic dungeon progress", 1) {}

        bool IsActive() override;

    private:
        time_t nextIdleScanTime = 0;
    };

    class ClassicDungeonProgressAction : public MovementAction
    {
    public:
        ClassicDungeonProgressAction(PlayerbotAI* ai) : MovementAction(ai, "classic dungeon progress") {}

        bool isUseful() override;
        bool Execute(Event& event) override;

        static ClassicDungeonProgressTarget FindProgressTarget(PlayerbotAI* ai);
    };

    class ClassicDungeonCombatTrigger : public Trigger
    {
    public:
        ClassicDungeonCombatTrigger(PlayerbotAI* ai) : Trigger(ai, "classic dungeon combat", 1) {}

        bool IsActive() override;
    };

    class ClassicDungeonCombatAction : public MovementAction
    {
    public:
        ClassicDungeonCombatAction(PlayerbotAI* ai) : MovementAction(ai, "classic dungeon combat") {}

        bool isUseful() override;
        bool Execute(Event& event) override;

        static ClassicDungeonCombatTarget FindCombatTarget(PlayerbotAI* ai);
    };

    class SyncDungeonStrategyAction : public Action
    {
    public:
        SyncDungeonStrategyAction(PlayerbotAI* ai) : Action(ai, "sync dungeon strategy") {}

        bool isUseful() override { return true; }
        bool Execute(Event& event) override;
    };

    class DungeonStrategy : public Strategy
    {
    public:
        DungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dungeon"; }

#ifdef GenerateBotHelp
        virtual std::string GetHelpName() { return "dungeon"; } //Must equal iternal name
        virtual std::string GetHelpDescription()
        {
            return "This strategy will enable and disable various dungeon and raid specific strategies as the bot enters and leaves.";
        }
        virtual std::vector<std::string> GetRelatedStrategies() { return {"onyxias lair", "molten core" }; }
#endif

    private:
        void InitCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitNonCombatTriggers(std::list<TriggerNode*>& triggers) override;
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override;
    };
}