#include "playerbot/playerbot.h"
#include "RuinsOfAhnqirajDungeonTriggers.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Spells/SpellAuras.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

#include <cmath>

using namespace ai;

namespace
{
    constexpr uint32 AQ20_TRIG_ENC_NOT_STARTED = 0;
    constexpr uint32 AQ20_TRIG_ENC_IN_PROGRESS = 1;
    constexpr uint32 AQ20_TRIG_ENC_FAIL        = 2;
    constexpr uint32 AQ20_TRIG_ENC_DONE        = 3;

    inline bool PassesAq20FastGuard(PlayerbotAI* ai, Player* bot, bool requireAlive = true)
    {
        if (!sPlayerbotAIConfig.classicRaidMechanics || !ai || !bot ||
            !bot->IsInWorld() || bot->IsBeingTeleported() ||
            bot->GetMapId() != RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ)
        {
            return false;
        }

        if (requireAlive && !sServerFacade.IsAlive(bot))
            return false;

        return true;
    }

    bool HasReadyTauntOrSnap(Player* bot)
    {
        if (!bot)
            return false;

        switch (bot->getClass())
        {
            case CLASS_WARRIOR:
                return (bot->HasSpell(355) && bot->IsSpellReady(355)) ||
                       (bot->HasSpell(694) && bot->IsSpellReady(694)) ||
                       (bot->HasSpell(1161) && bot->IsSpellReady(1161));
            case CLASS_DRUID:
                return (bot->HasSpell(6795) && bot->IsSpellReady(6795)) ||
                       (bot->HasSpell(5209) && bot->IsSpellReady(5209));
            case CLASS_PALADIN:
                return (bot->HasSpell(20271) && bot->IsSpellReady(20271)) ||
                       (bot->HasSpell(853) && bot->IsSpellReady(853));
            default:
                return false;
        }
    }

    bool HasWallBehindTank(Player* bot, Unit* boss)
    {
        if (!bot || !boss)
            return false;

        float const angleAway = std::atan2(bot->GetPositionY() - boss->GetPositionY(),
                                           bot->GetPositionX() - boss->GetPositionX());
        float const checkX = bot->GetPositionX() + std::cos(angleAway) * 6.0f;
        float const checkY = bot->GetPositionY() + std::sin(angleAway) * 6.0f;
        float const checkZ = bot->GetPositionZ() + 1.5f;

        return !bot->IsWithinLOS(checkX, checkY, checkZ);
    }

    bool CanCastAnyOssirianWeaknessSpell(PlayerbotAI* ai, Player* bot, Creature* boss, uint32 weaknessMask)
    {
        if (!ai || !bot || !boss || !weaknessMask)
            return false;

        auto trySpell = [&](char const* spellName) -> bool
        {
            return ai->HasSpell(spellName) && ai->CanCastSpell(spellName, boss, 0, nullptr, true);
        };

        if (weaknessMask & SPELL_SCHOOL_MASK_FIRE)
        {
            if (trySpell("fire blast") || trySpell("scorch") || trySpell("fireball") ||
                trySpell("searing pain") || trySpell("immolate") || trySpell("flame shock"))
                return true;
        }
        if (weaknessMask & SPELL_SCHOOL_MASK_FROST)
        {
            if (trySpell("frostbolt") || trySpell("cone of cold") || trySpell("frost shock"))
                return true;
        }
        if (weaknessMask & SPELL_SCHOOL_MASK_NATURE)
        {
            if (trySpell("chain lightning") || trySpell("lightning bolt") || trySpell("earth shock") ||
                trySpell("wrath") || trySpell("insect swarm") || trySpell("moonfire"))
                return true;
        }
        if (weaknessMask & SPELL_SCHOOL_MASK_ARCANE)
        {
            if (trySpell("arcane missiles") || trySpell("starfire") || trySpell("moonfire"))
                return true;
        }
        if (weaknessMask & SPELL_SCHOOL_MASK_SHADOW)
        {
            if (trySpell("mind blast") || trySpell("mind flay") || trySpell("shadow word: pain") ||
                trySpell("shadow bolt") || trySpell("corruption"))
                return true;
        }

        return false;
    }
}

bool RuinsOfAhnqirajEnterDungeonTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics)
        return false;

    return EnterDungeonTrigger::IsActive();
}

bool RuinsOfAhnqirajLeaveDungeonTrigger::IsActive()
{
    if (!ai->HasStrategy("ruins of ahnqiraj", BotState::BOT_STATE_COMBAT))
        return false;

    return LeaveDungeonTrigger::IsActive();
}

// --- Trash & Event Triggers ---

bool Aq20AndorovStartTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || bot->IsInCombat())
        return false;

    if (bot->GetGroup() && !ai->IsGroupLeader())
        return false;

    Map* map = bot->GetMap();
    InstanceData const* inst = map ? map->GetInstanceData() : nullptr;
    if (!inst)
        return false;

    if (inst->GetData(RuinsOfAhnqiraj::TYPE_KURINNAXX) != AQ20_TRIG_ENC_DONE)
        return false;

    uint32 const rajaxxState = inst->GetData(RuinsOfAhnqiraj::TYPE_RAJAXX);
    if (rajaxxState != AQ20_TRIG_ENC_NOT_STARTED && rajaxxState != AQ20_TRIG_ENC_FAIL)
        return false;

    std::list<Creature*> andorovs = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_GENERAL_ANDOROV, 55.0f);
    for (Creature* c : andorovs)
    {
        if (!sServerFacade.IsHostileTo(bot, c) && c->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP))
            return true;
    }

    return false;
}

bool Aq20AnubisathExplodeTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    std::list<Creature*> guardians = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_ANUBISATH_GUARDIAN, 25.0f);
    for (Creature* g : guardians)
    {
        if (!g->IsInCombat())
            continue;

        bool const nearExplode = g->GetHealthPercent() <= 12.0f || g->HasAura(RuinsOfAhnqiraj::SPELL_EXPLODE);
        if (nearExplode && sServerFacade.GetDistance2d(bot, g) < 22.0f)
            return true;
    }

    return false;
}

bool Aq20AnubisathPlagueTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    if (!bot->HasAura(RuinsOfAhnqiraj::SPELL_PLAGUE))
        return false;

    Group const* group = bot->GetGroup();
    if (!group)
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
            continue;
        if (member->GetMapId() != bot->GetMapId() || member->GetInstanceId() != bot->GetInstanceId())
            continue;
        if (!sServerFacade.IsAlive(member))
            continue;

        if (sServerFacade.GetDistance2d(bot, member) < 11.5f)
            return true;
    }

    return false;
}

bool Aq20AnubisathMeteorTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || ai->IsTank(bot))
        return false;

    if (bot->HasAura(RuinsOfAhnqiraj::SPELL_PLAGUE))
        return false;

    Creature* guardian = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_ANUBISATH_GUARDIAN, 60.0f);
    if (!guardian || !guardian->IsInCombat())
        return false;

    if (guardian->GetHealthPercent() <= 12.0f || guardian->HasAura(RuinsOfAhnqiraj::SPELL_EXPLODE))
        return false;

    // Do not stack if any group member has Plague (22997)
    if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || !member->IsInWorld() || member->IsBeingTeleported())
                continue;
            if (member->GetMapId() != bot->GetMapId() || member->GetInstanceId() != bot->GetInstanceId())
                continue;
            if (sServerFacade.IsAlive(member) && member->HasAura(RuinsOfAhnqiraj::SPELL_PLAGUE))
                return false;
        }
    }

    return sServerFacade.GetDistance2d(bot, guardian) > 9.5f;
}

// --- Kurinnaxx (15348) ---

bool KurinnaxxStartFightTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot, false))
        return false;

    return StartBossFightTrigger::IsActive();
}

bool KurinnaxxSandTrapTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    std::list<GameObject*> traps = RuinsOfAhnqiraj::FindAq20GameObjects(bot, RuinsOfAhnqiraj::GO_SAND_TRAP, 18.0f);
    for (GameObject* trap : traps)
    {
        if (sServerFacade.GetDistance2d(bot, trap) <= 16.5f)
            return true;
    }

    return false;
}

bool KurinnaxxTankSwapTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || !ai->IsTank(bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_KURINNAXX, 70.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    Unit* victim = boss->GetVictim();
    if (!victim || victim == bot)
        return false;

    if (RuinsOfAhnqiraj::GetAuraStacksSafe(victim, RuinsOfAhnqiraj::SPELL_MORTAL_WOUND) >= 3 &&
        RuinsOfAhnqiraj::GetAuraStacksSafe(bot, RuinsOfAhnqiraj::SPELL_MORTAL_WOUND) < 2)
    {
        return HasReadyTauntOrSnap(bot) || AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid();
    }

    return false;
}

bool KurinnaxxFlankPositionTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_KURINNAXX, 60.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    if (boss->GetVictim() == bot)
        return false;

    return RuinsOfAhnqiraj::IsInFrontCone(boss, bot->GetPositionX(), bot->GetPositionY(), 18.0f, 1.15f);
}

// --- General Rajaxx (15341) ---

bool RajaxxStartFightTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot, false))
        return false;

    if (ai->HasStrategy("rajaxx", BotState::BOT_STATE_COMBAT))
        return false;

    std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& guid : attackers)
    {
        Unit* u = ai->GetUnit(guid);
        if (u && RuinsOfAhnqiraj::IsRajaxxWaveNpcEntry(u->GetEntry()))
            return true;
    }

    Map* map = bot->GetMap();
    InstanceData const* inst = map ? map->GetInstanceData() : nullptr;
    if (inst && inst->GetData(RuinsOfAhnqiraj::TYPE_RAJAXX) == AQ20_TRIG_ENC_IN_PROGRESS)
        return true;

    return false;
}

bool RajaxxEndFightTrigger::IsActive()
{
    if (!ai || !ai->HasStrategy("rajaxx", BotState::BOT_STATE_COMBAT))
        return false;

    if (bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ)
    {
        Map* map = bot->GetMap();
        InstanceData const* inst = map ? map->GetInstanceData() : nullptr;
        if (inst && inst->GetData(RuinsOfAhnqiraj::TYPE_RAJAXX) == AQ20_TRIG_ENC_IN_PROGRESS)
            return false;
    }

    return !ai->IsStateActive(BotState::BOT_STATE_COMBAT);
}

bool RajaxxHealAndorovTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || !ai->IsHeal(bot))
        return false;

    std::list<Creature*> andorovs = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_GENERAL_ANDOROV, 50.0f);
    for (Creature* andorov : andorovs)
    {
        if (!sServerFacade.IsHostileTo(bot, andorov) && andorov->GetHealthPercent() < 85.0f)
            return true;
    }

    return false;
}

bool RajaxxTargetPriorityTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || ai->IsHeal(bot))
        return false;

    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (cur && cur->HasAura(RuinsOfAhnqiraj::SPELL_SHIELD_OF_RAJAXX))
        return true;

    bool hasValidOfficer = false;
    bool hasRajaxx = false;

    std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& guid : attackers)
    {
        Unit* u = ai->GetUnit(guid);
        if (!u || !sServerFacade.IsAlive(u) || u->HasAura(RuinsOfAhnqiraj::SPELL_SHIELD_OF_RAJAXX))
            continue;

        if (RuinsOfAhnqiraj::IsRajaxxOfficerEntry(u->GetEntry()))
            hasValidOfficer = true;
        else if (u->GetEntry() == RuinsOfAhnqiraj::NPC_RAJAXX)
            hasRajaxx = true;
    }

    if (hasValidOfficer && (!cur || !sServerFacade.IsAlive(cur) || !RuinsOfAhnqiraj::IsRajaxxOfficerEntry(cur->GetEntry())))
        return true;

    if (!hasValidOfficer && hasRajaxx && (!cur || !sServerFacade.IsAlive(cur) || cur->GetEntry() != RuinsOfAhnqiraj::NPC_RAJAXX))
        return true;

    return false;
}

bool RajaxxPurgeEnlargeTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    bool const canPurge = (bot->getClass() == CLASS_SHAMAN && ai->HasSpell("purge") && ai->CanCastSpell("purge", bot, 0, nullptr, true)) ||
                          (bot->getClass() == CLASS_PRIEST && ai->HasSpell("dispel magic") && ai->CanCastSpell("dispel magic", bot, 0, nullptr, true));
    if (!canPurge)
        return false;

    std::list<Creature*> zerrans = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_COLONEL_ZERRAN, 40.0f);
    for (Creature* z : zerrans)
    {
        if (z->HasAura(RuinsOfAhnqiraj::SPELL_ENLARGE))
            return true;
    }

    std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& guid : attackers)
    {
        Unit* u = ai->GetUnit(guid);
        if (u && sServerFacade.IsAlive(u) && u->HasAura(RuinsOfAhnqiraj::SPELL_ENLARGE) && bot->IsWithinDistInMap(u, 38.0f))
            return true;
    }

    return false;
}

bool RajaxxDodgeLightningCloudTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    std::list<DynamicObject*> clouds = RuinsOfAhnqiraj::FindAq20DynamicObjects(bot, RuinsOfAhnqiraj::SPELL_LIGHTNING_CLOUD, 16.0f);
    for (DynamicObject* cloud : clouds)
    {
        float const radius = std::max(8.0f, cloud->GetRadius() + 2.5f);
        if (sServerFacade.GetDistance2d(bot, cloud) <= radius)
            return true;
    }

    return bot->HasAura(RuinsOfAhnqiraj::SPELL_LIGHTNING_CLOUD);
}

bool RajaxxWallTankTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || !ai->IsTank(bot))
        return false;

    Creature* rajaxx = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_RAJAXX, 80.0f);
    if (!rajaxx || !rajaxx->IsInCombat())
        return false;

    if (rajaxx->GetVictim() == bot)
    {
        if (!rajaxx->CanReachWithMeleeAttack(bot) || sServerFacade.GetDistance2d(bot, rajaxx) > 8.5f)
            return true;

        if (!HasWallBehindTank(bot, rajaxx))
            return true;
    }
    else if (RuinsOfAhnqiraj::IsPrimaryAq20Tank(ai, bot, rajaxx))
    {
        return true;
    }

    return false;
}

// --- Moam (15340) ---

bool MoamStartFightTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot, false))
        return false;

    return StartBossFightTrigger::IsActive();
}

bool MoamManaDrainTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    bool hasDrain = false;
    if (bot->getClass() == CLASS_PRIEST)
        hasDrain = ai->HasSpell("mana burn") && bot->IsSpellReady(8129);
    else if (bot->getClass() == CLASS_WARLOCK)
        hasDrain = ai->HasSpell("drain mana") && !bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    else if (bot->getClass() == CLASS_HUNTER)
        hasDrain = ai->HasSpell("viper sting") && bot->IsSpellReady(3034);

    if (!hasDrain)
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_MOAM, 60.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    if (boss->GetMaxPower(POWER_MANA) == 0 || boss->GetPower(POWER_MANA) < 600)
        return false;

    if (bot->getClass() == CLASS_HUNTER && boss->HasAura(3034))
        return false;

    return true;
}

bool MoamManaFiendsTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || ai->IsHeal(bot))
        return false;

    std::list<Creature*> fiends = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_MANA_FIEND, 75.0f);
    if (fiends.empty())
        return false;

    uint32 unbanishedCount = 0;
    for (Creature* f : fiends)
    {
        if (!RuinsOfAhnqiraj::IsUnitBanished(f))
            ++unbanishedCount;
    }

    if (unbanishedCount == 0)
        return false;

    if (bot->getClass() == CLASS_WARLOCK && unbanishedCount >= 2 && ai->HasSpell("banish"))
        return true;

    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (!cur || cur->GetEntry() != RuinsOfAhnqiraj::NPC_MANA_FIEND || !sServerFacade.IsAlive(cur) || RuinsOfAhnqiraj::IsUnitBanished(cur))
        return true;

    return false;
}

// --- Buru the Gorger (15370) ---

bool BuruStartFightTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot, false))
        return false;

    return StartBossFightTrigger::IsActive();
}

bool BuruFixateKiteTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_BURU, 100.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    if (boss->GetHealthPercent() < 20.0f || boss->HasAura(RuinsOfAhnqiraj::SPELL_BURU_TRANSFORM))
        return false;

    return boss->GetVictim() == bot;
}

bool BuruTargetPriorityTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || ai->IsHeal(bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_BURU, 100.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    // Fixated bot kites instead of target-switching
    if (boss->GetVictim() == bot && boss->GetHealthPercent() >= 20.0f && !boss->HasAura(RuinsOfAhnqiraj::SPELL_BURU_TRANSFORM))
        return false;

    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));

    std::list<Creature*> hatchlings = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_BURU_HATCHLING, 70.0f);
    if (!hatchlings.empty())
    {
        if (!cur || cur->GetEntry() != RuinsOfAhnqiraj::NPC_BURU_HATCHLING || !sServerFacade.IsAlive(cur))
            return true;
        return false;
    }

    bool const phase1 = boss->GetHealthPercent() >= 20.0f && !boss->HasAura(RuinsOfAhnqiraj::SPELL_BURU_TRANSFORM);
    if (phase1)
    {
        auto isDisallowedPhase1Target = [&](Unit const* u) -> bool
        {
            if (!u)
                return false;
            if (u->GetEntry() == RuinsOfAhnqiraj::NPC_BURU)
                return true;
            if (u->GetEntry() == RuinsOfAhnqiraj::NPC_BURU_EGG)
                return u->GetHealthPercent() <= 10.0f && boss->GetDistance(u) > 12.0f;
            return false;
        };

        if (isDisallowedPhase1Target(bot->GetVictim()))
            return true;

        if (Pet* pet = bot->GetPet())
        {
            if (pet->IsInWorld() && sServerFacade.IsAlive(pet) && isDisallowedPhase1Target(pet->GetVictim()))
                return true;
        }

        std::list<Creature*> eggs = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_BURU_EGG, 80.0f);
        if (!eggs.empty())
        {
            bool hasActionableEgg = false;
            for (Creature* egg : eggs)
            {
                if (egg->GetHealthPercent() > 10.0f || boss->GetDistance(egg) <= 12.0f)
                {
                    hasActionableEgg = true;
                    break;
                }
            }

            if (hasActionableEgg && (!cur || cur->GetEntry() != RuinsOfAhnqiraj::NPC_BURU_EGG ||
                !sServerFacade.IsAlive(cur) || isDisallowedPhase1Target(cur)))
            {
                return true;
            }
        }
        return false;
    }

    if (!cur || cur->GetEntry() != RuinsOfAhnqiraj::NPC_BURU || !sServerFacade.IsAlive(cur))
        return true;

    return false;
}

bool BuruCreepingPlagueSpreadTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    if (!ai->IsRanged(bot) && !ai->IsHeal(bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_BURU, 60.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    if (boss->GetHealthPercent() >= 20.0f && !boss->HasAura(RuinsOfAhnqiraj::SPELL_BURU_TRANSFORM))
        return false;

    if (boss->GetVictim() == bot)
        return false;

    return sServerFacade.GetDistance2d(bot, boss) < 12.0f &&
           (bot->HasAura(RuinsOfAhnqiraj::SPELL_CREEPING_PLAGUE) || boss->HasAura(RuinsOfAhnqiraj::SPELL_BURU_TRANSFORM));
}

// --- Ayamiss the Hunter (15369) ---

bool AyamissStartFightTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot, false))
        return false;

    return StartBossFightTrigger::IsActive();
}

bool AyamissLarvaFocusTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || ai->IsHeal(bot))
        return false;

    std::list<Creature*> larvae = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_LARVA, 100.0f);
    if (!larvae.empty())
    {
        Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (!cur || cur->GetEntry() != RuinsOfAhnqiraj::NPC_LARVA || !sServerFacade.IsAlive(cur))
            return true;
    }

    return false;
}

bool AyamissNrTankSoakTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || !ai->IsTank(bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_AYAMISS, 90.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    if (boss->GetHealthPercent() <= 70.0f && !boss->HasAuraType(SPELL_AURA_HOVER) && boss->GetPositionZ() <= 35.0f)
        return false;

    if (!RuinsOfAhnqiraj::IsPrimaryAq20Tank(ai, bot, boss))
        return false;

    if (sServerFacade.GetDistance2d(bot, boss) > 28.0f ||
        AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid() ||
        boss->GetVictim() != bot)
    {
        return true;
    }

    static char const* const kTankThreatSpells[] = {
        "faerie fire (feral)", "moonfire", "judgement", "exorcism"
    };
    for (char const* spellName : kTankThreatSpells)
    {
        if (ai->HasSpell(spellName) && ai->CanCastSpell(spellName, boss, 0))
            return true;
    }

    if (!bot->GetCurrentSpell(CURRENT_GENERIC_SPELL) && !bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
    {
        if (Item const* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED))
        {
            if (ItemPrototype const* proto = ranged->GetProto())
            {
                char const* shootSpell = nullptr;
                switch (proto->SubClass)
                {
                    case ITEM_SUBCLASS_WEAPON_BOW:      shootSpell = "shoot bow"; break;
                    case ITEM_SUBCLASS_WEAPON_GUN:      shootSpell = "shoot gun"; break;
                    case ITEM_SUBCLASS_WEAPON_CROSSBOW: shootSpell = "shoot crossbow"; break;
                    case ITEM_SUBCLASS_WEAPON_THROWN:   shootSpell = "throw"; break;
                    case ITEM_SUBCLASS_WEAPON_WAND:     shootSpell = "shoot"; break;
                    default: break;
                }
                if (shootSpell && ai->CanCastSpell(shootSpell, boss, 0))
                    return true;
            }
        }
    }

    return false;
}

bool AyamissSwarmerAoeTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || ai->IsHeal(bot))
        return false;

    if (!RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_LARVA, 100.0f).empty())
        return false;

    std::list<Creature*> swarmers = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_SWARMER, 60.0f);
    uint32 activeCount = 0;
    for (Creature* s : swarmers)
    {
        if (s->IsInCombat())
            ++activeCount;
    }

    if (activeCount == 0)
        return false;

    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return !cur || (cur->GetEntry() != RuinsOfAhnqiraj::NPC_SWARMER && cur->GetEntry() != RuinsOfAhnqiraj::NPC_HORNET);
}

// --- Ossirian the Unscarred (15339) ---

bool OssirianStartFightTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot, false))
        return false;

    return StartBossFightTrigger::IsActive();
}

bool OssirianSandVortexTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    std::list<Creature*> vortices = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_SAND_VORTEX, 15.0f);
    for (Creature* v : vortices)
    {
        if (sServerFacade.GetDistance2d(bot, v) <= 10.5f)
            return true;
    }

    return false;
}

bool OssirianClickCrystalTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_OSSIRIAN, 100.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    // Only click when Strength of Ossirian (25176) is active AND Ossirian is <= 22.0f from a ready crystal
    if (!boss->HasAura(RuinsOfAhnqiraj::SPELL_SUPREME))
        return false;

    if (boss->GetVictim() == bot && ai->IsTank(bot))
        return false;

    std::list<GameObject*> crystals = RuinsOfAhnqiraj::FindAq20GameObjects(bot, RuinsOfAhnqiraj::GO_OSSIRIAN_CRYSTAL, 45.0f);
    for (GameObject* crystal : crystals)
    {
        if (crystal->GetGoState() != GO_STATE_READY)
            continue;

        if (boss->IsWithinDistInMap(crystal, 22.0f))
            return true;
    }

    return false;
}

bool OssirianKiteCrystalTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || !ai->IsTank(bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_OSSIRIAN, 90.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    if (boss->GetVictim() != bot && !RuinsOfAhnqiraj::IsPrimaryAq20Tank(ai, bot, boss))
        return false;

    if (!boss->HasAura(RuinsOfAhnqiraj::SPELL_SUPREME) && RuinsOfAhnqiraj::GetOssirianWeaknessSchoolMask(boss) != 0)
        return false;

    std::list<GameObject*> crystals = RuinsOfAhnqiraj::FindAq20GameObjects(bot, RuinsOfAhnqiraj::GO_OSSIRIAN_CRYSTAL, 120.0f);
    for (GameObject* crystal : crystals)
    {
        if (crystal->GetGoState() == GO_STATE_READY && boss->IsWithinDistInMap(crystal, 18.0f))
            return false;
    }

    return !crystals.empty();
}

bool OssirianOtPickupTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || !ai->IsTank(bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_OSSIRIAN, 80.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    if (bot->HasAura(RuinsOfAhnqiraj::SPELL_CYCLONE))
        return false;

    Unit* victim = boss->GetVictim();
    if (victim == bot)
        return false;

    bool const victimInvalid = !victim ||
                               !sServerFacade.IsAlive(victim) ||
                               victim->HasAura(RuinsOfAhnqiraj::SPELL_CYCLONE) ||
                               !victim->IsPlayer() ||
                               !PlayerbotAI::IsTank(static_cast<Player*>(victim));

    return victimInvalid;
}

bool OssirianDecurseTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot))
        return false;

    bool canDecurse = false;
    if (bot->getClass() == CLASS_MAGE)
        canDecurse = ai->HasSpell("remove lesser curse") && bot->IsSpellReady(RuinsOfAhnqiraj::SPELL_REMOVE_LESSER_CURSE);
    else if (bot->getClass() == CLASS_DRUID)
        canDecurse = ai->HasSpell("remove curse") && bot->IsSpellReady(RuinsOfAhnqiraj::SPELL_REMOVE_CURSE);

    if (!canDecurse)
        return false;

    if (bot->HasAura(RuinsOfAhnqiraj::SPELL_CURSE_OF_TONGUES))
        return true;

    Group const* group = bot->GetGroup();
    if (!group)
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
            continue;
        if (member->GetMapId() != bot->GetMapId() || member->GetInstanceId() != bot->GetInstanceId())
            continue;
        if (!sServerFacade.IsAlive(member))
            continue;

        if (member->HasAura(RuinsOfAhnqiraj::SPELL_CURSE_OF_TONGUES) && bot->IsWithinDistInMap(member, 40.0f))
            return true;
    }

    return false;
}

bool OssirianWeaknessCastTrigger::IsActive()
{
    if (!PassesAq20FastGuard(ai, bot) || ai->IsTank(bot) || ai->IsHeal(bot))
        return false;

    Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_OSSIRIAN, 50.0f);
    if (!boss || !boss->IsInCombat() || boss->HasAura(RuinsOfAhnqiraj::SPELL_SUPREME))
        return false;

    uint32 const weaknessMask = RuinsOfAhnqiraj::GetOssirianWeaknessSchoolMask(boss);
    if (!weaknessMask)
        return false;

    return CanCastAnyOssirianWeaknessSpell(ai, bot, boss, weaknessMask);
}
