
#include "playerbot/playerbot.h"
#include "playerbot/PlayerbotFactory.h"
#include "playerbot/strategy/ItemVisitors.h"
#include "playerbot/strategy/actions/GenericActions.h"
#include "Entities/Bag.h"
#include "HunterActions.h"
#include <algorithm>

using namespace ai;

bool CastSerpentStingAction::isUseful()
{
    if (!CastRangedDebuffSpellAction::isUseful())
        return false;
    if (AI_VALUE2(uint8, "health", GetTargetName()) <= 50)
        return false;
    Unit* target = GetTarget();
    if (target && target->IsPlayer() && bot->HasSpell(3034) && AI_VALUE2(uint8, "mana", GetTargetName()) >= 10 &&
        !ai->HasStrategy("sting serpent", BotState::BOT_STATE_COMBAT))
        return false;
    return true;
}

bool CastViperStingAction::isUseful()
{
    Unit* target = GetTarget();
    if (!target)
        return false;
    if (!target->IsPlayer() && !ai->HasStrategy("sting viper", BotState::BOT_STATE_COMBAT))
        return false;
    return CastRangedDebuffSpellAction::isUseful() && AI_VALUE2(uint8, "mana", GetTargetName()) >= 10;
}

bool FeedPetAction::Execute(Event& event)
{
    Pet* pet = bot->GetPet();
    if (!pet || pet->getPetType() != HUNTER_PET || !pet->IsAlive() || pet->GetHappinessState() == HAPPY)
        return false;

    uint32 const maxHappiness = pet->GetMaxPower(POWER_HAPPINESS);
    uint32 const targetMax = maxHappiness ? maxHappiness : (HAPPINESS_LEVEL_SIZE * 3);

    if (sPlayerbotAIConfig.cheatFreeFoodAndWater && ai->HasCheat(BotCheatMask::item))
    {
        pet->SetPower(POWER_HAPPINESS, targetMax);
        return true;
    }

    if (bot->IsInCombat())
        return false;

    Item* bestFood = nullptr;
    uint32 bestScore = UINT32_MAX;

    auto considerItem = [&](Item* item)
    {
        if (!item)
            return;
        ItemPrototype const* proto = item->GetProto();
        if (!proto || !pet->HaveInDiet(proto))
            return;
        if (proto->Class != ITEM_CLASS_CONSUMABLE && proto->Class != ITEM_CLASS_TRADE_GOODS)
            return;
        if (proto->Bonding == BIND_QUEST_ITEM || proto->StartQuest > 0)
            return;
        uint32 const benefit = pet->GetCurrentFoodBenefitLevel(proto->ItemLevel);
        if (benefit == 0)
            return;

        uint32 score = proto->SellPrice;
        if (proto->Class == ITEM_CLASS_TRADE_GOODS)
            score += 50000u;
        if (proto->Quality > ITEM_QUALITY_NORMAL)
            score += 100000u;
        if (!bestFood || score < bestScore)
        {
            bestFood = item;
            bestScore = score;
        }
    };

    for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        considerItem(bot->GetItemByPos(INVENTORY_SLOT_BAG_0, slot));

    for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
    {
        if (Item* bagItem = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, bag))
        {
            if (bagItem->IsBag())
            {
                Bag* pBag = static_cast<Bag*>(bagItem);
                for (uint8 slot = 0; slot < pBag->GetBagSize(); ++slot)
                    considerItem(pBag->GetItemByPos(slot));
            }
        }
    }

    if (!bestFood)
        return false;

    uint32 const benefit = pet->GetCurrentFoodBenefitLevel(bestFood->GetProto()->ItemLevel);
    uint32 consumeCount = 1u;
    bot->DestroyItemCount(*bestFood, consumeCount, true);

    uint32 const curHap = pet->GetPower(POWER_HAPPINESS);
    uint32 const gain = std::max<uint32>(benefit * 1000u, HAPPINESS_LEVEL_SIZE);
    pet->SetPower(POWER_HAPPINESS, std::min<uint32>(targetMax, curHap + gain));
    SetDuration(3000);
    return true;
}

bool CastAutoShotAction::isUseful()
{
    if (ai->IsInVehicle() && !ai->IsInVehicle(false, false, true))
        return false;

    if (!ai->HasStrategy("ranged", BotState::BOT_STATE_COMBAT) || ai->IsJumping() || bot->IsFalling())
        return false;

    Unit const* target = GetTarget();
    return target && (!IsAutoShooting(target) || bot->IsMoving() || !bot->IsStopped());
}

bool CastAutoShotAction::IsAutoShooting(Unit const* target) const
{
    Spell const* spell = bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
    return target && spell && spell->m_spellInfo->Id == GetSpellID() &&
        spell->getState() != SPELL_STATE_FINISHED && spell->m_targets.getUnitTargetGuid() == target->GetObjectGuid();
}

bool HunterEquipAmmoAction::HasAmmoEquipped(Player* bot, Item const* weapon)
{
    const uint32 ammoId = bot->GetUInt32Value(PLAYER_AMMO_ID);
    ItemPrototype const* ammo = sObjectMgr.GetItemPrototype(ammoId);
    return ammo && FindAmmoVisitor(bot, weapon->GetProto()->SubClass).Accept(ammo) && bot->HasItemCount(ammoId, 1);
}

bool HunterEquipAmmoAction::Execute(Event& event)
{
    Item const* ranged = bot->GetWeaponForAttack(RANGED_ATTACK, true, false);
    if (!ranged)
        return false;

    const auto ammoItems = ai->InventoryParseItems("ammo", IterateItemsMask::ITERATE_ITEMS_IN_BAGS);
    FindAmmoVisitor ammoVisitor(bot, ranged->GetProto()->SubClass);
    ItemPrototype const* bestAmmo = nullptr;
    for (Item const* item : ammoItems)
    {
        ItemPrototype const* ammo = item->GetProto();
        if (ammo->InventoryType == INVTYPE_AMMO && ammoVisitor.Accept(ammo) && (!bestAmmo || ammo->ItemLevel > bestAmmo->ItemLevel))
            bestAmmo = ammo;
    }

    if (bestAmmo)
    {
        if (bestAmmo->ItemId == bot->GetUInt32Value(PLAYER_AMMO_ID))
            return false;

        bot->SetAmmo(bestAmmo->ItemId);
        return bot->GetUInt32Value(PLAYER_AMMO_ID) == bestAmmo->ItemId;
    }

    if (!sPlayerbotAIConfig.cheatFreeAmmo || !ai->HasCheat(BotCheatMask::item))
        return false;

    PlayerbotFactory(bot, bot->GetLevel(), 0).InitAmmo();
    return HasAmmoEquipped(bot, ranged);
}

bool CastAutoShotAction::Execute(Event& event)
{
    if (bot->IsMoving() || !bot->IsStopped())
    {
        ai->StopMoving();
    }

    if (IsAutoShooting(GetTarget()))
        return !bot->IsMoving() && bot->IsStopped();

    return CastSpellAction::Execute(event);
}

bool CastSteadyShotAction::Execute(Event& event)
{
    if (CastSpellAction::Execute(event))
    {
        const Item* equippedWeapon = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
        if (equippedWeapon)
        {
            SetDuration(GetDuration() + sPlayerbotAIConfig.globalCoolDown);
        }

        return true;
    }

    return false;
}
