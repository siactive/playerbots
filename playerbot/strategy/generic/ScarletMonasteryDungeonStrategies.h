#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    // Migrated to declarative BossEncounterDriver (ClassicDungeonEncounters.cpp).
    // Empty no-op top-level strategy retained for DungeonTriggers map-sync compatibility
    // (zero triggers, zero actions, zero mid-pull Engine::Init() resets).
    class ScarletMonasteryDungeonStrategy : public Strategy
    {
    public:
        ScarletMonasteryDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scarlet monastery"; }
    };
}
