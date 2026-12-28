#include "playerbot/playerbot.h"
#include "WorldBossTriggers.h"
#include "playerbot/strategy/generic/WorldBossStrategies.h"
#include "playerbot/ServerFacade.h"

using namespace ai;

bool KazzakMarkCurseTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    bool canDecurse = false;
    if (bot->getClass() == CLASS_MAGE)
        canDecurse = bot->HasSpell(WorldBoss::SPELL_REMOVE_LESSER_CURSE) && bot->IsSpellReady(WorldBoss::SPELL_REMOVE_LESSER_CURSE);
    else if (bot->getClass() == CLASS_DRUID)
        canDecurse = bot->HasSpell(WorldBoss::SPELL_REMOVE_CURSE) && bot->IsSpellReady(WorldBoss::SPELL_REMOVE_CURSE);

    if (!canDecurse)
        return false;

    Creature* boss = WorldBoss::FindWorldBossInCombat(ai, WorldBoss::NPC_LORD_KAZZAK, 80.0f);
    if (!boss)
        return false;

    if (bot->HasAura(WorldBoss::SPELL_MARK_OF_KAZZAK))
        return true;

    if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
                continue;

            if (member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;

            if (member->HasAura(WorldBoss::SPELL_MARK_OF_KAZZAK) && bot->IsWithinDistInMap(member, 40.0f))
                return true;
        }
    }

    return false;
}

bool KazzakTwistedReflectionTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    bool canDispel = false;
    if (bot->getClass() == CLASS_PRIEST)
    {
        canDispel = (bot->HasSpell(WorldBoss::SPELL_DISPEL_MAGIC_R2) && bot->IsSpellReady(WorldBoss::SPELL_DISPEL_MAGIC_R2)) ||
                    (bot->HasSpell(WorldBoss::SPELL_DISPEL_MAGIC_R1) && bot->IsSpellReady(WorldBoss::SPELL_DISPEL_MAGIC_R1));
    }
    else if (bot->getClass() == CLASS_PALADIN)
    {
        canDispel = bot->HasSpell(WorldBoss::SPELL_CLEANSE) && bot->IsSpellReady(WorldBoss::SPELL_CLEANSE);
    }

    if (!canDispel)
        return false;

    Creature* boss = WorldBoss::FindWorldBossInCombat(ai, WorldBoss::NPC_LORD_KAZZAK, 80.0f);
    if (!boss)
        return false;

    if (bot->HasAura(WorldBoss::SPELL_TWISTED_REFLECTION))
        return true;

    if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
                continue;

            if (member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;

            if (member->HasAura(WorldBoss::SPELL_TWISTED_REFLECTION) && bot->IsWithinDistInMap(member, 40.0f))
                return true;
        }
    }

    return false;
}

bool KazzakPetRecallTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    Pet* pet = bot->GetPet();
    if (!pet || !pet->IsInWorld() || !sServerFacade.IsAlive(pet))
        return false;

    Creature* boss = WorldBoss::FindWorldBossInCombat(ai, WorldBoss::NPC_LORD_KAZZAK, 80.0f);
    if (!boss)
        return false;

    float const hpPct = pet->GetHealthPercent();
    if (hpPct < 20.0f)
        return true;

    if (hpPct < 40.0f)
    {
        bool const isPassive = pet->AI() && pet->AI()->HasReactState(REACT_PASSIVE);
        bool const isIdle = pet->GetVictim() == nullptr;
        bool const isNearOwner = bot->IsWithinDistInMap(pet, 12.0f);
        return !isPassive || !isIdle || !isNearOwner;
    }

    return false;
}

bool AzuregosReflectTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    if (ai->IsTank(bot))
        return false;

    Creature* boss = WorldBoss::FindWorldBossInCombat(ai, WorldBoss::NPC_AZUREGOS, 80.0f);
    if (!boss || !boss->HasAura(WorldBoss::SPELL_AZUREGOS_REFLECT))
        return false;

    if (WorldBoss::IsCastingHarmfulMagicSpell(bot))
        return true;

    if (WorldBoss::IsEquippedWand(bot) &&
        !bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL) &&
        !bot->GetCurrentSpell(CURRENT_GENERIC_SPELL) &&
        !bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
    {
        return true;
    }

    return false;
}

bool AzuregosVacuumReengageTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    if (!ai->IsTank(bot))
        return false;

    Creature* boss = WorldBoss::FindWorldBossInCombat(ai, WorldBoss::NPC_AZUREGOS, 90.0f);
    if (!boss)
        return false;

    if (bot->GetDistance(boss) > 10.0f || !boss->CanReachWithMeleeAttack(bot))
        return true;

    Unit* victim = boss->GetVictim();
    if (victim != bot)
    {
        if (WorldBoss::IsPrimaryWorldBossTank(ai, bot))
            return true;

        bool victimTankHolding = false;
        if (victim && victim->IsPlayer())
        {
            Player* victimPlayer = static_cast<Player*>(victim);
            victimTankHolding = sServerFacade.IsAlive(victimPlayer) &&
                                PlayerbotAI::IsTank(victimPlayer) &&
                                boss->CanReachWithMeleeAttack(victimPlayer);
        }

        if (!victimTankHolding)
            return true;
    }

    return false;
}

bool EmeraldDragonTailSweepTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    if (ai->IsTank(bot))
        return false;

    Creature* boss = WorldBoss::FindEmeraldDragonInCombat(ai, 60.0f);
    if (!boss || boss->GetVictim() == bot)
        return false;

    float const dist2d = sServerFacade.GetDistance2d(bot, boss);
    if (dist2d > 32.0f)
        return false;

    float const x = bot->GetPositionX();
    float const y = bot->GetPositionY();
    return WorldBoss::IsInEmeraldDragonTailCone(boss, x, y) ||
           WorldBoss::IsInEmeraldDragonBreathCone(boss, x, y);
}
