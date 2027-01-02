#pragma once
#include "playerbot/BossEncounterDriver.h"
#include "playerbot/PlayerbotAI.h"
#include "playerbot/strategy/Multiplier.h"
#include "playerbot/strategy/Strategy.h"

namespace ai
{
    // O(1) zero-grid-scan guard: prevents SetBehindCombatStrategy from walking melee DPS
    // into Emerald Dragon Tail Sweep (15847); side-flanking (+/-90 deg) is handled by BossEncounterDriver.
    class EmeraldDragonNoBehindMultiplier : public Multiplier
    {
    public:
        EmeraldDragonNoBehindMultiplier(PlayerbotAI* ai) : Multiplier(ai, "emerald dragon no behind") {}

        float GetValue(Action* action) override
        {
            if (!action || action->getName() != "set behind")
                return 1.0f;

            BossEncounterSpec const* spec = ai ? ai->GetActiveEncounter() : nullptr;
            if (spec && spec->bossEntry >= 14887u && spec->bossEntry <= 14890u)
                return 0.0f;

            return 1.0f;
        }
    };

    // Migrated to declarative BossEncounterDriver (ClassicDungeonEncounters.cpp).
    // Lightweight top-level strategy retained for AiFactory default strategy compatibility
    // (zero triggers, zero actions, zero mid-pull Engine::Init() resets).
    class WorldBossStrategy : public Strategy
    {
    public:
        WorldBossStrategy(PlayerbotAI* ai) : Strategy(ai) {}
        std::string getName() override { return "world boss"; }

    private:
        void InitCombatMultipliers(std::list<Multiplier*>& multipliers) override
        {
            multipliers.push_back(new EmeraldDragonNoBehindMultiplier(ai));
        }
    };
}
