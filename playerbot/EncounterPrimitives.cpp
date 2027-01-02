#include "playerbot/playerbot.h"
#include "playerbot/EncounterPrimitives.h"
#include "playerbot/BossEncounterDriver.h"
#include "playerbot/PlayerbotAI.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/SpatialUtilitySolver.h"
#include "playerbot/SquadBlackboard.h"
#include "playerbot/strategy/actions/MovementActions.h"
#include "Entities/Creature.h"
#include "Entities/Pet.h"
#include "Entities/Player.h"
#include "Entities/Unit.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Groups/Group.h"
#include "Maps/BotSenseState.h"
#include "MotionGenerators/MotionMaster.h"
#include "Spells/Spell.h"
#include "Spells/SpellAuras.h"
#include "Spells/SpellMgr.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <list>

namespace ai
{
    namespace EncounterPrimitives
    {
        namespace
        {
            class TacticalMoveHelper : public MovementAction
            {
            public:
                explicit TacticalMoveHelper(PlayerbotAI* ai) : MovementAction(ai, "encounter move") {}

                bool MoveTactical(uint32 mapId, float x, float y, float z)
                {
                    return MoveTo(mapId, x, y, z, false, false, false, true, MoveChannel::Tactical);
                }
            };

            struct MultiEntryCreatureCheck
            {
                WorldObject const* center;
                uint32 const* entries;
                size_t count;
                float range;
                bool aliveOnly;
                bool inCombatOnly;

                bool operator()(Creature* c) const
                {
                    if (!c || !c->IsInWorld())
                        return false;
                    if (aliveOnly && !sServerFacade.IsAlive(c))
                        return false;
                    if (inCombatOnly && !c->IsInCombat())
                        return false;
                    if (!center->IsWithinDistInMap(c, range))
                        return false;
                    uint32 const entry = c->GetEntry();
                    for (size_t i = 0; i < count; ++i)
                    {
                        if (entries[i] == entry)
                            return true;
                    }
                    return false;
                }
            };

            bool HasDispellableNegativeAura(Unit const* unit, DispelType type, uint32 const* priorityAuras, size_t priorityCount, bool& outPriorityMatch)
            {
                outPriorityMatch = false;
                if (!unit)
                    return false;

                bool foundAny = false;
                Unit::SpellAuraHolderMap const& holders = unit->GetSpellAuraHolderMap();
                for (auto const& pair : holders)
                {
                    SpellAuraHolder const* holder = pair.second;
                    if (!holder || holder->IsPositive() || holder->IsPassive())
                        continue;
                    SpellEntry const* spellInfo = holder->GetSpellProto();
                    if (!spellInfo)
                        continue;

                    if (priorityAuras && priorityCount > 0)
                    {
                        for (size_t i = 0; i < priorityCount; ++i)
                        {
                            if (spellInfo->Id == priorityAuras[i])
                            {
                                if (static_cast<DispelType>(spellInfo->Dispel) == type)
                                {
                                    outPriorityMatch = true;
                                    return true;
                                }
                            }
                        }
                    }

                    if (static_cast<DispelType>(spellInfo->Dispel) == type)
                        foundAny = true;
                }
                return foundAny;
            }

            bool HasPositiveMagicAura(Unit const* unit, uint32 const* auraIds, size_t count)
            {
                if (!unit)
                    return false;

                if (auraIds && count > 0)
                    return HasAnyAura(unit, auraIds, count);

                Unit::SpellAuraHolderMap const& holders = unit->GetSpellAuraHolderMap();
                for (auto const& pair : holders)
                {
                    SpellAuraHolder const* holder = pair.second;
                    if (!holder || !holder->IsPositive() || holder->IsPassive())
                        continue;
                    SpellEntry const* spellInfo = holder->GetSpellProto();
                    if (spellInfo && spellInfo->Dispel == DISPEL_MAGIC)
                        return true;
                }
                return false;
            }

            bool HasEnrageAura(Unit const* unit)
            {
                if (!unit)
                    return false;

                Unit::SpellAuraHolderMap const& holders = unit->GetSpellAuraHolderMap();
                for (auto const& pair : holders)
                {
                    SpellAuraHolder const* holder = pair.second;
                    if (!holder || holder->IsPassive())
                        continue;
                    SpellEntry const* spellInfo = holder->GetSpellProto();
                    if (!spellInfo)
                        continue;
                    if (spellInfo->Dispel == DISPEL_ENRAGE)
                        return true;
                }
                return false;
            }

            bool HasFriendlyTremorTotemNearby(Player* bot)
            {
                if (!bot || !bot->IsInWorld())
                    return false;

                static uint32 const kTremorEntry = 5913;
                Creature* totem = FindCreatureByEntry(bot, kTremorEntry, 28.0f, true, false);
                return totem && sServerFacade.IsFriendlyTo(bot, totem);
            }

            bool TryCastFirstAvailable(PlayerbotAI* ai, Unit* target, uint32 const* spellIds, size_t count)
            {
                if (!ai || !target)
                    return false;

                Player* bot = ai->GetBot();
                if (bot && target != bot && !bot->HasInArc(target, M_PI_F))
                    sServerFacade.SetFacingTo(bot, target);

                for (size_t i = 0; i < count; ++i)
                {
                    uint32 const spellId = spellIds[i];
                    if (ai->HasSpell(spellId) && ai->CanCastSpell(spellId, target, 0, true))
                    {
                        if (ai->CastSpell(spellId, target))
                            return true;
                    }
                }
                return false;
            }

            bool IsRootedOrSnared(Unit const* unit)
            {
                return unit && (unit->isInRoots() || unit->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED));
            }

            bool IsPlayerInGroupWith(Player const* bot, Player const* other)
            {
                if (!bot || !other)
                    return false;
                if (bot == other)
                    return true;
                return bot->GetGroup() && bot->IsInGroup(other);
            }
        }

        Creature* FindCreatureByEntry(WorldObject* ref, uint32 entry, float range, bool aliveOnly, bool inCombatOnly)
        {
            if (!ref || !entry || range <= 0.0f)
                return nullptr;
            return FindNearestByEntries(ref, &entry, 1, range, aliveOnly, inCombatOnly);
        }

        Creature* FindNearestByEntries(WorldObject* ref, uint32 const* entries, size_t count, float range, bool aliveOnly, bool inCombatOnly)
        {
            if (!ref || !ref->IsInWorld() || !entries || count == 0 || range <= 0.0f)
                return nullptr;

            std::list<Creature*> found;
            MultiEntryCreatureCheck check{ ref, entries, count, range, aliveOnly, inCombatOnly };
            MaNGOS::CreatureListSearcher<MultiEntryCreatureCheck> searcher(found, check);
            Cell::VisitAllObjects(ref, searcher, range, ai::IsInParallelBotSense());

            Creature* best = nullptr;
            float bestDistSq = std::numeric_limits<float>::max();
            for (Creature* c : found)
            {
                float const dx = c->GetPositionX() - ref->GetPositionX();
                float const dy = c->GetPositionY() - ref->GetPositionY();
                float const dz = c->GetPositionZ() - ref->GetPositionZ();
                float const d2 = dx * dx + dy * dy + dz * dz;
                if (d2 < bestDistSq)
                {
                    bestDistSq = d2;
                    best = c;
                }
            }
            return best;
        }

        bool HasCreatureInRange(WorldObject* ref, uint32 entry, float range, bool aliveOnly, bool inCombatOnly)
        {
            return FindCreatureByEntry(ref, entry, range, aliveOnly, inCombatOnly) != nullptr;
        }

        bool IsCastingAnySpell(Unit const* unit, uint32 const* spellIds, size_t count, uint32* outSpellId)
        {
            if (outSpellId)
                *outSpellId = 0;
            if (!unit || !unit->IsAlive())
                return false;

            auto checkSpell = [&](Spell const* spell) -> bool
            {
                if (!spell || !spell->m_spellInfo)
                    return false;
                uint32 const id = spell->m_spellInfo->Id;
                if (!spellIds || count == 0)
                {
                    if (outSpellId)
                        *outSpellId = id;
                    return true;
                }
                for (size_t i = 0; i < count; ++i)
                {
                    if (spellIds[i] == id)
                    {
                        if (outSpellId)
                            *outSpellId = id;
                        return true;
                    }
                }
                return false;
            };

            if (checkSpell(unit->GetCurrentSpell(CURRENT_GENERIC_SPELL)))
                return true;
            if (checkSpell(unit->GetCurrentSpell(CURRENT_CHANNELED_SPELL)))
                return true;
            return false;
        }

        bool HasAnyAura(Unit const* unit, uint32 const* auraIds, size_t count)
        {
            if (!unit || !auraIds || count == 0)
                return false;

            for (size_t i = 0; i < count; ++i)
            {
                if (auraIds[i] && unit->HasAura(auraIds[i]))
                    return true;
            }
            return false;
        }

        bool TryPriorityInterrupt(PlayerbotAI* ai, Unit* target, uint32 const* spellIds, size_t count)
        {
            if (!ai || !target || !sServerFacade.IsAlive(target))
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || sServerFacade.IsFriendlyTo(bot, target))
                return false;

            uint32 castSpellId = 0;
            if (!IsCastingAnySpell(target, spellIds, count, &castSpellId) || !castSpellId)
                return false;

            uint32 castRemainingMs = 2000;
            if (Spell const* sp = target->GetCurrentSpell(CURRENT_GENERIC_SPELL))
                castRemainingMs = std::max<uint32>(500, sp->GetCastedTime());
            else if (Spell const* sp = target->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
                castRemainingMs = std::max<uint32>(500, sp->GetCastedTime());

            SquadBlackboard* squad = ai->GetSquadBlackboard();
            if (squad && squad->IsInterruptAlreadyClaimed(target->GetObjectGuid(), castSpellId, bot->GetObjectGuid()))
                return false;

            bool interrupted = false;
            switch (bot->getClass())
            {
            case CLASS_WARRIOR:
            {
                static uint32 const kWarInterrupts[] = { 6552 /*Pummel*/, 72 /*Shield Bash*/ };
                interrupted = TryCastFirstAvailable(ai, target, kWarInterrupts, 2);
                break;
            }
            case CLASS_ROGUE:
            {
                static uint32 const kRogueInterrupts[] = { 1766 /*Kick*/ };
                interrupted = TryCastFirstAvailable(ai, target, kRogueInterrupts, 1);
                break;
            }
            case CLASS_SHAMAN:
            {
                // Strictly Rank-1 Earth Shock (8042) to save mana and minimize threat!
                static uint32 const kShamanInterrupts[] = { 8042 /*Earth Shock Rank 1*/ };
                interrupted = TryCastFirstAvailable(ai, target, kShamanInterrupts, 1);
                break;
            }
            case CLASS_MAGE:
            {
                static uint32 const kMageInterrupts[] = { 2139 /*Counterspell*/ };
                interrupted = TryCastFirstAvailable(ai, target, kMageInterrupts, 1);
                break;
            }
            case CLASS_WARLOCK:
            {
                if (Pet* pet = bot->GetPet(); pet && pet->IsInWorld() && sServerFacade.IsAlive(pet))
                {
                    static uint32 const kSpellLocks[] = { 19647 /*Spell Lock R2*/, 19244 /*Spell Lock R1*/ };
                    for (uint32 slId : kSpellLocks)
                    {
                        if (pet->HasSpell(slId) && ai->CastPetSpell(slId, target))
                        {
                            interrupted = true;
                            break;
                        }
                    }
                }
                break;
            }
            default:
                break;
            }

            // Claim on SquadBlackboard ONLY AFTER CastSpell / CastPetSpell succeeds!
            if (interrupted && squad)
                squad->TryClaimInterrupt(target->GetObjectGuid(), castSpellId, bot->GetObjectGuid(), InterruptPriority::CriticalBoss, castRemainingMs);

            return interrupted;
        }

        Unit* FindGroupMemberNeedingDispel(
            PlayerbotAI* ai,
            DispelType type,
            uint32 const* priorityAuras,
            size_t priorityCount,
            uint32 const* suppressAuras,
            size_t suppressCount,
            bool tankFirst,
            float maxRange)
        {
            if (!ai)
                return nullptr;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot))
                return nullptr;

            SquadBlackboard* squad = ai->GetSquadBlackboard();
            Unit* bestTarget = nullptr;
            int bestScore = -1;

            auto consider = [&](Unit* candidate)
            {
                if (!candidate || !candidate->IsInWorld() || !sServerFacade.IsAlive(candidate))
                    return;
                if (candidate->GetMapId() != bot->GetMapId() || sServerFacade.IsHostileTo(bot, candidate))
                    return;
                if (candidate != bot && !bot->IsWithinDistInMap(candidate, maxRange))
                    return;

                // Strictly honor suppression list (e.g. Hakkar Corrupted Blood / Poisonous Blood soak)
                if (suppressAuras && suppressCount > 0 && HasAnyAura(candidate, suppressAuras, suppressCount))
                    return;

                // Check active registry suppression rules too
                for (auto const& pair : candidate->GetSpellAuraHolderMap())
                {
                    SpellAuraHolder const* h = pair.second;
                    if (h && !h->IsPositive() && h->GetSpellProto() &&
                        static_cast<DispelType>(h->GetSpellProto()->Dispel) == type &&
                        sBossEncounterDriver.ShouldSuppressDispel(ai, h->GetId()))
                        return;
                }

                bool priorityMatch = false;
                if (!HasDispellableNegativeAura(candidate, type, priorityAuras, priorityCount, priorityMatch))
                    return;

                int score = 10;
                if (priorityMatch)
                    score += 100;
                if (tankFirst && candidate->IsPlayer())
                {
                    Player* p = static_cast<Player*>(candidate);
                    bool const isTank = (squad && squad->GetTankSlotIndex(p->GetObjectGuid()) >= 0) || ai->IsTank(p);
                    if (isTank)
                        score += 50;
                }
                if (candidate == bot)
                    score += 20;
                score += static_cast<int>(100.0f - candidate->GetHealthPercent()) / 5;

                if (score > bestScore)
                {
                    bestScore = score;
                    bestTarget = candidate;
                }
            };

            consider(bot);
            if (Group* grp = bot->GetGroup())
            {
                for (GroupReference* ref = grp->GetFirstMember(); ref; ref = ref->next())
                {
                    if (Player* member = ref->getSource())
                        consider(member);
                }
            }
            return bestTarget;
        }

        bool TryPriorityDispel(PlayerbotAI* ai, Unit* target, DispelType type, uint32 const* suppressAuras, size_t suppressCount)
        {
            if (!ai || !target || !target->IsInWorld() || !sServerFacade.IsAlive(target))
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || sServerFacade.IsHostileTo(bot, target))
                return false;

            if (suppressAuras && suppressCount > 0 && HasAnyAura(target, suppressAuras, suppressCount))
                return false;

            for (auto const& pair : target->GetSpellAuraHolderMap())
            {
                SpellAuraHolder const* h = pair.second;
                if (h && !h->IsPositive() && h->GetSpellProto() &&
                    static_cast<DispelType>(h->GetSpellProto()->Dispel) == type &&
                    sBossEncounterDriver.ShouldSuppressDispel(ai, h->GetId()))
                    return false;
            }

            switch (type)
            {
            case DISPEL_MAGIC:
            {
                static uint32 const kMagicDispels[] = { 988 /*Dispel Magic R2*/, 527 /*Dispel Magic R1*/, 4987 /*Cleanse*/ };
                return TryCastFirstAvailable(ai, target, kMagicDispels, 3);
            }
            case DISPEL_CURSE:
            {
                static uint32 const kCurseDispels[] = { 475 /*Remove Lesser Curse*/, 2782 /*Remove Curse*/ };
                return TryCastFirstAvailable(ai, target, kCurseDispels, 2);
            }
            case DISPEL_DISEASE:
            {
                static uint32 const kDiseaseDispels[] = { 4987 /*Cleanse*/, 1152 /*Purify*/, 552 /*Abolish Disease*/, 528 /*Cure Disease*/, 2870 /*Cure Disease Shaman*/ };
                if (TryCastFirstAvailable(ai, target, kDiseaseDispels, 5))
                    return true;
                if (bot->getClass() == CLASS_SHAMAN && ai->HasSpell(8170) && ai->CanCastSpell(8170, bot, 0, true))
                    return ai->CastSpell(8170 /*Disease Cleansing Totem*/, bot);
                return false;
            }
            case DISPEL_POISON:
            {
                static uint32 const kPoisonDispels[] = { 4987 /*Cleanse*/, 1152 /*Purify*/, 2893 /*Abolish Poison*/, 8946 /*Cure Poison Druid*/, 526 /*Cure Poison Shaman*/ };
                if (TryCastFirstAvailable(ai, target, kPoisonDispels, 5))
                    return true;
                if (bot->getClass() == CLASS_SHAMAN && ai->HasSpell(8166) && ai->CanCastSpell(8166, bot, 0, true))
                    return ai->CastSpell(8166 /*Poison Cleansing Totem*/, bot);
                return false;
            }
            default:
                return false;
            }
        }

        bool TryPriorityPurge(PlayerbotAI* ai, Unit* target, uint32 const* auraIds, size_t count)
        {
            if (!ai || !target || !target->IsInWorld() || !sServerFacade.IsAlive(target))
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || sServerFacade.IsFriendlyTo(bot, target))
                return false;

            if (!HasPositiveMagicAura(target, auraIds, count))
                return false;

            static uint32 const kPurgeSpells[] = { 8012 /*Purge R2*/, 370 /*Purge R1*/, 988 /*Dispel Magic R2*/, 527 /*Dispel Magic R1*/ };
            return TryCastFirstAvailable(ai, target, kPurgeSpells, 4);
        }

        bool TryFearCounter(PlayerbotAI* ai, Unit* boss)
        {
            if (!ai)
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot))
                return false;

            // 1. Dwarf Priest Fear Ward (6346) on primary tank first, then self
            if (bot->getClass() == CLASS_PRIEST && ai->HasSpell(6346))
            {
                Unit* wardTarget = nullptr;
                if (SquadBlackboard* squad = ai->GetSquadBlackboard())
                {
                    if (ObjectGuid tankGuid = squad->GetPrimaryTankGuid())
                    {
                        if (Unit* tank = ai->GetUnit(tankGuid); tank && tank->IsInWorld() && sServerFacade.IsAlive(tank) && !tank->HasAura(6346))
                            wardTarget = tank;
                    }
                }
                if (!wardTarget && boss && boss->GetVictim() && boss->GetVictim()->IsPlayer() &&
                    IsPlayerInGroupWith(bot, static_cast<Player*>(boss->GetVictim())) && !boss->GetVictim()->HasAura(6346))
                {
                    wardTarget = boss->GetVictim();
                }
                if (!wardTarget && !bot->HasAura(6346))
                    wardTarget = bot;

                if (wardTarget && ai->CanCastSpell(6346, wardTarget, 0, true) && ai->CastSpell(6346, wardTarget))
                    return true;
            }

            // 2. Shaman Tremor Totem (8143)
            if (bot->getClass() == CLASS_SHAMAN && ai->HasSpell(8143) && !HasFriendlyTremorTotemNearby(bot))
            {
                if (ai->CanCastSpell(8143, bot, 0, true) && ai->CastSpell(8143, bot))
                    return true;
            }

            // 3. Warrior Berserker Rage (18499) — requires Berserker Stance (2458) in Vanilla 1.12.1;
            //    stance-dance from Defensive Stance (71) when not CC'd and restore Defensive Stance for tanks.
            if (bot->getClass() == CLASS_WARRIOR && ai->HasSpell(18499) && !bot->HasAura(18499))
            {
                bool const wasDefStance = bot->HasAura(71);
                if (!bot->HasAura(2458) && !bot->isFeared() && !bot->hasUnitState(UNIT_STAT_STUNNED) &&
                    ai->HasSpell(2458) && ai->CanCastSpell(2458, bot, 0, true))
                {
                    ai->CastSpell(2458, bot);
                }

                if (ai->CanCastSpell(18499, bot, 0, true) && ai->CastSpell(18499, bot))
                {
                    if (wasDefStance && ai->IsTank(bot) && ai->HasSpell(71) && ai->CanCastSpell(71, bot, 0, true))
                        ai->CastSpell(71, bot);
                    return true;
                }

                if (wasDefStance && !bot->HasAura(71) && ai->IsTank(bot) && ai->HasSpell(71) && ai->CanCastSpell(71, bot, 0, true))
                    ai->CastSpell(71, bot);
            }

            // 4. Undead Will of the Forsaken (7744) when actually feared
            if (bot->isFeared() && ai->HasSpell(7744) && ai->CanCastSpell(7744, bot, 0, true))
            {
                if (ai->CastSpell(7744, bot))
                    return true;
            }

            return false;
        }

        bool TrySnapTaunt(PlayerbotAI* ai, Unit* target, bool requirePrimaryTank, bool allowTankSwap)
        {
            if (!ai || !target || !target->IsInWorld() || !sServerFacade.IsAlive(target))
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || sServerFacade.IsFriendlyTo(bot, target))
                return false;

            SquadBlackboard* squad = ai->GetSquadBlackboard();
            bool const isTank = (squad && squad->GetTankSlotIndex(bot->GetObjectGuid()) >= 0) || ai->IsTank(bot);
            if (!isTank)
                return false;
            if (requirePrimaryTank && squad && !squad->IsPrimaryTank(bot->GetObjectGuid()))
                return false;

            Unit* victim = target->GetVictim();
            if (victim == bot)
                return false;
            if (!allowTankSwap)
            {
                if (!victim)
                    return false;
                // Don't taunt off another tank unless allowTankSwap or primary-tank override is requested
                if (!requirePrimaryTank && victim->IsPlayer())
                {
                    Player* vp = static_cast<Player*>(victim);
                    if ((squad && squad->GetTankSlotIndex(vp->GetObjectGuid()) >= 0) || ai->IsTank(vp))
                        return false;
                }
            }

            if (!bot->HasInArc(target, M_PI_F))
                sServerFacade.SetFacingTo(bot, target);

            switch (bot->getClass())
            {
            case CLASS_WARRIOR:
            {
                // Ensure Defensive Stance (71) for Taunt (355)
                if (!bot->HasAura(71) && ai->HasSpell(71) && ai->CanCastSpell(71, bot, 0, true))
                    ai->CastSpell(71, bot);

                static uint32 const kWarSingleTaunt[] = { 355 /*Taunt*/ };
                if (TryCastFirstAvailable(ai, target, kWarSingleTaunt, 1))
                    return true;

                // AoE Challenging Shout (1161) casts on self within 10y
                if (bot->IsWithinDistInMap(target, 10.0f) && ai->HasSpell(1161) && ai->CanCastSpell(1161, bot, 0, true))
                {
                    if (ai->CastSpell(1161, bot))
                        return true;
                }

                static uint32 const kWarMocking[] = { 694 /*Mocking Blow*/ };
                return TryCastFirstAvailable(ai, target, kWarMocking, 1);
            }
            case CLASS_DRUID:
            {
                // Ensure Dire Bear Form (9634) / Bear Form (5487) before Growl/Challenging Roar
                if (!bot->HasAura(9634) && !bot->HasAura(5487))
                {
                    if (ai->HasSpell(9634) && ai->CanCastSpell(9634, bot, 0, true))
                        ai->CastSpell(9634, bot);
                    else if (ai->HasSpell(5487) && ai->CanCastSpell(5487, bot, 0, true))
                        ai->CastSpell(5487, bot);
                }

                static uint32 const kDruidGrowl[] = { 6795 /*Growl*/ };
                if (TryCastFirstAvailable(ai, target, kDruidGrowl, 1))
                    return true;

                // AoE Challenging Roar (5209) casts on self within 10y
                if (bot->IsWithinDistInMap(target, 10.0f) && ai->HasSpell(5209) && ai->CanCastSpell(5209, bot, 0, true))
                    return ai->CastSpell(5209, bot);
                return false;
            }
            case CLASS_PALADIN:
            {
                // Ensure Righteous Fury (25780) is active on tank Paladins
                if (!bot->HasAura(25780) && ai->HasSpell(25780) && ai->CanCastSpell(25780, bot, 0, true))
                    ai->CastSpell(25780, bot);

                static uint32 const kPalTaunts[] = { 20271 /*Judgement*/, 853 /*Hammer of Justice*/ };
                return TryCastFirstAvailable(ai, target, kPalTaunts, 2);
            }
            default:
                return false;
            }
        }

        bool TryTranqShot(PlayerbotAI* ai, Unit* target, bool requireEnrageAura)
        {
            if (!ai || !target || !target->IsInWorld() || !sServerFacade.IsAlive(target))
                return false;
            Player* bot = ai->GetBot();
            if (!bot || bot->getClass() != CLASS_HUNTER || !sServerFacade.IsAlive(bot) || sServerFacade.IsFriendlyTo(bot, target))
                return false;

            if (requireEnrageAura && !HasEnrageAura(target))
                return false;

            if (!bot->HasInArc(target, M_PI_F))
                sServerFacade.SetFacingTo(bot, target);

            static uint32 const kTranq = 19801;
            return ai->HasSpell(kTranq) && ai->CanCastSpell(kTranq, target, 0, true) && ai->CastSpell(kTranq, target);
        }

        bool TryFreedomOnRoot(PlayerbotAI* ai, Unit* target)
        {
            if (!ai)
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot))
                return false;

            if (target)
            {
                if (!target->IsInWorld() || !sServerFacade.IsAlive(target) || !IsRootedOrSnared(target))
                    return false;
                if (bot->getClass() == CLASS_PALADIN && ai->HasSpell(1044) && ai->CanCastSpell(1044, target, 0, true))
                    return ai->CastSpell(1044 /*Blessing of Freedom*/, target);
                if (target == bot)
                {
                    if (ai->HasSpell(20589) && ai->CanCastSpell(20589, bot, 0, true))
                        return ai->CastSpell(20589 /*Escape Artist*/, bot);
                    if (bot->isInRoots() && bot->getClass() == CLASS_MAGE && ai->HasSpell(1953) && ai->CanCastSpell(1953, bot, 0, true))
                        return ai->CastSpell(1953 /*Blink*/, bot);
                }
                return false;
            }

            // Self first, then rooted/snared group members for Paladins
            if (IsRootedOrSnared(bot))
            {
                if (TryFreedomOnRoot(ai, bot))
                    return true;
            }
            if (bot->getClass() == CLASS_PALADIN && ai->HasSpell(1044))
            {
                if (Group* grp = bot->GetGroup())
                {
                    for (GroupReference* ref = grp->GetFirstMember(); ref; ref = ref->next())
                    {
                        Player* member = ref->getSource();
                        if (member && member != bot && member->IsInWorld() && sServerFacade.IsAlive(member) &&
                            IsRootedOrSnared(member) && bot->IsWithinDistInMap(member, 30.0f))
                        {
                            if (ai->CanCastSpell(1044, member, 0, true) && ai->CastSpell(1044, member))
                                return true;
                        }
                    }
                }
            }
            return false;
        }

        bool TrySnareRunner(PlayerbotAI* ai, Unit* target)
        {
            if (!ai || !target || !target->IsInWorld() || !sServerFacade.IsAlive(target))
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || sServerFacade.IsFriendlyTo(bot, target))
                return false;
            if (target->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED) || target->isInRoots())
                return false;

            switch (bot->getClass())
            {
            case CLASS_WARRIOR:
            {
                static uint32 const s[] = { 1715 /*Hamstring*/, 12323 /*Piercing Howl*/ };
                return TryCastFirstAvailable(ai, target, s, 2);
            }
            case CLASS_HUNTER:
            {
                static uint32 const s[] = { 5116 /*Concussive Shot*/, 2974 /*Wing Clip*/ };
                return TryCastFirstAvailable(ai, target, s, 2);
            }
            case CLASS_SHAMAN:
            {
                static uint32 const s[] = { 8056 /*Frost Shock R1*/ };
                if (TryCastFirstAvailable(ai, target, s, 1))
                    return true;
                if (ai->HasSpell(2484) && bot->IsWithinDistInMap(target, 10.0f) && ai->CanCastSpell(2484, bot, 0, true))
                    return ai->CastSpell(2484 /*Earthbind Totem*/, bot);
                return false;
            }
            case CLASS_MAGE:
            {
                static uint32 const s[] = { 122 /*Frost Nova*/, 120 /*Cone of Cold*/ };
                return TryCastFirstAvailable(ai, target, s, 2);
            }
            case CLASS_WARLOCK:
            {
                static uint32 const s[] = { 18223 /*Curse of Exhaustion*/ };
                return TryCastFirstAvailable(ai, target, s, 1);
            }
            default:
                return false;
            }
        }

        bool TryEvadeRadius(PlayerbotAI* ai, Unit* hazardOrigin, float safeRadius)
        {
            if (!ai || !hazardOrigin || !hazardOrigin->IsInWorld() || safeRadius <= 0.0f)
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || !ai->CanMove())
                return false;

            float const curDist = bot->GetDistance(hazardOrigin);
            if (curDist >= safeRadius)
                return false;

            // Route through SpatialUtilitySolver first (avoids unpulled dungeon packs & prefers cleared breadcrumbs).
            SpatialSolveResult const res = SpatialUtilitySolver::FindBestPosition(
                ai, SpatialGoal::AvoidHazard, hazardOrigin, safeRadius, safeRadius + 10.0f);
            if (res.found)
            {
                float const dx = res.x - hazardOrigin->GetPositionX();
                float const dy = res.y - hazardOrigin->GetPositionY();
                if (std::sqrt(dx * dx + dy * dy) >= safeRadius - 1.0f)
                {
                    TacticalMoveHelper mover(ai);
                    if (mover.MoveTactical(bot->GetMapId(), res.x, res.y, res.z))
                        return true;
                }
            }

            // Bounded radial fallback strictly outside safeRadius with height & LoS verification.
            Map* map = bot->GetMap();
            if (!map)
                return false;
            float const baseAngle = hazardOrigin->GetAngle(bot);
            float const targetDist = safeRadius + 3.0f;
            static float const kAngleOffsets[] = { 0.0f, 0.55f, -0.55f, 1.1f, -1.1f, 1.65f, -1.65f, 2.35f };
            for (float offset : kAngleOffsets)
            {
                float const a = baseAngle + offset;
                float const cx = hazardOrigin->GetPositionX() + targetDist * std::cos(a);
                float const cy = hazardOrigin->GetPositionY() + targetDist * std::sin(a);
                if (!MaNGOS::IsValidMapCoord(cx, cy))
                    continue;
                float cz = map->GetHeight(cx, cy, bot->GetPositionZ() + 2.0f);
                if (cz <= INVALID_HEIGHT || std::fabs(cz - bot->GetPositionZ()) > 6.0f)
                    continue;
                if (!bot->IsWithinLOS(cx, cy, cz + 1.5f))
                    continue;

                TacticalMoveHelper mover(ai);
                if (mover.MoveTactical(bot->GetMapId(), cx, cy, cz))
                    return true;
            }
            return false;
        }

        bool TryFlankBoss(PlayerbotAI* ai, Unit* boss)
        {
            if (!ai || !boss || !boss->IsInWorld() || !sServerFacade.IsAlive(boss))
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || !ai->CanMove())
                return false;
            if (bot->IsNonMeleeSpellCasted(false, false, true))
                return false;

            SquadBlackboard* squad = ai->GetSquadBlackboard();
            if (ai->IsTank(bot) || (squad && squad->GetTankSlotIndex(bot->GetObjectGuid()) >= 0) || boss->GetVictim() == bot)
                return false;

            // Only step out if inside frontal 120-deg cleave/breath arc within dangerous reach
            if (!boss->IsWithinDistInMap(bot, 15.0f))
                return false;
            if (!boss->HasInArc(bot, M_PI_F * 2.0f / 3.0f))
                return false;

            SpatialSolveResult const res = SpatialUtilitySolver::FindBestPosition(ai, SpatialGoal::FlankMelee, boss);
            if (!res.found)
                return false;

            TacticalMoveHelper mover(ai);
            return mover.MoveTactical(bot->GetMapId(), res.x, res.y, res.z);
        }

        bool TrySpreadFromAllies(PlayerbotAI* ai, float minSpreadDist, Unit* boss)
        {
            if (!ai || minSpreadDist <= 0.0f)
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || !ai->CanMove())
                return false;
            if (bot->IsNonMeleeSpellCasted(false, false, true))
                return false;

            Group* grp = bot->GetGroup();
            if (!grp)
                return false;

            float sumDx = 0.0f;
            float sumDy = 0.0f;
            uint32 tooCloseCount = 0;
            for (GroupReference* ref = grp->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || member == bot || !member->IsInWorld() || !sServerFacade.IsAlive(member) || member->GetMapId() != bot->GetMapId())
                    continue;
                float const dist = bot->GetDistance(member);
                if (dist < minSpreadDist)
                {
                    float const dx = bot->GetPositionX() - member->GetPositionX();
                    float const dy = bot->GetPositionY() - member->GetPositionY();
                    float const len = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
                    sumDx += dx / len;
                    sumDy += dy / len;
                    ++tooCloseCount;
                }
            }
            if (tooCloseCount == 0)
                return false;

            Map* map = bot->GetMap();
            if (!map)
                return false;

            float const awayAngle = (std::fabs(sumDx) > 0.01f || std::fabs(sumDy) > 0.01f)
                ? std::atan2(sumDy, sumDx)
                : frand(0.0f, M_PI_F * 2.0f);
            float const stepDist = std::clamp(minSpreadDist + 2.0f, 6.0f, 16.0f);

            float bestX = 0.0f, bestY = 0.0f, bestZ = 0.0f;
            float bestMinAllyDist = -1.0f;
            bool found = false;

            static float const kOffsets[] = { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f, 1.5f, -1.5f, 2.2f };
            for (float off : kOffsets)
            {
                float const a = awayAngle + off;
                float const cx = bot->GetPositionX() + stepDist * std::cos(a);
                float const cy = bot->GetPositionY() + stepDist * std::sin(a);
                if (!MaNGOS::IsValidMapCoord(cx, cy))
                    continue;
                float const cz = map->GetHeight(cx, cy, bot->GetPositionZ() + 2.0f);
                if (cz <= INVALID_HEIGHT || std::fabs(cz - bot->GetPositionZ()) > 6.0f)
                    continue;
                if (!bot->IsWithinLOS(cx, cy, cz + 1.5f))
                    continue;
                if (boss && boss->IsInWorld() && !boss->IsWithinLOS(cx, cy, cz + 1.5f))
                    continue;

                float nearestAlly = 999.0f;
                for (GroupReference* ref = grp->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->getSource();
                    if (!member || member == bot || !member->IsInWorld() || !sServerFacade.IsAlive(member) || member->GetMapId() != bot->GetMapId())
                        continue;
                    float const d = member->GetDistance(cx, cy, cz);
                    if (d < nearestAlly)
                        nearestAlly = d;
                }

                if (nearestAlly > bestMinAllyDist)
                {
                    bestMinAllyDist = nearestAlly;
                    bestX = cx;
                    bestY = cy;
                    bestZ = cz;
                    found = true;
                }
            }

            if (!found || bestMinAllyDist < minSpreadDist * 0.75f)
                return false;

            TacticalMoveHelper mover(ai);
            return mover.MoveTactical(bot->GetMapId(), bestX, bestY, bestZ);
        }

        bool TryBreakMindControl(PlayerbotAI* ai, float damageStopHpPct)
        {
            if (!ai)
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot))
                return false;

            Group* grp = bot->GetGroup();
            if (!grp)
                return false;

            Player* charmedMate = nullptr;
            for (GroupReference* ref = grp->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || member == bot || !member->IsInWorld() || !sServerFacade.IsAlive(member) || member->GetMapId() != bot->GetMapId())
                    continue;
                if (member->HasCharmer() || sServerFacade.IsHostileTo(bot, member))
                {
                    charmedMate = member;
                    break;
                }
            }

            if (!charmedMate)
                return false;

            // 1. Try Magic Dispel / Purge first (breaks magic charms safely with zero damage)
            if (TryPriorityPurge(ai, charmedMate))
                return true;

            // 2. Try non-lethal CC to neutralize charmed ally safely
            switch (bot->getClass())
            {
            case CLASS_MAGE:
            {
                static uint32 const kPoly[] = { 12826, 12825, 12824, 118 };
                if (!charmedMate->HasBreakableByDamageCrowdControlAura() && TryCastFirstAvailable(ai, charmedMate, kPoly, 4))
                    return true;
                break;
            }
            case CLASS_PALADIN:
            {
                static uint32 const kHoj[] = { 853 };
                if (TryCastFirstAvailable(ai, charmedMate, kHoj, 1))
                    return true;
                break;
            }
            case CLASS_ROGUE:
            {
                static uint32 const kCc[] = { 2094 /*Blind*/, 1776 /*Gouge*/, 408 /*Kidney Shot*/ };
                if (TryCastFirstAvailable(ai, charmedMate, kCc, 3))
                    return true;
                break;
            }
            case CLASS_WARLOCK:
            {
                static uint32 const kFear[] = { 6215, 6213, 5782 };
                if (!charmedMate->isFeared() && TryCastFirstAvailable(ai, charmedMate, kFear, 3))
                    return true;
                break;
            }
            default:
                break;
            }

            // 3. Damage-to-threshold break (e.g. Baroness Anastari breaks at 50% HP) — NEVER kill the teammate!
            if (damageStopHpPct > 0.0f)
            {
                if (charmedMate->GetHealthPercent() <= damageStopHpPct)
                {
                    if (bot->GetVictim() == charmedMate)
                        bot->AttackStop();
                    return false;
                }

                // Switch non-healer DPS to bring charmed ally safely toward break threshold
                if (!ai->IsHeal(bot) && !ai->IsTank(bot))
                    return TrySwitchTarget(ai, charmedMate);
            }

            return false;
        }

        bool TryPetRecall(PlayerbotAI* ai, Unit* dangerOrigin, float safeDist)
        {
            if (!ai)
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld())
                return false;

            Pet* pet = bot->GetPet();
            if (!pet || !pet->IsInWorld() || !sServerFacade.IsAlive(pet))
                return false;

            if (dangerOrigin && dangerOrigin->IsInWorld() && safeDist > 0.0f)
            {
                if (pet->GetDistance(dangerOrigin) >= safeDist && pet->AI() && pet->AI()->GetReactState() == REACT_PASSIVE)
                    return false;
            }

            bool const alreadyPassive = pet->AI() && pet->AI()->GetReactState() == REACT_PASSIVE;
            pet->AttackStop(true, true);
            if (pet->AI())
                pet->AI()->SetReactState(REACT_PASSIVE);
            if (CharmInfo* charmInfo = pet->GetCharmInfo())
            {
                charmInfo->SetIsRetreating(true);
                charmInfo->SetCommandState(COMMAND_FOLLOW);
            }
            pet->GetMotionMaster()->Clear(false, true);
            pet->GetMotionMaster()->MoveFollow(bot, PET_FOLLOW_DIST, PET_FOLLOW_ANGLE);
            return !alreadyPassive;
        }

        bool TrySwitchTarget(PlayerbotAI* ai, Unit* newTarget)
        {
            if (!ai || !newTarget || !newTarget->IsInWorld() || !sServerFacade.IsAlive(newTarget))
                return false;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld())
                return false;

            AiObjectContext* context = ai->GetAiObjectContext();
            if (!context)
                return false;

            ObjectGuid const newGuid = newTarget->GetObjectGuid();
            ObjectGuid const curGuid = AI_VALUE(ObjectGuid, "current target");
            if (curGuid == newGuid && bot->GetSelectionGuid() == newGuid)
                return false;

            if (curGuid && curGuid != newGuid)
                SET_AI_VALUE(ObjectGuid, "old target", curGuid);

            bot->SetSelectionGuid(newGuid);
            SET_AI_VALUE(ObjectGuid, "current target", newGuid);
            sServerFacade.SetFacingTo(bot, newTarget);
            return true;
        }
    }
}
