#pragma once

#include "Common.h"
#include "Globals/SharedDefines.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class Creature;
class Player;
class PlayerbotAI;
class Unit;
class WorldObject;

namespace ai
{
    namespace EncounterPrimitives
    {
        // --- Grid & Creature Queries (100% Stage A / SenseThreads read-only safe) ---
        Creature* FindCreatureByEntry(WorldObject* ref, uint32 entry, float range, bool aliveOnly = true, bool inCombatOnly = false);
        Creature* FindNearestByEntries(WorldObject* ref, uint32 const* entries, size_t count, float range, bool aliveOnly = true, bool inCombatOnly = false);
        inline Creature* FindNearestByEntries(WorldObject* ref, std::vector<uint32> const& entries, float range, bool aliveOnly = true, bool inCombatOnly = false)
        {
            return entries.empty() ? nullptr : FindNearestByEntries(ref, entries.data(), entries.size(), range, aliveOnly, inCombatOnly);
        }
        bool HasCreatureInRange(WorldObject* ref, uint32 entry, float range, bool aliveOnly = true, bool inCombatOnly = false);

        // --- Cast & Aura Queries (Stage A safe) ---
        bool IsCastingAnySpell(Unit const* unit, uint32 const* spellIds, size_t count, uint32* outSpellId = nullptr);
        inline bool IsCastingAnySpell(Unit const* unit, std::vector<uint32> const& spellIds, uint32* outSpellId = nullptr)
        {
            return !spellIds.empty() && IsCastingAnySpell(unit, spellIds.data(), spellIds.size(), outSpellId);
        }
        bool HasAnyAura(Unit const* unit, uint32 const* auraIds, size_t count);
        inline bool HasAnyAura(Unit const* unit, std::vector<uint32> const& auraIds)
        {
            return !auraIds.empty() && HasAnyAura(unit, auraIds.data(), auraIds.size());
        }

        // --- Coordinated Interrupts (Rank-1 Earth Shock 8042 + post-cast SquadBlackboard claim) ---
        bool TryPriorityInterrupt(PlayerbotAI* ai, Unit* target, uint32 const* spellIds = nullptr, size_t count = 0);
        inline bool TryPriorityInterrupt(PlayerbotAI* ai, Unit* target, std::vector<uint32> const& spellIds)
        {
            return TryPriorityInterrupt(ai, target, spellIds.empty() ? nullptr : spellIds.data(), spellIds.size());
        }

        // --- Priority Defensive Dispel & Offensive Purge ---
        Unit* FindGroupMemberNeedingDispel(
            PlayerbotAI* ai,
            DispelType type,
            uint32 const* priorityAuras = nullptr,
            size_t priorityCount = 0,
            uint32 const* suppressAuras = nullptr,
            size_t suppressCount = 0,
            bool tankFirst = false,
            float maxRange = 35.0f);

        bool TryPriorityDispel(
            PlayerbotAI* ai,
            Unit* target,
            DispelType type,
            uint32 const* suppressAuras = nullptr,
            size_t suppressCount = 0);
        inline bool TryPriorityDispel(PlayerbotAI* ai, Unit* target, DispelType type, std::vector<uint32> const& suppressAuras)
        {
            return TryPriorityDispel(ai, target, type, suppressAuras.empty() ? nullptr : suppressAuras.data(), suppressAuras.size());
        }

        bool TryPriorityPurge(PlayerbotAI* ai, Unit* target, uint32 const* auraIds = nullptr, size_t count = 0);
        inline bool TryPriorityPurge(PlayerbotAI* ai, Unit* target, std::vector<uint32> const& auraIds)
        {
            return TryPriorityPurge(ai, target, auraIds.empty() ? nullptr : auraIds.data(), auraIds.size());
        }

        // --- Fear, Taunt, Tranq, Freedom, Snare ---
        bool TryFearCounter(PlayerbotAI* ai, Unit* boss);
        bool TrySnapTaunt(PlayerbotAI* ai, Unit* target, bool requirePrimaryTank = false, bool allowTankSwap = false);
        bool TryTranqShot(PlayerbotAI* ai, Unit* target, bool requireEnrageAura = false);
        bool TryFreedomOnRoot(PlayerbotAI* ai, Unit* target = nullptr);
        bool TrySnareRunner(PlayerbotAI* ai, Unit* target);

        // --- SpatialUtilitySolver-Integrated Movement & Spread ---
        bool TryEvadeRadius(PlayerbotAI* ai, Unit* hazardOrigin, float safeRadius);
        bool TryFlankBoss(PlayerbotAI* ai, Unit* boss);
        bool TrySpreadFromAllies(PlayerbotAI* ai, float minSpreadDist, Unit* boss = nullptr);

        // --- Mind Control, Pet Recall, Target Switch ---
        bool TryBreakMindControl(PlayerbotAI* ai, float damageStopHpPct = 50.0f);
        bool TryPetRecall(PlayerbotAI* ai, Unit* dangerOrigin, float safeDist);
        bool TrySwitchTarget(PlayerbotAI* ai, Unit* newTarget);
    }
}
