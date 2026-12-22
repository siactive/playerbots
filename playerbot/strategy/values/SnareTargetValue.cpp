
#include "playerbot/playerbot.h"
#include "SnareTargetValue.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "MotionGenerators/TargetedMovementGenerator.h"
#include <cmath>

using namespace ai;

static bool IsUnitFleeing(Unit const* unit)
{
    if (!unit)
        return false;
    if (unit->hasUnitState(UNIT_STAT_FLEEING))
        return true;
    MovementGeneratorType const mt = unit->GetMotionMaster()->GetCurrentMovementGeneratorType();
    return mt == FLEEING_MOTION_TYPE || mt == TIMED_FLEEING_MOTION_TYPE;
}

ObjectGuid SnareTargetValue::Calculate()
{
    std::string spell = qualifier;

    Unit* enemy = ai->GetUnit(AI_VALUE(ObjectGuid, "enemy player target"));
    if (enemy)
    {
        Player* plr = dynamic_cast<Player*>(enemy);
        if (plr && !(plr->HasAuraType(SPELL_AURA_MOD_ROOT) || plr->HasAuraType(SPELL_AURA_MOD_STUN)) && (!plr->IsStopped() || plr->IsNonMeleeSpellCasted(false) || (plr->GetVictim() && plr->GetVictim()->GetObjectGuid() == bot->GetObjectGuid())))
            return enemy ? enemy->GetObjectGuid() : ObjectGuid();
    }

    std::list<ObjectGuid> attackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("possible attack targets")->Get();
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    bool const inDungeon = bot->GetMap() && bot->GetMap()->IsDungeon() && !bot->InBattleGround();
    bool const isMeleeSnare = (spell == "hamstring" || spell == "wing clip" || spell == "concussion blow");
    float const maxSpellRange = ai->GetRange("spell");

    Unit* bestFleeing = nullptr;
    Unit* bestLowHpHumanoid = nullptr;
    Unit* fallbackTarget = nullptr;

    for (std::list<ObjectGuid>::iterator i = attackers.begin(); i != attackers.end(); ++i)
    {
        Unit* unit = ai->GetUnit(*i);
        if (!unit || !sServerFacade.IsAlive(unit) || unit->GetMapId() != bot->GetMapId())
            continue;

        float const dist = sServerFacade.GetDistance2d(bot, unit);
        if (dist > maxSpellRange)
            continue;

        bool const alreadyControlled = unit->HasAuraType(SPELL_AURA_MOD_ROOT) ||
            unit->HasAuraType(SPELL_AURA_MOD_STUN) ||
            unit->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED) ||
            unit->HasBreakableByDamageCrowdControlAura();

        if (!alreadyControlled && IsUnitFleeing(unit))
        {
            if (!inDungeon || !isMeleeSnare ||
                (dist <= 15.0f && std::fabs(unit->GetPositionZ() - bot->GetPositionZ()) <= 8.0f))
            {
                if (!bestFleeing || unit->GetHealth() < bestFleeing->GetHealth())
                    bestFleeing = unit;
                continue;
            }
        }

        if (inDungeon && !alreadyControlled && unit->GetHealthPercent() <= 30.0f &&
            std::fabs(unit->GetPositionZ() - bot->GetPositionZ()) <= 8.0f &&
            (!isMeleeSnare || dist <= 10.0f))
        {
            Creature* creature = dynamic_cast<Creature*>(unit);
            if (creature && creature->GetCreatureInfo() &&
                creature->GetCreatureInfo()->CreatureType == CREATURE_TYPE_HUMANOID &&
                creature->GetCreatureInfo()->Rank < CREATURE_ELITE_WORLDBOSS)
            {
                if (!bestLowHpHumanoid || unit->GetHealth() < bestLowHpHumanoid->GetHealth())
                    bestLowHpHumanoid = unit;
                continue;
            }
        }

        if (fallbackTarget)
            continue;

        // case real player or bot not moving
        if (unit->IsPlayer() && unit->GetMotionMaster()->GetCurrentMovementGeneratorType() == IDLE_MOTION_TYPE)
        {
            if (Unit* victim = unit->GetVictim())
            {
                // check if need to snare
                bool shouldSnare = true;

                // do not slow down if bot is melee and mob/bot attack each other
                if (victim == bot || victim->IsPlayer())
                    shouldSnare = true;

                if (unit->HasAuraType(SPELL_AURA_MOD_ROOT) || unit->HasAuraType(SPELL_AURA_MOD_STUN))
                    shouldSnare = false;

                if (victim && shouldSnare)
                    fallbackTarget = unit;
            }
        }

        if (fallbackTarget)
            continue;

        Unit* chaseTarget;
        switch (unit->GetMotionMaster()->GetCurrentMovementGeneratorType())
        {
        case FLEEING_MOTION_TYPE:
            break;
        case CHASE_MOTION_TYPE:
            chaseTarget = sServerFacade.GetChaseTarget(unit);
            if (!chaseTarget) continue;
            Player* chaseTargetPlayer = sObjectMgr.GetPlayer(chaseTarget->GetObjectGuid());
            
            // check if need to snare
            bool shouldSnare = true;

            // do not slow down if bot is melee and mob/bot attack each other
            if (chaseTargetPlayer && !ai->IsRanged(bot) && chaseTargetPlayer == bot)
                shouldSnare = false;

            if (!sServerFacade.isMoving(unit))
                shouldSnare = false;

            if (unit->HasAuraType(SPELL_AURA_MOD_ROOT) || unit->HasAuraType(SPELL_AURA_MOD_STUN))
                shouldSnare = false;

            if (chaseTargetPlayer && shouldSnare && !ai->IsTank(chaseTargetPlayer))
                fallbackTarget = unit;
            break;
        }
    }

    if (bestFleeing)
        return bestFleeing->GetObjectGuid();
    if (bestLowHpHumanoid)
        return bestLowHpHumanoid->GetObjectGuid();
    return fallbackTarget ? fallbackTarget->GetObjectGuid() : ObjectGuid();
}
