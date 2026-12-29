#include "playerbot/playerbot.h"
#include "ClassicMidDungeonActions.h"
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
    Creature* FindMidCreatureAct(Player* bot, uint32 entry, float range)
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

    Creature* FindNearestMidAddAct(Player* bot, std::initializer_list<uint32> entries, float range, bool requireInCombat = false, bool skipStoned = false)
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
                if (skipStoned && u->HasAura(10255 /*SPELL_STONED*/))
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

    void SetMidTarget(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return;
        ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Set(target->GetObjectGuid());
        bot->SetSelectionGuid(target->GetObjectGuid());
    }

    bool TryMidInterrupt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        static constexpr uint32 kInterrupts[] = {
            6552u, 6554u,                                           // Pummel
            72u, 1671u, 1672u,                                      // Shield Bash
            1766u, 1767u, 1768u, 1769u,                             // Kick
            2139u,                                                  // Counterspell
            8042u, 8044u, 8045u, 8046u, 10412u, 10413u, 10414u,     // Earth Shock
            15487u                                                  // Silence
        };
        for (uint32 id : kInterrupts)
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        }
        return false;
    }

    bool TryMidTaunt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        for (uint32 id : { 355u /*Taunt*/, 6795u /*Growl*/, 694u /*Mocking Blow*/ })
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        }
        return false;
    }

    bool TryMidTankMitigation(PlayerbotAI* ai, Player* bot)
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

    bool TryMidPurge(PlayerbotAI* ai, Player* bot, Unit* target)
    {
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

    bool TryMidDispelMagic(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds, bool prioritizeTank = false)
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
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 35.0f)
                continue;
            bool has = false;
            for (uint32 id : auraIds)
                if (m->HasAura(id)) { has = true; break; }
            if (!has) continue;
            if (!prioritizeTank || PlayerbotAI::IsTank(m))
                return ai->CastSpell(spellId, m);
            if (!fallback) fallback = m;
        }
        return fallback && ai->CastSpell(spellId, fallback);
    }

    bool TryMidDecurse(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds)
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
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 35.0f)
                continue;
            for (uint32 id : auraIds)
                if (m->HasAura(id) && ai->CastSpell(spellId, m))
                    return true;
        }
        return false;
    }

    bool TryMidCleansePoison(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds)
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
                return ai->CastSpell(8166 /*Poison Cleansing Totem*/, bot);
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
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 35.0f)
                continue;
            for (uint32 id : auraIds)
                if (m->HasAura(id) && ai->CastSpell(spellId, m))
                    return true;
        }
        return false;
    }

    bool TryMidCureDisease(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds)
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
                return ai->CastSpell(8170 /*Disease Cleansing Totem*/, bot);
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
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 35.0f)
                continue;
            for (uint32 id : auraIds)
                if (m->HasAura(id) && ai->CastSpell(spellId, m))
                    return true;
        }
        return false;
    }

    bool IsInBossFrontCone(Unit const* boss, Player const* bot, float maxDist, float halfConeRad = M_PI_F / 3.0f)
    {
        if (!boss || !bot || bot->GetDistance(boss) > maxDist)
            return false;
        float diff = std::fabs(boss->GetAngle(bot) - boss->GetOrientation());
        while (diff > M_PI_F)
            diff = std::fabs(diff - 2.0f * M_PI_F);
        return diff <= halfConeRad;
    }

    bool MoveBehindBoss(Player* bot, Unit const* boss, std::function<bool(uint32, float, float, float)> const& moveFn, float desiredDist = 4.0f)
    {
        if (!bot || !boss)
            return false;
        float const backAngle = boss->GetOrientation() + M_PI_F;
        return moveFn(boss->GetMapId(),
                      boss->GetPositionX() + std::cos(backAngle) * desiredDist,
                      boss->GetPositionY() + std::sin(backAngle) * desiredDist,
                      boss->GetPositionZ());
    }

    bool StepAwayFromUnit(Player* bot, Unit const* threat, std::function<bool(uint32, float, float, float)> const& moveFn, float safeDist)
    {
        if (!bot || !threat)
            return false;
        float const angle = threat->GetAngle(bot);
        return moveFn(bot->GetMapId(),
                      threat->GetPositionX() + std::cos(angle) * safeDist,
                      threat->GetPositionY() + std::sin(angle) * safeDist,
                      bot->GetPositionZ());
    }

    bool SpreadFromAllies(Player* bot, std::function<bool(uint32, float, float, float)> const& moveFn, float minDist)
    {
        Group* group = bot->GetGroup();
        if (!group)
            return false;
        float pushX = 0.0f, pushY = 0.0f;
        int count = 0;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            if (bot->GetDistance(m) < minDist)
            {
                float dx = bot->GetPositionX() - m->GetPositionX();
                float dy = bot->GetPositionY() - m->GetPositionY();
                float len = std::sqrt(dx * dx + dy * dy);
                if (len < 0.2f)
                {
                    float const a = static_cast<float>(bot->GetObjectGuid().GetCounter() % 8) * (M_PI_F / 4.0f);
                    dx = std::cos(a);
                    dy = std::sin(a);
                    len = 1.0f;
                }
                pushX += dx / len;
                pushY += dy / len;
                ++count;
            }
        }
        if (!count)
            return false;
        float const plen = std::sqrt(pushX * pushX + pushY * pushY);
        if (plen < 0.1f)
            return false;
        return moveFn(bot->GetMapId(),
                      bot->GetPositionX() + (pushX / plen) * minDist,
                      bot->GetPositionY() + (pushY / plen) * minDist,
                      bot->GetPositionZ());
    }

    bool HandleAddSwitchOrTaunt(PlayerbotAI* ai, Player* bot, Creature* add)
    {
        if (!add)
            return false;
        if (PlayerbotAI::IsTank(bot))
        {
            Unit* victim = add->GetVictim();
            if (victim && victim != bot)
            {
                SetMidTarget(ai, bot, add);
                return TryMidTaunt(ai, bot, add);
            }
            return false;
        }
        if (!ai->IsHeal(bot))
        {
            SetMidTarget(ai, bot, add);
            return true;
        }
        return false;
    }
}

// 1. Shadowfang Keep (Map 33)
bool SfkArugalDecurseAction::Execute(Event&) { return TryMidDecurse(ai, bot, { 7621u }); }
bool SfkArugalInterruptAction::Execute(Event&) { Creature* b = FindMidCreatureAct(bot, 4275, 50.0f); return b && TryMidInterrupt(ai, bot, b); }
bool SfkArugalRepositionAction::Execute(Event&)
{
    Creature* arugal = FindMidCreatureAct(bot, 4275, 65.0f);
    if (!arugal) return false;
    if (std::fabs(bot->GetPositionZ() - arugal->GetPositionZ()) > 4.0f)
        return MoveTo(33, -128.0f, 2166.0f, 155.7f);
    return MoveTo(33, arugal->GetPositionX(), arugal->GetPositionY(), arugal->GetPositionZ());
}
bool SfkNandosWorgsAction::Execute(Event&) { return HandleAddSwitchOrTaunt(ai, bot, FindNearestMidAddAct(bot, { 3861u, 3862u, 3863u }, 45.0f)); }
bool SfkOdoRageAction::Execute(Event&) { return PlayerbotAI::IsTank(bot) && TryMidTankMitigation(ai, bot); }

// 2. Blackfathom Deeps (Map 48)
bool BfdKelrisInterruptAction::Execute(Event&) { Creature* b = FindMidCreatureAct(bot, 4832, 45.0f); return b && TryMidInterrupt(ai, bot, b); }
bool BfdKelrisDispelAction::Execute(Event&) { return TryMidDispelMagic(ai, bot, { 8399u }, true); }
bool BfdAkumaiPoisonAction::Execute(Event&) { return TryMidCleansePoison(ai, bot, { 3815u }); }
bool BfdAkumaiFlankAction::Execute(Event&)
{
    Creature* akumai = FindMidCreatureAct(bot, 4829, 30.0f);
    if (!akumai) return false;
    if (PlayerbotAI::IsTank(bot)) return TryMidTankMitigation(ai, bot);
    return MoveBehindBoss(bot, akumai, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 5.0f);
}

// 3. Gnomeregan (Map 90)
bool GnomerElectrocutionerInterruptAction::Execute(Event&) { Creature* b = FindMidCreatureAct(bot, 6235, 45.0f); return b && TryMidInterrupt(ai, bot, b); }
bool GnomerElectrocutionerSpreadAction::Execute(Event&) { return SpreadFromAllies(bot, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 11.0f); }
bool GnomerPummelerFlankAction::Execute(Event&)
{
    Creature* boss = FindMidCreatureAct(bot, 6229, 25.0f);
    return boss && MoveBehindBoss(bot, boss, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 4.0f);
}
bool GnomerThermapluggBombEvadeAction::Execute(Event&)
{
    Creature* bomb = FindMidCreatureAct(bot, 7915, 6.5f);
    if (!bomb) return false;
    ai->InterruptSpell(true);
    return StepAwayFromUnit(bot, bomb, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 9.5f);
}
bool GnomerThermapluggBombFocusAction::Execute(Event&)
{
    Creature* bomb = FindMidCreatureAct(bot, 7915, 45.0f);
    if (!bomb) return false;
    SetMidTarget(ai, bot, bomb);
    return true;
}
bool GnomerThermapluggTauntAction::Execute(Event&)
{
    Creature* boss = FindMidCreatureAct(bot, 7800, 45.0f);
    if (!boss || !PlayerbotAI::IsTank(bot)) return false;
    SetMidTarget(ai, bot, boss);
    return TryMidTaunt(ai, bot, boss);
}

// 4. Razorfen Downs (Map 129)
bool RfdAmnennarInterruptAction::Execute(Event&) { Creature* b = FindMidCreatureAct(bot, 7358, 45.0f); return b && TryMidInterrupt(ai, bot, b); }
bool RfdAmnennarSpectresAction::Execute(Event&) { return HandleAddSwitchOrTaunt(ai, bot, FindMidCreatureAct(bot, 8585, 50.0f)); }
bool RfdAmnennarDispelAction::Execute(Event&)
{
    if (TryMidDispelMagic(ai, bot, { 15531u })) return true;
    Creature* boss = FindMidCreatureAct(bot, 7358, 45.0f);
    return boss && boss->HasAura(12556) && TryMidPurge(ai, bot, boss);
}
bool RfdPlaguemawDiseaseAction::Execute(Event&) { return TryMidCureDisease(ai, bot, { 12946u }); }
bool RfdMordreshInterruptAction::Execute(Event&) { Creature* b = FindMidCreatureAct(bot, 7357, 45.0f); return b && TryMidInterrupt(ai, bot, b); }

// 5. Uldaman (Map 70)
bool UldArchaedasAddsAction::Execute(Event&) { return HandleAddSwitchOrTaunt(ai, bot, FindNearestMidAddAct(bot, { 7076u, 7077u, 7309u, 10120u }, 55.0f, true, true)); }
bool UldIronayaFlankTauntAction::Execute(Event&)
{
    Creature* boss = FindMidCreatureAct(bot, 7228, 45.0f);
    if (!boss) return false;
    if (PlayerbotAI::IsTank(bot)) { SetMidTarget(ai, bot, boss); return TryMidTaunt(ai, bot, boss); }
    return MoveBehindBoss(bot, boss, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 4.5f);
}
bool UldStoneKeeperEvadeAction::Execute(Event&)
{
    Creature* storm = FindMidCreatureAct(bot, 7226, 7.5f);
    if (!storm) return false;
    ai->InterruptSpell(true);
    return StepAwayFromUnit(bot, storm, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 9.5f);
}

// 6. Zul'Farrak (Map 209)
bool ZfZumrahInterruptAction::Execute(Event&) { Creature* b = FindMidCreatureAct(bot, 7271, 45.0f); return b && TryMidInterrupt(ai, bot, b); }
bool ZfZumrahWardAddsAction::Execute(Event&)
{
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* ward = FindMidCreatureAct(bot, 7785, 45.0f)) { SetMidTarget(ai, bot, ward); return true; }
    }
    return HandleAddSwitchOrTaunt(ai, bot, FindNearestMidAddAct(bot, { 7786u, 7286u, 7276u }, 45.0f, true));
}
bool ZfGahzrillaDispelAction::Execute(Event&) { return TryMidDispelMagic(ai, bot, { 11836u }, true); }
bool ZfGahzrillaTauntAction::Execute(Event&)
{
    Creature* boss = FindMidCreatureAct(bot, 7273, 50.0f);
    if (!boss || !PlayerbotAI::IsTank(bot)) return false;
    SetMidTarget(ai, bot, boss);
    return TryMidTaunt(ai, bot, boss);
}
bool ZfAntusulInterruptAction::Execute(Event&) { Creature* b = FindMidCreatureAct(bot, 8127, 45.0f); return b && TryMidInterrupt(ai, bot, b); }
bool ZfAntusulTotemsAddsAction::Execute(Event&)
{
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* totem = FindNearestMidAddAct(bot, { 6066u, 3560u, 8179u }, 45.0f)) { SetMidTarget(ai, bot, totem); return true; }
        if (Creature* add = FindNearestMidAddAct(bot, { 8156u, 8138u }, 45.0f, true)) { SetMidTarget(ai, bot, add); return true; }
    }
    if (PlayerbotAI::IsTank(bot))
        return HandleAddSwitchOrTaunt(ai, bot, FindNearestMidAddAct(bot, { 8156u }, 45.0f, true));
    return false;
}
bool ZfUkorzAddsFlankAction::Execute(Event&)
{
    if (PlayerbotAI::IsTank(bot))
    {
        Creature* ukorz = FindMidCreatureAct(bot, 7267, 45.0f);
        if (ukorz && ukorz->GetVictim() && ukorz->GetVictim() != bot) { SetMidTarget(ai, bot, ukorz); return TryMidTaunt(ai, bot, ukorz); }
        return HandleAddSwitchOrTaunt(ai, bot, FindMidCreatureAct(bot, 7797, 45.0f));
    }
    if (Creature* add = FindNearestMidAddAct(bot, { 7787u, 7797u }, 45.0f, true)) { SetMidTarget(ai, bot, add); return true; }
    Creature* ukorz = FindMidCreatureAct(bot, 7267, 25.0f);
    return ukorz && MoveBehindBoss(bot, ukorz, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 4.5f);
}

// 7. Maraudon (Map 349)
bool MaraPrincessEvadeAction::Execute(Event&)
{
    Creature* princess = FindMidCreatureAct(bot, 12201, 50.0f);
    if (!princess) return false;
    bot->AttackStop();
    ai->InterruptSpell(true);
    return StepAwayFromUnit(bot, princess, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 16.0f);
}
bool MaraPrincessFearAction::Execute(Event&)
{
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
                    PlayerbotAI::IsTank(m) && bot->GetDistance(m) <= 30.0f && !m->HasAura(6346))
                    return ai->CastSpell(6346 /*Fear Ward*/, m);
            }
        }
    }
    if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(18499) && sServerFacade.IsSpellReady(bot, 18499))
        return ai->CastSpell(18499 /*Berserker Rage*/, bot);
    return false;
}
bool MaraPrincessTauntAction::Execute(Event&)
{
    Creature* princess = FindMidCreatureAct(bot, 12201, 50.0f);
    if (!princess || !PlayerbotAI::IsTank(bot)) return false;
    SetMidTarget(ai, bot, princess);
    return TryMidTaunt(ai, bot, princess);
}
bool MaraNoxxionSpawnsAction::Execute(Event&) { return HandleAddSwitchOrTaunt(ai, bot, FindMidCreatureAct(bot, 13456, 55.0f)); }
bool MaraNoxxionPoisonAction::Execute(Event&) { return TryMidCleansePoison(ai, bot, { 21687u }); }
bool MaraCelebrasInterruptAction::Execute(Event&) { Creature* b = FindMidCreatureAct(bot, 12225, 45.0f); return b && TryMidInterrupt(ai, bot, b); }
bool MaraCelebrasAddsAction::Execute(Event&)
{
    Creature* add = FindMidCreatureAct(bot, 13743, 50.0f);
    if (!add || PlayerbotAI::IsTank(bot) || ai->IsHeal(bot)) return false;
    SetMidTarget(ai, bot, add);
    return true;
}
bool MaraCelebrasDispelAction::Execute(Event&) { return TryMidDispelMagic(ai, bot, { 12747u }); }
bool MaraGizlockFlankSpreadAction::Execute(Event&)
{
    Creature* gizlock = FindMidCreatureAct(bot, 13601, 50.0f);
    if (!gizlock) return false;
    Spell const* ch = gizlock->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
    if (ch && ch->m_spellInfo && ch->m_spellInfo->Id == 21833 && IsInBossFrontCone(gizlock, bot, 20.0f))
    {
        ai->InterruptSpell(true);
        return MoveBehindBoss(bot, gizlock, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 5.0f);
    }
    return SpreadFromAllies(bot, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 9.5f);
}
bool MaraLandslideAddsTauntAction::Execute(Event&)
{
    if (PlayerbotAI::IsTank(bot))
    {
        Creature* boss = FindMidCreatureAct(bot, 12203, 45.0f);
        if (!boss) return false;
        SetMidTarget(ai, bot, boss);
        return TryMidTaunt(ai, bot, boss);
    }
    Creature* shard = FindMidCreatureAct(bot, 11783, 50.0f);
    if (!shard) return false;
    SetMidTarget(ai, bot, shard);
    return true;
}

// 8. Sunken Temple (Map 109)
bool StEranikusDispelAction::Execute(Event&) { return TryMidDispelMagic(ai, bot, { 12890u }, true); }
bool StEranikusFlankTauntAction::Execute(Event&)
{
    Creature* boss = FindMidCreatureAct(bot, 5709, 45.0f);
    if (!boss) return false;
    if (PlayerbotAI::IsTank(bot)) { SetMidTarget(ai, bot, boss); return TryMidTaunt(ai, bot, boss); }
    return MoveBehindBoss(bot, boss, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 5.5f);
}
bool StJammalanInterruptAction::Execute(Event&)
{
    if (Creature* j = FindMidCreatureAct(bot, 5710, 45.0f))
    {
        Spell const* sp = j->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (sp && sp->m_spellInfo && sp->m_spellInfo->Id == 12492 && TryMidInterrupt(ai, bot, j)) return true;
    }
    if (Creature* o = FindMidCreatureAct(bot, 5711, 45.0f))
    {
        Spell const* sp = o->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (sp && sp->m_spellInfo && sp->m_spellInfo->Id == 12471 && TryMidInterrupt(ai, bot, o)) return true;
    }
    return false;
}
bool StJammalanTotemOgomAction::Execute(Event&)
{
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* totem = FindMidCreatureAct(bot, 6066, 45.0f)) { SetMidTarget(ai, bot, totem); return true; }
        if (Creature* ogom = FindMidCreatureAct(bot, 5711, 50.0f))
            if (ogom->IsInCombat()) { SetMidTarget(ai, bot, ogom); return true; }
    }
    if (PlayerbotAI::IsTank(bot))
    {
        if (HandleAddSwitchOrTaunt(ai, bot, FindMidCreatureAct(bot, 5710, 45.0f))) return true;
        return HandleAddSwitchOrTaunt(ai, bot, FindMidCreatureAct(bot, 5711, 45.0f));
    }
    return false;
}
bool StJammalanDispelHexAction::Execute(Event&)
{
    if (TryMidDecurse(ai, bot, { 12493u })) return true;
    if (TryMidDispelMagic(ai, bot, { 11639u })) return true;

    Group* group = bot->GetGroup();
    if (!group) return false;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 35.0f)
            continue;
        if (!m->HasAura(12479) && !m->HasAura(12480) && !sServerFacade.IsCharmed(m))
            continue;
        if (bot->getClass() == CLASS_MAGE)
        {
            for (uint32 id : { 12826u, 12825u, 12824u, 118u })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, m))
                    return true;
        }
        if (bot->getClass() == CLASS_PALADIN)
        {
            for (uint32 id : { 10308u, 5589u, 5588u, 853u })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, m))
                    return true;
        }
    }
    return false;
}
bool StDrakesFlankTauntAction::Execute(Event&)
{
    Creature* drake = FindNearestMidAddAct(bot, { 5719u, 5720u, 5721u, 5722u }, 45.0f, true);
    if (!drake) return false;
    if (PlayerbotAI::IsTank(bot)) { SetMidTarget(ai, bot, drake); return TryMidTaunt(ai, bot, drake); }
    return MoveBehindBoss(bot, drake, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 5.5f);
}
