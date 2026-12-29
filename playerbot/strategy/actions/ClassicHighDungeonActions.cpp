#include "playerbot/playerbot.h"
#include "ClassicHighDungeonActions.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Groups/Group.h"
#include "Spells/Spell.h"
#include <cmath>
#include <functional>

using namespace ai;

namespace
{
    Creature* FindHighCreatureAct(Player* bot, uint32 entry, float range)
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
            float const d = bot->GetDistance(u);
            if (d < bestDist)
            {
                bestDist = d;
                best = static_cast<Creature*>(u);
            }
        }
        return best;
    }

    Creature* FindNearestHighAddAct(Player* bot, std::initializer_list<uint32> entries, float range, bool requireInCombat = false)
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

    void SetHighTarget(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return;
        ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Set(target->GetObjectGuid());
        bot->SetSelectionGuid(target->GetObjectGuid());
    }

    bool IsHighCasting(Creature const* boss, std::initializer_list<uint32> spellIds, bool includeChanneled = false)
    {
        if (!boss)
            return false;
        if (Spell const* sp = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL))
            if (sp->m_spellInfo)
                for (uint32 id : spellIds)
                    if (sp->m_spellInfo->Id == id)
                        return true;
        if (includeChanneled)
            if (Spell const* sp = boss->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
                if (sp->m_spellInfo)
                    for (uint32 id : spellIds)
                        if (sp->m_spellInfo->Id == id)
                            return true;
        return false;
    }

    bool TryHighInterrupt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!target)
            return false;
        static constexpr uint32 kInterrupts[] = {
            6552u, 6554u,                                           // Pummel
            72u, 1671u, 1672u,                                      // Shield Bash
            1766u, 1767u, 1768u, 1769u,                             // Kick
            2139u,                                                  // Counterspell
            8042u, 8044u, 8045u, 8046u, 10412u, 10413u, 10414u,     // Earth Shock
            15487u                                                  // Silence
        };
        for (uint32 id : kInterrupts)
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        return false;
    }

    bool TryHighTaunt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!target)
            return false;
        for (uint32 id : { 355u /*Taunt*/, 6795u /*Growl*/, 694u /*Mocking Blow*/ })
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        return false;
    }

    bool TryHighTankMitigation(PlayerbotAI* ai, Player* bot)
    {
        if (bot->getClass() == CLASS_WARRIOR)
        {
            for (uint32 id : { 2565u /*Shield Block*/, 871u /*Shield Wall*/, 12975u /*Last Stand*/ })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, bot))
                    return true;
        }
        else if (bot->getClass() == CLASS_DRUID)
        {
            for (uint32 id : { 22842u /*Frenzied Regen*/, 22812u /*Barkskin*/ })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, bot))
                    return true;
        }
        return false;
    }

    bool TryHighTranqOrMitigate(PlayerbotAI* ai, Player* bot, Creature* boss)
    {
        if (!boss)
            return false;
        if (bot->getClass() == CLASS_HUNTER && bot->HasSpell(19801) && sServerFacade.IsSpellReady(bot, 19801))
            return ai->CastSpell(19801 /*Tranquilizing Shot*/, boss);
        if (PlayerbotAI::IsTank(bot))
            return TryHighTankMitigation(ai, bot);
        return false;
    }

    bool TryHighFearCounter(PlayerbotAI* ai, Player* bot)
    {
        if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(18499) && sServerFacade.IsSpellReady(bot, 18499))
            return ai->CastSpell(18499 /*Berserker Rage*/, bot);
        if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(8143) && sServerFacade.IsSpellReady(bot, 8143))
            return ai->CastSpell(8143 /*Tremor Totem*/, bot);
        if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(6346) && sServerFacade.IsSpellReady(bot, 6346))
        {
            Group* group = bot->GetGroup();
            if (group)
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
                        PlayerbotAI::IsTank(m) && !m->HasAura(6346) && bot->GetDistance(m) <= 35.0f)
                        return ai->CastSpell(6346 /*Fear Ward*/, m);
                }
            }
            if (!bot->HasAura(6346))
                return ai->CastSpell(6346, bot);
        }
        return false;
    }

    bool TryHighPurge(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!target)
            return false;
        if (bot->getClass() == CLASS_SHAMAN)
        {
            for (uint32 id : { 8012u, 370u })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                    return true;
        }
        else if (bot->getClass() == CLASS_PRIEST)
        {
            for (uint32 id : { 988u, 527u })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                    return true;
        }
        return false;
    }

    bool TryHighDispelMagic(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds, bool prioritizeTank = false, bool prioritizeHealer = false)
    {
        uint32 spellId = 0;
        if (bot->getClass() == CLASS_PRIEST)
            spellId = bot->HasSpell(988) ? 988u : (bot->HasSpell(527) ? 527u : 0u);
        else if (bot->getClass() == CLASS_PALADIN)
            spellId = bot->HasSpell(4987) ? 4987u : 0u;
        if (!spellId || !sServerFacade.IsSpellReady(bot, spellId))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
        {
            for (uint32 id : auraIds)
                if (bot->HasAura(id))
                    return ai->CastSpell(spellId, bot);
            return false;
        }

        Player* fallback = nullptr;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 40.0f)
                continue;
            bool has = false;
            for (uint32 id : auraIds)
                if (m->HasAura(id)) { has = true; break; }
            if (!has) continue;
            bool isPrio = (!prioritizeTank && !prioritizeHealer) ||
                          (prioritizeTank && PlayerbotAI::IsTank(m)) ||
                          (prioritizeHealer && ai->IsHeal(m));
            if (isPrio)
                return ai->CastSpell(spellId, m);
            if (!fallback) fallback = m;
        }
        return fallback && ai->CastSpell(spellId, fallback);
    }

    bool TryHighDecurse(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds)
    {
        uint32 spellId = 0;
        if (bot->getClass() == CLASS_MAGE)
            spellId = bot->HasSpell(475) ? 475u : 0u;
        else if (bot->getClass() == CLASS_DRUID)
            spellId = bot->HasSpell(2782) ? 2782u : 0u;
        if (!spellId || !sServerFacade.IsSpellReady(bot, spellId))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
        {
            for (uint32 id : auraIds)
                if (bot->HasAura(id))
                    return ai->CastSpell(spellId, bot);
            return false;
        }
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 40.0f)
                continue;
            for (uint32 id : auraIds)
                if (m->HasAura(id) && ai->CastSpell(spellId, m))
                    return true;
        }
        return false;
    }

    bool TryHighCleansePoison(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds)
    {
        uint32 spellId = 0;
        if (bot->getClass() == CLASS_DRUID)
            spellId = bot->HasSpell(2893) ? 2893u : (bot->HasSpell(8946) ? 8946u : 0u);
        else if (bot->getClass() == CLASS_PALADIN)
            spellId = bot->HasSpell(4987) ? 4987u : (bot->HasSpell(1152) ? 1152u : 0u);
        else if (bot->getClass() == CLASS_SHAMAN)
            spellId = bot->HasSpell(526) ? 526u : 0u;

        if (!spellId)
        {
            if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(8166) && sServerFacade.IsSpellReady(bot, 8166))
                return ai->CastSpell(8166, bot);
            return false;
        }
        if (!sServerFacade.IsSpellReady(bot, spellId))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
        {
            for (uint32 id : auraIds)
                if (bot->HasAura(id))
                    return ai->CastSpell(spellId, bot);
            return false;
        }
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 40.0f)
                continue;
            for (uint32 id : auraIds)
                if (m->HasAura(id) && ai->CastSpell(spellId, m))
                    return true;
        }
        return false;
    }

    bool TryHighCureDisease(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds)
    {
        uint32 spellId = 0;
        if (bot->getClass() == CLASS_PRIEST)
            spellId = bot->HasSpell(552) ? 552u : (bot->HasSpell(528) ? 528u : 0u);
        else if (bot->getClass() == CLASS_PALADIN)
            spellId = bot->HasSpell(4987) ? 4987u : (bot->HasSpell(1152) ? 1152u : 0u);
        else if (bot->getClass() == CLASS_SHAMAN)
            spellId = bot->HasSpell(2870) ? 2870u : 0u;

        if (!spellId)
        {
            if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(8170) && sServerFacade.IsSpellReady(bot, 8170))
                return ai->CastSpell(8170, bot);
            return false;
        }
        if (!sServerFacade.IsSpellReady(bot, spellId))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
        {
            for (uint32 id : auraIds)
                if (bot->HasAura(id))
                    return ai->CastSpell(spellId, bot);
            return false;
        }
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 40.0f)
                continue;
            for (uint32 id : auraIds)
                if (m->HasAura(id) && ai->CastSpell(spellId, m))
                    return true;
        }
        return false;
    }

    bool TryHighFreedomOnTank(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds)
    {
        if (bot->getClass() != CLASS_PALADIN || !bot->HasSpell(1044) || !sServerFacade.IsSpellReady(bot, 1044))
            return false;
        Group* group = bot->GetGroup();
        if (!group)
        {
            for (uint32 id : auraIds)
                if (bot->HasAura(id))
                    return ai->CastSpell(1044, bot);
            return false;
        }
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 40.0f)
                continue;
            if (!PlayerbotAI::IsTank(m))
                continue;
            for (uint32 id : auraIds)
                if (m->HasAura(id) && ai->CastSpell(1044, m))
                    return true;
        }
        return false;
    }

    bool HighHandleTauntIfNonTank(PlayerbotAI* ai, Player* bot, Creature* mob)
    {
        if (!mob || !mob->IsInCombat() || !PlayerbotAI::IsTank(bot))
            return false;
        Unit* victim = mob->GetVictim();
        if (!victim || victim == bot)
            return false;
        Player* p = dynamic_cast<Player*>(victim);
        if (p && PlayerbotAI::IsTank(p))
            return false;
        SetHighTarget(ai, bot, mob);
        return TryHighTaunt(ai, bot, mob);
    }

    bool HighMoveBehindBoss(Unit const* boss, std::function<bool(uint32, float, float, float)> const& moveFn, float desiredDist = 4.5f)
    {
        if (!boss)
            return false;
        float const backAngle = boss->GetOrientation() + M_PI_F;
        return moveFn(boss->GetMapId(),
                      boss->GetPositionX() + std::cos(backAngle) * desiredDist,
                      boss->GetPositionY() + std::sin(backAngle) * desiredDist,
                      boss->GetPositionZ());
    }

    bool HighStepAwayFrom(Player* bot, Unit const* threat, std::function<bool(uint32, float, float, float)> const& moveFn, float safeDist)
    {
        if (!bot || !threat)
            return false;
        float const angle = threat->GetAngle(bot);
        return moveFn(bot->GetMapId(),
                      threat->GetPositionX() + std::cos(angle) * safeDist,
                      threat->GetPositionY() + std::sin(angle) * safeDist,
                      bot->GetPositionZ());
    }

    bool IsHighFrontConeAct(Unit const* boss, Player const* bot, float maxDist, float halfConeRad = M_PI_F * 0.35f)
    {
        if (!boss || !bot || bot->GetDistance(boss) > maxDist)
            return false;
        float diff = std::fabs(boss->GetAngle(bot) - boss->GetOrientation());
        while (diff > M_PI_F)
            diff = std::fabs(diff - 2.0f * M_PI_F);
        return diff <= halfConeRad;
    }

    bool IsJandiceVisibleAct(Creature const* jandice)
    {
        if (!jandice || !jandice->IsAlive())
            return false;
        if (jandice->HasAura(17774) || jandice->HasInvisibilityAura() || jandice->HasStealthAura())
            return false;
        if (jandice->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE_TO_PLAYER))
            return false;
        return true;
    }
}

// 1. Blackrock Depths (Map 230)
bool BrdEmperorInterruptPurgeAction::Execute(Event&)
{
    Creature* moira = FindHighCreatureAct(bot, 8929, 50.0f);
    if (IsHighCasting(moira, { 15586u }) && TryHighInterrupt(ai, bot, moira))
        return true;
    Creature* emp = FindHighCreatureAct(bot, 9019, 50.0f);
    if (emp && (emp->HasAura(10929) || emp->HasAura(10901)) && TryHighPurge(ai, bot, emp))
        return true;
    return TryHighDispelMagic(ai, bot, { 15654u });
}
bool BrdEmperorFocusAction::Execute(Event&)
{
    Creature* emp = FindHighCreatureAct(bot, 9019, 50.0f);
    if (!emp) return false;
    if (PlayerbotAI::IsTank(bot))
        return HighHandleTauntIfNonTank(ai, bot, emp);
    SetHighTarget(ai, bot, emp);
    return true;
}
bool BrdFlamelashSpiritsAction::Execute(Event&)
{
    if (PlayerbotAI::IsTank(bot))
    {
        if (HighHandleTauntIfNonTank(ai, bot, FindNearestHighAddAct(bot, { 8911u }, 45.0f, true))) return true;
        return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 9156, 45.0f));
    }
    Creature* spirit = FindHighCreatureAct(bot, 9178, 50.0f);
    if (!spirit) return false;
    SetHighTarget(ai, bot, spirit);
    return true;
}
bool BrdAngerforgeAddsAction::Execute(Event&)
{
    if (PlayerbotAI::IsTank(bot))
        return HighHandleTauntIfNonTank(ai, bot, FindNearestHighAddAct(bot, { 8894u, 8901u }, 45.0f, true));
    if (Creature* medic = FindHighCreatureAct(bot, 8894, 50.0f)) { SetHighTarget(ai, bot, medic); return true; }
    if (Creature* res = FindHighCreatureAct(bot, 8901, 50.0f)) { SetHighTarget(ai, bot, res); return true; }
    return false;
}
bool BrdBaelgarAddsAction::Execute(Event&)
{
    Creature* spawn = FindHighCreatureAct(bot, 9436, 50.0f);
    if (!spawn) return false;
    if (PlayerbotAI::IsTank(bot)) return HighHandleTauntIfNonTank(ai, bot, spawn);
    SetHighTarget(ai, bot, spawn);
    return true;
}
bool BrdLoregrainMechanicsAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 9024, 50.0f);
    if (IsHighCasting(boss, { 15095u }) && TryHighInterrupt(ai, bot, boss)) return true;
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* totem = FindHighCreatureAct(bot, 9637, 45.0f)) { SetHighTarget(ai, bot, totem); return true; }
    }
    if (boss && boss->HasAura(15041) && TryHighPurge(ai, bot, boss)) return true;
    return TryHighDispelMagic(ai, bot, { 15616u });
}
bool BrdGerstahnMechanicsAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 9018, 50.0f);
    if (IsHighCasting(boss, { 14033u }) && TryHighInterrupt(ai, bot, boss)) return true;
    if (boss && boss->HasAura(12040) && TryHighPurge(ai, bot, boss)) return true;
    if (TryHighDispelMagic(ai, bot, { 14032u })) return true;
    if (TryHighFearCounter(ai, bot)) return true;
    return HighHandleTauntIfNonTank(ai, bot, boss);
}
bool BrdIncendiusMechanicsAction::Execute(Event&)
{
    if (TryHighDecurse(ai, bot, { 26977u })) return true;
    Creature* boss = FindHighCreatureAct(bot, 9017, 50.0f);
    if (IsHighCasting(boss, { 13900u }) && TryHighInterrupt(ai, bot, boss)) return true;
    return HighHandleTauntIfNonTank(ai, bot, boss);
}
bool BrdDarkvireMagmusMechanicsAction::Execute(Event&)
{
    Creature* darkvire = FindHighCreatureAct(bot, 9056, 50.0f);
    Creature* magmus = FindHighCreatureAct(bot, 9938, 50.0f);
    if (IsHighCasting(darkvire, { 15493u }) && TryHighInterrupt(ai, bot, darkvire)) return true;
    if (IsHighCasting(magmus, { 15668u }) && TryHighInterrupt(ai, bot, magmus)) return true;
    return darkvire && darkvire->HasAura(15346) && TryHighPurge(ai, bot, darkvire);
}

// 2. Blackrock Spire (Map 229)
bool BrsDrakkisathConflagTauntAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 10363, 50.0f);
    if (!boss || bot->HasAura(16805)) return false;
    SetHighTarget(ai, bot, boss);
    return TryHighTaunt(ai, bot, boss);
}
bool BrsDrakkisathGuardsAction::Execute(Event&)
{
    Creature* guard = FindHighCreatureAct(bot, 10814, 50.0f);
    if (!guard) return false;
    if (PlayerbotAI::IsTank(bot)) return HighHandleTauntIfNonTank(ai, bot, guard);
    SetHighTarget(ai, bot, guard);
    return true;
}
bool BrsDrakkisathFlankAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 10363, 35.0f);
    return HighMoveBehindBoss(boss, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 5.0f);
}
bool BrsRendEvadeAction::Execute(Event&)
{
    Creature* rend = FindHighCreatureAct(bot, 10429, 35.0f);
    if (!rend) return false;
    ai->InterruptSpell(true);
    return HighStepAwayFrom(bot, rend, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 12.5f);
}
bool BrsRendDispelFlankTauntAction::Execute(Event&)
{
    if (TryHighDispelMagic(ai, bot, { 16350u }, true)) return true;
    Creature* rend = FindHighCreatureAct(bot, 10429, 50.0f);
    if (rend && rend->HasAura(8269) && TryHighTranqOrMitigate(ai, bot, rend)) return true;
    Creature* gyth = FindHighCreatureAct(bot, 10339, 50.0f);
    if (PlayerbotAI::IsTank(bot))
    {
        if (HighHandleTauntIfNonTank(ai, bot, gyth)) return true;
        return HighHandleTauntIfNonTank(ai, bot, rend);
    }
    if (gyth && IsHighFrontConeAct(gyth, bot, 15.0f))
        return HighMoveBehindBoss(gyth, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 5.5f);
    if (rend && IsHighFrontConeAct(rend, bot, 8.0f))
        return HighMoveBehindBoss(rend, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 4.5f);
    return false;
}
bool BrsBeastFearDispelTauntAction::Execute(Event&)
{
    if (TryHighFearCounter(ai, bot)) return true;
    if (TryHighDispelMagic(ai, bot, { 15570u })) return true;
    return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 10430, 50.0f));
}
bool BrsEmberseerMechanicsAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 9816, 50.0f);
    if (IsHighCasting(boss, { 20228u, 23462u }) && TryHighInterrupt(ai, bot, boss)) return true;
    return boss && boss->HasAura(13377) && TryHighPurge(ai, bot, boss);
}
bool BrsWyrmthalakAddsFlankTauntAction::Execute(Event&)
{
    Creature* add = FindNearestHighAddAct(bot, { 9216u, 9268u, 9583u }, 50.0f, true);
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot) && add) { SetHighTarget(ai, bot, add); return true; }
    Creature* boss = FindHighCreatureAct(bot, 9568, 50.0f);
    if (PlayerbotAI::IsTank(bot))
    {
        if (HighHandleTauntIfNonTank(ai, bot, boss)) return true;
        return HighHandleTauntIfNonTank(ai, bot, add);
    }
    return HighMoveBehindBoss(boss, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 4.5f);
}
bool BrsSmolderwebCleanseAction::Execute(Event&)
{
    if (TryHighCleansePoison(ai, bot, { 16468u })) return true;
    if (TryHighDispelMagic(ai, bot, { 16104u })) return true;
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* sp = FindHighCreatureAct(bot, 10375, 45.0f)) { SetHighTarget(ai, bot, sp); return true; }
    }
    return false;
}
bool BrsVoshgajinDispelAction::Execute(Event&)
{
    if (TryHighDispelMagic(ai, bot, { 16097u }, true, true)) return true;
    return TryHighDecurse(ai, bot, { 16098u });
}
bool BrsVooneFlankTauntAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 9237, 45.0f);
    if (PlayerbotAI::IsTank(bot)) return HighHandleTauntIfNonTank(ai, bot, boss);
    return HighMoveBehindBoss(boss, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 4.5f);
}
bool BrsOmokkTauntFrenzyAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 9196, 45.0f);
    if (boss && boss->HasAura(8269) && TryHighTranqOrMitigate(ai, bot, boss)) return true;
    return HighHandleTauntIfNonTank(ai, bot, boss);
}

// 3. Dire Maul (Map 429)
bool DmAlzzinInterruptPurgeAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 11492, 50.0f);
    if (IsHighCasting(boss, { 7948u }) && TryHighInterrupt(ai, bot, boss)) return true;
    if (boss && (boss->HasAura(7948) || boss->HasAura(22128)) && TryHighPurge(ai, bot, boss)) return true;
    if (TryHighCureDisease(ai, bot, { 22662u })) return true;
    return TryHighCleansePoison(ai, bot, { 22661u });
}
bool DmAlzzinMinionsTauntAction::Execute(Event&)
{
    if (PlayerbotAI::IsTank(bot)) return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 11492, 45.0f));
    Creature* minion = FindHighCreatureAct(bot, 11460, 50.0f);
    if (!minion) return false;
    SetHighTarget(ai, bot, minion);
    return true;
}
bool DmHydrospawnAddsDispelTauntAction::Execute(Event&)
{
    if (TryHighDispelMagic(ai, bot, { 22419u })) return true;
    if (PlayerbotAI::IsTank(bot)) return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 13280, 45.0f));
    Creature* add = FindHighCreatureAct(bot, 14350, 50.0f);
    if (!add) return false;
    SetHighTarget(ai, bot, add);
    return true;
}
bool DmZevrimMechanicsAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 11490, 50.0f);
    if (IsHighCasting(boss, { 22478u, 22651u }) && TryHighInterrupt(ai, bot, boss)) return true;
    if (TryHighDispelMagic(ai, bot, { 22478u })) return true;
    return HighHandleTauntIfNonTank(ai, bot, boss);
}
bool DmLethtendrisMechanicsAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 14327, 50.0f);
    Creature* pimgib = FindHighCreatureAct(bot, 14349, 50.0f);
    if (IsHighCasting(boss, { 22709u, 17228u }) && TryHighInterrupt(ai, bot, boss)) return true;
    if (pimgib && pimgib->HasAura(22710) && TryHighPurge(ai, bot, pimgib)) return true;
    if (TryHighDecurse(ai, bot, { 13338u, 16247u })) return true;
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot) && pimgib && pimgib->IsInCombat()) { SetHighTarget(ai, bot, pimgib); return true; }
    return false;
}
bool DmTendrisAddsTauntAction::Execute(Event&)
{
    if (TryHighFreedomOnTank(ai, bot, { 22994u })) return true;
    if (PlayerbotAI::IsTank(bot)) return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 11489, 50.0f));
    Creature* add = FindNearestHighAddAct(bot, { 11459u }, 50.0f, true);
    if (!add) return false;
    SetHighTarget(ai, bot, add);
    return true;
}
bool DmImmoltharEyeAction::Execute(Event&)
{
    Creature* eye = FindHighCreatureAct(bot, 14396, 50.0f);
    if (!eye) return false;
    SetHighTarget(ai, bot, eye);
    return true;
}
bool DmImmoltharDiseaseFrenzyAction::Execute(Event&)
{
    if (TryHighCureDisease(ai, bot, { 16128u })) return true;
    Creature* boss = FindHighCreatureAct(bot, 11496, 50.0f);
    if (boss && boss->HasAura(8269) && TryHighTranqOrMitigate(ai, bot, boss)) return true;
    return HighHandleTauntIfNonTank(ai, bot, boss);
}
bool DmTortheldrinTauntAction::Execute(Event&)
{
    return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 11486, 50.0f));
}
bool DmKalendrisMechanicsAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 11487, 50.0f);
    if (IsHighCasting(boss, { 7645u, 22919u }, true) && TryHighInterrupt(ai, bot, boss)) return true;
    return TryHighDispelMagic(ai, bot, { 7645u, 17146u });
}
bool DmGordokChorushAction::Execute(Event&)
{
    Creature* chorush = FindHighCreatureAct(bot, 14324, 50.0f);
    Creature* gordok = FindHighCreatureAct(bot, 11501, 50.0f);
    if (IsHighCasting(chorush, { 15982u, 22883u }) && TryHighInterrupt(ai, bot, chorush)) return true;
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* totem = FindHighCreatureAct(bot, 6066, 45.0f)) { SetHighTarget(ai, bot, totem); return true; }
    }
    if (gordok && (gordok->HasAura(16170) || gordok->HasAura(17139)) && TryHighPurge(ai, bot, gordok)) return true;
    if (chorush && (chorush->HasAura(16170) || chorush->HasAura(17139)) && TryHighPurge(ai, bot, chorush)) return true;
    if (TryHighDispelMagic(ai, bot, { 15531u })) return true;
    return TryHighFearCounter(ai, bot);
}
bool DmGordokFlankTauntAction::Execute(Event&)
{
    Creature* gordok = FindHighCreatureAct(bot, 11501, 50.0f);
    if (PlayerbotAI::IsTank(bot)) return HighHandleTauntIfNonTank(ai, bot, gordok);
    return HighMoveBehindBoss(gordok, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 5.0f);
}
bool DmKromcrushAddsFearFlankAction::Execute(Event&)
{
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* add = FindHighCreatureAct(bot, 11450, 50.0f)) { SetHighTarget(ai, bot, add); return true; }
    }
    if (TryHighFearCounter(ai, bot)) return true;
    Creature* boss = FindHighCreatureAct(bot, 14325, 50.0f);
    if (PlayerbotAI::IsTank(bot) && boss && (boss->HasAura(22857) || boss->HasAura(8599)))
        return TryHighTankMitigation(ai, bot);
    return HighMoveBehindBoss(boss, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 4.5f);
}
bool DmGuardsTauntFrenzyAction::Execute(Event&)
{
    Creature* guard = FindNearestHighAddAct(bot, { 14326u, 14321u, 14323u }, 50.0f, true);
    if (!guard) return false;
    if (guard->HasAura(8269) && TryHighTranqOrMitigate(ai, bot, guard)) return true;
    return HighHandleTauntIfNonTank(ai, bot, guard);
}

// 4. Scholomance (Map 289)
bool ScholoJandiceIllusionsAction::Execute(Event&)
{
    if (TryHighDecurse(ai, bot, { 16098u })) return true;
    if (ai->IsHeal(bot)) return false;
    Creature* jandice = FindHighCreatureAct(bot, 10503, 50.0f);
    if (IsJandiceVisibleAct(jandice))
    {
        SetHighTarget(ai, bot, jandice);
        return true;
    }
    Creature* illusion = FindHighCreatureAct(bot, 11439, 50.0f);
    if (!illusion) return false;
    SetHighTarget(ai, bot, illusion);
    return true;
}
bool ScholoRasInterruptPurgeDispelAction::Execute(Event&)
{
    Creature* ras = FindHighCreatureAct(bot, 10508, 50.0f);
    if (IsHighCasting(ras, { 8398u, 12096u }) && TryHighInterrupt(ai, bot, ras)) return true;
    if (ras && ras->HasAura(18100) && TryHighPurge(ai, bot, ras)) return true;
    return TryHighDispelMagic(ai, bot, { 18763u, 18099u, 12096u }, true, true);
}
bool ScholoRasTauntAction::Execute(Event&)
{
    if (TryHighFearCounter(ai, bot)) return true;
    return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 10508, 50.0f));
}
bool ScholoRattlegoreTauntAction::Execute(Event&)
{
    return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 11622, 45.0f));
}
bool ScholoKirtonosMechanicsAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 10506, 50.0f);
    if (IsHighCasting(boss, { 14515u, 17228u }) && TryHighInterrupt(ai, bot, boss)) return true;
    if (TryHighDispelMagic(ai, bot, { 14515u })) return true;
    if (TryHighDecurse(ai, bot, { 12889u })) return true;
    return HighHandleTauntIfNonTank(ai, bot, boss);
}
bool ScholoVectusMardukMechanicsAction::Execute(Event&)
{
    Creature* vectus = FindHighCreatureAct(bot, 10432, 50.0f);
    Creature* marduk = FindHighCreatureAct(bot, 10433, 50.0f);
    if (vectus && vectus->HasAura(13377) && TryHighPurge(ai, bot, vectus)) return true;
    if (marduk && marduk->HasAura(12040) && TryHighPurge(ai, bot, marduk)) return true;
    if (IsHighCasting(marduk, { 17228u }) && TryHighInterrupt(ai, bot, marduk)) return true;
    if (IsHighCasting(vectus, { 18399u }) && TryHighInterrupt(ai, bot, vectus)) return true;
    return HighMoveBehindBoss(marduk, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 4.5f);
}
bool ScholoMinibossesMechanicsAction::Execute(Event&)
{
    Creature* illucia = FindHighCreatureAct(bot, 10502, 50.0f);
    Creature* malicia = FindHighCreatureAct(bot, 10505, 50.0f);
    Creature* krastinov = FindHighCreatureAct(bot, 11261, 50.0f);
    if (IsHighCasting(illucia, { 14515u, 12542u }) && TryHighInterrupt(ai, bot, illucia)) return true;
    if (IsHighCasting(malicia, { 17843u, 15586u }) && TryHighInterrupt(ai, bot, malicia)) return true;
    if (malicia && malicia->HasAura(8362) && TryHighPurge(ai, bot, malicia)) return true;
    if (TryHighDispelMagic(ai, bot, { 14515u, 12542u, 12528u, 13747u, 18376u })) return true;
    if (TryHighDecurse(ai, bot, { 17820u, 18671u })) return true;
    if (TryHighCureDisease(ai, bot, { 18149u, 18151u })) return true;
    return krastinov && krastinov->HasAura(8269) && TryHighTranqOrMitigate(ai, bot, krastinov);
}
bool ScholoGandlingMechanicsAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 1853, 50.0f);
    if (IsHighCasting(boss, { 15790u }, true) && TryHighInterrupt(ai, bot, boss)) return true;
    if (boss && boss->HasAura(12040) && TryHighPurge(ai, bot, boss)) return true;
    if (TryHighDecurse(ai, bot, { 18702u })) return true;
    return HighHandleTauntIfNonTank(ai, bot, boss);
}

// 5. Stratholme (Map 329)
bool StratAnastariPossessAction::Execute(Event&)
{
    Group* group = bot->GetGroup();
    if (group)
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 45.0f)
                continue;
            if ((m->HasAura(17244) || m->HasAura(17246)) && m->GetHealthPercent() > 50.0f)
            {
                SetHighTarget(ai, bot, m);
                return true;
            }
        }
    }
    Creature* anastari = FindHighCreatureAct(bot, 10436, 50.0f);
    if (anastari && !anastari->HasAura(17250))
    {
        SetHighTarget(ai, bot, anastari);
        return true;
    }
    return false;
}
bool StratAnastariDispelInterruptAction::Execute(Event&)
{
    if (TryHighDecurse(ai, bot, { 16867u })) return true;
    if (TryHighDispelMagic(ai, bot, { 18327u }, false, true)) return true;
    Creature* boss = FindHighCreatureAct(bot, 10436, 50.0f);
    return IsHighCasting(boss, { 16565u }) && TryHighInterrupt(ai, bot, boss);
}
bool StratBalnazzarMechanicsAction::Execute(Event&)
{
    Creature* boss = FindNearestHighAddAct(bot, { 10812u, 10813u }, 50.0f, true);
    if (IsHighCasting(boss, { 15690u, 17287u }) && TryHighInterrupt(ai, bot, boss)) return true;
    if (TryHighDispelMagic(ai, bot, { 12098u }, true, true)) return true;
    if (TryHighFearCounter(ai, bot)) return true;
    return HighHandleTauntIfNonTank(ai, bot, boss);
}
bool StratWilleyRiflemenTauntAction::Execute(Event&)
{
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* r = FindHighCreatureAct(bot, 11054, 50.0f)) { SetHighTarget(ai, bot, r); return true; }
    }
    return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 10997, 50.0f));
}
bool StratRamsteinTauntAction::Execute(Event&)
{
    return HighHandleTauntIfNonTank(ai, bot, FindHighCreatureAct(bot, 10439, 50.0f));
}
bool StratRivendareSkeletonsAction::Execute(Event&)
{
    Creature* skel = FindHighCreatureAct(bot, 11197, 50.0f);
    if (!skel) return false;
    SetHighTarget(ai, bot, skel);
    return true;
}
bool StratRivendareFlankAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 10440, 50.0f);
    if (PlayerbotAI::IsTank(bot)) return HighHandleTauntIfNonTank(ai, bot, boss);
    return HighMoveBehindBoss(boss, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 5.0f);
}
bool StratMalekiInterruptTauntAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 10438, 50.0f);
    if (IsHighCasting(boss, { 17503u, 17238u, 17243u }, true) && TryHighInterrupt(ai, bot, boss)) return true;
    if (TryHighDispelMagic(ai, bot, { 17503u, 17238u, 17243u })) return true;
    if (PlayerbotAI::IsTank(bot) && boss && boss->IsInCombat())
    {
        Unit* v = boss->GetVictim();
        if (v && v != bot && v->HasAura(16869 /*Ice Tomb*/))
        {
            SetHighTarget(ai, bot, boss);
            return TryHighTaunt(ai, bot, boss);
        }
        return HighHandleTauntIfNonTank(ai, bot, boss);
    }
    return false;
}
bool StratNerubenkanScarabsAction::Execute(Event&)
{
    if (TryHighFreedomOnTank(ai, bot, { 4962u })) return true;
    Creature* scarab = FindNearestHighAddAct(bot, { 10577u, 10876u }, 50.0f, true);
    if (!scarab) return false;
    SetHighTarget(ai, bot, scarab);
    return true;
}
bool StratBarthilasFlankTauntAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 10435, 50.0f);
    if (PlayerbotAI::IsTank(bot)) return HighHandleTauntIfNonTank(ai, bot, boss);
    return HighMoveBehindBoss(boss, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 4.5f);
}
bool StratGalfordMechanicsAction::Execute(Event&)
{
    Creature* boss = FindHighCreatureAct(bot, 10811, 50.0f);
    if (IsHighCasting(boss, { 17274u, 17366u }) && TryHighInterrupt(ai, bot, boss)) return true;
    return TryHighDispelMagic(ai, bot, { 17293u }, true, true);
}
bool StratForrestenTimmyMechanicsAction::Execute(Event&)
{
    Creature* forresten = FindHighCreatureAct(bot, 10558, 50.0f);
    if (IsHighCasting(forresten, { 16798u }) && TryHighInterrupt(ai, bot, forresten)) return true;
    if (TryHighDispelMagic(ai, bot, { 16798u }, true, true)) return true;
    Creature* timmy = FindHighCreatureAct(bot, 10808, 50.0f);
    if (timmy && timmy->HasAura(8599) && PlayerbotAI::IsTank(bot))
        return TryHighTankMitigation(ai, bot);
    return false;
}
