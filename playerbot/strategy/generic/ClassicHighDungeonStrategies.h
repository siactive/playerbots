#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    // Migrated to declarative BossEncounterDriver (ClassicDungeonEncounters.cpp).
    // Empty no-op top-level strategies retained for DungeonTriggers map-sync compatibility
    // (zero triggers, zero actions, zero mid-pull Engine::Init() resets).
    class BlackrockDepthsDungeonStrategy : public Strategy
    {
    public:
        BlackrockDepthsDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "blackrock depths"; }
    };

    class BlackrockSpireDungeonStrategy : public Strategy
    {
    public:
        BlackrockSpireDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "blackrock spire"; }
    };

    class DireMaulDungeonStrategy : public Strategy
    {
    public:
        DireMaulDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "dire maul"; }
    };

    class ScholomanceDungeonStrategy : public Strategy
    {
    public:
        ScholomanceDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "scholomance"; }
    };

    class StratholmeDungeonStrategy : public Strategy
    {
    public:
        StratholmeDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "stratholme"; }
    };
}
