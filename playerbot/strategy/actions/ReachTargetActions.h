#pragma once

#include "playerbot/strategy/Action.h"
#include "MovementActions.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/generic/PullStrategy.h"
#include "playerbot/strategy/NamedObjectContext.h"
#include "playerbot/strategy/values/MoveStyleValue.h"
#include "GenericSpellActions.h"
#include "playerbot/PlayerbotFactory.h"
#include "playerbot/strategy/values/PossibleTargetsValue.h"

namespace ai
{
    class ReachTargetAction : public MovementAction, public Qualified
    {
    public:
        ReachTargetAction(PlayerbotAI* ai, std::string name, float range = 0.0f) : MovementAction(ai, name), Qualified(), range(range), spellName("") {}

        virtual void Qualify(const std::string& qualifier) override
        {
            Qualified::Qualify(qualifier);

            // Get the distance from the qualified spell given
            if (!qualifier.empty())
            {
                spellName = Qualified::getMultiQualifierStr(qualifier, 0, "::");

                float maxSpellRange;
                if (ai->GetSpellRange(spellName, &maxSpellRange))
                {
                    range = maxSpellRange;
                }
            }
        }

        virtual void Reset() override
        {
            reachFails = 0;
            ResetReachStall();
        }

        virtual bool Execute(Event& event) override
        {
            Unit* target = GetTarget();
            if (!target || !target->IsInWorld() || target->GetMapId() != bot->GetMapId() || !ai->IsSafe(target) ||
                PossibleTargetsValue::IsHiddenFrom(target, bot))
            {
                if (target && bot->GetMotionMaster() &&
                    bot->GetMotionMaster()->GetCurrentMovementGeneratorType() == CHASE_MOTION_TYPE &&
                    sServerFacade.GetChaseTarget(bot) == target)
                {
                    ai->StopMoving();
                }
                ResetReachStall();
                return false;
            }

            UpdateMovementState();

            // Ignore movement if too far
            const float distanceToTarget = bot->GetDistance(target, false, DIST_CALC_COMBAT_REACH);
            float chaseDist = range;
            const bool inLos = bot->IsWithinLOSInMap(target, true);
            const bool isFriend = sServerFacade.IsFriendlyTo(bot, target);

            if (CheckReachStall(target, isFriend))
            {
                DropUnreachableTarget(target, isFriend);
                return false;
            }

            if (range > 0.0f)
            {
                chaseDist = inLos ? range : (isFriend ? std::min(distanceToTarget * 0.9f, range) : range);
                chaseDist = (chaseDist - sPlayerbotAIConfig.contactDistance);
            }

            if (MoveStyleValue::WaitForEnemy(ai) && !ai->GetUnit(AI_VALUE(ObjectGuid, "rti cc target")) && target->m_movementInfo.HasMovementFlag(movementFlagsMask) &&
                    sServerFacade.IsInFront(target, bot, sPlayerbotAIConfig.sightDistance, CAST_ANGLE_IN_FRONT) &&
                    sServerFacade.IsDistanceGreaterThan(distanceToTarget, sPlayerbotAIConfig.tooCloseDistance))
            {
                return true;
            }

            if (ai->HasStrategy("debug move", BotState::BOT_STATE_NON_COMBAT))
            {
                std::ostringstream out;
                out << "Moving to reach " << ChatHelper::formatWorldobject(target);
                ai->TellPlayerNoFacing(GetMaster(), out);
            }

            bool moved;
            if (inLos && isFriend && (range <= ai->GetRange("follow")))
            {
                moved = MoveNear(target, chaseDist);
            }
            else
            {
                moved = ChaseTo(target, chaseDist, bot->GetAngle(target));
            }

            if (!moved)
            {
                if (++reachFails >= 15)
                {
                    DropUnreachableTarget(target, isFriend);
                }
            }
            else
                reachFails = 0;

            return moved;
        }

        uint32 reachFails = 0;

        virtual bool isUseful() override
		{
            // Do not move if stay strategy is set
            if (!ai->HasStrategy("stay", ai->GetState()))
            {
                Unit* target = GetTarget();
                if (target && !PossibleTargetsValue::IsHiddenFrom(target, bot))
                {
                    // Do not move while casting
                    if (!bot->IsNonMeleeSpellCasted(true, false, true))
                    {
                        // Check if the spell for which the reach action is used for can be casted
                        if (!spellName.empty() && !ai->CanCastSpell(spellName, target, true, nullptr, true, true, true))
                        {
                            return false;
                        }

                        // Force move if not in los
                        if (bot->IsWithinLOSInMap(target, true))
                        {
                            // Check if the bot is already on the range required
                            return bot->GetDistance(target, true, DIST_CALC_COMBAT_REACH) > range;
                        }

                        return true;
                    }
                }
            }

            return false;
        }

        virtual std::string GetTargetName() override { return "current target"; }
        std::string GetSpellName() const { return spellName; }

        virtual Unit* GetTarget() override
        {
            // Get the target from the qualifiers
            if (!qualifier.empty())
            {
                std::string targetQualifier;
                const std::string targetName = Qualified::getMultiQualifierStr(qualifier, 1, "::");
                if (targetName != "current target")
                {
                    targetQualifier = Qualified::getMultiQualifierStr(qualifier, 2, "::");
                }

                return targetQualifier.empty() ? ai->GetUnit(AI_VALUE(ObjectGuid, targetName)) : ai->GetUnit(AI_VALUE2(ObjectGuid, targetName, targetQualifier));
            }
            else
            {
                return ai->GetUnit(AI_VALUE(ObjectGuid, GetTargetName()));
            }
        }

    protected:
        void ResetReachStall()
        {
            reachStallTargetGuid.Clear();
            reachStallStartMs = 0;
            lastReachCheckMs = 0;
            lastReachPos = WorldPosition();
        }

        bool CheckReachStall(Unit* target, bool isFriend)
        {
            if (isFriend || ai->HasActivePlayerMaster() || (bot->GetMap() && bot->GetMap()->IsDungeon()))
            {
                ResetReachStall();
                return false;
            }

            if (!sServerFacade.IsAlive(target) ||
                bot->GetDistance(target, true, DIST_CALC_COMBAT_REACH) <= range ||
                bot->GetHealthPercent() < 99.9f ||
                target->GetHealthPercent() < 99.9f)
            {
                ResetReachStall();
                return false;
            }

            const uint32 nowMs = WorldTimer::getMSTime();
            const WorldPosition currentPos(bot);
            const ObjectGuid targetGuid = target->GetObjectGuid();

            if (targetGuid != reachStallTargetGuid ||
                reachStallStartMs == 0 ||
                lastReachCheckMs == 0 ||
                WorldTimer::getMSTimeDiff(lastReachCheckMs, nowMs) > 5000 ||
                lastReachPos.getMapId() != currentPos.getMapId() ||
                lastReachPos.sqDistance(currentPos) > 4.0f)
            {
                reachStallTargetGuid = targetGuid;
                reachStallStartMs = nowMs;
                lastReachCheckMs = nowMs;
                lastReachPos = currentPos;
                return false;
            }

            lastReachCheckMs = nowMs;
            return WorldTimer::getMSTimeDiff(reachStallStartMs, nowMs) >= 15000;
        }

        void DropUnreachableTarget(Unit* target, bool isFriend)
        {
            reachFails = 0;
            ResetReachStall();

            const ObjectGuid targetGuid = target->GetObjectGuid();
            SET_AI_VALUE(ObjectGuid, "old target", targetGuid);
            SET_AI_VALUE(ObjectGuid, "current target", ObjectGuid());
            if (AI_VALUE(ObjectGuid, "attack target") == targetGuid)
                SET_AI_VALUE(ObjectGuid, "attack target", ObjectGuid());
            if (AI_VALUE(ObjectGuid, "pull target") == targetGuid)
                SET_AI_VALUE(ObjectGuid, "pull target", ObjectGuid());

            bot->SetSelectionGuid(ObjectGuid());
            bot->AttackStop();

            if (!isFriend && !ai->HasActivePlayerMaster() && (!bot->GetMap() || !bot->GetMap()->IsDungeon()))
            {
                bot->GetMotionMaster()->Clear();
                ai->SetStuckDroppedTarget(targetGuid);
                PossibleTargetsValue::IgnoreTarget(bot, targetGuid, 60000);

                if (bot->IsInCombat() && bot->GetHealthPercent() >= 99.9f)
                {
                    auto isActiveEnemy = [&](Unit* enemy) -> bool
                    {
                        if (!enemy || !enemy->IsInWorld() || enemy->GetMapId() != bot->GetMapId() || !sServerFacade.IsAlive(enemy))
                            return false;

                        const ObjectGuid enemyGuid = enemy->GetObjectGuid();
                        if (enemyGuid == targetGuid || PossibleTargetsValue::IsTargetIgnored(bot, enemyGuid))
                            return false;

                        return enemy->GetHealthPercent() < 99.9f ||
                            bot->GetDistance(enemy, true, DIST_CALC_COMBAT_REACH) <= ATTACK_DISTANCE;
                    };

                    bool hasActiveEnemy = false;
                    for (Unit* attacker : bot->getAttackers())
                    {
                        if (isActiveEnemy(attacker))
                        {
                            hasActiveEnemy = true;
                            break;
                        }
                    }

                    if (!hasActiveEnemy)
                    {
                        for (HostileReference* ref = bot->getHostileRefManager().getFirst(); ref != nullptr; ref = ref->next())
                        {
                            Unit* hater = ref->getSource() ? ref->getSource()->getOwner() : nullptr;
                            if (isActiveEnemy(hater))
                            {
                                hasActiveEnemy = true;
                                break;
                            }
                        }
                    }

                    if (!hasActiveEnemy)
                        bot->CombatStop(true);
                }
            }

            if (verbose)
            {
                std::ostringstream out;
                out << "Dropping unreachable target: " << ChatHelper::formatWorldobject(target);
                ai->TellPlayerNoFacing(GetMaster(), out);
            }
        }

        float range;
        std::string spellName;
        ObjectGuid reachStallTargetGuid;
        uint32 reachStallStartMs = 0;
        uint32 lastReachCheckMs = 0;
        WorldPosition lastReachPos;
    };

    class CastReachTargetSpellAction : public CastSpellAction
    {
    public:
        CastReachTargetSpellAction(PlayerbotAI* ai, std::string spell, float distance) : CastSpellAction(ai, spell), distance(distance) {}

		virtual bool isUseful() override
		{
            // Do not move if stay strategy is set
            if (ai->HasStrategy("stay", ai->GetState()))
                return false;

			if (!sServerFacade.IsDistanceGreaterThan(AI_VALUE2(float, "distance", "current target"), (distance + sPlayerbotAIConfig.contactDistance)))
                return false;

            return !IsDungeonSafetyBlocked(GetTarget());
		}

    protected:
        float distance;
    };

    class ReachMeleeAction : public ReachTargetAction
	{
    public:
        ReachMeleeAction(PlayerbotAI* ai) : ReachTargetAction(ai, "reach melee") {}
    };

    class ReachSpellAction : public ReachTargetAction
	{
    public:
        ReachSpellAction(PlayerbotAI* ai) : ReachTargetAction(ai, "reach spell", ai->GetRange("spell")) {}
    };

    class ReachPullAction : public ReachTargetAction
    {
    public:
        ReachPullAction(PlayerbotAI* ai) : ReachTargetAction(ai, "reach pull")
        {
            PullStrategy* strategy = PullStrategy::Get(ai);
            if (strategy)
            {
                range = strategy->GetRange();
            }
        }

        void Qualify(const std::string& qualifier) override
        {
            ReachTargetAction::Qualify(qualifier);

            // Reduce the range slightly for a more accurate pull (moving targets can get out of reach)
            const float threshold = 5.0f;
            range = range > threshold ? range - threshold : range;
        }

        std::string GetTargetName() override { return "pull target"; }
    };

    class ReachPartyMemberToHealAction : public ReachTargetAction
    {
    public:
        ReachPartyMemberToHealAction(PlayerbotAI* ai) : ReachTargetAction(ai, "reach party member to heal", ai->GetRange("heal")) {}
        virtual std::string GetTargetName() override { return "party member to heal"; }
    };

    class ReachPartyMemberForTotemAction : public ReachTargetAction
    {
    public:
        ReachPartyMemberForTotemAction(PlayerbotAI* ai)
            : ReachTargetAction(ai, "reach party member for totem", 20.0f) {}

        void Qualify(const std::string& qualifier) override
        {
            ReachTargetAction::Qualify(qualifier);
            range = 20.0f;
        }

        Unit* GetTarget() override
        {
            std::string totemSpell = spellName;
            if (totemSpell.empty() && !qualifier.empty())
                totemSpell = Qualified::getMultiQualifierStr(qualifier, 0, "::");

            Group* group = bot->GetGroup();
            if (!group || totemSpell.empty())
                return ai->GetUnit(AI_VALUE(ObjectGuid, "master target"));

            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !sServerFacade.IsAlive(member))
                    continue;

                if (member == bot)
                    continue;

                if (!member->IsInWorld() || member->GetMapId() != bot->GetMapId())
                    continue;

                if (!bot->IsWithinDistInMap(member, 100.0f, false))
                    continue;

                if (!bot->IsWithinDistInMap(member, range, false) || !AI_VALUE2(bool, "has totem", totemSpell))
                    return member; 
            }

            return nullptr;
        }
    };
}
