#include "BotBudgetPlanner.h"

#include "Entities/Creature.h"
#include "Entities/Item.h"
#include "Entities/Pet.h"
#include "Entities/Player.h"
#include "Globals/SharedDefines.h"
#include "Server/DBCStores.h"
#include "playerbot/PlayerbotAI.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/strategy/values/MountValues.h"

#include <algorithm>

namespace ai
{
    namespace
    {
        uint32 ComputeItemRepairCost(Item const* item, bool fullCost)
        {
            if (!item)
                return 0;

            uint32 const maxDur = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
            if (!maxDur)
                return 0;

            uint32 const curDur = item->GetUInt32Value(ITEM_FIELD_DURABILITY);
            uint32 const lostDur = fullCost ? maxDur : (maxDur > curDur ? (maxDur - curDur) : 0u);
            if (lostDur == 0)
                return 0;

            ItemPrototype const* proto = item->GetProto();
            if (!proto)
                return 0;

            DurabilityCostsEntry const* dcost = sDurabilityCostsStore.LookupEntry(proto->ItemLevel);
            if (!dcost)
                return 0;

            uint32 const dQualityModId = (proto->Quality + 1u) * 2u;
            DurabilityQualityEntry const* dQual = sDurabilityQualityStore.LookupEntry(dQualityModId);
            if (!dQual)
                return 0;

            uint32 const mult = dcost->multiplier[ItemSubClassToDurabilityMultiplierId(proto->Class, proto->SubClass)];
            return static_cast<uint32>(lostDur * mult * static_cast<double>(dQual->quality_mod));
        }

        bool HasCappedTrainableSkill(Player const* bot)
        {
            if (!bot)
                return false;

            static constexpr uint32 kTrainableSkills[] = {
                SKILL_FIRST_AID, SKILL_BLACKSMITHING, SKILL_LEATHERWORKING,
                SKILL_ALCHEMY, SKILL_HERBALISM, SKILL_COOKING, SKILL_MINING,
                SKILL_TAILORING, SKILL_ENGINEERING, SKILL_ENCHANTING,
                SKILL_FISHING, SKILL_SKINNING
            };

            for (uint32 sk : kTrainableSkills)
            {
                uint32 const cur = bot->GetSkillValue(sk);
                uint32 const mx  = bot->GetSkillMax(sk);
                if (cur > 0 && cur >= mx && mx < 300)
                    return true;
            }
            return false;
        }

        uint32 SubSat(uint32 a, uint32 b)
        {
            return (a > b) ? (a - b) : 0u;
        }

        uint32 AddSat(uint32 a, uint32 b)
        {
            uint64 const sum = static_cast<uint64>(a) + static_cast<uint64>(b);
            return sum > UINT32_MAX ? UINT32_MAX : static_cast<uint32>(sum);
        }
    }

    uint32 BotBudgetPlanner::EstimateSustenanceReserve(uint8 level, uint8 playerClass, bool hasPet)
    {
        if (sPlayerbotAIConfig.cheatFreeFoodAndWater)
            return 0;

        // Mages conjure their own food/water from low levels.
        bool const isMage = (playerClass == CLASS_MAGE && level >= 6);
        if (isMage)
            return 0;

        bool const usesMana = (playerClass != CLASS_WARRIOR && playerClass != CLASS_ROGUE);

        // Authentic Classic 1.12.1 vendor food/water stack pricing (20 food + 20 water + optional 10 pet food).
        uint32 food20 = 0;
        uint32 water20 = 0;
        if (level < 5)       { food20 = 20;            water20 = 20; }
        else if (level < 15) { food20 = 1 * SILVER;    water20 = 1 * SILVER; }
        else if (level < 25) { food20 = 4 * SILVER;    water20 = 4 * SILVER; }
        else if (level < 35) { food20 = 12 * SILVER;   water20 = 12 * SILVER; }
        else if (level < 45) { food20 = 28 * SILVER;   water20 = 28 * SILVER; }
        else if (level < 55) { food20 = 56 * SILVER;   water20 = 56 * SILVER; }
        else                 { food20 = 1 * GOLD;      water20 = 1 * GOLD; }

        uint32 total = food20;
        if (usesMana)
            total += water20;
        if (playerClass == CLASS_HUNTER && hasPet)
            total += food20 / 2u;
        return total;
    }

    uint32 BotBudgetPlanner::EstimateAmmoReserve(uint8 level, uint8 playerClass)
    {
        if (sPlayerbotAIConfig.cheatFreeAmmo)
            return 0;

        if (playerClass == CLASS_HUNTER)
        {
            // Authentic Classic vendor/crafted ammo cost for ~1,000 arrows/bullets (5 stacks of 200).
            if (level < 10) return 50;            // 50c (Rough Arrow/Light Shot)
            if (level < 25) return 3 * SILVER;    // ~3s (Sharp Arrow/Heavy Shot)
            if (level < 40) return 15 * SILVER;   // ~15s (Razor Arrow/Solid Shot)
            if (level < 55) return 40 * SILVER;   // ~40s (Jagged Arrow/Accurate Slugs)
            return 80 * SILVER;                   // ~80s (Jagged/Thorium/Doomshot headroom)
        }

        if (playerClass == CLASS_WARRIOR || playerClass == CLASS_ROGUE)
        {
            // Modest reserve for ~40-200 pulling thrown weapons / arrows / bullets.
            if (level < 10) return 15;
            if (level < 25) return 1 * SILVER;
            if (level < 40) return 4 * SILVER;
            if (level < 55) return 10 * SILVER;
            return 20 * SILVER;
        }

        return 0;
    }

    uint32 BotBudgetPlanner::EstimatePoisonReserve(uint8 level, uint8 playerClass)
    {
        if (sPlayerbotAIConfig.cheatFreePoisons || playerClass != CLASS_ROGUE || level < 20)
            return 0;

        if (level < 30) return 8 * SILVER;
        if (level < 45) return 20 * SILVER;
        return 45 * SILVER;
    }

    BotBudgetSnapshot BotBudgetPlanner::ComputeBudget(PlayerbotAI* ai)
    {
        BotBudgetSnapshot snap;
        if (!ai)
            return snap;

        Player* bot = ai->GetBot();
        if (!bot)
            return snap;

        uint8 const level = bot->GetLevel();
        uint8 const cls   = bot->getClass();
        snap.totalMoney   = bot->GetMoney();

        // 1. Real repair cost & urgent durability check (O(19) direct item scan, Stage A safe).
        uint32 curRepair = 0;
        uint32 maxEquipRepair = 0;
        uint32 totalMaxDur = 0;
        uint32 totalCurDur = 0;
        bool brokenWeapon = false;

        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            Item const* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!item)
                continue;

            uint32 const maxDur = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
            if (!maxDur)
                continue;

            uint32 const curDur = item->GetUInt32Value(ITEM_FIELD_DURABILITY);
            totalMaxDur += maxDur;
            totalCurDur += curDur;

            if (curDur == 0 && (slot == EQUIPMENT_SLOT_MAINHAND || slot == EQUIPMENT_SLOT_OFFHAND || slot == EQUIPMENT_SLOT_RANGED))
            {
                if (ItemPrototype const* proto = item->GetProto())
                {
                    if (proto->Class == ITEM_CLASS_WEAPON)
                        brokenWeapon = true;
                }
            }

            curRepair      = AddSat(curRepair, ComputeItemRepairCost(item, false));
            maxEquipRepair = AddSat(maxEquipRepair, ComputeItemRepairCost(item, true));
        }

        // Also include already-damaged bag gear in current repair cost.
        for (uint8 slot = EQUIPMENT_SLOT_END; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        {
            Item const* item = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!item)
                continue;
            uint32 const maxDur = item->GetUInt32Value(ITEM_FIELD_MAXDURABILITY);
            if (!maxDur)
                continue;
            if (item->GetUInt32Value(ITEM_FIELD_DURABILITY) < maxDur)
                curRepair = AddSat(curRepair, ComputeItemRepairCost(item, false));
        }

        snap.currentRepairCost = curRepair;
        // Reserve full current repair cost plus a realistic 1-death wear buffer (25% of full gear repair, capped sensibly).
        uint32 const wearBuffer = std::min<uint32>(maxEquipRepair / 4u, (level >= 50 ? 2u * GOLD : (level >= 30 ? 50u * SILVER : 10u * SILVER)));
        snap.repairReserve = AddSat(curRepair, wearBuffer);
        snap.needsUrgentRepair = brokenWeapon || (totalMaxDur > 0 && (totalCurDur * 100u / totalMaxDur) <= 20u);

        // 2. Organic sustenance / ammo / poison reserves.
        bool const hasPet = (cls == CLASS_HUNTER && bot->GetPet() != nullptr);
        snap.sustenanceReserve = EstimateSustenanceReserve(level, cls, hasPet);
        snap.ammoReserve       = EstimateAmmoReserve(level, cls);
        snap.poisonReserve     = EstimatePoisonReserve(level, cls);

        // 3. Travel & AH deposit reserves (non-recursive, O(1)).
        snap.travelReserve = (bot->isTaxiCheater() || ai->HasCheat(BotCheatMask::taxi)) ? 0u : (15u * SILVER);
        snap.ahDepositReserve = std::min<uint32>(snap.totalMoney / 20u,
            (level >= 40 ? (50u * SILVER) : (level >= 20 ? (15u * SILVER) : (3u * SILVER))));

        // 4. Training & Mount Vault reserves (read-only cached AI values).
        snap.hasCappedSkill = HasCappedTrainableSkill(bot);

        AiObjectContext* context = ai->GetAiObjectContext();
        if (context)
        {
            if (auto* v = context->GetValue<uint32>("train cost", std::to_string(static_cast<uint32>(TRAINER_TYPE_CLASS))))
                snap.classSpellsReserve = v->Get();
            if (auto* v = context->GetValue<uint32>("train cost", std::to_string(static_cast<uint32>(TRAINER_TYPE_TRADESKILLS))))
                snap.skillTrainingReserve = v->Get();

            bool const classHasFreeMount = sPlayerbotAIConfig.autoLearnQuestSpells &&
                (cls == CLASS_PALADIN || cls == CLASS_WARLOCK);

            if (!classHasFreeMount)
            {
                uint32 maxMountSpeed = 0;
                if (auto* mListVal = context->GetValue<std::vector<MountValue>>("mount list"))
                {
                    for (auto& mount : mListVal->Get())
                    {
                        uint32 const spd = mount.GetSpeed(false);
                        if (spd > maxMountSpeed)
                            maxMountSpeed = spd;
                    }
                }

                uint32 mountTrainCost = 0;
                if (auto* v = context->GetValue<uint32>("train cost", std::to_string(static_cast<uint32>(TRAINER_TYPE_MOUNTS))))
                    mountTrainCost = v->Get();

                uint32 mountWanted = mountTrainCost;

                // Patch 1.12.1 ClassicDB riding prices: 100g @ lvl 40 (90g Riding + 10g mount),
                // 1000g @ lvl 60 (900g Riding + 100g mount).
                if (sPlayerbotAIConfig.livingEconomyOverhaul && maxMountSpeed < 59 && level >= 30 && level < 40)
                {
                    mountWanted = AddSat(mountWanted, ((level - 29u) * (100u * GOLD)) / 10u);
                    snap.inMountRamp = true;
                }
                else if (level >= 40 && maxMountSpeed < 59)
                {
                    mountWanted = AddSat(mountWanted, 10u * GOLD);
                }

                if (sPlayerbotAIConfig.livingEconomyOverhaul && sPlayerbotAIConfig.smartQuestMilestones &&
                    maxMountSpeed >= 59 && maxMountSpeed < 99 && level >= 55 && level < 60)
                {
                    mountWanted = AddSat(mountWanted, (level - 54u) * (150u * GOLD));
                    snap.inMountRamp = true;
                }
                else if (level >= 60 && maxMountSpeed < 99)
                {
                    mountWanted = AddSat(mountWanted, 100u * GOLD);
                }

                snap.mountVaultReserve = mountWanted;
            }
        }

        return snap;
    }

    uint32 BotBudgetPlanner::GetMoneyNeededFor(PlayerbotAI* ai, BudgetCategory cat)
    {
        return GetMoneyNeededFor(ai, cat, ComputeBudget(ai));
    }

    uint32 BotBudgetPlanner::GetMoneyNeededFor(PlayerbotAI* ai, BudgetCategory cat, BotBudgetSnapshot const& snap)
    {
        if (!ai || !ai->GetBot())
            return 0;

        uint8 const level = ai->GetBot()->GetLevel();
        switch (cat)
        {
            case BudgetCategory::Repair:             return snap.repairReserve;
            case BudgetCategory::Sustenance:         return snap.sustenanceReserve;
            case BudgetCategory::Ammo:               return snap.ammoReserve;
            case BudgetCategory::Poisons:            return snap.poisonReserve;
            case BudgetCategory::VendorCatalyst:     return level >= 40 ? (1u * GOLD) : (level >= 20 ? (25u * SILVER) : (5u * SILVER));
            case BudgetCategory::SkillTraining:      return snap.skillTrainingReserve;
            case BudgetCategory::Mount:              return snap.mountVaultReserve;
            case BudgetCategory::Travel:             return snap.travelReserve;
            case BudgetCategory::GearUpgrade:        return level >= 50 ? (5u * GOLD) : (level >= 30 ? (1u * GOLD) : (15u * SILVER));
            case BudgetCategory::AhTradeGoods:       return level >= 40 ? (2u * GOLD) : (level >= 20 ? (50u * SILVER) : (10u * SILVER));
            case BudgetCategory::SecondarySkillBook: return level >= 35 ? (1u * GOLD) : (25u * SILVER);
            case BudgetCategory::GuildShare:         return level >= 40 ? (2u * GOLD) : (50u * SILVER);
            case BudgetCategory::ClassSpells:        return snap.classSpellsReserve;
            case BudgetCategory::AhDeposit:          return snap.ahDepositReserve;
            default:                                 return 0;
        }
    }

    uint32 BotBudgetPlanner::GetFreeMoneyFor(PlayerbotAI* ai, BudgetCategory cat)
    {
        return GetFreeMoneyFor(ai, cat, ComputeBudget(ai));
    }

    uint32 BotBudgetPlanner::GetFreeMoneyFor(PlayerbotAI* ai, BudgetCategory cat, BotBudgetSnapshot const& snap)
    {
        if (!ai || !ai->GetBot())
            return 0;

        if (ai->HasCheat(BotCheatMask::gold))
            return 10000000u;

        if (ai->HasActivePlayerMaster())
            return snap.totalMoney;

        uint32 const money = snap.totalMoney;
        uint8 const level  = ai->GetBot()->GetLevel();

        uint32 const hardFloor = AddSat(snap.currentRepairCost, snap.ammoReserve);
        uint32 const survivalFloor = AddSat(AddSat(snap.repairReserve, snap.ammoReserve),
                                            AddSat(snap.sustenanceReserve, snap.poisonReserve));
        uint32 const spellsCap = std::min<uint32>(snap.classSpellsReserve, money / 2u);
        uint32 const fullReserves = AddSat(AddSat(survivalFloor, snap.ahDepositReserve),
                                           AddSat(spellsCap, snap.mountVaultReserve));
        uint32 const surplus = SubSat(money, fullReserves);

        // 15% post-survival micro-liquidity ceiling (strictly protects >= 85% of Mount Vault during ramps).
        uint32 const postHard = SubSat(money, hardFloor);
        uint32 const postSurvival = SubSat(money, AddSat(snap.currentRepairCost, AddSat(snap.ammoReserve, snap.sustenanceReserve)));

        switch (cat)
        {
            case BudgetCategory::Repair:
                return money;

            case BudgetCategory::Ammo:
                // Always spendable right after current repair cost so Hunters never run dry.
                return SubSat(money, snap.currentRepairCost);

            case BudgetCategory::Sustenance:
            {
                if (postHard == 0)
                    return 0;
                if (snap.mountVaultReserve > 0)
                {
                    // Guarantee sustenance liquidity up to reserve (or <= 60s / 10% slice) while preserving Mount Vault.
                    uint32 const slice = std::max<uint32>(snap.sustenanceReserve, std::min<uint32>(postHard / 10u, 60u * SILVER));
                    return std::max<uint32>(surplus, std::min<uint32>(postHard, slice));
                }
                return postHard;
            }

            case BudgetCategory::Poisons:
            {
                if (postHard == 0)
                    return 0;
                if (snap.mountVaultReserve > 0)
                {
                    uint32 const slice = std::max<uint32>(snap.poisonReserve, std::min<uint32>(postHard / 12u, 50u * SILVER));
                    return std::max<uint32>(surplus, std::min<uint32>(postHard, slice));
                }
                return postHard;
            }

            case BudgetCategory::Travel:
            case BudgetCategory::AhDeposit:
                return postHard;

            case BudgetCategory::Mount:
            {
                // Never let an untrained class-spell backlog block buying Riding or a Mount once saved.
                uint32 const mountEssential = AddSat(hardFloor, snap.ahDepositReserve);
                return SubSat(money, mountEssential);
            }

            case BudgetCategory::ClassSpells:
            {
                // Prioritize class spells above general spending, right after repair + ammo + AH deposit.
                uint32 const spellEssential = AddSat(AddSat(snap.repairReserve, snap.ammoReserve), snap.ahDepositReserve);
                return SubSat(money, spellEssential);
            }

            case BudgetCategory::SkillTraining:
            {
                // Hard-capped profession (75/150/225) unlocks immediately above current repair + ammo.
                if (snap.hasCappedSkill)
                    return postHard;

                uint32 essential = AddSat(hardFloor, spellsCap);
                if (level >= 32)
                    essential = AddSat(essential, snap.mountVaultReserve);
                return SubSat(money, essential);
            }

            case BudgetCategory::VendorCatalyst:
            {
                if (postSurvival == 0)
                    return 0;
                uint32 const microCap = (level >= 55) ? (3u * GOLD) : (level >= 40 ? (2u * GOLD) : (1u * GOLD));
                uint32 const microSlice = std::min<uint32>((postSurvival * 15u) / 100u, microCap);
                return std::max<uint32>(surplus, microSlice);
            }

            case BudgetCategory::SecondarySkillBook:
            {
                if (postSurvival == 0)
                    return 0;
                uint32 const microSlice = std::min<uint32>((postSurvival * 15u) / 100u, 3u * GOLD);
                return std::max<uint32>(surplus, microSlice);
            }

            case BudgetCategory::AhTradeGoods:
            {
                if (postSurvival == 0)
                    return 0;
                if (sPlayerbotAIConfig.livingEconomyOverhaul)
                {
                    uint32 const microCap = (level >= 55) ? (8u * GOLD) : (level >= 40 ? (4u * GOLD) : (2u * GOLD));
                    uint32 const microSlice = std::min<uint32>((postSurvival * 15u) / 100u, microCap);
                    return std::max<uint32>(surplus, microSlice);
                }
                return surplus;
            }

            case BudgetCategory::GearUpgrade:
            {
                if (snap.inMountRamp)
                {
                    // Strict 85% Mount Vault protection during 30-39 / 55-59 ramp; allow only tiny upgrade slice if rich.
                    uint32 const rampCap = (level >= 55) ? (4u * GOLD) : (1u * GOLD);
                    uint32 const rampSlice = (postSurvival > 2u * GOLD) ? std::min<uint32>((postSurvival * 8u) / 100u, rampCap) : 0u;
                    return std::max<uint32>(surplus, rampSlice);
                }
                if (sPlayerbotAIConfig.livingEconomyOverhaul && postSurvival > 0)
                {
                    uint32 const microCap = (level >= 55) ? (10u * GOLD) : (level >= 40 ? (4u * GOLD) : (150u * SILVER));
                    uint32 const microSlice = std::min<uint32>((postSurvival * 15u) / 100u, microCap);
                    return std::max<uint32>(surplus, microSlice);
                }
                return surplus;
            }

            case BudgetCategory::GuildShare:
                return surplus;

            default:
                return surplus;
        }
    }

    bool BotBudgetPlanner::HasAllMoneyFor(PlayerbotAI* ai, BudgetCategory cat)
    {
        return HasAllMoneyFor(ai, cat, ComputeBudget(ai));
    }

    bool BotBudgetPlanner::HasAllMoneyFor(PlayerbotAI* ai, BudgetCategory cat, BotBudgetSnapshot const& snap)
    {
        if (!ai || !ai->GetBot())
            return false;

        if (ai->HasCheat(BotCheatMask::gold))
            return true;

        uint32 const needed = GetMoneyNeededFor(ai, cat, snap);
        if (needed == 0)
            return true;

        return GetFreeMoneyFor(ai, cat, snap) >= needed;
    }
}
