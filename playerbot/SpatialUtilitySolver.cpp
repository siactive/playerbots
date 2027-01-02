#include "playerbot/playerbot.h"
#include "SpatialUtilitySolver.h"

#include "playerbot/ServerFacade.h"
#include "playerbot/SquadBlackboard.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/strategy/values/AoeValues.h"
#include "playerbot/strategy/values/HazardsValue.h"
#include "Entities/Creature.h"
#include "Entities/DynamicObject.h"
#include "Groups/Group.h"
#include "Maps/GridDefines.h"
#include "Maps/GridMap.h"
#include "Maps/Map.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace ai;

namespace
{
    struct ActiveHazard
    {
        float x      = 0.0f;
        float y      = 0.0f;
        float z      = 0.0f;
        float radius = 0.0f;
    };

    struct Vec3
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
    };

    float NormalizeAngleDiff(float a, float b)
    {
        float diff = std::fmod(a - b, 2.0f * M_PI_F);
        if (diff > M_PI_F)
            diff -= 2.0f * M_PI_F;
        else if (diff < -M_PI_F)
            diff += 2.0f * M_PI_F;
        return std::fabs(diff);
    }

    float Dist2D(float x1, float y1, float x2, float y2)
    {
        return std::hypot(x1 - x2, y1 - y2);
    }
}

bool SpatialUtilitySolver::IsBotInAnyHazardOrAoe(PlayerbotAI* ai)
{
    if (!ai)
        return false;

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || bot->IsTaxiFlying() || bot->GetTransport())
        return false;

    AiObjectContext* ctx = ai->GetAiObjectContext();
    if (!ctx)
        return false;

    float const bx    = bot->GetPositionX();
    float const by    = bot->GetPositionY();
    float const bz    = bot->GetPositionZ();
    uint32 const mapId = bot->GetMapId();

    // 1) Explicit raid/dungeon hazards (HazardsValue is Stage A read-only safe)
    std::list<HazardPosition> const hazards = ctx->GetValue<std::list<HazardPosition>>("hazards")->Get();
    if (!hazards.empty())
    {
        for (HazardPosition const& hazard : hazards)
        {
            WorldPosition const& hp = hazard.first;
            if (hp.getMapId() != mapId)
                continue;
            if (std::fabs(bz - hp.getZ()) > 8.0f)
                continue;

            float const dx = bx - hp.getX();
            float const dy = by - hp.getY();
            float const r  = hazard.second;
            if (dx * dx + dy * dy <= r * r)
                return true;
        }
    }

    // 2) Hostile ground DynamicObject AoEs (Blizzard, Rain of Fire, Flame Patch, Poison Cloud, Void Zone, etc.)
    std::vector<HostileDynamicAoe> aoes;
    HasAreaDebuffValue::CollectHostileDynamicAoes(ai, aoes);
    if (!aoes.empty())
    {
        for (HostileDynamicAoe const& aoe : aoes)
        {
            if (aoe.affectingBot)
                return true;
            if (std::fabs(bz - aoe.z) > 6.0f)
                continue;

            float const dx = bx - aoe.x;
            float const dy = by - aoe.y;
            float const r  = aoe.radius + 1.0f;
            if (dx * dx + dy * dy <= r * r)
                return true;
        }
    }

    return false;
}

SpatialSolveResult SpatialUtilitySolver::FindBestPosition(
    PlayerbotAI* ai,
    SpatialGoal goal,
    Unit* target,
    float minDesiredRange,
    float maxDesiredRange)
{
    SpatialSolveResult result;
    if (!ai)
        return result;

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || bot->IsTaxiFlying() || bot->GetTransport())
        return result;

    Map* map = bot->GetMap();
    AiObjectContext* ctx = ai->GetAiObjectContext();
    if (!map || !ctx)
        return result;

    if (!target)
        target = ai->GetUnit(ctx->GetValue<ObjectGuid>("current target")->Get());

    if (target && (!target->IsInWorld() || target->GetMap() != map || !sServerFacade.IsAlive(target) || target == bot))
        target = nullptr;

    if ((goal == SpatialGoal::FlankMelee || goal == SpatialGoal::TankFaceAway) && !target)
        return result;

    uint32 const mapId      = bot->GetMapId();
    float const botX        = bot->GetPositionX();
    float const botY        = bot->GetPositionY();
    float const botZ        = bot->GetPositionZ();
    float const eyeH        = std::max(1.5f, bot->GetCollisionHeight());
    bool const botInWater   = bot->IsInWater();
    bool const isDungeon    = map->IsDungeon();
    TerrainInfo const* terrain = map->GetTerrain();

    float const tx          = target ? target->GetPositionX() : 0.0f;
    float const ty          = target ? target->GetPositionY() : 0.0f;
    float const tz          = target ? target->GetPositionZ() : 0.0f;
    float const targetEyeH  = target ? std::max(1.5f, target->GetCollisionHeight()) : 1.5f;
    float const targetOri   = target ? target->GetOrientation() : 0.0f;

    bool const isHunter     = (bot->getClass() == CLASS_HUNTER);
    bool const isHeal       = ai->IsHeal(bot);
    bool const isRanged     = ai->IsRanged(bot);
    float const meleeReach  = target ? std::clamp(bot->GetCombinedCombatReach(target, true) * 0.85f, 1.8f, 6.0f) : 2.5f;

    float minR = minDesiredRange;
    float maxR = maxDesiredRange;
    if (minR <= 0.0f && maxR <= 0.0f)
    {
        if (goal == SpatialGoal::KiteRanged)
        {
            minR = isHunter ? 12.0f : 15.0f;
            maxR = isHunter ? 30.0f : 28.0f;
        }
        else if (goal == SpatialGoal::AvoidHazard)
        {
            if (isHunter)
            {
                minR = 12.0f;
                maxR = 30.0f;
            }
            else if (isRanged || isHeal)
            {
                minR = 14.0f;
                maxR = 28.0f;
            }
            else
            {
                minR = 0.0f;
                maxR = meleeReach + 2.5f;
            }
        }
    }

    // 1) Collect unified hazards + hostile DynamicObject AoEs once
    std::vector<ActiveHazard> activeHazards;
    float maxOverlappingHazardRadius = 0.0f;
    bool curInHazard = false;

    std::list<HazardPosition> const storedHazards = ctx->GetValue<std::list<HazardPosition>>("hazards")->Get();
    for (HazardPosition const& hazard : storedHazards)
    {
        WorldPosition const& hp = hazard.first;
        if (hp.getMapId() != mapId)
            continue;
        float const r = std::clamp(hazard.second, 1.5f, 35.0f);
        activeHazards.push_back({ hp.getX(), hp.getY(), hp.getZ(), r });
        if (std::fabs(botZ - hp.getZ()) <= 8.0f && Dist2D(botX, botY, hp.getX(), hp.getY()) <= r + 0.5f)
        {
            curInHazard = true;
            if (r > maxOverlappingHazardRadius)
                maxOverlappingHazardRadius = r;
        }
    }

    std::vector<HostileDynamicAoe> dynAoes;
    HasAreaDebuffValue::CollectHostileDynamicAoes(ai, dynAoes);
    for (HostileDynamicAoe const& aoe : dynAoes)
    {
        activeHazards.push_back({ aoe.x, aoe.y, aoe.z, aoe.radius });
        if (aoe.affectingBot || (std::fabs(botZ - aoe.z) <= 6.0f && Dist2D(botX, botY, aoe.x, aoe.y) <= aoe.radius + 1.0f))
        {
            curInHazard = true;
            if (aoe.radius > maxOverlappingHazardRadius)
                maxOverlappingHazardRadius = aoe.radius;
        }
    }

    // 2) Collect unpulled dungeon mobs once (bounded cap = 32)
    std::vector<Vec3> unpulledMobs;
    if (isDungeon)
    {
        static constexpr size_t kMaxUnpulledMobs = 32;
        std::list<ObjectGuid> const possible = ctx->GetValue<std::list<ObjectGuid>>("possible targets no los")->Get();
        for (ObjectGuid const& guid : possible)
        {
            if (unpulledMobs.size() >= kMaxUnpulledMobs)
                break;

            Unit* u = ai->GetUnit(guid);
            if (!u || !u->IsInWorld() || u->GetMap() != map || !sServerFacade.IsAlive(u) || u == target)
                continue;
            if (u->IsInCombat())
                continue;
            if (sServerFacade.IsFriendlyTo(u, bot) || !u->IsEnemy(bot))
                continue;

            if (u->GetTypeId() == TYPEID_UNIT)
            {
                Creature const* cr = static_cast<Creature const*>(u);
                if (cr->IsCritter() || cr->IsPet() || cr->IsTotem())
                    continue;
            }

            if (std::fabs(u->GetPositionZ() - botZ) > 10.0f)
                continue;
            if (Dist2D(u->GetPositionX(), u->GetPositionY(), botX, botY) > 45.0f)
                continue;

            unpulledMobs.push_back({ u->GetPositionX(), u->GetPositionY(), u->GetPositionZ() });
        }
    }

    // 3) Collect nearest alive group healer & (for TankFaceAway) non-tank group centroid
    bool hasHealer    = false;
    float healerX     = 0.0f;
    float healerY     = 0.0f;
    float healerZ     = 0.0f;
    float bestHealerD = 60.0f;

    float groupSumX   = 0.0f;
    float groupSumY   = 0.0f;
    uint32 groupCount = 0;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !member->IsInWorld() || member->GetMap() != map || member->IsBeingTeleported() || !sServerFacade.IsAlive(member))
                continue;

            float const d = Dist2D(botX, botY, member->GetPositionX(), member->GetPositionY());
            if (!isHeal && ai->IsHeal(member, true) && d < bestHealerD)
            {
                bestHealerD = d;
                healerX     = member->GetPositionX();
                healerY     = member->GetPositionY();
                healerZ     = member->GetPositionZ();
                hasHealer   = true;
            }

            if (goal == SpatialGoal::TankFaceAway && !ai->IsTank(member, true) && d <= 45.0f)
            {
                groupSumX += member->GetPositionX();
                groupSumY += member->GetPositionY();
                ++groupCount;
            }
        }
    }

    float groupDirX = 0.0f;
    float groupDirY = 0.0f;
    bool hasGroupDir = false;
    if (goal == SpatialGoal::TankFaceAway && target && groupCount > 0)
    {
        float const gx = (groupSumX / static_cast<float>(groupCount)) - tx;
        float const gy = (groupSumY / static_cast<float>(groupCount)) - ty;
        float const gl = std::hypot(gx, gy);
        if (gl > 0.5f)
        {
            groupDirX   = gx / gl;
            groupDirY   = gy / gl;
            hasGroupDir = true;
        }
    }

    // 4) Collect nearest cleared dungeon breadcrumb from SquadBlackboard
    bool hasBreadcrumb = false;
    float crumbX = 0.0f, crumbY = 0.0f, crumbZ = 0.0f;
    float curCrumbDist = 0.0f;
    if (isDungeon)
    {
        if (SquadBlackboard* squad = ai->GetSquadBlackboard())
        {
            if (squad->GetNearestClearedBreadcrumb(mapId, botX, botY, botZ, crumbX, crumbY, crumbZ))
            {
                hasBreadcrumb = true;
                curCrumbDist  = Dist2D(botX, botY, crumbX, crumbY);
            }
        }
    }

    auto scorePoint = [&](float px, float py, float pz) -> float
    {
        float score = 0.0f;

        // Term 1: Unified hazard & hostile DynamicObject AoE penalty (with 2.5y safety buffer + outward gradient)
        for (ActiveHazard const& h : activeHazards)
        {
            if (std::fabs(pz - h.z) > 8.0f)
                continue;
            float const d     = Dist2D(px, py, h.x, h.y);
            float const safeR = h.radius + 2.5f;
            if (d < safeR)
                score -= 500.0f + 15.0f * (safeR - d);
        }

        // Term 2: Unpulled dungeon pack avoidance
        if (!unpulledMobs.empty())
        {
            for (Vec3 const& m : unpulledMobs)
            {
                if (std::fabs(pz - m.z) > 8.0f)
                    continue;
                float const dx = px - m.x;
                float const dy = py - m.y;
                float const d2 = dx * dx + dy * dy;
                if (d2 < 18.0f * 18.0f)
                {
                    float const d = std::sqrt(d2);
                    score -= 250.0f + 10.0f * (18.0f - d);
                }
            }
        }

        // Term 3: Role combat geometry, desired range, Hunter deadzone, melee flank arc, tank face-away & target LoS
        if (target)
        {
            float const td = Dist2D(px, py, tx, ty);

            if (goal == SpatialGoal::KiteRanged || (goal == SpatialGoal::AvoidHazard && (isRanged || isHeal)))
            {
                if (td >= minR && td <= maxR)
                {
                    float const midR  = 0.5f * (minR + maxR);
                    float const halfW = std::max(1.0f, 0.5f * (maxR - minR));
                    score += 100.0f + 20.0f * (1.0f - std::fabs(td - midR) / halfW);
                }
                else if (td < minR)
                {
                    score -= 12.0f * (minR - td);
                    if (isHunter && td < 9.5f)
                        score -= 180.0f;
                    else if (goal == SpatialGoal::KiteRanged && td < 8.0f)
                        score -= 100.0f;
                }
                else
                {
                    score -= 8.0f * (td - maxR);
                }

                if (goal == SpatialGoal::KiteRanged || !isHeal)
                {
                    if (!map->IsInLineOfSight(px, py, pz + eyeH, tx, ty, tz + targetEyeH, false))
                        score -= 140.0f;
                }
            }
            else if (goal == SpatialGoal::FlankMelee)
            {
                float const angleFromTarget = std::atan2(py - ty, px - tx);
                float const delta           = NormalizeAngleDiff(angleFromTarget, targetOri);

                if (delta >= (2.0f * M_PI_F / 3.0f))
                    score += 90.0f;       // Clean rear ±60° arc
                else if (delta >= (M_PI_F / 3.0f))
                    score += 30.0f;       // Safe side flank
                else
                    score -= 120.0f;      // Front cleave/parry cone

                if (td > meleeReach + 2.5f)
                    score -= 40.0f * (td - (meleeReach + 2.5f));
                else if (td < 0.75f)
                    score -= 40.0f;

                if (!map->IsInLineOfSight(px, py, pz + eyeH, tx, ty, tz + targetEyeH, false))
                    score -= 140.0f;
            }
            else if (goal == SpatialGoal::TankFaceAway)
            {
                if (hasGroupDir)
                {
                    float const dx = px - tx;
                    float const dy = py - ty;
                    float const dl = std::hypot(dx, dy);
                    if (dl > 0.25f)
                    {
                        float const dot = (dx / dl) * groupDirX + (dy / dl) * groupDirY;
                        score += -80.0f * dot; // Reward opposite side from group/healers
                    }
                }

                if (td > meleeReach + 2.5f)
                    score -= 40.0f * (td - (meleeReach + 2.5f));

                if (!map->IsInLineOfSight(px, py, pz + eyeH, tx, ty, tz + targetEyeH, false))
                    score -= 140.0f;
            }
            else // AvoidHazard for melee/tank
            {
                if (td <= meleeReach + 2.5f)
                    score += 60.0f;
                else
                    score -= 6.0f * (td - (meleeReach + 2.5f));
            }
        }

        // Term 4: Healer LoS bonus (max 1 VMap ray per candidate)
        if (hasHealer && !isHeal)
        {
            float const hd = Dist2D(px, py, healerX, healerY);
            if (hd <= 35.0f && std::fabs(pz - healerZ) <= 12.0f)
            {
                if (map->IsInLineOfSight(px, py, pz + eyeH, healerX, healerY, healerZ + 1.5f, false))
                    score += 40.0f;
            }
        }

        // Term 5: Cleared dungeon breadcrumb bonus
        if (hasBreadcrumb)
        {
            float const cd = Dist2D(px, py, crumbX, crumbY);
            if (cd < curCrumbDist)
                score += std::min(50.0f, (curCrumbDist - cd) * 4.0f);
            else if (cd <= 12.0f)
                score += 25.0f;
        }

        // Term 6: Movement distance cost
        float const moveDist = Dist2D(px, py, botX, botY);
        score -= 2.0f * moveDist;

        return score;
    };

    float const currentScore = scorePoint(botX, botY, botZ);
    result.currentScore      = currentScore;

    // Generate strictly bounded 24 candidates (2 concentric rings x 12 angles at 30 deg spacing)
    float centerX = botX;
    float centerY = botY;
    float centerZ = botZ;
    float radii[2] = { 7.0f, 14.0f };
    float baseAngle = 0.0f;

    if (goal == SpatialGoal::FlankMelee || goal == SpatialGoal::TankFaceAway)
    {
        centerX   = tx;
        centerY   = ty;
        centerZ   = tz;
        radii[0]  = meleeReach;
        radii[1]  = meleeReach + 2.0f;
        baseAngle = targetOri + M_PI_F;
    }
    else
    {
        radii[0] = 7.0f;
        radii[1] = (maxOverlappingHazardRadius > 10.0f)
            ? std::clamp(maxOverlappingHazardRadius + 4.0f, 14.0f, 22.0f)
            : 14.0f;
        if (target)
            baseAngle = std::atan2(botY - ty, botX - tx);
    }

    static constexpr int kAnglesPerRing = 12;
    static constexpr float kAngleStep   = (2.0f * M_PI_F) / static_cast<float>(kAnglesPerRing);

    bool hasCandidate = false;
    float bestScore   = -1e9f;
    float bestX       = 0.0f;
    float bestY       = 0.0f;
    float bestZ       = 0.0f;

    for (int ring = 0; ring < 2; ++ring)
    {
        float const r = radii[ring];
        for (int idx = 0; idx < kAnglesPerRing; ++idx)
        {
            float const angle = baseAngle + static_cast<float>(idx) * kAngleStep;
            float const cx    = centerX + r * std::cos(angle);
            float const cy    = centerY + r * std::sin(angle);

            // Hard filter 1: valid map coordinate
            if (!MaNGOS::IsValidMapCoord(cx, cy))
                continue;

            float const moveDist = Dist2D(cx, cy, botX, botY);
            if (moveDist < 1.0f)
                continue;

            // Hard filter 2: walkable terrain/VMap ground height within +-6y
            float cz = centerZ;
            if (!map->GetHeightInRange(cx, cy, cz, 6.0f))
                continue;
            if (std::fabs(cz - botZ) > 6.0f)
                continue;

            // Hard filter 3: never step into lava/slime, and never step into water unless already swimming
            if (terrain)
            {
                GridMapLiquidData ldata{};
                if (terrain->IsInWater(cx, cy, cz, &ldata))
                {
                    if (ldata.type_flags & (MAP_LIQUID_TYPE_MAGMA | MAP_LIQUID_TYPE_SLIME))
                        continue;
                    if (!botInWater)
                        continue;
                }
            }

            // Hard filter 4: direct line-of-sight from bot to candidate
            if (!map->IsInLineOfSight(botX, botY, botZ + eyeH, cx, cy, cz + eyeH, false))
                continue;

            // Hard filter 5: dungeon midpoint ledge/drop guard (prevents stepping across pits/balconies)
            if (isDungeon && moveDist > 5.0f)
            {
                float const mx = 0.5f * (botX + cx);
                float const my = 0.5f * (botY + cy);
                float mz       = botZ;
                if (!map->GetHeightInRange(mx, my, mz, 4.0f) || std::fabs(mz - botZ) > 4.0f)
                    continue;
            }

            float const s = scorePoint(cx, cy, cz);
            if (!hasCandidate || s > bestScore)
            {
                hasCandidate = true;
                bestScore    = s;
                bestX        = cx;
                bestY        = cy;
                bestZ        = cz;
            }
        }
    }

    if (!hasCandidate)
        return result;

    // Hysteresis gate: bypass 25-point inertia when escaping a hazard or Hunter melee deadzone
    bool const inHunterDeadzone = (goal == SpatialGoal::KiteRanged && isHunter && target && Dist2D(botX, botY, tx, ty) < 9.5f);
    float const minGain         = (curInHazard || inHunterDeadzone) ? 1.0f : 25.0f;

    if (bestScore >= currentScore + minGain)
    {
        result.found = true;
        result.x     = bestX;
        result.y     = bestY;
        result.z     = bestZ;
        result.score = bestScore;
    }

    return result;
}
