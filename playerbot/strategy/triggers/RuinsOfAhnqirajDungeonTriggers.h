#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"
#include "playerbot/strategy/generic/RuinsOfAhnqirajDungeonStrategies.h"

namespace ai
{
    class RuinsOfAhnqirajEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        RuinsOfAhnqirajEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter ruins of ahnqiraj", "ruins of ahnqiraj", 509) {}
        bool IsActive() override;
    };

    class RuinsOfAhnqirajLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        RuinsOfAhnqirajLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave ruins of ahnqiraj", "ruins of ahnqiraj", 509) {}
        bool IsActive() override;
    };

    // Trash & Event Triggers
    class Aq20AndorovStartTrigger : public Trigger
    {
    public:
        Aq20AndorovStartTrigger(PlayerbotAI* ai) : Trigger(ai, "aq20 andorov start", 2) {}
        bool IsActive() override;
    };

    class Aq20AnubisathExplodeTrigger : public Trigger
    {
    public:
        Aq20AnubisathExplodeTrigger(PlayerbotAI* ai) : Trigger(ai, "aq20 anubisath explode", 1) {}
        bool IsActive() override;
    };

    class Aq20AnubisathPlagueTrigger : public Trigger
    {
    public:
        Aq20AnubisathPlagueTrigger(PlayerbotAI* ai) : Trigger(ai, "aq20 anubisath plague", 1) {}
        bool IsActive() override;
    };

    class Aq20AnubisathMeteorTrigger : public Trigger
    {
    public:
        Aq20AnubisathMeteorTrigger(PlayerbotAI* ai) : Trigger(ai, "aq20 anubisath meteor", 1) {}
        bool IsActive() override;
    };

    // Kurinnaxx (15348)
    class KurinnaxxStartFightTrigger : public StartBossFightTrigger
    {
    public:
        KurinnaxxStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start kurinnaxx fight", "kurinnaxx", 15348) {}
        bool IsActive() override;
    };

    class KurinnaxxEndFightTrigger : public EndBossFightTrigger
    {
    public:
        KurinnaxxEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end kurinnaxx fight", "kurinnaxx", 15348) {}
    };

    class KurinnaxxSandTrapTrigger : public Trigger
    {
    public:
        KurinnaxxSandTrapTrigger(PlayerbotAI* ai) : Trigger(ai, "kurinnaxx sand trap", 1) {}
        bool IsActive() override;
    };

    class KurinnaxxTankSwapTrigger : public Trigger
    {
    public:
        KurinnaxxTankSwapTrigger(PlayerbotAI* ai) : Trigger(ai, "kurinnaxx tank swap", 1) {}
        bool IsActive() override;
    };

    class KurinnaxxFlankPositionTrigger : public Trigger
    {
    public:
        KurinnaxxFlankPositionTrigger(PlayerbotAI* ai) : Trigger(ai, "kurinnaxx flank position", 1) {}
        bool IsActive() override;
    };

    // General Rajaxx (15341)
    class RajaxxStartFightTrigger : public Trigger
    {
    public:
        RajaxxStartFightTrigger(PlayerbotAI* ai) : Trigger(ai, "start rajaxx fight", 1) {}
        bool IsActive() override;
    };

    class RajaxxEndFightTrigger : public Trigger
    {
    public:
        RajaxxEndFightTrigger(PlayerbotAI* ai) : Trigger(ai, "end rajaxx fight", 5) {}
        bool IsActive() override;
    };

    class RajaxxHealAndorovTrigger : public Trigger
    {
    public:
        RajaxxHealAndorovTrigger(PlayerbotAI* ai) : Trigger(ai, "rajaxx heal andorov", 1) {}
        bool IsActive() override;
    };

    class RajaxxTargetPriorityTrigger : public Trigger
    {
    public:
        RajaxxTargetPriorityTrigger(PlayerbotAI* ai) : Trigger(ai, "rajaxx target priority", 1) {}
        bool IsActive() override;
    };

    class RajaxxPurgeEnlargeTrigger : public Trigger
    {
    public:
        RajaxxPurgeEnlargeTrigger(PlayerbotAI* ai) : Trigger(ai, "rajaxx purge enlarge", 1) {}
        bool IsActive() override;
    };

    class RajaxxDodgeLightningCloudTrigger : public Trigger
    {
    public:
        RajaxxDodgeLightningCloudTrigger(PlayerbotAI* ai) : Trigger(ai, "rajaxx dodge lightning cloud", 1) {}
        bool IsActive() override;
    };

    class RajaxxWallTankTrigger : public Trigger
    {
    public:
        RajaxxWallTankTrigger(PlayerbotAI* ai) : Trigger(ai, "rajaxx wall tank", 1) {}
        bool IsActive() override;
    };

    // Moam (15340)
    class MoamStartFightTrigger : public StartBossFightTrigger
    {
    public:
        MoamStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start moam fight", "moam", 15340) {}
        bool IsActive() override;
    };

    class MoamEndFightTrigger : public EndBossFightTrigger
    {
    public:
        MoamEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end moam fight", "moam", 15340) {}
    };

    class MoamManaDrainTrigger : public Trigger
    {
    public:
        MoamManaDrainTrigger(PlayerbotAI* ai) : Trigger(ai, "moam mana drain", 1) {}
        bool IsActive() override;
    };

    class MoamManaFiendsTrigger : public Trigger
    {
    public:
        MoamManaFiendsTrigger(PlayerbotAI* ai) : Trigger(ai, "moam mana fiends", 1) {}
        bool IsActive() override;
    };

    // Buru the Gorger (15370)
    class BuruStartFightTrigger : public StartBossFightTrigger
    {
    public:
        BuruStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start buru fight", "buru", 15370) {}
        bool IsActive() override;
    };

    class BuruEndFightTrigger : public EndBossFightTrigger
    {
    public:
        BuruEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end buru fight", "buru", 15370) {}
    };

    class BuruFixateKiteTrigger : public Trigger
    {
    public:
        BuruFixateKiteTrigger(PlayerbotAI* ai) : Trigger(ai, "buru fixate kite", 1) {}
        bool IsActive() override;
    };

    class BuruTargetPriorityTrigger : public Trigger
    {
    public:
        BuruTargetPriorityTrigger(PlayerbotAI* ai) : Trigger(ai, "buru target priority", 1) {}
        bool IsActive() override;
    };

    class BuruCreepingPlagueSpreadTrigger : public Trigger
    {
    public:
        BuruCreepingPlagueSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "buru creeping plague spread", 1) {}
        bool IsActive() override;
    };

    // Ayamiss the Hunter (15369)
    class AyamissStartFightTrigger : public StartBossFightTrigger
    {
    public:
        AyamissStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start ayamiss fight", "ayamiss", 15369) {}
        bool IsActive() override;
    };

    class AyamissEndFightTrigger : public EndBossFightTrigger
    {
    public:
        AyamissEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end ayamiss fight", "ayamiss", 15369) {}
    };

    class AyamissLarvaFocusTrigger : public Trigger
    {
    public:
        AyamissLarvaFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "ayamiss larva focus", 1) {}
        bool IsActive() override;
    };

    class AyamissNrTankSoakTrigger : public Trigger
    {
    public:
        AyamissNrTankSoakTrigger(PlayerbotAI* ai) : Trigger(ai, "ayamiss nr tank soak", 1) {}
        bool IsActive() override;
    };

    class AyamissSwarmerAoeTrigger : public Trigger
    {
    public:
        AyamissSwarmerAoeTrigger(PlayerbotAI* ai) : Trigger(ai, "ayamiss swarmer aoe", 1) {}
        bool IsActive() override;
    };

    // Ossirian the Unscarred (15339)
    class OssirianStartFightTrigger : public StartBossFightTrigger
    {
    public:
        OssirianStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start ossirian fight", "ossirian", 15339) {}
        bool IsActive() override;
    };

    class OssirianEndFightTrigger : public EndBossFightTrigger
    {
    public:
        OssirianEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end ossirian fight", "ossirian", 15339) {}
    };

    class OssirianSandVortexTrigger : public Trigger
    {
    public:
        OssirianSandVortexTrigger(PlayerbotAI* ai) : Trigger(ai, "ossirian sand vortex", 1) {}
        bool IsActive() override;
    };

    class OssirianClickCrystalTrigger : public Trigger
    {
    public:
        OssirianClickCrystalTrigger(PlayerbotAI* ai) : Trigger(ai, "ossirian click crystal", 1) {}
        bool IsActive() override;
    };

    class OssirianKiteCrystalTrigger : public Trigger
    {
    public:
        OssirianKiteCrystalTrigger(PlayerbotAI* ai) : Trigger(ai, "ossirian kite crystal", 1) {}
        bool IsActive() override;
    };

    class OssirianOtPickupTrigger : public Trigger
    {
    public:
        OssirianOtPickupTrigger(PlayerbotAI* ai) : Trigger(ai, "ossirian ot pickup", 1) {}
        bool IsActive() override;
    };

    class OssirianDecurseTrigger : public Trigger
    {
    public:
        OssirianDecurseTrigger(PlayerbotAI* ai) : Trigger(ai, "ossirian decurse", 1) {}
        bool IsActive() override;
    };

    class OssirianWeaknessCastTrigger : public Trigger
    {
    public:
        OssirianWeaknessCastTrigger(PlayerbotAI* ai) : Trigger(ai, "ossirian weakness cast", 1) {}
        bool IsActive() override;
    };
}
