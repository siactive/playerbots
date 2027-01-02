#include "playerbot/playerbot.h"
#include "playerbot/BossEncounterDriver.h"
#include "playerbot/EncounterPrimitives.h"
#include "playerbot/PlayerbotAI.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/SquadBlackboard.h"
#include "playerbot/WorldPosition.h"
#include "playerbot/strategy/actions/GenericSpellActions.h"
#include "playerbot/strategy/values/PossibleAttackTargetsValue.h"
#include "Entities/Creature.h"
#include "Entities/Pet.h"
#include "Entities/Player.h"
#include "Entities/Unit.h"
#include "Groups/Group.h"
#include "Log/Log.h"
#include "MotionGenerators/MotionMaster.h"
#include "Spells/SpellMgr.h"

#include <algorithm>
#include <cstring>

namespace ai
{
    namespace
    {
        bool IsEvadeConditionActive(Unit const* boss, BossEncounterSpec const& spec)
        {
            if (!boss || !boss->IsAlive())
                return false;
            if (!spec.evadeCasts.empty() && EncounterPrimitives::IsCastingAnySpell(boss, spec.evadeCasts))
                return true;
            if (!spec.evadeAuras.empty() && EncounterPrimitives::HasAnyAura(boss, spec.evadeAuras))
                return true;
            return false;
        }

        bool IsNonOffensiveUtilityAction(Action* action)
        {
            if (!action)
                return true;
            if (action->IsMovement())
                return true;
            std::string const& name = action->getName();
            if (name == "encounter driver" || name == "spatial evade" || name == "move away from hazard" ||
                name == "classic dungeon combat" || name == "sync dungeon strategy" ||
                name == "flee" || name == "runaway" || name == "reach melee" || name == "reach spell" ||
                name == "set behind" || name == "follow" || name == "stay" || name == "set facing")
                return true;
            if (name.find("heal") != std::string::npos || name.find("dispel") != std::string::npos ||
                name.find("cleanse") != std::string::npos || name.find("cure") != std::string::npos ||
                name.find("remove") != std::string::npos || name.find("abolish") != std::string::npos ||
                name.find("purge") != std::string::npos || name.find("shield") != std::string::npos ||
                name.find("tranquilizing") != std::string::npos || name.find("taunt") != std::string::npos ||
                name.find("growl") != std::string::npos || name.find("totem") != std::string::npos ||
                name.find("fear ward") != std::string::npos || name.find("potion") != std::string::npos ||
                name.find("healthstone") != std::string::npos || name.find("bandage") != std::string::npos ||
                name.find("ice block") != std::string::npos || name.find("divine shield") != std::string::npos ||
                name.find("fade") != std::string::npos || name.find("feint") != std::string::npos ||
                name.find("feign death") != std::string::npos || name.find("vanish") != std::string::npos)
                return true;
            return false;
        }

        bool IsWandOrAutoShootAction(Action* action)
        {
            if (!action)
                return false;
            std::string const& name = action->getName();
            return name == "shoot" || name == "auto shot" || name == "melee" || name == "attack";
        }

        bool TryTankEnrageMitigation(PlayerbotAI* ai, Player* bot, Unit* boss)
        {
            if (!ai || !bot || !boss || !ai->IsTank(bot))
                return false;
            if (boss->GetVictim() != bot)
                return false;

            bool bossEnraged = false;
            for (auto const& pair : boss->GetSpellAuraHolderMap())
            {
                SpellAuraHolder const* h = pair.second;
                if (h && !h->IsPassive() && h->GetSpellProto() && h->GetSpellProto()->Dispel == DISPEL_ENRAGE)
                {
                    bossEnraged = true;
                    break;
                }
            }
            if (!bossEnraged && bot->GetHealthPercent() > 60.0f)
                return false;

            auto trySelf = [&](uint32 spellId) -> bool
            {
                return ai->HasSpell(spellId) && !bot->HasAura(spellId) &&
                       ai->CanCastSpell(spellId, bot, 0, true) && ai->CastSpell(spellId, bot);
            };

            switch (bot->getClass())
            {
            case CLASS_WARRIOR:
                if (trySelf(2565 /*Shield Block*/)) return true;
                if (bot->GetHealthPercent() < 55.0f && trySelf(12975 /*Last Stand*/)) return true;
                if (bot->GetHealthPercent() < 45.0f && trySelf(871 /*Shield Wall*/)) return true;
                break;
            case CLASS_DRUID:
                if (trySelf(22812 /*Barkskin*/)) return true;
                if (bot->GetHealthPercent() < 50.0f && trySelf(22842 /*Frenzied Regeneration*/)) return true;
                break;
            case CLASS_PALADIN:
                if (bot->GetHealthPercent() < 45.0f && !bot->HasAura(25771 /*Forbearance*/) && trySelf(498 /*Divine Protection*/)) return true;
                break;
            default:
                break;
            }
            return false;
        }
    }

    BossEncounterRegistry& BossEncounterRegistry::Instance()
    {
        static BossEncounterRegistry instance;
        return instance;
    }

    void BossEncounterRegistry::EnsureInitialized()
    {
        std::call_once(m_initOnce, [this]()
        {
            RegisterClassicDungeonEncounters();
            sLog.outString("[BossEncounterDriver] Registered %zu declarative boss specs across %zu maps.",
                m_specs.size(), m_mapsWithSpecs.size());
        });
    }

    void BossEncounterRegistry::RegisterSpec(BossEncounterSpec spec)
    {
        if (!spec.bossEntry)
            return;

        uint64 const key = MakeKey(spec.mapId, spec.bossEntry);
        auto it = m_specIndexByKey.find(key);
        if (it != m_specIndexByKey.end())
        {
            m_specs[it->second] = std::move(spec);
        }
        else
        {
            size_t const idx = m_specs.size();
            m_specs.push_back(std::move(spec));
            m_specIndexByKey[key] = idx;
        }

        BossEncounterSpec const& stored = m_specs[m_specIndexByKey[key]];
        m_mapsWithSpecs.insert(stored.mapId);
        if (stored.mapId == 0 || stored.mapId == 1)
            m_worldBossKeys.insert(key);
    }

    void BossEncounterRegistry::RegisterConditionalAvoidDpsRule(ConditionalAvoidDpsRule rule)
    {
        if (!rule.avoidEntry || rule.whileAliveEntries.empty())
            return;
        m_avoidDpsByMap[rule.mapId].push_back(std::move(rule));
    }

    void BossEncounterRegistry::RegisterSpecialHealTargetRule(SpecialHealTargetRule rule)
    {
        if (!rule.creatureEntry)
            return;
        m_specialHealRules.push_back(std::move(rule));
    }

    void BossEncounterRegistry::RegisterOverworldMobExclusionRule(OverworldMobExclusionRule rule)
    {
        if (!rule.bossEntry)
            return;
        m_overworldExclusionsByMap[rule.mapId].push_back(std::move(rule));
    }

    BossEncounterSpec const* BossEncounterRegistry::FindSpec(uint32 mapId, uint32 bossEntry) const
    {
        auto it = m_specIndexByKey.find(MakeKey(mapId, bossEntry));
        if (it == m_specIndexByKey.end())
            return nullptr;
        return &m_specs[it->second];
    }

    bool BossEncounterRegistry::HasSpecsForMap(uint32 mapId) const
    {
        return m_mapsWithSpecs.find(mapId) != m_mapsWithSpecs.end();
    }

    bool BossEncounterRegistry::IsRegisteredWorldBoss(uint32 mapId, uint32 entry) const
    {
        return m_worldBossKeys.find(MakeKey(mapId, entry)) != m_worldBossKeys.end();
    }

    bool BossEncounterRegistry::ShouldHoldOffense(PlayerbotAI* ai, Unit const* target) const
    {
        if (!ai)
            return false;
        BossEncounterSpec const* spec = ai->GetActiveEncounter();
        if (!spec)
            return false;
        if (spec->requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
            return false;

        Unit const* boss = ai->GetActiveEncounterBoss();
        if (target && !spec->protectedFriendlyEntries.empty())
        {
            uint32 const tEntry = target->GetEntry();
            for (uint32 prot : spec->protectedFriendlyEntries)
            {
                if (tEntry == prot)
                    return true;
            }
        }
        if (target && !spec->holdOffenseAuras.empty() && EncounterPrimitives::HasAnyAura(target, spec->holdOffenseAuras))
            return true;
        if (boss && !spec->holdOffenseAuras.empty() && (!target || target == boss) && EncounterPrimitives::HasAnyAura(boss, spec->holdOffenseAuras))
            return true;
        if (boss && spec->blockOffenseOnEvade && IsEvadeConditionActive(boss, *spec))
            return true;
        return false;
    }

    bool BossEncounterRegistry::ShouldWandOnly(PlayerbotAI* ai, Unit const* target) const
    {
        if (!ai)
            return false;
        BossEncounterSpec const* spec = ai->GetActiveEncounter();
        if (!spec || spec->wandOnlyAuras.empty())
            return false;
        if (spec->requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
            return false;

        if (target && EncounterPrimitives::HasAnyAura(target, spec->wandOnlyAuras))
            return true;
        Unit const* boss = ai->GetActiveEncounterBoss();
        if (boss && (!target || target == boss) && EncounterPrimitives::HasAnyAura(boss, spec->wandOnlyAuras))
            return true;
        return false;
    }

    bool BossEncounterRegistry::ShouldAvoidDpsTarget(PlayerbotAI* ai, Unit const* target) const
    {
        if (!ai || !target)
            return false;
        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld())
            return false;

        uint32 const entry = target->GetEntry();
        uint32 const mapId = bot->GetMapId();

        // 1. Check active encounter's avoidDpsEntries & protectedFriendlyEntries
        if (BossEncounterSpec const* spec = ai->GetActiveEncounter())
        {
            if (!spec->requireClassicRaidMechanics || sPlayerbotAIConfig.classicRaidMechanics)
            {
                for (uint32 e : spec->protectedFriendlyEntries)
                {
                    if (e == entry)
                        return true;
                }
                if (!ai->IsTank(bot))
                {
                    for (uint32 e : spec->avoidDpsEntries)
                    {
                        if (e == entry)
                            return true;
                    }
                }
            }
        }

        // 2. Check map-level conditional DPS avoidance rules (e.g. MC Core Rager / Majordomo Executus)
        auto it = m_avoidDpsByMap.find(mapId);
        if (it == m_avoidDpsByMap.end())
            return false;

        AiObjectContext* context = ai->GetAiObjectContext();
        if (!context)
            return false;

        bool const botIsTank = ai->IsTank(bot);
        for (ConditionalAvoidDpsRule const& rule : it->second)
        {
            if (rule.avoidEntry != entry)
                continue;
            if (rule.requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
                continue;
            if (rule.tanksExempt && botIsTank)
                continue;

            std::list<ObjectGuid> const& allAttackers = context->GetValue<std::list<ObjectGuid>>("attackers")->Get();
            for (ObjectGuid const& guid : allAttackers)
            {
                Unit* u = ai->GetUnit(guid);
                if (!u || !u->IsInWorld() || u->GetMapId() != mapId || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                    continue;
                uint32 const otherEntry = u->GetEntry();
                for (uint32 reqAlive : rule.whileAliveEntries)
                {
                    if (otherEntry == reqAlive)
                        return true;
                }
            }
        }
        return false;
    }

    Unit* BossEncounterRegistry::FindKillableFallbackTarget(PlayerbotAI* ai) const
    {
        if (!ai)
            return nullptr;
        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld())
            return nullptr;

        uint32 const mapId = bot->GetMapId();
        AiObjectContext* context = ai->GetAiObjectContext();
        if (!context)
            return nullptr;

        Unit* bestPossible = nullptr;
        std::list<ObjectGuid> const& possible = context->GetValue<std::list<ObjectGuid>>("possible attack targets")->Get();
        for (ObjectGuid const& guid : possible)
        {
            Unit* u = ai->GetUnit(guid);
            if (!u || !u->IsInWorld() || u->GetMapId() != mapId || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                continue;
            if (ShouldAvoidDpsTarget(ai, u) || PossibleAttackTargetsValue::IsImmuneToDamage(u, bot))
                continue;
            if (!bestPossible || u->GetHealth() < bestPossible->GetHealth())
                bestPossible = u;
        }
        if (bestPossible)
            return bestPossible;

        // If a conditional avoid-DPS rule allows breaking CC on required alive adds when no other target exists
        // (e.g. Polymorphed Flamewaker Healers alongside unkillable Majordomo), pick lowest GUID consistently.
        auto it = m_avoidDpsByMap.find(mapId);
        if (it == m_avoidDpsByMap.end())
            return nullptr;

        Unit* bestCcAdd = nullptr;
        std::list<ObjectGuid> const& allAttackers = context->GetValue<std::list<ObjectGuid>>("attackers")->Get();
        for (ConditionalAvoidDpsRule const& rule : it->second)
        {
            if (!rule.allowCcBreakFallback)
                continue;
            if (rule.requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
                continue;

            for (ObjectGuid const& guid : allAttackers)
            {
                Unit* u = ai->GetUnit(guid);
                if (!u || !u->IsInWorld() || u->GetMapId() != mapId || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                    continue;
                uint32 const e = u->GetEntry();
                bool matches = false;
                for (uint32 reqAlive : rule.whileAliveEntries)
                {
                    if (e == reqAlive)
                    {
                        matches = true;
                        break;
                    }
                }
                if (!matches || PossibleAttackTargetsValue::IsImmuneToDamage(u, bot))
                    continue;
                if (!bestCcAdd || u->GetObjectGuid() < bestCcAdd->GetObjectGuid())
                    bestCcAdd = u;
            }
        }
        return bestCcAdd;
    }

    Unit* BossEncounterRegistry::GetPriorityAddTarget(PlayerbotAI* ai) const
    {
        if (!ai)
            return nullptr;
        Player* bot = ai->GetBot();
        BossEncounterSpec const* spec = ai->GetActiveEncounter();
        if (!bot || !bot->IsInWorld() || !spec || spec->priorityAddEntries.empty())
            return nullptr;
        if (spec->requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
            return nullptr;

        AiObjectContext* context = ai->GetAiObjectContext();
        if (context)
        {
            Unit* best = nullptr;
            std::list<ObjectGuid> const& attackers = context->GetValue<std::list<ObjectGuid>>("attackers")->Get();
            for (ObjectGuid const& guid : attackers)
            {
                Unit* u = ai->GetUnit(guid);
                if (!u || !u->IsInWorld() || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                    continue;
                if (PossibleAttackTargetsValue::IsImmuneToDamage(u, bot))
                    continue;
                uint32 const e = u->GetEntry();
                bool matches = false;
                for (uint32 prio : spec->priorityAddEntries)
                {
                    if (e == prio) { matches = true; break; }
                }
                if (!matches)
                    continue;
                if (!best || u->GetHealth() < best->GetHealth())
                    best = u;
            }
            if (best)
                return best;
        }

        Creature* nearby = EncounterPrimitives::FindNearestByEntries(bot, spec->priorityAddEntries, 45.0f, true, true);
        if (nearby && !sServerFacade.IsFriendlyTo(nearby, bot) && !PossibleAttackTargetsValue::IsImmuneToDamage(nearby, bot))
            return nearby;

        return nullptr;
    }

    bool BossEncounterRegistry::IsSpecialCharmedTankHealTarget(uint32 mapId, uint32 creatureEntry) const
    {
        if (!creatureEntry)
            return false;

        for (SpecialHealTargetRule const& rule : m_specialHealRules)
        {
            if (!rule.charmedTankTarget || rule.creatureEntry != creatureEntry)
                continue;
            if (rule.mapId != 0 && rule.mapId != mapId)
                continue;
            if (rule.requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
                continue;
            return true;
        }
        return false;
    }

    void BossEncounterRegistry::CollectSpecialHealTargets(PlayerbotAI* ai, std::vector<Unit*>& outTargets) const
    {
        if (!ai)
            return;
        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported())
            return;

        uint32 const mapId = bot->GetMapId();
        float const range = sPlayerbotAIConfig.sightDistance;

        auto pushUnique = [&](Creature* c, bool requireInCombat)
        {
            if (!c || !c->IsInWorld() || !sServerFacade.IsAlive(c) || sServerFacade.IsHostileTo(bot, c))
                return;
            if (requireInCombat && !c->IsInCombat())
                return;
            if (std::find(outTargets.begin(), outTargets.end(), static_cast<Unit*>(c)) == outTargets.end())
                outTargets.push_back(c);
        };

        // 1. Map-level friendly special heal rules (e.g. AQ20 General Andorov)
        for (SpecialHealTargetRule const& rule : m_specialHealRules)
        {
            if (rule.charmedTankTarget)
                continue;
            if (rule.mapId != mapId)
                continue;
            if (rule.requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
                continue;

            if (Creature* c = EncounterPrimitives::FindCreatureByEntry(bot, rule.creatureEntry, range, true, rule.requireInCombat))
                pushUnique(c, rule.requireInCombat);
        }

        // 2. Active encounter's specialHealEntries
        if (BossEncounterSpec const* spec = ai->GetActiveEncounter(); spec && !spec->specialHealEntries.empty())
        {
            if (!spec->requireClassicRaidMechanics || sPlayerbotAIConfig.classicRaidMechanics)
            {
                if (Creature* c = EncounterPrimitives::FindNearestByEntries(bot, spec->specialHealEntries, range, true, false))
                    pushUnique(c, false);
            }
        }
    }

    Unit* BossEncounterRegistry::GetSpecialHealTarget(PlayerbotAI* ai) const
    {
        std::vector<Unit*> targets;
        CollectSpecialHealTargets(ai, targets);
        Unit* best = nullptr;
        for (Unit* u : targets)
        {
            if (!best || u->GetHealthPercent() < best->GetHealthPercent())
                best = u;
        }
        return best;
    }

    bool BossEncounterRegistry::ShouldSuppressDispel(PlayerbotAI* ai, uint32 auraId) const
    {
        if (!ai || !auraId)
            return false;
        BossEncounterSpec const* spec = ai->GetActiveEncounter();
        if (!spec || spec->suppressDispelAuras.empty())
            return false;
        if (spec->requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
            return false;

        for (uint32 suppressed : spec->suppressDispelAuras)
        {
            if (suppressed == auraId)
                return true;
        }
        return false;
    }

    bool BossEncounterRegistry::ShouldExcludeOverworldMob(PlayerbotAI* ai, Unit const* target) const
    {
        if (!ai || !target)
            return false;
        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld())
            return false;

        auto it = m_overworldExclusionsByMap.find(bot->GetMapId());
        if (it == m_overworldExclusionsByMap.end())
            return false;

        if (ai->HasActivePlayerMaster())
            return false;

        bool const isRaidGroup = bot->GetGroup() && bot->GetGroup()->IsRaidGroup();
        uint32 const targetEntry = target->GetEntry();

        for (OverworldMobExclusionRule const& rule : it->second)
        {
            if (rule.excludeNonRaidSoloAndParty && isRaidGroup)
                continue;
            if (target->GetVictim() == bot)
                continue;
            if (rule.isAliveFn && !rule.isAliveFn())
                continue;

            if (targetEntry == rule.bossEntry)
                return true;
            if (rule.isWithinAvoidFn && rule.isWithinAvoidFn(WorldPosition(const_cast<Unit*>(target))))
                return true;
        }
        return false;
    }

    // -------------------------------------------------------------------------
    // BossEncounterTrigger / BossEncounterAction / BossEncounterMultiplier
    // -------------------------------------------------------------------------

    bool BossEncounterTrigger::IsActive()
    {
        if (!bot || !bot->IsInWorld() || !sServerFacade.IsAlive(bot) || !bot->IsInCombat())
            return false;

        BossEncounterSpec const* spec = ai->GetActiveEncounter();
        if (!spec)
            return false;
        if (spec->requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
            return false;

        Unit* boss = ai->GetActiveEncounterBoss();
        if (!boss || !boss->IsInWorld() || !sServerFacade.IsAlive(boss))
            return false;

        // 1. Evade cast/aura
        if (IsEvadeConditionActive(boss, *spec))
        {
            if (spec->evadeRadius > 0.0f && bot->GetDistance(boss) < spec->evadeRadius)
                return true;
            if (spec->recallPetOnEvade && bot->GetPet() && sServerFacade.IsAlive(bot->GetPet()))
                return true;
        }

        // 2. Priority interrupt on boss or adds
        if (!spec->interruptSpells.empty())
        {
            if (EncounterPrimitives::IsCastingAnySpell(boss, spec->interruptSpells))
                return true;
            std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
            for (ObjectGuid const& guid : attackers)
            {
                if (Unit* u = ai->GetUnit(guid); u && u != boss && EncounterPrimitives::IsCastingAnySpell(u, spec->interruptSpells))
                    return true;
            }
        }

        // 3. Mind control teammate
        if ((spec->flags & ENC_HAS_MIND_CONTROL) && bot->GetGroup())
        {
            for (GroupReference* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m != bot && m->IsInWorld() && sServerFacade.IsAlive(m) &&
                    m->GetMapId() == bot->GetMapId() && (m->HasCharmer() || sServerFacade.IsHostileTo(bot, m)))
                    return true;
            }
        }

        // 4. Snap taunt on threat drop
        if ((spec->flags & ENC_SNAP_TAUNT_ON_THREAT_DROP) && ai->IsTank(bot) && boss->GetVictim() && boss->GetVictim() != bot)
            return true;

        // 5. Fear counter (strictly gated on cooldown & active need so idle ticks don't claim slot #1)
        if (spec->flags & ENC_HAS_FEAR)
        {
            if (bot->getClass() == CLASS_PRIEST && ai->HasSpell(6346) && sServerFacade.IsSpellReady(bot, 6346))
            {
                bool needsWard = !bot->HasAura(6346);
                if (!needsWard)
                {
                    if (SquadBlackboard* squad = ai->GetSquadBlackboard())
                    {
                        if (ObjectGuid tankGuid = squad->GetPrimaryTankGuid())
                        {
                            if (Unit* tank = ai->GetUnit(tankGuid); tank && tank->IsInWorld() && sServerFacade.IsAlive(tank) && !tank->HasAura(6346))
                                needsWard = true;
                        }
                    }
                    else if (Unit* v = boss->GetVictim(); v && v->IsPlayer() && !v->HasAura(6346))
                    {
                        needsWard = true;
                    }
                }
                if (needsWard)
                    return true;
            }
            if (bot->getClass() == CLASS_SHAMAN && ai->HasSpell(8143) && sServerFacade.IsSpellReady(bot, 8143) &&
                !EncounterPrimitives::HasCreatureInRange(bot, 5913 /*Tremor Totem*/, 28.0f, true, false))
                return true;
            if (bot->getClass() == CLASS_WARRIOR && ai->HasSpell(18499) && !bot->HasAura(18499) && sServerFacade.IsSpellReady(bot, 18499))
                return true;
            if (bot->isFeared() && ai->HasSpell(7744) && sServerFacade.IsSpellReady(bot, 7744))
                return true;
        }

        // 6. Frenzy Tranq Shot
        if ((spec->flags & ENC_HAS_FRENZY_TRANQ) && bot->getClass() == CLASS_HUNTER &&
            ai->HasSpell(19801) && sServerFacade.IsSpellReady(bot, 19801))
        {
            for (auto const& pair : boss->GetSpellAuraHolderMap())
            {
                if (pair.second && !pair.second->IsPassive() && pair.second->GetSpellProto() &&
                    pair.second->GetSpellProto()->Dispel == DISPEL_ENRAGE)
                    return true;
            }
        }

        // 7. Priority dispel / decurse (only for classes capable of dispelling that DispelType)
        uint32 const dispelMask = spec->dispelTypeMask | ((spec->flags & ENC_DECURSE_PRIORITY) ? (1u << DISPEL_CURSE) : 0u);
        if (dispelMask != 0)
        {
            uint8 const cls = bot->getClass();
            auto canDispelType = [&](DispelType dt) -> bool
            {
                switch (dt)
                {
                case DISPEL_MAGIC:   return cls == CLASS_PRIEST || cls == CLASS_PALADIN;
                case DISPEL_CURSE:   return cls == CLASS_MAGE || cls == CLASS_DRUID;
                case DISPEL_DISEASE: return cls == CLASS_PRIEST || cls == CLASS_PALADIN || cls == CLASS_SHAMAN;
                case DISPEL_POISON:  return cls == CLASS_PALADIN || cls == CLASS_DRUID || cls == CLASS_SHAMAN;
                default:             return false;
                }
            };

            static DispelType const kTypes[] = { DISPEL_CURSE, DISPEL_MAGIC, DISPEL_POISON, DISPEL_DISEASE };
            for (DispelType dt : kTypes)
            {
                if (!(dispelMask & (1u << dt)) || !canDispelType(dt))
                    continue;
                if (EncounterPrimitives::FindGroupMemberNeedingDispel(
                        ai, dt,
                        spec->priorityDispelAuras.empty() ? nullptr : spec->priorityDispelAuras.data(),
                        spec->priorityDispelAuras.size(),
                        spec->suppressDispelAuras.empty() ? nullptr : spec->suppressDispelAuras.data(),
                        spec->suppressDispelAuras.size(),
                        spec->dispelTankFirst))
                    return true;
            }
        }

        // 8. Priority purge
        if (!spec->purgeAuras.empty() &&
            (bot->getClass() == CLASS_SHAMAN || bot->getClass() == CLASS_PRIEST) &&
            EncounterPrimitives::HasAnyAura(boss, spec->purgeAuras))
            return true;

        // 9. Root / snare freedom (gated on actual root/snare + cooldown readiness)
        if (spec->flags & ENC_FREEDOM_ON_ROOT)
        {
            auto isRootOrSnare = [](Unit const* u) -> bool
            {
                return u && (u->isInRoots() || u->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED));
            };
            bool const palFreedomReady = (bot->getClass() == CLASS_PALADIN && ai->HasSpell(1044) && sServerFacade.IsSpellReady(bot, 1044));
            if (isRootOrSnare(bot))
            {
                if (palFreedomReady ||
                    (ai->HasSpell(20589) && sServerFacade.IsSpellReady(bot, 20589)) ||
                    (bot->isInRoots() && bot->getClass() == CLASS_MAGE && ai->HasSpell(1953) && sServerFacade.IsSpellReady(bot, 1953)))
                    return true;
            }
            if (palFreedomReady && bot->GetGroup())
            {
                for (GroupReference* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (m && m != bot && m->IsInWorld() && sServerFacade.IsAlive(m) &&
                        m->GetMapId() == bot->GetMapId() && bot->IsWithinDistInMap(m, 30.0f) && isRootOrSnare(m))
                        return true;
                }
            }
        }

        // 10. Flank cleave/breath
        if ((spec->flags & ENC_FLANK_CLEAVE_OR_BREATH) && !ai->IsTank(bot) && boss->GetVictim() != bot &&
            boss->IsWithinDistInMap(bot, 15.0f) && boss->HasInArc(bot, M_PI_F * 2.0f / 3.0f))
            return true;

        // 11. Spread from allies
        if (spec->spreadRadius > 0.0f && !ai->IsTank(bot) && bot->GetGroup())
        {
            for (GroupReference* ref = bot->GetGroup()->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m != bot && m->IsInWorld() && sServerFacade.IsAlive(m) &&
                    m->GetMapId() == bot->GetMapId() && bot->GetDistance(m) < spec->spreadRadius)
                    return true;
            }
        }

        // 12. Priority add switch
        if (!spec->priorityAddEntries.empty() && !ai->IsTank(bot))
        {
            if (Unit* add = sBossEncounterDriver.GetPriorityAddTarget(ai))
            {
                if (AI_VALUE(ObjectGuid, "current target") != add->GetObjectGuid())
                    return true;
            }
        }

        // 13. Enrage mitigation (only when boss is enraged or tank HP <= 60% and a mitigation CD is ready)
        if ((spec->flags & ENC_ENRAGE_MITIGATION) && ai->IsTank(bot) && boss->GetVictim() == bot)
        {
            bool bossEnraged = false;
            for (auto const& pair : boss->GetSpellAuraHolderMap())
            {
                if (pair.second && !pair.second->IsPassive() && pair.second->GetSpellProto() &&
                    pair.second->GetSpellProto()->Dispel == DISPEL_ENRAGE)
                {
                    bossEnraged = true;
                    break;
                }
            }
            if (bossEnraged || bot->GetHealthPercent() <= 60.0f)
            {
                auto cdReady = [&](uint32 spId) { return ai->HasSpell(spId) && !bot->HasAura(spId) && sServerFacade.IsSpellReady(bot, spId); };
                if (cdReady(2565) || (bot->GetHealthPercent() < 55.0f && cdReady(12975)) ||
                    (bot->GetHealthPercent() < 45.0f && cdReady(871)) || cdReady(22812) ||
                    (bot->GetHealthPercent() < 50.0f && cdReady(22842)) ||
                    (bot->GetHealthPercent() < 45.0f && !bot->HasAura(25771) && cdReady(498)))
                    return true;
            }
        }

        // 14. Snare runners (only when an unsnared hostile attacker is actually fleeing)
        if (spec->flags & ENC_SNARE_RUNNERS)
        {
            std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
            for (ObjectGuid const& guid : attackers)
            {
                Unit* u = ai->GetUnit(guid);
                if (!u || !u->IsInWorld() || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                    continue;
                if (u->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED) || u->isInRoots())
                    continue;
                MovementGeneratorType const mt = u->GetMotionMaster()->GetCurrentMovementGeneratorType();
                if (u->hasUnitState(UNIT_STAT_FLEEING) || mt == FLEEING_MOTION_TYPE || mt == TIMED_FLEEING_MOTION_TYPE)
                    return true;
            }
        }

        if (spec->customTick != nullptr)
            return true;

        return false;
    }

    bool BossEncounterAction::isUseful()
    {
        return bot && bot->IsInWorld() && sServerFacade.IsAlive(bot) && bot->IsInCombat() && ai->GetActiveEncounter() != nullptr;
    }

    bool BossEncounterAction::Execute(Event& /*event*/)
    {
        BossEncounterSpec const* spec = ai->GetActiveEncounter();
        Unit* boss = ai->GetActiveEncounterBoss();
        if (!spec || !boss || !boss->IsInWorld() || !sServerFacade.IsAlive(boss))
            return false;
        if (spec->requireClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
            return false;

        // 1. Evade & Pet Recall
        bool const evadeActive = IsEvadeConditionActive(boss, *spec);
        if (evadeActive)
        {
            if (spec->recallPetOnEvade)
                EncounterPrimitives::TryPetRecall(ai, boss, std::max(spec->evadeRadius, 15.0f));
            if (spec->evadeRadius > 0.0f && EncounterPrimitives::TryEvadeRadius(ai, boss, spec->evadeRadius))
                return true;
        }
        else if (spec->recallPetOnEvade)
        {
            if (Pet* pet = bot->GetPet(); pet && pet->IsInWorld() && sServerFacade.IsAlive(pet) &&
                pet->AI() && pet->AI()->GetReactState() == REACT_PASSIVE)
            {
                pet->AI()->SetReactState(REACT_DEFENSIVE);
                if (CharmInfo* ci = pet->GetCharmInfo())
                    ci->SetIsRetreating(false);
            }
        }

        // 2. Break Mind Control
        if ((spec->flags & ENC_HAS_MIND_CONTROL) && EncounterPrimitives::TryBreakMindControl(ai, spec->mcDamageStopPct))
            return true;

        // 3. Snap Taunt on threat drop
        if ((spec->flags & ENC_SNAP_TAUNT_ON_THREAT_DROP) && EncounterPrimitives::TrySnapTaunt(ai, boss, false))
            return true;

        // 4. Priority Interrupt (boss first, then adds)
        if (!spec->interruptSpells.empty())
        {
            if (EncounterPrimitives::TryPriorityInterrupt(ai, boss, spec->interruptSpells))
                return true;

            std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
            for (ObjectGuid const& guid : attackers)
            {
                if (Unit* u = ai->GetUnit(guid); u && u != boss && EncounterPrimitives::TryPriorityInterrupt(ai, u, spec->interruptSpells))
                    return true;
            }
        }

        // 5. Fear Counter
        if ((spec->flags & ENC_HAS_FEAR) && EncounterPrimitives::TryFearCounter(ai, boss))
            return true;

        // 6. Tranquilizing Shot
        if ((spec->flags & ENC_HAS_FRENZY_TRANQ) && EncounterPrimitives::TryTranqShot(ai, boss, true))
            return true;

        // 7. Tank Enrage Mitigation
        if ((spec->flags & ENC_ENRAGE_MITIGATION) && TryTankEnrageMitigation(ai, bot, boss))
            return true;

        // 8. Freedom on Root
        if ((spec->flags & ENC_FREEDOM_ON_ROOT) && EncounterPrimitives::TryFreedomOnRoot(ai))
            return true;

        // 9. Priority Defensive Dispel / Decurse
        uint32 const dispelMask = spec->dispelTypeMask | ((spec->flags & ENC_DECURSE_PRIORITY) ? (1u << DISPEL_CURSE) : 0u);
        if (dispelMask != 0)
        {
            static DispelType const kTypes[] = { DISPEL_CURSE, DISPEL_MAGIC, DISPEL_POISON, DISPEL_DISEASE };
            for (DispelType dt : kTypes)
            {
                if (!(dispelMask & (1u << dt)))
                    continue;
                Unit* dispelTarget = EncounterPrimitives::FindGroupMemberNeedingDispel(
                    ai, dt,
                    spec->priorityDispelAuras.empty() ? nullptr : spec->priorityDispelAuras.data(),
                    spec->priorityDispelAuras.size(),
                    spec->suppressDispelAuras.empty() ? nullptr : spec->suppressDispelAuras.data(),
                    spec->suppressDispelAuras.size(),
                    spec->dispelTankFirst);
                if (dispelTarget && EncounterPrimitives::TryPriorityDispel(ai, dispelTarget, dt, spec->suppressDispelAuras))
                    return true;
            }
        }

        // 10. Priority Offensive Purge
        if (!spec->purgeAuras.empty())
        {
            if (EncounterPrimitives::TryPriorityPurge(ai, boss, spec->purgeAuras))
                return true;

            std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
            for (ObjectGuid const& guid : attackers)
            {
                if (Unit* u = ai->GetUnit(guid); u && u != boss && EncounterPrimitives::TryPriorityPurge(ai, u, spec->purgeAuras))
                    return true;
            }
        }

        // 11. Spread From Allies
        if (spec->spreadRadius > 0.0f && !ai->IsTank(bot) && EncounterPrimitives::TrySpreadFromAllies(ai, spec->spreadRadius, boss))
            return true;

        // 12. Flank Boss (cleave / breath avoidance for non-tanks)
        if ((spec->flags & ENC_FLANK_CLEAVE_OR_BREATH) && EncounterPrimitives::TryFlankBoss(ai, boss))
            return true;

        // 13. Snare Runners
        if (spec->flags & ENC_SNARE_RUNNERS)
        {
            std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
            for (ObjectGuid const& guid : attackers)
            {
                Unit* u = ai->GetUnit(guid);
                if (!u || !u->IsInWorld() || !sServerFacade.IsAlive(u) || sServerFacade.IsFriendlyTo(u, bot))
                    continue;
                MovementGeneratorType const mt = u->GetMotionMaster()->GetCurrentMovementGeneratorType();
                if (u->hasUnitState(UNIT_STAT_FLEEING) || mt == FLEEING_MOTION_TYPE || mt == TIMED_FLEEING_MOTION_TYPE)
                {
                    if (EncounterPrimitives::TrySnareRunner(ai, u))
                        return true;
                }
            }
        }

        // 14. Priority Add Switch
        if (!spec->priorityAddEntries.empty() && !ai->IsTank(bot))
        {
            if (Unit* add = sBossEncounterDriver.GetPriorityAddTarget(ai))
            {
                if (EncounterPrimitives::TrySwitchTarget(ai, add))
                    return true;
            }
        }

        // 15. Bespoke Custom Tick Hook (e.g. Moira, Thermaplugg bombs, Jandice illusions, Sneed, Azuregos)
        if (spec->customTick && spec->customTick(ai, boss, *spec))
            return true;

        return false;
    }

    float BossEncounterMultiplier::GetValue(Action* action)
    {
        if (!action)
            return 1.0f;

        // Fast O(1) null check — zero overhead for all trash pulls and overworld bots.
        BossEncounterSpec const* spec = ai->GetActiveEncounter();
        if (!spec)
            return 1.0f;

        if (IsNonOffensiveUtilityAction(action))
            return 1.0f;

        Unit* curTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (sBossEncounterDriver.ShouldHoldOffense(ai, curTarget))
        {
            if (action->getThreatType() != ActionThreatType::ACTION_THREAT_NONE ||
                dynamic_cast<CastSpellAction*>(action) != nullptr ||
                IsWandOrAutoShootAction(action))
                return 0.0f;
        }

        if (sBossEncounterDriver.ShouldWandOnly(ai, curTarget))
        {
            if (IsWandOrAutoShootAction(action))
                return 1.0f;
            if (CastSpellAction* spellAct = dynamic_cast<CastSpellAction*>(action))
            {
                if (uint32 const spId = spellAct->GetSpellID())
                {
                    if (SpellEntry const* sp = sSpellTemplate.LookupEntry<SpellEntry>(spId))
                    {
                        if (sp->School == SPELL_SCHOOL_NORMAL || IsPositiveSpell(sp->Id))
                            return 1.0f;
                    }
                }
                if (action->getThreatType() != ActionThreatType::ACTION_THREAT_NONE)
                    return 0.0f;
            }
        }

        return 1.0f;
    }
}
