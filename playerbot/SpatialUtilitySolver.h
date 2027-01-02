#pragma once

#include "Common.h"
#include <cstdint>

class PlayerbotAI;
class Unit;

namespace ai
{
    enum class SpatialGoal : uint8
    {
        AvoidHazard  = 0,
        KiteRanged   = 1,
        FlankMelee   = 2,
        TankFaceAway = 3
    };

    struct SpatialSolveResult
    {
        bool  found        = false;
        float x            = 0.0f;
        float y            = 0.0f;
        float z            = 0.0f;
        float score        = -1e9f;
        float currentScore = -1e9f;
    };

    // Fast, bounded (24-32 candidates), 100% read-only Stage A safe spatial utility solver.
    // Unifies enemy DynamicObject AoE clouds, HazardsValue, unpulled dungeon-pack avoidance,
    // desired combat range / Hunter deadzone / melee flank arc, healer LoS, cleared breadcrumbs,
    // and movement hysteresis.
    class SpatialUtilitySolver
    {
    public:
        static bool IsBotInAnyHazardOrAoe(PlayerbotAI* ai);

        static SpatialSolveResult FindBestPosition(
            PlayerbotAI* ai,
            SpatialGoal goal,
            Unit* target = nullptr,
            float minDesiredRange = 0.0f,
            float maxDesiredRange = 0.0f);
    };
}
