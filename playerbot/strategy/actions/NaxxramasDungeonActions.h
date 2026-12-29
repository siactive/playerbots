#pragma once
#include "DungeonActions.h"
#include "AttackAction.h"
#include "ChangeStrategyAction.h"
#include "UseItemAction.h"

namespace ai
{
    class NaxxramasEnableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        NaxxramasEnableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable naxxramas strategy", "+naxxramas") {}
    };

    class NaxxramasDisableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        NaxxramasDisableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable naxxramas strategy", "-naxxramas") {}
    };

    class MoveAwayFromNaxxLivingPoisonAction : public MoveAwayFromCreature
    {
    public:
        MoveAwayFromNaxxLivingPoisonAction(PlayerbotAI* ai) : MoveAwayFromCreature(ai, "move away from naxx living poison", 16027, 8.5f, true) {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    // --- Enable / Disable Boss Strategies ---
    class AnubRekhanEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        AnubRekhanEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable anubrekhan fight strategy", "+anubrekhan") {}
    };
    class AnubRekhanDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        AnubRekhanDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable anubrekhan fight strategy", "-anubrekhan") {}
    };

    class FaerlinaEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        FaerlinaEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable faerlina fight strategy", "+faerlina") {}
    };
    class FaerlinaDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        FaerlinaDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable faerlina fight strategy", "-faerlina") {}
    };

    class MaexxnaEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MaexxnaEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable maexxna fight strategy", "+maexxna") {}
    };
    class MaexxnaDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MaexxnaDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable maexxna fight strategy", "-maexxna") {}
    };

    class NothEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        NothEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable noth fight strategy", "+noth") {}
    };
    class NothDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        NothDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable noth fight strategy", "-noth") {}
    };

    class HeiganEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        HeiganEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable heigan fight strategy", "+heigan") {}
    };
    class HeiganDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        HeiganDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable heigan fight strategy", "-heigan") {}
    };

    class LoathebEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        LoathebEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable loatheb fight strategy", "+loatheb") {}
    };
    class LoathebDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        LoathebDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable loatheb fight strategy", "-loatheb") {}
    };

    class RazuviousEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RazuviousEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable razuvious fight strategy", "+razuvious") {}
    };
    class RazuviousDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RazuviousDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable razuvious fight strategy", "-razuvious") {}
    };

    class GothikEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GothikEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable gothik fight strategy", "+gothik") {}
    };
    class GothikDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GothikDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable gothik fight strategy", "-gothik") {}
    };

    class FourHorsemanEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        FourHorsemanEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable four horseman fight strategy", "+four horseman") {}
    };
    class FourHorsemanDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        FourHorsemanDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable four horseman fight strategy", "-four horseman") {}
    };

    class PatchwerkEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        PatchwerkEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable patchwerk fight strategy", "+patchwerk") {}
    };
    class PatchwerkDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        PatchwerkDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable patchwerk fight strategy", "-patchwerk") {}
    };

    class GrobbulusEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GrobbulusEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable grobbulus fight strategy", "+grobbulus") {}
    };
    class GrobbulusDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GrobbulusDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable grobbulus fight strategy", "-grobbulus") {}
    };

    class GluthEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GluthEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable gluth fight strategy", "+gluth") {}
    };
    class GluthDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        GluthDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable gluth fight strategy", "-gluth") {}
    };

    class ThaddiusEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        ThaddiusEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable thaddius fight strategy", "+thaddius") {}
    };
    class ThaddiusDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        ThaddiusDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable thaddius fight strategy", "-thaddius") {}
    };

    class SapphironEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SapphironEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable sapphiron fight strategy", "+sapphiron") {}
    };
    class SapphironDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        SapphironDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable sapphiron fight strategy", "-sapphiron") {}
    };

    class KelThuzadEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        KelThuzadEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable kelthuzad fight strategy", "+kelthuzad") {}
    };
    class KelThuzadDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        KelThuzadDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable kelthuzad fight strategy", "-kelthuzad") {}
    };

    // --- Boss Mechanic Actions ---
    class AnubRekhanLocustSwarmAction : public MovementAction
    {
    public:
        AnubRekhanLocustSwarmAction(PlayerbotAI* ai) : MovementAction(ai, "anubrekhan locust swarm") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class AnubRekhanAddControlAction : public AttackAction
    {
    public:
        AnubRekhanAddControlAction(PlayerbotAI* ai) : AttackAction(ai, "anubrekhan add control") {}
        bool Execute(Event& event) override;
    };

    class AnubRekhanImpaleSpreadAction : public MovementAction
    {
    public:
        AnubRekhanImpaleSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "anubrekhan impale spread") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
    };

    class FaerlinaRainOfFireAction : public MovementAction
    {
    public:
        FaerlinaRainOfFireAction(PlayerbotAI* ai) : MovementAction(ai, "faerlina rain of fire") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class FaerlinaWorshipperControlAction : public MovementAction
    {
    public:
        FaerlinaWorshipperControlAction(PlayerbotAI* ai) : MovementAction(ai, "faerlina worshipper control") {}
        bool isUseful() override { return true; }
        bool isPossible() override { return bot && bot->IsInWorld() && bot->IsAlive(); }
        bool Execute(Event& event) override;
    };

    class FaerlinaFollowerFocusAction : public AttackAction
    {
    public:
        FaerlinaFollowerFocusAction(PlayerbotAI* ai) : AttackAction(ai, "faerlina follower focus") {}
        bool isUseful() override { return true; }
        bool Execute(Event& event) override;
    };

    class MaexxnaWebSprayPrepAction : public MovementAction
    {
    public:
        MaexxnaWebSprayPrepAction(PlayerbotAI* ai) : MovementAction(ai, "maexxna web spray prep") {}
        bool isUseful() override { return true; }
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class MaexxnaWebWrapFocusAction : public AttackAction
    {
    public:
        MaexxnaWebWrapFocusAction(PlayerbotAI* ai) : AttackAction(ai, "maexxna web wrap focus") {}
        bool Execute(Event& event) override;
    };

    class MaexxnaSpiderlingsAction : public AttackAction
    {
    public:
        MaexxnaSpiderlingsAction(PlayerbotAI* ai) : AttackAction(ai, "maexxna spiderlings") {}
        bool Execute(Event& event) override;
    };

    class NothDecurseAction : public MovementAction
    {
    public:
        NothDecurseAction(PlayerbotAI* ai) : MovementAction(ai, "noth decurse") {}
        bool isUseful() override { return true; }
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class NothCrippleDispelAction : public Action
    {
    public:
        NothCrippleDispelAction(PlayerbotAI* ai) : Action(ai, "noth cripple dispel") {}
        bool Execute(Event& event) override;
    };

    class NothBlinkThreatHoldAction : public MovementAction
    {
    public:
        NothBlinkThreatHoldAction(PlayerbotAI* ai) : MovementAction(ai, "noth blink threat hold") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class NothAddFocusAction : public AttackAction
    {
    public:
        NothAddFocusAction(PlayerbotAI* ai) : AttackAction(ai, "noth add focus") {}
        bool Execute(Event& event) override;
    };

    class HeiganDanceAction : public MovementAction
    {
    public:
        HeiganDanceAction(PlayerbotAI* ai) : MovementAction(ai, "heigan dance") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class HeiganDecrepitFeverCleanseAction : public Action
    {
    public:
        HeiganDecrepitFeverCleanseAction(PlayerbotAI* ai) : Action(ai, "heigan decrepit fever cleanse") {}
        bool Execute(Event& event) override;
    };

    class LoathebDoomSurvivalAction : public UseAction
    {
    public:
        LoathebDoomSurvivalAction(PlayerbotAI* ai) : UseAction(ai, "loatheb doom survival") {}
        bool isUsefulWhenStunned() override { return false; }
        bool Execute(Event& event) override;
    };

    class LoathebHealChainAction : public MovementAction
    {
    public:
        LoathebHealChainAction(PlayerbotAI* ai) : MovementAction(ai, "loatheb heal chain") {}
        bool isUseful() override { return true; }
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class LoathebSporeRotationAction : public AttackAction
    {
    public:
        LoathebSporeRotationAction(PlayerbotAI* ai) : AttackAction(ai, "loatheb spore rotation") {}
        bool isUseful() override { return true; }
        bool Execute(Event& event) override;
    };

    class RazuviousUnderstudyControlAction : public MovementAction
    {
    public:
        RazuviousUnderstudyControlAction(PlayerbotAI* ai) : MovementAction(ai, "razuvious understudy control") {}
        bool isUseful() override { return true; }
        bool isPossible() override { return bot && bot->IsInWorld() && bot->IsAlive(); }
        bool Execute(Event& event) override;
    };

    class RazuviousShoutRangeAction : public MovementAction
    {
    public:
        RazuviousShoutRangeAction(PlayerbotAI* ai) : MovementAction(ai, "razuvious shout range") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class GothikSidePositionAction : public MovementAction
    {
    public:
        GothikSidePositionAction(PlayerbotAI* ai) : MovementAction(ai, "gothik side position") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
    };

    class GothikTargetSelectAction : public AttackAction
    {
    public:
        GothikTargetSelectAction(PlayerbotAI* ai) : AttackAction(ai, "gothik target select") {}
        bool Execute(Event& event) override;
    };

    class FourHorsemanPositionAction : public AttackAction
    {
    public:
        FourHorsemanPositionAction(PlayerbotAI* ai) : AttackAction(ai, "four horseman position") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class PatchwerkHatefulSoakAction : public MovementAction
    {
    public:
        PatchwerkHatefulSoakAction(PlayerbotAI* ai) : MovementAction(ai, "patchwerk hateful soak") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class GrobbulusInjectionRunoutAction : public MovementAction
    {
    public:
        GrobbulusInjectionRunoutAction(PlayerbotAI* ai) : MovementAction(ai, "grobbulus injection runout") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class GrobbulusWallKiteAction : public MovementAction
    {
    public:
        GrobbulusWallKiteAction(PlayerbotAI* ai) : MovementAction(ai, "grobbulus wall kite") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
    };

    class GrobbulusRaidBehindAction : public AttackAction
    {
    public:
        GrobbulusRaidBehindAction(PlayerbotAI* ai) : AttackAction(ai, "grobbulus raid behind") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class GluthFrenzyTranqAction : public Action
    {
    public:
        GluthFrenzyTranqAction(PlayerbotAI* ai) : Action(ai, "gluth frenzy tranq") {}
        bool Execute(Event& event) override;
    };

    class GluthMortalWoundSwapAction : public MovementAction
    {
    public:
        GluthMortalWoundSwapAction(PlayerbotAI* ai) : MovementAction(ai, "gluth mortal wound swap") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class GluthDecimateChowAction : public AttackAction
    {
    public:
        GluthDecimateChowAction(PlayerbotAI* ai) : AttackAction(ai, "gluth decimate chow") {}
        bool Execute(Event& event) override;
    };

    class GluthChowKiteAction : public MovementAction
    {
    public:
        GluthChowKiteAction(PlayerbotAI* ai) : MovementAction(ai, "gluth chow kite") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class ThaddiusPolarityPositionAction : public MovementAction
    {
    public:
        ThaddiusPolarityPositionAction(PlayerbotAI* ai) : MovementAction(ai, "thaddius polarity position") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class ThaddiusLedgeJumpAction : public MovementAction
    {
    public:
        ThaddiusLedgeJumpAction(PlayerbotAI* ai) : MovementAction(ai, "thaddius ledge jump") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
    };

    class ThaddiusPhase1SplitAction : public AttackAction
    {
    public:
        ThaddiusPhase1SplitAction(PlayerbotAI* ai) : AttackAction(ai, "thaddius phase1 split") {}
        bool Execute(Event& event) override;
    };

    class SapphironAirIceblockLosAction : public MovementAction
    {
    public:
        SapphironAirIceblockLosAction(PlayerbotAI* ai) : MovementAction(ai, "sapphiron air iceblock los") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class SapphironDecurseAction : public MovementAction
    {
    public:
        SapphironDecurseAction(PlayerbotAI* ai) : MovementAction(ai, "sapphiron decurse") {}
        bool isUseful() override { return true; }
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class SapphironBlizzardDodgeAction : public MoveAwayFromCreature
    {
    public:
        SapphironBlizzardDodgeAction(PlayerbotAI* ai) : MoveAwayFromCreature(ai, "sapphiron blizzard dodge", 16474, 9.0f, true) {}
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class SapphironSpreadAction : public MovementAction
    {
    public:
        SapphironSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "sapphiron spread") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
    };

    class KelThuzadShadowFissureDodgeAction : public MoveAwayFromCreature
    {
    public:
        KelThuzadShadowFissureDodgeAction(PlayerbotAI* ai) : MoveAwayFromCreature(ai, "kelthuzad shadow fissure dodge", 16129, 8.0f, true) {}
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class KelThuzadFrostboltKickAction : public Action
    {
    public:
        KelThuzadFrostboltKickAction(PlayerbotAI* ai) : Action(ai, "kelthuzad frostbolt kick") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class KelThuzadFrostBlastHealAction : public MovementAction
    {
    public:
        KelThuzadFrostBlastHealAction(PlayerbotAI* ai) : MovementAction(ai, "kelthuzad frost blast heal") {}
        bool isUseful() override { return true; }
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class KelThuzadMindControlCcAction : public Action
    {
    public:
        KelThuzadMindControlCcAction(PlayerbotAI* ai) : Action(ai, "kelthuzad mind control cc") {}
        bool Execute(Event& event) override;
    };

    class KelThuzadGuardianShackleAction : public AttackAction
    {
    public:
        KelThuzadGuardianShackleAction(PlayerbotAI* ai) : AttackAction(ai, "kelthuzad guardian shackle") {}
        bool isUseful() override { return true; }
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class KelThuzadPhase1PositionAction : public AttackAction
    {
    public:
        KelThuzadPhase1PositionAction(PlayerbotAI* ai) : AttackAction(ai, "kelthuzad phase1 position") {}
        bool isPossible() override { return true; }
        bool Execute(Event& event) override;
    };

    class KelThuzadSpreadAction : public MovementAction
    {
    public:
        KelThuzadSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "kelthuzad spread") {}
        bool isPossible() override { return MovementAction::isPossible() && ai->CanMove(); }
        bool Execute(Event& event) override;
    };
}
