#pragma once
#include "DungeonActions.h"
#include "AttackAction.h"
#include "ChangeStrategyAction.h"
#include "playerbot/strategy/generic/RuinsOfAhnqirajDungeonStrategies.h"

namespace ai
{
    // Strategy toggle actions
    class RuinsOfAhnqirajEnableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RuinsOfAhnqirajEnableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable ruins of ahnqiraj strategy", "+ruins of ahnqiraj") {}
    };

    class RuinsOfAhnqirajDisableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RuinsOfAhnqirajDisableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable ruins of ahnqiraj strategy", "-ruins of ahnqiraj") {}
    };

    class KurinnaxxEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        KurinnaxxEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable kurinnaxx fight strategy", "+kurinnaxx") {}
    };

    class KurinnaxxDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        KurinnaxxDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable kurinnaxx fight strategy", "-kurinnaxx") {}
    };

    class RajaxxEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RajaxxEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable rajaxx fight strategy", "+rajaxx") {}
    };

    class RajaxxDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        RajaxxDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable rajaxx fight strategy", "-rajaxx") {}
    };

    class MoamEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MoamEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable moam fight strategy", "+moam") {}
    };

    class MoamDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        MoamDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable moam fight strategy", "-moam") {}
    };

    class BuruEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        BuruEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable buru fight strategy", "+buru") {}
    };

    class BuruDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        BuruDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable buru fight strategy", "-buru") {}
    };

    class AyamissEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        AyamissEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable ayamiss fight strategy", "+ayamiss") {}
    };

    class AyamissDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        AyamissDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable ayamiss fight strategy", "-ayamiss") {}
    };

    class OssirianEnableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        OssirianEnableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable ossirian fight strategy", "+ossirian") {}
    };

    class OssirianDisableFightStrategyAction : public ChangeAllStrategyAction
    {
    public:
        OssirianDisableFightStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable ossirian fight strategy", "-ossirian") {}
    };

    // Trash & Event Actions
    class Aq20AndorovStartAction : public MovementAction
    {
    public:
        Aq20AndorovStartAction(PlayerbotAI* ai) : MovementAction(ai, "aq20 andorov start") {}
        bool Execute(Event& event) override;
    };

    class Aq20AnubisathExplodeEvacuateAction : public MovementAction
    {
    public:
        Aq20AnubisathExplodeEvacuateAction(PlayerbotAI* ai) : MovementAction(ai, "aq20 anubisath explode evacuate") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class Aq20AnubisathPlagueRunOutAction : public MovementAction
    {
    public:
        Aq20AnubisathPlagueRunOutAction(PlayerbotAI* ai) : MovementAction(ai, "aq20 anubisath plague run out") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class Aq20AnubisathMeteorStackAction : public MovementAction
    {
    public:
        Aq20AnubisathMeteorStackAction(PlayerbotAI* ai) : MovementAction(ai, "aq20 anubisath meteor stack") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    // Kurinnaxx Actions
    class KurinnaxxDodgeSandTrapAction : public MovementAction
    {
    public:
        KurinnaxxDodgeSandTrapAction(PlayerbotAI* ai) : MovementAction(ai, "kurinnaxx dodge sand trap") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class KurinnaxxTankSwapAction : public MovementAction
    {
    public:
        KurinnaxxTankSwapAction(PlayerbotAI* ai) : MovementAction(ai, "kurinnaxx tank swap") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class KurinnaxxFlankPositionAction : public MovementAction
    {
    public:
        KurinnaxxFlankPositionAction(PlayerbotAI* ai) : MovementAction(ai, "kurinnaxx flank position") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    // Rajaxx Actions
    class RajaxxHealAndorovAction : public MovementAction
    {
    public:
        RajaxxHealAndorovAction(PlayerbotAI* ai) : MovementAction(ai, "rajaxx heal andorov") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class RajaxxTargetPriorityAction : public AttackAction
    {
    public:
        RajaxxTargetPriorityAction(PlayerbotAI* ai) : AttackAction(ai, "rajaxx target priority") {}
        bool Execute(Event& event) override;
    };

    class RajaxxPurgeEnlargeAction : public MovementAction
    {
    public:
        RajaxxPurgeEnlargeAction(PlayerbotAI* ai) : MovementAction(ai, "rajaxx purge enlarge") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class RajaxxDodgeLightningCloudAction : public MovementAction
    {
    public:
        RajaxxDodgeLightningCloudAction(PlayerbotAI* ai) : MovementAction(ai, "rajaxx dodge lightning cloud") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class RajaxxWallTankAction : public MovementAction
    {
    public:
        RajaxxWallTankAction(PlayerbotAI* ai) : MovementAction(ai, "rajaxx wall tank") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    // Moam Actions
    class MoamManaDrainAction : public MovementAction
    {
    public:
        MoamManaDrainAction(PlayerbotAI* ai) : MovementAction(ai, "moam mana drain") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class MoamManaFiendsAction : public AttackAction
    {
    public:
        MoamManaFiendsAction(PlayerbotAI* ai) : AttackAction(ai, "moam mana fiends") {}
        bool Execute(Event& event) override;
    };

    // Buru Actions
    class BuruFixateKiteAction : public MovementAction
    {
    public:
        BuruFixateKiteAction(PlayerbotAI* ai) : MovementAction(ai, "buru fixate kite") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class BuruTargetPriorityAction : public AttackAction
    {
    public:
        BuruTargetPriorityAction(PlayerbotAI* ai) : AttackAction(ai, "buru target priority") {}
        bool Execute(Event& event) override;
    };

    class BuruCreepingPlagueSpreadAction : public MovementAction
    {
    public:
        BuruCreepingPlagueSpreadAction(PlayerbotAI* ai) : MovementAction(ai, "buru creeping plague spread") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    // Ayamiss Actions
    class AyamissLarvaFocusAction : public AttackAction
    {
    public:
        AyamissLarvaFocusAction(PlayerbotAI* ai) : AttackAction(ai, "ayamiss larva focus") {}
        bool Execute(Event& event) override;
    };

    class AyamissNrTankSoakAction : public MovementAction
    {
    public:
        AyamissNrTankSoakAction(PlayerbotAI* ai) : MovementAction(ai, "ayamiss nr tank soak") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class AyamissSwarmerAoeAction : public AttackAction
    {
    public:
        AyamissSwarmerAoeAction(PlayerbotAI* ai) : AttackAction(ai, "ayamiss swarmer aoe") {}
        bool Execute(Event& event) override;
    };

    // Ossirian Actions
    class OssirianDodgeVortexAction : public MovementAction
    {
    public:
        OssirianDodgeVortexAction(PlayerbotAI* ai) : MovementAction(ai, "ossirian dodge vortex") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
        bool ShouldReactionInterruptMovement() const override { return true; }
    };

    class OssirianClickCrystalAction : public MovementAction
    {
    public:
        OssirianClickCrystalAction(PlayerbotAI* ai) : MovementAction(ai, "ossirian click crystal") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class OssirianKiteCrystalAction : public MovementAction
    {
    public:
        OssirianKiteCrystalAction(PlayerbotAI* ai) : MovementAction(ai, "ossirian kite crystal") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class OssirianOtPickupAction : public MovementAction
    {
    public:
        OssirianOtPickupAction(PlayerbotAI* ai) : MovementAction(ai, "ossirian ot pickup") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class OssirianDecurseAction : public MovementAction
    {
    public:
        OssirianDecurseAction(PlayerbotAI* ai) : MovementAction(ai, "ossirian decurse") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class OssirianWeaknessCastAction : public MovementAction
    {
    public:
        OssirianWeaknessCastAction(PlayerbotAI* ai) : MovementAction(ai, "ossirian weakness cast") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };
}
