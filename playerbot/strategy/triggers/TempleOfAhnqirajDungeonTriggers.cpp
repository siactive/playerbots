#include "playerbot/playerbot.h"
#include "TempleOfAhnqirajDungeonTriggers.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Spells/SpellMgr.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

#include <cmath>
#include <vector>

using namespace ai;
using namespace ai::TempleOfAhnqiraj;

namespace
{
    inline bool PassesAQ40TriggerGate(Player* bot)
    {
        return sPlayerbotAIConfig.classicRaidMechanics && bot &&
               bot->IsInWorld() && !bot->IsBeingTeleported() &&
               bot->GetMapId() == MAP_TEMPLE_OF_AHNQIRAJ;
    }

    std::list<Creature*> FindAliveAQ40CreaturesInRange(Player* bot, uint32 entry, float maxRange)
    {
        std::list<Creature*> result;
        if (!bot || !bot->IsInWorld() || bot->GetMapId() != MAP_TEMPLE_OF_AHNQIRAJ)
            return result;

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());

        for (Unit* u : units)
        {
            Creature* c = dynamic_cast<Creature*>(u);
            if (c && c->IsInWorld() && sServerFacade.IsAlive(c))
                result.push_back(c);
        }
        return result;
    }

    bool HasAnyReadySpell(Player* bot, std::initializer_list<uint32> spellIds)
    {
        for (uint32 id : spellIds)
        {
            if (bot->HasSpell(id) && bot->IsSpellReady(id))
                return true;
        }
        return false;
    }

    bool HasReadyInterrupt(Player* bot)
    {
        if (!bot)
            return false;

        switch (bot->getClass())
        {
            case CLASS_ROGUE:   return HasAnyReadySpell(bot, { 1766, 1767, 1768, 1769 }); // Kick
            case CLASS_WARRIOR: return HasAnyReadySpell(bot, { 6552, 6554, 72, 1671, 1672 }); // Pummel / Shield Bash
            case CLASS_MAGE:    return HasAnyReadySpell(bot, { 2139 }); // Counterspell
            case CLASS_SHAMAN:  return HasAnyReadySpell(bot, { 8042, 8044, 8045, 8046, 10412, 10413, 10414 }); // Earth Shock
            case CLASS_PALADIN: return HasAnyReadySpell(bot, { 853, 5588, 5589, 10308 }); // Hammer of Justice
            case CLASS_PRIEST:  return HasAnyReadySpell(bot, { 15487 }); // Silence
            case CLASS_DRUID:   return HasAnyReadySpell(bot, { 16979, 5211, 6798, 8983 }); // Feral Charge / Bash
            default:            return false;
        }
    }

    bool HasReadyStun(Player* bot)
    {
        if (!bot)
            return false;

        switch (bot->getClass())
        {
            case CLASS_ROGUE:   return HasAnyReadySpell(bot, { 408, 8643, 1833 }); // Kidney Shot / Cheap Shot
            case CLASS_PALADIN: return HasAnyReadySpell(bot, { 853, 5588, 5589, 10308 }); // Hammer of Justice
            case CLASS_WARRIOR: return HasAnyReadySpell(bot, { 12809, 20252 }); // Concussion Blow / Intercept
            case CLASS_DRUID:   return HasAnyReadySpell(bot, { 5211, 6798, 8983, 9005, 9823, 9827 }); // Bash / Pounce
            default:            return false;
        }
    }

    bool IsBotInCombatWithEntry(PlayerbotAI* ai, uint32 entry)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            Unit* u = ai->GetUnit(guid);
            if (u && u->GetEntry() == entry && sServerFacade.IsAlive(u))
                return true;
        }
        return false;
    }

    Creature* PickBugTrioPriorityTarget(Player* bot, PlayerbotAI* ai)
    {
        Creature* kri = FindAQ40CreatureInCombat(ai, NPC_KRI, 75.0f);
        if (kri && sServerFacade.IsAlive(kri))
            return kri;

        Creature* brood = FindNearestAliveAQ40Creature(bot, NPC_YAUJ_BROOD, 40.0f);
        Creature* yauj = FindAQ40CreatureInCombat(ai, NPC_YAUJ, 75.0f);
        if (brood && (!yauj || bot->IsWithinDistInMap(brood, 15.0f)))
            return brood;

        if (yauj && sServerFacade.IsAlive(yauj))
            return yauj;

        if (brood)
            return brood;

        Creature* vem = FindAQ40CreatureInCombat(ai, NPC_VEM, 75.0f);
        return (vem && sServerFacade.IsAlive(vem)) ? vem : nullptr;
    }
}

bool AQ40MultiBossStartFightTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || ai->HasStrategy(bossStrategy, BotState::BOT_STATE_COMBAT))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& guid : attackers)
    {
        Unit* u = ai->GetUnit(guid);
        if (!u)
            continue;
        uint32 const entry = u->GetEntry();
        if (entry == entry1 || entry == entry2 || (entry3 && entry == entry3))
            return true;
    }
    return false;
}

bool AQ40NatureProtectionPotionReadyTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sPlayerbotAIConfig.endgameEconomyAndResistance || !sServerFacade.IsAlive(bot))
        return false;

    if (bot->HasAura(SPELL_GNPP_BUFF))
        return false;

    auto isNatureBoss = [](Unit* u) -> bool
    {
        if (!u || !u->IsAlive())
            return false;
        uint32 const entry = u->GetEntry();
        return entry == NPC_VISCIDUS || entry == NPC_HUHURAN;
    };

    bool nearNatureBoss = false;
    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    Unit* tank = ai->GetUnit(AI_VALUE(ObjectGuid, "tank target"));
    if (isNatureBoss(cur) || isNatureBoss(tank))
    {
        if (cur && cur->GetEntry() == NPC_HUHURAN && cur->GetHealthPercent() > 35.0f && bot->IsInCombat())
            return false;
        nearNatureBoss = true;
    }
    else if (FindNearestAliveAQ40Creature(bot, NPC_VISCIDUS, 80.0f))
    {
        nearNatureBoss = true;
    }
    else if (Creature* huhuran = FindNearestAliveAQ40Creature(bot, NPC_HUHURAN, 80.0f))
    {
        if (bot->IsInCombat() && huhuran->GetHealthPercent() > 35.0f)
            return false;
        nearNatureBoss = true;
    }

    if (!nearNatureBoss)
        return false;

    return ItemBuffReadyTrigger::IsActive();
}

bool AQ40AndorgosShortcutReadyTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || bot->IsInCombat())
        return false;

    InstanceData* inst = bot->GetMap() ? bot->GetMap()->GetInstanceData() : nullptr;
    if (!inst)
        return false;

    bool const twinsOpen = inst->GetData(TYPE_HUHURAN) == AQ40_ENC_DONE && inst->GetData(TYPE_TWINS) != AQ40_ENC_DONE;
    bool const cthunOpen = inst->GetData(TYPE_TWINS) == AQ40_ENC_DONE && inst->GetData(TYPE_CTHUN) != AQ40_ENC_DONE;
    if (!twinsOpen && !cthunOpen)
        return false;

    Creature* andorgos = FindNearestAliveAQ40Creature(bot, NPC_ANDORGOS, 45.0f);
    return andorgos && !sServerFacade.IsHostileTo(bot, andorgos) && andorgos->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP);
}

bool AQ40OuroSpawnerReadyTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || bot->IsInCombat())
        return false;

    if (bot->GetGroup() && !ai->IsGroupLeader())
        return false;

    InstanceData* inst = bot->GetMap() ? bot->GetMap()->GetInstanceData() : nullptr;
    if (!inst || inst->GetData(TYPE_TWINS) != AQ40_ENC_DONE || inst->GetData(TYPE_OURO) == AQ40_ENC_DONE)
        return false;

    if (FindNearestAliveAQ40Creature(bot, NPC_OURO, 100.0f))
        return false;

    Creature* spawner = FindNearestAliveAQ40Creature(bot, NPC_OURO_SPAWNER, 55.0f);
    return spawner != nullptr;
}

bool AQ40SentinelFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    std::list<Creature*> sentinels = FindAliveAQ40CreaturesInRange(bot, NPC_ANUBISATH_SENTINEL, 60.0f);
    std::list<Creature*> inCombat;
    for (Creature* s : sentinels)
    {
        if (s->IsInCombat())
            inCombat.push_back(s);
    }
    if (inCombat.size() < 2)
        return false;

    Creature* best = nullptr;
    for (Creature* s : inCombat)
    {
        if (!best)
        {
            best = s;
            continue;
        }
        bool const sMending = s->HasAura(SPELL_SENTINEL_MENDING);
        bool const bMending = best->HasAura(SPELL_SENTINEL_MENDING);
        if (sMending && !bMending)
            best = s;
        else if (sMending == bMending && s->GetHealthPercent() < best->GetHealthPercent())
            best = s;
    }

    if (!best)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    return AI_VALUE(ObjectGuid, "current target") != best->GetObjectGuid();
}

bool AQ40ReflectStopCastTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsTank(bot))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (!target || !target->IsAlive())
        return false;

    uint32 const entry = target->GetEntry();
    if (entry != NPC_ANUBISATH_SENTINEL && entry != NPC_ANUBISATH_DEFENDER)
        return false;

    bool const fireArcane = target->HasAura(SPELL_FIRE_ARCANE_REFLECT);
    bool const shadowFrost = target->HasAura(SPELL_SHADOW_FROST_REFLECT);
    if (!fireArcane && !shadowFrost)
        return false;

    for (CurrentSpellTypes type : { CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL })
    {
        if (Spell const* spell = bot->GetCurrentSpell(type))
        {
            if (spell->getState() != SPELL_STATE_FINISHED && spell->m_spellInfo &&
                !IsPositiveSpell(spell->m_spellInfo) && spell->m_spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC)
            {
                SpellSchoolMask const mask = GetSpellSchoolMask(spell->m_spellInfo);
                if ((fireArcane && (mask & (SPELL_SCHOOL_MASK_FIRE | SPELL_SCHOOL_MASK_ARCANE)) != 0) ||
                    (shadowFrost && (mask & (SPELL_SCHOOL_MASK_SHADOW | SPELL_SCHOOL_MASK_FROST)) != 0))
                    return true;
            }
        }
    }

    return false;
}

bool AQ40DefenderRunOutTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    if (bot->HasAura(SPELL_DEFENDER_PLAGUE))
    {
        if (Group const* group = bot->GetGroup())
        {
            for (Group::MemberSlot const& slot : group->GetMemberSlots())
            {
                Player* member = sObjectMgr.GetPlayer(slot.guid);
                if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
                    continue;
                if (member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member) &&
                    bot->IsWithinDistInMap(member, 18.0f))
                    return true;
            }
        }
    }

    std::list<Creature*> defenders = FindAliveAQ40CreaturesInRange(bot, NPC_ANUBISATH_DEFENDER, 22.0f);
    for (Creature* def : defenders)
    {
        if (!def->IsInCombat())
            continue;
        if (def->GetHealthPercent() <= 11.5f || IsCastingSpellId(def, SPELL_DEFENDER_EXPLODE))
            return true;
    }

    return false;
}

bool AQ40ObsidianManaDrainTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    bool hasDrain = false;
    switch (bot->getClass())
    {
        case CLASS_PRIEST:  hasDrain = HasAnyReadySpell(bot, { 8129, 8131, 10874, 10875, 10876 }); break; // Mana Burn
        case CLASS_WARLOCK: hasDrain = HasAnyReadySpell(bot, { 5138, 6226, 11703, 11704 }); break; // Drain Mana
        case CLASS_HUNTER:  hasDrain = HasAnyReadySpell(bot, { 3034, 14279, 14280 }); break; // Viper Sting
        default: break;
    }
    if (!hasDrain)
        return false;

    for (uint32 entry : { NPC_OBSIDIAN_ERADICATOR, NPC_OBSIDIAN_NULLIFIER })
    {
        std::list<Creature*> mobs = FindAliveAQ40CreaturesInRange(bot, entry, 40.0f);
        for (Creature* m : mobs)
        {
            if (m->IsInCombat() && m->GetPower(POWER_MANA) >= 300)
                return true;
        }
    }
    return false;
}

bool AQ40CcMindControlledTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    bool canCc = false;
    switch (bot->getClass())
    {
        case CLASS_MAGE:    canCc = HasAnyReadySpell(bot, { 118, 12824, 12825, 12826 }); break; // Polymorph
        case CLASS_WARLOCK: canCc = HasAnyReadySpell(bot, { 5782, 6213, 6215 }); break; // Fear
        case CLASS_PRIEST:  canCc = HasAnyReadySpell(bot, { 8122, 8124, 10888, 10890 }); break; // Psychic Scream
        case CLASS_PALADIN: canCc = HasAnyReadySpell(bot, { 853, 5588, 5589, 10308 }); break; // HoJ
        case CLASS_ROGUE:   canCc = HasAnyReadySpell(bot, { 408, 8643, 1776, 1777, 8629, 11285, 11286 }); break; // Kidney / Gouge
        case CLASS_WARRIOR: canCc = HasAnyReadySpell(bot, { 5246, 12809 }); break; // Intimidating Shout / Concussion Blow
        default: break;
    }
    if (!canCc)
        return false;

    Group const* group = bot->GetGroup();
    if (!group)
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
            continue;
        if (member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
            continue;
        if (!bot->IsWithinDistInMap(member, 35.0f))
            continue;
        if (!member->HasCharmer() && !member->HasAuraType(SPELL_AURA_MOD_CHARM) &&
            !member->HasAuraType(SPELL_AURA_MOD_POSSESS) &&
            !member->HasAura(SPELL_SKERAM_TRUE_FULFILLMENT) && !member->HasAura(26079))
            continue;
        if (member->HasAuraType(SPELL_AURA_MOD_CONFUSE) || member->HasAuraType(SPELL_AURA_MOD_STUN) ||
            member->HasAuraType(SPELL_AURA_MOD_FEAR))
            continue;
        return true;
    }

    return false;
}

// --- 1. Skeram ---
bool SkeramImageFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    std::list<Creature*> skerams = FindAliveAQ40CreaturesInRange(bot, NPC_SKERAM, 90.0f);
    Creature* image = nullptr;
    for (Creature* c : skerams)
    {
        if (!c->GetSpawnerGuid().IsEmpty())
        {
            if (!image || bot->GetDistance(c) < bot->GetDistance(image))
                image = c;
        }
    }
    if (!image)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (cur && cur->GetEntry() == NPC_SKERAM && sServerFacade.IsAlive(cur) &&
        !static_cast<Creature*>(cur)->GetSpawnerGuid().IsEmpty())
        return false;

    return true;
}

bool SkeramInterruptTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || !HasReadyInterrupt(bot))
        return false;

    std::list<Creature*> skerams = FindAliveAQ40CreaturesInRange(bot, NPC_SKERAM, 45.0f);
    for (Creature* c : skerams)
    {
        if (IsBossCastingAny(c, SPELL_SKERAM_ARCANE_EXPLOSION, SPELL_SKERAM_TRUE_FULFILLMENT))
            return true;
    }
    return false;
}

bool SkeramTankPositionTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || !ai->IsTank(bot))
        return false;

    std::list<Creature*> skerams = FindAliveAQ40CreaturesInRange(bot, NPC_SKERAM, 85.0f);
    if (skerams.empty())
        return false;

    // Assign tanks round-robin across active Skeram / images so all 3 platforms stay melee-engaged (prevents Earth Shock 26194)
    for (Creature* c : skerams)
    {
        if (c->CanReachWithMeleeAttack(bot))
            return false;
    }
    return true;
}

// --- 2. Bug Trio ---
bool BugTrioKillPriorityTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot) || ai->IsTank(bot))
        return false;

    Creature* desired = PickBugTrioPriorityTarget(bot, ai);
    if (!desired)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    return AI_VALUE(ObjectGuid, "current target") != desired->GetObjectGuid();
}

bool BugTrioTankSplitTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || !ai->IsTank(bot))
        return false;

    Creature* kri = FindAQ40CreatureInCombat(ai, NPC_KRI, 80.0f);
    Creature* yauj = FindAQ40CreatureInCombat(ai, NPC_YAUJ, 80.0f);
    Creature* vem = FindAQ40CreatureInCombat(ai, NPC_VEM, 80.0f);

    std::vector<Creature*> bosses;
    if (kri) bosses.push_back(kri);
    if (yauj) bosses.push_back(yauj);
    if (vem) bosses.push_back(vem);
    if (bosses.size() < 2)
        return false;

    for (size_t i = 0; i < bosses.size(); ++i)
    {
        for (size_t j = i + 1; j < bosses.size(); ++j)
        {
            if (bosses[i]->IsWithinDistInMap(bosses[j], 24.0f))
                return true;
        }
    }
    return false;
}

bool BugTrioInterruptHealTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || !HasReadyInterrupt(bot))
        return false;

    Creature* yauj = FindAQ40CreatureInCombat(ai, NPC_YAUJ, 50.0f);
    return yauj && IsCastingSpellId(yauj, SPELL_YAUJ_HEAL);
}

std::list<ObjectGuid> BugTrioPoisonCloudTrigger::GetPossibleHazards()
{
    std::list<ObjectGuid> possibleHazards;
    if (!PassesAQ40TriggerGate(bot))
        return possibleHazards;

    for (Creature* c : FindAliveAQ40CreaturesInRange(bot, creatureID, hazardRadius))
        possibleHazards.push_back(c->GetObjectGuid());
    return possibleHazards;
}

bool BugTrioFearCounterTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    Creature* yauj = FindAQ40CreatureInCombat(ai, NPC_YAUJ, 65.0f);
    if (!yauj)
        return false;

    bool const fearCast = IsCastingSpellId(yauj, SPELL_YAUJ_FEAR) || bot->HasAuraType(SPELL_AURA_MOD_FEAR);
    if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(SPELL_FEAR_WARD) && bot->IsSpellReady(SPELL_FEAR_WARD))
    {
        if (!bot->HasAura(SPELL_FEAR_WARD))
            return true;
        if (Group const* group = bot->GetGroup())
        {
            for (Group::MemberSlot const& slot : group->GetMemberSlots())
            {
                Player* member = sObjectMgr.GetPlayer(slot.guid);
                if (member && member->IsInWorld() && member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member) &&
                    PlayerbotAI::IsTank(member) && bot->IsWithinDistInMap(member, 30.0f) && !member->HasAura(SPELL_FEAR_WARD))
                    return true;
            }
        }
    }

    if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(SPELL_TREMOR_TOTEM) && bot->IsSpellReady(SPELL_TREMOR_TOTEM))
        return !AI_VALUE2(bool, "has totem", "tremor totem");

    if (fearCast && bot->getClass() == CLASS_WARRIOR && bot->HasSpell(SPELL_BERSERKER_RAGE) &&
        bot->IsSpellReady(SPELL_BERSERKER_RAGE) && !bot->HasAura(SPELL_BERSERKER_RAGE))
        return true;

    return false;
}

// --- 3. Sartura ---
bool SarturaGuardFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    Creature* guard = FindNearestAliveAQ40Creature(bot, NPC_SARTURA_GUARD, 65.0f);
    if (!guard || !guard->IsInCombat())
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return !cur || !cur->IsAlive() || cur->GetEntry() != NPC_SARTURA_GUARD;
}

bool SarturaStunTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || !HasReadyStun(bot))
        return false;

    std::list<Creature*> guards = FindAliveAQ40CreaturesInRange(bot, NPC_SARTURA_GUARD, 25.0f);
    for (Creature* g : guards)
    {
        if (g->IsInCombat() && !g->HasAuraType(SPELL_AURA_MOD_STUN))
            return true;
    }

    Creature* sartura = FindAQ40CreatureInCombat(ai, NPC_SARTURA, 25.0f);
    if (sartura && !sartura->HasAuraType(SPELL_AURA_MOD_STUN))
        return true;

    return false;
}

bool SarturaWhirlwindRunOutTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsTank(bot))
        return false;

    Creature* sartura = FindAQ40CreatureInCombat(ai, NPC_SARTURA, 30.0f);
    if (sartura && sartura->HasAura(SPELL_SARTURA_WHIRLWIND) && bot->IsWithinDistInMap(sartura, 13.0f))
        return true;

    std::list<Creature*> guards = FindAliveAQ40CreaturesInRange(bot, NPC_SARTURA_GUARD, 15.0f);
    for (Creature* g : guards)
    {
        if (g->HasAura(SPELL_SARTURA_GUARD_WHIRLWIND) && bot->IsWithinDistInMap(g, 13.0f))
            return true;
    }
    return false;
}

// --- 4. Fankriss ---
bool FankrissWormFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    Creature* worm = FindNearestAliveAQ40Creature(bot, NPC_SPAWN_OF_FANKRISS, 100.0f);
    if (!worm)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (!cur || !cur->IsAlive() || cur->GetEntry() != NPC_SPAWN_OF_FANKRISS)
        return true;

    return HasReadyStun(bot) && !cur->HasAuraType(SPELL_AURA_MOD_STUN) && !cur->HasAura(SPELL_FANKRISS_ENRAGE);
}

bool FankrissHatchlingFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    if (FindNearestAliveAQ40Creature(bot, NPC_SPAWN_OF_FANKRISS, 100.0f))
        return false;

    Creature* hatchling = FindNearestAliveAQ40Creature(bot, NPC_VEKNISS_HATCHLING, 35.0f);
    if (!hatchling || !hatchling->IsInCombat())
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return !cur || !cur->IsAlive() || cur->GetEntry() != NPC_VEKNISS_HATCHLING;
}

bool FankrissTankSwapTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || !ai->IsTank(bot))
        return false;

    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_FANKRISS, 70.0f);
    if (!boss)
        return false;

    Unit* victim = boss->GetVictim();
    if (!victim || victim == bot)
        return false;

    if (GetAuraStacks(bot, SPELL_FANKRISS_MORTAL_WOUND) >= 4)
        return false;

    return GetAuraStacks(victim, SPELL_FANKRISS_MORTAL_WOUND) >= 4;
}

// --- 5. Viscidus ---
std::list<ObjectGuid> ViscidusToxinCloudTrigger::GetPossibleHazards()
{
    std::list<ObjectGuid> possibleHazards;
    if (!PassesAQ40TriggerGate(bot))
        return possibleHazards;

    for (Creature* c : FindAliveAQ40CreaturesInRange(bot, creatureID, hazardRadius))
        possibleHazards.push_back(c->GetObjectGuid());
    return possibleHazards;
}

bool ViscidusEquipFrostWandTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    uint8 const cls = bot->getClass();
    if (cls != CLASS_MAGE && cls != CLASS_PRIEST && cls != CLASS_WARLOCK)
        return false;

    if (HasFrostWandEquipped(bot))
        return false;

    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_VISCIDUS, 80.0f);
    if (!boss || IsViscidusFrozen(boss) || IsViscidusShattered(boss))
        return false;

    return FindFrostWandInBags(bot) != nullptr;
}

bool ViscidusFrostPhaseTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_VISCIDUS, 80.0f);
    if (!boss || IsViscidusFrozen(boss) || IsViscidusShattered(boss))
        return false;

    uint8 const cls = bot->getClass();
    if (cls == CLASS_MAGE)
        return bot->HasSpell(SPELL_FROSTBOLT_RANK1) && !bot->IsNonMeleeSpellCasted(false);
    if (cls == CLASS_SHAMAN && !ai->IsHeal(bot))
        return bot->HasSpell(SPELL_FROST_SHOCK_RANK1) && bot->IsSpellReady(SPELL_FROST_SHOCK_RANK1);
    if ((cls == CLASS_PRIEST || cls == CLASS_WARLOCK) && !ai->IsHeal(bot) && HasFrostWandEquipped(bot))
        return !bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL) && !bot->IsNonMeleeSpellCasted(false);

    return false;
}

bool ViscidusFrozenShatterTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_VISCIDUS, 80.0f);
    if (!boss || !IsViscidusFrozen(boss))
        return false;

    if (ai->IsHeal(bot))
    {
        if (Group const* group = bot->GetGroup())
        {
            for (Group::MemberSlot const& slot : group->GetMemberSlots())
            {
                Player* member = sObjectMgr.GetPlayer(slot.guid);
                if (member && member->IsInWorld() && member->GetMap() == bot->GetMap() && sServerFacade.IsAlive(member) &&
                    member->GetHealthPercent() < 55.0f && bot->IsWithinDistInMap(member, 40.0f))
                    return false;
            }
        }
    }

    return !bot->CanReachWithMeleeAttack(boss) || !bot->GetVictim() || bot->GetVictim() != boss;
}

bool ViscidusGlobFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    Creature* glob = FindNearestAliveAQ40Creature(bot, NPC_GLOB_OF_VISCIDUS, 90.0f);
    if (!glob)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return !cur || !cur->IsAlive() || cur->GetEntry() != NPC_GLOB_OF_VISCIDUS;
}

// --- 6. Princess Huhuran ---
bool HuhuranFrenzyTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    if (bot->getClass() != CLASS_HUNTER || !bot->HasSpell(SPELL_TRANQUILIZING_SHOT) || !bot->IsSpellReady(SPELL_TRANQUILIZING_SHOT))
        return false;

    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_HUHURAN, 75.0f);
    return boss && boss->HasAura(SPELL_HUHURAN_FRENZY);
}

bool HuhuranWyvernTankDispelTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    bool canCure = false;
    switch (bot->getClass())
    {
        case CLASS_DRUID:   canCure = HasAnyReadySpell(bot, { 8946, 2893 }); break; // Cure Poison / Abolish Poison
        case CLASS_PALADIN: canCure = HasAnyReadySpell(bot, { 4987, 1152 }); break; // Cleanse / Purify
        case CLASS_SHAMAN:  canCure = HasAnyReadySpell(bot, { 526 }); break;        // Cure Poison (single-target ONLY!)
        default: break;
    }
    if (!canCure)
        return false;

    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_HUHURAN, 75.0f);
    if (!boss)
        return false;

    Group const* group = bot->GetGroup();
    if (!group)
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || !member->IsInWorld() || member->IsBeingTeleported())
            continue;
        if (member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
            continue;
        // STRICTLY active tanks only (never dispel non-tanks!)
        if (!PlayerbotAI::IsTank(member) && boss->GetVictim() != member)
            continue;
        if (member->HasAura(SPELL_HUHURAN_WYVERN_STING) && bot->IsWithinDistInMap(member, 45.0f))
            return true;
    }

    return false;
}

bool HuhuranRangedSpreadTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || bot->IsMoving())
        return false;

    if (IsHuhuranSoaker(ai, bot))
        return false;

    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_HUHURAN, 75.0f);
    if (!boss)
        return false;

    // During <= 32% Berserk, non-soakers stay outside 16y Poison Bolt Volley soak radius AND spread >= 15y
    if (boss->GetHealthPercent() <= 32.0f && bot->IsWithinDistInMap(boss, 17.0f))
        return true;

    Group const* group = bot->GetGroup();
    if (!group)
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
            continue;
        if (member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
            continue;
        if (bot->IsWithinDistInMap(member, 14.5f))
            return true;
    }
    return false;
}

bool HuhuranBerserkSoakTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    if (!IsHuhuranSoaker(ai, bot))
        return false;

    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_HUHURAN, 75.0f);
    if (!boss || boss->GetHealthPercent() > 35.0f)
        return false;

    return !bot->IsWithinDistInMap(boss, 14.0f);
}

// --- 7. Twin Emperors ---
bool TwinEmperorsPositionAndTauntTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    Creature* veknilash = FindAQ40CreatureInCombat(ai, NPC_VEKNILASH, 150.0f);
    Creature* veklor = FindAQ40CreatureInCombat(ai, NPC_VEKLOR, 150.0f);
    if (!veknilash && !veklor)
        return false;

    bool const leftSide = IsLeftTwinSideAssigned(ai, bot);
    float const platX = leftSide ? TWINS_LEFT_X : TWINS_RIGHT_X;
    float const platY = leftSide ? TWINS_LEFT_Y : TWINS_RIGHT_Y;

    if (ai->IsTank(bot))
    {
        if (veknilash && sServerFacade.GetDistance2d(veknilash, platX, platY) <= 40.0f)
        {
            if (veknilash->GetVictim() != bot || !veknilash->CanReachWithMeleeAttack(bot))
                return true;
        }
        else if (sServerFacade.GetDistance2d(bot, platX, platY) > 12.0f)
        {
            return true;
        }
        return false;
    }

    if (IsWarlockTankForTwins(ai, bot))
    {
        if (veklor && sServerFacade.GetDistance2d(veklor, platX, platY) <= 40.0f)
        {
            float const d = sServerFacade.GetDistance2d(bot, veklor);
            if (d < 12.0f || d > 21.0f || !bot->IsNonMeleeSpellCasted(false))
                return true;
        }
        else if (sServerFacade.GetDistance2d(bot, platX, platY) > 16.0f)
        {
            return true;
        }
        return false;
    }

    // Physical DPS target Vek'nilash, Magic DPS target Vek'lor
    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (!ai->IsHeal(bot))
    {
        bool const isPhysicalDps = (!ai->IsRanged(bot)) || bot->getClass() == CLASS_HUNTER;
        if (isPhysicalDps && veknilash && (!cur || cur->GetEntry() != NPC_VEKNILASH))
            return true;
        if (!isPhysicalDps && veklor && (!cur || cur->GetEntry() != NPC_VEKLOR))
            return true;
    }

    return false;
}

bool TwinEmperorsHazardDodgeTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    for (uint32 bugEntry : { NPC_QIRAJI_SCARAB, NPC_QIRAJI_SCORPION })
    {
        std::list<Creature*> bugs = FindAliveAQ40CreaturesInRange(bot, bugEntry, 12.0f);
        for (Creature* bug : bugs)
        {
            if (bug->HasAura(SPELL_TWINS_EXPLODE_BUG) || IsCastingSpellId(bug, SPELL_TWINS_EXPLODE_BUG))
                return true;
        }
    }

    if (bot->HasAura(SPELL_VEKLOR_BLIZZARD))
        return true;

    return false;
}

bool TwinEmperorsBugFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot) ||
        ai->IsTank(bot) || IsWarlockTankForTwins(ai, bot))
        return false;

    for (uint32 bugEntry : { NPC_QIRAJI_SCARAB, NPC_QIRAJI_SCORPION })
    {
        std::list<Creature*> bugs = FindAliveAQ40CreaturesInRange(bot, bugEntry, 40.0f);
        for (Creature* bug : bugs)
        {
            if (bug->HasAura(SPELL_TWINS_MUTATE_BUG))
            {
                AiObjectContext* context = ai->GetAiObjectContext();
                return AI_VALUE(ObjectGuid, "current target") != bug->GetObjectGuid();
            }
        }
    }

    return false;
}

// --- 8. Ouro ---
bool OuroTankSwapTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    Creature* boss = FindAQ40CreatureInCombat(ai, NPC_OURO, 80.0f);
    if (!boss || boss->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE) || boss->HasAura(SPELL_OURO_SUBMERGE_VISUAL))
        return false;

    if (ai->IsTank(bot))
    {
        Unit* victim = boss->GetVictim();
        bool const isPrimary = IsPrimaryAQ40Tank(ai, bot);
        if (!victim || !boss->CanReachWithMeleeAttack(victim))
            return true;

        // After Sand Blast (26102), victim was threat-wiped or stunned: OT behind/flank catches aggro immediately
        if (victim != bot)
        {
            if (victim->HasAura(SPELL_OURO_SANDBLAST) || !boss->CanReachWithMeleeAttack(victim))
                return true;
            if (isPrimary && (!victim->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(victim))))
                return true;
            // OT positions on rear-flank (120 deg away from MT) ready to catch after Sand Blast
            if (!isPrimary)
            {
                float const angleToBot = std::atan2(bot->GetPositionY() - boss->GetPositionY(), bot->GetPositionX() - boss->GetPositionX());
                if (GetAngleDiffAQ40(angleToBot, boss->GetOrientation()) < 1.2f)
                    return true;
            }
        }
        return false;
    }

    // Non-tanks stay 180 deg behind Ouro away from Sand Blast cone
    if (!ai->IsRanged(bot) && !ai->IsHeal(bot) && bot->IsWithinDistInMap(boss, 20.0f))
    {
        float const angleToBot = std::atan2(bot->GetPositionY() - boss->GetPositionY(), bot->GetPositionX() - boss->GetPositionX());
        if (GetAngleDiffAQ40(angleToBot, boss->GetOrientation()) < 1.4f)
            return true;
    }

    return false;
}

bool OuroDirtMoundKiteTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    Creature* mound = FindNearestAliveAQ40Creature(bot, NPC_DIRT_MOUND, 16.0f);
    return mound != nullptr;
}

bool OuroScarabFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    Creature* scarab = FindNearestAliveAQ40Creature(bot, NPC_OURO_SCARAB, 60.0f);
    if (!scarab || !scarab->IsInCombat())
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return !cur || !cur->IsAlive() || cur->GetEntry() != NPC_OURO_SCARAB;
}

// --- 9. C'Thun ---
bool CthunP1SpreadTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || bot->IsMoving())
        return false;

    if (bot->GetPositionZ() < CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    Creature* eye = FindAQ40CreatureInCombat(ai, NPC_EYE_OF_CTHUN, 90.0f);
    if (!eye || eye->HasAura(SPELL_CTHUN_ROTATE_LEFT) || eye->HasAura(SPELL_CTHUN_ROTATE_RIGHT) ||
        IsCastingSpellId(eye, SPELL_CTHUN_DARK_GLARE))
        return false;

    Group const* group = bot->GetGroup();
    if (!group)
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
            continue;
        if (member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member) || member->GetPositionZ() < CTHUN_STOMACH_Z_THRESHOLD)
            continue;
        if (bot->IsWithinDistInMap(member, 11.0f))
            return true;
    }

    return false;
}

bool CthunTentacleFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    if (bot->GetPositionZ() < CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    Creature* eye = FindAQ40CreatureInCombat(ai, NPC_EYE_OF_CTHUN, 90.0f);
    if (!eye)
        return false;

    Creature* eyeTentacle = FindNearestAliveAQ40Creature(bot, NPC_EYE_TENTACLE, 85.0f);
    Creature* clawTentacle = FindNearestAliveAQ40Creature(bot, NPC_CLAW_TENTACLE, 85.0f);
    Creature* target = eyeTentacle ? eyeTentacle : clawTentacle;
    if (!target)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    return AI_VALUE(ObjectGuid, "current target") != target->GetObjectGuid();
}

bool CthunInterruptTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || !HasReadyInterrupt(bot))
        return false;

    if (bot->GetPositionZ() < CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    for (uint32 entry : { NPC_GIANT_EYE_TENTACLE, NPC_EYE_TENTACLE })
    {
        std::list<Creature*> eyes = FindAliveAQ40CreaturesInRange(bot, entry, 40.0f);
        for (Creature* e : eyes)
        {
            if (IsBossCastingAny(e, SPELL_CTHUN_EYE_BEAM, SPELL_CTHUN_MIND_FLAY))
                return true;
        }
    }
    return false;
}

bool CthunDarkGlareRotateTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    if (bot->GetPositionZ() < CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    Creature* eye = FindAQ40CreatureInCombat(ai, NPC_EYE_OF_CTHUN, 90.0f);
    if (!eye)
        return false;

    bool const darkGlare = eye->HasAura(SPELL_CTHUN_ROTATE_LEFT) ||
                           eye->HasAura(SPELL_CTHUN_ROTATE_RIGHT) ||
                           IsCastingSpellId(eye, SPELL_CTHUN_DARK_GLARE);
    if (!darkGlare)
        return false;

    float const angleToBot = std::atan2(bot->GetPositionY() - eye->GetPositionY(), bot->GetPositionX() - eye->GetPositionX());
    return GetAngleDiffAQ40(angleToBot, eye->GetOrientation()) < 0.70f;
}

bool CthunP2OutsideFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    if (bot->GetPositionZ() < CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    Creature* cthun = FindAQ40CreatureInCombat(ai, NPC_CTHUN, 100.0f);
    if (!cthun || cthun->HasAura(SPELL_CTHUN_VULNERABLE))
        return false;

    Creature* giantEye = FindNearestAliveAQ40Creature(bot, NPC_GIANT_EYE_TENTACLE, 90.0f);
    Creature* eyeTentacle = FindNearestAliveAQ40Creature(bot, NPC_EYE_TENTACLE, 90.0f);
    Creature* giantClaw = FindNearestAliveAQ40Creature(bot, NPC_GIANT_CLAW_TENTACLE, 90.0f);
    Creature* clawTentacle = FindNearestAliveAQ40Creature(bot, NPC_CLAW_TENTACLE, 90.0f);

    Creature* priority = nullptr;
    if (ai->IsTank(bot))
        priority = giantClaw ? giantClaw : (giantEye ? giantEye : (eyeTentacle ? eyeTentacle : clawTentacle));
    else
        priority = giantEye ? giantEye : (eyeTentacle ? eyeTentacle : (giantClaw ? giantClaw : clawTentacle));

    if (!priority)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    return AI_VALUE(ObjectGuid, "current target") != priority->GetObjectGuid();
}

bool CthunStomachExitTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot))
        return false;

    if (bot->GetPositionZ() >= CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    if (ai->IsTank(bot) || ai->IsHeal(bot))
        return true;

    if (GetAuraStacks(bot, SPELL_CTHUN_DIGESTIVE_ACID) >= 5)
        return true;

    // Exit once both Flesh Tentacles are dead
    return FindNearestAliveAQ40Creature(bot, NPC_FLESH_TENTACLE, 90.0f) == nullptr;
}

bool CthunFleshTentacleFocusTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsTank(bot) || ai->IsHeal(bot))
        return false;

    if (bot->GetPositionZ() >= CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    if (GetAuraStacks(bot, SPELL_CTHUN_DIGESTIVE_ACID) >= 5)
        return false;

    Creature* flesh = FindNearestAliveAQ40Creature(bot, NPC_FLESH_TENTACLE, 90.0f);
    if (!flesh)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    return AI_VALUE(ObjectGuid, "current target") != flesh->GetObjectGuid();
}

bool CthunWeakenedBurnTrigger::IsActive()
{
    if (!PassesAQ40TriggerGate(bot) || !sServerFacade.IsAlive(bot) || ai->IsHeal(bot))
        return false;

    if (bot->GetPositionZ() < CTHUN_STOMACH_Z_THRESHOLD)
        return false;

    Creature* cthun = FindAQ40CreatureInCombat(ai, NPC_CTHUN, 100.0f);
    if (!cthun || cthun->HasAura(SPELL_CARAPACE_CTHUN) || !cthun->HasAura(SPELL_CTHUN_VULNERABLE))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    return AI_VALUE(ObjectGuid, "current target") != cthun->GetObjectGuid();
}
