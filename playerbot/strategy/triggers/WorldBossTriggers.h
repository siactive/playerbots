#pragma once
#include "DungeonTriggers.h"
#include "playerbot/strategy/Trigger.h"

namespace ai
{
    class KazzakMarkCurseTrigger : public Trigger
    {
    public:
        KazzakMarkCurseTrigger(PlayerbotAI* ai) : Trigger(ai, "kazzak mark of kazzak", 1) {}
        bool IsActive() override;
    };

    class KazzakTwistedReflectionTrigger : public Trigger
    {
    public:
        KazzakTwistedReflectionTrigger(PlayerbotAI* ai) : Trigger(ai, "kazzak twisted reflection", 1) {}
        bool IsActive() override;
    };

    class KazzakPetRecallTrigger : public Trigger
    {
    public:
        KazzakPetRecallTrigger(PlayerbotAI* ai) : Trigger(ai, "kazzak recall pet", 1) {}
        bool IsActive() override;
    };

    class AzuregosReflectTrigger : public Trigger
    {
    public:
        AzuregosReflectTrigger(PlayerbotAI* ai) : Trigger(ai, "azuregos spell reflect", 1) {}
        bool IsActive() override;
    };

    class AzuregosVacuumReengageTrigger : public Trigger
    {
    public:
        AzuregosVacuumReengageTrigger(PlayerbotAI* ai) : Trigger(ai, "azuregos arcane vacuum", 1) {}
        bool IsActive() override;
    };

    class EmeraldDragonDreamFogTrigger : public CloseToCreatureHazardTrigger
    {
    public:
        EmeraldDragonDreamFogTrigger(PlayerbotAI* ai)
            : CloseToCreatureHazardTrigger(ai, "dream fog too close", 15224, 12.0f, 15) {}

    private:
        std::list<ObjectGuid> GetPossibleHazards() override;
    };

    class EmeraldDragonTailSweepTrigger : public Trigger
    {
    public:
        EmeraldDragonTailSweepTrigger(PlayerbotAI* ai) : Trigger(ai, "emerald dragon tail sweep", 1) {}
        bool IsActive() override;
    };
}
