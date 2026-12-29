#pragma once
#include "DungeonActions.h"
#include "AttackAction.h"
#include "ChangeStrategyAction.h"

namespace ai
{
    // Dungeon & Boss Strategy Toggle Actions
    class TempleOfAhnqirajEnableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        TempleOfAhnqirajEnableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable temple of ahnqiraj strategy", "+temple of ahnqiraj") {}
    };

    class TempleOfAhnqirajDisableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        TempleOfAhnqirajDisableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable temple of ahnqiraj strategy", "-temple of ahnqiraj") {}
    };

    class SkeramEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SkeramEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable skeram fight strategy", "+skeram") {}
    };

    class SkeramDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SkeramDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable skeram fight strategy", "-skeram") {}
    };

    class BugTrioEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        BugTrioEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable bug trio fight strategy", "+bug trio") {}
    };

    class BugTrioDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        BugTrioDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable bug trio fight strategy", "-bug trio") {}
    };

    class SarturaEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SarturaEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sartura fight strategy", "+sartura") {}
    };

    class SarturaDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SarturaDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sartura fight strategy", "-sartura") {}
    };

    class FankrissEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        FankrissEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable fankriss fight strategy", "+fankriss") {}
    };

    class FankrissDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        FankrissDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable fankriss fight strategy", "-fankriss") {}
    };

    class ViscidusEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        ViscidusEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable viscidus fight strategy", "+viscidus") {}
    };

    class ViscidusDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        ViscidusDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable viscidus fight strategy", "-viscidus") {}
    };

    class HuhuranEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        HuhuranEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable huhuran fight strategy", "+huhuran") {}
    };

    class HuhuranDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        HuhuranDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable huhuran fight strategy", "-huhuran") {}
    };

    class TwinEmperorsEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        TwinEmperorsEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable twin emperors fight strategy", "+twin emperors") {}
    };

    class TwinEmperorsDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        TwinEmperorsDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable twin emperors fight strategy", "-twin emperors") {}
    };

    class OuroEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        OuroEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable ouro fight strategy", "+ouro") {}
    };

    class OuroDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        OuroDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable ouro fight strategy", "-ouro") {}
    };

    class CthunEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        CthunEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable cthun fight strategy", "+cthun") {}
    };

    class CthunDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        CthunDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable cthun fight strategy", "-cthun") {}
    };

    // Dungeon-wide AQ40 Actions
    class AQ40AndorgosShortcutAction : public MovementAction
    {
    public:
        AQ40AndorgosShortcutAction(PlayerbotAI* ai) : MovementAction(ai, "aq40 andorgos shortcut") {}
        bool Execute(Event& event) override;
    };

    class AQ40WalkIntoOuroSpawnerAction : public MovementAction
    {
    public:
        AQ40WalkIntoOuroSpawnerAction(PlayerbotAI* ai) : MovementAction(ai, "aq40 walk into ouro spawner") {}
        bool Execute(Event& event) override;
    };

    class AQ40SentinelFocusAction : public AttackAction
    {
    public:
        AQ40SentinelFocusAction(PlayerbotAI* ai) : AttackAction(ai, "aq40 sentinel focus") {}
        bool Execute(Event& event) override;
    };

    class AQ40ReflectStopCastAction : public Action
    {
    public:
        AQ40ReflectStopCastAction(PlayerbotAI* ai) : Action(ai, "aq40 reflect stop cast") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class AQ40DefenderRunOutAction : public MovementAction
    {
    public:
        AQ40DefenderRunOutAction(PlayerbotAI* ai) : MovementAction(ai, "aq40 defender run out") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class AQ40ObsidianManaDrainAction : public MovementAction
    {
    public:
        AQ40ObsidianManaDrainAction(PlayerbotAI* ai) : MovementAction(ai, "aq40 obsidian mana drain") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class AQ40CcMindControlledAction : public MovementAction
    {
    public:
        AQ40CcMindControlledAction(PlayerbotAI* ai) : MovementAction(ai, "aq40 cc mind controlled") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    // 1. Prophet Skeram
    class SkeramImageFocusAction : public AttackAction
    {
    public:
        SkeramImageFocusAction(PlayerbotAI* ai) : AttackAction(ai, "skeram image focus") {}
        bool Execute(Event& event) override;
    };

    class SkeramInterruptAction : public MovementAction
    {
    public:
        SkeramInterruptAction(PlayerbotAI* ai) : MovementAction(ai, "skeram interrupt") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class SkeramTankPositionAction : public MovementAction
    {
    public:
        SkeramTankPositionAction(PlayerbotAI* ai) : MovementAction(ai, "skeram tank position") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    // 2. Bug Trio
    class BugTrioKillPriorityAction : public AttackAction
    {
    public:
        BugTrioKillPriorityAction(PlayerbotAI* ai) : AttackAction(ai, "bug trio kill priority") {}
        bool Execute(Event& event) override;
    };

    class BugTrioTankSplitAction : public MovementAction
    {
    public:
        BugTrioTankSplitAction(PlayerbotAI* ai) : MovementAction(ai, "bug trio tank split") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class BugTrioInterruptHealAction : public MovementAction
    {
    public:
        BugTrioInterruptHealAction(PlayerbotAI* ai) : MovementAction(ai, "bug trio interrupt heal") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class BugTrioFearCounterAction : public Action
    {
    public:
        BugTrioFearCounterAction(PlayerbotAI* ai) : Action(ai, "bug trio fear counter") {}
        bool isUsefulWhenStunned() override { return bot->getClass() == CLASS_WARRIOR && bot->HasSpell(18499); }
        bool Execute(Event& event) override;
    };

    // 3. Battleguard Sartura
    class SarturaGuardFocusAction : public AttackAction
    {
    public:
        SarturaGuardFocusAction(PlayerbotAI* ai) : AttackAction(ai, "sartura guard focus") {}
        bool Execute(Event& event) override;
    };

    class SarturaStunAction : public MovementAction
    {
    public:
        SarturaStunAction(PlayerbotAI* ai) : MovementAction(ai, "sartura stun") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class SarturaWhirlwindRunOutAction : public MovementAction
    {
    public:
        SarturaWhirlwindRunOutAction(PlayerbotAI* ai) : MovementAction(ai, "sartura whirlwind run out") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    // 4. Fankriss the Unyielding
    class FankrissWormFocusAction : public AttackAction
    {
    public:
        FankrissWormFocusAction(PlayerbotAI* ai) : AttackAction(ai, "fankriss worm focus") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class FankrissHatchlingFocusAction : public AttackAction
    {
    public:
        FankrissHatchlingFocusAction(PlayerbotAI* ai) : AttackAction(ai, "fankriss hatchling focus") {}
        bool Execute(Event& event) override;
    };

    class FankrissTankSwapAction : public MovementAction
    {
    public:
        FankrissTankSwapAction(PlayerbotAI* ai) : MovementAction(ai, "fankriss tank swap") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    // 5. Viscidus
    class ViscidusEquipFrostWandAction : public Action
    {
    public:
        ViscidusEquipFrostWandAction(PlayerbotAI* ai) : Action(ai, "viscidus equip frost wand") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class ViscidusFrostPhaseAction : public Action
    {
    public:
        ViscidusFrostPhaseAction(PlayerbotAI* ai) : Action(ai, "viscidus frost phase") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class ViscidusFrozenShatterAction : public MovementAction
    {
    public:
        ViscidusFrozenShatterAction(PlayerbotAI* ai) : MovementAction(ai, "viscidus frozen shatter") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class ViscidusGlobFocusAction : public AttackAction
    {
    public:
        ViscidusGlobFocusAction(PlayerbotAI* ai) : AttackAction(ai, "viscidus glob focus") {}
        bool Execute(Event& event) override;
    };

    // 6. Princess Huhuran
    class HuhuranFrenzyAction : public MovementAction
    {
    public:
        HuhuranFrenzyAction(PlayerbotAI* ai) : MovementAction(ai, "huhuran frenzy") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class HuhuranWyvernTankDispelAction : public MovementAction
    {
    public:
        HuhuranWyvernTankDispelAction(PlayerbotAI* ai) : MovementAction(ai, "huhuran wyvern tank dispel") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class HuhuranRangedSpreadAction : public MovementAction
    {
    public:
        HuhuranRangedSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "huhuran ranged spread") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class HuhuranBerserkSoakAction : public MovementAction
    {
    public:
        HuhuranBerserkSoakAction(PlayerbotAI* ai) : MovementAction(ai, "huhuran berserk soak") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    // 7. Twin Emperors
    class TwinEmperorsPositionAndTauntAction : public MovementAction
    {
    public:
        TwinEmperorsPositionAndTauntAction(PlayerbotAI* ai) : MovementAction(ai, "twin emperors position and taunt") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class TwinEmperorsHazardDodgeAction : public MovementAction
    {
    public:
        TwinEmperorsHazardDodgeAction(PlayerbotAI* ai) : MovementAction(ai, "twin emperors hazard dodge") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class TwinEmperorsBugFocusAction : public AttackAction
    {
    public:
        TwinEmperorsBugFocusAction(PlayerbotAI* ai) : AttackAction(ai, "twin emperors bug focus") {}
        bool Execute(Event& event) override;
    };

    // 8. Ouro
    class OuroTankSwapAction : public MovementAction
    {
    public:
        OuroTankSwapAction(PlayerbotAI* ai) : MovementAction(ai, "ouro tank swap") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class OuroDirtMoundKiteAction : public MoveAwayFromCreature
    {
    public:
        OuroDirtMoundKiteAction(PlayerbotAI* ai)
            : MoveAwayFromCreature(ai, "ouro dirt mound kite", 15712, 16.0f, true) {}
    };

    class OuroScarabFocusAction : public AttackAction
    {
    public:
        OuroScarabFocusAction(PlayerbotAI* ai) : AttackAction(ai, "ouro scarab focus") {}
        bool Execute(Event& event) override;
    };

    // 9. C'Thun
    class CthunP1SpreadAction : public MovementAction
    {
    public:
        CthunP1SpreadAction(PlayerbotAI* ai) : MovementAction(ai, "cthun p1 spread") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class CthunTentacleFocusAction : public AttackAction
    {
    public:
        CthunTentacleFocusAction(PlayerbotAI* ai) : AttackAction(ai, "cthun tentacle focus") {}
        bool Execute(Event& event) override;
    };

    class CthunInterruptAction : public MovementAction
    {
    public:
        CthunInterruptAction(PlayerbotAI* ai) : MovementAction(ai, "cthun interrupt") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class CthunDarkGlareRotateAction : public MovementAction
    {
    public:
        CthunDarkGlareRotateAction(PlayerbotAI* ai) : MovementAction(ai, "cthun dark glare rotate") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class CthunP2OutsideFocusAction : public AttackAction
    {
    public:
        CthunP2OutsideFocusAction(PlayerbotAI* ai) : AttackAction(ai, "cthun p2 outside focus") {}
        bool Execute(Event& event) override;
    };

    class CthunStomachExitAction : public MovementAction
    {
    public:
        CthunStomachExitAction(PlayerbotAI* ai) : MovementAction(ai, "cthun stomach exit") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class CthunFleshTentacleFocusAction : public AttackAction
    {
    public:
        CthunFleshTentacleFocusAction(PlayerbotAI* ai) : AttackAction(ai, "cthun flesh tentacle focus") {}
        bool Execute(Event& event) override;
    };

    class CthunWeakenedBurnAction : public AttackAction
    {
    public:
        CthunWeakenedBurnAction(PlayerbotAI* ai) : AttackAction(ai, "cthun weakened burn") {}
        bool Execute(Event& event) override;
    };
}
