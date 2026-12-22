
#include "playerbot/playerbot.h"
#include "DpsTargetValue.h"
#include "LeastHpTargetValue.h"
#include "RtiValue.h"
#include "MotionGenerators/MotionMaster.h"
#include <cmath>

using namespace ai;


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

            if (unit->IsPlayer() || sServerFacade.IsFriendlyTo(unit, bot) || unit->HasBreakableByDamageCrowdControlAura())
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
            if (!tankTarget && member->GetPlayerbotAI())
                tankTarget = member->GetPlayerbotAI()->GetUnit(member->GetPlayerbotAI()->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get());

            if (tankTarget && sServerFacade.IsAlive(tankTarget) && tankTarget->IsInCombat() &&
                !sServerFacade.IsFriendlyTo(tankTarget, bot) &&
                !tankTarget->HasBreakableByDamageCrowdControlAura() &&
                bot->IsWithinDistInMap(tankTarget, ai->GetRange("sight")))
            {
                return tankTarget->GetObjectGuid();
            }
        }
    }

    FindLeastHpTargetStrategy strategy(ai);
    Unit* target = TargetValue::FindTarget(&strategy);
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
