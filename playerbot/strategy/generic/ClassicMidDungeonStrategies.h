#pragma once
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    // Migrated to declarative BossEncounterDriver (ClassicDungeonEncounters.cpp).
    // Empty no-op top-level strategies retained for DungeonTriggers map-sync compatibility
    // (zero triggers, zero actions, zero mid-pull Engine::Init() resets).
    class ShadowfangKeepDungeonStrategy : public Strategy
    {
    public:
        ShadowfangKeepDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "shadowfang keep"; }
    };

    class BlackfathomDeepsDungeonStrategy : public Strategy
    {
    public:
        BlackfathomDeepsDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "blackfathom deeps"; }
    };

    class GnomereganDungeonStrategy : public Strategy
    {
    public:
        GnomereganDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "gnomeregan"; }
    };

    class RazorfenDownsDungeonStrategy : public Strategy
    {
    public:
        RazorfenDownsDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "razorfen downs"; }
    };

    class UldamanDungeonStrategy : public Strategy
    {
    public:
        UldamanDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "uldaman"; }
    };

    class ZulFarrakDungeonStrategy : public Strategy
    {
    public:
        ZulFarrakDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "zulfarrak"; }
    };

    class MaraudonDungeonStrategy : public Strategy
    {
    public:
        MaraudonDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "maraudon"; }
    };

    class SunkenTempleDungeonStrategy : public Strategy
    {
    public:
        SunkenTempleDungeonStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "sunken temple"; }
    };
}
