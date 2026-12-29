#include "playerbot/playerbot.h"
#include "MoltenCoreDungeonTriggers.h"
#include "Maps/BotSenseState.h"
#include "playerbot/ServerFacade.h"
#include "Spells/SpellMgr.h"
#include "Spells/SpellAuras.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"

#include <algorithm>
#include <vector>

using namespace ai;

namespace
{
    enum MoltenCoreEntryIds : uint32
    {
        NPC_MC_LUCIFRON             = 12118,
        NPC_MC_FLAMEWAKER_PROTECTOR = 12119,
        NPC_MC_MAGMADAR             = 11982,
        NPC_MC_GEHENNAS             = 12259,
        NPC_MC_FLAMEWAKER           = 11661,
        NPC_MC_GARR                 = 12057,
        NPC_MC_FIRESWORN            = 12099,
        NPC_MC_SHAZZRAH             = 12264,
        NPC_MC_GEDDON               = 12056,
        NPC_MC_SULFURON             = 12098,
        NPC_MC_FLAMEWAKER_PRIEST    = 11662,
        NPC_MC_GOLEMAGG             = 11988,
        NPC_MC_CORE_RAGER           = 11672,
        NPC_MC_MAJORDOMO            = 12018,
        NPC_MC_FLAMEWAKER_HEALER    = 11663,
        NPC_MC_FLAMEWAKER_ELITE     = 11664,
        NPC_MC_RAGNAROS             = 11502,
        NPC_MC_SON_OF_FLAME         = 12143,
        NPC_MC_FLAME_OF_RAGNAROS    = 13148,
    };

    enum MoltenCoreSpellIds : uint32
    {
        SPELL_LUCIFRON_IMPENDING_DOOM = 19702,
        SPELL_LUCIFRON_CURSE          = 19703,
        SPELL_PROTECTOR_DOMINATE_MIND = 20604,
        SPELL_PROTECTOR_DOMINATE_ALT  = 20740,

        SPELL_MAGMADAR_FRENZY        = 19451,
        SPELL_MAGMADAR_PANIC         = 19408,
        SPELL_TRANQUILIZING_SHOT     = 19801,
        SPELL_FEAR_WARD              = 6346,
        SPELL_TREMOR_TOTEM           = 8143,
        SPELL_BERSERKER_RAGE         = 18499,
        SPELL_BERSERKER_STANCE       = 2458,

        SPELL_GEHENNAS_CURSE         = 19716,
        SPELL_GEHENNAS_RAIN_OF_FIRE  = 19717,

        SPELL_GARR_MAGMA_SHACKLES    = 19496,
        SPELL_FIRESWORN_IMMOLATE_1   = 15732,
        SPELL_FIRESWORN_IMMOLATE_2   = 12742,
        SPELL_BANISH_R1              = 710,
        SPELL_BANISH_R2              = 18647,

        SPELL_SHAZZRAH_ARCANE_EXP    = 19712,
        SPELL_SHAZZRAH_CURSE         = 19713,
        SPELL_SHAZZRAH_DEADEN_MAGIC  = 19714,

        SPELL_GEDDON_INFERNO         = 19695,
        SPELL_GEDDON_IGNITE_MANA     = 19659,
        SPELL_GEDDON_LIVING_BOMB     = 20475,
        SPELL_GEDDON_ARMAGEDDON      = 20478,

        SPELL_PRIEST_DARK_MENDING    = 19775,
        SPELL_PRIEST_SW_PAIN_1       = 19776,
        SPELL_PRIEST_SW_PAIN_2       = 23952,
        SPELL_PRIEST_IMMOLATE        = 20294,

        SPELL_GOLEMAGG_MAGMA_SPLASH  = 13880,

        SPELL_MAJORDOMO_MAGIC_REFL   = 20619,
        SPELL_MAJORDOMO_IMMUNE_POLY  = 21087,
        SPELL_HEALER_SHADOW_BOLT_1   = 21077,
        SPELL_HEALER_SHADOW_BOLT_2   = 24668,
        SPELL_ELITE_FIREBALL_1       = 20420,
        SPELL_ELITE_FIREBALL_2       = 20793,

        SPELL_DISPEL_MAGIC_R1        = 527,
        SPELL_DISPEL_MAGIC_R2        = 988,
        SPELL_CLEANSE                = 4987,
        SPELL_BLESSING_OF_FREEDOM    = 1044,
        SPELL_REMOVE_LESSER_CURSE    = 475,
        SPELL_REMOVE_CURSE           = 2782,
        SPELL_PURGE_R1               = 370,
        SPELL_PURGE_R2               = 8012,

        SPELL_SHIELD_BLOCK           = 2565,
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

    bool PassesMcRaidTriggerGate(Player const* bot)
    {
        return sPlayerbotAIConfig.classicRaidMechanics && bot && bot->IsInWorld() &&
               !bot->IsBeingTeleported() && bot->IsAlive() && bot->GetMapId() == 409;
    }

    struct McDynamicObjectCheck
    {
        WorldObject const* center;
        uint32 spellId;
        float range;

        bool operator()(DynamicObject* dyn) const
        {
            return dyn && dyn->GetSpellId() == spellId && center->IsWithinDistInMap(dyn, range);
        }
    };

    std::vector<Creature*> FindAliveMcCreaturesSorted(Player* bot, uint32 entry, float maxRange)
    {
        std::vector<Creature*> out;
        if (!bot || !bot->IsInWorld())
            return out;

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());

        for (Unit* u : units)
        {
            Creature* c = dynamic_cast<Creature*>(u);
            if (c && c->IsAlive() && c->IsInWorld() && !c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
                out.push_back(c);
        }

        std::sort(out.begin(), out.end(), [](Creature const* a, Creature const* b)
        {
            return a->GetObjectGuid() < b->GetObjectGuid();
        });
        return out;
    }

    bool HasReadyInterruptForTarget(Player* bot, Unit const* target, bool physicalOnly = false)
    {
        if (!bot || !target)
            return false;

        float const dist = bot->GetDistance(target);
        static constexpr uint32 kMeleeInterrupts[] = {
            6552u, 6554u,               // Pummel
            72u, 1671u, 1672u,          // Shield Bash
            1766u, 1767u, 1768u, 1769u  // Kick
        };
        if (dist <= 12.0f)
        {
            for (uint32 id : kMeleeInterrupts)
                if (bot->HasSpell(id) && bot->IsSpellReady(id))
                    return true;
        }

        if (physicalOnly)
            return false;

        if (dist <= 32.0f && bot->HasSpell(2139) && bot->IsSpellReady(2139))
            return true;
        if (dist <= 22.0f)
        {
            for (uint32 id : { 10414u, 10413u, 10412u, 8046u, 8045u, 8044u, 8042u })
                if (bot->HasSpell(id) && bot->IsSpellReady(id))
                    return true;
        }
        if (dist <= 24.0f && bot->HasSpell(15487) && bot->IsSpellReady(15487))
            return true;

        return false;
    }

    bool HasReadyFriendlyMagicDispel(Player* bot, float& outRange)
    {
        outRange = 0.0f;
        if (!bot)
            return false;
        if (bot->getClass() == CLASS_PRIEST &&
            ((bot->HasSpell(SPELL_DISPEL_MAGIC_R2) && bot->IsSpellReady(SPELL_DISPEL_MAGIC_R2)) ||
             (bot->HasSpell(SPELL_DISPEL_MAGIC_R1) && bot->IsSpellReady(SPELL_DISPEL_MAGIC_R1))))
        {
            outRange = 30.0f;
            return true;
        }
        if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(SPELL_CLEANSE) && bot->IsSpellReady(SPELL_CLEANSE))
        {
            outRange = 40.0f;
            return true;
        }
        return false;
    }

    bool HasReadyOffensivePurge(Player* bot, float& outRange)
    {
        outRange = 0.0f;
        if (!bot)
            return false;
        if (bot->getClass() == CLASS_SHAMAN &&
            ((bot->HasSpell(SPELL_PURGE_R2) && bot->IsSpellReady(SPELL_PURGE_R2)) ||
             (bot->HasSpell(SPELL_PURGE_R1) && bot->IsSpellReady(SPELL_PURGE_R1))))
        {
            outRange = 30.0f;
            return true;
        }
        if (bot->getClass() == CLASS_PRIEST &&
            ((bot->HasSpell(SPELL_DISPEL_MAGIC_R2) && bot->IsSpellReady(SPELL_DISPEL_MAGIC_R2)) ||
             (bot->HasSpell(SPELL_DISPEL_MAGIC_R1) && bot->IsSpellReady(SPELL_DISPEL_MAGIC_R1))))
        {
            outRange = 30.0f;
            return true;
        }
        return false;
    }

    bool HasReadyDecurse(Player* bot, float& outRange)
    {
        outRange = 0.0f;
        if (!bot)
            return false;
        if (bot->getClass() == CLASS_MAGE && bot->HasSpell(SPELL_REMOVE_LESSER_CURSE) && bot->IsSpellReady(SPELL_REMOVE_LESSER_CURSE))
        {
            outRange = 30.0f;
            return true;
        }
        if (bot->getClass() == CLASS_DRUID && bot->HasSpell(SPELL_REMOVE_CURSE) && bot->IsSpellReady(SPELL_REMOVE_CURSE))
        {
            outRange = 30.0f;
            return true;
        }
        return false;
    }

    bool AnyGroupMemberHasAura(Player* bot, std::initializer_list<uint32> auraIds, float maxDist)
    {
        if (!bot)
            return false;
        for (uint32 id : auraIds)
            if (bot->HasAura(id))
                return true;

        Group* group = bot->GetGroup();
        if (!group)
            return false;

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            if (!bot->IsWithinDistInMap(m, maxDist))
                continue;
            for (uint32 id : auraIds)
                if (m->HasAura(id))
                    return true;
        }
        return false;
    }

    uint32 GetMcAuraStacks(Unit const* unit, uint32 spellId)
    {
        if (!unit || !spellId)
            return 0;
        if (SpellAuraHolder const* holder = unit->GetSpellAuraHolder(spellId))
            return holder->GetStackAmount();
        return 0;
    }

    bool IsBanished(Unit const* u)
    {
        return u && (u->HasAura(SPELL_BANISH_R2) || u->HasAura(SPELL_BANISH_R1));
    }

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

// --- 1. Lucifron (12118 + 2x 12119 Flamewaker Protector) ---
bool LucifronMindControlTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    for (Creature* prot : FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_PROTECTOR, 45.0f))
    {
        if (IsCreatureCastingSpell(prot, SPELL_PROTECTOR_DOMINATE_MIND) && HasReadyInterruptForTarget(bot, prot))
            return true;
    }

    float purgeRange = 0.0f;
    bool const canPurge = HasReadyOffensivePurge(bot, purgeRange);
    bool const canPoly = (bot->getClass() == CLASS_MAGE) &&
        ((bot->HasSpell(12826) && bot->IsSpellReady(12826)) || (bot->HasSpell(12825) && bot->IsSpellReady(12825)) ||
         (bot->HasSpell(12824) && bot->IsSpellReady(12824)) || (bot->HasSpell(118) && bot->IsSpellReady(118)));

    if (!canPurge && !canPoly)
        return false;

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
            continue;
        if (!m->HasAura(SPELL_PROTECTOR_DOMINATE_MIND) && !m->HasAura(SPELL_PROTECTOR_DOMINATE_ALT) && !sServerFacade.IsCharmed(m))
            continue;
        if (!sServerFacade.IsHostileTo(bot, m))
            continue;
        if (canPurge && bot->IsWithinDistInMap(m, purgeRange + 8.0f))
            return true;
        if (canPoly && !m->IsPolymorphed() && bot->IsWithinDistInMap(m, 34.0f))
            return true;
    }
    return false;
}

bool LucifronProtectorFocusTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || ai->IsHeal(bot))
        return false;

    std::vector<Creature*> prots = FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_PROTECTOR, 65.0f);
    Creature* boss = FindBossInCombat(ai, NPC_MC_LUCIFRON);

    if (ai->IsTank(bot))
    {
        if (IsPrimaryRagnarosTank(ai, bot) && boss)
            return boss->GetVictim() != bot;
        for (Creature* prot : prots)
        {
            if (prot->GetVictim() != bot && (!prot->GetVictim() || !prot->GetVictim()->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(prot->GetVictim()))))
                return true;
        }
        return false;
    }

    if (prots.empty())
        return false;

    Creature* best = prots.front();
    for (Creature* p : prots)
        if (p->GetHealth() < best->GetHealth())
            best = p;

    if (AI_VALUE(ObjectGuid, "current target") != best->GetObjectGuid())
        return true;

    if (!ai->IsRanged(bot) && best->GetVictim() && best->GetVictim() != bot && best->HasInArc(bot, M_PI_F * 0.65f) && bot->GetDistance(best) <= 8.0f)
        return true;

    return false;
}

bool LucifronCleanseTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    float decurseRange = 0.0f;
    if (HasReadyDecurse(bot, decurseRange) && AnyGroupMemberHasAura(bot, { SPELL_LUCIFRON_CURSE }, decurseRange + 10.0f))
        return true;

    float dispelRange = 0.0f;
    if (HasReadyFriendlyMagicDispel(bot, dispelRange) && AnyGroupMemberHasAura(bot, { SPELL_LUCIFRON_IMPENDING_DOOM }, dispelRange + 10.0f))
        return true;

    return false;
}

// --- 3. Gehennas (12259 + 2x 11661 Flamewaker) ---
bool GehennasDecurseTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    float range = 0.0f;
    return HasReadyDecurse(bot, range) && AnyGroupMemberHasAura(bot, { SPELL_GEHENNAS_CURSE }, range + 10.0f);
}

bool GehennasRainOfFireTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    if (bot->HasAura(SPELL_GEHENNAS_RAIN_OF_FIRE))
        return true;

    std::list<DynamicObject*> dyns;
    McDynamicObjectCheck check{ bot, SPELL_GEHENNAS_RAIN_OF_FIRE, 11.5f };
    MaNGOS::DynamicObjectListSearcher<McDynamicObjectCheck> searcher(dyns, check);
    Cell::VisitAllObjects(bot, searcher, 11.5f, ai::IsInParallelBotSense());
    return !dyns.empty();
}

bool GehennasAddFocusTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || ai->IsHeal(bot))
        return false;

    std::vector<Creature*> adds = FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER, 65.0f);
    Creature* boss = FindBossInCombat(ai, NPC_MC_GEHENNAS);

    if (ai->IsTank(bot))
    {
        if (IsPrimaryRagnarosTank(ai, bot) && boss)
            return boss->GetVictim() != bot;
        for (Creature* add : adds)
        {
            if (add->GetVictim() != bot && (!add->GetVictim() || !add->GetVictim()->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(add->GetVictim()))))
                return true;
            if (add->GetVictim() == bot)
            {
                if (Group* g = bot->GetGroup())
                {
                    for (GroupReference* ref = g->GetFirstMember(); ref; ref = ref->next())
                    {
                        Player* m = ref->getSource();
                        if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
                            PlayerbotAI::IsHeal(m) && add->IsWithinDistInMap(m, 13.0f))
                            return true;
                    }
                }
            }
        }
        return false;
    }

    if (adds.empty())
        return false;

    Creature* best = adds.front();
    for (Creature* a : adds)
        if (a->GetHealth() < best->GetHealth())
            best = a;

    return AI_VALUE(ObjectGuid, "current target") != best->GetObjectGuid();
}

// --- 4. Garr (12057 + 8x 12099 Firesworn) ---
bool GarrBanishFireswornTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || bot->getClass() != CLASS_WARLOCK)
        return false;

    uint32 const banishId = bot->HasSpell(SPELL_BANISH_R2) ? SPELL_BANISH_R2 : (bot->HasSpell(SPELL_BANISH_R1) ? SPELL_BANISH_R1 : 0);
    if (!banishId || !bot->IsSpellReady(banishId))
        return false;

    std::vector<Creature*> adds = FindAliveMcCreaturesSorted(bot, NPC_MC_FIRESWORN, 85.0f);
    if (adds.size() <= 1)
        return false;

    std::vector<Player*> warlocks;
    if (Group* g = bot->GetGroup())
    {
        for (GroupReference* ref = g->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) && m->getClass() == CLASS_WARLOCK)
                warlocks.push_back(m);
        }
    }
    else
    {
        warlocks.push_back(bot);
    }

    std::sort(warlocks.begin(), warlocks.end(), [](Player const* a, Player const* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
    auto it = std::find(warlocks.begin(), warlocks.end(), bot);
    if (it == warlocks.end())
        return false;

    size_t const myIdx = static_cast<size_t>(std::distance(warlocks.begin(), it));
    if (myIdx >= adds.size() - 1)
        return false;

    Creature* assigned = adds[adds.size() - 1 - myIdx];
    return assigned && !IsBanished(assigned);
}

bool GarrFireswornControlTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || ai->IsHeal(bot))
        return false;

    std::vector<Creature*> allAdds = FindAliveMcCreaturesSorted(bot, NPC_MC_FIRESWORN, 85.0f);
    std::vector<Creature*> unbanished;
    for (Creature* c : allAdds)
        if (!IsBanished(c))
            unbanished.push_back(c);

    // Non-tank melee step back from dying Firesworn (<16% HP) to dodge 19497 Eruption explosion.
    if (!ai->IsTank(bot) && !ai->IsRanged(bot))
    {
        for (Creature* c : unbanished)
        {
            if (c->GetHealthPercent() <= 16.0f && bot->GetDistance(c) < 13.5f)
                return true;
        }
    }

    Creature* boss = FindBossInCombat(ai, NPC_MC_GARR);
    if (ai->IsTank(bot))
    {
        if (IsPrimaryRagnarosTank(ai, bot) && boss)
            return boss->GetVictim() != bot;

        for (Creature* c : unbanished)
        {
            if (c->GetVictim() != bot && (!c->GetVictim() || !c->GetVictim()->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(c->GetVictim()))))
                return true;
            if (c->GetVictim() == bot && boss && c->GetDistance(boss) < 17.0f)
                return true;
        }
        return false;
    }

    if (!unbanished.empty())
    {
        Creature* focus = unbanished.front();
        if (!ai->IsRanged(bot) && focus->GetHealthPercent() <= 16.0f)
            return boss && AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid();
        return AI_VALUE(ObjectGuid, "current target") != focus->GetObjectGuid();
    }

    return boss && AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid();
}

bool GarrDispelTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(SPELL_BLESSING_OF_FREEDOM) && bot->IsSpellReady(SPELL_BLESSING_OF_FREEDOM))
    {
        if (AnyGroupMemberHasAura(bot, { SPELL_GARR_MAGMA_SHACKLES }, 35.0f))
            return true;
    }

    float range = 0.0f;
    return HasReadyFriendlyMagicDispel(bot, range) &&
           AnyGroupMemberHasAura(bot, { SPELL_GARR_MAGMA_SHACKLES, SPELL_FIRESWORN_IMMOLATE_1, SPELL_FIRESWORN_IMMOLATE_2 }, range + 10.0f);
}

// --- 5. Shazzrah (12264) ---
bool ShazzrahBlinkSnapbackTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_SHAZZRAH);
    if (!boss)
        boss = FindNearestAliveCreature(bot, NPC_MC_SHAZZRAH, 65.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    if (ai->IsTank(bot))
    {
        Unit* v = boss->GetVictim();
        bool const tankedByTank = v && v->IsPlayer() && PlayerbotAI::IsTank(static_cast<Player*>(v));
        if (!tankedByTank || (IsPrimaryRagnarosTank(ai, bot) && v != bot))
            return true;
        return false;
    }

    if ((ai->IsRanged(bot) || ai->IsHeal(bot)) && bot->GetDistance(boss) < 13.0f)
        return true;

    return false;
}

bool ShazzrahPurgeTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    float range = 0.0f;
    if (!HasReadyOffensivePurge(bot, range))
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_SHAZZRAH);
    return boss && boss->HasAura(SPELL_SHAZZRAH_DEADEN_MAGIC) && bot->IsWithinDistInMap(boss, range + 10.0f);
}

bool ShazzrahDecurseTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    float range = 0.0f;
    return HasReadyDecurse(bot, range) && AnyGroupMemberHasAura(bot, { SPELL_SHAZZRAH_CURSE }, range + 10.0f);
}

bool ShazzrahMeleeEvadeTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || ai->IsTank(bot) || ai->IsRanged(bot) || ai->IsHeal(bot))
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_SHAZZRAH);
    if (!boss || bot->GetDistance(boss) >= 13.5f)
        return false;

    return IsCreatureCastingSpell(boss, SPELL_SHAZZRAH_ARCANE_EXP) ||
           (bot->HasAura(SPELL_SHAZZRAH_CURSE) && bot->GetHealthPercent() < 65.0f) ||
           bot->GetHealthPercent() < 45.0f;
}

// --- 7. Sulfuron Harbinger (12098 + 4x 11662 Flamewaker Priest) ---
bool SulfuronInterruptHealTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    for (Creature* priest : FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_PRIEST, 45.0f))
    {
        if (IsCreatureCastingSpell(priest, SPELL_PRIEST_DARK_MENDING) && HasReadyInterruptForTarget(bot, priest))
            return true;
    }
    return false;
}

bool SulfuronPriestFocusTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || ai->IsHeal(bot))
        return false;

    std::vector<Creature*> priests = FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_PRIEST, 75.0f);
    Creature* boss = FindBossInCombat(ai, NPC_MC_SULFURON);

    if (priests.empty())
        return !ai->IsTank(bot) && boss && AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid();

    Creature* focus = priests.front();
    for (Creature* p : priests)
        if (p->GetHealth() < focus->GetHealth())
            focus = p;

    if (ai->IsTank(bot))
    {
        if (IsPrimaryRagnarosTank(ai, bot) && boss)
            return boss->GetVictim() != bot;

        for (Creature* p : priests)
        {
            if (p->GetVictim() != bot && (!p->GetVictim() || !p->GetVictim()->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(p->GetVictim()))))
                return true;
        }
        if (focus->GetVictim() == bot && priests.size() > 1)
        {
            for (Creature* other : priests)
                if (other != focus && focus->GetDistance(other) < 16.0f)
                    return true;
        }
        return false;
    }

    return AI_VALUE(ObjectGuid, "current target") != focus->GetObjectGuid();
}

bool SulfuronDispelTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    float range = 0.0f;
    return HasReadyFriendlyMagicDispel(bot, range) &&
           AnyGroupMemberHasAura(bot, { SPELL_PRIEST_SW_PAIN_1, SPELL_PRIEST_SW_PAIN_2, SPELL_PRIEST_IMMOLATE }, range + 10.0f);
}

// --- 8. Golemagg the Incinerator (11988 + 2x 11672 Core Rager) ---
bool GolemaggBossFocusTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || ai->IsTank(bot) || ai->IsHeal(bot))
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_GOLEMAGG);
    if (!boss)
        boss = FindNearestAliveCreature(bot, NPC_MC_GOLEMAGG, 75.0f);
    if (!boss || !boss->IsInCombat())
        return false;

    return AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid();
}

bool GolemaggRagerOfftankTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || !ai->IsTank(bot))
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_GOLEMAGG);
    if (!boss)
        boss = FindNearestAliveCreature(bot, NPC_MC_GOLEMAGG, 75.0f);

    if (IsPrimaryRagnarosTank(ai, bot))
        return boss && boss->IsInCombat() && boss->GetVictim() != bot;

    std::vector<Creature*> ragers = FindAliveMcCreaturesSorted(bot, NPC_MC_CORE_RAGER, 80.0f);
    if (ragers.empty())
        return false;

    std::vector<Player*> ots;
    if (Group* g = bot->GetGroup())
    {
        for (GroupReference* ref = g->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
                PlayerbotAI::IsTank(m) && !IsPrimaryRagnarosTank(ai, m))
                ots.push_back(m);
        }
    }
    if (ots.empty())
        ots.push_back(bot);
    std::sort(ots.begin(), ots.end(), [](Player const* a, Player const* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });

    auto it = std::find(ots.begin(), ots.end(), bot);
    size_t const idx = (it != ots.end()) ? static_cast<size_t>(std::distance(ots.begin(), it)) : 0;
    Creature* assigned = ragers[idx % ragers.size()];

    if (assigned->GetVictim() != bot)
        return true;
    if (boss && assigned->GetDistance(boss) < 20.0f)
        return true;

    return false;
}

bool GolemaggTankAndMeleeTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    Creature* boss = FindBossInCombat(ai, NPC_MC_GOLEMAGG);
    if (!boss)
        return false;

    if (ai->IsTank(bot))
    {
        if (boss->GetVictim() != bot)
            return false;
        if (GetMcAuraStacks(bot, SPELL_GOLEMAGG_MAGMA_SPLASH) < 6 && boss->GetHealthPercent() > 11.0f && bot->GetHealthPercent() > 45.0f)
            return false;
        if (bot->getClass() == CLASS_WARRIOR)
        {
            return (bot->HasSpell(SPELL_SHIELD_BLOCK) && bot->IsSpellReady(SPELL_SHIELD_BLOCK)) ||
                   (!bot->HasAura(SPELL_SHIELD_WALL) && bot->HasSpell(SPELL_SHIELD_WALL) && bot->IsSpellReady(SPELL_SHIELD_WALL)) ||
                   (!bot->HasAura(SPELL_LAST_STAND) && bot->HasSpell(SPELL_LAST_STAND) && bot->IsSpellReady(SPELL_LAST_STAND));
        }
        return false;
    }

    if (!ai->IsRanged(bot) && !ai->IsHeal(bot))
        return boss->GetHealthPercent() <= 11.0f && bot->GetDistance(boss) < 14.5f;

    return false;
}

// --- 9. Majordomo Executus (12018 + 4x 11663 Healer + 4x 11664 Elite) ---
bool MajordomoStartFightTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || ai->HasStrategy("majordomo", BotState::BOT_STATE_COMBAT))
        return false;

    std::list<ObjectGuid> const& attackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("attackers")->Get();
    for (ObjectGuid const& guid : attackers)
    {
        Creature* c = ai->GetCreature(guid);
        if (!c || !c->IsAlive() || !sServerFacade.IsHostileTo(bot, c))
            continue;
        uint32 const e = c->GetEntry();
        if (e == NPC_MC_MAJORDOMO || e == NPC_MC_FLAMEWAKER_HEALER || e == NPC_MC_FLAMEWAKER_ELITE)
            return true;
    }
    return false;
}

bool MajordomoEndFightTrigger::IsActive()
{
    if (!ai->HasStrategy("majordomo", BotState::BOT_STATE_COMBAT))
        return false;

    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || !ai->IsStateActive(BotState::BOT_STATE_COMBAT))
        return true;

    Creature* majordomo = FindNearestAliveCreature(bot, NPC_MC_MAJORDOMO, 100.0f);
    if (majordomo && (!sServerFacade.IsHostileTo(bot, majordomo) || majordomo->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PLAYER)))
    {
        bool anyHostileAdd = false;
        for (Creature* h : FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_HEALER, 85.0f))
            if (sServerFacade.IsHostileTo(bot, h) && h->IsInCombat())
                anyHostileAdd = true;
        if (!anyHostileAdd)
        {
            for (Creature* e : FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_ELITE, 85.0f))
                if (sServerFacade.IsHostileTo(bot, e) && e->IsInCombat())
                    anyHostileAdd = true;
        }
        if (!anyHostileAdd)
            return true;
    }
    return false;
}

bool MajordomoReflectStopCastTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    Spell const* curSpell = bot->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!curSpell)
        curSpell = bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL);

    if (curSpell && curSpell->m_spellInfo && !IsPositiveSpell(curSpell->m_spellInfo) &&
        (curSpell->m_spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC || curSpell->m_spellInfo->School != SPELL_SCHOOL_NORMAL))
    {
        Unit* castTarget = curSpell->m_targets.getUnitTarget();
        if (!castTarget)
            castTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (castTarget && castTarget->HasAura(SPELL_MAJORDOMO_MAGIC_REFL))
            return true;
    }

    if (ai->IsRanged(bot) && bot->getClass() != CLASS_HUNTER && !ai->IsHeal(bot))
    {
        Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (target && target->IsAlive() && target->HasAura(SPELL_MAJORDOMO_MAGIC_REFL) &&
            bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED) &&
            !bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
        {
            return true;
        }
    }

    return false;
}

bool MajordomoPolymorphHealerTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || bot->getClass() != CLASS_MAGE)
        return false;

    uint32 const polyId = bot->HasSpell(12826) ? 12826u : (bot->HasSpell(12825) ? 12825u : (bot->HasSpell(12824) ? 12824u : (bot->HasSpell(118) ? 118u : 0u)));
    if (!polyId || !bot->IsSpellReady(polyId))
        return false;

    std::vector<Creature*> healers;
    for (Creature* h : FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_HEALER, 85.0f))
    {
        if (sServerFacade.IsHostileTo(bot, h) && !h->HasAura(SPELL_MAJORDOMO_IMMUNE_POLY))
            healers.push_back(h);
    }
    if (healers.size() <= 1)
        return false;

    std::vector<Player*> mages;
    if (Group* g = bot->GetGroup())
    {
        for (GroupReference* ref = g->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) && m->getClass() == CLASS_MAGE)
                mages.push_back(m);
        }
    }
    else
    {
        mages.push_back(bot);
    }

    std::sort(mages.begin(), mages.end(), [](Player const* a, Player const* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
    auto it = std::find(mages.begin(), mages.end(), bot);
    if (it == mages.end())
        return false;

    size_t const myIdx = static_cast<size_t>(std::distance(mages.begin(), it));
    if (myIdx >= healers.size() - 1)
        return false;

    Creature* assigned = healers[healers.size() - 1 - myIdx];
    return assigned && !assigned->IsPolymorphed() && !assigned->HasAura(SPELL_MAJORDOMO_MAGIC_REFL);
}

bool MajordomoTargetPriorityTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot))
        return false;

    std::vector<Creature*> healers = FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_HEALER, 85.0f);
    std::vector<Creature*> elites = FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_ELITE, 85.0f);

    for (Creature* h : healers)
    {
        if (!h->IsPolymorphed() &&
            (IsCreatureCastingSpell(h, SPELL_HEALER_SHADOW_BOLT_1) || IsCreatureCastingSpell(h, SPELL_HEALER_SHADOW_BOLT_2)) &&
            HasReadyInterruptForTarget(bot, h, h->HasAura(SPELL_MAJORDOMO_MAGIC_REFL)))
            return true;
    }
    for (Creature* e : elites)
    {
        if ((IsCreatureCastingSpell(e, SPELL_ELITE_FIREBALL_1) || IsCreatureCastingSpell(e, SPELL_ELITE_FIREBALL_2)) &&
            HasReadyInterruptForTarget(bot, e, e->HasAura(SPELL_MAJORDOMO_MAGIC_REFL)))
            return true;
    }

    if (ai->IsTank(bot) || ai->IsHeal(bot))
        return false;

    Creature* bestTarget = nullptr;
    for (Creature* h : healers)
    {
        if (!sServerFacade.IsHostileTo(bot, h) || h->IsPolymorphed())
            continue;
        if (!bestTarget || h->GetHealth() < bestTarget->GetHealth())
            bestTarget = h;
    }
    if (!bestTarget)
    {
        for (Creature* e : elites)
        {
            if (!sServerFacade.IsHostileTo(bot, e))
                continue;
            if (!bestTarget || e->GetHealth() < bestTarget->GetHealth())
                bestTarget = e;
        }
    }
    if (!bestTarget)
    {
        for (Creature* h : healers)
        {
            if (!sServerFacade.IsHostileTo(bot, h))
                continue;
            bestTarget = h;
            break;
        }
    }

    return bestTarget && AI_VALUE(ObjectGuid, "current target") != bestTarget->GetObjectGuid();
}

bool MajordomoTankControlTrigger::IsActive()
{
    if (!PassesMcRaidTriggerGate(bot) || !ai->IsTank(bot))
        return false;

    Creature* majordomo = FindNearestAliveCreature(bot, NPC_MC_MAJORDOMO, 85.0f);
    if (IsPrimaryRagnarosTank(ai, bot))
    {
        return majordomo && sServerFacade.IsHostileTo(bot, majordomo) &&
               !majordomo->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PLAYER) &&
               majordomo->GetVictim() != bot;
    }

    for (Creature* e : FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_ELITE, 85.0f))
    {
        if (!sServerFacade.IsHostileTo(bot, e))
            continue;
        Unit* v = e->GetVictim();
        if (!v || !v->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(v)))
            return true;
    }
    for (Creature* h : FindAliveMcCreaturesSorted(bot, NPC_MC_FLAMEWAKER_HEALER, 85.0f))
    {
        if (!sServerFacade.IsHostileTo(bot, h) || h->IsPolymorphed())
            continue;
        Unit* v = h->GetVictim();
        if (v && v->IsPlayer() && PlayerbotAI::IsHeal(static_cast<Player*>(v)))
            return true;
    }
    return false;
}
