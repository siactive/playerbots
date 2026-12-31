#include "playerbot/playerbot.h"
#include "ClassicMidDungeonTriggers.h"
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
    bool IsMidMap(Player const* bot, uint32 mapId)
    {
        return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == mapId;
    }

    Creature* FindMidCreature(Player* bot, uint32 entry, float range, bool aliveOnly = true)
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
            if (!u || (aliveOnly && !u->IsAlive()))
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

    Creature* FindNearestMidAdd(Player* bot, std::initializer_list<uint32> entries, float range, bool requireInCombat = false, bool skipStoned = false)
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

    bool IsBossCastingAny(Creature const* boss, std::initializer_list<uint32> spellIds, bool includeChanneled = false)
    {
        if (!boss)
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

    bool CanMidDecurse(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_MAGE && bot->HasSpell(475)) || (cls == CLASS_DRUID && bot->HasSpell(2782));
    }

    bool CanMidDispelMagic(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_PRIEST && (bot->HasSpell(988) || bot->HasSpell(527))) ||
               (cls == CLASS_PALADIN && bot->HasSpell(4987));
    }

    bool CanMidCleansePoison(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_DRUID && (bot->HasSpell(2893) || bot->HasSpell(8946))) ||
               (cls == CLASS_PALADIN && (bot->HasSpell(4987) || bot->HasSpell(1152))) ||
               (cls == CLASS_SHAMAN && (bot->HasSpell(526) || bot->HasSpell(8166)));
    }

    bool CanMidCureDisease(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_PRIEST && (bot->HasSpell(552) || bot->HasSpell(528))) ||
               (cls == CLASS_PALADIN && (bot->HasSpell(4987) || bot->HasSpell(1152))) ||
               (cls == CLASS_SHAMAN && (bot->HasSpell(2870) || bot->HasSpell(8170)));
    }

    bool CanMidPurge(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_SHAMAN && (bot->HasSpell(8012) || bot->HasSpell(370))) ||
               (cls == CLASS_PRIEST && (bot->HasSpell(988) || bot->HasSpell(527)));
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

    bool ShouldTankTauntOffNonTank(PlayerbotAI* ai, Player* bot, Creature* mob)
    {
        (void)ai;
        return mob && PlayerbotAI::IsTank(bot) && IsNonTankVictim(mob, bot);
    }

    bool ShouldDpsSwitchToAdd(PlayerbotAI* ai, Player* bot, Creature* add)
    {
        if (!add || PlayerbotAI::IsTank(bot) || ai->IsHeal(bot))
            return false;
        AiObjectContext* context = ai->GetAiObjectContext();
        return AI_VALUE(ObjectGuid, "current target") != add->GetObjectGuid();
    }

    bool IsPrincessDustFieldActive(Creature const* princess)
    {
        return princess && (princess->HasAura(21909) || IsBossCastingAny(princess, { 21909u }));
    }

    bool HasCharmedPartyMember(Player* bot, float maxRange = 35.0f)
    {
        Group* group = bot->GetGroup();
        if (!group)
            return false;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            if (bot->GetDistance(m) > maxRange)
                continue;
            if (m->HasAura(12479) || m->HasAura(12480) || sServerFacade.IsCharmed(m))
                return true;
        }
        return false;
    }

    bool CanMidCcCharmed(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_MAGE && (bot->HasSpell(12826) || bot->HasSpell(12825) || bot->HasSpell(12824) || bot->HasSpell(118))) ||
               (cls == CLASS_PALADIN && (bot->HasSpell(10308) || bot->HasSpell(5589) || bot->HasSpell(5588) || bot->HasSpell(853)));
    }

    bool HasReadyMidInterrupt(Player* bot)
    {
        if (!bot || bot->hasUnitState(UNIT_STAT_STUNNED) || bot->HasAuraType(SPELL_AURA_MOD_STUN))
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
        {
            if (bot->HasSpell(id) && sServerFacade.IsSpellReady(bot, id))
                return true;
        }
        return false;
    }

    bool HasReadyMidTankMitigation(Player* bot)
    {
        if (!bot || bot->hasUnitState(UNIT_STAT_STUNNED) || bot->HasAuraType(SPELL_AURA_MOD_STUN))
            return false;
        if (bot->getClass() == CLASS_WARRIOR)
        {
            for (uint32 id : { 2565u /*Shield Block*/, 871u /*Shield Wall*/, 12975u /*Last Stand*/ })
                if (bot->HasSpell(id) && !bot->HasAura(id) && sServerFacade.IsSpellReady(bot, id))
                    return true;
        }
        else if (bot->getClass() == CLASS_DRUID)
        {
            for (uint32 id : { 22842u /*Frenzied Regen*/, 22812u /*Barkskin*/ })
                if (bot->HasSpell(id) && !bot->HasAura(id) && sServerFacade.IsSpellReady(bot, id))
                    return true;
        }
        return false;
    }
}

// 1. Shadowfang Keep (Map 33)
bool SfkArugalDecurseTrigger::IsActive()
{
    return IsMidMap(bot, 33) && CanMidDecurse(bot) && HasPartyAura(bot, { 7621u /*Arugal's Curse*/ });
}
bool SfkArugalInterruptTrigger::IsActive()
{
    if (!IsMidMap(bot, 33)) return false;
    return IsBossCastingAny(FindMidCreature(bot, 4275, 50.0f), { 7588u /*Void Bolt*/ });
}
bool SfkArugalRepositionTrigger::IsActive()
{
    if (!IsMidMap(bot, 33) || ai->IsHeal(bot)) return false;
    Creature* arugal = FindMidCreature(bot, 4275, 65.0f);
    if (!arugal || !arugal->IsInCombat()) return false;
    float const dz = std::fabs(bot->GetPositionZ() - arugal->GetPositionZ());
    return !sServerFacade.IsWithinLOSInMap(bot, arugal) || (dz > 4.0f && bot->GetDistance(arugal) > 18.0f);
}
bool SfkNandosWorgsTrigger::IsActive()
{
    if (!IsMidMap(bot, 33)) return false;
    Creature* worg = FindNearestMidAdd(bot, { 3861u, 3862u, 3863u }, 45.0f);
    return ShouldDpsSwitchToAdd(ai, bot, worg) || ShouldTankTauntOffNonTank(ai, bot, worg);
}
bool SfkOdoRageTrigger::IsActive()
{
    if (!IsMidMap(bot, 33) || !PlayerbotAI::IsTank(bot)) return false;
    Creature* odo = FindMidCreature(bot, 4279, 40.0f);
    return odo && (odo->HasAura(7481) || odo->HasAura(7483) || odo->HasAura(7484));
}

// 2. Blackfathom Deeps (Map 48)
bool BfdKelrisInterruptTrigger::IsActive()
{
    if (!IsMidMap(bot, 48) || !HasReadyMidInterrupt(bot)) return false;
    return IsBossCastingAny(FindMidCreature(bot, 4832, 45.0f), { 15587u /*Mind Blast*/, 8399u /*Sleep*/ });
}
bool BfdKelrisDispelTrigger::IsActive()
{
    return IsMidMap(bot, 48) && CanMidDispelMagic(bot) && HasPartyAura(bot, { 8399u /*Sleep*/ });
}
bool BfdAkumaiPoisonTrigger::IsActive()
{
    return IsMidMap(bot, 48) && CanMidCleansePoison(bot) && HasPartyAura(bot, { 3815u /*Poison Cloud*/ });
}
bool BfdAkumaiFlankTrigger::IsActive()
{
    if (!IsMidMap(bot, 48) || ai->IsHeal(bot)) return false;
    Creature* akumai = FindMidCreature(bot, 4829, 30.0f);
    if (!akumai || !akumai->IsInCombat()) return false;
    if (PlayerbotAI::IsTank(bot)) return akumai->HasAura(3490 /*Frenzied Rage*/) && HasReadyMidTankMitigation(bot);
    if (!ai->IsMelee(bot)) return false;
    return IsInBossFrontCone(akumai, bot, 16.0f);
}

// 3. Gnomeregan (Map 90)
bool GnomerElectrocutionerInterruptTrigger::IsActive()
{
    if (!IsMidMap(bot, 90)) return false;
    return IsBossCastingAny(FindMidCreature(bot, 6235, 45.0f), { 11085u /*Chain Bolt*/, 11082u /*Megavolt*/ });
}
bool GnomerElectrocutionerSpreadTrigger::IsActive()
{
    if (!IsMidMap(bot, 90) || PlayerbotAI::IsTank(bot) || (!ai->IsRanged(bot) && !ai->IsHeal(bot))) return false;
    return FindMidCreature(bot, 6235, 50.0f) && IsBotTooCloseToAlly(bot, 10.0f);
}
bool GnomerPummelerFlankTrigger::IsActive()
{
    if (!IsMidMap(bot, 90) || PlayerbotAI::IsTank(bot) || ai->IsHeal(bot)) return false;
    Creature* boss = FindMidCreature(bot, 6229, 25.0f);
    return boss && boss->IsInCombat() && IsInBossFrontCone(boss, bot, 16.0f);
}
bool GnomerThermapluggBombEvadeTrigger::IsActive()
{
    if (!IsMidMap(bot, 90)) return false;
    return FindMidCreature(bot, 7915 /*Walking Bomb*/, 6.5f) != nullptr;
}
bool GnomerThermapluggBombFocusTrigger::IsActive()
{
    if (!IsMidMap(bot, 90) || PlayerbotAI::IsTank(bot) || ai->IsHeal(bot) || !ai->IsRanged(bot)) return false;
    Creature* bomb = FindMidCreature(bot, 7915 /*Walking Bomb*/, 45.0f);
    return ShouldDpsSwitchToAdd(ai, bot, bomb);
}
bool GnomerThermapluggTauntTrigger::IsActive()
{
    if (!IsMidMap(bot, 90) || !PlayerbotAI::IsTank(bot)) return false;
    return ShouldTankTauntOffNonTank(ai, bot, FindMidCreature(bot, 7800, 45.0f));
}

// 4. Razorfen Downs (Map 129)
bool RfdAmnennarInterruptTrigger::IsActive()
{
    if (!IsMidMap(bot, 129)) return false;
    return IsBossCastingAny(FindMidCreature(bot, 7358, 45.0f), { 15530u /*Frostbolt*/, 13009u /*Amnennar's Wrath*/ });
}
bool RfdAmnennarSpectresTrigger::IsActive()
{
    if (!IsMidMap(bot, 129)) return false;
    Creature* spectre = FindMidCreature(bot, 8585 /*Frost Spectre*/, 50.0f);
    return ShouldDpsSwitchToAdd(ai, bot, spectre) || ShouldTankTauntOffNonTank(ai, bot, spectre);
}
bool RfdAmnennarDispelTrigger::IsActive()
{
    if (!IsMidMap(bot, 129)) return false;
    if (CanMidDispelMagic(bot) && HasPartyAura(bot, { 15531u /*Frost Nova*/ })) return true;
    if (CanMidPurge(bot))
    {
        Creature* boss = FindMidCreature(bot, 7358, 45.0f);
        if (boss && boss->HasAura(12556 /*Frost Armor*/)) return true;
    }
    return false;
}
bool RfdPlaguemawDiseaseTrigger::IsActive()
{
    return IsMidMap(bot, 129) && CanMidCureDisease(bot) && HasPartyAura(bot, { 12946u /*Putrid Stench*/ });
}
bool RfdMordreshInterruptTrigger::IsActive()
{
    if (!IsMidMap(bot, 129)) return false;
    return IsBossCastingAny(FindMidCreature(bot, 7357, 45.0f), { 12466u /*Fireball*/, 12470u /*Fire Nova*/ });
}

// 5. Uldaman (Map 70)
bool UldArchaedasAddsTrigger::IsActive()
{
    if (!IsMidMap(bot, 70)) return false;
    Creature* add = FindNearestMidAdd(bot, { 7076u, 7077u, 7309u, 10120u }, 55.0f, true, true);
    return ShouldDpsSwitchToAdd(ai, bot, add) || ShouldTankTauntOffNonTank(ai, bot, add);
}
bool UldIronayaFlankTauntTrigger::IsActive()
{
    if (!IsMidMap(bot, 70) || ai->IsHeal(bot)) return false;
    Creature* boss = FindMidCreature(bot, 7228, 45.0f);
    if (!boss || !boss->IsInCombat()) return false;
    return PlayerbotAI::IsTank(bot) ? IsNonTankVictim(boss, bot) : IsInBossFrontCone(boss, bot, 16.0f);
}
bool UldStoneKeeperEvadeTrigger::IsActive()
{
    if (!IsMidMap(bot, 70)) return false;
    return FindMidCreature(bot, 7226 /*Sand Storm*/, 7.5f) != nullptr;
}

// 6. Zul'Farrak (Map 209)
bool ZfZumrahInterruptTrigger::IsActive()
{
    if (!IsMidMap(bot, 209)) return false;
    return IsBossCastingAny(FindMidCreature(bot, 7271, 45.0f), { 12491u /*Healing Wave*/, 15245u /*Shadow Bolt Volley*/ });
}
bool ZfZumrahWardAddsTrigger::IsActive()
{
    if (!IsMidMap(bot, 209)) return false;
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* ward = FindMidCreature(bot, 7785 /*Ward of Zum'rah*/, 45.0f))
            return ShouldDpsSwitchToAdd(ai, bot, ward);
    }
    Creature* add = FindNearestMidAdd(bot, { 7786u, 7286u, 7276u }, 45.0f, true);
    return ShouldDpsSwitchToAdd(ai, bot, add) || ShouldTankTauntOffNonTank(ai, bot, add);
}
bool ZfGahzrillaDispelTrigger::IsActive()
{
    return IsMidMap(bot, 209) && CanMidDispelMagic(bot) && HasPartyAura(bot, { 11836u /*Freeze Solid*/ });
}
bool ZfGahzrillaTauntTrigger::IsActive()
{
    if (!IsMidMap(bot, 209) || !PlayerbotAI::IsTank(bot)) return false;
    return ShouldTankTauntOffNonTank(ai, bot, FindMidCreature(bot, 7273, 50.0f));
}
bool ZfAntusulInterruptTrigger::IsActive()
{
    if (!IsMidMap(bot, 209)) return false;
    return IsBossCastingAny(FindMidCreature(bot, 8127, 45.0f), { 11895u /*Healing Wave of Antu'sul*/ });
}
bool ZfAntusulTotemsAddsTrigger::IsActive()
{
    if (!IsMidMap(bot, 209)) return false;
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* totem = FindNearestMidAdd(bot, { 6066u, 3560u, 8179u }, 45.0f))
            return ShouldDpsSwitchToAdd(ai, bot, totem);
        if (Creature* add = FindNearestMidAdd(bot, { 8156u, 8138u }, 45.0f, true))
            return ShouldDpsSwitchToAdd(ai, bot, add);
    }
    if (PlayerbotAI::IsTank(bot))
    {
        if (Creature* servant = FindNearestMidAdd(bot, { 8156u }, 45.0f, true))
            return ShouldTankTauntOffNonTank(ai, bot, servant);
    }
    return false;
}
bool ZfUkorzAddsFlankTrigger::IsActive()
{
    if (!IsMidMap(bot, 209) || ai->IsHeal(bot)) return false;
    if (!PlayerbotAI::IsTank(bot))
    {
        if (Creature* add = FindNearestMidAdd(bot, { 7787u, 7797u }, 45.0f, true))
            return ShouldDpsSwitchToAdd(ai, bot, add);
        Creature* ukorz = FindMidCreature(bot, 7267, 25.0f);
        return ukorz && ukorz->IsInCombat() && IsInBossFrontCone(ukorz, bot, 16.0f);
    }
    if (ShouldTankTauntOffNonTank(ai, bot, FindMidCreature(bot, 7267, 45.0f))) return true;
    return ShouldTankTauntOffNonTank(ai, bot, FindMidCreature(bot, 7797, 45.0f));
}

// 7. Maraudon (Map 349)
bool MaraPrincessEvadeTrigger::IsActive()
{
    if (!IsMidMap(bot, 349)) return false;
    Creature* princess = FindMidCreature(bot, 12201, 50.0f);
    return princess && IsPrincessDustFieldActive(princess) && bot->GetDistance(princess) < 14.0f;
}
bool MaraPrincessFearTrigger::IsActive()
{
    if (!IsMidMap(bot, 349)) return false;
    Creature* princess = FindMidCreature(bot, 12201, 50.0f);
    if (!princess || !princess->IsInCombat()) return false;
    if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(8143 /*Tremor Totem*/))
        return FindMidCreature(bot, 5913 /*Tremor Totem*/, 30.0f) == nullptr;
    if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(6346 /*Fear Ward*/))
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
    }
    if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(18499 /*Berserker Rage*/) && bot->HasAura(21869))
        return true;
    return false;
}
bool MaraPrincessTauntTrigger::IsActive()
{
    if (!IsMidMap(bot, 349) || !PlayerbotAI::IsTank(bot)) return false;
    Creature* princess = FindMidCreature(bot, 12201, 50.0f);
    return princess && !IsPrincessDustFieldActive(princess) && IsNonTankVictim(princess, bot);
}
bool MaraNoxxionSpawnsTrigger::IsActive()
{
    if (!IsMidMap(bot, 349)) return false;
    Creature* spawn = FindMidCreature(bot, 13456 /*Noxxion's Spawn*/, 55.0f);
    return ShouldDpsSwitchToAdd(ai, bot, spawn) || ShouldTankTauntOffNonTank(ai, bot, spawn);
}
bool MaraNoxxionPoisonTrigger::IsActive()
{
    return IsMidMap(bot, 349) && CanMidCleansePoison(bot) && HasPartyAura(bot, { 21687u /*Toxic Volley*/ });
}
bool MaraCelebrasInterruptTrigger::IsActive()
{
    if (!IsMidMap(bot, 349)) return false;
    return IsBossCastingAny(FindMidCreature(bot, 12225, 45.0f), { 21793u /*Twisted Tranquility*/, 21807u /*Wrath*/ }, true);
}
bool MaraCelebrasAddsTrigger::IsActive()
{
    if (!IsMidMap(bot, 349)) return false;
    Creature* add = FindMidCreature(bot, 13743 /*Corrupt Force of Nature*/, 50.0f);
    return ShouldDpsSwitchToAdd(ai, bot, add);
}
bool MaraCelebrasDispelTrigger::IsActive()
{
    return IsMidMap(bot, 349) && CanMidDispelMagic(bot) && HasPartyAura(bot, { 12747u /*Entangling Roots*/ });
}
bool MaraGizlockFlankSpreadTrigger::IsActive()
{
    if (!IsMidMap(bot, 349)) return false;
    Creature* gizlock = FindMidCreature(bot, 13601, 50.0f);
    if (!gizlock || !gizlock->IsInCombat()) return false;
    if (IsBossCastingAny(gizlock, { 21833u /*Goblin Dragon Gun*/ }, true) && IsInBossFrontCone(gizlock, bot, 20.0f))
        return true;
    return !PlayerbotAI::IsTank(bot) && (ai->IsRanged(bot) || ai->IsHeal(bot)) && IsBotTooCloseToAlly(bot, 8.5f);
}
bool MaraLandslideAddsTauntTrigger::IsActive()
{
    if (!IsMidMap(bot, 349) || ai->IsHeal(bot)) return false;
    if (!PlayerbotAI::IsTank(bot))
        return ShouldDpsSwitchToAdd(ai, bot, FindMidCreature(bot, 11783 /*Theradrim Shardling*/, 50.0f));
    return ShouldTankTauntOffNonTank(ai, bot, FindMidCreature(bot, 12203, 45.0f));
}

// 8. Sunken Temple (Map 109)
bool StEranikusDispelTrigger::IsActive()
{
    return IsMidMap(bot, 109) && CanMidDispelMagic(bot) && HasPartyAura(bot, { 12890u /*Deep Slumber*/ });
}
bool StEranikusFlankTauntTrigger::IsActive()
{
    if (!IsMidMap(bot, 109) || ai->IsHeal(bot)) return false;
    Creature* boss = FindMidCreature(bot, 5709, 45.0f);
    if (!boss || !boss->IsInCombat()) return false;
    return PlayerbotAI::IsTank(bot) ? IsNonTankVictim(boss, bot) : IsInBossFrontCone(boss, bot, 16.0f);
}
bool StStartJammalanTrigger::IsActive()
{
    if (!IsMidMap(bot, 109) || ai->HasStrategy("st jammalan", BotState::BOT_STATE_COMBAT)) return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    std::list<ObjectGuid> const attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& g : attackers)
    {
        Unit* u = ai->GetUnit(g);
        if (u && (u->GetEntry() == 5710 || u->GetEntry() == 5711))
            return true;
    }
    return false;
}
bool StJammalanInterruptTrigger::IsActive()
{
    if (!IsMidMap(bot, 109)) return false;
    if (IsBossCastingAny(FindMidCreature(bot, 5710, 45.0f), { 12492u /*Healing Wave*/ })) return true;
    return IsBossCastingAny(FindMidCreature(bot, 5711, 45.0f), { 12471u /*Shadow Bolt*/ });
}
bool StJammalanTotemOgomTrigger::IsActive()
{
    if (!IsMidMap(bot, 109)) return false;
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot))
    {
        if (Creature* totem = FindMidCreature(bot, 6066 /*Earthgrab Totem*/, 45.0f))
            return ShouldDpsSwitchToAdd(ai, bot, totem);
        if (Creature* ogom = FindMidCreature(bot, 5711, 50.0f))
            return ogom->IsInCombat() && ShouldDpsSwitchToAdd(ai, bot, ogom);
    }
    if (PlayerbotAI::IsTank(bot))
    {
        if (ShouldTankTauntOffNonTank(ai, bot, FindMidCreature(bot, 5710, 45.0f))) return true;
        return ShouldTankTauntOffNonTank(ai, bot, FindMidCreature(bot, 5711, 45.0f));
    }
    return false;
}
bool StJammalanDispelHexTrigger::IsActive()
{
    if (!IsMidMap(bot, 109)) return false;
    if (CanMidDecurse(bot) && HasPartyAura(bot, { 12493u /*Curse of Weakness*/ })) return true;
    if (CanMidDispelMagic(bot) && HasPartyAura(bot, { 11639u /*Shadow Word: Pain*/ })) return true;
    return CanMidCcCharmed(bot) && HasCharmedPartyMember(bot);
}
bool StStartDrakesTrigger::IsActive()
{
    if (!IsMidMap(bot, 109) || ai->HasStrategy("st drakes", BotState::BOT_STATE_COMBAT)) return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    std::list<ObjectGuid> const attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& g : attackers)
    {
        Unit* u = ai->GetUnit(g);
        if (u && u->GetEntry() >= 5719 && u->GetEntry() <= 5722)
            return true;
    }
    return false;
}
bool StDrakesFlankTauntTrigger::IsActive()
{
    if (!IsMidMap(bot, 109) || ai->IsHeal(bot)) return false;
    Creature* drake = FindNearestMidAdd(bot, { 5719u, 5720u, 5721u, 5722u }, 45.0f, true);
    if (!drake) return false;
    return PlayerbotAI::IsTank(bot) ? IsNonTankVictim(drake, bot) : IsInBossFrontCone(drake, bot, 16.0f);
}
