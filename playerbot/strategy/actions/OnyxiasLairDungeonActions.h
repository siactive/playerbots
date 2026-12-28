#pragma once
#include "DungeonActions.h"
#include "AttackAction.h"
#include "ChangeStrategyAction.h"

namespace ai
{
    class OnyxiasLairEnableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        OnyxiasLairEnableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable onyxias lair strategy", "+onyxias lair") {}
    };

    class OnyxiasLairDisableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        OnyxiasLairDisableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable onyxias lair strategy", "-onyxias lair") {}
    };

    class OnyxiaEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        OnyxiaEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable onyxia fight strategy", "+onyxia") {}
    };

    class OnyxiaDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        OnyxiaDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable onyxia fight strategy", "-onyxia") {}
    };

    class OnyxiaPhase1TankPositionAction : public MovementAction
    {
    public:
        OnyxiaPhase1TankPositionAction(PlayerbotAI* ai) : MovementAction(ai, "onyxia phase 1 tank position") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class OnyxiaFlankPositionAction : public MovementAction
    {
    public:
        OnyxiaFlankPositionAction(PlayerbotAI* ai) : MovementAction(ai, "onyxia flank position") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class OnyxiaWhelpFocusAction : public AttackAction
    {
    public:
        OnyxiaWhelpFocusAction(PlayerbotAI* ai) : AttackAction(ai, "onyxia whelp focus") {}
        bool Execute(Event& event) override;
    };

    class OnyxiaFireballSpreadAction : public MovementAction
    {
    public:
        OnyxiaFireballSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "onyxia fireball spread") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class OnyxiaDodgeDeepBreathAction : public MovementAction
    {
    public:
        OnyxiaDodgeDeepBreathAction(PlayerbotAI* ai) : MovementAction(ai, "onyxia dodge deep breath") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class OnyxiaFearCounterAction : public Action
    {
    public:
        OnyxiaFearCounterAction(PlayerbotAI* ai) : Action(ai, "onyxia fear counter") {}
        bool isUsefulWhenStunned() override { return bot->getClass() == CLASS_WARRIOR && bot->HasSpell(18499); }
        bool Execute(Event& event) override;
    };

    class OnyxiaPhase3TauntAction : public MovementAction
    {
    public:
        OnyxiaPhase3TauntAction(PlayerbotAI* ai) : MovementAction(ai, "onyxia phase 3 taunt") {}
        bool Execute(Event& event) override;
    };
}
