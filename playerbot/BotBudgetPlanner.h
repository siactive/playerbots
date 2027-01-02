#pragma once

#include "Common.h"

#include <cstdint>

class PlayerbotAI;

namespace ai
{
    enum class BudgetCategory : uint8
    {
        Repair = 0,
        Sustenance,
        Ammo,
        Poisons,
        VendorCatalyst,
        SkillTraining,
        Mount,
        Travel,
        GearUpgrade,
        AhTradeGoods,
        SecondarySkillBook,
        GuildShare,
        ClassSpells,
        AhDeposit
    };

    struct BotBudgetSnapshot
    {
        uint32 totalMoney           = 0;
        uint32 repairReserve        = 0;
        uint32 currentRepairCost    = 0;
        uint32 sustenanceReserve    = 0;
        uint32 ammoReserve          = 0;
        uint32 poisonReserve        = 0;
        uint32 mountVaultReserve    = 0;
        uint32 skillTrainingReserve = 0;
        uint32 classSpellsReserve   = 0;
        uint32 ahDepositReserve     = 0;
        uint32 travelReserve        = 0;
        bool   inMountRamp          = false;
        bool   needsUrgentRepair    = false;
        bool   hasCappedSkill       = false;
    };

    // Single unified source of truth for bot gold reserves, Mount Vault protection,
    // and organic micro-liquidity slices. 100% read-only and Stage A (SenseThreads) safe.
    class BotBudgetPlanner
    {
    public:
        static BotBudgetSnapshot ComputeBudget(PlayerbotAI* ai);

        static uint32 GetFreeMoneyFor(PlayerbotAI* ai, BudgetCategory cat);
        static uint32 GetFreeMoneyFor(PlayerbotAI* ai, BudgetCategory cat, BotBudgetSnapshot const& snap);

        static uint32 GetMoneyNeededFor(PlayerbotAI* ai, BudgetCategory cat);
        static uint32 GetMoneyNeededFor(PlayerbotAI* ai, BudgetCategory cat, BotBudgetSnapshot const& snap);

        static bool HasAllMoneyFor(PlayerbotAI* ai, BudgetCategory cat);
        static bool HasAllMoneyFor(PlayerbotAI* ai, BudgetCategory cat, BotBudgetSnapshot const& snap);

        // Helpers for real vendor-based organic reserve pricing by level/class.
        static uint32 EstimateSustenanceReserve(uint8 level, uint8 playerClass, bool hasPet);
        static uint32 EstimateAmmoReserve(uint8 level, uint8 playerClass);
        static uint32 EstimatePoisonReserve(uint8 level, uint8 playerClass);
    };
}
