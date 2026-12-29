#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"

namespace ai
{
    class BlackwingLairEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        BlackwingLairEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter blackwing lair", "blackwing lair", 469) {}
    };

    class BlackwingLairLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        BlackwingLairLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave blackwing lair", "blackwing lair", 469) {}
    };

    class BwlSuppressionRoomEnterTrigger : public Trigger
    {
    public:
        BwlSuppressionRoomEnterTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl enter suppression room", 2) {}
        bool IsActive() override;
    };

    class BwlSuppressionRoomLeaveTrigger : public Trigger
    {
    public:
        BwlSuppressionRoomLeaveTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl leave suppression room", 2) {}
        bool IsActive() override;
    };

    class SuppressionDeviceNeedStealthTrigger : public Trigger
    {
    public:
        SuppressionDeviceNeedStealthTrigger(PlayerbotAI* ai) : Trigger(ai, "suppression device need stealth", 1) {}

        bool IsActive() override
        {
            if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
                return false;

            if (bot->getClass() != CLASS_ROGUE)
                return false;

            if (ai->HasAura("stealth", bot))
                return false;

            std::list<GuidPosition> gos = AI_VALUE(std::list<GuidPosition>, "go usable filter::go trapped filter::entry filter::{gos in sight,suppression devices}");
            return !gos.empty();
        }
    };

    class SuppressionDeviceInSightTrigger : public Trigger
    {
    public:
        SuppressionDeviceInSightTrigger(PlayerbotAI* ai) : Trigger(ai, "suppression device in sight", 1) {}

        bool IsActive() override
        {
            if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
                return false;

            if (bot->getClass() != CLASS_ROGUE)
                return false;

            std::list<GuidPosition> gosInSight = AI_VALUE(std::list<GuidPosition>, "go usable filter::go trapped filter::entry filter::{gos in sight,suppression devices}");
            std::list<GuidPosition> gosClose = AI_VALUE(std::list<GuidPosition>, "entry filter::{gos close,suppression devices}");

            return !gosInSight.empty() && gosClose.empty();
        }
    };

    class SuppressionDeviceCloseTrigger : public Trigger
    {
    public:
        SuppressionDeviceCloseTrigger(PlayerbotAI* ai) : Trigger(ai, "suppression device close", 1) {}

        bool IsActive() override
        {
            if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
                return false;

            if (bot->getClass() != CLASS_ROGUE)
                return false;

            std::list<GuidPosition> gos = AI_VALUE(std::list<GuidPosition>, "go usable filter::go trapped filter::entry filter::{gos close,suppression devices}");
            return !gos.empty();
        }
    };

    class BwlTaskmasterHealingCircleTrigger : public Trigger
    {
    public:
        BwlTaskmasterHealingCircleTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl taskmaster healing circle", 1) {}
        bool IsActive() override;
    };

    class BwlShadowProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        BwlShadowProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "bwl shadow protection potion ready", 13459, 17548) {}

        bool IsActive() override
        {
            if (!sPlayerbotAIConfig.endgameEconomyAndResistance || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 469)
                return false;

            auto isShadowBoss = [](Unit* u) -> bool
            {
                if (!u || !u->IsAlive())
                    return false;
                uint32 const entry = u->GetEntry();
                return entry == 11583 || entry == 10162 || entry == 14601; // Nefarian, Lord Victor Nefarius, Ebonroc
            };

            if (!isShadowBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "current target"))) &&
                !isShadowBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "tank target"))))
                return false;

            return ItemBuffReadyTrigger::IsActive();
        }
    };

    // Boss Fight Enable / Disable Triggers
    class BwlStartRazorgoreTrigger : public StartBossFightTrigger
    {
    public:
        BwlStartRazorgoreTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "bwl start razorgore", "razorgore", 12435) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 469 && StartBossFightTrigger::IsActive(); }
    };
    class BwlEndRazorgoreTrigger : public EndBossFightTrigger
    {
    public:
        BwlEndRazorgoreTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "bwl end razorgore", "razorgore", 12435) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class BwlStartVaelastraszTrigger : public StartBossFightTrigger
    {
    public:
        BwlStartVaelastraszTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "bwl start vaelastrasz", "vaelastrasz", 13020) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 469 && StartBossFightTrigger::IsActive(); }
    };
    class BwlEndVaelastraszTrigger : public EndBossFightTrigger
    {
    public:
        BwlEndVaelastraszTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "bwl end vaelastrasz", "vaelastrasz", 13020) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class BwlStartBroodlordTrigger : public StartBossFightTrigger
    {
    public:
        BwlStartBroodlordTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "bwl start broodlord", "broodlord", 12017) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 469 && StartBossFightTrigger::IsActive(); }
    };
    class BwlEndBroodlordTrigger : public EndBossFightTrigger
    {
    public:
        BwlEndBroodlordTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "bwl end broodlord", "broodlord", 12017) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class BwlStartFiremawTrigger : public StartBossFightTrigger
    {
    public:
        BwlStartFiremawTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "bwl start firemaw", "firemaw", 11983) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 469 && StartBossFightTrigger::IsActive(); }
    };
    class BwlEndFiremawTrigger : public EndBossFightTrigger
    {
    public:
        BwlEndFiremawTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "bwl end firemaw", "firemaw", 11983) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class BwlStartEbonrocTrigger : public StartBossFightTrigger
    {
    public:
        BwlStartEbonrocTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "bwl start ebonroc", "ebonroc", 14601) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 469 && StartBossFightTrigger::IsActive(); }
    };
    class BwlEndEbonrocTrigger : public EndBossFightTrigger
    {
    public:
        BwlEndEbonrocTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "bwl end ebonroc", "ebonroc", 14601) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class BwlStartFlamegorTrigger : public StartBossFightTrigger
    {
    public:
        BwlStartFlamegorTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "bwl start flamegor", "flamegor", 11981) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 469 && StartBossFightTrigger::IsActive(); }
    };
    class BwlEndFlamegorTrigger : public EndBossFightTrigger
    {
    public:
        BwlEndFlamegorTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "bwl end flamegor", "flamegor", 11981) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class BwlStartChromaggusTrigger : public StartBossFightTrigger
    {
    public:
        BwlStartChromaggusTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "bwl start chromaggus", "chromaggus", 14020) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 469 && StartBossFightTrigger::IsActive(); }
    };
    class BwlEndChromaggusTrigger : public EndBossFightTrigger
    {
    public:
        BwlEndChromaggusTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "bwl end chromaggus", "chromaggus", 14020) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class BwlStartNefarianTrigger : public Trigger
    {
    public:
        BwlStartNefarianTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl start nefarian", 1) {}
        bool IsActive() override;
    };
    class BwlEndNefarianTrigger : public Trigger
    {
    public:
        BwlEndNefarianTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl end nefarian", 5) {}
        bool IsActive() override;
    };

    // Mechanic Triggers
    class BwlOnyxiaCloakTrigger : public Trigger
    {
    public:
        BwlOnyxiaCloakTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl need onyxia cloak", 2) {}
        bool IsActive() override;
    };

    class BwlRazorgoreControlOrbTrigger : public Trigger
    {
    public:
        BwlRazorgoreControlOrbTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl razorgore control orb", 1) {}
        bool IsActive() override;
    };

    class BwlRazorgoreDriveCharmTrigger : public Trigger
    {
    public:
        BwlRazorgoreDriveCharmTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl razorgore drive charm", 1) {}
        bool IsActive() override;
    };

    class BwlRazorgoreAddTargetTrigger : public Trigger
    {
    public:
        BwlRazorgoreAddTargetTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl razorgore add target", 1) {}
        bool IsActive() override;
    };

    class BwlRazorgoreConflagSwapTrigger : public Trigger
    {
    public:
        BwlRazorgoreConflagSwapTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl razorgore conflag swap", 1) {}
        bool IsActive() override;
    };

    class BwlVaelFlankTrigger : public Trigger
    {
    public:
        BwlVaelFlankTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl vael flank", 1) {}
        bool IsActive() override;
    };

    class BwlVaelBurningAdrenalineTrigger : public Trigger
    {
    public:
        BwlVaelBurningAdrenalineTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl vael burning adrenaline", 1) {}
        bool IsActive() override;
    };

    class BwlVaelOtTauntTrigger : public Trigger
    {
    public:
        BwlVaelOtTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl vael ot taunt", 1) {}
        bool IsActive() override;
    };

    class BwlBroodlordWallTankTrigger : public Trigger
    {
    public:
        BwlBroodlordWallTankTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl broodlord wall tank", 1) {}
        bool IsActive() override;
    };

    class BwlBroodlordBlastWaveRangeTrigger : public Trigger
    {
    public:
        BwlBroodlordBlastWaveRangeTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl broodlord range", 1) {}
        bool IsActive() override;
    };

    class BwlBroodlordMsHealTrigger : public Trigger
    {
    public:
        BwlBroodlordMsHealTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl broodlord ms heal", 1) {}
        bool IsActive() override;
    };

    class BwlFiremawOtTauntTrigger : public Trigger
    {
    public:
        BwlFiremawOtTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl firemaw ot taunt", 1) {}
        bool IsActive() override;
    };

    class BwlFiremawLosDropTrigger : public Trigger
    {
    public:
        BwlFiremawLosDropTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl firemaw los drop", 1) {}
        bool IsActive() override;
    };

    class BwlEbonrocSwapTrigger : public Trigger
    {
    public:
        BwlEbonrocSwapTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl ebonroc swap", 1) {}
        bool IsActive() override;
    };

    class BwlFlamegorTranqTrigger : public Trigger
    {
    public:
        BwlFlamegorTranqTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl flamegor tranq", 1) {}
        bool IsActive() override;
    };

    class BwlChromaggusCleanseTrigger : public Trigger
    {
    public:
        BwlChromaggusCleanseTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl chromaggus cleanse", 1) {}
        bool IsActive() override;
    };

    class BwlChromaggusSandTrigger : public Trigger
    {
    public:
        BwlChromaggusSandTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl chromaggus sand", 1) {}
        bool IsActive() override;
    };

    class BwlChromaggusBreathLosTrigger : public Trigger
    {
    public:
        BwlChromaggusBreathLosTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl chromaggus breath los", 1) {}
        bool IsActive() override;
    };

    class BwlChromaggusTranqTrigger : public Trigger
    {
    public:
        BwlChromaggusTranqTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl chromaggus tranq", 1) {}
        bool IsActive() override;
    };

    class BwlNefarianP1Trigger : public Trigger
    {
    public:
        BwlNefarianP1Trigger(PlayerbotAI* ai) : Trigger(ai, "bwl nefarian p1", 1) {}
        bool IsActive() override;
    };

    class BwlNefarianFearCounterTrigger : public Trigger
    {
    public:
        BwlNefarianFearCounterTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl nefarian fear counter", 1) {}
        bool IsActive() override;
    };

    class BwlNefarianDecurseTrigger : public Trigger
    {
    public:
        BwlNefarianDecurseTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl nefarian decurse", 1) {}
        bool IsActive() override;
    };

    class BwlNefarianClassCallTrigger : public Trigger
    {
    public:
        BwlNefarianClassCallTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl nefarian class call", 1) {}
        bool IsActive() override;
    };

    class BwlNefarianConstructTrigger : public Trigger
    {
    public:
        BwlNefarianConstructTrigger(PlayerbotAI* ai) : Trigger(ai, "bwl nefarian constructs", 1) {}
        bool IsActive() override;
    };
}
