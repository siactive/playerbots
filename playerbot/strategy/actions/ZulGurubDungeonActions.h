#pragma once
#include "DungeonActions.h"
#include "ChangeStrategyAction.h"
#include "MovementActions.h"

namespace ai
{
    class ZulGurubEnableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        ZulGurubEnableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable zulgurub strategy", "+zulgurub") {}
    };

    class ZulGurubDisableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        ZulGurubDisableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable zulgurub strategy", "-zulgurub") {}
    };

    class ZgJeklikInterruptHealAction : public Action
    {
    public:
        ZgJeklikInterruptHealAction(PlayerbotAI* ai) : Action(ai, "zg jeklik interrupt heal") {}
        bool Execute(Event& event) override;
    };

    class ZgJeklikBatsAction : public Action
    {
    public:
        ZgJeklikBatsAction(PlayerbotAI* ai) : Action(ai, "zg jeklik bats") {}
        bool Execute(Event& event) override;
    };

    class ZgJeklikRangeAction : public MovementAction
    {
    public:
        ZgJeklikRangeAction(PlayerbotAI* ai) : MovementAction(ai, "zg jeklik range") {}
        bool Execute(Event& event) override;
    };

    class ZgVenoxisCobrasAction : public Action
    {
    public:
        ZgVenoxisCobrasAction(PlayerbotAI* ai) : Action(ai, "zg venoxis cobras") {}
        bool Execute(Event& event) override;
    };

    class ZgVenoxisPurgeAction : public Action
    {
    public:
        ZgVenoxisPurgeAction(PlayerbotAI* ai) : Action(ai, "zg venoxis purge") {}
        bool Execute(Event& event) override;
    };

    class ZgVenoxisSpreadRangeAction : public MovementAction
    {
    public:
        ZgVenoxisSpreadRangeAction(PlayerbotAI* ai) : MovementAction(ai, "zg venoxis spread") {}
        bool Execute(Event& event) override;
    };

    class ZgVenoxisPoisonDodgeAction : public MovementAction
    {
    public:
        ZgVenoxisPoisonDodgeAction(PlayerbotAI* ai) : MovementAction(ai, "zg venoxis poison") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class ZgMarliSpidersAction : public Action
    {
    public:
        ZgMarliSpidersAction(PlayerbotAI* ai) : Action(ai, "zg marli spiders") {}
        bool Execute(Event& event) override;
    };

    class ZgMarliDrainLifeAction : public Action
    {
    public:
        ZgMarliDrainLifeAction(PlayerbotAI* ai) : Action(ai, "zg marli drain life") {}
        bool Execute(Event& event) override;
    };

    class ZgMarliCleanseAction : public Action
    {
    public:
        ZgMarliCleanseAction(PlayerbotAI* ai) : Action(ai, "zg marli cleanse") {}
        bool Execute(Event& event) override;
    };

    class ZgMarliFreedomTauntAction : public Action
    {
    public:
        ZgMarliFreedomTauntAction(PlayerbotAI* ai) : Action(ai, "zg marli freedom taunt") {}
        bool Execute(Event& event) override;
    };

    class ZgMandokirGazeFreezeAction : public Action
    {
    public:
        ZgMandokirGazeFreezeAction(PlayerbotAI* ai) : Action(ai, "zg mandokir gaze freeze") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class ZgMandokirOhganAction : public Action
    {
    public:
        ZgMandokirOhganAction(PlayerbotAI* ai) : Action(ai, "zg mandokir ohgan") {}
        bool Execute(Event& event) override;
    };

    class ZgMandokirTauntAction : public Action
    {
    public:
        ZgMandokirTauntAction(PlayerbotAI* ai) : Action(ai, "zg mandokir taunt") {}
        bool Execute(Event& event) override;
    };

    class ZgMandokirWhirlwindAction : public MovementAction
    {
    public:
        ZgMandokirWhirlwindAction(PlayerbotAI* ai) : MovementAction(ai, "zg mandokir whirlwind") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class ZgThekalBalanceAction : public Action
    {
    public:
        ZgThekalBalanceAction(PlayerbotAI* ai) : Action(ai, "zg thekal balance") {}
        bool Execute(Event& event) override;
    };

    class ZgThekalInterruptPurgeAction : public Action
    {
    public:
        ZgThekalInterruptPurgeAction(PlayerbotAI* ai) : Action(ai, "zg thekal interrupt purge") {}
        bool Execute(Event& event) override;
    };

    class ZgThekalTranqAction : public Action
    {
    public:
        ZgThekalTranqAction(PlayerbotAI* ai) : Action(ai, "zg thekal tranq") {}
        bool Execute(Event& event) override;
    };

    class ZgThekalWallTankAction : public MovementAction
    {
    public:
        ZgThekalWallTankAction(PlayerbotAI* ai) : MovementAction(ai, "zg thekal wall tank") {}
        bool Execute(Event& event) override;
    };

    class ZgArlokkMarkAction : public Action
    {
    public:
        ZgArlokkMarkAction(PlayerbotAI* ai) : Action(ai, "zg arlokk mark") {}
        bool Execute(Event& event) override;
    };

    class ZgArlokkProwlersAction : public Action
    {
    public:
        ZgArlokkProwlersAction(PlayerbotAI* ai) : Action(ai, "zg arlokk prowlers") {}
        bool Execute(Event& event) override;
    };

    class ZgArlokkTauntWhirlwindAction : public MovementAction
    {
    public:
        ZgArlokkTauntWhirlwindAction(PlayerbotAI* ai) : MovementAction(ai, "zg arlokk taunt whirlwind") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class ZgJindoPriorityAction : public Action
    {
    public:
        ZgJindoPriorityAction(PlayerbotAI* ai) : Action(ai, "zg jindo priority") {}
        bool Execute(Event& event) override;
    };

    class ZgJindoDispelAction : public Action
    {
    public:
        ZgJindoDispelAction(PlayerbotAI* ai) : Action(ai, "zg jindo dispel") {}
        bool Execute(Event& event) override;
    };

    class ZgJindoSkeletonsAction : public Action
    {
    public:
        ZgJindoSkeletonsAction(PlayerbotAI* ai) : Action(ai, "zg jindo skeletons") {}
        bool Execute(Event& event) override;
    };

    class ZgHakkarSpreadAction : public MovementAction
    {
    public:
        ZgHakkarSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "zg hakkar spread") {}
        bool Execute(Event& event) override;
    };

    class ZgHakkarMcCcAction : public Action
    {
    public:
        ZgHakkarMcCcAction(PlayerbotAI* ai) : Action(ai, "zg hakkar mc cc") {}
        bool Execute(Event& event) override;
    };

    class ZgHakkarSonSoakAction : public MovementAction
    {
    public:
        ZgHakkarSonSoakAction(PlayerbotAI* ai) : MovementAction(ai, "zg hakkar son soak") {}
        bool Execute(Event& event) override;
    };

    class ZgEdgeOfMadnessAction : public MovementAction
    {
    public:
        ZgEdgeOfMadnessAction(PlayerbotAI* ai) : MovementAction(ai, "zg edge of madness") {}
        bool Execute(Event& event) override;
    };

    class ZgGahzrankaAction : public MovementAction
    {
    public:
        ZgGahzrankaAction(PlayerbotAI* ai) : MovementAction(ai, "zg gahzranka") {}
        bool Execute(Event& event) override;
    };
}
