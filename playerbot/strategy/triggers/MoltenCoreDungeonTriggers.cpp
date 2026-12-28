#include "playerbot/playerbot.h"
#include "MoltenCoreDungeonTriggers.h"
#include "Maps/BotSenseState.h"
#include "playerbot/ServerFacade.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"

using namespace ai;

namespace
{
    enum MoltenCoreEntryIds : uint32
    {
        NPC_MC_MAGMADAR          = 11982,
        NPC_MC_GEDDON            = 12056,
        NPC_MC_MAJORDOMO         = 12018,
        NPC_MC_RAGNAROS          = 11502,
        NPC_MC_SON_OF_FLAME      = 12143,
        NPC_MC_FLAME_OF_RAGNAROS = 13148,
    };

    enum MoltenCoreSpellIds : uint32
    {
        SPELL_MAGMADAR_FRENZY        = 19451,
        SPELL_MAGMADAR_PANIC         = 19408,
        SPELL_TRANQUILIZING_SHOT     = 19801,
        SPELL_FEAR_WARD              = 6346,
        SPELL_TREMOR_TOTEM           = 8143,
        SPELL_BERSERKER_RAGE         = 18499,
        SPELL_BERSERKER_STANCE       = 2458,

        SPELL_GEDDON_INFERNO         = 19695,
        SPELL_GEDDON_IGNITE_MANA     = 19659,
        SPELL_GEDDON_LIVING_BOMB     = 20475,
        SPELL_GEDDON_ARMAGEDDON      = 20478,

        SPELL_DISPEL_MAGIC_R1        = 527,
        SPELL_DISPEL_MAGIC_R2        = 988,
        SPELL_CLEANSE                = 4987,

        SPELL_SHIELD_WALL            = 871,
        SPELL_LAST_STAND             = 12975,
        SPELL_DIVINE_SHIELD          = 642,
        SPELL_DIVINE_PROTECTION      = 498,
        SPELL_FORBEARANCE            = 25771,
        SPELL_ICE_BLOCK              = 11958,

        SPELL_RAGNAROS_SUBMERGE      = 21107,
        SPELL_RAGNAROS_SUBMERGE_EFF  = 21859,
        SPELL_RAGNAROS_INTENSE_HEAT  = 21155,
    };

    Creature* FindBossInCombat(PlayerbotAI* ai, uint32 entry)
    {
        if (!ai)
            return nullptr;

        auto checkUnit = [ai, entry](ObjectGuid const& guid) -> Creature*
        {
            if (!guid)
                return nullptr;
            Creature* c = ai->GetCreature(guid);
            if (c && c->GetEntry() == entry && c->IsAlive() && c->IsInWorld())
                return c;
            return nullptr;
        };

        if (Creature* c = checkUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get()))
            return c;

        if (Creature* c = checkUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("tank target")->Get()))
            return c;

        std::list<ObjectGuid> const& attackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("attackers")->Get();
        for (ObjectGuid const& guid : attackers)
        {
            if (Creature* c = checkUnit(guid))
                return c;
        }

        return nullptr;
    }

    Creature* FindNearestAliveCreature(Player* bot, uint32 entry, float maxRange)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());

        Creature* closest = nullptr;
        float bestDist = maxRange + 100.0f;
        for (Unit* u : units)
        {
            Creature* c = dynamic_cast<Creature*>(u);
            if (!c || !c->IsAlive() || !c->IsInWorld())
                continue;

            float const d = bot->GetDistance(c);
            if (d < bestDist)
            {
                bestDist = d;
                closest = c;
            }
        }
        return closest;
    }

    bool IsCreatureCastingSpell(Unit const* unit, uint32 spellId)
    {
        if (!unit)
            return false;

        if (Spell const* genericSpell = unit->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        {
            if (genericSpell->m_spellInfo && genericSpell->m_spellInfo->Id == spellId && genericSpell->getState() != SPELL_STATE_FINISHED)
                return true;
        }

        if (Spell const* channeledSpell = unit->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
        {
            if (channeledSpell->m_spellInfo && channeledSpell->m_spellInfo->Id == spellId && channeledSpell->getState() != SPELL_STATE_FINISHED)
                return true;
        }

        return false;
    }

    bool IsRagnarosSubmerged(Creature const* boss)
    {
        if (!boss)
            return true;

        return boss->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE) ||
               boss->HasAura(SPELL_RAGNAROS_SUBMERGE) ||
               boss->HasAura(SPELL_RAGNAROS_SUBMERGE_EFF);
    }

    bool HasReadyTankTaunt(Player* bot)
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

    bool IsPrimaryRagnarosTank(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot || !ai->IsTank(bot))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return true;

        ObjectGuid const mtGuid = group->GetMainTankGuid();
        if (mtGuid)
        {
            if (mtGuid == bot->GetObjectGuid())
                return true;

            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                    continue;
                if (member->GetObjectGuid() == mtGuid)
                    return false;
            }
        }

        Player* chosen = nullptr;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (!PlayerbotAI::IsTank(member))
                continue;

            if (member->GetObjectGuid() == group->GetLeaderGuid())
            {
                chosen = member;
                break;
            }

            if (!chosen || member->GetObjectGuid() < chosen->GetObjectGuid())
                chosen = member;
        }

        return !chosen || chosen == bot;
    }

    bool HasAliveSonOfFlameNear(PlayerbotAI* ai, Player* bot, float range)
    {
        if (FindNearestAliveCreature(bot, NPC_MC_SON_OF_FLAME, range))
            return true;

        std::list<ObjectGuid> const& attackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("attackers")->Get();
        for (ObjectGuid const& guid : attackers)
        {
            Creature* c = ai->GetCreature(guid);
            if (c && c->GetEntry() == NPC_MC_SON_OF_FLAME && c->IsAlive() && c->IsInWorld())
                return true;
        }
        return false;
    }
}

bool MagmadarFrenzyTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    if (bot->getClass() != CLASS_HUNTER || !bot->HasSpell(SPELL_TRANQUILIZING_SHOT) || !bot->IsSpellReady(SPELL_TRANQUILIZING_SHOT))
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_MAGMADAR);
    return boss && boss->HasAura(SPELL_MAGMADAR_FRENZY);
}

bool MagmadarPanicCounterTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_MAGMADAR);
    if (!boss)
        return false;

    if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(SPELL_FEAR_WARD) && bot->IsSpellReady(SPELL_FEAR_WARD))
    {
        if (!bot->HasAura(SPELL_FEAR_WARD))
            return true;

        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                    continue;
                if (!bot->IsWithinDistInMap(member, 30.0f))
                    continue;
                if ((PlayerbotAI::IsTank(member) || PlayerbotAI::IsHeal(member)) && !member->HasAura(SPELL_FEAR_WARD))
                    return true;
            }
        }
        return false;
    }

    if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(SPELL_TREMOR_TOTEM) && bot->IsSpellReady(SPELL_TREMOR_TOTEM))
    {
        return !AI_VALUE2(bool, "has totem", "tremor totem");
    }

    if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(SPELL_BERSERKER_RAGE) && bot->IsSpellReady(SPELL_BERSERKER_RAGE) && !bot->HasAura(SPELL_BERSERKER_RAGE))
    {
        if (bot->HasAura(SPELL_MAGMADAR_PANIC) || bot->HasAuraType(SPELL_AURA_MOD_FEAR))
            return bot->HasAura(SPELL_BERSERKER_STANCE);

        if (IsCreatureCastingSpell(boss, SPELL_MAGMADAR_PANIC))
            return true;

        if (bot->IsWithinDistInMap(boss, 32.0f) && (ai->IsTank(bot) || bot->HasAura(SPELL_BERSERKER_STANCE)))
            return bot->HasSpell(SPELL_BERSERKER_STANCE) || bot->HasAura(SPELL_BERSERKER_STANCE);
    }

    return false;
}

bool GeddonLivingBombTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    if (!bot->HasAura(SPELL_GEDDON_LIVING_BOMB))
        return false;

    if (Creature* boss = FindBossInCombat(ai, NPC_MC_GEDDON))
    {
        if (sServerFacade.GetDistance2d(bot, boss) < 28.0f)
            return true;
    }

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (bot->IsWithinDistInMap(member, 28.0f))
                return true;
        }
    }

    return false;
}

bool GeddonInfernoTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_GEDDON);
    if (!boss)
        return false;

    if (!IsCreatureCastingSpell(boss, SPELL_GEDDON_INFERNO) && !boss->HasAura(SPELL_GEDDON_INFERNO))
        return false;

    return bot->GetDistance(boss) < 20.0f;
}

bool GeddonIgniteManaTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_GEDDON);
    if (!boss)
        return false;

    float maxRange = 0.0f;
    if (bot->getClass() == CLASS_PRIEST)
    {
        if ((bot->HasSpell(SPELL_DISPEL_MAGIC_R2) && bot->IsSpellReady(SPELL_DISPEL_MAGIC_R2)) ||
            (bot->HasSpell(SPELL_DISPEL_MAGIC_R1) && bot->IsSpellReady(SPELL_DISPEL_MAGIC_R1)))
            maxRange = 30.0f;
    }
    else if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(SPELL_CLEANSE) && bot->IsSpellReady(SPELL_CLEANSE))
    {
        maxRange = 40.0f;
    }

    if (maxRange <= 0.0f)
        return false;

    if (bot->HasMana() && bot->HasAura(SPELL_GEDDON_IGNITE_MANA))
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (!member->HasMana() || !member->HasAura(SPELL_GEDDON_IGNITE_MANA))
                continue;
            if (bot->IsWithinDistInMap(member, maxRange + 10.0f))
                return true;
        }
    }

    return false;
}

bool GeddonArmageddonTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_GEDDON);
    if (!boss)
        return false;

    bool const castingArmageddon = IsCreatureCastingSpell(boss, SPELL_GEDDON_ARMAGEDDON) || boss->HasAura(SPELL_GEDDON_ARMAGEDDON);
    if (!castingArmageddon && boss->GetHealthPercent() > 2.5f)
        return false;

    if (bot->getClass() == CLASS_WARRIOR)
    {
        if (!bot->HasAura(SPELL_LAST_STAND) && ai->CanCastSpell(SPELL_LAST_STAND, bot, 0))
            return true;
        if (ai->IsTank(bot) && !bot->HasAura(SPELL_SHIELD_WALL) && ai->CanCastSpell(SPELL_SHIELD_WALL, bot, 0))
            return true;
    }
    else if (bot->getClass() == CLASS_PALADIN && !bot->HasAura(SPELL_FORBEARANCE))
    {
        if (!bot->HasAura(SPELL_DIVINE_SHIELD) && ai->CanCastSpell(SPELL_DIVINE_SHIELD, bot, 0))
            return true;
        if (!bot->HasAura(SPELL_DIVINE_PROTECTION) && ai->CanCastSpell(SPELL_DIVINE_PROTECTION, bot, 0))
            return true;
    }
    else if (bot->getClass() == CLASS_MAGE)
    {
        if ((castingArmageddon || boss->GetHealthPercent() <= 1.5f) &&
            !bot->HasAura(SPELL_ICE_BLOCK) && !ai->HasAura("ice block", bot) &&
            ai->CanCastSpell("ice block", bot, 0))
            return true;
    }

    if (!ai->IsHeal(bot) && AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid())
        return true;

    return false;
}

bool MajordomoSummonReadyTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive() || bot->IsInCombat())
        return false;

    if (bot->GetMapId() != 409)
        return false;

    if (bot->GetGroup() && !ai->IsGroupLeader())
        return false;

    Creature* majordomo = FindNearestAliveCreature(bot, NPC_MC_MAJORDOMO, 60.0f);
    if (!majordomo || sServerFacade.IsHostileTo(bot, majordomo))
        return false;

    if (!majordomo->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP))
        return false;

    if (FindNearestAliveCreature(bot, NPC_MC_RAGNAROS, 100.0f))
        return false;

    return true;
}

bool RagnarosWrathSnapbackTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    if (!ai->IsTank(bot))
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_RAGNAROS);
    if (!boss || IsRagnarosSubmerged(boss))
        return false;

    Unit* victim = boss->GetVictim();
    if (!victim || !boss->CanReachWithMeleeAttack(victim))
        return true;

    if (IsPrimaryRagnarosTank(ai, bot) || victim == bot)
    {
        if (!boss->CanReachWithMeleeAttack(bot))
            return true;

        if (victim != bot)
            return AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid() || HasReadyTankTaunt(bot);
    }

    return false;
}

bool RagnarosOffTankStaggerTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    if (!ai->IsTank(bot) || IsPrimaryRagnarosTank(ai, bot))
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_RAGNAROS);
    if (!boss || IsRagnarosSubmerged(boss))
        return false;

    Unit* victim = boss->GetVictim();
    if (!victim || victim == bot || !boss->CanReachWithMeleeAttack(victim))
        return false;

    if (HasAliveSonOfFlameNear(ai, bot, 60.0f))
        return false;

    return bot->GetDistance(boss) < 16.0f;
}

bool RagnarosFlameSpreadTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    if (ai->IsTank(bot))
    {
        if (Creature* boss = FindBossInCombat(ai, NPC_MC_RAGNAROS))
        {
            if (boss->GetVictim() == bot)
                return false;
        }
    }

    if (bot->HasAura(SPELL_RAGNAROS_INTENSE_HEAT))
        return true;

    Creature* flame = FindNearestAliveCreature(bot, NPC_MC_FLAME_OF_RAGNAROS, 20.0f);
    return flame && bot->GetDistance(flame) < 11.0f;
}

bool RagnarosSonsOfFlameTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !bot->IsAlive())
        return false;

    Creature* son = FindNearestAliveCreature(bot, NPC_MC_SON_OF_FLAME, 80.0f);
    if (!son)
        return false;

    if (ai->IsHeal(bot))
        return bot->GetDistance(son) < 12.0f;

    Creature* ragnaros = FindBossInCombat(ai, NPC_MC_RAGNAROS);
    if (ai->IsTank(bot))
    {
        if (IsPrimaryRagnarosTank(ai, bot) && ragnaros && !IsRagnarosSubmerged(ragnaros))
            return false;

        if (Group* group = bot->GetGroup())
        {
            std::list<Unit*> units;
            MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, NPC_MC_SON_OF_FLAME, 80.0f);
            MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
            Cell::VisitAllObjects(bot, searcher, 80.0f, ai::IsInParallelBotSense());

            for (Unit* u : units)
            {
                if (!u || !u->IsAlive())
                    continue;

                if (Unit* v = u->GetVictim())
                {
                    if (v->IsPlayer() && PlayerbotAI::IsHeal(static_cast<Player*>(v)) && u->GetVictim() != bot)
                        return true;
                }

                if (u->GetVictim() == bot)
                {
                    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                    {
                        Player* member = ref->getSource();
                        if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                            continue;
                        if (PlayerbotAI::IsHeal(member) && u->IsWithinDistInMap(member, 14.0f))
                            return true;
                    }
                }
            }
        }
    }

    Unit* current = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return !current || !current->IsAlive() || current->GetEntry() != NPC_MC_SON_OF_FLAME;
}
