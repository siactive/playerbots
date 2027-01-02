#pragma once

#include "playerbot/strategy/Action.h"
#include "AttackAction.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/playerbot.h"
#include "playerbot/LootObjectStack.h"
#include "ChooseRpgTargetAction.h"

namespace ai
{
    class DpsAoeAction : public AttackAction
    {
    public:
        DpsAoeAction(PlayerbotAI* ai) : AttackAction(ai, "dps aoe") {}
        std::string GetTargetName() override { return "dps aoe target"; }
        ActionChannel GetActionChannel() const override { return ActionChannel::OffGcd; }
    };

    class DpsAssistAction : public AttackAction
    {
    public:
        DpsAssistAction(PlayerbotAI* ai) : AttackAction(ai, "dps assist") {}
        std::string GetTargetName() override { return "dps target"; } 
        ActionChannel GetActionChannel() const override { return ActionChannel::OffGcd; }
        bool isUseful() override;
        bool Execute(Event& event) override;
    };

    class TankAssistAction : public AttackAction
    {
    public:
        TankAssistAction(PlayerbotAI* ai) : AttackAction(ai, "tank assist") {}
        std::string GetTargetName() override { return "tank target"; }
        ActionChannel GetActionChannel() const override { return ActionChannel::OffGcd; }
        bool Execute(Event& event) override;
    };

    class AttackAnythingAction : public AttackAction
    {
    private:
        time_t patrolHoldStart = 0;
        time_t patrolHoldCooldownUntil = 0;
        ObjectGuid patrolHoldTargetGuid;
    public:
        AttackAnythingAction(PlayerbotAI* ai) : AttackAction(ai, "attack anything") {}
        std::string GetTargetName() override { return "grind target"; }
        ActionChannel GetActionChannel() const override { return ActionChannel::OffGcd; }

        bool isUseful() override;
        bool isPossible() override;
        bool Execute(Event& event) override;
    };

    class AttackLeastHpTargetAction : public AttackAction
    {
    public:
        AttackLeastHpTargetAction(PlayerbotAI* ai) : AttackAction(ai, "attack least hp target") {}
        std::string GetTargetName() override { return "least hp target"; }
        ActionChannel GetActionChannel() const override { return ActionChannel::OffGcd; }
    };

    class AttackEnemyPlayerAction : public AttackAction
    {
    public:
        AttackEnemyPlayerAction(PlayerbotAI* ai) : AttackAction(ai, "attack enemy player") {}
        std::string GetTargetName() override { return "enemy player target"; }
        ActionChannel GetActionChannel() const override { return ActionChannel::OffGcd; }
        bool isUseful() override;
    };

    class AttackEnemyFlagCarrierAction : public AttackAction
    {
    public:
        AttackEnemyFlagCarrierAction(PlayerbotAI* ai) : AttackAction(ai, "attack enemy flag carrier") {}
        std::string GetTargetName() override { return "enemy flag carrier"; }
        ActionChannel GetActionChannel() const override { return ActionChannel::OffGcd; }
        bool isUseful() override;
    };

    class SelectNewTargetAction : public Action
    {
    public:
        SelectNewTargetAction(PlayerbotAI* ai) : Action(ai, "select new target") {}
        ActionChannel GetActionChannel() const override { return ActionChannel::OffGcd; }
        bool Execute(Event& event) override;
    };
}
