
#include "playerbot/playerbot.h"
#include "playerbot/BossEncounterDriver.h"
#include "DpsTargetValue.h"
#include "LeastHpTargetValue.h"
#include "RtiValue.h"
#include "RtiTargetValue.h"
#include "PossibleAttackTargetsValue.h"
#include "PossibleTargetsValue.h"
#include "MotionGenerators/MotionMaster.h"
#include <cmath>

using namespace ai;

ObjectGuid DpsTargetValue::Calculate()
{
    ObjectGuid ordered = CombatOrderTargetValue::FindTarget(ai, false);
    if (ordered) return ordered;

    ObjectGuid rti = RtiTargetValue::Calculate();
    if (rti) return rti;

    SquadBlackboard* squad = ai->GetSquadBlackboard();
    auto isCcClaimed = [squad](Unit const* u) -> bool
    {
        return squad && u && squad->IsMobCcClaimed(u->GetObjectGuid());
    };

    bool const botIsTank = ai->IsTank(bot) || (squad && squad->IsPrimaryTank(bot->GetObjectGuid()));
    bool botUnderDirectMelee = false;
    if (squad && !botIsTank && squad->IsPullHoldActive())
    {
        for (Unit* attacker : bot->getAttackers())
        {
            if (attacker && sServerFacade.IsAlive(attacker) && attacker->CanReachWithMeleeAttack(bot))
            {
                botUnderDirectMelee = true;
                break;
            }
        }
    }

    auto isPullHeld = [&](Unit* u) -> bool
    {
        if (!squad || botIsTank || botUnderDirectMelee || !u || !squad->IsPullHoldActive())
            return false;
        if (u->GetObjectGuid() != squad->GetPullTargetGuid())
            return false;
        if (u->GetVictim() == bot)
            return false;
        if (Unit* puller = ai->GetUnit(squad->GetPullerGuid()))
        {
            if (sServerFacade.IsAlive(puller) && u->CanReachWithMeleeAttack(puller))
                return false;
        }
        uint32 anchorMapId = 0;
        float ax = 0.0f, ay = 0.0f, az = 0.0f;
        if (squad->GetPullAnchor(anchorMapId, ax, ay, az) && anchorMapId == u->GetMapId())
        {
            if (sServerFacade.IsDistanceLessOrEqualThan(sServerFacade.GetDistance2d(u, ax, ay), 10.0f))
                return false;
        }
        return true;
    };

    if (bot->GetMap() && bot->GetMap()->IsDungeon() && !bot->InBattleGround())
    {
        float const maxRunnerDist = ai->IsRanged(bot) ? std::min(ai->GetRange("sight"), 40.0f) : 15.0f;
        Unit* bestRunner = nullptr;
        std::list<ObjectGuid> const attackers = AI_VALUE(std::list<ObjectGuid>, "possible attack targets");
        for (ObjectGuid const& guid : attackers)
        {
            Unit* unit = ai->GetUnit(guid);
            if (!unit || !unit->IsInWorld() || unit->GetMapId() != bot->GetMapId() || !sServerFacade.IsAlive(unit))
                continue;

            if (unit->IsPlayer() || sServerFacade.IsFriendlyTo(unit, bot) || unit->HasBreakableByDamageCrowdControlAura() ||
                PossibleAttackTargetsValue::HasBreakableCC(unit, bot) || isCcClaimed(unit) || isPullHeld(unit) ||
                (!RtiTargetValue::IsTarget(bot, unit) && RtiTargetValue::IsCcTarget(bot, unit)))
                continue;

            MovementGeneratorType const mt = unit->GetMotionMaster()->GetCurrentMovementGeneratorType();
            bool const fleeing = unit->hasUnitState(UNIT_STAT_FLEEING) ||
                mt == FLEEING_MOTION_TYPE || mt == TIMED_FLEEING_MOTION_TYPE;
            if (!fleeing)
                continue;

            if (std::fabs(unit->GetPositionZ() - bot->GetPositionZ()) > 8.0f ||
                sServerFacade.GetDistance2d(bot, unit) > maxRunnerDist)
                continue;

            if (!bestRunner || unit->GetHealth() < bestRunner->GetHealth())
                bestRunner = unit;
        }

        if (bestRunner)
            return bestRunner->GetObjectGuid();
    }

    // Prefer the squad's shared focus target (tank pull/primary target or fleeing runner) if alive and valid.
    if (squad)
    {
        if (ObjectGuid focusGuid = squad->GetFocusTarget())
        {
            Unit* focusUnit = ai->GetUnit(focusGuid);
            if (focusUnit && focusUnit->IsInWorld() && focusUnit->GetMapId() == bot->GetMapId() &&
                sServerFacade.IsAlive(focusUnit) && focusUnit->IsInCombat() &&
                !sServerFacade.IsFriendlyTo(focusUnit, bot) &&
                !PossibleTargetsValue::IsHiddenFrom(focusUnit, bot) &&
                !sBossEncounterDriver.ShouldAvoidDpsTarget(ai, focusUnit) &&
                !PossibleAttackTargetsValue::IsImmuneToDamage(focusUnit, bot) &&
                !focusUnit->HasBreakableByDamageCrowdControlAura() &&
                !PossibleAttackTargetsValue::HasBreakableCC(focusUnit, bot) &&
                !isCcClaimed(focusUnit) && !isPullHeld(focusUnit) &&
                (RtiTargetValue::IsTarget(bot, focusUnit) || !RtiTargetValue::IsCcTarget(bot, focusUnit)) &&
                bot->IsWithinDistInMap(focusUnit, ai->GetRange("sight")))
            {
                return focusGuid;
            }
        }
    }

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !member->IsInWorld() || member->GetMapId() != bot->GetMapId())
                continue;

            if (!sServerFacade.IsAlive(member) || !member->IsInCombat() || !ai->IsTank(member))
                continue;

            Unit* tankTarget = member->GetVictim();
            if (!tankTarget && member->GetSelectionGuid())
                tankTarget = ai->GetUnit(member->GetSelectionGuid());

            if (tankTarget && sServerFacade.IsAlive(tankTarget) && tankTarget->IsInCombat() &&
                !sServerFacade.IsFriendlyTo(tankTarget, bot) &&
                !PossibleTargetsValue::IsHiddenFrom(tankTarget, bot) &&
                !sBossEncounterDriver.ShouldAvoidDpsTarget(ai, tankTarget) &&
                !PossibleAttackTargetsValue::IsImmuneToDamage(tankTarget, bot) &&
                !tankTarget->HasBreakableByDamageCrowdControlAura() &&
                !PossibleAttackTargetsValue::HasBreakableCC(tankTarget, bot) &&
                !isCcClaimed(tankTarget) && !isPullHeld(tankTarget) &&
                (RtiTargetValue::IsTarget(bot, tankTarget) || !RtiTargetValue::IsCcTarget(bot, tankTarget)) &&
                bot->IsWithinDistInMap(tankTarget, ai->GetRange("sight")))
            {
                return tankTarget->GetObjectGuid();
            }
        }
    }

    FindLeastHpTargetStrategy strategy(ai);
    Unit* target = TargetValue::FindTarget(&strategy);
    if (target && sBossEncounterDriver.ShouldAvoidDpsTarget(ai, target))
    {
        if (Unit* fallback = sBossEncounterDriver.FindKillableFallbackTarget(ai))
            return fallback->GetObjectGuid();
    }
    if (target && (isCcClaimed(target) || isPullHeld(target)))
    {
        Unit* bestAlt = nullptr;
        std::list<ObjectGuid> const possible = AI_VALUE(std::list<ObjectGuid>, "possible attack targets");
        for (ObjectGuid const& guid : possible)
        {
            Unit* u = ai->GetUnit(guid);
            if (!u || !u->IsInWorld() || u->GetMapId() != bot->GetMapId() || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                continue;
            if (sBossEncounterDriver.ShouldAvoidDpsTarget(ai, u) || PossibleAttackTargetsValue::IsImmuneToDamage(u, bot))
                continue;
            if (u->HasBreakableByDamageCrowdControlAura() || PossibleAttackTargetsValue::HasBreakableCC(u, bot))
                continue;
            if (isCcClaimed(u) || isPullHeld(u))
                continue;
            if (!RtiTargetValue::IsTarget(bot, u) && RtiTargetValue::IsCcTarget(bot, u))
                continue;
            if (!bestAlt || u->GetHealth() < bestAlt->GetHealth())
                bestAlt = u;
        }
        if (bestAlt)
            return bestAlt->GetObjectGuid();
        if (isPullHeld(target))
            return ObjectGuid();
    }
    return target ? target->GetObjectGuid() : ObjectGuid();
}

class FindMaxHpTargetStrategy : public FindTargetStrategy
{
public:
    FindMaxHpTargetStrategy(PlayerbotAI* ai) : FindTargetStrategy(ai)
    {
        maxHealth = 0;
    }

public:
    virtual void CheckAttacker(Unit* attacker, ThreatManager* threatManager) override
    {
        if (!result || result->GetHealth() < attacker->GetHealth())
            result = attacker;
    }

protected:
    float maxHealth;
};

ObjectGuid DpsAoeTargetValue::Calculate()
{
    ObjectGuid rti = RtiTargetValue::Calculate();
    if (rti) return rti;

    FindMaxHpTargetStrategy strategy(ai);
    Unit* target = TargetValue::FindTarget(&strategy);
    if (SquadBlackboard* squad = ai->GetSquadBlackboard())
    {
        if (target && squad->IsMobCcClaimed(target->GetObjectGuid()))
        {
            Unit* bestAlt = nullptr;
            std::list<ObjectGuid> const possible = AI_VALUE(std::list<ObjectGuid>, "possible attack targets");
            for (ObjectGuid const& guid : possible)
            {
                Unit* u = ai->GetUnit(guid);
                if (!u || !u->IsInWorld() || u->GetMapId() != bot->GetMapId() || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                    continue;
                if (squad->IsMobCcClaimed(guid) || u->HasBreakableByDamageCrowdControlAura() || PossibleAttackTargetsValue::HasBreakableCC(u, bot))
                    continue;
                if (!bestAlt || u->GetHealth() > bestAlt->GetHealth())
                    bestAlt = u;
            }
            if (bestAlt)
                return bestAlt->GetObjectGuid();
        }
    }
    return target ? target->GetObjectGuid() : ObjectGuid();
}
