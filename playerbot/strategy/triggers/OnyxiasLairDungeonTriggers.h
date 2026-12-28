#pragma once
#include "DungeonTriggers.h"

namespace ai
{
    class OnyxiasLairEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        OnyxiasLairEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter onyxias lair", "onyxias lair", 249) {}
    };

    class OnyxiasLairLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        OnyxiasLairLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave onyxias lair", "onyxias lair", 249) {}
    };

    class OnyxiaStartFightTrigger : public StartBossFightTrigger
    {
    public:
        OnyxiaStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start onyxia fight", "onyxia", 10184) {}
    };

    class OnyxiaEndFightTrigger : public EndBossFightTrigger
    {
    public:
        OnyxiaEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end onyxia fight", "onyxia", 10184) {}
    };

    class OnyxiaPhase1TankPositionTrigger : public Trigger
    {
    public:
        OnyxiaPhase1TankPositionTrigger(PlayerbotAI* ai) : Trigger(ai, "onyxia phase 1 tank position", 1) {}
        bool IsActive() override;
    };

    class OnyxiaFlankPositionTrigger : public Trigger
    {
    public:
        OnyxiaFlankPositionTrigger(PlayerbotAI* ai) : Trigger(ai, "onyxia flank position", 1) {}
        bool IsActive() override;
    };

    class OnyxiaWhelpFocusTrigger : public Trigger
    {
    public:
        OnyxiaWhelpFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "onyxia whelp focus", 1) {}
        bool IsActive() override;
    };

    class OnyxiaFireballSpreadTrigger : public Trigger
    {
    public:
        OnyxiaFireballSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "onyxia fireball spread", 1) {}
        bool IsActive() override;
    };

    class OnyxiaDeepBreathTrigger : public Trigger
    {
    public:
        OnyxiaDeepBreathTrigger(PlayerbotAI* ai) : Trigger(ai, "onyxia deep breath", 1) {}
        bool IsActive() override;
    };

    class OnyxiaFearCounterTrigger : public Trigger
    {
    public:
        OnyxiaFearCounterTrigger(PlayerbotAI* ai) : Trigger(ai, "onyxia fear counter", 1) {}
        bool IsActive() override;
    };

    class OnyxiaPhase3TauntTrigger : public Trigger
    {
    public:
        OnyxiaPhase3TauntTrigger(PlayerbotAI* ai) : Trigger(ai, "onyxia phase 3 taunt", 1) {}
        bool IsActive() override;
    };
}
