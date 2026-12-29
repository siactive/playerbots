#pragma once
#include "DungeonActions.h"
#include "ChangeStrategyAction.h"
#include "MovementActions.h"
#include "UseItemAction.h"
#include "playerbot/strategy/values/GuidPositionValues.h"

namespace ai
{
    const uint32 SPELL_DISARM_TRAP = 1842;

    class BlackwingLairEnableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        BlackwingLairEnableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "enable blackwing lair strategy", "+blackwing lair") {}
    };

    class BlackwingLairDisableDungeonStrategyAction : public ChangeAllStrategyAction
    {
    public:
        BlackwingLairDisableDungeonStrategyAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "disable blackwing lair strategy", "-blackwing lair") {}
    };

    class BwlEnableSuppressionRoomAction : public ChangeAllStrategyAction
    {
    public:
        BwlEnableSuppressionRoomAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "bwl enable suppression room", "+suppression room") {}
    };

    class BwlDisableSuppressionRoomAction : public ChangeAllStrategyAction
    {
    public:
        BwlDisableSuppressionRoomAction(PlayerbotAI* ai) : ChangeAllStrategyAction(ai, "bwl disable suppression room", "-suppression room") {}
    };

    class MoveToSuppressionDeviceAction : public MovementAction
    {
    public:
        MoveToSuppressionDeviceAction(PlayerbotAI* ai) : MovementAction(ai, "move to suppression device") {}

        bool Execute(Event& event) override
        {
            std::list<GuidPosition> gos = AI_VALUE(std::list<GuidPosition>, "go usable filter::go trapped filter::entry filter::{gos in sight,suppression devices}");

            if (gos.empty())
                return false;

            WorldPosition botPos(bot);
            GuidPosition closest;
            float closestDist = FLT_MAX;

            for (const GuidPosition& gp : gos)
            {
                float dist = botPos.distance(gp);
                if (dist < closestDist)
                {
                    closestDist = dist;
                    closest = gp;
                }
            }

            if (!closest)
                return false;

            if (ai->HasStrategy("debug move", BotState::BOT_STATE_NON_COMBAT))
            {
                ai->TellPlayerNoFacing(GetMaster(), "Moving to Suppression Device at " + std::to_string((int)closestDist) + " yards");
            }

            return MoveTo(closest.getMapId(), closest.getX(), closest.getY(), closest.getZ());
        }

        bool isPossible() override
        {
            return ai->CanMove();
        }

        bool isUseful() override
        {
            return bot && bot->IsInWorld() && bot->GetMapId() == 469 && bot->getClass() == CLASS_ROGUE;
        }
    };

    class StealthForSuppressionDeviceAction : public Action
    {
    public:
        StealthForSuppressionDeviceAction(PlayerbotAI* ai) : Action(ai, "stealth for suppression device") {}

        bool Execute(Event& event) override
        {
            if (bot->getClass() != CLASS_ROGUE)
                return false;

            if (ai->HasAura("stealth", bot))
                return false;

            if (ai->CastSpell("stealth", bot))
            {
                ai->ChangeStrategy("+stealthed", BotState::BOT_STATE_COMBAT);
                ai->ChangeStrategy("+stealthed", BotState::BOT_STATE_NON_COMBAT);
                bot->InterruptSpell(CURRENT_MELEE_SPELL);
                return true;
            }

            return false;
        }

        bool isPossible() override
        {
            return bot->getClass() == CLASS_ROGUE && !ai->HasAura("stealth", bot);
        }

        bool isUseful() override
        {
            if (ai->HasAura("stealth", bot))
                return false;

            return !ai->HasAura(23333, bot) && !ai->HasAura(23335, bot) && !ai->HasAura(34976, bot);
        }
    };

    class DeactivateSuppressionDeviceAction : public Action
    {
    public:
        DeactivateSuppressionDeviceAction(PlayerbotAI* ai) : Action(ai, "deactivate suppression device") {}

        bool Execute(Event& event) override
        {
            std::list<GuidPosition> gos = AI_VALUE(std::list<GuidPosition>, "entry filter::{gos close,suppression devices}");

            if (gos.empty())
                return false;

            for (const GuidPosition& guidPos : gos)
            {
                GameObject* go = ai->GetGameObject(guidPos);
                if (!go)
                    continue;

                if (go->GetLootState() != GO_READY)
                    continue;

                if (!bot->GetGameObjectIfCanInteractWith(go->GetObjectGuid(), GAMEOBJECT_TYPE_TRAP))
                    continue;

                std::unique_ptr<WorldPacket> packet(new WorldPacket(CMSG_GAMEOBJ_USE));
                *packet << go->GetObjectGuid();
                bot->GetSession()->QueuePacket(std::move(packet));

                if (ai->HasStrategy("debug move", BotState::BOT_STATE_NON_COMBAT))
                {
                    ai->TellPlayerNoFacing(GetMaster(), "Deactivating Suppression Device");
                }

                return true;
            }

            return false;
        }

        bool isPossible() override
        {
            return ai->CanMove();
        }
    };

    class DisarmSuppressionDeviceAction : public Action
    {
    public:
        DisarmSuppressionDeviceAction(PlayerbotAI* ai) : Action(ai, "disarm suppression device") {}

        bool Execute(Event& event) override
        {
            if (bot->getClass() != CLASS_ROGUE)
                return false;

            if (!bot->HasSpell(SPELL_DISARM_TRAP))
                return false;

            std::list<GuidPosition> gos = AI_VALUE(std::list<GuidPosition>, "go usable filter::go trapped filter::entry filter::{gos close,suppression devices}");

            if (gos.empty())
                return false;

            WorldPosition botPos(bot);
            GameObject* closestGo = nullptr;
            float closestDist = FLT_MAX;

            for (const GuidPosition& guidPos : gos)
            {
                GameObject* go = ai->GetGameObject(guidPos);
                if (!go)
                    continue;

                if (go->GetLootState() != GO_READY)
                    continue;

                float dist = botPos.distance(WorldPosition(go));
                if (dist < closestDist)
                {
                    closestDist = dist;
                    closestGo = go;
                }
            }

            if (!closestGo)
                return false;

            if (ai->HasStrategy("debug move", BotState::BOT_STATE_NON_COMBAT))
            {
                ai->TellPlayerNoFacing(GetMaster(), "Casting Disarm Trap on Suppression Device");
            }

            return ai->CastSpell(SPELL_DISARM_TRAP, closestGo);
        }

        bool isPossible() override
        {
            return bot->getClass() == CLASS_ROGUE &&
                   bot->HasSpell(SPELL_DISARM_TRAP) &&
                   ai->CanMove();
        }

        bool isUseful() override
        {
            return bot && bot->IsInWorld() && bot->GetMapId() == 469 && bot->getClass() == CLASS_ROGUE;
        }
    };

    class BwlInterruptTaskmasterAction : public Action
    {
    public:
        BwlInterruptTaskmasterAction(PlayerbotAI* ai) : Action(ai, "bwl interrupt taskmaster") {}
        bool Execute(Event& event) override;
    };

    class BwlEquipOnyxiaCloakAction : public Action
    {
    public:
        BwlEquipOnyxiaCloakAction(PlayerbotAI* ai) : Action(ai, "bwl equip onyxia cloak") {}
        bool Execute(Event& event) override;
    };

    class BwlRazorgoreControlOrbAction : public MovementAction
    {
    public:
        BwlRazorgoreControlOrbAction(PlayerbotAI* ai) : MovementAction(ai, "bwl razorgore control orb") {}
        bool Execute(Event& event) override;
    };

    class BwlRazorgoreDriveCharmAction : public Action
    {
    public:
        BwlRazorgoreDriveCharmAction(PlayerbotAI* ai) : Action(ai, "bwl razorgore drive charm") {}
        bool Execute(Event& event) override;
        bool isPossible() override { return bot && bot->IsAlive() && bot->GetCharm() != nullptr; }
    };

    class BwlRazorgoreAddTargetAction : public Action
    {
    public:
        BwlRazorgoreAddTargetAction(PlayerbotAI* ai) : Action(ai, "bwl razorgore add target") {}
        bool Execute(Event& event) override;
    };

    class BwlTauntBossAction : public Action
    {
    public:
        BwlTauntBossAction(PlayerbotAI* ai) : Action(ai, "bwl taunt boss") {}
        bool Execute(Event& event) override;
    };

    class BwlVaelFlankAction : public MovementAction
    {
    public:
        BwlVaelFlankAction(PlayerbotAI* ai) : MovementAction(ai, "bwl vael flank") {}
        bool Execute(Event& event) override;
    };

    class BwlVaelBurningAdrenalineAction : public MovementAction
    {
    public:
        BwlVaelBurningAdrenalineAction(PlayerbotAI* ai) : MovementAction(ai, "bwl vael burning adrenaline") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class BwlBroodlordWallTankAction : public MovementAction
    {
    public:
        BwlBroodlordWallTankAction(PlayerbotAI* ai) : MovementAction(ai, "bwl broodlord wall tank") {}
        bool Execute(Event& event) override;
    };

    class BwlBroodlordRangeAction : public MovementAction
    {
    public:
        BwlBroodlordRangeAction(PlayerbotAI* ai) : MovementAction(ai, "bwl broodlord range") {}
        bool Execute(Event& event) override;
    };

    class BwlBroodlordMsHealAction : public Action
    {
    public:
        BwlBroodlordMsHealAction(PlayerbotAI* ai) : Action(ai, "bwl broodlord ms heal") {}
        bool Execute(Event& event) override;
    };

    class BwlFiremawLosDropAction : public MovementAction
    {
    public:
        BwlFiremawLosDropAction(PlayerbotAI* ai) : MovementAction(ai, "bwl firemaw los drop") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class BwlTranqBossAction : public Action
    {
    public:
        BwlTranqBossAction(PlayerbotAI* ai) : Action(ai, "bwl tranq boss") {}
        bool Execute(Event& event) override;
    };

    class BwlChromaggusCleanseAction : public Action
    {
    public:
        BwlChromaggusCleanseAction(PlayerbotAI* ai) : Action(ai, "bwl chromaggus cleanse") {}
        bool Execute(Event& event) override;
    };

    class BwlChromaggusSandAction : public Action
    {
    public:
        BwlChromaggusSandAction(PlayerbotAI* ai) : Action(ai, "bwl chromaggus sand") {}
        bool Execute(Event& event) override;
        bool isUsefulWhenStunned() override { return true; }
    };

    class BwlChromaggusBreathLosAction : public MovementAction
    {
    public:
        BwlChromaggusBreathLosAction(PlayerbotAI* ai) : MovementAction(ai, "bwl chromaggus breath los") {}
        bool Execute(Event& event) override;
        bool ShouldReactionInterruptCast() const override { return true; }
    };

    class BwlNefarianP1Action : public Action
    {
    public:
        BwlNefarianP1Action(PlayerbotAI* ai) : Action(ai, "bwl nefarian p1") {}
        bool Execute(Event& event) override;
    };

    class BwlNefarianFearCounterAction : public Action
    {
    public:
        BwlNefarianFearCounterAction(PlayerbotAI* ai) : Action(ai, "bwl nefarian fear counter") {}
        bool Execute(Event& event) override;
        bool isUsefulWhenStunned() override { return true; }
    };

    class BwlNefarianDecurseAction : public Action
    {
    public:
        BwlNefarianDecurseAction(PlayerbotAI* ai) : Action(ai, "bwl nefarian decurse") {}
        bool Execute(Event& event) override;
    };

    class BwlNefarianClassCallAction : public Action
    {
    public:
        BwlNefarianClassCallAction(PlayerbotAI* ai) : Action(ai, "bwl nefarian class call") {}
        bool Execute(Event& event) override;
    };

    class BwlNefarianConstructAction : public Action
    {
    public:
        BwlNefarianConstructAction(PlayerbotAI* ai) : Action(ai, "bwl nefarian constructs") {}
        bool Execute(Event& event) override;
    };
}
