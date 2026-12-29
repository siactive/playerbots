#pragma once
#include "DungeonActions.h"
#include "ChangeStrategyAction.h"
#include "MovementActions.h"

namespace ai
{
    class SmEnableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SmEnableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable scarlet monastery strategy", "+scarlet monastery") {}
    };
    class SmDisableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SmDisableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable scarlet monastery strategy", "-scarlet monastery") {}
    };

    class SmEnableThalnosAction : public ChangeAllStrategyAction
    {
    public:
        SmEnableThalnosAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sm thalnos fight strategy", "+sm thalnos") {}
    };
    class SmDisableThalnosAction : public ChangeAllStrategyAction
    {
    public:
        SmDisableThalnosAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sm thalnos fight strategy", "-sm thalnos") {}
    };

    class SmEnableLokseyAction : public ChangeAllStrategyAction
    {
    public:
        SmEnableLokseyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sm loksey fight strategy", "+sm loksey") {}
    };
    class SmDisableLokseyAction : public ChangeAllStrategyAction
    {
    public:
        SmDisableLokseyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sm loksey fight strategy", "-sm loksey") {}
    };

    class SmEnableDoanAction : public ChangeAllStrategyAction
    {
    public:
        SmEnableDoanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sm doan fight strategy", "+sm doan") {}
    };
    class SmDisableDoanAction : public ChangeAllStrategyAction
    {
    public:
        SmDisableDoanAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sm doan fight strategy", "-sm doan") {}
    };

    class SmEnableHerodAction : public ChangeAllStrategyAction
    {
    public:
        SmEnableHerodAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sm herod fight strategy", "+sm herod") {}
    };
    class SmDisableHerodAction : public ChangeAllStrategyAction
    {
    public:
        SmDisableHerodAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sm herod fight strategy", "-sm herod") {}
    };

    class SmEnableFairbanksAction : public ChangeAllStrategyAction
    {
    public:
        SmEnableFairbanksAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sm fairbanks fight strategy", "+sm fairbanks") {}
    };
    class SmDisableFairbanksAction : public ChangeAllStrategyAction
    {
    public:
        SmDisableFairbanksAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sm fairbanks fight strategy", "-sm fairbanks") {}
    };

    class SmEnableCathedralAction : public ChangeAllStrategyAction
    {
    public:
        SmEnableCathedralAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sm cathedral fight strategy", "+sm cathedral") {}
    };
    class SmDisableCathedralAction : public ChangeAllStrategyAction
    {
    public:
        SmDisableCathedralAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sm cathedral fight strategy", "-sm cathedral") {}
    };

    // Doan
    class SmDoanEvadeAction : public MovementAction
    {
    public:
        SmDoanEvadeAction(PlayerbotAI* ai) : MovementAction(ai, "sm doan evade") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };
    class SmDoanRestorePetAction : public Action
    {
    public:
        SmDoanRestorePetAction(PlayerbotAI* ai) : Action(ai, "sm doan restore pet") {}
        bool Execute(Event& event) override;
    };
    class SmDoanDispelAction : public Action
    {
    public:
        SmDoanDispelAction(PlayerbotAI* ai) : Action(ai, "sm doan dispel") {}
        bool Execute(Event& event) override;
    };

    // Herod
    class SmHerodEvadeAction : public MovementAction
    {
    public:
        SmHerodEvadeAction(PlayerbotAI* ai) : MovementAction(ai, "sm herod evade") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };
    class SmHerodRestorePetAction : public Action
    {
    public:
        SmHerodRestorePetAction(PlayerbotAI* ai) : Action(ai, "sm herod restore pet") {}
        bool Execute(Event& event) override;
    };

    // Fairbanks
    class SmFairbanksInterruptAction : public Action
    {
    public:
        SmFairbanksInterruptAction(PlayerbotAI* ai) : Action(ai, "sm fairbanks interrupt") {}
        bool Execute(Event& event) override;
    };
    class SmFairbanksPurgeAction : public Action
    {
    public:
        SmFairbanksPurgeAction(PlayerbotAI* ai) : Action(ai, "sm fairbanks purge") {}
        bool Execute(Event& event) override;
    };
    class SmFairbanksDecurseAction : public Action
    {
    public:
        SmFairbanksDecurseAction(PlayerbotAI* ai) : Action(ai, "sm fairbanks decurse") {}
        bool Execute(Event& event) override;
    };
    class SmFairbanksDispelAction : public Action
    {
    public:
        SmFairbanksDispelAction(PlayerbotAI* ai) : Action(ai, "sm fairbanks dispel") {}
        bool Execute(Event& event) override;
    };

    // Cathedral (Mograine & Whitemane)
    class SmCathedralInterruptAction : public Action
    {
    public:
        SmCathedralInterruptAction(PlayerbotAI* ai) : Action(ai, "sm cathedral interrupt") {}
        bool Execute(Event& event) override;
    };
    class SmCathedralSwitchWhitemaneAction : public Action
    {
    public:
        SmCathedralSwitchWhitemaneAction(PlayerbotAI* ai) : Action(ai, "sm cathedral switch whitemane") {}
        bool Execute(Event& event) override;
    };
    class SmCathedralTankBothAction : public Action
    {
    public:
        SmCathedralTankBothAction(PlayerbotAI* ai) : Action(ai, "sm cathedral tank both") {}
        bool Execute(Event& event) override;
    };
    class SmCathedralPurgeAction : public Action
    {
    public:
        SmCathedralPurgeAction(PlayerbotAI* ai) : Action(ai, "sm cathedral purge") {}
        bool Execute(Event& event) override;
    };
    class SmCathedralDispelMcAction : public Action
    {
    public:
        SmCathedralDispelMcAction(PlayerbotAI* ai) : Action(ai, "sm cathedral dispel mc") {}
        bool Execute(Event& event) override;
    };
}
