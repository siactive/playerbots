#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    // Migrated to declarative BossEncounterDriver (ClassicDungeonEncounters.cpp).
    // Empty no-op top-level strategies retained for DungeonTriggers map-sync compatibility
    // (zero triggers, zero actions, zero mid-pull Engine::Init() resets).
    class RagefireChasmDungeonStrategy : public Strategy
    {
    public:
        RagefireChasmDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "ragefire chasm"; }
    };

    class DeadminesDungeonStrategy : public Strategy
    {
    public:
        DeadminesDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "deadmines"; }
    };

    class WailingCavernsDungeonStrategy : public Strategy
    {
    public:
        WailingCavernsDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "wailing caverns"; }
    };

    class StockadeDungeonStrategy : public Strategy
    {
    public:
        StockadeDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "stockade"; }
    };

    class RazorfenKraulDungeonStrategy : public Strategy
    {
    public:
        RazorfenKraulDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "razorfen kraul"; }
    };
}
