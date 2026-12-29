#pragma once
#include "DungeonTriggers.h"
#include "GenericTriggers.h"
#include "playerbot/RandomItemMgr.h"
#include "playerbot/strategy/values/ItemUsageValue.h"

namespace ai
{
    class MoltenCoreEnterDungeonTrigger : public EnterDungeonTrigger
    {
    public:
        MoltenCoreEnterDungeonTrigger(PlayerbotAI* ai) : EnterDungeonTrigger(ai, "enter molten core", "molten core", 409) {}
    };

    class MoltenCoreLeaveDungeonTrigger : public LeaveDungeonTrigger
    {
    public:
        MoltenCoreLeaveDungeonTrigger(PlayerbotAI* ai) : LeaveDungeonTrigger(ai, "leave molten core", "molten core", 409) {}
    };

    class McRaidStartBossFightTrigger : public StartBossFightTrigger
    {
    public:
        McRaidStartBossFightTrigger(PlayerbotAI* ai, std::string name, std::string bossStrategy, uint64 bossID)
            : StartBossFightTrigger(ai, name, bossStrategy, bossID) {}
        bool IsActive() override
        {
            return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() &&
                   !bot->IsBeingTeleported() && bot->GetMapId() == 409 && StartBossFightTrigger::IsActive();
        }
    };

    // 1. Lucifron (12118 + 12119)
    class LucifronStartFightTrigger : public McRaidStartBossFightTrigger
    {
    public:
        LucifronStartFightTrigger(PlayerbotAI* ai) : McRaidStartBossFightTrigger(ai, "start lucifron fight", "lucifron", 12118) {}
    };
    class LucifronEndFightTrigger : public EndBossFightTrigger
    {
    public:
        LucifronEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end lucifron fight", "lucifron", 12118) {}
    };
    class LucifronMindControlTrigger : public Trigger
    {
    public:
        LucifronMindControlTrigger(PlayerbotAI* ai) : Trigger(ai, "lucifron mind control", 1) {}
        bool IsActive() override;
    };
    class LucifronProtectorFocusTrigger : public Trigger
    {
    public:
        LucifronProtectorFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "lucifron protector focus", 1) {}
        bool IsActive() override;
    };
    class LucifronCleanseTrigger : public Trigger
    {
    public:
        LucifronCleanseTrigger(PlayerbotAI* ai) : Trigger(ai, "lucifron cleanse", 1) {}
        bool IsActive() override;
    };

    // 3. Gehennas (12259 + 11661)
    class GehennasStartFightTrigger : public McRaidStartBossFightTrigger
    {
    public:
        GehennasStartFightTrigger(PlayerbotAI* ai) : McRaidStartBossFightTrigger(ai, "start gehennas fight", "gehennas", 12259) {}
    };
    class GehennasEndFightTrigger : public EndBossFightTrigger
    {
    public:
        GehennasEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end gehennas fight", "gehennas", 12259) {}
    };
    class GehennasDecurseTrigger : public Trigger
    {
    public:
        GehennasDecurseTrigger(PlayerbotAI* ai) : Trigger(ai, "gehennas decurse", 1) {}
        bool IsActive() override;
    };
    class GehennasRainOfFireTrigger : public Trigger
    {
    public:
        GehennasRainOfFireTrigger(PlayerbotAI* ai) : Trigger(ai, "gehennas rain of fire", 1) {}
        bool IsActive() override;
    };
    class GehennasAddFocusTrigger : public Trigger
    {
    public:
        GehennasAddFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "gehennas add focus", 1) {}
        bool IsActive() override;
    };

    // 4. Garr (12057 + 12099)
    class GarrStartFightTrigger : public McRaidStartBossFightTrigger
    {
    public:
        GarrStartFightTrigger(PlayerbotAI* ai) : McRaidStartBossFightTrigger(ai, "start garr fight", "garr", 12057) {}
    };
    class GarrEndFightTrigger : public EndBossFightTrigger
    {
    public:
        GarrEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end garr fight", "garr", 12057) {}
    };
    class GarrBanishFireswornTrigger : public Trigger
    {
    public:
        GarrBanishFireswornTrigger(PlayerbotAI* ai) : Trigger(ai, "garr banish firesworn", 1) {}
        bool IsActive() override;
    };
    class GarrFireswornControlTrigger : public Trigger
    {
    public:
        GarrFireswornControlTrigger(PlayerbotAI* ai) : Trigger(ai, "garr firesworn control", 1) {}
        bool IsActive() override;
    };
    class GarrDispelTrigger : public Trigger
    {
    public:
        GarrDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "garr dispel", 1) {}
        bool IsActive() override;
    };

    // 5. Shazzrah (12264)
    class ShazzrahStartFightTrigger : public McRaidStartBossFightTrigger
    {
    public:
        ShazzrahStartFightTrigger(PlayerbotAI* ai) : McRaidStartBossFightTrigger(ai, "start shazzrah fight", "shazzrah", 12264) {}
    };
    class ShazzrahEndFightTrigger : public EndBossFightTrigger
    {
    public:
        ShazzrahEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end shazzrah fight", "shazzrah", 12264) {}
    };
    class ShazzrahBlinkSnapbackTrigger : public Trigger
    {
    public:
        ShazzrahBlinkSnapbackTrigger(PlayerbotAI* ai) : Trigger(ai, "shazzrah blink snapback", 1) {}
        bool IsActive() override;
    };
    class ShazzrahPurgeTrigger : public Trigger
    {
    public:
        ShazzrahPurgeTrigger(PlayerbotAI* ai) : Trigger(ai, "shazzrah purge", 1) {}
        bool IsActive() override;
    };
    class ShazzrahDecurseTrigger : public Trigger
    {
    public:
        ShazzrahDecurseTrigger(PlayerbotAI* ai) : Trigger(ai, "shazzrah decurse", 1) {}
        bool IsActive() override;
    };
    class ShazzrahMeleeEvadeTrigger : public Trigger
    {
    public:
        ShazzrahMeleeEvadeTrigger(PlayerbotAI* ai) : Trigger(ai, "shazzrah melee evade", 1) {}
        bool IsActive() override;
    };

    // 7. Sulfuron Harbinger (12098 + 11662)
    class SulfuronStartFightTrigger : public McRaidStartBossFightTrigger
    {
    public:
        SulfuronStartFightTrigger(PlayerbotAI* ai) : McRaidStartBossFightTrigger(ai, "start sulfuron fight", "sulfuron", 12098) {}
    };
    class SulfuronEndFightTrigger : public EndBossFightTrigger
    {
    public:
        SulfuronEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end sulfuron fight", "sulfuron", 12098) {}
    };
    class SulfuronInterruptHealTrigger : public Trigger
    {
    public:
        SulfuronInterruptHealTrigger(PlayerbotAI* ai) : Trigger(ai, "sulfuron interrupt heal", 1) {}
        bool IsActive() override;
    };
    class SulfuronPriestFocusTrigger : public Trigger
    {
    public:
        SulfuronPriestFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "sulfuron priest focus", 1) {}
        bool IsActive() override;
    };
    class SulfuronDispelTrigger : public Trigger
    {
    public:
        SulfuronDispelTrigger(PlayerbotAI* ai) : Trigger(ai, "sulfuron dispel", 1) {}
        bool IsActive() override;
    };

    // 8. Golemagg the Incinerator (11988 + 11672)
    class GolemaggStartFightTrigger : public McRaidStartBossFightTrigger
    {
    public:
        GolemaggStartFightTrigger(PlayerbotAI* ai) : McRaidStartBossFightTrigger(ai, "start golemagg fight", "golemagg", 11988) {}
    };
    class GolemaggEndFightTrigger : public EndBossFightTrigger
    {
    public:
        GolemaggEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end golemagg fight", "golemagg", 11988) {}
    };
    class GolemaggBossFocusTrigger : public Trigger
    {
    public:
        GolemaggBossFocusTrigger(PlayerbotAI* ai) : Trigger(ai, "golemagg boss focus", 1) {}
        bool IsActive() override;
    };
    class GolemaggRagerOfftankTrigger : public Trigger
    {
    public:
        GolemaggRagerOfftankTrigger(PlayerbotAI* ai) : Trigger(ai, "golemagg rager offtank", 1) {}
        bool IsActive() override;
    };
    class GolemaggTankAndMeleeTrigger : public Trigger
    {
    public:
        GolemaggTankAndMeleeTrigger(PlayerbotAI* ai) : Trigger(ai, "golemagg tank and melee", 1) {}
        bool IsActive() override;
    };

    // 9. Majordomo Executus (12018 + 11663 + 11664)
    class MajordomoStartFightTrigger : public Trigger
    {
    public:
        MajordomoStartFightTrigger(PlayerbotAI* ai) : Trigger(ai, "start majordomo fight", 1) {}
        bool IsActive() override;
    };
    class MajordomoEndFightTrigger : public Trigger
    {
    public:
        MajordomoEndFightTrigger(PlayerbotAI* ai) : Trigger(ai, "end majordomo fight", 2) {}
        bool IsActive() override;
    };
    class MajordomoReflectStopCastTrigger : public Trigger
    {
    public:
        MajordomoReflectStopCastTrigger(PlayerbotAI* ai) : Trigger(ai, "majordomo reflect stop cast", 1) {}
        bool IsActive() override;
    };
    class MajordomoPolymorphHealerTrigger : public Trigger
    {
    public:
        MajordomoPolymorphHealerTrigger(PlayerbotAI* ai) : Trigger(ai, "majordomo polymorph healer", 1) {}
        bool IsActive() override;
    };
    class MajordomoTargetPriorityTrigger : public Trigger
    {
    public:
        MajordomoTargetPriorityTrigger(PlayerbotAI* ai) : Trigger(ai, "majordomo target priority", 1) {}
        bool IsActive() override;
    };
    class MajordomoTankControlTrigger : public Trigger
    {
    public:
        MajordomoTankControlTrigger(PlayerbotAI* ai) : Trigger(ai, "majordomo tank control", 1) {}
        bool IsActive() override;
    };

    class MagmadarStartFightTrigger : public StartBossFightTrigger
    {
    public:
        MagmadarStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start magmadar fight", "magmadar", 11982) {}
    };

    class MagmadarEndFightTrigger : public EndBossFightTrigger
    {
    public:
        MagmadarEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end magmadar fight", "magmadar", 11982) {}
    };

    class MagmadarLavaBombTrigger : public CloseToGameObjectHazardTrigger
    {
    public:
        MagmadarLavaBombTrigger(PlayerbotAI* ai) : CloseToGameObjectHazardTrigger(ai, "magmadar lava bomb", 177704, 5.0f, 60) {}
    };

    class MagmadarTooCloseTrigger : public CloseToCreatureTrigger
    {
    public:
        MagmadarTooCloseTrigger(PlayerbotAI* ai) : CloseToCreatureTrigger(ai, "magmadar too close", 11982, 30.0f) {}
    };

    class MagmadarFrenzyTrigger : public Trigger
    {
    public:
        MagmadarFrenzyTrigger(PlayerbotAI* ai) : Trigger(ai, "magmadar frenzy", 1) {}
        bool IsActive() override;
    };

    class MagmadarPanicCounterTrigger : public Trigger
    {
    public:
        MagmadarPanicCounterTrigger(PlayerbotAI* ai) : Trigger(ai, "magmadar panic counter", 1) {}
        bool IsActive() override;
    };

    class GeddonStartFightTrigger : public StartBossFightTrigger
    {
    public:
        GeddonStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start geddon fight", "geddon", 12056) {}
    };

    class GeddonEndFightTrigger : public EndBossFightTrigger
    {
    public:
        GeddonEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end geddon fight", "geddon", 12056) {}
    };

    class GeddonLivingBombTrigger : public Trigger
    {
    public:
        GeddonLivingBombTrigger(PlayerbotAI* ai) : Trigger(ai, "geddon living bomb", 1) {}
        bool IsActive() override;
    };

    class GeddonInfernoTrigger : public Trigger
    {
    public:
        GeddonInfernoTrigger(PlayerbotAI* ai) : Trigger(ai, "geddon inferno", 1) {}
        bool IsActive() override;
    };

    class GeddonIgniteManaTrigger : public Trigger
    {
    public:
        GeddonIgniteManaTrigger(PlayerbotAI* ai) : Trigger(ai, "geddon ignite mana", 1) {}
        bool IsActive() override;
    };

    class GeddonArmageddonTrigger : public Trigger
    {
    public:
        GeddonArmageddonTrigger(PlayerbotAI* ai) : Trigger(ai, "geddon armageddon", 1) {}
        bool IsActive() override;
    };

    class MajordomoSummonReadyTrigger : public Trigger
    {
    public:
        MajordomoSummonReadyTrigger(PlayerbotAI* ai) : Trigger(ai, "majordomo summon ready", 2) {}
        bool IsActive() override;
    };

    class RagnarosStartFightTrigger : public StartBossFightTrigger
    {
    public:
        RagnarosStartFightTrigger(PlayerbotAI* ai) : StartBossFightTrigger(ai, "start ragnaros fight", "ragnaros", 11502) {}
    };

    class RagnarosEndFightTrigger : public EndBossFightTrigger
    {
    public:
        RagnarosEndFightTrigger(PlayerbotAI* ai) : EndBossFightTrigger(ai, "end ragnaros fight", "ragnaros", 11502) {}
    };

    class RagnarosWrathSnapbackTrigger : public Trigger
    {
    public:
        RagnarosWrathSnapbackTrigger(PlayerbotAI* ai) : Trigger(ai, "ragnaros wrath snapback", 1) {}
        bool IsActive() override;
    };

    class RagnarosOffTankStaggerTrigger : public Trigger
    {
    public:
        RagnarosOffTankStaggerTrigger(PlayerbotAI* ai) : Trigger(ai, "ragnaros off tank stagger", 1) {}
        bool IsActive() override;
    };

    class RagnarosFlameSpreadTrigger : public Trigger
    {
    public:
        RagnarosFlameSpreadTrigger(PlayerbotAI* ai) : Trigger(ai, "ragnaros flame too close", 1) {}
        bool IsActive() override;
    };

    class RagnarosSonsOfFlameTrigger : public Trigger
    {
    public:
        RagnarosSonsOfFlameTrigger(PlayerbotAI* ai) : Trigger(ai, "ragnaros sons of flame", 1) {}
        bool IsActive() override;
    };

    class FireProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        FireProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "fire protection potion ready", 13457, 17543) {}
    };

    class NatureProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        NatureProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "nature protection potion ready", 13458, 17546) {}
        bool IsActive() override { return sPlayerbotAIConfig.endgameEconomyAndResistance && ItemBuffReadyTrigger::IsActive(); }
    };

    class FrostProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        FrostProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "frost protection potion ready", 13456, 17544) {}
        bool IsActive() override { return sPlayerbotAIConfig.endgameEconomyAndResistance && ItemBuffReadyTrigger::IsActive(); }
    };

    class ShadowProtectionPotionReadyTrigger : public ItemBuffReadyTrigger
    {
    public:
        ShadowProtectionPotionReadyTrigger(PlayerbotAI* ai) : ItemBuffReadyTrigger(ai, "shadow protection potion ready", 13459, 17548) {}
        bool IsActive() override { return sPlayerbotAIConfig.endgameEconomyAndResistance && ItemBuffReadyTrigger::IsActive(); }
    };

    class RaidResistanceGearReadyTrigger : public Trigger
    {
    public:
        RaidResistanceGearReadyTrigger(PlayerbotAI* ai) : Trigger(ai, "raid resistance gear ready", 5) {}

        bool IsActive() override
        {
            if (!sPlayerbotAIConfig.endgameEconomyAndResistance || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() ||
                !bot->IsAlive() || bot->IsInCombat() || bot->GetLevel() < 55)
                return false;

            if (ItemUsageValue::IsOnyxiaCloakRequired(bot))
            {
                Item* back = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_BACK);
                if ((!back || back->GetProto()->ItemId != 15138) && bot->HasItemCount(15138, 1))
                    return true;
            }

            SpellSchools const school = ItemUsageValue::GetActiveRaidResistanceSchool(bot);
            if (school == SPELL_SCHOOL_NORMAL)
            {
                if (!sPlayerbotAIConfig.classicRaidMechanics || (bot->GetMapId() != 531 && bot->GetMapId() != 533))
                    return false;

                SpellSchools const mapResSchool = (bot->GetMapId() == 531) ? SPELL_SCHOOL_NATURE : SPELL_SCHOOL_FROST;
                bool wearingResGear = false;
                for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
                {
                    Item* eq = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
                    if (!eq)
                        continue;
                    ItemResistanceValues const res = RandomItemMgr::GetItemResistances(
                        eq->GetProto(), eq->GetItemRandomPropertyId(), eq->GetEnchantmentId(PERM_ENCHANTMENT_SLOT));
                    if (RandomItemMgr::GetSchoolResistance(res, mapResSchool) > 0)
                    {
                        wearingResGear = true;
                        break;
                    }
                }
                if (!wearingResGear)
                    return false;

                auto checkNormalUpgrade = [&](Item* item) -> bool
                {
                    if (!item)
                        return false;
                    ItemPrototype const* proto = item->GetProto();
                    if (!proto || (proto->Class != ITEM_CLASS_ARMOR && proto->Class != ITEM_CLASS_WEAPON))
                        return false;
                    ItemQualifier qualifier(item);
                    return ItemUsageValue::QueryItemUsageForEquip(qualifier, bot) == ItemUsage::ITEM_USAGE_EQUIP;
                };

                for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
                {
                    if (checkNormalUpgrade(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot)))
                        return true;
                }
                for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
                {
                    Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
                    if (!bagItem || !bagItem->IsBag())
                        continue;
                    Bag* pBag = static_cast<Bag*>(bagItem);
                    for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
                    {
                        if (checkNormalUpgrade(pBag->GetItemByPos(slot)))
                            return true;
                    }
                }
                return false;
            }

            auto checkBagItem = [&](Item* item) -> bool
            {
                if (!item)
                    return false;
                ItemPrototype const* proto = item->GetProto();
                if (!proto || proto->Class != ITEM_CLASS_ARMOR)
                    return false;
                ItemResistanceValues const res = RandomItemMgr::GetItemResistances(
                    proto, item->GetItemRandomPropertyId(), item->GetEnchantmentId(PERM_ENCHANTMENT_SLOT));
                if (RandomItemMgr::GetSchoolResistance(res, school) < 5u)
                    return false;
                ItemQualifier qualifier(item);
                return ItemUsageValue::QueryItemUsageForEquip(qualifier, bot) == ItemUsage::ITEM_USAGE_EQUIP;
            };

            for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
            {
                if (checkBagItem(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot)))
                    return true;
            }

            for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
            {
                Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag);
                if (!bagItem || !bagItem->IsBag())
                    continue;
                Bag* pBag = static_cast<Bag*>(bagItem);
                for (uint32 slot = 0; slot < pBag->GetBagSize(); ++slot)
                {
                    if (checkBagItem(pBag->GetItemByPos(slot)))
                        return true;
                }
            }

            return false;
        }
    };

    class MCRuneInSightTrigger : public ValueTrigger
    {
    public:
        MCRuneInSightTrigger(PlayerbotAI* ai) : ValueTrigger(ai, "mc rune in sight", 1)
        {
            qualifier = "and::{"
                "or::{action possible::use id::17333,action possible::use id::22754},"
                "has object::go usable filter::go trapped filter::entry filter::{gos in sight,mc runes},"
                "not::has object::entry filter::{gos close,mc runes}"
                "}";
        }
    };

    class MCRuneCloseTrigger : public ValueTrigger
    {
    public:
        MCRuneCloseTrigger(PlayerbotAI* ai) : ValueTrigger(ai, "mc rune close", 1) { qualifier = "has object::go usable filter::entry filter::{gos close,mc runes}"; }
    };
}
