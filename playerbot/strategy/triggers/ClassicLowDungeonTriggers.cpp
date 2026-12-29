#include "playerbot/playerbot.h"
#include "ClassicLowDungeonTriggers.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Groups/Group.h"
#include "Spells/Spell.h"
#include <cmath>

using namespace ai;

namespace
{
    inline bool IsLowMap(Player const* bot, uint32 mapId)
    {
        return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == mapId;
    }

    inline bool IsBotStunned(Player const* bot)
    {
        return !bot || bot->hasUnitState(UNIT_STAT_STUNNED) || bot->HasAuraType(SPELL_AURA_MOD_STUN) || bot->HasAura(6432);
    }

    Creature* FindLowCreature(Player* bot, uint32 entry, float range, bool hostileOnly = false)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, range);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        Creature* best = nullptr;
        float bestDist = FLT_MAX;
        for (Unit* u : units)
        {
            if (!u || !u->IsAlive())
                continue;
            if (hostileOnly && !bot->CanAttack(u))
                continue;
            float const d = bot->GetDistance(u);
            if (d < bestDist)
            {
                bestDist = d;
                best = static_cast<Creature*>(u);
            }
        }
        return best;
    }

    Creature* FindNearestLowAdd(Player* bot, std::initializer_list<uint32> entries, float range, bool requireInCombat = false, bool hostileOnly = true)
    {
        Creature* best = nullptr;
        float bestDist = FLT_MAX;
        for (uint32 entry : entries)
        {
            if (!bot || !bot->IsInWorld())
                break;
            std::list<Unit*> units;
            MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, range);
            MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
            Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
            for (Unit* u : units)
            {
                if (!u || !u->IsAlive())
                    continue;
                if (u->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE_TO_PLAYER))
                    continue;
                if (hostileOnly && !bot->CanAttack(u))
                    continue;
                if (requireInCombat && !u->IsInCombat())
                    continue;
                float const d = bot->GetDistance(u);
                if (d < bestDist)
                {
                    bestDist = d;
                    best = static_cast<Creature*>(u);
                }
            }
        }
        return best;
    }

    Creature* FindUnstealthedBlackguard(Player* bot, float range)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, 636 /*Defias Blackguard*/, range);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        Creature* bestOnHealer = nullptr;
        float bestHealerDist = FLT_MAX;
        Creature* bestAny = nullptr;
        float bestAnyDist = FLT_MAX;
        for (Unit* u : units)
        {
            if (!u || !u->IsAlive() || !bot->CanAttack(u))
                continue;
            if (u->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE_TO_PLAYER))
                continue;
            if (u->HasAura(6408) || u->HasAura(8874) || u->HasStealthAura())
                continue;
            float const d = bot->GetDistance(u);
            Player* victimPlayer = dynamic_cast<Player*>(u->GetVictim());
            if (victimPlayer && PlayerbotAI::IsHeal(victimPlayer))
            {
                if (d < bestHealerDist)
                {
                    bestHealerDist = d;
                    bestOnHealer = static_cast<Creature*>(u);
                }
            }
            if (d < bestAnyDist)
            {
                bestAnyDist = d;
                bestAny = static_cast<Creature*>(u);
            }
        }
        return bestOnHealer ? bestOnHealer : bestAny;
    }

    bool IsBossCastingAny(Creature const* boss, std::initializer_list<uint32> spellIds, bool includeChanneled = false)
    {
        if (!boss || !boss->IsAlive())
            return false;
        if (Spell const* sp = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        {
            if (sp->m_spellInfo)
            {
                for (uint32 id : spellIds)
                    if (sp->m_spellInfo->Id == id)
                        return true;
            }
        }
        if (includeChanneled)
        {
            if (Spell const* sp = boss->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
            {
                if (sp->m_spellInfo)
                {
                    for (uint32 id : spellIds)
                        if (sp->m_spellInfo->Id == id)
                            return true;
                }
            }
        }
        return false;
    }

    Creature* FindAnyCastingEntry(Player* bot, std::initializer_list<uint32> entries, std::initializer_list<uint32> spellIds, float range, bool includeChanneled = false)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        for (uint32 entry : entries)
        {
            std::list<Unit*> units;
            MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, range);
            MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
            Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
            for (Unit* u : units)
            {
                if (!u || !u->IsAlive() || !bot->CanAttack(u))
                    continue;
                Creature* c = static_cast<Creature*>(u);
                if (IsBossCastingAny(c, spellIds, includeChanneled))
                    return c;
            }
        }
        return nullptr;
    }

    bool HasReadyLowInterrupt(Player* bot)
    {
        if (!bot || IsBotStunned(bot))
            return false;
        static constexpr uint32 kInterrupts[] = {
            6554u, 6552u,                                           // Pummel
            1672u, 1671u, 72u,                                      // Shield Bash
            1769u, 1768u, 1767u, 1766u,                             // Kick
            2139u,                                                  // Counterspell
            10414u, 10413u, 10412u, 8046u, 8045u, 8044u, 8042u,     // Earth Shock
            15487u                                                  // Silence
        };
        for (uint32 id : kInterrupts)
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                return true;
        }
        return false;
    }

    bool HasReadyLowTaunt(Player* bot)
    {
        if (!bot || IsBotStunned(bot))
            return false;
        for (uint32 id : { 355u /*Taunt*/, 6795u /*Growl*/, 694u /*Mocking Blow*/ })
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                return true;
        }
        return false;
    }

    bool HasReadyLowTankMitigation(Player* bot)
    {
        if (!bot || IsBotStunned(bot))
            return false;
        if (bot->getClass() == CLASS_WARRIOR)
        {
            if (bot->HasSpell(2565) && !bot->HasAura(2565) && sServerFacade.IsSpellReady(bot, 2565))
                return true;
            if (bot->GetHealthPercent() < 45.0f)
            {
                for (uint32 id : { 871u /*Shield Wall*/, 12975u /*Last Stand*/ })
                    if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                        return true;
            }
        }
        else if (bot->getClass() == CLASS_DRUID)
        {
            for (uint32 id : { 22812u /*Barkskin*/, 22842u /*Frenzied Regen*/ })
                if (bot->HasSpell(id) && !bot->HasAura(id) && sServerFacade.IsSpellReady(bot, id))
                    return true;
        }
        return false;
    }

    bool HasReadyLowDisarmedThreat(Player* bot)
    {
        if (!bot || IsBotStunned(bot))
            return false;
        if (bot->getClass() == CLASS_WARRIOR)
        {
            for (uint32 id : { 355u /*Taunt*/, 2565u /*Shield Block*/, 6572u /*Revenge*/, 6343u /*Thunder Clap*/, 1160u /*Demoralizing Shout*/ })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                    return true;
        }
        return HasReadyLowTaunt(bot);
    }

    bool HasPartyAura(Player* bot, std::initializer_list<uint32> auraIds, float maxRange = 35.0f)
    {
        if (!bot)
            return false;
        Group* group = bot->GetGroup();
        if (!group)
        {
            for (uint32 id : auraIds)
                if (bot->HasAura(id))
                    return true;
            return false;
        }
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            if (bot->GetDistance(m) > maxRange)
                continue;
            for (uint32 id : auraIds)
                if (m->HasAura(id))
                    return true;
        }
        return false;
    }

    bool CanLowDecurse(Player* bot)
    {
        if (!bot || IsBotStunned(bot))
            return false;
        uint8 const cls = bot->getClass();
        if (cls == CLASS_MAGE && bot->HasSpell(475) && sServerFacade.IsSpellReady(bot, 475))
            return true;
        if (cls == CLASS_DRUID && bot->HasSpell(2782) && sServerFacade.IsSpellReady(bot, 2782))
            return true;
        return false;
    }

    bool CanLowDispelMagic(Player* bot)
    {
        if (!bot || IsBotStunned(bot))
            return false;
        uint8 const cls = bot->getClass();
        if (cls == CLASS_PRIEST)
        {
            uint32 const id = bot->HasSpell(988) ? 988u : (bot->HasSpell(527) ? 527u : 0u);
            return id && sServerFacade.IsSpellReady(bot, id);
        }
        if (cls == CLASS_PALADIN && bot->HasSpell(4987))
            return sServerFacade.IsSpellReady(bot, 4987);
        return false;
    }

    bool CanLowCleansePoison(Player* bot)
    {
        if (!bot || IsBotStunned(bot))
            return false;
        uint8 const cls = bot->getClass();
        if (cls == CLASS_DRUID)
        {
            uint32 const id = bot->HasSpell(2893) ? 2893u : (bot->HasSpell(8946) ? 8946u : 0u);
            return id && sServerFacade.IsSpellReady(bot, id);
        }
        if (cls == CLASS_PALADIN)
        {
            uint32 const id = bot->HasSpell(4987) ? 4987u : (bot->HasSpell(1152) ? 1152u : 0u);
            return id && sServerFacade.IsSpellReady(bot, id);
        }
        if (cls == CLASS_SHAMAN)
        {
            if (bot->HasSpell(526) && sServerFacade.IsSpellReady(bot, 526))
                return true;
            if (bot->HasSpell(8166) && sServerFacade.IsSpellReady(bot, 8166) && FindLowCreature(bot, 5923 /*Poison Cleansing Totem*/, 28.0f) == nullptr)
                return true;
        }
        return false;
    }

    bool CanLowPurge(Player* bot)
    {
        if (!bot || IsBotStunned(bot))
            return false;
        uint8 const cls = bot->getClass();
        if (cls == CLASS_SHAMAN)
        {
            uint32 const id = bot->HasSpell(8012) ? 8012u : (bot->HasSpell(370) ? 370u : 0u);
            return id && sServerFacade.IsSpellReady(bot, id);
        }
        if (cls == CLASS_PRIEST)
        {
            uint32 const id = bot->HasSpell(988) ? 988u : (bot->HasSpell(527) ? 527u : 0u);
            return id && sServerFacade.IsSpellReady(bot, id);
        }
        return false;
    }

    bool CanLowFearCounter(Player* bot)
    {
        if (!bot)
            return false;
        uint8 const cls = bot->getClass();
        if (cls == CLASS_SHAMAN && !IsBotStunned(bot) && bot->HasSpell(8143) && sServerFacade.IsSpellReady(bot, 8143))
            return FindLowCreature(bot, 5913 /*Tremor Totem*/, 28.0f) == nullptr;
        if (cls == CLASS_PRIEST && !IsBotStunned(bot) && bot->HasSpell(6346) && sServerFacade.IsSpellReady(bot, 6346))
        {
            Group* group = bot->GetGroup();
            if (group)
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
                        PlayerbotAI::IsTank(m) && bot->GetDistance(m) <= 30.0f && !m->HasAura(6346))
                        return true;
                }
            }
            return !bot->HasAura(6346);
        }
        if (cls == CLASS_WARRIOR && !IsBotStunned(bot) && bot->HasSpell(18499) && !bot->HasAura(18499) && sServerFacade.IsSpellReady(bot, 18499))
            return true;
        return false;
    }

    bool CanPaladinFreedomTank(Player* bot)
    {
        if (!bot || IsBotStunned(bot) || bot->getClass() != CLASS_PALADIN || !bot->HasSpell(1044) || !sServerFacade.IsSpellReady(bot, 1044))
            return false;
        Group* group = bot->GetGroup();
        if (!group)
            return (bot->HasAura(8142) || sServerFacade.IsInRoots(bot)) && !bot->HasAura(1044);
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 30.0f)
                continue;
            if (PlayerbotAI::IsTank(m) && (m->HasAura(8142) || sServerFacade.IsInRoots(m)) && !m->HasAura(1044))
                return true;
        }
        return false;
    }

    bool IsUnsnaredFleeCandidate(Creature const* c)
    {
        if (!c || !c->IsAlive() || !c->IsInCombat() || c->GetHealthPercent() > 25.0f)
            return false;
        if (c->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED) ||
            c->HasAuraType(SPELL_AURA_MOD_ROOT) ||
            c->HasAuraType(SPELL_AURA_MOD_STUN))
            return false;
        return true;
    }

    bool CanLowSnareTarget(Player* bot, Creature* target)
    {
        if (!bot || !target || IsBotStunned(bot) || !IsUnsnaredFleeCandidate(target))
            return false;
        float const dist = bot->GetDistance(target);
        switch (bot->getClass())
        {
            case CLASS_WARRIOR:
                if (dist <= 7.5f)
                {
                    for (uint32 id : { 7373u, 7372u, 1715u /*Hamstring*/ })
                        if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                            return true;
                }
                break;
            case CLASS_HUNTER:
                if (dist >= 8.0f && dist <= 35.0f && bot->HasSpell(5116 /*Concussive Shot*/) && sServerFacade.IsSpellReady(bot, 5116))
                    return true;
                if (dist <= 7.5f)
                {
                    for (uint32 id : { 14268u, 14267u, 2974u /*Wing Clip*/ })
                        if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                            return true;
                }
                break;
            case CLASS_MAGE:
                if (dist <= 30.0f && bot->HasSpell(116 /*Frostbolt R1*/) && sServerFacade.IsSpellReady(bot, 116))
                    return true;
                break;
            case CLASS_SHAMAN:
                if (dist <= 20.0f)
                {
                    for (uint32 id : { 8058u, 8056u /*Frost Shock*/ })
                        if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                            return true;
                }
                if (dist <= 10.0f && bot->HasSpell(2484 /*Earthbind Totem*/) && sServerFacade.IsSpellReady(bot, 2484))
                    return true;
                break;
            case CLASS_ROGUE:
                if (dist <= 7.0f)
                {
                    if (bot->HasSpell(408 /*Kidney Shot*/) && bot->GetComboPoints() > 0 &&
                        bot->GetComboTargetGuid() == target->GetObjectGuid() && sServerFacade.IsSpellReady(bot, 408))
                        return true;
                    if (target->GetHealthPercent() <= 16.0f || target->hasUnitState(UNIT_STAT_FLEEING))
                    {
                        for (uint32 id : { 8629u, 1777u, 1776u /*Gouge*/ })
                            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                                return true;
                    }
                }
                break;
            case CLASS_DRUID:
                if (dist >= 8.0f && dist <= 25.0f && bot->HasSpell(16979 /*Feral Charge*/) && sServerFacade.IsSpellReady(bot, 16979))
                    return true;
                if (dist <= 30.0f && !bot->IsShapeShifted())
                {
                    for (uint32 id : { 5195u, 1062u, 339u /*Entangling Roots*/ })
                        if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                            return true;
                }
                break;
            default:
                break;
        }
        return false;
    }

    Creature* FindSnarableCandidate(Player* bot, std::initializer_list<uint32> entries, float range = 35.0f)
    {
        for (uint32 entry : entries)
        {
            Creature* c = FindLowCreature(bot, entry, range, true);
            if (c && CanLowSnareTarget(bot, c))
                return c;
        }
        return nullptr;
    }

    bool IsNonTankVictim(Creature const* boss, Player const* selfBot)
    {
        if (!boss || !boss->IsInCombat())
            return false;
        Unit* victim = boss->GetVictim();
        if (!victim || victim == selfBot)
            return false;
        if (Player* p = dynamic_cast<Player*>(victim))
            return !PlayerbotAI::IsTank(p);
        return true;
    }

    bool ShouldTankTauntOffNonTank(Player* bot, Creature* mob)
    {
        return mob && PlayerbotAI::IsTank(bot) && HasReadyLowTaunt(bot) && IsNonTankVictim(mob, bot);
    }

    bool ShouldDpsSwitchToTarget(PlayerbotAI* ai, Player* bot, Creature* target)
    {
        if (!target || PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot))
            return false;
        AiObjectContext* context = ai->GetAiObjectContext();
        return AI_VALUE(ObjectGuid, "current target") != target->GetObjectGuid();
    }

    bool IsNatureOnlyCaster(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot || PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot))
            return false;
        uint8 const cls = bot->getClass();
        if (cls == CLASS_SHAMAN && ai->IsRanged(bot))
            return true;
        if (cls == CLASS_DRUID && ai->IsRanged(bot) &&
            bot->GetShapeshiftForm() != FORM_BEAR &&
            bot->GetShapeshiftForm() != FORM_DIREBEAR &&
            bot->GetShapeshiftForm() != FORM_CAT)
            return true;
        return false;
    }

    bool IsBotTooCloseToAlly(Player* bot, float minDist)
    {
        Group* group = bot->GetGroup();
        if (!group)
            return false;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            if (bot->GetDistance(m) < minDist)
                return true;
        }
        return false;
    }

    Player* FindCharmedPartyMember(Player* bot, uint32 charmSpellId, float maxRange = 35.0f)
    {
        Group* group = bot->GetGroup();
        if (!group)
            return nullptr;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            if (bot->GetDistance(m) > maxRange)
                continue;
            if (m->HasAura(charmSpellId) || sServerFacade.IsCharmed(m))
                return m;
        }
        return nullptr;
    }
}

bool LowStartBossTrigger::IsActive()
{
    if (!IsLowMap(bot, m_mapId))
        return false;
    if (ai->HasStrategy(m_bossStrat, BotState::BOT_STATE_COMBAT))
        return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    std::list<ObjectGuid> const attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& g : attackers)
    {
        Unit* u = ai->GetUnit(g);
        if (!u)
            continue;
        uint32 const entry = u->GetEntry();
        for (uint32 expected : m_entries)
        {
            if (entry == expected)
                return true;
        }
    }
    return false;
}

// 1. Ragefire Chasm (Map 389)
bool RfcTaragamanTauntTrigger::IsActive()
{
    if (!IsLowMap(bot, 389) || !PlayerbotAI::IsTank(bot) || IsBotStunned(bot))
        return false;
    if (Creature* taragaman = FindLowCreature(bot, 11520, 45.0f, true))
    {
        if (taragaman->IsInCombat())
        {
            if (taragaman->GetVictim() != bot && HasReadyLowTaunt(bot))
                return true;
            if (bot->GetDistance(taragaman) > ATTACK_DISTANCE + 1.5f && !sServerFacade.isMoving(bot))
                return true;
        }
    }
    return ShouldTankTauntOffNonTank(bot, FindLowCreature(bot, 11517, 40.0f, true));
}

bool RfcTaragamanPositionTrigger::IsActive()
{
    if (!IsLowMap(bot, 389) || PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot) || !ai->IsMelee(bot))
        return false;
    if (sServerFacade.isMoving(bot))
        return false;
    if (Creature* taragaman = FindLowCreature(bot, 11520, 25.0f, true))
    {
        if (taragaman->IsInCombat() && bot->GetHealthPercent() < 40.0f && bot->GetDistance(taragaman) < 11.0f)
            return true;
    }
    if (Creature* oggleflint = FindLowCreature(bot, 11517, 15.0f, true))
    {
        if (oggleflint->IsInCombat() && bot->GetDistance(oggleflint) <= 10.0f && oggleflint->HasInArc(bot, M_PI_F * 0.65f))
            return true;
    }
    return false;
}

bool RfcJergoshInterruptTrigger::IsActive()
{
    if (!IsLowMap(bot, 389) || !HasReadyLowInterrupt(bot))
        return false;
    return IsBossCastingAny(FindLowCreature(bot, 11518, 40.0f, true), { 20800u /*Immolate*/ });
}

bool RfcJergoshCleanseTrigger::IsActive()
{
    if (!IsLowMap(bot, 389))
        return false;
    if (CanLowDispelMagic(bot) && HasPartyAura(bot, { 20800u /*Immolate*/ }))
        return true;
    if (CanLowDecurse(bot) && HasPartyAura(bot, { 18267u /*Curse of Weakness*/ }))
        return true;
    if (CanLowCleansePoison(bot) && HasPartyAura(bot, { 744u /*Poison*/, 3616u }))
        return true;
    return false;
}

// 2. The Deadmines (Map 36)
bool DeadmRhahkzorInterruptTrigger::IsActive()
{
    if (!IsLowMap(bot, 36) || !HasReadyLowInterrupt(bot))
        return false;
    return IsBossCastingAny(FindLowCreature(bot, 1763, 40.0f, true), { 5213u /*Molten Metal*/ });
}

bool DeadmRhahkzorTankTrigger::IsActive()
{
    if (!IsLowMap(bot, 36) || !PlayerbotAI::IsTank(bot) || IsBotStunned(bot))
        return false;
    Creature* rhahkzor = FindLowCreature(bot, 644, 40.0f, true);
    Creature* gilnid = FindLowCreature(bot, 1763, 40.0f, true);
    if (ShouldTankTauntOffNonTank(bot, rhahkzor) || ShouldTankTauntOffNonTank(bot, gilnid))
        return true;
    if (((rhahkzor && rhahkzor->IsInCombat() && rhahkzor->GetVictim() == bot) ||
         (gilnid && gilnid->IsInCombat() && gilnid->GetVictim() == bot)) &&
        HasReadyLowTankMitigation(bot))
        return true;
    return false;
}

bool DeadmSneedFearDispelTrigger::IsActive()
{
    if (!IsLowMap(bot, 36))
        return false;
    if (CanLowDispelMagic(bot) && HasPartyAura(bot, { 7399u /*Terrify*/ }))
        return true;
    Creature* shredder = FindLowCreature(bot, 642, 45.0f, true);
    Creature* sneed = FindLowCreature(bot, 643, 45.0f, true);
    if ((shredder && shredder->IsInCombat()) || (sneed && sneed->IsInCombat()))
        return CanLowFearCounter(bot);
    return false;
}

bool DeadmSneedEjectTrigger::IsActive()
{
    if (!IsLowMap(bot, 36))
        return false;
    Creature* sneed = FindLowCreature(bot, 643, 45.0f, true);
    if (!sneed)
        return false;
    if (PlayerbotAI::IsTank(bot))
    {
        if (IsBotStunned(bot))
            return false;
        if (sneed->GetVictim() != bot && HasReadyLowTaunt(bot))
            return true;
        if ((bot->HasAura(6713 /*Disarm*/) || bot->HasAuraType(SPELL_AURA_MOD_DISARM)) && HasReadyLowDisarmedThreat(bot))
            return true;
        AiObjectContext* context = ai->GetAiObjectContext();
        return AI_VALUE(ObjectGuid, "current target") != sneed->GetObjectGuid();
    }
    return ShouldDpsSwitchToTarget(ai, bot, sneed);
}

bool DeadmSmiteReacquireTrigger::IsActive()
{
    if (!IsLowMap(bot, 36) || !PlayerbotAI::IsTank(bot) || IsBotStunned(bot))
        return false;
    Creature* smite = FindLowCreature(bot, 646, 50.0f, true);
    if (!smite || !smite->IsInCombat())
        return false;
    if (smite->GetVictim() != bot)
    {
        if (HasReadyLowTaunt(bot))
            return true;
        if (bot->GetDistance(smite) > ATTACK_DISTANCE + 1.5f && !sServerFacade.isMoving(bot))
            return true;
        AiObjectContext* context = ai->GetAiObjectContext();
        if (AI_VALUE(ObjectGuid, "current target") != smite->GetObjectGuid())
            return true;
    }
    if (smite->GetHealthPercent() < 66.0f && bot->GetDistance(smite) > ATTACK_DISTANCE + 1.5f && !sServerFacade.isMoving(bot))
        return true;
    if ((smite->GetHealthPercent() < 34.0f || smite->HasAura(6436 /*Smite's Hammer*/)) && HasReadyLowTankMitigation(bot))
        return true;
    return false;
}

bool DeadmGreenskinInterruptTrigger::IsActive()
{
    if (!IsLowMap(bot, 36) || !HasReadyLowInterrupt(bot))
        return false;
    if (IsBossCastingAny(FindLowCreature(bot, 645, 40.0f, true), { 5174u /*Cookie's Cooking*/, 6306u /*Acid Splash*/ }))
        return true;
    return IsBossCastingAny(FindLowCreature(bot, 647, 40.0f, true), { 5208u /*Poisoned Harpoon*/ });
}

bool DeadmGreenskinMechanicsTrigger::IsActive()
{
    if (!IsLowMap(bot, 36))
        return false;
    if (CanLowCleansePoison(bot) && HasPartyAura(bot, { 5208u /*Poisoned Harpoon*/ }))
        return true;
    if (FindSnarableCandidate(bot, { 645u /*Cookie*/ }) != nullptr)
        return true;
    if (!PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsHeal(bot) && ai->IsMelee(bot) && !sServerFacade.isMoving(bot))
    {
        Creature* greenskin = FindLowCreature(bot, 647, 15.0f, true);
        if (greenskin && greenskin->IsInCombat() && bot->GetDistance(greenskin) <= 10.0f && greenskin->HasInArc(bot, M_PI_F * 0.65f))
            return true;
    }
    return false;
}

bool DeadmVanCleefAddsTrigger::IsActive()
{
    if (!IsLowMap(bot, 36))
        return false;
    Creature* add = FindUnstealthedBlackguard(bot, 45.0f);
    Creature* vancleef = FindLowCreature(bot, 639, 45.0f, true);
    if (PlayerbotAI::IsTank(bot))
    {
        if (IsBotStunned(bot))
            return false;
        if (ShouldTankTauntOffNonTank(bot, vancleef))
            return true;
        if (ShouldTankTauntOffNonTank(bot, add))
            return true;
        if (vancleef && vancleef->IsInCombat() && vancleef->GetVictim() == bot && HasReadyLowTankMitigation(bot))
            return true;
        return false;
    }
    return ShouldDpsSwitchToTarget(ai, bot, add);
}

// 3. Wailing Caverns (Map 43)
bool WcFanglordsInterruptTrigger::IsActive()
{
    if (!IsLowMap(bot, 43) || !HasReadyLowInterrupt(bot))
        return false;
    return FindAnyCastingEntry(bot,
                               { 3671u, 3669u, 3670u, 3673u },
                               { 5187u, 5188u, 6778u /*Healing Touch*/, 700u /*Sleep*/, 8040u /*Druid's Slumber*/, 9532u /*Lightning Bolt*/ },
                               45.0f) != nullptr;
}

bool WcFanglordsDispelSnareTrigger::IsActive()
{
    if (!IsLowMap(bot, 43))
        return false;
    if (CanLowDispelMagic(bot) && HasPartyAura(bot, { 700u /*Sleep*/, 8040u /*Druid's Slumber*/, 8147u /*Thunderclap*/ }))
        return true;
    if (CanLowCleansePoison(bot) && HasPartyAura(bot, { 744u /*Poison*/ }))
        return true;
    return FindSnarableCandidate(bot, { 3671u /*Lady Anacondra*/ }) != nullptr;
}

bool WcVerdanInterruptTrigger::IsActive()
{
    if (!IsLowMap(bot, 43) || !HasReadyLowInterrupt(bot))
        return false;
    if (IsBossCastingAny(FindLowCreature(bot, 5775, 45.0f, true), { 8142u /*Grasping Vines*/ }))
        return true;
    return IsBossCastingAny(FindLowCreature(bot, 3674, 45.0f, true), { 6254u /*Chained Bolt*/ });
}

bool WcVerdanMechanicsTrigger::IsActive()
{
    if (!IsLowMap(bot, 43))
        return false;
    if (CanLowDispelMagic(bot) && HasPartyAura(bot, { 8142u /*Grasping Vines*/ }))
        return true;
    if (CanPaladinFreedomTank(bot))
        return true;
    if (PlayerbotAI::IsTank(bot) && !IsBotStunned(bot))
    {
        if (Creature* verdan = FindLowCreature(bot, 5775, 45.0f, true))
        {
            if (ShouldTankTauntOffNonTank(bot, verdan))
                return true;
            if (verdan->IsInCombat() && verdan->GetVictim() == bot && HasReadyLowTankMitigation(bot))
                return true;
        }
    }
    return FindSnarableCandidate(bot, { 3674u /*Skum*/ }) != nullptr;
}

bool WcMutanusInterruptTrigger::IsActive()
{
    if (!IsLowMap(bot, 43) || !HasReadyLowInterrupt(bot))
        return false;
    return IsBossCastingAny(FindLowCreature(bot, 3654, 45.0f, true), { 7967u /*Naralex's Nightmare*/ });
}

bool WcMutanusDispelTauntTrigger::IsActive()
{
    if (!IsLowMap(bot, 43))
        return false;
    if (CanLowDispelMagic(bot) && HasPartyAura(bot, { 7967u /*Naralex's Nightmare*/, 7399u /*Terrify*/, 8150u /*Thundercrack*/ }))
        return true;
    Creature* mutanus = FindLowCreature(bot, 3654, 50.0f, true);
    if (mutanus && mutanus->IsInCombat())
    {
        if (CanLowFearCounter(bot))
            return true;
        if (PlayerbotAI::IsTank(bot) && HasReadyLowTaunt(bot))
        {
            Unit* victim = mutanus->GetVictim();
            if (victim && (victim->GetEntry() == 3678 /*Disciple of Naralex*/ || IsNonTankVictim(mutanus, bot)))
                return true;
        }
    }
    return false;
}

// 4. The Stockade (Map 34)
bool StockTargorrMechanicsTrigger::IsActive()
{
    if (!IsLowMap(bot, 34))
        return false;
    if (PlayerbotAI::IsTank(bot) && !IsBotStunned(bot))
    {
        if (ShouldTankTauntOffNonTank(bot, FindLowCreature(bot, 1666 /*Kam Deepfury*/, 40.0f, true)))
            return true;
        if (ShouldTankTauntOffNonTank(bot, FindLowCreature(bot, 1696 /*Targorr*/, 40.0f, true)))
            return true;
        if (ShouldTankTauntOffNonTank(bot, FindLowCreature(bot, 1720 /*Bruegal*/, 40.0f, true)))
            return true;
        if (Creature* targorr = FindLowCreature(bot, 1696, 35.0f, true))
        {
            if (targorr->IsInCombat() && (targorr->HasAura(8599 /*Enrage*/) || targorr->GetHealthPercent() <= 35.0f || targorr->GetVictim() == bot) &&
                HasReadyLowTankMitigation(bot))
                return true;
        }
    }
    return FindSnarableCandidate(bot, { 1666u /*Kam Deepfury*/, 1720u /*Bruegal Ironknuckle*/ }) != nullptr;
}

bool StockHamhockInterruptPurgeTrigger::IsActive()
{
    if (!IsLowMap(bot, 34))
        return false;
    Creature* hamhock = FindLowCreature(bot, 1717, 45.0f, true);
    if (!hamhock)
        return false;
    if (HasReadyLowInterrupt(bot) && IsBossCastingAny(hamhock, { 421u /*Chain Lightning*/ }))
        return true;
    return CanLowPurge(bot) && hamhock->HasAura(6742 /*Bloodlust*/);
}

bool StockHamhockSpreadTrigger::IsActive()
{
    if (!IsLowMap(bot, 34) || PlayerbotAI::IsTank(bot) || (!ai->IsRanged(bot) && !PlayerbotAI::IsHeal(bot)))
        return false;
    if (sServerFacade.isMoving(bot))
        return false;
    Creature* hamhock = FindLowCreature(bot, 1717, 45.0f, true);
    return hamhock && hamhock->IsInCombat() && IsBotTooCloseToAlly(bot, 7.5f);
}

bool StockBazilDispelFearTrigger::IsActive()
{
    if (!IsLowMap(bot, 34))
        return false;
    if (CanLowDispelMagic(bot) && HasPartyAura(bot, { 7964u /*Smoke Bomb*/ }))
        return true;
    Creature* dextren = FindLowCreature(bot, 1663, 45.0f, true);
    if (dextren && dextren->IsInCombat() && CanLowFearCounter(bot))
        return true;
    return false;
}

bool StockBazilSnareTrigger::IsActive()
{
    if (!IsLowMap(bot, 34))
        return false;
    return FindSnarableCandidate(bot, { 1716u /*Bazil Thredd*/, 1663u /*Dextren Ward*/ }) != nullptr;
}

// 5. Razorfen Kraul (Map 47)
bool RfkHalmgarInterruptTrigger::IsActive()
{
    if (!IsLowMap(bot, 47) || !HasReadyLowInterrupt(bot))
        return false;
    return FindAnyCastingEntry(bot, { 4842u, 6168u }, { 9532u /*Lightning Bolt*/ }, 45.0f) != nullptr;
}

bool RfkHalmgarTotemsAddsTrigger::IsActive()
{
    if (!IsLowMap(bot, 47))
        return false;
    if (!PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsHeal(bot))
    {
        if (Creature* totem = FindLowCreature(bot, 2630 /*Earthbind Totem*/, 40.0f, true))
        {
            if (ShouldDpsSwitchToTarget(ai, bot, totem))
                return true;
        }
        if (!IsNatureOnlyCaster(ai, bot))
        {
            if (Creature* rumbler = FindNearestLowAdd(bot, { 4528u /*Stone Rumbler*/ }, 45.0f, true))
            {
                if (ShouldDpsSwitchToTarget(ai, bot, rumbler))
                    return true;
            }
        }
        else
        {
            // Redirect Nature-only casters away from Nature-immune 4528 onto Halmgar/Roogug
            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (cur && cur->GetEntry() == 4528)
            {
                if (FindNearestLowAdd(bot, { 4842u, 6168u }, 45.0f, true) != nullptr)
                    return true;
            }
        }
    }
    if (PlayerbotAI::IsTank(bot))
    {
        if (ShouldTankTauntOffNonTank(bot, FindNearestLowAdd(bot, { 4528u /*Stone Rumbler*/ }, 45.0f, true)))
            return true;
    }
    return FindSnarableCandidate(bot, { 6168u /*Roogug*/, 4842u /*Earthcaller Halmgar*/ }) != nullptr;
}

bool RfkJargbaInterruptMcTrigger::IsActive()
{
    if (!IsLowMap(bot, 47))
        return false;
    if (CanLowPurge(bot) && FindCharmedPartyMember(bot, 14515 /*Dominate Mind*/) != nullptr)
        return true;
    if (HasReadyLowInterrupt(bot))
    {
        if (IsBossCastingAny(FindLowCreature(bot, 4428, 45.0f, true), { 14515u /*Dominate Mind*/, 9613u /*Shadow Bolt*/ }, true))
            return true;
        if (IsBossCastingAny(FindLowCreature(bot, 4424, 45.0f, true), { 14900u /*Chain Heal*/, 8286u /*Summon Boar Spirit*/ }))
            return true;
    }
    return false;
}

bool RfkJargbaAddsTrigger::IsActive()
{
    if (!IsLowMap(bot, 47))
        return false;
    Creature* boar = FindLowCreature(bot, 6021 /*Boar Spirit*/, 45.0f, true);
    return ShouldDpsSwitchToTarget(ai, bot, boar) || ShouldTankTauntOffNonTank(bot, boar);
}

bool RfkRamtuskSpearhideTrigger::IsActive()
{
    if (!IsLowMap(bot, 47))
        return false;
    if (HasReadyLowInterrupt(bot) && FindAnyCastingEntry(bot, { 4438u /*Razorfen Spearhide*/ }, { 8259u /*Whirling Barrage*/ }, 40.0f, true) != nullptr)
        return true;
    if (FindSnarableCandidate(bot, { 4438u /*Razorfen Spearhide*/ }) != nullptr)
        return true;
    Creature* spearhide = FindNearestLowAdd(bot, { 4438u /*Razorfen Spearhide*/ }, 45.0f, true);
    return ShouldDpsSwitchToTarget(ai, bot, spearhide) || ShouldTankTauntOffNonTank(bot, spearhide);
}

bool RfkRamtuskDispelTankTrigger::IsActive()
{
    if (!IsLowMap(bot, 47))
        return false;
    if (CanLowDispelMagic(bot) && HasPartyAura(bot, { 15548u /*Thunderclap*/ }))
        return true;
    if (PlayerbotAI::IsTank(bot) && !IsBotStunned(bot))
    {
        if (Creature* agathelos = FindLowCreature(bot, 4422, 45.0f, true))
        {
            if (ShouldTankTauntOffNonTank(bot, agathelos))
                return true;
            if (agathelos->IsInCombat() && bot->GetDistance(agathelos) > ATTACK_DISTANCE + 1.5f && !sServerFacade.isMoving(bot))
                return true;
            if (agathelos->IsInCombat() && (agathelos->HasAura(8269 /*Enrage*/) || agathelos->HasAura(8285 /*Rampage*/) || agathelos->GetVictim() == bot) &&
                HasReadyLowTankMitigation(bot))
                return true;
        }
    }
    return false;
}

bool RfkCharlgaInterruptPurgeTrigger::IsActive()
{
    if (!IsLowMap(bot, 47))
        return false;
    Creature* charlga = FindLowCreature(bot, 4421, 45.0f, true);
    if (charlga && !charlga->HasAura(8361 /*Purity*/))
    {
        if (HasReadyLowInterrupt(bot) && IsBossCastingAny(charlga, { 8292u /*Chain Bolt*/ }))
            return true;
        if (CanLowPurge(bot) && charlga->HasAura(6077 /*Renew*/))
            return true;
    }
    if (CanLowPurge(bot))
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        std::list<ObjectGuid> const attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& g : attackers)
        {
            Unit* u = ai->GetUnit(g);
            if (u && u->IsAlive() && bot->CanAttack(u) && bot->GetDistance(u) <= 30.0f &&
                !u->HasAura(8361) && u->HasAura(6077 /*Renew*/))
                return true;
        }
    }
    return false;
}

bool RfkCharlgaSpreadTrigger::IsActive()
{
    if (!IsLowMap(bot, 47) || PlayerbotAI::IsTank(bot) || (!ai->IsRanged(bot) && !PlayerbotAI::IsHeal(bot)))
        return false;
    if (sServerFacade.isMoving(bot))
        return false;
    Creature* charlga = FindLowCreature(bot, 4421, 50.0f, true);
    return charlga && charlga->IsInCombat() && IsBotTooCloseToAlly(bot, 8.5f);
}
