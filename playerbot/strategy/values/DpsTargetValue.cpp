
#include "playerbot/playerbot.h"
#include "DpsTargetValue.h"
#include "LeastHpTargetValue.h"
#include "RtiValue.h"
#include "RtiTargetValue.h"
#include "PossibleAttackTargetsValue.h"
#include "PossibleTargetsValue.h"
#include "MotionGenerators/MotionMaster.h"
#include <cmath>

using namespace ai;

namespace
{
    bool IsMcDeathPreventedDpsTarget(Player* bot, PlayerbotAI* ai, Unit const* candidate)
    {
        if (!bot || !ai || !candidate || bot->GetMapId() != 409 || ai->IsTank(bot))
            return false;

        uint32 const entry = candidate->GetEntry();
        if (entry != 11672 /*Core Rager*/ && entry != 12018 /*Majordomo Executus*/)
            return false;

        std::list<ObjectGuid> const& allAttackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("attackers")->Get();
        for (ObjectGuid const& guid : allAttackers)
        {
            Unit* u = ai->GetUnit(guid);
            if (!u || !u->IsInWorld() || u->GetMapId() != 409 || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                continue;

            uint32 const otherEntry = u->GetEntry();
            if (entry == 11672 && otherEntry == 11988 /*Golemagg the Incinerator*/)
                return true;
            if (entry == 12018 && (otherEntry == 11663 /*Flamewaker Healer*/ || otherEntry == 11664 /*Flamewaker Elite*/))
                return true;
        }
        return false;
    }

    Unit* FindMcKillableFallbackTarget(Player* bot, PlayerbotAI* ai)
    {
        if (!bot || !ai || bot->GetMapId() != 409)
            return nullptr;

        Unit* bestPossible = nullptr;
        std::list<ObjectGuid> const& possible = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("possible attack targets")->Get();
        for (ObjectGuid const& guid : possible)
        {
            Unit* u = ai->GetUnit(guid);
            if (!u || !u->IsInWorld() || u->GetMapId() != 409 || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                continue;
            if (IsMcDeathPreventedDpsTarget(bot, ai, u) || PossibleAttackTargetsValue::IsImmuneToDamage(u, bot))
                continue;
            if (!bestPossible || u->GetHealth() < bestPossible->GetHealth())
                bestPossible = u;
        }
        if (bestPossible)
            return bestPossible;

        // If only Polymorphed Flamewaker Healers remain alongside unkillable Majordomo, break one together by lowest GUID.
        Unit* bestCcHealer = nullptr;
        std::list<ObjectGuid> const& allAttackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("attackers")->Get();
        for (ObjectGuid const& guid : allAttackers)
        {
            Unit* u = ai->GetUnit(guid);
            if (!u || !u->IsInWorld() || u->GetMapId() != 409 || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                continue;
            if (u->GetEntry() != 11663 && u->GetEntry() != 11664)
                continue;
            if (PossibleAttackTargetsValue::IsImmuneToDamage(u, bot))
                continue;
            if (!bestCcHealer || u->GetObjectGuid() < bestCcHealer->GetObjectGuid())
                bestCcHealer = u;
        }
        return bestCcHealer;
    }
}


ObjectGuid DpsTargetValue::Calculate()
{
    ObjectGuid ordered = CombatOrderTargetValue::FindTarget(ai, false);
    if (ordered) return ordered;

    ObjectGuid rti = RtiTargetValue::Calculate();
    if (rti) return rti;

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
                PossibleAttackTargetsValue::HasBreakableCC(unit, bot) ||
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
                !IsMcDeathPreventedDpsTarget(bot, ai, tankTarget) &&
                !PossibleAttackTargetsValue::IsImmuneToDamage(tankTarget, bot) &&
                !tankTarget->HasBreakableByDamageCrowdControlAura() &&
                !PossibleAttackTargetsValue::HasBreakableCC(tankTarget, bot) &&
                (RtiTargetValue::IsTarget(bot, tankTarget) || !RtiTargetValue::IsCcTarget(bot, tankTarget)) &&
                bot->IsWithinDistInMap(tankTarget, ai->GetRange("sight")))
            {
                return tankTarget->GetObjectGuid();
            }
        }
    }

    FindLeastHpTargetStrategy strategy(ai);
    Unit* target = TargetValue::FindTarget(&strategy);
    if (target && IsMcDeathPreventedDpsTarget(bot, ai, target))
    {
        if (Unit* fallback = FindMcKillableFallbackTarget(bot, ai))
            return fallback->GetObjectGuid();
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
    return target ? target->GetObjectGuid() : ObjectGuid();
}
