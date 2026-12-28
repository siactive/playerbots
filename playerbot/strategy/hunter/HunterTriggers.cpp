
#include "playerbot/playerbot.h"
#include "HunterTriggers.h"
#include "HunterActions.h"

using namespace ai;

bool HunterNoAmmoTrigger::IsActive()
{
    Item const* ranged = bot->GetWeaponForAttack(RANGED_ATTACK, true, false);
    if (!ranged)
        return false;

    uint32 subclass = ranged->GetProto()->SubClass;
    if (subclass != ITEM_SUBCLASS_WEAPON_BOW && subclass != ITEM_SUBCLASS_WEAPON_GUN &&
        subclass != ITEM_SUBCLASS_WEAPON_CROSSBOW)
        return false;

    return !HunterEquipAmmoAction::HasAmmoEquipped(bot, ranged) &&
        (ai->HasCheat(BotCheatMask::item) || AI_VALUE2(uint32, "item count", "ammo") > 0);
}

bool HunterNoStingsActiveTrigger::IsActive()
{
	Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return target && AI_VALUE2(uint8, "health", "current target") > 40 &&
        !ai->HasAura("serpent sting", target) &&
        !ai->HasAura("scorpid sting", target) &&
        !ai->HasAura("viper sting", target);
}

bool HuntersPetDeadTrigger::IsActive()
{
    return !bot->IsTaxiFlying() && AI_VALUE(bool, "pet dead") && !AI_VALUE2(bool, "mounted", "self target");
}

bool HuntersPetLowHealthTrigger::IsActive()
{
    Unit* pet = ai->GetUnit(AI_VALUE(ObjectGuid, "pet target"));
    return pet && AI_VALUE2(uint8, "health", "pet target") < 40 &&
        !AI_VALUE2(bool, "dead", "pet target") && !AI_VALUE2(bool, "mounted", "self target");
}

bool HunterPetNotHappy::IsActive()
{
    return !AI_VALUE(bool, "pet happy") && !AI_VALUE2(bool, "mounted", "self target");
}

bool ViperStingOnAttackerTrigger::IsActive()
{
    if (!ai->HasStrategy("aoe", BotState::BOT_STATE_COMBAT))
        return false;
    Unit* target = GetTarget();
    if (target)
    {
#ifdef MANGOSBOT_ZERO
        if (!target->IsPlayer() && !ai->HasStrategy("sting viper", BotState::BOT_STATE_COMBAT))
            return false;
        if (!bot->HasSpell(3034))
            return false;
#endif
        const bool noStings = !ai->HasAura("serpent sting", target) &&
                              !ai->HasAura("scorpid sting", target) &&
                              !ai->HasAura("viper sting", target);
        if (noStings)
        {
            if (target->GetPower(POWER_MANA) >= 10)
            {
                return DebuffOnAttackerTrigger::IsActive();
            }
        }
    }

    return false;
}

bool SerpentStingOnAttackerTrigger::IsActive()
{
    if (!ai->HasStrategy("aoe", BotState::BOT_STATE_COMBAT))
        return false;
    Unit* target = GetTarget();
    if (target)
    {
        const bool noStings = !ai->HasAura("serpent sting", target) &&
                              !ai->HasAura("scorpid sting", target) &&
                              !ai->HasAura("viper sting", target);
        if (noStings)
        {
#ifdef MANGOSBOT_ZERO
            if (!target->IsPlayer() || !bot->HasSpell(3034) || target->GetPower(POWER_MANA) < 10 || ai->HasStrategy("sting serpent", BotState::BOT_STATE_COMBAT))
#else
            if (target->GetPower(POWER_MANA) < 10 || ai->HasStrategy("sting serpent", BotState::BOT_STATE_COMBAT))
#endif
            {
                return DebuffOnAttackerTrigger::IsActive();
            }
        }
    }

    return false;
}

bool HunterHasDismissedPetTrigger::IsActive()
{
    if (bot->IsTaxiFlying() || AI_VALUE2(bool, "mounted", "self target"))
        return false;

    if (bot->GetPet() || bot->GetPetGuid())
        return false;

    if (!bot->HasSpell(883))
        return false;

    if (ai::IsInParallelBotSense())
        throw ai::SenseDeferredException{};

    auto result = CharacterDatabase.PQuery("SELECT id FROM character_pet WHERE owner = '%u' AND (slot = 0 OR slot > 2) AND curhealth > 0", bot->GetGUIDLow());
    if (!result)
        return false;

    return ai->CanCastSpell("call pet", bot, 0);
}

bool HunterNoPet::IsActive()
{
    // Never attempt to tame a new pet while in combat, grouped, or inside dungeons/raids/BGs
    if (bot->IsInCombat() || bot->GetGroup() || bot->InBattleGround())
        return false;
    if (bot->GetMap() && (bot->GetMap()->IsDungeon() || bot->GetMap()->IsRaid()))
        return false;

    if (bot->IsTaxiFlying() || AI_VALUE2(bool, "mounted", "self target"))
        return false;

    if (bot->GetPet() || bot->GetPetGuid())
        return false;

    if (ai::IsInParallelBotSense())
        throw ai::SenseDeferredException{};

    auto result = CharacterDatabase.PQuery("SELECT id FROM character_pet WHERE owner = '%u' AND (slot = 0 OR slot > 2)", bot->GetGUIDLow());
    if (result)
        return false;

    return ai->CanCastSpell("tame beast", bot, 0);
}
