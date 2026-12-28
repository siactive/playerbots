#pragma once
#include "DungeonActions.h"
#include "ChangeStrategyAction.h"
#include "UseItemAction.h"

namespace ai
{
    class MoltenCoreEnableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MoltenCoreEnableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable molten core strategy", "+molten core") {}
    };

    class MoltenCoreDisableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MoltenCoreDisableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable molten core strategy", "-molten core") {}
    };

    class MagmadarEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MagmadarEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable magmadar fight strategy", "+magmadar") {}
    };

    class MagmadarDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MagmadarDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable magmadar fight strategy", "-magmadar") {}
    };

    class MagmadarMoveAwayFromLavaBombAction : public MoveAwayFromHazard
    {
    public:
        MagmadarMoveAwayFromLavaBombAction(PlayerbotAI* ai) : MoveAwayFromHazard(ai, "move away from magmadar lava bomb") {}
    };

    class MagmadarMoveAwayAction : public MoveAwayFromCreature
    {
    public:
        MagmadarMoveAwayAction(PlayerbotAI* ai) : MoveAwayFromCreature(ai, "move away from magmadar", 11982, 31.0f) {}
    };

    class MagmadarTranquilizingShotAction : public Action
    {
    public:
        MagmadarTranquilizingShotAction(PlayerbotAI* ai) : Action(ai, "magmadar tranquilizing shot") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class MagmadarPanicCounterAction : public Action
    {
    public:
        MagmadarPanicCounterAction(PlayerbotAI* ai) : Action(ai, "magmadar panic counter") {}
        bool isUsefulWhenStunned() override { return true; }
        bool Execute(Event& event) override;
    };

    class GeddonEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GeddonEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable geddon fight strategy", "+geddon") {}
    };

    class GeddonDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GeddonDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable geddon fight strategy", "-geddon") {}
    };

    class GeddonLivingBombAction : public MovementAction
    {
    public:
        GeddonLivingBombAction(PlayerbotAI* ai) : MovementAction(ai, "geddon living bomb") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class GeddonInfernoMoveAwayAction : public MoveAwayFromCreature
    {
    public:
        GeddonInfernoMoveAwayAction(PlayerbotAI* ai) : MoveAwayFromCreature(ai, "move away from geddon inferno", 12056, 20.0f) {}
    };

    class GeddonIgniteManaDispelAction : public MovementAction
    {
    public:
        GeddonIgniteManaDispelAction(PlayerbotAI* ai) : MovementAction(ai, "geddon ignite mana dispel") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class GeddonArmageddonAction : public Action
    {
    public:
        GeddonArmageddonAction(PlayerbotAI* ai) : Action(ai, "geddon armageddon") {}
        bool isUsefulWhenStunned() override { return true; }
        bool Execute(Event& event) override;
    };

    class MajordomoSummonAction : public MovementAction
    {
    public:
        MajordomoSummonAction(PlayerbotAI* ai) : MovementAction(ai, "majordomo summon") {}
        bool Execute(Event& event) override;
    };

    class RagnarosEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RagnarosEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable ragnaros fight strategy", "+ragnaros") {}
    };

    class RagnarosDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RagnarosDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable ragnaros fight strategy", "-ragnaros") {}
    };

    class RagnarosWrathSnapbackAction : public MovementAction
    {
    public:
        RagnarosWrathSnapbackAction(PlayerbotAI* ai) : MovementAction(ai, "ragnaros wrath snapback") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class RagnarosOffTankStaggerAction : public MovementAction
    {
    public:
        RagnarosOffTankStaggerAction(PlayerbotAI* ai) : MovementAction(ai, "ragnaros off tank stagger") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class RagnarosFlameSpreadAction : public MoveAwayFromCreature
    {
    public:
        RagnarosFlameSpreadAction(PlayerbotAI* ai) : MoveAwayFromCreature(ai, "move away from ragnaros flame", 13148, 11.0f, true) {}
    };

    class RagnarosSonsOfFlameAction : public MovementAction
    {
    public:
        RagnarosSonsOfFlameAction(PlayerbotAI* ai) : MovementAction(ai, "ragnaros focus sons of flame") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class MoveToMCRuneAction : public MoveToAction
    {
    public:
        MoveToMCRuneAction(PlayerbotAI* ai) : MoveToAction(ai, "move to mc rune") { qualifier = "entry filter::{gos in sight,mc runes}"; }
    };

    class DouseMCRuneActionAqual : public UseItemIdAction
    {
    public:
        DouseMCRuneActionAqual(PlayerbotAI* ai) : UseItemIdAction(ai, "douse mc rune aqual") { qualifier = "{17333,entry filter::{gos close,mc runes}}"; }
    };

    class DouseMCRuneActionEternal : public UseItemIdAction
    {
    public:
        DouseMCRuneActionEternal(PlayerbotAI* ai) : UseItemIdAction(ai, "douse mc rune eternal") { qualifier = "{22754,entry filter::{gos close,mc runes}}"; }
    };
}
