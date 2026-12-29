#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"
#include "playerbot/PlayerbotAIConfig.h"

namespace ai
{
    class ZulGurubEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        ZulGurubEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter zulgurub", "zulgurub", 309) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EnterDungeonTrigger::IsActive(); }
    };

    class ZulGurubLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        ZulGurubLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave zulgurub", "zulgurub", 309) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && LeaveDungeonTrigger::IsActive(); }
    };

    // Boss Fight Start / End Triggers (8 standard + 2 optional)
    class ZgStartJeklikTrigger : public StartBossFightTrigger
    {
    public:
        ZgStartJeklikTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "zg start jeklik", "jeklik", 14517) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 309 && StartBossFightTrigger::IsActive(); }
    };
    class ZgEndJeklikTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndJeklikTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end jeklik", "jeklik", 14517) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class ZgStartVenoxisTrigger : public StartBossFightTrigger
    {
    public:
        ZgStartVenoxisTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "zg start venoxis", "venoxis", 14507) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 309 && StartBossFightTrigger::IsActive(); }
    };
    class ZgEndVenoxisTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndVenoxisTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end venoxis", "venoxis", 14507) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class ZgStartMarliTrigger : public StartBossFightTrigger
    {
    public:
        ZgStartMarliTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "zg start marli", "marli", 14510) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 309 && StartBossFightTrigger::IsActive(); }
    };
    class ZgEndMarliTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndMarliTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end marli", "marli", 14510) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class ZgStartMandokirTrigger : public StartBossFightTrigger
    {
    public:
        ZgStartMandokirTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "zg start mandokir", "mandokir", 11382) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 309 && StartBossFightTrigger::IsActive(); }
    };
    class ZgEndMandokirTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndMandokirTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end mandokir", "mandokir", 11382) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class ZgStartThekalTrigger : public Trigger
    {
    public:
        ZgStartThekalTrigger(PlayerbotAI* ai) : Trigger(ai, "zg start thekal", 1) {}
        bool IsActive() override;
    };
    class ZgEndThekalTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndThekalTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end thekal", "thekal", 14509) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class ZgStartArlokkTrigger : public StartBossFightTrigger
    {
    public:
        ZgStartArlokkTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "zg start arlokk", "arlokk", 14515) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 309 && StartBossFightTrigger::IsActive(); }
    };
    class ZgEndArlokkTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndArlokkTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end arlokk", "arlokk", 14515) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class ZgStartJindoTrigger : public StartBossFightTrigger
    {
    public:
        ZgStartJindoTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "zg start jindo", "jindo", 11380) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 309 && StartBossFightTrigger::IsActive(); }
    };
    class ZgEndJindoTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndJindoTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end jindo", "jindo", 11380) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class ZgStartHakkarTrigger : public StartBossFightTrigger
    {
    public:
        ZgStartHakkarTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "zg start hakkar", "hakkar", 14834) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 309 && StartBossFightTrigger::IsActive(); }
    };
    class ZgEndHakkarTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndHakkarTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end hakkar", "hakkar", 14834) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class ZgStartEdgeOfMadnessTrigger : public Trigger
    {
    public:
        ZgStartEdgeOfMadnessTrigger(PlayerbotAI* ai) : Trigger(ai, "zg start edge of madness", 1) {}
        bool IsActive() override;
    };
    class ZgEndEdgeOfMadnessTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndEdgeOfMadnessTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end edge of madness", "edge of madness", 15082) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    class ZgStartGahzrankaTrigger : public StartBossFightTrigger
    {
    public:
        ZgStartGahzrankaTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "zg start gahzranka", "gahzranka", 15114) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 309 && StartBossFightTrigger::IsActive(); }
    };
    class ZgEndGahzrankaTrigger : public EndBossFightTrigger
    {
    public:
        ZgEndGahzrankaTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "zg end gahzranka", "gahzranka", 15114) {}
        bool IsActive() override { return sPlayerbotAIConfig.classicRaidMechanics && EndBossFightTrigger::IsActive(); }
    };

    // Mechanic Triggers
    class ZgJeklikInterruptHealTrigger : public Trigger
    {
    public:
        ZgJeklikInterruptHealTrigger(PlayerbotAI* ai) : Trigger(ai, "zg jeklik interrupt heal", 1) {}
        bool IsActive() override;
    };

    class ZgJeklikBatsTrigger : public Trigger
    {
    public:
        ZgJeklikBatsTrigger(PlayerbotAI* ai) : Trigger(ai, "zg jeklik bats", 1) {}
        bool IsActive() override;
    };

    class ZgJeklikRangeTrigger : public Trigger
    {
    public:
        ZgJeklikRangeTrigger(PlayerbotAI* ai) : Trigger(ai, "zg jeklik range", 1) {}
        bool IsActive() override;
    };

    class ZgJeklikFireBombHazardTrigger : public CloseToHazardTrigger
    {
    public:
        ZgJeklikFireBombHazardTrigger(PlayerbotAI* ai) : CloseToHazardTrigger(ai, "zg jeklik fire bomb", 1, 7.0f, 30) {}
    private:
        std::list<ObjectGuid> GetPossibleHazards() override
        {
            if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 309)
                return {};
            return AI_VALUE2(std::list<ObjectGuid>, "nearest game objects no los", 180125);
        }
    };

    class ZgVenoxisCobrasTrigger : public Trigger
    {
    public:
        ZgVenoxisCobrasTrigger(PlayerbotAI* ai) : Trigger(ai, "zg venoxis cobras", 1) {}
        bool IsActive() override;
    };

    class ZgVenoxisPurgeTrigger : public Trigger
    {
    public:
        ZgVenoxisPurgeTrigger(PlayerbotAI* ai) : Trigger(ai, "zg venoxis purge", 1) {}
        bool IsActive() override;
    };

    class ZgVenoxisSpreadRangeTrigger : public Trigger
    {
    public:
        ZgVenoxisSpreadRangeTrigger(PlayerbotAI* ai) : Trigger(ai, "zg venoxis spread", 1) {}
        bool IsActive() override;
    };

    class ZgVenoxisPoisonDodgeTrigger : public Trigger
    {
    public:
        ZgVenoxisPoisonDodgeTrigger(PlayerbotAI* ai) : Trigger(ai, "zg venoxis poison", 1) {}
        bool IsActive() override;
    };

    class ZgMarliSpidersTrigger : public Trigger
    {
    public:
        ZgMarliSpidersTrigger(PlayerbotAI* ai) : Trigger(ai, "zg marli spiders", 1) {}
        bool IsActive() override;
    };

    class ZgMarliDrainLifeTrigger : public Trigger
    {
    public:
        ZgMarliDrainLifeTrigger(PlayerbotAI* ai) : Trigger(ai, "zg marli drain life", 1) {}
        bool IsActive() override;
    };

    class ZgMarliCleanseTrigger : public Trigger
    {
    public:
        ZgMarliCleanseTrigger(PlayerbotAI* ai) : Trigger(ai, "zg marli cleanse", 1) {}
        bool IsActive() override;
    };

    class ZgMarliFreedomTauntTrigger : public Trigger
    {
    public:
        ZgMarliFreedomTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "zg marli freedom taunt", 1) {}
        bool IsActive() override;
    };

    class ZgMandokirGazeFreezeTrigger : public Trigger
    {
    public:
        ZgMandokirGazeFreezeTrigger(PlayerbotAI* ai) : Trigger(ai, "zg mandokir gaze freeze", 1) {}
        bool IsActive() override;
    };

    class ZgMandokirOhganTrigger : public Trigger
    {
    public:
        ZgMandokirOhganTrigger(PlayerbotAI* ai) : Trigger(ai, "zg mandokir ohgan", 1) {}
        bool IsActive() override;
    };

    class ZgMandokirTauntTrigger : public Trigger
    {
    public:
        ZgMandokirTauntTrigger(PlayerbotAI* ai) : Trigger(ai, "zg mandokir taunt", 1) {}
        bool IsActive() override;
    };

    class ZgMandokirWhirlwindTrigger : public Trigger
    {
    public:
        ZgMandokirWhirlwindTrigger(PlayerbotAI* ai) : Trigger(ai, "zg mandokir whirlwind", 1) {}
        bool IsActive() override;
    };

    class ZgThekalBalanceTrigger : public Trigger
    {
    public:
        ZgThekalBalanceTrigger(PlayerbotAI* ai) : Trigger(ai, "zg thekal balance", 1) {}
        bool IsActive() override;
    };

    class ZgThekalInterruptPurgeTrigger : public Trigger
    {
    public:
        ZgThekalInterruptPurgeTrigger(PlayerbotAI* ai) : Trigger(ai, "zg thekal interrupt purge", 1) {}
        bool IsActive() override;
    };

    class ZgThekalTranqTrigger : public Trigger
    {
    public:
        ZgThekalTranqTrigger(PlayerbotAI* ai) : Trigger(ai, "zg thekal tranq", 1) {}
        bool IsActive() override;
    };

    class ZgThekalWallTankTrigger : public Trigger
    {
    public:
        ZgThekalWallTankTrigger(PlayerbotAI* ai) : Trigger(ai, "zg thekal wall tank", 1) {}
        bool IsActive() override;
    };

    class ZgArlokkMarkTrigger : public Trigger
    {
    public:
        ZgArlokkMarkTrigger(PlayerbotAI* ai) : Trigger(ai, "zg arlokk mark", 1) {}
        bool IsActive() override;
    };

    class ZgArlokkProwlersTrigger : public Trigger
    {
    public:
        ZgArlokkProwlersTrigger(PlayerbotAI* ai) : Trigger(ai, "zg arlokk prowlers", 1) {}
        bool IsActive() override;
    };

    class ZgArlokkTauntWhirlwindTrigger : public Trigger
    {
    public:
        ZgArlokkTauntWhirlwindTrigger(PlayerbotAI* ai) : Trigger(ai, "zg arlokk taunt whirlwind", 1) {}
        bool IsActive() override;
    };

    class ZgJindoPriorityTrigger : public Trigger
    {
    public:
        ZgJindoPriorityTrigger(PlayerbotAI* ai) : Trigger(ai, "zg jindo priority", 1) {}
        bool IsActive() override;
    };

    class ZgJindoDispelTrigger : public Trigger
    {
    public:
        ZgJindoDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "zg jindo dispel", 1) {}
        bool IsActive() override;
    };

    class ZgJindoSkeletonsTrigger : public Trigger
    {
    public:
        ZgJindoSkeletonsTrigger(PlayerbotAI* ai) : Trigger(ai, "zg jindo skeletons", 1) {}
        bool IsActive() override;
    };

    class ZgHakkarSpreadTrigger : public Trigger
    {
    public:
        ZgHakkarSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "zg hakkar spread", 1) {}
        bool IsActive() override;
    };

    class ZgHakkarMcCcTrigger : public Trigger
    {
    public:
        ZgHakkarMcCcTrigger(PlayerbotAI* ai) : Trigger(ai, "zg hakkar mc cc", 1) {}
        bool IsActive() override;
    };

    class ZgHakkarSonSoakTrigger : public Trigger
    {
    public:
        ZgHakkarSonSoakTrigger(PlayerbotAI* ai) : Trigger(ai, "zg hakkar son soak", 1) {}
        bool IsActive() override;
    };

    class ZgEdgeOfMadnessTrigger : public Trigger
    {
    public:
        ZgEdgeOfMadnessTrigger(PlayerbotAI* ai) : Trigger(ai, "zg edge of madness", 1) {}
        bool IsActive() override;
    };

    class ZgGahzrankaTrigger : public Trigger
    {
    public:
        ZgGahzrankaTrigger(PlayerbotAI* ai) : Trigger(ai, "zg gahzranka", 1) {}
        bool IsActive() override;
    };
}
