#include "playerbot/playerbot.h"
#include "ClassicHighDungeonTriggers.h"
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
    bool IsHighMap(Player const* bot, uint32 mapId)
    {
        return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == mapId;
    }

    Creature* FindHighCreature(Player* bot, uint32 entry, float range, bool aliveOnly = true)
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

    Creature* FindNearestHighAdd(Player* bot, std::initializer_list<uint32> entries, float range, bool requireInCombat = false)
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

    bool IsHighBossCastingAny(Creature const* boss, std::initializer_list<uint32> spellIds, bool includeChanneled = false)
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

    bool HasHighUnitAura(Unit const* u, std::initializer_list<uint32> auraIds)
    {
        if (!u)
            return false;
        for (uint32 id : auraIds)
            if (u->HasAura(id))
                return true;
        return false;
    }

    bool HasHighPartyAura(Player* bot, std::initializer_list<uint32> auraIds, float maxRange = 40.0f)
    {
        if (!bot)
            return false;
        Group* group = bot->GetGroup();
        if (!group)
            return HasHighUnitAura(bot, auraIds);
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            if (bot->GetDistance(m) > maxRange)
                continue;
            if (HasHighUnitAura(m, auraIds))
                return true;
        }
        return false;
    }

    bool HasHighTankAura(Player* bot, std::initializer_list<uint32> auraIds, float maxRange = 40.0f)
    {
        if (!bot)
            return false;
        Group* group = bot->GetGroup();
        if (!group)
            return PlayerbotAI::IsTank(bot) && HasHighUnitAura(bot, auraIds);
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                continue;
            if (bot->GetDistance(m) > maxRange || !PlayerbotAI::IsTank(m))
                continue;
            if (HasHighUnitAura(m, auraIds))
                return true;
        }
        return false;
    }

    bool CanHighInterrupt(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_WARRIOR && (bot->HasSpell(6552) || bot->HasSpell(72))) ||
               (cls == CLASS_ROGUE && bot->HasSpell(1766)) ||
               (cls == CLASS_MAGE && bot->HasSpell(2139)) ||
               (cls == CLASS_SHAMAN && bot->HasSpell(8042)) ||
               (cls == CLASS_PRIEST && bot->HasSpell(15487));
    }

    bool CanHighDecurse(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_MAGE && bot->HasSpell(475)) || (cls == CLASS_DRUID && bot->HasSpell(2782));
    }

    bool CanHighDispelMagic(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_PRIEST && (bot->HasSpell(988) || bot->HasSpell(527))) ||
               (cls == CLASS_PALADIN && bot->HasSpell(4987));
    }

    bool CanHighPurge(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_SHAMAN && (bot->HasSpell(8012) || bot->HasSpell(370))) ||
               (cls == CLASS_PRIEST && (bot->HasSpell(988) || bot->HasSpell(527)));
    }

    bool CanHighCleansePoison(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_DRUID && (bot->HasSpell(2893) || bot->HasSpell(8946))) ||
               (cls == CLASS_PALADIN && (bot->HasSpell(4987) || bot->HasSpell(1152))) ||
               (cls == CLASS_SHAMAN && (bot->HasSpell(526) || bot->HasSpell(8166)));
    }

    bool CanHighCureDisease(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_PRIEST && (bot->HasSpell(552) || bot->HasSpell(528))) ||
               (cls == CLASS_PALADIN && (bot->HasSpell(4987) || bot->HasSpell(1152))) ||
               (cls == CLASS_SHAMAN && (bot->HasSpell(2870) || bot->HasSpell(8170)));
    }

    bool CanHighFearCounter(Player* bot)
    {
        uint8 const cls = bot->getClass();
        if (cls == CLASS_SHAMAN && bot->HasSpell(8143) && sServerFacade.IsSpellReady(bot, 8143))
            return true;
        if (cls == CLASS_PRIEST && bot->HasSpell(6346) && sServerFacade.IsSpellReady(bot, 6346))
            return true;
        if (cls == CLASS_WARRIOR && bot->HasSpell(18499) && sServerFacade.IsSpellReady(bot, 18499))
            return true;
        return false;
    }

    bool ShouldHighFearCounter(Player* bot, Creature const* boss, std::initializer_list<uint32> fearSpellIds)
    {
        if (!CanHighFearCounter(bot))
            return false;
        if (sServerFacade.IsFeared(bot) && bot->getClass() == CLASS_WARRIOR)
            return true;
        if (bot->getClass() == CLASS_SHAMAN && boss && boss->IsInCombat())
            return true;
        if (bot->getClass() == CLASS_PRIEST && boss && boss->IsInCombat())
            return true;
        return boss && IsHighBossCastingAny(boss, fearSpellIds);
    }

    bool CanHighTranq(Player* bot)
    {
        return bot->getClass() == CLASS_HUNTER && bot->HasSpell(19801) && sServerFacade.IsSpellReady(bot, 19801);
    }

    bool CanHighFreedom(Player* bot)
    {
        return bot->getClass() == CLASS_PALADIN && bot->HasSpell(1044) && sServerFacade.IsSpellReady(bot, 1044);
    }

    bool IsHighInFrontCone(Unit const* boss, Player const* bot, float maxDist, float halfConeRad = M_PI_F * 0.35f)
    {
        if (!boss || !bot || bot->GetDistance(boss) > maxDist)
            return false;
        float diff = std::fabs(boss->GetAngle(bot) - boss->GetOrientation());
        while (diff > M_PI_F)
            diff = std::fabs(diff - 2.0f * M_PI_F);
        return diff <= halfConeRad;
    }

    bool IsHighNonTankVictim(Creature const* boss, Player const* selfBot)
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

    bool IsHighNonTankMelee(PlayerbotAI* ai, Player* bot)
    {
        return !PlayerbotAI::IsTank(bot) && !ai->IsRanged(bot) && !ai->IsHeal(bot);
    }

    bool ShouldHighDpsSwitchToAdd(PlayerbotAI* ai, Player* bot, Creature* add)
    {
        if (!add || !add->IsAlive() || PlayerbotAI::IsTank(bot) || ai->IsHeal(bot))
            return false;
        if (add->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE_TO_PLAYER))
            return false;
        AiObjectContext* context = ai->GetAiObjectContext();
        return AI_VALUE(ObjectGuid, "current target") != add->GetObjectGuid();
    }

    bool ShouldHighTankTaunt(Player* bot, Creature* mob)
    {
        return mob && PlayerbotAI::IsTank(bot) && IsHighNonTankVictim(mob, bot);
    }

    bool IsHighRendWhirlwindActive(Creature const* rend)
    {
        return rend && (rend->HasAura(13736) || IsHighBossCastingAny(rend, { 13736u }, true));
    }

    bool IsJandiceVisible(Creature const* jandice)
    {
        if (!jandice || !jandice->IsAlive())
            return false;
        if (jandice->HasAura(17774) || jandice->HasInvisibilityAura() || jandice->HasStealthAura())
            return false;
        if (jandice->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE_TO_PLAYER))
            return false;
        return true;
    }

    Player* FindAnastariPossessedAlly(Player* bot, float maxRange = 45.0f)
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
            if ((m->HasAura(17244) || m->HasAura(17246)) && m->GetHealthPercent() > 50.0f)
                return m;
        }
        return nullptr;
    }
}

bool HighStartMultiBossTrigger::IsActive()
{
    if (!IsHighMap(bot, m_mapId) || ai->HasStrategy(m_bossStrat, BotState::BOT_STATE_COMBAT))
        return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    std::list<ObjectGuid> const attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& g : attackers)
    {
        Unit* u = ai->GetUnit(g);
        if (!u)
            continue;
        uint32 const entry = u->GetEntry();
        for (uint32 targetEntry : m_entries)
            if (entry == targetEntry)
                return true;
    }
    return false;
}

// 1. Blackrock Depths (Map 230)
bool BrdEmperorInterruptPurgeTrigger::IsActive()
{
    if (!IsHighMap(bot, 230)) return false;
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(FindHighCreature(bot, 8929, 50.0f), { 15586u /*Heal*/ }))
        return true;
    if (CanHighPurge(bot) && HasHighUnitAura(FindHighCreature(bot, 9019, 50.0f), { 10929u /*Renew*/, 10901u /*PW:S*/ }))
        return true;
    return CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 15654u /*SW:P*/ });
}
bool BrdEmperorFocusTrigger::IsActive()
{
    if (!IsHighMap(bot, 230)) return false;
    Creature* emp = FindHighCreature(bot, 9019, 50.0f);
    if (!emp || !emp->IsInCombat()) return false;
    if (PlayerbotAI::IsTank(bot))
        return IsHighNonTankVictim(emp, bot);
    if (ai->IsHeal(bot))
        return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    ObjectGuid const cur = AI_VALUE(ObjectGuid, "current target");
    Creature* moira = FindHighCreature(bot, 8929, 50.0f);
    if (moira && cur == moira->GetObjectGuid() && !IsHighBossCastingAny(moira, { 15586u }))
        return true;
    return false;
}
bool BrdFlamelashSpiritsTrigger::IsActive()
{
    if (!IsHighMap(bot, 230) || ai->IsHeal(bot)) return false;
    if (!PlayerbotAI::IsTank(bot))
        return ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 9178 /*Burning Spirit*/, 50.0f));
    Creature* guard = FindNearestHighAdd(bot, { 8911u /*Fireguard Destroyer*/ }, 45.0f, true);
    return ShouldHighTankTaunt(bot, guard) || ShouldHighTankTaunt(bot, FindHighCreature(bot, 9156, 45.0f));
}
bool BrdAngerforgeAddsTrigger::IsActive()
{
    if (!IsHighMap(bot, 230) || ai->IsHeal(bot)) return false;
    if (!PlayerbotAI::IsTank(bot))
    {
        if (Creature* medic = FindHighCreature(bot, 8894 /*Anvilrage Medic*/, 50.0f))
            return ShouldHighDpsSwitchToAdd(ai, bot, medic);
        if (Creature* res = FindHighCreature(bot, 8901 /*Anvilrage Reservist*/, 50.0f))
            return ShouldHighDpsSwitchToAdd(ai, bot, res);
        return false;
    }
    return ShouldHighTankTaunt(bot, FindNearestHighAdd(bot, { 8894u, 8901u }, 45.0f, true));
}
bool BrdBaelgarAddsTrigger::IsActive()
{
    if (!IsHighMap(bot, 230) || ai->IsHeal(bot)) return false;
    Creature* spawn = FindHighCreature(bot, 9436 /*Spawn of Bael'Gar*/, 50.0f);
    if (!spawn) return false;
    return PlayerbotAI::IsTank(bot) ? IsHighNonTankVictim(spawn, bot) : ShouldHighDpsSwitchToAdd(ai, bot, spawn);
}
bool BrdLoregrainMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 230)) return false;
    Creature* boss = FindHighCreature(bot, 9024, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 15095u /*Molten Blast*/ })) return true;
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot) && ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 9637 /*Scorching Totem*/, 45.0f))) return true;
    if (CanHighPurge(bot) && HasHighUnitAura(boss, { 15041u /*Fire Ward*/ })) return true;
    return CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 15616u /*Flame Shock*/ });
}
bool BrdGerstahnMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 230)) return false;
    Creature* boss = FindHighCreature(bot, 9018, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 14033u /*Mana Burn*/ })) return true;
    if (CanHighPurge(bot) && HasHighUnitAura(boss, { 12040u /*Shadow Shield*/ })) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 14032u /*SW:P*/ })) return true;
    if (ShouldHighFearCounter(bot, boss, { 13704u /*Psychic Scream*/ })) return true;
    return ShouldHighTankTaunt(bot, boss);
}
bool BrdIncendiusMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 230)) return false;
    Creature* boss = FindHighCreature(bot, 9017, 50.0f);
    if (CanHighDecurse(bot) && HasHighPartyAura(bot, { 26977u /*Curse of the Elemental Lord*/ })) return true;
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 13900u /*Fiery Burst*/ })) return true;
    return ShouldHighTankTaunt(bot, boss);
}
bool BrdDarkvireMagmusMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 230)) return false;
    Creature* darkvire = FindHighCreature(bot, 9056, 50.0f);
    Creature* magmus = FindHighCreature(bot, 9938, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(darkvire, { 15493u /*Holy Light*/ })) return true;
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(magmus, { 15668u /*Fiery Burst*/ })) return true;
    return CanHighPurge(bot) && HasHighUnitAura(darkvire, { 15346u /*Seal of Reckoning*/ });
}

// 2. Blackrock Spire (Map 229)
bool BrsDrakkisathConflagTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 229) || !PlayerbotAI::IsTank(bot)) return false;
    if (bot->HasAura(16805 /*Conflagration*/)) return false;
    Creature* boss = FindHighCreature(bot, 10363, 50.0f);
    if (!boss || !boss->IsInCombat()) return false;
    Unit* victim = boss->GetVictim();
    if (!victim || victim == bot) return false;
    if (victim->HasAura(16805)) return true;
    Player* p = dynamic_cast<Player*>(victim);
    return !p || !PlayerbotAI::IsTank(p);
}
bool BrsDrakkisathGuardsTrigger::IsActive()
{
    if (!IsHighMap(bot, 229) || ai->IsHeal(bot)) return false;
    Creature* guard = FindHighCreature(bot, 10814 /*Chromatic Elite Guard*/, 50.0f);
    if (!guard || !guard->IsInCombat()) return false;
    return PlayerbotAI::IsTank(bot) ? IsHighNonTankVictim(guard, bot) : ShouldHighDpsSwitchToAdd(ai, bot, guard);
}
bool BrsDrakkisathFlankTrigger::IsActive()
{
    if (!IsHighMap(bot, 229) || !IsHighNonTankMelee(ai, bot)) return false;
    return IsHighInFrontCone(FindHighCreature(bot, 10363, 35.0f), bot, 8.0f, M_PI_F * 0.35f);
}
bool BrsRendEvadeTrigger::IsActive()
{
    if (!IsHighMap(bot, 229) || !IsHighNonTankMelee(ai, bot)) return false;
    Creature* rend = FindHighCreature(bot, 10429, 35.0f);
    return rend && IsHighRendWhirlwindActive(rend) && bot->GetDistance(rend) < 10.5f;
}
bool BrsRendDispelFlankTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 229)) return false;
    Creature* gyth = FindHighCreature(bot, 10339, 50.0f);
    Creature* rend = FindHighCreature(bot, 10429, 50.0f);
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 16350u /*Freeze*/ })) return true;
    if (rend && rend->HasAura(8269 /*Enrage*/) && (CanHighTranq(bot) || PlayerbotAI::IsTank(bot))) return true;
    if (PlayerbotAI::IsTank(bot))
        return ShouldHighTankTaunt(bot, gyth) || ShouldHighTankTaunt(bot, rend);
    if (IsHighNonTankMelee(ai, bot))
    {
        if (IsHighInFrontCone(gyth, bot, 15.0f)) return true;
        if (IsHighInFrontCone(rend, bot, 8.0f)) return true;
    }
    return false;
}
bool BrsBeastFearDispelTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 229)) return false;
    Creature* beast = FindHighCreature(bot, 10430, 50.0f);
    if (ShouldHighFearCounter(bot, beast, { 14100u /*Terrifying Roar*/ })) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 15570u /*Immolate*/ })) return true;
    return ShouldHighTankTaunt(bot, beast);
}
bool BrsEmberseerMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 229)) return false;
    Creature* boss = FindHighCreature(bot, 9816, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 20228u /*Pyroblast*/, 23462u /*Fire Nova*/ })) return true;
    return CanHighPurge(bot) && HasHighUnitAura(boss, { 13377u /*Fire Shield*/ });
}
bool BrsWyrmthalakAddsFlankTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 229) || ai->IsHeal(bot)) return false;
    Creature* add = FindNearestHighAdd(bot, { 9216u, 9268u, 9583u }, 50.0f, true);
    if (!PlayerbotAI::IsTank(bot) && ShouldHighDpsSwitchToAdd(ai, bot, add)) return true;
    Creature* boss = FindHighCreature(bot, 9568, 50.0f);
    if (ShouldHighTankTaunt(bot, boss) || ShouldHighTankTaunt(bot, add)) return true;
    return IsHighNonTankMelee(ai, bot) && IsHighInFrontCone(boss, bot, 8.5f);
}
bool BrsSmolderwebCleanseTrigger::IsActive()
{
    if (!IsHighMap(bot, 229)) return false;
    if (CanHighCleansePoison(bot) && HasHighPartyAura(bot, { 16468u /*Mother's Milk*/ })) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 16104u /*Crystallize*/ })) return true;
    return !PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot) && ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 10375 /*Spire Spiderling*/, 45.0f));
}
bool BrsVoshgajinDispelTrigger::IsActive()
{
    if (!IsHighMap(bot, 229)) return false;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 16097u /*Hex*/ })) return true;
    return CanHighDecurse(bot) && HasHighPartyAura(bot, { 16098u /*Curse of Blood*/ });
}
bool BrsVooneFlankTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 229) || ai->IsHeal(bot)) return false;
    Creature* boss = FindHighCreature(bot, 9237, 45.0f);
    if (ShouldHighTankTaunt(bot, boss)) return true;
    return IsHighNonTankMelee(ai, bot) && IsHighInFrontCone(boss, bot, 8.0f);
}
bool BrsOmokkTauntFrenzyTrigger::IsActive()
{
    if (!IsHighMap(bot, 229)) return false;
    Creature* boss = FindHighCreature(bot, 9196, 45.0f);
    if (boss && boss->HasAura(8269 /*Enrage*/) && (CanHighTranq(bot) || PlayerbotAI::IsTank(bot))) return true;
    return ShouldHighTankTaunt(bot, boss);
}

// 3. Dire Maul (Map 429)
bool DmAlzzinInterruptPurgeTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    Creature* boss = FindHighCreature(bot, 11492, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 7948u /*Wild Regeneration*/ })) return true;
    if (CanHighPurge(bot) && HasHighUnitAura(boss, { 7948u, 22128u /*Thorns*/ })) return true;
    if (CanHighCureDisease(bot) && HasHighPartyAura(bot, { 22662u /*Wither*/ })) return true;
    return CanHighCleansePoison(bot) && HasHighPartyAura(bot, { 22661u /*Enervate*/ });
}
bool DmAlzzinMinionsTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 429) || ai->IsHeal(bot)) return false;
    if (ShouldHighTankTaunt(bot, FindHighCreature(bot, 11492, 45.0f))) return true;
    return !PlayerbotAI::IsTank(bot) && ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 11460 /*Alzzin's Minion*/, 50.0f));
}
bool DmHydrospawnAddsDispelTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 22419u /*Riptide*/ })) return true;
    if (ShouldHighTankTaunt(bot, FindHighCreature(bot, 13280, 45.0f))) return true;
    return !PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot) && ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 14350 /*Hydroling*/, 50.0f));
}
bool DmZevrimMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    Creature* boss = FindHighCreature(bot, 11490, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 22478u /*Intense Pain*/, 22651u /*Sacrifice*/ })) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 22478u })) return true;
    return ShouldHighTankTaunt(bot, boss);
}
bool DmLethtendrisMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    Creature* boss = FindHighCreature(bot, 14327, 50.0f);
    Creature* pimgib = FindHighCreature(bot, 14349, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 22709u /*Void Bolt*/, 17228u /*Shadow Bolt Volley*/ })) return true;
    if (CanHighPurge(bot) && HasHighUnitAura(pimgib, { 22710u /*Enlarge*/ })) return true;
    if (CanHighDecurse(bot) && HasHighPartyAura(bot, { 13338u /*Curse of Tongues*/, 16247u /*Curse of Thorns*/ })) return true;
    return !PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot) && pimgib && pimgib->IsInCombat() && ShouldHighDpsSwitchToAdd(ai, bot, pimgib);
}
bool DmTendrisAddsTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    if (CanHighFreedom(bot) && HasHighTankAura(bot, { 22994u /*Entangle*/ })) return true;
    if (ShouldHighTankTaunt(bot, FindHighCreature(bot, 11489, 50.0f))) return true;
    Creature* add = FindNearestHighAdd(bot, { 11459u /*Ironbark Protector*/ }, 50.0f, true);
    return !PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot) && ShouldHighDpsSwitchToAdd(ai, bot, add);
}
bool DmImmoltharEyeTrigger::IsActive()
{
    if (!IsHighMap(bot, 429) || PlayerbotAI::IsTank(bot) || ai->IsHeal(bot)) return false;
    return ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 14396 /*Eye of Immol'thar*/, 50.0f));
}
bool DmImmoltharDiseaseFrenzyTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    Creature* boss = FindHighCreature(bot, 11496, 50.0f);
    if (CanHighCureDisease(bot) && HasHighPartyAura(bot, { 16128u /*Infected Bite*/ })) return true;
    if (boss && boss->HasAura(8269 /*Frenzy*/) && (CanHighTranq(bot) || PlayerbotAI::IsTank(bot))) return true;
    return ShouldHighTankTaunt(bot, boss);
}
bool DmTortheldrinTauntTrigger::IsActive()
{
    return IsHighMap(bot, 429) && ShouldHighTankTaunt(bot, FindHighCreature(bot, 11486, 50.0f));
}
bool DmKalendrisMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    Creature* boss = FindHighCreature(bot, 11487, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 7645u /*Dominate Mind*/, 22919u /*Mind Flay*/ }, true)) return true;
    return CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 7645u, 17146u /*SW:P*/ });
}
bool DmGordokChorushTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    Creature* chorush = FindHighCreature(bot, 14324, 50.0f);
    Creature* gordok = FindHighCreature(bot, 11501, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(chorush, { 15982u /*Healing Wave*/, 22883u /*Heal*/ })) return true;
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot) && ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 6066 /*Earthgrab Totem*/, 45.0f))) return true;
    if (CanHighPurge(bot) && (HasHighUnitAura(gordok, { 16170u /*Bloodlust*/, 17139u /*PW:S*/ }) || HasHighUnitAura(chorush, { 16170u, 17139u }))) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 15531u /*Frost Nova*/ })) return true;
    return ShouldHighFearCounter(bot, chorush, { 22884u /*Psychic Scream*/ });
}
bool DmGordokFlankTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 429) || ai->IsHeal(bot)) return false;
    Creature* gordok = FindHighCreature(bot, 11501, 50.0f);
    if (ShouldHighTankTaunt(bot, gordok)) return true;
    return IsHighNonTankMelee(ai, bot) && IsHighInFrontCone(gordok, bot, 9.0f);
}
bool DmKromcrushAddsFearFlankTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    Creature* boss = FindHighCreature(bot, 14325, 50.0f);
    if (!PlayerbotAI::IsTank(bot) && !ai->IsHeal(bot) && ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 11450 /*Gordok Reaver*/, 50.0f))) return true;
    if (ShouldHighFearCounter(bot, boss, { 19134u /*Intimidating Shout*/ })) return true;
    if (PlayerbotAI::IsTank(bot) && boss && (boss->HasAura(22857 /*Retaliation*/) || boss->HasAura(8599 /*Enrage*/))) return true;
    return IsHighNonTankMelee(ai, bot) && IsHighInFrontCone(boss, bot, 8.5f);
}
bool DmGuardsTauntFrenzyTrigger::IsActive()
{
    if (!IsHighMap(bot, 429)) return false;
    Creature* guard = FindNearestHighAdd(bot, { 14326u, 14321u, 14323u }, 50.0f, true);
    if (!guard) return false;
    if (guard->HasAura(8269 /*Frenzy*/) && (CanHighTranq(bot) || PlayerbotAI::IsTank(bot))) return true;
    return ShouldHighTankTaunt(bot, guard);
}

// 4. Scholomance (Map 289)
bool ScholoJandiceIllusionsTrigger::IsActive()
{
    if (!IsHighMap(bot, 289)) return false;
    if (CanHighDecurse(bot) && HasHighPartyAura(bot, { 16098u /*Curse of Blood*/ })) return true;
    if (ai->IsHeal(bot)) return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    ObjectGuid const cur = AI_VALUE(ObjectGuid, "current target");
    Creature* jandice = FindHighCreature(bot, 10503, 50.0f);
    if (jandice && IsJandiceVisible(jandice))
    {
        Unit* curUnit = cur ? ai->GetUnit(cur) : nullptr;
        return curUnit && curUnit->GetEntry() == 11439;
    }
    return ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 11439 /*Illusion of Jandice Barov*/, 50.0f));
}
bool ScholoRasInterruptPurgeDispelTrigger::IsActive()
{
    if (!IsHighMap(bot, 289)) return false;
    Creature* ras = FindHighCreature(bot, 10508, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(ras, { 8398u /*Frostbolt Volley*/, 12096u /*Fear*/ })) return true;
    if (CanHighPurge(bot) && HasHighUnitAura(ras, { 18100u /*Frost Armor*/ })) return true;
    return CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 18763u /*Freeze*/, 18099u /*Chill Nova*/, 12096u /*Fear*/ });
}
bool ScholoRasTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 289)) return false;
    Creature* ras = FindHighCreature(bot, 10508, 50.0f);
    if (ShouldHighFearCounter(bot, ras, { 12096u /*Fear*/ })) return true;
    return ShouldHighTankTaunt(bot, ras);
}
bool ScholoRattlegoreTauntTrigger::IsActive()
{
    return IsHighMap(bot, 289) && ShouldHighTankTaunt(bot, FindHighCreature(bot, 11622, 45.0f));
}
bool ScholoKirtonosMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 289)) return false;
    Creature* boss = FindHighCreature(bot, 10506, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 14515u /*Dominate Mind*/, 17228u /*Shadow Bolt Volley*/ })) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 14515u })) return true;
    if (CanHighDecurse(bot) && HasHighPartyAura(bot, { 12889u /*Curse of Tongues*/ })) return true;
    return ShouldHighTankTaunt(bot, boss);
}
bool ScholoVectusMardukMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 289)) return false;
    Creature* vectus = FindHighCreature(bot, 10432, 50.0f);
    Creature* marduk = FindHighCreature(bot, 10433, 50.0f);
    if (CanHighPurge(bot) && (HasHighUnitAura(vectus, { 13377u /*Fire Shield*/ }) || HasHighUnitAura(marduk, { 12040u /*Shadow Shield*/ }))) return true;
    if (CanHighInterrupt(bot) && (IsHighBossCastingAny(marduk, { 17228u }) || IsHighBossCastingAny(vectus, { 18399u /*Flamestrike*/ }))) return true;
    return IsHighNonTankMelee(ai, bot) && IsHighInFrontCone(marduk, bot, 8.0f);
}
bool ScholoMinibossesMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 289)) return false;
    Creature* illucia = FindHighCreature(bot, 10502, 50.0f);
    Creature* malicia = FindHighCreature(bot, 10505, 50.0f);
    Creature* krastinov = FindHighCreature(bot, 11261, 50.0f);
    if (CanHighInterrupt(bot))
    {
        if (IsHighBossCastingAny(illucia, { 14515u, 12542u })) return true;
        if (IsHighBossCastingAny(malicia, { 17843u /*Flash Heal*/, 15586u /*Heal*/ })) return true;
    }
    if (CanHighPurge(bot) && HasHighUnitAura(malicia, { 8362u /*Renew*/ })) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 14515u, 12542u, 12528u /*Silence*/, 13747u /*Slow*/, 18376u /*Corruption*/ })) return true;
    if (CanHighDecurse(bot) && HasHighPartyAura(bot, { 17820u /*Veil of Shadow*/, 18671u /*Curse of Agony*/ })) return true;
    if (CanHighCureDisease(bot) && HasHighPartyAura(bot, { 18149u /*Volatile Infection*/, 18151u /*Noxious Catalyst*/ })) return true;
    return krastinov && krastinov->HasAura(8269 /*Enrage*/) && (CanHighTranq(bot) || PlayerbotAI::IsTank(bot));
}
bool ScholoGandlingMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 289)) return false;
    Creature* boss = FindHighCreature(bot, 1853, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 15790u /*Arcane Missiles*/ }, true)) return true;
    if (CanHighPurge(bot) && HasHighUnitAura(boss, { 12040u /*Shadow Shield*/ })) return true;
    if (CanHighDecurse(bot) && HasHighPartyAura(bot, { 18702u /*Curse of the Darkmaster*/ })) return true;
    return ShouldHighTankTaunt(bot, boss);
}

// 5. Stratholme (Map 329)
bool StratAnastariPossessTrigger::IsActive()
{
    if (!IsHighMap(bot, 329) || ai->IsHeal(bot)) return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    ObjectGuid const cur = AI_VALUE(ObjectGuid, "current target");
    if (Player* possessed = FindAnastariPossessedAlly(bot, 45.0f))
        return cur != possessed->GetObjectGuid();
    if (cur.IsPlayer())
    {
        Player* curPlayer = dynamic_cast<Player*>(ai->GetUnit(cur));
        if (!curPlayer || curPlayer->GetHealthPercent() <= 50.0f || (!curPlayer->HasAura(17244) && !curPlayer->HasAura(17246)))
        {
            Creature* anastari = FindHighCreature(bot, 10436, 50.0f);
            if (anastari && !anastari->HasAura(17250 /*Possess Invis*/))
                return true;
        }
    }
    return false;
}
bool StratAnastariDispelInterruptTrigger::IsActive()
{
    if (!IsHighMap(bot, 329)) return false;
    if (CanHighDecurse(bot) && HasHighPartyAura(bot, { 16867u /*Banshee Curse*/ })) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 18327u /*Silence*/ })) return true;
    return CanHighInterrupt(bot) && IsHighBossCastingAny(FindHighCreature(bot, 10436, 50.0f), { 16565u /*Banshee Wail*/ });
}
bool StratBalnazzarMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 329)) return false;
    Creature* boss = FindNearestHighAdd(bot, { 10812u, 10813u }, 50.0f, true);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 15690u /*Mind Control*/, 17287u /*Mind Blast*/ })) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 12098u /*Sleep*/ })) return true;
    if (ShouldHighFearCounter(bot, boss, { 13704u /*Psychic Scream*/ })) return true;
    return ShouldHighTankTaunt(bot, boss);
}
bool StratWilleyRiflemenTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 329) || ai->IsHeal(bot)) return false;
    if (!PlayerbotAI::IsTank(bot) && ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 11054 /*Crimson Rifleman*/, 50.0f))) return true;
    return ShouldHighTankTaunt(bot, FindHighCreature(bot, 10997, 50.0f));
}
bool StratRamsteinTauntTrigger::IsActive()
{
    return IsHighMap(bot, 329) && ShouldHighTankTaunt(bot, FindHighCreature(bot, 10439, 50.0f));
}
bool StratRivendareSkeletonsTrigger::IsActive()
{
    if (!IsHighMap(bot, 329) || PlayerbotAI::IsTank(bot) || ai->IsHeal(bot)) return false;
    return ShouldHighDpsSwitchToAdd(ai, bot, FindHighCreature(bot, 11197 /*Mindless Skeleton*/, 50.0f));
}
bool StratRivendareFlankTrigger::IsActive()
{
    if (!IsHighMap(bot, 329) || ai->IsHeal(bot)) return false;
    Creature* boss = FindHighCreature(bot, 10440, 50.0f);
    if (ShouldHighTankTaunt(bot, boss)) return true;
    return IsHighNonTankMelee(ai, bot) && IsHighInFrontCone(boss, bot, 9.0f);
}
bool StratMalekiInterruptTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 329)) return false;
    Creature* boss = FindHighCreature(bot, 10438, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 17503u /*Frostbolt*/, 17238u /*Drain Life*/, 17243u /*Drain Mana*/ }, true)) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 17503u, 17238u, 17243u })) return true;
    if (PlayerbotAI::IsTank(bot) && boss && boss->IsInCombat())
    {
        Unit* v = boss->GetVictim();
        if (v && v != bot && (v->HasAura(16869 /*Ice Tomb*/) || IsHighNonTankVictim(boss, bot)))
            return true;
    }
    return false;
}
bool StratNerubenkanScarabsTrigger::IsActive()
{
    if (!IsHighMap(bot, 329)) return false;
    if (CanHighFreedom(bot) && HasHighTankAura(bot, { 4962u /*Encasing Webs*/ })) return true;
    if (PlayerbotAI::IsTank(bot) || ai->IsHeal(bot)) return false;
    return ShouldHighDpsSwitchToAdd(ai, bot, FindNearestHighAdd(bot, { 10577u /*Crypt Scarab*/, 10876u /*Undead Scarab*/ }, 50.0f, true));
}
bool StratBarthilasFlankTauntTrigger::IsActive()
{
    if (!IsHighMap(bot, 329) || ai->IsHeal(bot)) return false;
    Creature* boss = FindHighCreature(bot, 10435, 50.0f);
    if (ShouldHighTankTaunt(bot, boss)) return true;
    return IsHighNonTankMelee(ai, bot) && IsHighInFrontCone(boss, bot, 8.5f);
}
bool StratGalfordMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 329)) return false;
    Creature* boss = FindHighCreature(bot, 10811, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(boss, { 17274u /*Pyroblast*/, 17366u /*Fire Nova*/ })) return true;
    return CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 17293u /*Burning Winds*/ });
}
bool StratForrestenTimmyMechanicsTrigger::IsActive()
{
    if (!IsHighMap(bot, 329)) return false;
    Creature* forresten = FindHighCreature(bot, 10558, 50.0f);
    Creature* timmy = FindHighCreature(bot, 10808, 50.0f);
    if (CanHighInterrupt(bot) && IsHighBossCastingAny(forresten, { 16798u /*Enchanting Lullaby*/ })) return true;
    if (CanHighDispelMagic(bot) && HasHighPartyAura(bot, { 16798u })) return true;
    return timmy && timmy->HasAura(8599 /*Enrage*/) && PlayerbotAI::IsTank(bot);
}
