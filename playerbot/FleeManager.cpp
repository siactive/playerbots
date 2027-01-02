
#include "playerbot.h"
#include "FleeManager.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "Groups/Group.h"
#include "strategy/values/MoveStyleValue.h"
#include "playerbot/ServerFacade.h"
#include "vmap/VMapFactory.h"
#include <algorithm>
#include <cmath>

using namespace ai;

namespace
{
    // Shortest circular angular distance in [0, pi], handling 0/2pi seam wrap-around.
    float AngularDistance(float a, float b)
    {
        float diff = std::fmod(a - b, 2.0f * M_PI_F);
        if (diff > M_PI_F)
            diff -= 2.0f * M_PI_F;
        else if (diff < -M_PI_F)
            diff += 2.0f * M_PI_F;
        return std::fabs(diff);
    }

    float ComputeBreadcrumbBonus(float botPosX, float botPosY, float ptX, float ptY,
        float bcX, float bcY, size_t enemyCount)
    {
        float const startDist = std::hypot(botPosX - bcX, botPosY - bcY);
        float const ptDist = std::hypot(ptX - bcX, ptY - bcY);
        float const deltaTowardCleared = std::clamp(startDist - ptDist, -20.0f, 20.0f);
        float const enemyScale = std::max(1.0f, static_cast<float>(enemyCount));
        return deltaTowardCleared * 0.65f * enemyScale;
    }
}

void FleeManager::calculateDistanceToCreatures(FleePoint *point)
{
    point->minDistance = -1.0f;
    point->sumDistance = 0.0f;
    const bool inInstance = bot->GetMap() && bot->GetMap()->IsDungeon();
    std::list<ObjectGuid> units = *bot->GetPlayerbotAI()->GetAiObjectContext()->GetValue<std::list<ObjectGuid> >("possible targets no los");
	for (std::list<ObjectGuid>::iterator i = units.begin(); i != units.end(); ++i)
    {
		Unit* unit = bot->GetPlayerbotAI()->GetUnit(*i);
		if (!unit)
		    continue;

        float d = sServerFacade.GetDistance2d(unit, point->x, point->y);
        // do not count non-LOS mobs (except nearby enemies in instances)
        if ((!inInstance || d > 18.0f) && !unit->IsWithinLOS(point->x, point->y, point->z + unit->GetCollisionHeight(), true))
            continue;

        point->sumDistance += d;
        if (point->minDistance < 0 || point->minDistance > d) point->minDistance = d;
	}
}

bool intersectsOri(float angle, std::list<float>& angles, float angleIncrement)
{
    for (std::list<float>::iterator i = angles.begin(); i != angles.end(); ++i)
    {
        float ori = *i;
        if (AngularDistance(angle, ori) < angleIncrement) return true;
    }

    return false;
}

void FleeManager::calculatePossibleDestinations(std::list<FleePoint*> &points)
{
    PlayerbotAI* ai = bot->GetPlayerbotAI();
    Unit *target = ai->GetUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get());

    float botPosX = startPosition.getX();
    float botPosY = startPosition.getY();
    float botPosZ = startPosition.getZ();
    
    FleePoint start(bot->GetPlayerbotAI(), botPosX, botPosY, botPosZ);
    calculateDistanceToCreatures(&start);

    std::list<float> enemyOri;
    std::list<ObjectGuid> units = *bot->GetPlayerbotAI()->GetAiObjectContext()->GetValue<std::list<ObjectGuid> >("possible targets no los");
    for (std::list<ObjectGuid>::iterator i = units.begin(); i != units.end(); ++i)
    {
        Unit* unit = bot->GetPlayerbotAI()->GetUnit(*i);
        if (!unit)
            continue;

        float ori = bot->GetAngle(unit);
        enemyOri.push_back(ori);
    }

    const bool inInstance = bot->GetMap() && bot->GetMap()->IsDungeon();
    const bool checkForEdges = MoveStyleValue::CheckForEdges(bot->GetPlayerbotAI()) || inInstance;

    bool hasClearedBreadcrumb = false;
    float bcX = 0.0f, bcY = 0.0f, bcZ = 0.0f;
    if (inInstance)
    {
        if (SquadBlackboard* squad = ai->GetSquadBlackboard())
            hasClearedBreadcrumb = squad->GetNearestClearedBreadcrumb(bot->GetMapId(), botPosX, botPosY, botPosZ, bcX, bcY, bcZ);
    }

    float distIncrement = std::max(sPlayerbotAIConfig.followDistance, (maxAllowedDistance - sPlayerbotAIConfig.tooCloseDistance) / 10.0f);
    for (float dist = maxAllowedDistance; dist >= sPlayerbotAIConfig.tooCloseDistance; dist -= distIncrement)
    {
        float angleIncrement = std::max(M_PI / 20, M_PI / 4 / (1.0 + dist - sPlayerbotAIConfig.tooCloseDistance));
        for (float add = 0.0f; add < M_PI / 4 + angleIncrement; add += angleIncrement)
        {
            for (float angle = add; angle < add + 2 * M_PI_F + angleIncrement; angle += M_PI_F / 4)
            {
                if (intersectsOri(angle, enemyOri, angleIncrement)) continue;

                float x = botPosX + cos(angle) * dist, y = botPosY + sin(angle) * dist, z = botPosZ + CONTACT_DISTANCE;
                if (checkForEdges && isTooCloseToEdge(x, y, z, angle)) continue;

                if (forceMaxDistance && sServerFacade.IsDistanceLessThan(sServerFacade.GetDistance2d(bot, x, y), maxAllowedDistance - sPlayerbotAIConfig.tooCloseDistance))
                    continue;

                bot->UpdateAllowedPositionZ(x, y, z);
                if (inInstance && fabs(z - botPosZ) > 3.5f)
                    continue;

                const TerrainInfo* terrain = startPosition.getTerrain();
                if (terrain && terrain->IsInWater(x, y, z))
                    continue;

                if (/*!bot->IsWithinLOS(x, y, z + bot->GetCollisionHeight(), true) || */(target && !target->IsWithinLOS(x, y, z + bot->GetCollisionHeight(), true)))
                    continue;

                FleePoint *point = new FleePoint(bot->GetPlayerbotAI(), x, y, z);
                calculateDistanceToCreatures(point);
                point->score = point->sumDistance + (hasClearedBreadcrumb
                    ? ComputeBreadcrumbBonus(botPosX, botPosY, x, y, bcX, bcY, enemyOri.size())
                    : 0.0f);

                if (sServerFacade.IsDistanceGreaterOrEqualThan(point->minDistance - start.minDistance, sPlayerbotAIConfig.followDistance))
                    points.push_back(point);
                else
                    delete point;
            }
        }
	}
}

bool FleeManager::isTooCloseToEdge(float x, float y, float z, float angle)
{
    Map* map = bot->GetMap();
    const TerrainInfo* terrain = map->GetTerrain();
    const float startPosZ = startPosition.getZ();
    for (double a = angle; a <= angle + 2*M_PI; a += M_PI / 4)
    {
        float dist = sPlayerbotAIConfig.followDistance;
        float tx = x + cos(a) * dist;
        float ty = y + sin(a) * dist;
        float tz = z;
        bot->UpdateAllowedPositionZ(tx, ty, tz);

        if (fabs(tz - startPosZ) > 3.5f)
            return true;

        if (terrain && terrain->IsInWater(tx, ty, tz))
            return true;

        if (!bot->IsWithinLOS(tx, ty, tz))
            return true;
    }

    return false;
}

void FleeManager::cleanup(std::list<FleePoint*> &points)
{
	for (std::list<FleePoint*>::iterator i = points.begin(); i != points.end(); i++)
    {
		FleePoint* point = *i;
		delete point;
	}
	points.clear();
}

bool FleeManager::isBetterThan(FleePoint* point, FleePoint* other)
{
    return point->score - other->score > 0;
}

FleePoint* FleeManager::selectOptimalDestination(std::list<FleePoint*> &points)
{
	FleePoint* best = NULL;
	for (std::list<FleePoint*>::iterator i = points.begin(); i != points.end(); i++)
    {
		FleePoint* point = *i;
        if (!best || isBetterThan(point, best))
            best = point;
	}

	return best;
}

bool FleeManager::CalculateDestination(float* rx, float* ry, float* rz)
{
    std::list<FleePoint*> points;
	calculatePossibleDestinations(points);

    FleePoint* point = selectOptimalDestination(points);
    if (!point)
    {
        cleanup(points);
        return false;
    }

	*rx = point->x;
	*ry = point->y;
	*rz = point->z;

    cleanup(points);
	return true;
}

bool FleeManager::isUseful()
{
    // It the bot is a victim of an aoe attack it should move no matter the target attack distance
    bool const inAoe = bot->GetPlayerbotAI()->GetAiObjectContext()->GetValue<bool>("has area debuff", "self target")->Get();
    if (!inAoe)
    {
        std::list<ObjectGuid> units = *bot->GetPlayerbotAI()->GetAiObjectContext()->GetValue<std::list<ObjectGuid> >("possible targets no los");
        for (std::list<ObjectGuid>::iterator i = units.begin(); i != units.end(); ++i)
        {
            Unit* unit = bot->GetPlayerbotAI()->GetUnit(*i);
            if (unit)
            {
                float const distanceSquared = startPosition.sqDistance(WorldPosition(unit));
                float attackDistanceSquared = unit->GetAttackDistance(bot);
                attackDistanceSquared *= attackDistanceSquared;
                if (distanceSquared < attackDistanceSquared)
                {
                    return true;
                }

                //float d = sServerFacade.GetDistance2d(unit, bot);
                //if (sServerFacade.IsDistanceLessThan(d, sPlayerbotAIConfig.aggroDistance)) return true;
            }
        }

        return false;
    }

    return true;
}

FleeRequestSnapshot FleeManager::BuildSnapshot(Player* bot, float maxAllowedDistance, bool forceMaxDistance, const WorldPosition& startPosition)
{
    FleeRequestSnapshot req;
    req.startPos = startPosition ? startPosition : WorldPosition(bot);
    req.mapId = req.startPos.getMapId();
    req.maxAllowedDistance = maxAllowedDistance;
    req.followDistance = sPlayerbotAIConfig.followDistance;
    req.tooCloseDistance = sPlayerbotAIConfig.tooCloseDistance;
    req.forceMaxDistance = forceMaxDistance;
    req.inInstance = !req.startPos.isOverworld();
    req.checkForEdges = req.inInstance;

    if (!bot || !bot->GetPlayerbotAI())
        return req;

    PlayerbotAI* ai = bot->GetPlayerbotAI();
    req.botCollisionHeight = bot->GetCollisionHeight();
    req.checkForEdges = MoveStyleValue::CheckForEdges(ai) || req.inInstance;

    if (req.inInstance)
    {
        if (SquadBlackboard* squad = ai->GetSquadBlackboard())
        {
            req.hasClearedBreadcrumb = squad->GetNearestClearedBreadcrumb(
                req.mapId, req.startPos.getX(), req.startPos.getY(), req.startPos.getZ(),
                req.breadcrumbX, req.breadcrumbY, req.breadcrumbZ);
        }
    }

    if (Unit* target = ai->GetUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get()))
    {
        req.hasTarget = true;
        req.targetX = target->GetPositionX();
        req.targetY = target->GetPositionY();
        req.targetZWithHeight = target->GetPositionZ() + target->GetCollisionHeight();
    }

    std::list<ObjectGuid> units = *ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("possible targets no los");
    req.enemies.reserve(units.size());
    for (ObjectGuid guid : units)
    {
        if (Unit* unit = ai->GetUnit(guid))
        {
            req.enemies.push_back(FleeEnemySnapshot{
                unit->GetPositionX(),
                unit->GetPositionY(),
                unit->GetPositionZ() + unit->GetCollisionHeight(),
                bot->GetAngle(unit)
            });
        }
    }

    return req;
}

std::optional<WorldPosition> FleeManager::CalculateDestinationSnapshot(const FleeRequestSnapshot& req)
{
    const TerrainInfo* terrain = sTerrainMgr.LoadTerrain(req.mapId);
    VMAP::IVMapManager* vmapMgr = VMAP::VMapFactory::createOrGetVMapManager();

    auto isInStaticLOS = [vmapMgr, &req](float x1, float y1, float z1, float x2, float y2, float z2) -> bool
    {
        if (!vmapMgr)
            return true;
        return vmapMgr->isInLineOfSight(req.mapId, x1, y1, z1, x2, y2, z2, false);
    };

    auto updateStaticZ = [terrain](float x, float y, float& z)
    {
        if (!terrain)
            return;
        float groundZ = terrain->GetHeightStatic(x, y, z, true, DEFAULT_HEIGHT_SEARCH);
        if (groundZ > INVALID_HEIGHT)
            z = groundZ;
    };

    auto calcDistStats = [&req, &isInStaticLOS](float px, float py, float pz, float& outMinDist, float& outSumDist)
    {
        outMinDist = -1.0f;
        outSumDist = 0.0f;
        for (const auto& enemy : req.enemies)
        {
            float dx = enemy.x - px;
            float dy = enemy.y - py;
            float d = std::sqrt(dx * dx + dy * dy);
            if ((!req.inInstance || d > 18.0f) && !isInStaticLOS(enemy.x, enemy.y, enemy.zWithHeight, px, py, pz + req.botCollisionHeight))
                continue;

            outSumDist += d;
            if (outMinDist < 0.0f || outMinDist > d)
                outMinDist = d;
        }
    };

    const float botPosX = req.startPos.getX();
    const float botPosY = req.startPos.getY();
    const float botPosZ = req.startPos.getZ();

    float startMinDist = -1.0f;
    float startSumDist = 0.0f;
    calcDistStats(botPosX, botPosY, botPosZ, startMinDist, startSumDist);

    bool hasBest = false;
    float bestX = 0.0f, bestY = 0.0f, bestZ = 0.0f;
    float bestScore = 0.0f;

    const float distIncrement = std::max(req.followDistance, (req.maxAllowedDistance - req.tooCloseDistance) / 10.0f);
    for (float dist = req.maxAllowedDistance; dist >= req.tooCloseDistance; dist -= distIncrement)
    {
        const float angleIncrement = std::max(float(M_PI / 20.0), float(M_PI / 4.0 / (1.0 + dist - req.tooCloseDistance)));
        for (float add = 0.0f; add < M_PI / 4.0f + angleIncrement; add += angleIncrement)
        {
            for (float angle = add; angle < add + 2.0f * M_PI_F + angleIncrement; angle += M_PI_F / 4.0f)
            {
                bool blockedByEnemyOri = false;
                for (const auto& enemy : req.enemies)
                {
                    if (AngularDistance(angle, enemy.ori) < angleIncrement)
                    {
                        blockedByEnemyOri = true;
                        break;
                    }
                }
                if (blockedByEnemyOri)
                    continue;

                float x = botPosX + std::cos(angle) * dist;
                float y = botPosY + std::sin(angle) * dist;
                float z = botPosZ + CONTACT_DISTANCE;

                if (req.checkForEdges)
                {
                    bool edgeBlocked = false;
                    for (double a = angle; a <= angle + 2.0 * M_PI; a += M_PI / 4.0)
                    {
                        float tx = x + float(std::cos(a)) * req.followDistance;
                        float ty = y + float(std::sin(a)) * req.followDistance;
                        float tz = z;
                        updateStaticZ(tx, ty, tz);
                        if (std::fabs(tz - botPosZ) > 3.5f)
                        {
                            edgeBlocked = true;
                            break;
                        }
                        if (terrain && terrain->IsInWater(tx, ty, tz))
                        {
                            edgeBlocked = true;
                            break;
                        }
                        if (!isInStaticLOS(botPosX, botPosY, botPosZ + req.botCollisionHeight, tx, ty, tz + req.botCollisionHeight))
                        {
                            edgeBlocked = true;
                            break;
                        }
                    }
                    if (edgeBlocked)
                        continue;
                }

                if (req.forceMaxDistance)
                {
                    float dx = botPosX - x;
                    float dy = botPosY - y;
                    if (std::sqrt(dx * dx + dy * dy) < (req.maxAllowedDistance - req.tooCloseDistance))
                        continue;
                }

                updateStaticZ(x, y, z);
                if (req.inInstance && std::fabs(z - botPosZ) > 3.5f)
                    continue;

                if (terrain && terrain->IsInWater(x, y, z))
                    continue;

                if (req.hasTarget && !isInStaticLOS(req.targetX, req.targetY, req.targetZWithHeight, x, y, z + req.botCollisionHeight))
                    continue;

                float ptMinDist = -1.0f;
                float ptSumDist = 0.0f;
                calcDistStats(x, y, z, ptMinDist, ptSumDist);

                if (ptMinDist - startMinDist >= req.followDistance)
                {
                    float const ptScore = ptSumDist + (req.hasClearedBreadcrumb
                        ? ComputeBreadcrumbBonus(botPosX, botPosY, x, y, req.breadcrumbX, req.breadcrumbY, req.enemies.size())
                        : 0.0f);
                    if (!hasBest || ptScore > bestScore)
                    {
                        hasBest = true;
                        bestX = x;
                        bestY = y;
                        bestZ = z;
                        bestScore = ptScore;
                    }
                }
            }
        }
    }

    if (!hasBest)
        return std::nullopt;

    return WorldPosition(req.mapId, bestX, bestY, bestZ);
}
