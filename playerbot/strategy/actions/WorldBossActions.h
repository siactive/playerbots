#pragma once
#include "MovementActions.h"
#include "GenericSpellActions.h"

namespace ai
{
    class KazzakMarkDecurseAction : public MovementAction
    {
    public:
        KazzakMarkDecurseAction(PlayerbotAI* ai) : MovementAction(ai, "kazzak decurse") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class KazzakTwistedReflectionDispelAction : public MovementAction
    {
    public:
        KazzakTwistedReflectionDispelAction(PlayerbotAI* ai) : MovementAction(ai, "kazzak dispel twisted reflection") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class KazzakPetRecallAction : public Action
    {
    public:
        KazzakPetRecallAction(PlayerbotAI* ai) : Action(ai, "kazzak recall pet") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class AzuregosReflectShootAction : public CastShootAction
    {
    public:
        AzuregosReflectShootAction(PlayerbotAI* ai) : CastShootAction(ai) {}
        std::string getName() override { return "azuregos reflect shoot"; }
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class AzuregosTankReengageAction : public MovementAction
    {
    public:
        AzuregosTankReengageAction(PlayerbotAI* ai) : MovementAction(ai, "azuregos tank reengage") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class EmeraldDragonFlankAction : public MovementAction
    {
    public:
        EmeraldDragonFlankAction(PlayerbotAI* ai) : MovementAction(ai, "emerald dragon flank") {}
        bool isPossible() override;
        bool Execute(Event& event) override;
    };
}
