#pragma once

#include "Common.h"
#include "Globals/SharedDefines.h"
#include "playerbot/strategy/Action.h"
#include "playerbot/strategy/Multiplier.h"
#include "playerbot/strategy/Trigger.h"

#include <cstdint>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class PlayerbotAI;
class Unit;

namespace ai
{
    class WorldPosition;
    enum EncounterFlag : uint32
    {
        ENC_FLAG_NONE                 = 0,
        ENC_HAS_FEAR                  = 1u << 0,
        ENC_HAS_FRENZY_TRANQ          = 1u << 1,
        ENC_FLANK_CLEAVE_OR_BREATH    = 1u << 2,
        ENC_SNAP_TAUNT_ON_THREAT_DROP = 1u << 3,
        ENC_HAS_MIND_CONTROL          = 1u << 4,
        ENC_DECURSE_PRIORITY          = 1u << 5,
        ENC_ENRAGE_MITIGATION         = 1u << 6,
        ENC_FREEDOM_ON_ROOT           = 1u << 7,
        ENC_SNARE_RUNNERS             = 1u << 8
    };

    struct BossEncounterSpec;
    using EncounterCustomTickFn = bool(*)(PlayerbotAI* ai, Unit* boss, BossEncounterSpec const& spec);

    struct BossEncounterSpec
    {
        uint32 mapId = 0;
        uint32 bossEntry = 0;
        char const* name = "";
        bool requireClassicRaidMechanics = false;

        std::vector<uint32> interruptSpells;
        std::vector<uint32> purgeAuras;

        std::vector<uint32> priorityDispelAuras;
        std::vector<uint32> suppressDispelAuras;
        uint32 dispelTypeMask = 0; // bitmask of (1u << DISPEL_MAGIC / CURSE / DISEASE / POISON)
        bool dispelTankFirst = false;

        std::vector<uint32> evadeCasts;
        std::vector<uint32> evadeAuras;
        float evadeRadius = 0.0f;
        bool recallPetOnEvade = false;
        bool blockOffenseOnEvade = false;

        std::vector<uint32> holdOffenseAuras;
        std::vector<uint32> wandOnlyAuras;

        std::vector<uint32> priorityAddEntries;
        std::vector<uint32> avoidDpsEntries;
        std::vector<uint32> protectedFriendlyEntries;
        std::vector<uint32> specialHealEntries;

        uint32 flags = ENC_FLAG_NONE;
        float spreadRadius = 0.0f;
        float mcDamageStopPct = 50.0f;

        EncounterCustomTickFn customTick = nullptr;
    };

    // Map-level conditional DPS avoidance rule (e.g. MC Core Rager while Golemagg alive,
    // Majordomo Executus while Flamewaker Healers/Elites alive).
    struct ConditionalAvoidDpsRule
    {
        uint32 mapId = 0;
        uint32 avoidEntry = 0;
        std::vector<uint32> whileAliveEntries;
        bool tanksExempt = true;
        bool allowCcBreakFallback = false;
        bool requireClassicRaidMechanics = false;
    };

    // Map-level special friendly/charmed heal target rule (e.g. Razorgore, Deathknight Understudy, General Andorov).
    struct SpecialHealTargetRule
    {
        uint32 mapId = 0;               // 0 = any map (when charmedTankTarget == true)
        uint32 creatureEntry = 0;
        bool charmedTankTarget = false; // charmed ally owned by group member -> treat as priority tank heal target
        bool requireInCombat = true;
        bool requireClassicRaidMechanics = true;
    };

    // Overworld world-boss avoidance rule for stray non-raid bots (e.g. Lord Kazzak).
    struct OverworldMobExclusionRule
    {
        uint32 mapId = 0;
        uint32 bossEntry = 0;
        float avoidRadius = 0.0f;
        bool excludeNonRaidSoloAndParty = true;
        using AlivePredicateFn = bool(*)();
        using PosAvoidPredicateFn = bool(*)(WorldPosition const&);
        AlivePredicateFn isAliveFn = nullptr;
        PosAvoidPredicateFn isWithinAvoidFn = nullptr;
    };

    // Implemented in ClassicDungeonEncounters.cpp; registers all 5-man Classic dungeon specs,
    // world boss specs, and map-level value decoupling rules once via std::call_once.
    void RegisterClassicDungeonEncounters();

    // Immutable post-init registry of declarative boss encounters and map-level value rules.
    // All queries are O(1), lock-free after EnsureInitialized(), and 100% Stage A (SenseThreads) safe.
    class BossEncounterRegistry
    {
    public:
        static BossEncounterRegistry& Instance();

        void EnsureInitialized();

        // Registration API (called during RegisterClassicDungeonEncounters() inside std::call_once).
        void RegisterSpec(BossEncounterSpec spec);
        void RegisterConditionalAvoidDpsRule(ConditionalAvoidDpsRule rule);
        void RegisterSpecialHealTargetRule(SpecialHealTargetRule rule);
        void RegisterOverworldMobExclusionRule(OverworldMobExclusionRule rule);

        // O(1) Stage-A safe encounter & value-rule queries.
        BossEncounterSpec const* FindSpec(uint32 mapId, uint32 bossEntry) const;
        bool HasSpecsForMap(uint32 mapId) const;
        bool IsRegisteredWorldBoss(uint32 mapId, uint32 entry) const;

        bool ShouldHoldOffense(PlayerbotAI* ai, Unit const* target) const;
        bool ShouldWandOnly(PlayerbotAI* ai, Unit const* target) const;
        bool ShouldAvoidDpsTarget(PlayerbotAI* ai, Unit const* target) const;
        Unit* FindKillableFallbackTarget(PlayerbotAI* ai) const;
        Unit* GetPriorityAddTarget(PlayerbotAI* ai) const;

        bool IsSpecialCharmedTankHealTarget(uint32 mapId, uint32 creatureEntry) const;
        void CollectSpecialHealTargets(PlayerbotAI* ai, std::vector<Unit*>& outTargets) const;
        Unit* GetSpecialHealTarget(PlayerbotAI* ai) const;

        bool ShouldSuppressDispel(PlayerbotAI* ai, uint32 auraId) const;
        bool ShouldExcludeOverworldMob(PlayerbotAI* ai, Unit const* target) const;

    private:
        BossEncounterRegistry() = default;

        static uint64 MakeKey(uint32 mapId, uint32 bossEntry)
        {
            return (static_cast<uint64>(mapId) << 32) | static_cast<uint64>(bossEntry);
        }

        std::once_flag m_initOnce;
        std::deque<BossEncounterSpec> m_specs;
        std::unordered_map<uint64, size_t> m_specIndexByKey;
        std::unordered_set<uint32> m_mapsWithSpecs;
        std::unordered_set<uint64> m_worldBossKeys;

        std::unordered_map<uint32, std::vector<ConditionalAvoidDpsRule>> m_avoidDpsByMap;
        std::vector<SpecialHealTargetRule> m_specialHealRules;
        std::unordered_map<uint32, std::vector<OverworldMobExclusionRule>> m_overworldExclusionsByMap;
    };

    class BossEncounterTrigger : public Trigger
    {
    public:
        BossEncounterTrigger(PlayerbotAI* ai) : Trigger(ai, "encounter driver", 1) {}
        bool IsActive() override;
    };

    class BossEncounterAction : public Action
    {
    public:
        BossEncounterAction(PlayerbotAI* ai) : Action(ai, "encounter driver") {}
        bool isUseful() override;
        bool Execute(Event& event) override;
    };

    class BossEncounterMultiplier : public Multiplier
    {
    public:
        BossEncounterMultiplier(PlayerbotAI* ai) : Multiplier(ai, "encounter driver") {}
        float GetValue(Action* action) override;
    };
}

#define sBossEncounterDriver ai::BossEncounterRegistry::Instance()
