
#include "playerbot/playerbot.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"

#include "Database/DatabaseEnv.h"
#include "PlayerbotAI.h"

#include "MotionGenerators/TargetedMovementGenerator.h"

ServerFacade::ServerFacade() {}
ServerFacade::~ServerFacade() {}

float ServerFacade::GetDistance(Unit *unit, WorldObject* wo)
{
    if (!unit || !wo)
        return false;

    float dist =
    sqrt(unit->GetDistance(wo->GetPositionX(), wo->GetPositionY(), wo->GetPositionZ(), DIST_CALC_NONE));
    return round(dist * 10.0f) / 10.0f;
}

float ServerFacade::GetDistance(Unit *unit, float x, float y, float z)
{
    float dist =
    sqrt(unit->GetDistance(x, y, z, DIST_CALC_NONE));
    return round(dist * 10.0f) / 10.0f;
}

float ServerFacade::GetDistance2d(Unit *unit, WorldObject* wo)
{
    if (!unit || !wo)
        return false;

    float dist =
    sqrt(unit->GetDistance2d(wo->GetPositionX(), wo->GetPositionY(), DIST_CALC_NONE));
    return round(dist * 10.0f) / 10.0f;
}

float ServerFacade::GetDistance2d(Unit *unit, float x, float y)
{
    float dist =
    sqrt(unit->GetDistance2d(x, y, DIST_CALC_NONE));
    return round(dist * 10.0f) / 10.0f;
}

bool ServerFacade::IsDistanceLessThan(float dist1, float dist2)
{
    return dist1 - dist2 < sPlayerbotAIConfig.targetPosRecalcDistance;
}

bool ServerFacade::IsDistanceGreaterThan(float dist1, float dist2)
{
    return dist1 - dist2 > sPlayerbotAIConfig.targetPosRecalcDistance;
}

bool ServerFacade::IsDistanceGreaterOrEqualThan(float dist1, float dist2)
{
    return !IsDistanceLessThan(dist1, dist2);
}

bool ServerFacade::IsDistanceLessOrEqualThan(float dist1, float dist2)
{
    return !IsDistanceGreaterThan(dist1, dist2);
}

void ServerFacade::SetFacingTo(Unit* unit, float angle, bool force)
{
    MotionMaster &mm = *unit->GetMotionMaster();
    if (!force && !unit->IsStopped()) unit->SetFacingTo(angle);
    else
    {
        unit->SetOrientation(angle);
        unit->SendHeartBeat();
    }
    //unit->m_movementInfo.RemoveMovementFlag(MovementFlags(MOVEFLAG_SPLINE_ENABLED | MOVEFLAG_FORWARD));
}

bool ServerFacade::IsFriendlyTo(Unit* bot, Unit* to)
{
    return bot->IsFriend(to);
}

bool ServerFacade::IsHostileTo(Unit* bot, Unit* to)
{
    return bot->IsEnemy(to);
}

bool ServerFacade::IsFriendlyTo(WorldObject* bot, Unit* to)
{
    return bot->IsFriend(to);
}

bool ServerFacade::IsHostileTo(WorldObject* bot, Unit* to)
{
    return bot->IsEnemy(to);
}


bool ServerFacade::IsSpellReady(Player* bot, uint32 spell, uint32 itemId)
{
    if (itemId)
    {
        const ItemPrototype* proto = sObjectMgr.GetItemPrototype(itemId);
        return bot->IsSpellReady(spell, proto);
    }
    else
        return bot->IsSpellReady(spell);
}



bool ServerFacade::IsUnderwater(Unit *unit)
{
    return unit->IsUnderwater();
}

FactionTemplateEntry const* ServerFacade::GetFactionTemplateEntry(Unit *unit)
{
    return unit->GetFactionTemplateEntry();
}

Unit* ServerFacade::GetChaseTarget(Unit* target)
{
    return static_cast<ChaseMovementGenerator const*>(target->GetMotionMaster()->GetCurrent())->GetCurrentTarget();
}

float ServerFacade::GetChaseAngle(Unit* target)
{
    return static_cast<ChaseMovementGenerator const*>(target->GetMotionMaster()->GetCurrent())->GetAngle();
}

float ServerFacade::GetChaseOffset(Unit* target)
{
    return static_cast<ChaseMovementGenerator const*>(target->GetMotionMaster()->GetCurrent())->GetOffset();
}

bool ServerFacade::isMoving(Unit *unit)
{
    return !unit->IsStopped() || unit->IsFalling();
}
