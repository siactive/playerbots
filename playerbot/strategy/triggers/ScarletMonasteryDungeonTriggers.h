#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"

namespace ai
{
    class ScarletMonasteryEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        ScarletMonasteryEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter scarlet monastery", "scarlet monastery", 189) {}
    };

    class ScarletMonasteryLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        ScarletMonasteryLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave scarlet monastery", "scarlet monastery", 189) {}
    };

    // Boss start/end triggers
    class SmStartThalnosTrigger : public StartBossFightTrigger
    {
    public:
        SmStartThalnosTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "sm start thalnos", "sm thalnos", 4543) {}
        bool IsActive() override { return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 189 && StartBossFightTrigger::IsActive(); }
    };
    class SmEndThalnosTrigger : public EndBossFightTrigger
    {
    public:
        SmEndThalnosTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "sm end thalnos", "sm thalnos", 4543) {}
    };

    class SmStartLokseyTrigger : public StartBossFightTrigger
    {
    public:
        SmStartLokseyTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "sm start loksey", "sm loksey", 3974) {}
        bool IsActive() override { return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 189 && StartBossFightTrigger::IsActive(); }
    };
    class SmEndLokseyTrigger : public EndBossFightTrigger
    {
    public:
        SmEndLokseyTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "sm end loksey", "sm loksey", 3974) {}
    };

    class SmStartDoanTrigger : public StartBossFightTrigger
    {
    public:
        SmStartDoanTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "sm start doan", "sm doan", 6487) {}
        bool IsActive() override { return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 189 && StartBossFightTrigger::IsActive(); }
    };
    class SmEndDoanTrigger : public EndBossFightTrigger
    {
    public:
        SmEndDoanTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "sm end doan", "sm doan", 6487) {}
    };

    class SmStartHerodTrigger : public StartBossFightTrigger
    {
    public:
        SmStartHerodTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "sm start herod", "sm herod", 3975) {}
        bool IsActive() override { return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 189 && StartBossFightTrigger::IsActive(); }
    };
    class SmEndHerodTrigger : public EndBossFightTrigger
    {
    public:
        SmEndHerodTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "sm end herod", "sm herod", 3975) {}
    };

    class SmStartFairbanksTrigger : public StartBossFightTrigger
    {
    public:
        SmStartFairbanksTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "sm start fairbanks", "sm fairbanks", 4542) {}
        bool IsActive() override { return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 189 && StartBossFightTrigger::IsActive(); }
    };
    class SmEndFairbanksTrigger : public EndBossFightTrigger
    {
    public:
        SmEndFairbanksTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "sm end fairbanks", "sm fairbanks", 4542) {}
    };

    class SmStartCathedralTrigger : public Trigger
    {
    public:
        SmStartCathedralTrigger(PlayerbotAI* ai) : Trigger(ai, "sm start cathedral", 1) {}
        bool IsActive() override;
    };
    class SmEndCathedralTrigger : public Trigger
    {
    public:
        SmEndCathedralTrigger(PlayerbotAI* ai) : Trigger(ai, "sm end cathedral", 2) {}
        bool IsActive() override;
    };

    // Doan mechanics
    class SmDoanEvadeTrigger : public Trigger
    {
    public:
        SmDoanEvadeTrigger(PlayerbotAI* ai) : Trigger(ai, "sm doan evade", 1) {}
        bool IsActive() override;
    };
    class SmDoanRestorePetTrigger : public Trigger
    {
    public:
        SmDoanRestorePetTrigger(PlayerbotAI* ai) : Trigger(ai, "sm doan restore pet", 1) {}
        bool IsActive() override;
    };
    class SmDoanDispelTrigger : public Trigger
    {
    public:
        SmDoanDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "sm doan dispel", 1) {}
        bool IsActive() override;
    };

    // Herod mechanics
    class SmHerodEvadeTrigger : public Trigger
    {
    public:
        SmHerodEvadeTrigger(PlayerbotAI* ai) : Trigger(ai, "sm herod evade", 1) {}
        bool IsActive() override;
    };
    class SmHerodRestorePetTrigger : public Trigger
    {
    public:
        SmHerodRestorePetTrigger(PlayerbotAI* ai) : Trigger(ai, "sm herod restore pet", 1) {}
        bool IsActive() override;
    };

    // Fairbanks mechanics
    class SmFairbanksInterruptTrigger : public Trigger
    {
    public:
        SmFairbanksInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "sm fairbanks interrupt", 1) {}
        bool IsActive() override;
    };
    class SmFairbanksPurgeTrigger : public Trigger
    {
    public:
        SmFairbanksPurgeTrigger(PlayerbotAI* ai) : Trigger(ai, "sm fairbanks purge", 1) {}
        bool IsActive() override;
    };
    class SmFairbanksDecurseTrigger : public Trigger
    {
    public:
        SmFairbanksDecurseTrigger(PlayerbotAI* ai) : Trigger(ai, "sm fairbanks decurse", 1) {}
        bool IsActive() override;
    };
    class SmFairbanksDispelTrigger : public Trigger
    {
    public:
        SmFairbanksDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "sm fairbanks dispel", 1) {}
        bool IsActive() override;
    };

    // Cathedral (Mograine & Whitemane) mechanics
    class SmCathedralInterruptTrigger : public Trigger
    {
    public:
        SmCathedralInterruptTrigger(PlayerbotAI* ai) : Trigger(ai, "sm cathedral interrupt", 1) {}
        bool IsActive() override;
    };
    class SmCathedralSwitchWhitemaneTrigger : public Trigger
    {
    public:
        SmCathedralSwitchWhitemaneTrigger(PlayerbotAI* ai) : Trigger(ai, "sm cathedral switch whitemane", 1) {}
        bool IsActive() override;
    };
    class SmCathedralTankBothTrigger : public Trigger
    {
    public:
        SmCathedralTankBothTrigger(PlayerbotAI* ai) : Trigger(ai, "sm cathedral tank both", 1) {}
        bool IsActive() override;
    };
    class SmCathedralPurgeTrigger : public Trigger
    {
    public:
        SmCathedralPurgeTrigger(PlayerbotAI* ai) : Trigger(ai, "sm cathedral purge", 1) {}
        bool IsActive() override;
    };
    class SmCathedralDispelMcTrigger : public Trigger
    {
    public:
        SmCathedralDispelMcTrigger(PlayerbotAI* ai) : Trigger(ai, "sm cathedral dispel mc", 1) {}
        bool IsActive() override;
    };
}
