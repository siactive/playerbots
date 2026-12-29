
#include "playerbot/playerbot.h"
#include "RepairAllAction.h"

#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/values/MaintenanceValues.h"

using namespace ai;

bool RepairAllAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    std::list<ObjectGuid> npcs = AI_VALUE(std::list<ObjectGuid>, "nearest npcs");
    for (std::list<ObjectGuid>::iterator i = npcs.begin(); i != npcs.end(); i++)
    {
        Creature *unit = bot->GetNPCIfCanInteractWith(*i, UNIT_NPC_FLAG_REPAIR);
        if (!unit)
            continue;

#ifdef MANGOS
        if(bot->hasUnitState(UNIT_STAT_DIED))
#endif
#ifdef CMANGOS
        if (bot->hasUnitState(UNIT_STAT_FEIGN_DEATH))
#endif
            bot->RemoveSpellsCausingAura(SPELL_AURA_FEIGN_DEATH);

        sServerFacade.SetFacingTo(bot, unit);
        float discountMod = bot->GetReputationPriceDiscount(unit);

        uint8 equipDurBefore = AI_VALUE(uint8, "durability");
        float durability = AI_VALUE(uint8, "durability inventory");

        uint32 botMoney = bot->GetMoney();
        if (ai->HasCheat(BotCheatMask::gold))
        {
            bot->SetMoney(10000000);
        }

        //Repair weapons first.
        uint32 totalCost = bot->DurabilityRepair((INVENTORY_SLOT_BAG_0 << 8) | EQUIPMENT_SLOT_MAINHAND, true, discountMod
#ifndef MANGOSBOT_ZERO
            , false
#endif
        );

        totalCost += bot->DurabilityRepair((INVENTORY_SLOT_BAG_0 << 8) | EQUIPMENT_SLOT_RANGED, true, discountMod
#ifndef MANGOSBOT_ZERO
            , false
#endif
        );

        totalCost += bot->DurabilityRepair((INVENTORY_SLOT_BAG_0 << 8) | EQUIPMENT_SLOT_OFFHAND, true, discountMod
#ifndef MANGOSBOT_ZERO
            , false
#endif
        );

        totalCost += bot->DurabilityRepairAll(true, discountMod
#ifndef MANGOSBOT_ZERO
            , false
#endif
        );

        if (ai->HasCheat(BotCheatMask::gold))
        {
            bot->SetMoney(botMoney);
        }

        //Totalcost is bugged in core. For now we use this work-around.
        totalCost = botMoney - bot->GetMoney();

        bool emergencyWeaponRepaired = false;
        if (!ai->HasRealPlayerMaster() && !ai->HasCheat(BotCheatMask::gold) && CanRepairValue::HasBrokenEquippedWeapon(bot))
        {
            // Broke autonomous bot at a real Repair NPC whose remaining copper still could not cover its
            // 0-durability weapon: drain remaining copper (0 free gold added) and restore broken equipped weapons.
            uint32 const remainingCopper = bot->GetMoney();
            if (remainingCopper > 0)
            {
                bot->SetMoney(0);
                totalCost += remainingCopper;
            }

            static constexpr uint8 kWeaponSlots[] = { EQUIPMENT_SLOT_MAINHAND, EQUIPMENT_SLOT_RANGED, EQUIPMENT_SLOT_OFFHAND };
            for (uint8 slot : kWeaponSlots)
            {
                Item* wItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
                if (!wItem)
                    continue;

                if (wItem->GetUInt32Value(ITEM_FIELD_MAXDURABILITY) > 0 && wItem->GetUInt32Value(ITEM_FIELD_DURABILITY) == 0)
                {
                    bot->DurabilityRepair((INVENTORY_SLOT_BAG_0 << 8) | slot, false, 1.0f
#ifndef MANGOSBOT_ZERO
                        , false
#endif
                    );
                    emergencyWeaponRepaired = true;
                }
            }
        }

        if (totalCost > 0 || emergencyWeaponRepaired)
        {
            std::ostringstream out;
            out << "Repair: " << chat->formatMoney(totalCost) << " (" << unit->GetName() << ")";
            ai->TellPlayerNoFacing(requester, out.str(),PlayerbotSecurityLevel::PLAYERBOT_SECURITY_ALLOW_ALL, false);
            if (sPlayerbotAIConfig.globalSoundEffects)      
                bot->PlayDistanceSound(7994);

            sPlayerbotAIConfig.logEvent(ai, "RepairAllAction", std::to_string(durability), std::to_string(totalCost));

            ai->DoSpecificAction("equip upgrades", event, true);
        }

        SET_AI_VALUE(uint32, "death count", 0);
        RESET_AI_VALUE(uint8, "durability");
        RESET_AI_VALUE(uint8, "lowest durability");
        RESET_AI_VALUE(uint8, "durability inventory");

        return totalCost > 0 || emergencyWeaponRepaired ||
            (durability < 100 && AI_VALUE(uint8, "durability inventory") > durability) ||
            (equipDurBefore < 100 && AI_VALUE(uint8, "durability") > equipDurBefore);
    }

    ai->TellPlayerNoFacing(requester, "Cannot find any npc to repair at");
    return false;
}
