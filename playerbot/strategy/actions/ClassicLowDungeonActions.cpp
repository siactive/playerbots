#include "playerbot/playerbot.h"
#include "ClassicLowDungeonActions.h"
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
    inline bool IsBotStunnedAct(Player const* bot)
    {
        return !bot || bot->hasUnitState(UNIT_STAT_STUNNED) || bot->HasAuraType(SPELL_AURA_MOD_STUN) || bot->HasAura(6432);
    }

    Creature* FindLowCreatureAct(Player* bot, uint32 entry, float range, bool hostileOnly = false)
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

    Creature* FindNearestLowAddAct(Player* bot, std::initializer_list<uint32> entries, float range, bool requireInCombat = false, bool hostileOnly = true)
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

    Creature* FindUnstealthedBlackguardAct(Player* bot, float range)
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

    bool IsLowCastingAct(Creature const* boss, std::initializer_list<uint32> spellIds, bool includeChanneled = false)
    {
        if (!boss || !boss->IsAlive())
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

    Creature* FindAnyCastingEntryAct(Player* bot, std::initializer_list<uint32> entries, std::initializer_list<uint32> spellIds, float range, bool includeChanneled = false)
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
                if (IsLowCastingAct(c, spellIds, includeChanneled))
                    return c;
            }
        }
        return nullptr;
    }

    bool SetLowTarget(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return false;
        Value<ObjectGuid>* val = ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target");
        bool const changed = val->Get() != target->GetObjectGuid();
        val->Set(target->GetObjectGuid());
        bot->SetSelectionGuid(target->GetObjectGuid());
        return changed;
    }

    bool IsNonTankVictimAct(Creature const* boss, Player const* selfBot)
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

    bool TryLowInterrupt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!target || IsBotStunnedAct(bot))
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
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        }
        return false;
    }

    bool TryLowTaunt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!target || IsBotStunnedAct(bot))
            return false;
        for (uint32 id : { 355u /*Taunt*/, 6795u /*Growl*/, 694u /*Mocking Blow*/ })
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                return true;
        }
        return false;
    }

    bool TryLowTankMitigation(PlayerbotAI* ai, Player* bot)
    {
        if (!bot || IsBotStunnedAct(bot))
            return false;
        if (bot->getClass() == CLASS_WARRIOR)
        {
            if (bot->HasSpell(2565) && !bot->HasAura(2565) && sServerFacade.IsSpellReady(bot, 2565) && ai->CastSpell(2565 /*Shield Block*/, bot))
                return true;
            if (bot->GetHealthPercent() < 45.0f)
            {
                for (uint32 id : { 871u /*Shield Wall*/, 12975u /*Last Stand*/ })
                    if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, bot))
                        return true;
            }
        }
        else if (bot->getClass() == CLASS_DRUID)
        {
            for (uint32 id : { 22812u /*Barkskin*/, 22842u /*Frenzied Regen*/ })
                if (bot->HasSpell(id) && !bot->HasAura(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, bot))
                    return true;
        }
        return false;
    }

    bool TryLowDisarmedTankThreat(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!bot || !target || IsBotStunnedAct(bot))
            return false;
        if (target->GetVictim() != bot && TryLowTaunt(ai, bot, target))
            return true;
        if (bot->getClass() == CLASS_WARRIOR)
        {
            if (bot->HasSpell(2565) && !bot->HasAura(2565) && sServerFacade.IsSpellReady(bot, 2565) && ai->CastSpell(2565 /*Shield Block*/, bot))
                return true;
            for (uint32 id : { 6572u /*Revenge*/, 6343u /*Thunder Clap*/, 1160u /*Demoralizing Shout*/ })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                    return true;
        }
        return false;
    }

    bool TryLowPurge(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!target || IsBotStunnedAct(bot))
            return false;
        if (bot->getClass() == CLASS_SHAMAN)
        {
            for (uint32 id : { 8012u, 370u /*Purge*/ })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                    return true;
        }
        else if (bot->getClass() == CLASS_PRIEST)
        {
            for (uint32 id : { 988u, 527u /*Dispel Magic*/ })
                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                    return true;
        }
        return false;
    }

    // healerFirst=false -> Tank (3) > Healer (2) > DPS (1)
    // healerFirst=true  -> Healer (3) > Tank (2) > DPS (1)
    bool TryLowDispelMagic(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds, bool healerFirst = false)
    {
        if (!bot || IsBotStunnedAct(bot))
            return false;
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

        Player* best = nullptr;
        int bestScore = 0;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 35.0f)
                continue;
            bool has = false;
            for (uint32 id : auraIds)
                if (m->HasAura(id)) { has = true; break; }
            if (!has)
                continue;

            int score = 1;
            if (healerFirst)
                score = PlayerbotAI::IsHeal(m) ? 3 : (PlayerbotAI::IsTank(m) ? 2 : 1);
            else
                score = PlayerbotAI::IsTank(m) ? 3 : (PlayerbotAI::IsHeal(m) ? 2 : 1);

            if (score > bestScore)
            {
                bestScore = score;
                best = m;
            }
        }
        return best && ai->CastSpell(spellId, best);
    }

    bool TryLowDecurse(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds, bool prioritizeTankAndMelee = true)
    {
        if (!bot || IsBotStunnedAct(bot))
            return false;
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

        Player* best = nullptr;
        int bestScore = 0;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 35.0f)
                continue;
            bool has = false;
            for (uint32 id : auraIds)
                if (m->HasAura(id)) { has = true; break; }
            if (!has)
                continue;

            int score = 1;
            if (prioritizeTankAndMelee)
                score = PlayerbotAI::IsTank(m) ? 3 : (ai->IsMelee(m) ? 2 : 1);

            if (score > bestScore)
            {
                bestScore = score;
                best = m;
            }
        }
        return best && ai->CastSpell(spellId, best);
    }

    bool TryLowCleansePoison(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds)
    {
        if (!bot || IsBotStunnedAct(bot))
            return false;
        uint32 spellId = 0;
        if (bot->getClass() == CLASS_DRUID)
            spellId = bot->HasSpell(2893) ? 2893u : (bot->HasSpell(8946) ? 8946u : 0u);
        else if (bot->getClass() == CLASS_PALADIN)
            spellId = bot->HasSpell(4987) ? 4987u : (bot->HasSpell(1152) ? 1152u : 0u);
        else if (bot->getClass() == CLASS_SHAMAN)
            spellId = bot->HasSpell(526) ? 526u : 0u;

        if (!spellId)
        {
            if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(8166) && sServerFacade.IsSpellReady(bot, 8166) &&
                FindLowCreatureAct(bot, 5923 /*Poison Cleansing Totem*/, 28.0f) == nullptr)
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

        Player* best = nullptr;
        int bestScore = 0;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 35.0f)
                continue;
            bool has = false;
            for (uint32 id : auraIds)
                if (m->HasAura(id)) { has = true; break; }
            if (!has)
                continue;
            int const score = PlayerbotAI::IsTank(m) ? 3 : (PlayerbotAI::IsHeal(m) ? 2 : 1);
            if (score > bestScore)
            {
                bestScore = score;
                best = m;
            }
        }
        return best && ai->CastSpell(spellId, best);
    }

    bool TryLowFearCounter(PlayerbotAI* ai, Player* bot)
    {
        if (!bot || IsBotStunnedAct(bot))
            return false;
        if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(8143) && sServerFacade.IsSpellReady(bot, 8143) &&
            FindLowCreatureAct(bot, 5913 /*Tremor Totem*/, 28.0f) == nullptr)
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
            if (!bot->HasAura(6346))
                return ai->CastSpell(6346 /*Fear Ward*/, bot);
        }
        if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(18499) && !bot->HasAura(18499) && sServerFacade.IsSpellReady(bot, 18499))
            return ai->CastSpell(18499 /*Berserker Rage*/, bot);
        return false;
    }

    bool TryPaladinFreedomOnTank(PlayerbotAI* ai, Player* bot)
    {
        if (!bot || IsBotStunnedAct(bot) || bot->getClass() != CLASS_PALADIN || !bot->HasSpell(1044) || !sServerFacade.IsSpellReady(bot, 1044))
            return false;
        Group* group = bot->GetGroup();
        if (!group)
        {
            if ((bot->HasAura(8142) || sServerFacade.IsInRoots(bot)) && !bot->HasAura(1044))
                return ai->CastSpell(1044 /*Blessing of Freedom*/, bot);
            return false;
        }
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || bot->GetDistance(m) > 30.0f)
                continue;
            if (PlayerbotAI::IsTank(m) && (m->HasAura(8142) || sServerFacade.IsInRoots(m)) && !m->HasAura(1044))
                return ai->CastSpell(1044 /*Blessing of Freedom*/, m);
        }
        return false;
    }

    bool IsUnsnaredFleeCandidateAct(Creature const* c)
    {
        if (!c || !c->IsAlive() || !c->IsInCombat() || c->GetHealthPercent() > 25.0f)
            return false;
        if (c->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED) ||
            c->HasAuraType(SPELL_AURA_MOD_ROOT) ||
            c->HasAuraType(SPELL_AURA_MOD_STUN))
            return false;
        return true;
    }

    bool TryLowProactiveSnare(PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> entries, float range = 35.0f)
    {
        if (!bot || IsBotStunnedAct(bot))
            return false;
        for (uint32 entry : entries)
        {
            Creature* target = FindLowCreatureAct(bot, entry, range, true);
            if (!target || !IsUnsnaredFleeCandidateAct(target))
                continue;
            float const dist = bot->GetDistance(target);
            switch (bot->getClass())
            {
                case CLASS_WARRIOR:
                    if (dist <= 7.5f)
                    {
                        for (uint32 id : { 7373u, 7372u, 1715u /*Hamstring*/ })
                            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                                return true;
                    }
                    break;
                case CLASS_HUNTER:
                    if (dist >= 8.0f && dist <= 35.0f && bot->HasSpell(5116) && sServerFacade.IsSpellReady(bot, 5116) && ai->CastSpell(5116 /*Concussive Shot*/, target))
                        return true;
                    if (dist <= 7.5f)
                    {
                        for (uint32 id : { 14268u, 14267u, 2974u /*Wing Clip*/ })
                            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                                return true;
                    }
                    break;
                case CLASS_MAGE:
                    if (dist <= 30.0f && bot->HasSpell(116) && sServerFacade.IsSpellReady(bot, 116) && ai->CastSpell(116 /*Frostbolt R1*/, target))
                        return true;
                    break;
                case CLASS_SHAMAN:
                    if (dist <= 20.0f)
                    {
                        for (uint32 id : { 8058u, 8056u /*Frost Shock*/ })
                            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                                return true;
                    }
                    if (dist <= 10.0f && bot->HasSpell(2484) && sServerFacade.IsSpellReady(bot, 2484) && ai->CastSpell(2484 /*Earthbind Totem*/, bot))
                        return true;
                    break;
                case CLASS_ROGUE:
                    if (dist <= 7.0f)
                    {
                        if (bot->HasSpell(408) && bot->GetComboPoints() > 0 &&
                            bot->GetComboTargetGuid() == target->GetObjectGuid() &&
                            sServerFacade.IsSpellReady(bot, 408) && ai->CastSpell(408 /*Kidney Shot*/, target))
                            return true;
                        if (target->GetHealthPercent() <= 16.0f || target->hasUnitState(UNIT_STAT_FLEEING))
                        {
                            for (uint32 id : { 8629u, 1777u, 1776u /*Gouge*/ })
                                if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                                    return true;
                        }
                    }
                    break;
                case CLASS_DRUID:
                    if (dist >= 8.0f && dist <= 25.0f && bot->HasSpell(16979) && sServerFacade.IsSpellReady(bot, 16979) && ai->CastSpell(16979 /*Feral Charge*/, target))
                        return true;
                    if (dist <= 30.0f && !bot->IsShapeShifted())
                    {
                        for (uint32 id : { 5195u, 1062u, 339u /*Entangling Roots*/ })
                            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id) && ai->CastSpell(id, target))
                                return true;
                    }
                    break;
                default:
                    break;
            }
        }
        return false;
    }

    bool IsNatureOnlyCasterAct(PlayerbotAI* ai, Player* bot)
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

    bool MoveBehindBossAct(Player* bot, Unit const* boss, std::function<bool(uint32, float, float, float)> const& moveFn, float desiredDist = 3.5f)
    {
        if (!bot || !boss)
            return false;
        float const backAngle = boss->GetOrientation() + M_PI_F;
        return moveFn(boss->GetMapId(),
                      boss->GetPositionX() + std::cos(backAngle) * desiredDist,
                      boss->GetPositionY() + std::sin(backAngle) * desiredDist,
                      boss->GetPositionZ());
    }

    bool StepAwayFromUnitAct(Player* bot, Unit const* threat, std::function<bool(uint32, float, float, float)> const& moveFn, float safeDist)
    {
        if (!bot || !threat)
            return false;
        float const angle = threat->GetAngle(bot);
        return moveFn(bot->GetMapId(),
                      threat->GetPositionX() + std::cos(angle) * safeDist,
                      threat->GetPositionY() + std::sin(angle) * safeDist,
                      bot->GetPositionZ());
    }

    bool SpreadFromAlliesAct(Player* bot, std::function<bool(uint32, float, float, float)> const& moveFn, float minDist, float stepDist)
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
                      bot->GetPositionX() + (pushX / plen) * stepDist,
                      bot->GetPositionY() + (pushY / plen) * stepDist,
                      bot->GetPositionZ());
    }

    bool HandleAddSwitchOrTauntAct(PlayerbotAI* ai, Player* bot, Creature* add)
    {
        if (!add)
            return false;
        if (PlayerbotAI::IsTank(bot))
        {
            if (IsNonTankVictimAct(add, bot))
            {
                SetLowTarget(ai, bot, add);
                return TryLowTaunt(ai, bot, add);
            }
            return false;
        }
        if (!PlayerbotAI::IsHeal(bot))
            return SetLowTarget(ai, bot, add);
        return false;
    }

    Player* FindCharmedPartyMemberAct(Player* bot, uint32 charmSpellId, float maxRange = 35.0f)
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

// 1. Ragefire Chasm (Map 389)
bool RfcTaragamanTauntAction::Execute(Event&)
{
    if (!PlayerbotAI::IsTank(bot) || IsBotStunnedAct(bot))
        return false;
    if (Creature* taragaman = FindLowCreatureAct(bot, 11520, 45.0f, true))
    {
        if (taragaman->IsInCombat())
        {
            SetLowTarget(ai, bot, taragaman);
            if (taragaman->GetVictim() != bot && TryLowTaunt(ai, bot, taragaman))
                return true;
            if (bot->GetDistance(taragaman) > ATTACK_DISTANCE + 1.5f)
                return MoveNear(taragaman, 2.5f);
        }
    }
    if (Creature* oggleflint = FindLowCreatureAct(bot, 11517, 40.0f, true))
    {
        if (IsNonTankVictimAct(oggleflint, bot))
        {
            SetLowTarget(ai, bot, oggleflint);
            return TryLowTaunt(ai, bot, oggleflint);
        }
    }
    return false;
}

bool RfcTaragamanPositionAction::Execute(Event&)
{
    if (PlayerbotAI::IsTank(bot) || PlayerbotAI::IsHeal(bot) || !ai->IsMelee(bot))
        return false;
    if (Creature* taragaman = FindLowCreatureAct(bot, 11520, 25.0f, true))
    {
        if (taragaman->IsInCombat() && bot->GetHealthPercent() < 40.0f && bot->GetDistance(taragaman) < 11.0f)
        {
            bot->AttackStop();
            return StepAwayFromUnitAct(bot, taragaman, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 12.5f);
        }
    }
    if (Creature* oggleflint = FindLowCreatureAct(bot, 11517, 15.0f, true))
    {
        if (oggleflint->IsInCombat() && bot->GetDistance(oggleflint) <= 10.0f && oggleflint->HasInArc(bot, M_PI_F * 0.65f))
            return MoveBehindBossAct(bot, oggleflint, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 3.5f);
    }
    return false;
}

bool RfcJergoshInterruptAction::Execute(Event&)
{
    Creature* jergosh = FindLowCreatureAct(bot, 11518, 40.0f, true);
    return jergosh && IsLowCastingAct(jergosh, { 20800u }) && TryLowInterrupt(ai, bot, jergosh);
}

bool RfcJergoshCleanseAction::Execute(Event&)
{
    if (TryLowDispelMagic(ai, bot, { 20800u /*Immolate*/ }))
        return true;
    if (TryLowDecurse(ai, bot, { 18267u /*Curse of Weakness*/ }, true))
        return true;
    return TryLowCleansePoison(ai, bot, { 744u /*Poison*/, 3616u });
}

// 2. The Deadmines (Map 36)
bool DeadmRhahkzorInterruptAction::Execute(Event&)
{
    Creature* gilnid = FindLowCreatureAct(bot, 1763, 40.0f, true);
    return gilnid && IsLowCastingAct(gilnid, { 5213u /*Molten Metal*/ }) && TryLowInterrupt(ai, bot, gilnid);
}

bool DeadmRhahkzorTankAction::Execute(Event&)
{
    if (!PlayerbotAI::IsTank(bot) || IsBotStunnedAct(bot))
        return false;
    if (Creature* rhahkzor = FindLowCreatureAct(bot, 644, 40.0f, true))
    {
        if (IsNonTankVictimAct(rhahkzor, bot))
        {
            SetLowTarget(ai, bot, rhahkzor);
            if (TryLowTaunt(ai, bot, rhahkzor))
                return true;
        }
    }
    if (Creature* gilnid = FindLowCreatureAct(bot, 1763, 40.0f, true))
    {
        if (IsNonTankVictimAct(gilnid, bot))
        {
            SetLowTarget(ai, bot, gilnid);
            if (TryLowTaunt(ai, bot, gilnid))
                return true;
        }
    }
    return TryLowTankMitigation(ai, bot);
}

bool DeadmSneedFearDispelAction::Execute(Event&)
{
    if (TryLowDispelMagic(ai, bot, { 7399u /*Terrify*/ }))
        return true;
    return TryLowFearCounter(ai, bot);
}

bool DeadmSneedEjectAction::Execute(Event&)
{
    Creature* sneed = FindLowCreatureAct(bot, 643, 45.0f, true);
    if (!sneed)
        return false;
    if (PlayerbotAI::IsTank(bot))
    {
        bool const switched = SetLowTarget(ai, bot, sneed);
        if (sneed->GetVictim() != bot && TryLowTaunt(ai, bot, sneed))
            return true;
        if ((bot->HasAura(6713 /*Disarm*/) || bot->HasAuraType(SPELL_AURA_MOD_DISARM)) && TryLowDisarmedTankThreat(ai, bot, sneed))
            return true;
        return switched;
    }
    if (!PlayerbotAI::IsHeal(bot))
        return SetLowTarget(ai, bot, sneed);
    return false;
}

bool DeadmSmiteReacquireAction::Execute(Event&)
{
    if (!PlayerbotAI::IsTank(bot) || IsBotStunnedAct(bot))
        return false;
    Creature* smite = FindLowCreatureAct(bot, 646, 50.0f, true);
    if (!smite || !smite->IsInCombat())
        return false;
    bool const switched = SetLowTarget(ai, bot, smite);
    if (smite->GetVictim() != bot && TryLowTaunt(ai, bot, smite))
        return true;
    if (bot->GetDistance(smite) > ATTACK_DISTANCE + 1.5f && MoveNear(smite, 2.5f))
        return true;
    if ((smite->GetHealthPercent() < 34.0f || smite->HasAura(6436 /*Smite's Hammer*/)) && TryLowTankMitigation(ai, bot))
        return true;
    return switched;
}

bool DeadmGreenskinInterruptAction::Execute(Event&)
{
    if (Creature* cookie = FindLowCreatureAct(bot, 645, 40.0f, true))
    {
        if (IsLowCastingAct(cookie, { 5174u /*Cookie's Cooking*/, 6306u /*Acid Splash*/ }) && TryLowInterrupt(ai, bot, cookie))
            return true;
    }
    if (Creature* greenskin = FindLowCreatureAct(bot, 647, 40.0f, true))
    {
        if (IsLowCastingAct(greenskin, { 5208u /*Poisoned Harpoon*/ }) && TryLowInterrupt(ai, bot, greenskin))
            return true;
    }
    return false;
}

bool DeadmGreenskinMechanicsAction::Execute(Event&)
{
    if (TryLowCleansePoison(ai, bot, { 5208u /*Poisoned Harpoon*/ }))
        return true;
    if (TryLowProactiveSnare(ai, bot, { 645u /*Cookie*/ }))
        return true;
    if (!PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsHeal(bot) && ai->IsMelee(bot))
    {
        Creature* greenskin = FindLowCreatureAct(bot, 647, 15.0f, true);
        if (greenskin && greenskin->IsInCombat() && bot->GetDistance(greenskin) <= 10.0f && greenskin->HasInArc(bot, M_PI_F * 0.65f))
            return MoveBehindBossAct(bot, greenskin, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 3.5f);
    }
    return false;
}

bool DeadmVanCleefAddsAction::Execute(Event&)
{
    Creature* add = FindUnstealthedBlackguardAct(bot, 45.0f);
    Creature* vancleef = FindLowCreatureAct(bot, 639, 45.0f, true);
    if (PlayerbotAI::IsTank(bot))
    {
        if (IsBotStunnedAct(bot))
            return false;
        if (vancleef && IsNonTankVictimAct(vancleef, bot))
        {
            SetLowTarget(ai, bot, vancleef);
            if (TryLowTaunt(ai, bot, vancleef))
                return true;
        }
        if (add && IsNonTankVictimAct(add, bot))
        {
            SetLowTarget(ai, bot, add);
            if (TryLowTaunt(ai, bot, add))
                return true;
        }
        if (vancleef && vancleef->IsInCombat() && vancleef->GetVictim() == bot && TryLowTankMitigation(ai, bot))
            return true;
        return false;
    }
    if (add && !PlayerbotAI::IsHeal(bot))
        return SetLowTarget(ai, bot, add);
    return false;
}

// 3. Wailing Caverns (Map 43)
bool WcFanglordsInterruptAction::Execute(Event&)
{
    // Prioritize heals & sleep casts before Lightning Bolt
    if (Creature* prio = FindAnyCastingEntryAct(bot, { 3671u, 3669u, 3670u, 3673u }, { 5187u, 5188u, 6778u, 700u, 8040u }, 45.0f))
        if (TryLowInterrupt(ai, bot, prio))
            return true;
    if (Creature* caster = FindAnyCastingEntryAct(bot, { 3671u, 3669u, 3670u, 3673u }, { 9532u }, 45.0f))
        return TryLowInterrupt(ai, bot, caster);
    return false;
}

bool WcFanglordsDispelSnareAction::Execute(Event&)
{
    // Wake sleeping tank/healer first, then dispel Thunderclap
    if (TryLowDispelMagic(ai, bot, { 700u /*Sleep*/, 8040u /*Druid's Slumber*/ }, false))
        return true;
    if (TryLowDispelMagic(ai, bot, { 8147u /*Thunderclap*/ }, false))
        return true;
    if (TryLowCleansePoison(ai, bot, { 744u /*Poison*/ }))
        return true;
    return TryLowProactiveSnare(ai, bot, { 3671u /*Lady Anacondra*/ });
}

bool WcVerdanInterruptAction::Execute(Event&)
{
    if (Creature* verdan = FindLowCreatureAct(bot, 5775, 45.0f, true))
    {
        if (IsLowCastingAct(verdan, { 8142u /*Grasping Vines*/ }) && TryLowInterrupt(ai, bot, verdan))
            return true;
    }
    if (Creature* skum = FindLowCreatureAct(bot, 3674, 45.0f, true))
    {
        if (IsLowCastingAct(skum, { 6254u /*Chained Bolt*/ }) && TryLowInterrupt(ai, bot, skum))
            return true;
    }
    return false;
}

bool WcVerdanMechanicsAction::Execute(Event&)
{
    if (TryLowDispelMagic(ai, bot, { 8142u /*Grasping Vines*/ }, false))
        return true;
    if (TryPaladinFreedomOnTank(ai, bot))
        return true;
    if (PlayerbotAI::IsTank(bot) && !IsBotStunnedAct(bot))
    {
        if (Creature* verdan = FindLowCreatureAct(bot, 5775, 45.0f, true))
        {
            if (IsNonTankVictimAct(verdan, bot))
            {
                SetLowTarget(ai, bot, verdan);
                if (TryLowTaunt(ai, bot, verdan))
                    return true;
            }
            if (verdan->IsInCombat() && verdan->GetVictim() == bot && TryLowTankMitigation(ai, bot))
                return true;
        }
    }
    return TryLowProactiveSnare(ai, bot, { 3674u /*Skum*/ });
}

bool WcMutanusInterruptAction::Execute(Event&)
{
    Creature* mutanus = FindLowCreatureAct(bot, 3654, 45.0f, true);
    return mutanus && IsLowCastingAct(mutanus, { 7967u /*Naralex's Nightmare*/ }) && TryLowInterrupt(ai, bot, mutanus);
}

bool WcMutanusDispelTauntAction::Execute(Event&)
{
    if (TryLowDispelMagic(ai, bot, { 7967u /*Naralex's Nightmare*/, 7399u /*Terrify*/ }, false))
        return true;
    if (PlayerbotAI::IsTank(bot) && !IsBotStunnedAct(bot))
    {
        if (Creature* mutanus = FindLowCreatureAct(bot, 3654, 50.0f, true))
        {
            Unit* victim = mutanus->GetVictim();
            if (victim && (victim->GetEntry() == 3678 /*Disciple of Naralex*/ || IsNonTankVictimAct(mutanus, bot)))
            {
                SetLowTarget(ai, bot, mutanus);
                if (TryLowTaunt(ai, bot, mutanus))
                    return true;
            }
        }
    }
    if (TryLowFearCounter(ai, bot))
        return true;
    return TryLowDispelMagic(ai, bot, { 8150u /*Thundercrack*/ }, false);
}

// 4. The Stockade (Map 34)
bool StockTargorrMechanicsAction::Execute(Event&)
{
    if (PlayerbotAI::IsTank(bot) && !IsBotStunnedAct(bot))
    {
        for (uint32 entry : { 1666u /*Kam Deepfury*/, 1696u /*Targorr*/, 1720u /*Bruegal*/ })
        {
            if (Creature* boss = FindLowCreatureAct(bot, entry, 40.0f, true))
            {
                if (IsNonTankVictimAct(boss, bot))
                {
                    SetLowTarget(ai, bot, boss);
                    if (TryLowTaunt(ai, bot, boss))
                        return true;
                }
            }
        }
        if (Creature* targorr = FindLowCreatureAct(bot, 1696, 35.0f, true))
        {
            if (targorr->IsInCombat() && TryLowTankMitigation(ai, bot))
                return true;
        }
    }
    return TryLowProactiveSnare(ai, bot, { 1666u /*Kam Deepfury*/, 1720u /*Bruegal Ironknuckle*/ });
}

bool StockHamhockInterruptPurgeAction::Execute(Event&)
{
    Creature* hamhock = FindLowCreatureAct(bot, 1717, 45.0f, true);
    if (!hamhock)
        return false;
    if (IsLowCastingAct(hamhock, { 421u /*Chain Lightning*/ }) && TryLowInterrupt(ai, bot, hamhock))
        return true;
    return hamhock->HasAura(6742 /*Bloodlust*/) && TryLowPurge(ai, bot, hamhock);
}

bool StockHamhockSpreadAction::Execute(Event&)
{
    return SpreadFromAlliesAct(bot, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 7.5f, 8.8f);
}

bool StockBazilDispelFearAction::Execute(Event&)
{
    if (TryLowDispelMagic(ai, bot, { 7964u /*Smoke Bomb*/ }, true /*Healer -> Tank*/))
        return true;
    return TryLowFearCounter(ai, bot);
}

bool StockBazilSnareAction::Execute(Event&)
{
    return TryLowProactiveSnare(ai, bot, { 1716u /*Bazil Thredd*/, 1663u /*Dextren Ward*/ });
}

// 5. Razorfen Kraul (Map 47)
bool RfkHalmgarInterruptAction::Execute(Event&)
{
    Creature* caster = FindAnyCastingEntryAct(bot, { 4842u, 6168u }, { 9532u /*Lightning Bolt*/ }, 45.0f);
    return caster && TryLowInterrupt(ai, bot, caster);
}

bool RfkHalmgarTotemsAddsAction::Execute(Event&)
{
    if (!PlayerbotAI::IsTank(bot) && !PlayerbotAI::IsHeal(bot))
    {
        if (Creature* totem = FindLowCreatureAct(bot, 2630 /*Earthbind Totem*/, 40.0f, true))
        {
            if (SetLowTarget(ai, bot, totem))
                return true;
        }
        if (!IsNatureOnlyCasterAct(ai, bot))
        {
            if (Creature* rumbler = FindNearestLowAddAct(bot, { 4528u /*Stone Rumbler*/ }, 45.0f, true))
            {
                if (SetLowTarget(ai, bot, rumbler))
                    return true;
            }
        }
        else
        {
            AiObjectContext* context = ai->GetAiObjectContext();
            Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
            if (cur && cur->GetEntry() == 4528)
            {
                if (Creature* boss = FindNearestLowAddAct(bot, { 4842u, 6168u }, 45.0f, true))
                {
                    if (SetLowTarget(ai, bot, boss))
                        return true;
                }
            }
        }
    }
    if (PlayerbotAI::IsTank(bot))
    {
        if (HandleAddSwitchOrTauntAct(ai, bot, FindNearestLowAddAct(bot, { 4528u /*Stone Rumbler*/ }, 45.0f, true)))
            return true;
    }
    return TryLowProactiveSnare(ai, bot, { 6168u /*Roogug*/, 4842u /*Earthcaller Halmgar*/ });
}

bool RfkJargbaInterruptMcAction::Execute(Event&)
{
    if (Player* charmed = FindCharmedPartyMemberAct(bot, 14515 /*Dominate Mind*/))
    {
        if (TryLowPurge(ai, bot, charmed))
            return true;
    }
    if (Creature* jargba = FindLowCreatureAct(bot, 4428, 45.0f, true))
    {
        if (IsLowCastingAct(jargba, { 14515u /*Dominate Mind*/ }, true) && TryLowInterrupt(ai, bot, jargba))
            return true;
    }
    if (Creature* aggem = FindLowCreatureAct(bot, 4424, 45.0f, true))
    {
        if (IsLowCastingAct(aggem, { 14900u /*Chain Heal*/, 8286u /*Summon Boar Spirit*/ }) && TryLowInterrupt(ai, bot, aggem))
            return true;
    }
    if (Creature* jargba = FindLowCreatureAct(bot, 4428, 45.0f, true))
    {
        if (IsLowCastingAct(jargba, { 9613u /*Shadow Bolt*/ }) && TryLowInterrupt(ai, bot, jargba))
            return true;
    }
    return false;
}

bool RfkJargbaAddsAction::Execute(Event&)
{
    return HandleAddSwitchOrTauntAct(ai, bot, FindLowCreatureAct(bot, 6021 /*Boar Spirit*/, 45.0f, true));
}

bool RfkRamtuskSpearhideAction::Execute(Event&)
{
    if (Creature* casting = FindAnyCastingEntryAct(bot, { 4438u /*Razorfen Spearhide*/ }, { 8259u /*Whirling Barrage*/ }, 40.0f, true))
    {
        if (TryLowInterrupt(ai, bot, casting))
            return true;
    }
    if (TryLowProactiveSnare(ai, bot, { 4438u /*Razorfen Spearhide*/ }))
        return true;
    return HandleAddSwitchOrTauntAct(ai, bot, FindNearestLowAddAct(bot, { 4438u /*Razorfen Spearhide*/ }, 45.0f, true));
}

bool RfkRamtuskDispelTankAction::Execute(Event&)
{
    if (TryLowDispelMagic(ai, bot, { 15548u /*Thunderclap*/ }, false))
        return true;
    if (PlayerbotAI::IsTank(bot) && !IsBotStunnedAct(bot))
    {
        if (Creature* agathelos = FindLowCreatureAct(bot, 4422, 45.0f, true))
        {
            if (IsNonTankVictimAct(agathelos, bot))
            {
                SetLowTarget(ai, bot, agathelos);
                if (TryLowTaunt(ai, bot, agathelos))
                    return true;
            }
            if (agathelos->IsInCombat() && bot->GetDistance(agathelos) > ATTACK_DISTANCE + 1.5f && MoveNear(agathelos, 2.5f))
                return true;
            if (agathelos->IsInCombat() && TryLowTankMitigation(ai, bot))
                return true;
        }
    }
    return false;
}

bool RfkCharlgaInterruptPurgeAction::Execute(Event&)
{
    Creature* charlga = FindLowCreatureAct(bot, 4421, 45.0f, true);
    if (charlga && !charlga->HasAura(8361 /*Purity*/))
    {
        if (IsLowCastingAct(charlga, { 8292u /*Chain Bolt*/ }) && TryLowInterrupt(ai, bot, charlga))
            return true;
        if (charlga->HasAura(6077 /*Renew*/) && TryLowPurge(ai, bot, charlga))
            return true;
    }
    AiObjectContext* context = ai->GetAiObjectContext();
    std::list<ObjectGuid> const attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& g : attackers)
    {
        Unit* u = ai->GetUnit(g);
        if (u && u->IsAlive() && bot->CanAttack(u) && bot->GetDistance(u) <= 30.0f &&
            !u->HasAura(8361) && u->HasAura(6077 /*Renew*/) && TryLowPurge(ai, bot, u))
            return true;
    }
    return false;
}

bool RfkCharlgaSpreadAction::Execute(Event&)
{
    return SpreadFromAlliesAct(bot, [this](uint32 m, float x, float y, float z) { return MoveTo(m, x, y, z); }, 8.5f, 9.2f);
}
