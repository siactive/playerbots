#include "playerbot/playerbot.h"
#include "NaxxramasDungeonTriggers.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <vector>

using namespace ai;

namespace
{
    constexpr uint32 NAXX_MAP_ID = 533;
    constexpr uint32 NAXX_ENC_IN_PROGRESS = 1;
    constexpr uint32 NAXX_ENC_DONE = 3;
    constexpr uint32 NAXX_ENC_SPECIAL = 4;

    enum NaxxTypeIds : uint32
    {
        NAXX_TYPE_ANUB_REKHAN   = 0,
        NAXX_TYPE_FAERLINA      = 1,
        NAXX_TYPE_MAEXXNA       = 2,
        NAXX_TYPE_NOTH          = 3,
        NAXX_TYPE_HEIGAN        = 4,
        NAXX_TYPE_LOATHEB       = 5,
        NAXX_TYPE_RAZUVIOUS     = 6,
        NAXX_TYPE_GOTHIK        = 7,
        NAXX_TYPE_FOUR_HORSEMEN = 8,
        NAXX_TYPE_PATCHWERK     = 9,
        NAXX_TYPE_GROBBULUS     = 10,
        NAXX_TYPE_GLUTH         = 11,
        NAXX_TYPE_THADDIUS      = 12,
        NAXX_TYPE_SAPPHIRON     = 13,
        NAXX_TYPE_KELTHUZAD     = 14,
    };

    enum NaxxEntryIds : uint32
    {
        NPC_ANUB_REKHAN       = 15956,
        NPC_CRYPT_GUARD       = 16573,
        NPC_CORPSE_SCARAB     = 16698,
        NPC_FAERLINA          = 15953,
        NPC_FOLLOWER          = 16505,
        NPC_WORSHIPPER        = 16506,
        NPC_MAEXXNA           = 15952,
        NPC_WEB_WRAP          = 16486,
        NPC_SPIDERLING        = 17055,
        NPC_NOTH              = 15954,
        NPC_PLAGUED_GUARDIAN  = 16981,
        NPC_PLAGUED_CONSTRUCT = 16982,
        NPC_PLAGUED_CHAMPION  = 16983,
        NPC_PLAGUED_WARRIOR   = 16984,
        NPC_HEIGAN            = 15936,
        NPC_PLAGUE_WAVE       = 17293,
        NPC_LOATHEB           = 16011,
        NPC_SPORE             = 16286,
        NPC_RAZUVIOUS         = 16061,
        NPC_UNDERSTUDY        = 16803,
        NPC_GOTHIK            = 16060,
        NPC_MOGRAINE          = 16062,
        NPC_ZELIEK            = 16063,
        NPC_THANE             = 16064,
        NPC_BLAUMEUX          = 16065,
        NPC_PATCHWERK         = 16028,
        NPC_GROBBULUS         = 15931,
        NPC_FALLOUT_SLIME     = 16290,
        NPC_POISON_CLOUD      = 16363,
        NPC_GLUTH             = 15932,
        NPC_ZOMBIE_CHOW       = 16360,
        NPC_THADDIUS          = 15928,
        NPC_STALAGG           = 15929,
        NPC_FEUGEN            = 15930,
        NPC_SAPPHIRON         = 15989,
        NPC_BLIZZARD          = 16474,
        NPC_KELTHUZAD         = 15990,
        NPC_SOLDIER_FROZEN    = 16427,
        NPC_UNSTOPPABLE_ABOM  = 16428,
        NPC_SOUL_WEAVER       = 16429,
        NPC_GUARDIAN_ICECROWN = 16441,
        NPC_SHADOW_FISSURE    = 16129,
        NPC_LIVING_POISON     = 16027,

        GO_GOTHIK_COMBAT_GATE = 181170,
        GO_ICEBLOCK           = 181247,
    };

    enum NaxxSpellIds : uint32
    {
        SPELL_LOCUST_SWARM       = 28785,
        SPELL_RAIN_OF_FIRE       = 28794,
        SPELL_FAERLINA_ENRAGE    = 28798,
        SPELL_MIND_CONTROL       = 10912,
        SPELL_WIDOWS_EMBRACE     = 28732,
        SPELL_NECROTIC_POISON    = 28776,
        SPELL_CURSE_PLAGUEBRING  = 29213,
        SPELL_CRIPPLE            = 29212,
        SPELL_NOTH_IMMUNE_ALL    = 29230,
        SPELL_DECREPIT_FEVER     = 29998,
        SPELL_PLAGUE_CLOUD       = 29350,
        SPELL_PLAGUE_WAVE_SLOW   = 29351,
        SPELL_PLAGUE_WAVE_FAST   = 30114,
        SPELL_CORRUPTED_MIND_PR  = 29185,
        SPELL_CORRUPTED_MIND_DR  = 29194,
        SPELL_CORRUPTED_MIND_PA  = 29196,
        SPELL_CORRUPTED_MIND_SH  = 29198,
        SPELL_INEVITABLE_DOOM    = 29204,
        SPELL_FUNGAL_BLOOM       = 29232,
        SPELL_SHIELD_WALL_ADD    = 29061,
        SPELL_MARK_KORTHAZZ      = 28832,
        SPELL_MARK_BLAUMEUX      = 28833,
        SPELL_MARK_MOGRAINE      = 28834,
        SPELL_MARK_ZELIEK        = 28835,
        SPELL_MUTATING_INJECTION = 28169,
        SPELL_MORTAL_WOUND       = 25646,
        SPELL_GLUTH_FRENZY       = 28371,
        SPELL_TRANQUILIZING_SHOT = 19801,
        SPELL_DECIMATE           = 28374,
        SPELL_THADDIUS_SPAWN     = 28160,
        SPELL_POLARITY_SHIFT     = 28089,
        SPELL_POSITIVE_CHARGE    = 28059,
        SPELL_NEGATIVE_CHARGE    = 28084,
        SPELL_DRAGON_HOVER       = 18430,
        SPELL_FROST_BREATH_DUMMY = 30101,
        SPELL_FROST_BREATH       = 28524,
        SPELL_ICEBOLT            = 28522,
        SPELL_LIFE_DRAIN         = 28542,
        SPELL_KT_CHANNEL_VISUAL  = 29423,
        SPELL_KT_FROSTBOLT       = 28478,
        SPELL_KT_FROST_BLAST     = 27808,
        SPELL_KT_CHAINS          = 28410,
        SPELL_SHACKLE_R1         = 9484,
        SPELL_SHACKLE_R2         = 9485,
        SPELL_SHACKLE_R3         = 10955,
    };

    inline bool IsNaxxReady(Player* bot)
    {
        return sPlayerbotAIConfig.classicRaidMechanics &&
               bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
               bot->GetMapId() == NAXX_MAP_ID && bot->IsAlive();
    }

    uint32 GetNaxxInstanceData(Player* bot, uint32 type)
    {
        if (!bot || !bot->IsInWorld())
            return 0;
        Map* map = bot->GetMap();
        if (!map || !map->IsRaid())
            return 0;
        InstanceData const* inst = map->GetInstanceData();
        return inst ? inst->GetData(type) : 0;
    }

    bool IsCreatureCastingSpell(Unit const* unit, uint32 spellId)
    {
        if (!unit)
            return false;

        if (Spell const* s = unit->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        {
            if (s->m_spellInfo && s->m_spellInfo->Id == spellId && s->getState() != SPELL_STATE_FINISHED)
                return true;
        }
        if (Spell const* s = unit->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
        {
            if (s->m_spellInfo && s->m_spellInfo->Id == spellId && s->getState() != SPELL_STATE_FINISHED)
                return true;
        }
        return false;
    }

    template <typename Pred>
    Creature* FindBossByPred(PlayerbotAI* ai, Pred&& pred)
    {
        if (!ai)
            return nullptr;

        auto checkUnit = [&](ObjectGuid const& guid) -> Creature*
        {
            if (!guid)
                return nullptr;
            Creature* c = ai->GetCreature(guid);
            if (c && c->IsAlive() && c->IsInWorld() && pred(c->GetEntry()))
                return c;
            return nullptr;
        };

        AiObjectContext* context = ai->GetAiObjectContext();
        if (Creature* c = checkUnit(AI_VALUE(ObjectGuid, "current target")))
            return c;
        if (Creature* c = checkUnit(AI_VALUE(ObjectGuid, "tank target")))
            return c;

        std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            if (Creature* c = checkUnit(guid))
                return c;
        }
        return nullptr;
    }

    Creature* FindNaxxBoss(PlayerbotAI* ai, uint32 entry)
    {
        return FindBossByPred(ai, [entry](uint32 e) { return e == entry; });
    }

    Creature* FindNearestAliveCreature(Player* bot, uint32 entry, float maxRange)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());

        Creature* closest = nullptr;
        float bestDist = maxRange + 100.0f;
        for (Unit* u : units)
        {
            Creature* c = dynamic_cast<Creature*>(u);
            if (!c || !c->IsAlive() || !c->IsInWorld())
                continue;
            float const d = bot->GetDistance(c);
            if (d < bestDist)
            {
                bestDist = d;
                closest = c;
            }
        }
        return closest;
    }

    bool HasAnyAliveCreature(Player* bot, uint32 entry, float maxRange)
    {
        return FindNearestAliveCreature(bot, entry, maxRange) != nullptr;
    }

    bool IsPrimaryTank(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot || !ai->IsTank(bot))
            return false;

        Group* group = bot->GetGroup();
        if (!group)
            return true;

        ObjectGuid const mtGuid = group->GetMainTankGuid();
        if (mtGuid)
        {
            if (mtGuid == bot->GetObjectGuid())
                return true;

            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                    continue;
                if (member->GetObjectGuid() == mtGuid)
                    return false;
            }
        }

        Player* chosen = nullptr;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (!PlayerbotAI::IsTank(member))
                continue;
            if (member->GetObjectGuid() == group->GetLeaderGuid())
            {
                chosen = member;
                break;
            }
            if (!chosen || member->GetObjectGuid() < chosen->GetObjectGuid())
                chosen = member;
        }

        return !chosen || chosen == bot;
    }

    bool CheckMultiEntryFightStart(PlayerbotAI* ai, Player* bot, std::string const& bossStrategy, std::initializer_list<uint32> entries)
    {
        if (!ai || !bot || ai->HasStrategy(bossStrategy, BotState::BOT_STATE_COMBAT))
            return false;
        if (!bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != NAXX_MAP_ID)
            return false;

        AiObjectContext* context = ai->GetAiObjectContext();
        std::list<ObjectGuid> const& attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            Unit* attacker = ai->GetUnit(guid);
            if (!attacker)
                continue;
            uint32 const e = attacker->GetEntry();
            for (uint32 targetEntry : entries)
            {
                if (e == targetEntry)
                    return true;
            }
        }
        return false;
    }

    bool HasAnyCorruptedMind(Player* bot)
    {
        return bot->HasAura(SPELL_CORRUPTED_MIND_PR) ||
               bot->HasAura(SPELL_CORRUPTED_MIND_DR) ||
               bot->HasAura(SPELL_CORRUPTED_MIND_PA) ||
               bot->HasAura(SPELL_CORRUPTED_MIND_SH);
    }

    uint32 GetMaxMarkStacks(Unit const* unit)
    {
        if (!unit)
            return 0;
        uint32 maxStacks = 0;
        for (uint32 spellId : { SPELL_MARK_KORTHAZZ, SPELL_MARK_BLAUMEUX, SPELL_MARK_MOGRAINE, SPELL_MARK_ZELIEK })
        {
            if (SpellAuraHolder const* holder = unit->GetSpellAuraHolder(spellId))
                maxStacks = std::max(maxStacks, holder->GetStackAmount());
        }
        return maxStacks;
    }

    GameObject* FindGothikCombatGate(Player* bot)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        GameObject* gate = nullptr;
        MaNGOS::NearestGameObjectEntryInObjectRangeCheck go_check(*bot, GO_GOTHIK_COMBAT_GATE, 120.0f);
        MaNGOS::GameObjectSearcher<MaNGOS::NearestGameObjectEntryInObjectRangeCheck> searcher(gate, go_check);
        Cell::VisitGridObjects(bot, searcher, 120.0f, ai::IsInParallelBotSense());
        return gate;
    }

    bool IsGothikCentralGateOpen(Player* bot)
    {
        uint32 const data = GetNaxxInstanceData(bot, NAXX_TYPE_GOTHIK);
        if (data == NAXX_ENC_SPECIAL || data == NAXX_ENC_DONE)
            return true;
        if (GameObject* gate = FindGothikCombatGate(bot))
            return gate->GetGoState() == GO_STATE_ACTIVE;
        return false;
    }

    bool IsOnGothikLiveSide(WorldObject const* obj)
    {
        // GO 181170 Y = -3360.78; Right/Live side is Y <= -3360.78
        return obj && obj->GetPositionY() <= -3360.78f;
    }

    bool ShouldBotBeOnLiveSide(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot)
            return true;
        if (ai->IsHeal(bot))
        {
            // Deterministic even split of healers across Live and Undead sides
            uint32 idx = 0;
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !PlayerbotAI::IsHeal(m))
                        continue;
                    if (m->GetObjectGuid() < bot->GetObjectGuid())
                        ++idx;
                }
            }
            return (idx % 2) == 0;
        }
        if (ai->IsTank(bot))
        {
            // Keep at least 1-2 tanks on Undead side, remainder on Live side
            uint32 tankIdx = 0;
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !PlayerbotAI::IsTank(m))
                        continue;
                    if (m->GetObjectGuid() < bot->GetObjectGuid())
                        ++tankIdx;
                }
            }
            return (tankIdx % 2) == 0;
        }
        // Physical DPS on Live side, Magic DPS on Undead side (10848 physical immunity on Spectral)
        uint8 const cls = bot->getClass();
        return cls == CLASS_WARRIOR || cls == CLASS_ROGUE || cls == CLASS_HUNTER ||
               (cls == CLASS_DRUID && !ai->IsRanged(bot)) ||
               (cls == CLASS_SHAMAN && !ai->IsRanged(bot)) ||
               cls == CLASS_PALADIN;
    }

    uint32 CountAliveGothikUndeadAdds(Player* bot)
    {
        if (!bot || !bot->IsInWorld())
            return 0;
        uint32 count = 0;
        for (uint32 entry : { 16127u, 16148u, 16149u, 16150u })
        {
            std::list<Unit*> units;
            MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, 120.0f);
            MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
            Cell::VisitAllObjects(bot, searcher, 120.0f, ai::IsInParallelBotSense());
            for (Unit* u : units)
            {
                if (u && u->IsAlive())
                    ++count;
            }
        }
        return count;
    }

    uint32 GetAssignedHorsemanEntry(PlayerbotAI* ai, Player* bot)
    {
        // Four Horsemen order: 0->Thane(16064), 1->Mograine(16062), 2->Blaumeux(16065), 3->Zeliek(16063)
        static constexpr uint32 kEntries[4] = { NPC_THANE, NPC_MOGRAINE, NPC_BLAUMEUX, NPC_ZELIEK };
        if (!ai->IsTank(bot))
        {
            for (uint32 e : kEntries)
            {
                if (HasAnyAliveCreature(bot, e, 160.0f))
                    return e;
            }
            return NPC_THANE;
        }

        std::vector<Player*> tanks;
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMapId() == NAXX_MAP_ID && sServerFacade.IsAlive(m) && PlayerbotAI::IsTank(m))
                    tanks.push_back(m);
            }
        }
        if (tanks.empty())
            tanks.push_back(bot);
        std::sort(tanks.begin(), tanks.end(), [](Player* a, Player* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });

        size_t myIdx = 0;
        for (size_t i = 0; i < tanks.size(); ++i)
        {
            if (tanks[i] == bot)
            {
                myIdx = i;
                break;
            }
        }

        uint32 assigned = kEntries[myIdx % 4];
        if (!HasAnyAliveCreature(bot, assigned, 160.0f))
        {
            for (uint32 e : kEntries)
            {
                if (HasAnyAliveCreature(bot, e, 160.0f))
                    return e;
            }
        }
        return assigned;
    }

    void GetHorsemanCornerPos(uint32 entry, float& outX, float& outY, float& outZ)
    {
        switch (entry)
        {
            case NPC_THANE:    outX = 2512.0f; outY = -3018.0f; outZ = 241.3f; break;
            case NPC_MOGRAINE: outX = 2588.0f; outY = -2944.0f; outZ = 241.3f; break;
            case NPC_BLAUMEUX: outX = 2460.0f; outY = -2968.0f; outZ = 241.3f; break;
            case NPC_ZELIEK:   outX = 2532.0f; outY = -2892.0f; outZ = 241.3f; break;
            default:           outX = 2574.0f; outY = -3000.0f; outZ = 241.3f; break;
        }
    }

    bool IsBotPhysicalPreferredOnThaddius(PlayerbotAI* ai, Player* bot)
    {
        if (ai->IsTank(bot) || ai->IsHeal(bot))
        {
            uint32 idx = 0;
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID)
                        continue;
                    if (ai->IsTank(bot) && PlayerbotAI::IsTank(m) && m->GetObjectGuid() < bot->GetObjectGuid())
                        ++idx;
                    else if (ai->IsHeal(bot) && PlayerbotAI::IsHeal(m) && m->GetObjectGuid() < bot->GetObjectGuid())
                        ++idx;
                }
            }
            return (idx % 2) == 0; // Even index -> Feugen (East), Odd index -> Stalagg (West)
        }
        return !ai->IsRanged(bot); // Melee -> Feugen (15930), Ranged/Casters -> Stalagg (15929)
    }

    bool IsSapphironAirPhase(Creature const* boss)
    {
        if (!boss)
            return false;
        return boss->HasAura(SPELL_DRAGON_HOVER) ||
               boss->IsHovering() ||
               IsCreatureCastingSpell(boss, SPELL_FROST_BREATH) ||
               IsCreatureCastingSpell(boss, SPELL_FROST_BREATH_DUMMY);
    }

    bool HasIceBlockGO(Player* bot)
    {
        if (!bot || !bot->IsInWorld())
            return false;
        GameObject* iceblock = nullptr;
        MaNGOS::NearestGameObjectEntryInObjectRangeCheck go_check(*bot, GO_ICEBLOCK, 80.0f);
        MaNGOS::GameObjectSearcher<MaNGOS::NearestGameObjectEntryInObjectRangeCheck> searcher(iceblock, go_check);
        Cell::VisitGridObjects(bot, searcher, 80.0f, ai::IsInParallelBotSense());
        return iceblock != nullptr;
    }

    bool IsShackleSpellId(uint32 spellId)
    {
        return spellId == SPELL_SHACKLE_R1 || spellId == SPELL_SHACKLE_R2 || spellId == SPELL_SHACKLE_R3;
    }

    bool IsPriestCastingShackle(Player const* priest, ObjectGuid& outTargetGuid)
    {
        outTargetGuid.Clear();
        if (!priest)
            return false;
        if (Spell const* s = priest->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        {
            if (s->m_spellInfo && IsShackleSpellId(s->m_spellInfo->Id) && s->getState() != SPELL_STATE_FINISHED)
            {
                outTargetGuid = s->m_targets.getUnitTargetGuid();
                return true;
            }
        }
        return false;
    }

    uint32 CountShackledOrInFlightGuardians(Player* bot, std::vector<Creature*>* outUnshackled = nullptr)
    {
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, NPC_GUARDIAN_ICECROWN, 90.0f);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, 90.0f, ai::IsInParallelBotSense());

        std::vector<ObjectGuid> inFlightTargets;
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                    continue;
                ObjectGuid tgt;
                if (IsPriestCastingShackle(m, tgt) && tgt)
                    inFlightTargets.push_back(tgt);
            }
        }

        std::vector<Creature*> unshackled;
        uint32 count = 0;
        for (Unit* u : units)
        {
            Creature* g = dynamic_cast<Creature*>(u);
            if (!g || !g->IsAlive())
                continue;
            bool const stunned = g->HasAuraType(SPELL_AURA_MOD_STUN);
            bool const inFlight = std::find(inFlightTargets.begin(), inFlightTargets.end(), g->GetObjectGuid()) != inFlightTargets.end();
            if (stunned || inFlight)
                ++count;
            else
                unshackled.push_back(g);
        }

        if (outUnshackled)
        {
            std::sort(unshackled.begin(), unshackled.end(), [](Creature* a, Creature* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
            *outUnshackled = std::move(unshackled);
        }
        return count;
    }

    bool CanCasterInterrupt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return false;
        switch (bot->getClass())
        {
            case CLASS_ROGUE:   return (bot->HasSpell(1766) && bot->IsSpellReady(1766) && bot->CanReachWithMeleeAttack(target));
            case CLASS_WARRIOR: return ((bot->HasSpell(6552) && bot->IsSpellReady(6552)) || (bot->HasSpell(72) && bot->IsSpellReady(72))) && bot->CanReachWithMeleeAttack(target);
            case CLASS_MAGE:    return bot->HasSpell(2139) && bot->IsSpellReady(2139) && bot->IsWithinDistInMap(target, 30.0f);
            case CLASS_SHAMAN:  return bot->HasSpell(8042) && bot->IsSpellReady(8042) && bot->IsWithinDistInMap(target, 20.0f);
            default:            return false;
        }
    }
}

bool NaxxLivingPoisonTooCloseTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;

    return FindNearestAliveCreature(bot, NPC_LIVING_POISON, 7.0f) != nullptr;
}

bool NaxxFrostProtectionPotionReadyTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.endgameEconomyAndResistance || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != NAXX_MAP_ID)
        return false;

    auto isFrostBoss = [](Unit* u) -> bool
    {
        if (!u || !u->IsAlive())
            return false;
        uint32 const entry = u->GetEntry();
        return entry == NPC_SAPPHIRON || entry == NPC_KELTHUZAD;
    };

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!isFrostBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "current target"))) &&
        !isFrostBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "tank target"))))
        return false;

    return ItemBuffReadyTrigger::IsActive();
}

bool NaxxShadowProtectionPotionReadyTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.endgameEconomyAndResistance || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != NAXX_MAP_ID)
        return false;

    auto isShadowBoss = [](Unit* u) -> bool
    {
        if (!u || !u->IsAlive())
            return false;
        uint32 const entry = u->GetEntry();
        return entry == NPC_LOATHEB || entry == NPC_NOTH || entry == NPC_GOTHIK ||
               (entry >= NPC_MOGRAINE && entry <= NPC_BLAUMEUX);
    };

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    Unit* tankT = ai->GetUnit(AI_VALUE(ObjectGuid, "tank target"));
    Unit* shadowBoss = isShadowBoss(cur) ? cur : (isShadowBoss(tankT) ? tankT : nullptr);
    if (!shadowBoss)
        return false;

    if (sPlayerbotAIConfig.classicRaidMechanics && shadowBoss->GetEntry() == NPC_LOATHEB)
    {
        if (!bot->IsInCombat())
        {
            m_loathebCombatStart = 0;
        }
        else
        {
            time_t const now = time(nullptr);
            if (!m_loathebCombatStart)
                m_loathebCombatStart = now;
            if ((now - m_loathebCombatStart) < 110)
                return false;
        }
    }
    else
    {
        m_loathebCombatStart = 0;
    }

    return ItemBuffReadyTrigger::IsActive();
}

bool NaxxNatureProtectionPotionReadyTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.endgameEconomyAndResistance || !bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != NAXX_MAP_ID)
        return false;

    auto isNatureBoss = [](Unit* u) -> bool
    {
        if (!u || !u->IsAlive())
            return false;
        uint32 const entry = u->GetEntry();
        return entry == NPC_MAEXXNA || entry == NPC_GROBBULUS || entry == NPC_HEIGAN;
    };

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!isNatureBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "current target"))) &&
        !isNatureBoss(ai->GetUnit(AI_VALUE(ObjectGuid, "tank target"))))
        return false;

    return ItemBuffReadyTrigger::IsActive();
}

// --- Boss Start/End Triggers ---

bool AnubRekhanStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "anubrekhan", { NPC_ANUB_REKHAN });
}

bool FaerlinaStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "faerlina", { NPC_FAERLINA, NPC_FOLLOWER, NPC_WORSHIPPER });
}

bool MaexxnaStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "maexxna", { NPC_MAEXXNA });
}

bool NothStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "noth", { NPC_NOTH, NPC_PLAGUED_WARRIOR, NPC_PLAGUED_CHAMPION, NPC_PLAGUED_GUARDIAN, NPC_PLAGUED_CONSTRUCT });
}

bool HeiganStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "heigan", { NPC_HEIGAN });
}

bool LoathebStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "loatheb", { NPC_LOATHEB });
}

bool RazuviousStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "razuvious", { NPC_RAZUVIOUS, NPC_UNDERSTUDY });
}

bool GothikStartFightTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics)
        return false;
    if (CheckMultiEntryFightStart(ai, bot, "gothik", { NPC_GOTHIK, 16124, 16125, 16126, 16127, 16148, 16149, 16150 }))
        return true;
    if (!ai->HasStrategy("gothik", BotState::BOT_STATE_COMBAT) && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == NAXX_MAP_ID)
    {
        uint32 const data = GetNaxxInstanceData(bot, NAXX_TYPE_GOTHIK);
        if ((data == NAXX_ENC_IN_PROGRESS || data == NAXX_ENC_SPECIAL) && bot->GetPositionX() < 2740.0f && bot->GetPositionY() > -3440.0f && bot->GetPositionY() < -3290.0f)
            return true;
    }
    return false;
}

bool GothikEndFightTrigger::IsActive()
{
    if (!ai->HasStrategy("gothik", BotState::BOT_STATE_COMBAT))
        return false;
    if (bot && bot->IsInWorld() && bot->GetMapId() == NAXX_MAP_ID)
    {
        uint32 const data = GetNaxxInstanceData(bot, NAXX_TYPE_GOTHIK);
        if (data == NAXX_ENC_IN_PROGRESS || data == NAXX_ENC_SPECIAL)
            return false;
    }
    return EndBossFightTrigger::IsActive();
}

bool FourHorsemanStartFightTrigger::IsActive()
{
    // Works regardless of classicRaidMechanics (fixes pre-existing single-entry 16062 check)
    return CheckMultiEntryFightStart(ai, bot, "four horseman", { NPC_MOGRAINE, NPC_ZELIEK, NPC_THANE, NPC_BLAUMEUX });
}

bool PatchwerkStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "patchwerk", { NPC_PATCHWERK });
}

bool GrobbulusStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "grobbulus", { NPC_GROBBULUS });
}

bool GluthStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "gluth", { NPC_GLUTH, NPC_ZOMBIE_CHOW });
}

bool ThaddiusStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "thaddius", { NPC_THADDIUS, NPC_STALAGG, NPC_FEUGEN });
}

bool ThaddiusEndFightTrigger::IsActive()
{
    if (!ai->HasStrategy("thaddius", BotState::BOT_STATE_COMBAT))
        return false;
    if (bot && bot->IsInWorld() && bot->GetMapId() == NAXX_MAP_ID)
    {
        if (GetNaxxInstanceData(bot, NAXX_TYPE_THADDIUS) == NAXX_ENC_IN_PROGRESS)
            return false;
    }
    return EndBossFightTrigger::IsActive();
}

bool SapphironStartFightTrigger::IsActive()
{
    return sPlayerbotAIConfig.classicRaidMechanics && CheckMultiEntryFightStart(ai, bot, "sapphiron", { NPC_SAPPHIRON });
}

bool KelThuzadStartFightTrigger::IsActive()
{
    if (!sPlayerbotAIConfig.classicRaidMechanics)
        return false;
    if (CheckMultiEntryFightStart(ai, bot, "kelthuzad", { NPC_KELTHUZAD, NPC_SOLDIER_FROZEN, NPC_UNSTOPPABLE_ABOM, NPC_SOUL_WEAVER, NPC_GUARDIAN_ICECROWN }))
        return true;
    if (!ai->HasStrategy("kelthuzad", BotState::BOT_STATE_COMBAT) && bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == NAXX_MAP_ID)
    {
        if (GetNaxxInstanceData(bot, NAXX_TYPE_KELTHUZAD) == NAXX_ENC_IN_PROGRESS && bot->IsWithinDist3d(3716.4f, -5106.5f, 141.3f, 80.0f))
            return true;
    }
    return false;
}

bool KelThuzadEndFightTrigger::IsActive()
{
    if (!ai->HasStrategy("kelthuzad", BotState::BOT_STATE_COMBAT))
        return false;
    if (bot && bot->IsInWorld() && bot->GetMapId() == NAXX_MAP_ID)
    {
        if (GetNaxxInstanceData(bot, NAXX_TYPE_KELTHUZAD) == NAXX_ENC_IN_PROGRESS)
            return false;
    }
    return EndBossFightTrigger::IsActive();
}

// --- Boss Mechanic Triggers ---

bool AnubRekhanLocustSwarmTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_ANUB_REKHAN);
    if (!boss)
        return false;
    bool const swarm = boss->HasAura(SPELL_LOCUST_SWARM) || IsCreatureCastingSpell(boss, SPELL_LOCUST_SWARM);
    if (!swarm)
        return false;
    if (ai->IsTank(bot) && (boss->GetVictim() == bot || IsPrimaryTank(ai, bot)))
        return true;
    return bot->GetDistance(boss) < 33.0f;
}

bool AnubRekhanAddControlTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsHeal(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_ANUB_REKHAN);
    if (boss && (boss->HasAura(SPELL_LOCUST_SWARM) || IsCreatureCastingSpell(boss, SPELL_LOCUST_SWARM)))
        return false;

    if (ai->IsTank(bot) && boss && boss->GetVictim() == bot)
        return false;

    Creature* guard = FindNearestAliveCreature(bot, NPC_CRYPT_GUARD, 60.0f);
    if (guard)
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (!cur || cur->GetEntry() != NPC_CRYPT_GUARD)
            return true;
        if (ai->IsTank(bot) && guard->GetVictim() != bot)
        {
            Unit* v = guard->GetVictim();
            if (!v || !v->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(v)))
                return true;
        }
    }

    if (!ai->IsTank(bot) && HasAnyAliveCreature(bot, NPC_CORPSE_SCARAB, 35.0f))
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (!cur || (cur->GetEntry() != NPC_CRYPT_GUARD && cur->GetEntry() != NPC_CORPSE_SCARAB))
            return true;
    }

    return false;
}

bool AnubRekhanImpaleSpreadTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsTank(bot))
        return false;
    if (!ai->IsRanged(bot) && !ai->IsHeal(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_ANUB_REKHAN);
    if (!boss || boss->HasAura(SPELL_LOCUST_SWARM))
        return false;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (PlayerbotAI::IsTank(m))
                continue;
            if (sServerFacade.GetDistance2d(bot, m) < 8.0f)
                return true;
        }
    }
    return false;
}

bool FaerlinaRainOfFireTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    if (bot->HasAura(SPELL_RAIN_OF_FIRE))
        return true;
    return false;
}

bool FaerlinaWorshipperControlTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || bot->getClass() != CLASS_PRIEST)
        return false;

    if (Unit* charm = bot->GetCharm())
    {
        if (charm->IsAlive() && charm->GetEntry() == NPC_WORSHIPPER)
            return true;
    }

    if (!bot->HasSpell(SPELL_MIND_CONTROL) || !bot->IsSpellReady(SPELL_MIND_CONTROL))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_FAERLINA);
    if (!boss || !boss->HasAura(SPELL_FAERLINA_ENRAGE))
        return false;

    // Check if another player is already charming a Worshipper
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (Unit* c = m->GetCharm())
            {
                if (c->IsAlive() && c->GetEntry() == NPC_WORSHIPPER)
                    return false;
            }
        }
    }

    return HasAnyAliveCreature(bot, NPC_WORSHIPPER, 50.0f);
}

bool FaerlinaFollowerFocusTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsHeal(bot))
        return false;
    if (bot->GetCharm())
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (cur && cur->GetEntry() == NPC_WORSHIPPER)
        return true;

    if (HasAnyAliveCreature(bot, NPC_FOLLOWER, 60.0f))
        return !cur || cur->GetEntry() != NPC_FOLLOWER;

    return false;
}

bool MaexxnaWebSprayPrepTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || !ai->IsHeal(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_MAEXXNA);
    if (!boss)
    {
        m_combatStart = 0;
        return false;
    }
    time_t const now = time(nullptr);
    if (!m_combatStart)
        m_combatStart = now;

    Unit* victim = boss->GetVictim();
    if (!victim || !sServerFacade.IsAlive(victim))
        return false;

    if (victim->HasAura(SPELL_NECROTIC_POISON))
    {
        uint8 const cls = bot->getClass();
        if (cls == CLASS_PALADIN || cls == CLASS_SHAMAN || cls == CLASS_DRUID)
            return true;
    }

    uint32 const cycle = static_cast<uint32>((now - m_combatStart) % 40);
    return cycle >= 35;
}

bool MaexxnaWebWrapFocusTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsHeal(bot) || ai->IsTank(bot))
        return false;
    if (!ai->IsRanged(bot))
        return false;
    Creature* wrap = FindNearestAliveCreature(bot, NPC_WEB_WRAP, 60.0f);
    if (!wrap)
        return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return !cur || cur->GetEntry() != NPC_WEB_WRAP;
}

bool MaexxnaSpiderlingsTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsHeal(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_MAEXXNA);
    if (ai->IsTank(bot) && boss && boss->GetVictim() == bot)
        return false;

    Creature* spider = FindNearestAliveCreature(bot, NPC_SPIDERLING, 40.0f);
    if (!spider)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    return !cur || (cur->GetEntry() != NPC_SPIDERLING && cur->GetEntry() != NPC_WEB_WRAP);
}

bool NothDecurseTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    uint8 const cls = bot->getClass();
    if (cls != CLASS_MAGE && cls != CLASS_DRUID)
        return false;

    if (bot->HasAura(SPELL_CURSE_PLAGUEBRING))
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (m->HasAura(SPELL_CURSE_PLAGUEBRING) && bot->IsWithinDistInMap(m, 40.0f))
                return true;
        }
    }
    return false;
}

bool NothCrippleDispelTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    uint8 const cls = bot->getClass();
    if (cls != CLASS_PRIEST && cls != CLASS_PALADIN)
        return false;

    if (bot->HasAura(SPELL_CRIPPLE))
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (m->HasAura(SPELL_CRIPPLE) && bot->IsWithinDistInMap(m, 40.0f))
                return true;
        }
    }
    return false;
}

bool NothBlinkThreatHoldTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || !ai->IsTank(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_NOTH);
    if (!boss || boss->HasAura(SPELL_NOTH_IMMUNE_ALL) || boss->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
        return false;

    Unit* victim = boss->GetVictim();
    if (victim == bot)
        return false;
    return !victim || !victim->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(victim)) || IsPrimaryTank(ai, bot);
}

bool NothAddFocusTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsHeal(bot))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_NOTH);
    bool const balcony = boss && (boss->HasAura(SPELL_NOTH_IMMUNE_ALL) || boss->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE));

    bool hasAdds = false;
    for (uint32 e : { NPC_PLAGUED_GUARDIAN, NPC_PLAGUED_CONSTRUCT, NPC_PLAGUED_CHAMPION, NPC_PLAGUED_WARRIOR })
    {
        if (HasAnyAliveCreature(bot, e, 80.0f))
        {
            hasAdds = true;
            break;
        }
    }
    if (!hasAdds)
        return false;

    if (ai->IsTank(bot) && !balcony && boss && boss->GetVictim() == bot)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (!cur || cur->GetEntry() == NPC_NOTH)
        return true;
    return false;
}

bool HeiganDanceTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_HEIGAN);
    bool const p2 = boss && (boss->HasAura(SPELL_PLAGUE_CLOUD) || boss->GetPositionZ() > 275.5f && !boss->CanReachWithMeleeAttack(boss->GetVictim() ? boss->GetVictim() : bot));
    bool const isRangedCaster = !ai->IsTank(bot) && (ai->IsRanged(bot) || ai->IsHeal(bot));

    if (!p2 && isRangedCaster)
    {
        // P1 platform spot (2795.0, -3709.0, 276.6) > 25y from Heigan tanked on floor
        return sServerFacade.GetDistance2d(bot, 2795.0f, -3709.0f) > 5.0f;
    }

    static constexpr float kSectors[4][2] = {
        { 2798.0f, -3674.0f },
        { 2769.0f, -3666.0f },
        { 2754.0f, -3686.0f },
        { 2763.0f, -3716.0f },
    };

    uint32 safeSector = 1;
    if (Creature* wave = FindNearestAliveCreature(bot, NPC_PLAGUE_WAVE, 100.0f))
    {
        Aura const* aura = wave->GetAura(SPELL_PLAGUE_WAVE_FAST, EFFECT_INDEX_0);
        if (!aura)
            aura = wave->GetAura(SPELL_PLAGUE_WAVE_SLOW, EFFECT_INDEX_0);
        if (aura)
        {
            static constexpr uint32 kSafeForNext[6] = { 1, 2, 3, 4, 3, 2 };
            safeSector = kSafeForNext[aura->GetAuraTicks() % 6];
        }
    }

    float const tx = kSectors[safeSector - 1][0];
    float const ty = kSectors[safeSector - 1][1];
    return sServerFacade.GetDistance2d(bot, tx, ty) > 6.5f;
}

bool HeiganDecrepitFeverCleanseTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    uint8 const cls = bot->getClass();
    if (cls != CLASS_PRIEST && cls != CLASS_PALADIN && cls != CLASS_SHAMAN)
        return false;

    if (bot->HasAura(SPELL_DECREPIT_FEVER))
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (m->HasAura(SPELL_DECREPIT_FEVER) && bot->IsWithinDistInMap(m, 40.0f))
                return true;
        }
    }
    return false;
}

bool LoathebDoomSurvivalTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_LOATHEB);
    if (!boss)
    {
        m_combatStart = 0;
        return false;
    }
    time_t const now = time(nullptr);
    if (!m_combatStart)
        m_combatStart = now;

    if ((now - m_combatStart) < 115 && !bot->HasAura(SPELL_INEVITABLE_DOOM))
        return false;

    bool const needGspp = !bot->HasAura(17548) && bot->HasItemCount(13459, 1) && sServerFacade.IsSpellReady(bot, 17548, 13459);
    bool const needHs = bot->GetHealthPercent() <= 65.0f && (bot->HasItemCount(9421, 1) || bot->HasItemCount(5510, 1) || bot->HasItemCount(19013, 1));
    return needGspp || needHs;
}

bool LoathebHealChainTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || !ai->IsHeal(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_LOATHEB);
    if (!boss)
    {
        m_combatStart = 0;
        return false;
    }
    time_t const now = time(nullptr);
    if (!m_combatStart)
        m_combatStart = now;

    if (HasAnyCorruptedMind(bot))
        return false;

    Unit* victim = boss->GetVictim();
    if (!victim || !sServerFacade.IsAlive(victim) || victim->GetHealthPercent() > 95.0f)
        return false;

    if (victim->GetHealthPercent() <= 45.0f)
        return true;

    std::vector<Player*> healers;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (m && m->IsInWorld() && m->GetMapId() == NAXX_MAP_ID && sServerFacade.IsAlive(m) && PlayerbotAI::IsHeal(m))
                healers.push_back(m);
        }
    }
    if (healers.empty())
        return true;
    std::sort(healers.begin(), healers.end(), [](Player* a, Player* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });

    size_t myIdx = 0;
    for (size_t i = 0; i < healers.size(); ++i)
    {
        if (healers[i] == bot)
        {
            myIdx = i;
            break;
        }
    }

    uint32 const elapsed = static_cast<uint32>(now - m_combatStart);
    uint32 const slotWidth = std::max<uint32>(1u, 60u / static_cast<uint32>(healers.size()));
    uint32 const activeIdx = (elapsed % 60u) / slotWidth;
    return (activeIdx % healers.size()) == myIdx;
}

bool LoathebSporeRotationTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsTank(bot) || ai->IsHeal(bot))
        return false;
    if (bot->HasAura(SPELL_FUNGAL_BLOOM))
        return false;

    Creature* spore = FindNearestAliveCreature(bot, NPC_SPORE, 60.0f);
    if (!spore)
        return false;

    std::vector<Player*> candidates;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (PlayerbotAI::IsTank(m) || PlayerbotAI::IsHeal(m) || m->HasAura(SPELL_FUNGAL_BLOOM))
                continue;
            candidates.push_back(m);
        }
    }
    if (candidates.empty())
        return true;

    std::sort(candidates.begin(), candidates.end(), [](Player* a, Player* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
    size_t const maxSoakers = std::min<size_t>(5, candidates.size());
    for (size_t i = 0; i < maxSoakers; ++i)
    {
        if (candidates[i] == bot)
            return true;
    }
    return false;
}

bool RazuviousUnderstudyControlTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || bot->getClass() != CLASS_PRIEST)
        return false;
    if (Unit* charm = bot->GetCharm())
    {
        if (charm->IsAlive() && charm->GetEntry() == NPC_UNDERSTUDY)
            return true;
    }
    if (!bot->HasSpell(SPELL_MIND_CONTROL) || !bot->IsSpellReady(SPELL_MIND_CONTROL))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_RAZUVIOUS);
    if (!boss)
        return false;

    std::vector<Player*> priests;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (m && m->IsInWorld() && m->GetMapId() == NAXX_MAP_ID && sServerFacade.IsAlive(m) &&
                m->getClass() == CLASS_PRIEST && m->HasSpell(SPELL_MIND_CONTROL))
                priests.push_back(m);
        }
    }
    if (priests.empty())
        return HasAnyAliveCreature(bot, NPC_UNDERSTUDY, 60.0f);

    std::sort(priests.begin(), priests.end(), [](Player* a, Player* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
    for (size_t i = 0; i < std::min<size_t>(4, priests.size()); ++i)
    {
        if (priests[i] == bot)
            return HasAnyAliveCreature(bot, NPC_UNDERSTUDY, 60.0f);
    }
    return false;
}

bool RazuviousShoutRangeTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || !bot->HasMana())
        return false;
    if (bot->GetCharm())
        return false;
    if (ai->IsTank(bot))
        return false;
    if (!ai->IsRanged(bot) && !ai->IsHeal(bot))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_RAZUVIOUS);
    if (!boss)
        return false;

    return bot->GetDistance(boss) <= 45.5f;
}

bool GothikSidePositionTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    if (IsGothikCentralGateOpen(bot))
        return false;

    bool const wantLive = ShouldBotBeOnLiveSide(ai, bot);
    bool const onLive = IsOnGothikLiveSide(bot);
    return wantLive != onLive;
}

bool GothikTargetSelectTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsHeal(bot))
        return false;
    if (IsGothikCentralGateOpen(bot))
        return false;

    bool const onLive = IsOnGothikLiveSide(bot);
    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));

    if (onLive && !ai->IsTank(bot) && CountAliveGothikUndeadAdds(bot) >= 6)
    {
        return bot->GetVictim() != nullptr ||
               bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL) != nullptr ||
               (cur && cur->IsAlive());
    }

    if (!cur || !cur->IsAlive())
        return true;

    if (cur->GetEntry() == NPC_GOTHIK && cur->HasAura(SPELL_NOTH_IMMUNE_ALL))
        return true;

    if (IsOnGothikLiveSide(cur) != onLive)
        return true;

    return false;
}

bool FourHorsemanPositionTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;

    // 3-stack Mark rotation to safe center (2574, -3000)
    if (GetMaxMarkStacks(bot) >= 3)
        return sServerFacade.GetDistance2d(bot, 2574.0f, -3000.0f) > 5.0f;

    uint32 const targetEntry = GetAssignedHorsemanEntry(ai, bot);
    if (ai->IsTank(bot))
    {
        float cx, cy, cz;
        GetHorsemanCornerPos(targetEntry, cx, cy, cz);
        if (sServerFacade.GetDistance2d(bot, cx, cy) > 10.0f)
            return true;
        Creature* horseman = FindNearestAliveCreature(bot, targetEntry, 120.0f);
        if (horseman && horseman->GetVictim() != bot)
            return true;
        return false;
    }

    if (targetEntry == NPC_ZELIEK && !ai->IsHeal(bot))
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                    continue;
                if (sServerFacade.GetDistance2d(bot, m) < 11.0f)
                    return true;
            }
        }
    }

    if (!ai->IsHeal(bot))
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (!cur || cur->GetEntry() != targetEntry)
            return true;
        if (targetEntry == NPC_THANE && !ai->IsRanged(bot) && bot->GetDistance(cur) > 6.0f)
            return true;
    }

    return false;
}

bool PatchwerkHatefulSoakTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_PATCHWERK);
    if (!boss)
        return false;

    if (ai->IsTank(bot))
    {
        if (!boss->CanReachWithMeleeAttack(bot))
            return true;
        AiObjectContext* context = ai->GetAiObjectContext();
        if (AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid())
            return true;
        return false;
    }

    if (ai->IsHeal(bot))
    {
        std::vector<Player*> tanks;
        std::vector<Player*> healers;
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                    continue;
                if (PlayerbotAI::IsTank(m))
                    tanks.push_back(m);
                else if (PlayerbotAI::IsHeal(m))
                    healers.push_back(m);
            }
        }
        if (!tanks.empty() && !healers.empty())
        {
            std::sort(tanks.begin(), tanks.end(), [](Player* a, Player* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
            std::sort(healers.begin(), healers.end(), [](Player* a, Player* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
            size_t myIdx = 0;
            for (size_t i = 0; i < healers.size(); ++i)
            {
                if (healers[i] == bot)
                {
                    myIdx = i;
                    break;
                }
            }
            Player* assignedTank = tanks[myIdx % tanks.size()];
            return assignedTank->GetHealthPercent() < 95.0f;
        }
        return false;
    }

    // Melee threat cap below top-4 Hateful Soak OTs
    if (!ai->IsRanged(bot) && boss->CanReachWithMeleeAttack(bot))
    {
        auto const& threatList = boss->getThreatManager().getThreatList();
        uint32 rank = 0;
        for (auto itr = threatList.begin(); itr != threatList.end() && rank < 4; ++itr, ++rank)
        {
            if ((*itr)->getTarget() == bot)
                return true;
        }
    }

    return false;
}

bool GrobbulusInjectionRunoutTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    if (!bot->HasAura(SPELL_MUTATING_INJECTION))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_GROBBULUS);
    if (boss && bot->GetDistance(boss) < 22.0f)
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (PlayerbotAI::IsTank(m))
                continue;
            if (bot->GetDistance(m) < 12.0f)
                return true;
        }
    }
    return false;
}

bool GrobbulusWallKiteTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || !ai->IsTank(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_GROBBULUS);
    if (!boss || boss->GetVictim() != bot)
        return false;

    if (Creature* cloud = FindNearestAliveCreature(bot, NPC_POISON_CLOUD, 20.0f))
    {
        if (boss->GetDistance(cloud) < 10.0f || bot->GetDistance(cloud) < 10.0f)
            return true;
    }

    if (IsCreatureCastingSpell(boss, 28137)) // Slime Stream -> get into melee
        return true;

    return false;
}

bool GrobbulusRaidBehindTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsTank(bot) || bot->HasAura(SPELL_MUTATING_INJECTION))
        return false;

    if (!ai->IsHeal(bot) && ai->IsRanged(bot) && HasAnyAliveCreature(bot, NPC_FALLOUT_SLIME, 50.0f))
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (!cur || cur->GetEntry() != NPC_FALLOUT_SLIME)
            return true;
    }

    Creature* boss = FindNaxxBoss(ai, NPC_GROBBULUS);
    if (!boss)
        return false;

    if (sServerFacade.IsInFront(boss, bot, 25.0f, M_PI_F * 0.45f))
        return true;

    if (Creature* cloud = FindNearestAliveCreature(bot, NPC_POISON_CLOUD, 11.0f))
    {
        if (bot->GetDistance(cloud) < 9.5f)
            return true;
    }

    return false;
}

bool GluthFrenzyTranqTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || bot->getClass() != CLASS_HUNTER)
        return false;
    if (!bot->HasSpell(SPELL_TRANQUILIZING_SHOT) || !bot->IsSpellReady(SPELL_TRANQUILIZING_SHOT))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_GLUTH);
    return boss && boss->HasAura(SPELL_GLUTH_FRENZY);
}

bool GluthMortalWoundSwapTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || !ai->IsTank(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_GLUTH);
    if (!boss)
        return false;

    Unit* victim = boss->GetVictim();
    if (!victim)
        return IsPrimaryTank(ai, bot);

    SpellAuraHolder const* mw = victim->GetSpellAuraHolder(SPELL_MORTAL_WOUND);
    if (mw && mw->GetStackAmount() >= 4)
    {
        if (victim != bot)
        {
            SpellAuraHolder const* myMw = bot->GetSpellAuraHolder(SPELL_MORTAL_WOUND);
            return !myMw || myMw->GetStackAmount() < 2;
        }
    }
    return false;
}

bool GluthDecimateChowTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsTank(bot) || ai->IsHeal(bot))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_GLUTH);
    bool const decimate = (boss && IsCreatureCastingSpell(boss, SPELL_DECIMATE)) || bot->GetHealthPercent() <= 15.0f;
    if (!decimate)
        return false;

    std::list<Unit*> chows;
    MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, NPC_ZOMBIE_CHOW, 50.0f);
    MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(chows, u_check);
    Cell::VisitAllObjects(bot, searcher, 50.0f, ai::IsInParallelBotSense());
    for (Unit* u : chows)
    {
        if (u && u->IsAlive() && u->GetHealthPercent() <= 15.0f)
            return true;
    }
    return false;
}

bool GluthChowKiteTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_GLUTH);
    if (boss && !ai->IsTank(bot) && (ai->IsRanged(bot) || ai->IsHeal(bot)) && bot->GetDistance(boss) <= 22.0f)
        return true;

    if (!ai->IsTank(bot) && !ai->IsHeal(bot) && (bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_HUNTER))
    {
        if (Creature* chow = FindNearestAliveCreature(bot, NPC_ZOMBIE_CHOW, 55.0f))
        {
            if (boss && chow->GetDistance(boss) <= 22.0f)
                return true;
        }
    }

    return false;
}

bool ThaddiusPolarityPositionTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;

    Creature* thaddius = FindNaxxBoss(ai, NPC_THADDIUS);
    if (!thaddius || thaddius->HasAura(SPELL_THADDIUS_SPAWN) || thaddius->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
        return false;

    if (IsCreatureCastingSpell(thaddius, SPELL_POLARITY_SHIFT))
        return false;

    if (bot->HasAura(SPELL_POSITIVE_CHARGE))
        return sServerFacade.GetDistance2d(bot, 3498.0f, -2922.0f) > 2.5f;

    if (bot->HasAura(SPELL_NEGATIVE_CHARGE))
        return sServerFacade.GetDistance2d(bot, 3506.0f, -2940.0f) > 2.5f;

    return false;
}

bool ThaddiusLedgeJumpTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;

    // On high P1 ledges (Z > 308.0f) once both Stalagg & Feugen are down/faking death
    if (bot->GetPositionZ() <= 308.0f)
        return false;

    Creature* stalagg = FindNearestAliveCreature(bot, NPC_STALAGG, 140.0f);
    Creature* feugen = FindNearestAliveCreature(bot, NPC_FEUGEN, 140.0f);
    bool const stalaggDown = !stalagg || stalagg->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE);
    bool const feugenDown = !feugen || feugen->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE);

    return stalaggDown && feugenDown;
}

bool ThaddiusPhase1SplitTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsHeal(bot))
        return false;

    uint32 localAddEntry = 0;
    if (bot->GetPositionZ() <= 308.0f)
    {
        Creature* thaddius = FindNaxxBoss(ai, NPC_THADDIUS);
        if (thaddius && !thaddius->HasAura(SPELL_THADDIUS_SPAWN) && !thaddius->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
            return false;
        localAddEntry = IsBotPhysicalPreferredOnThaddius(ai, bot) ? NPC_FEUGEN : NPC_STALAGG;
    }
    else
    {
        // Determine which add is on the bot's current platform (Stalagg X < 3480, Feugen Y < -2960)
        localAddEntry = (bot->GetPositionX() < 3480.0f) ? NPC_STALAGG : NPC_FEUGEN;
    }

    Creature* localAdd = FindNearestAliveCreature(bot, localAddEntry, 120.0f);
    if (!localAdd || localAdd->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (!cur || cur->GetEntry() != localAddEntry)
        return true;

    if (ai->IsTank(bot) && localAdd->GetVictim() != bot)
    {
        Unit* v = localAdd->GetVictim();
        if (!v || !v->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(v)) || sServerFacade.GetDistance2d(v, localAdd) > 20.0f)
            return true;
    }

    return false;
}

bool SapphironAirIceblockLosTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_SAPPHIRON);
    if (!boss || !IsSapphironAirPhase(boss))
        return false;

    if (bot->HasAura(SPELL_ICEBOLT))
        return false;

    if (!HasIceBlockGO(bot))
        return false;

    GameObjectList gos;
    std::set<uint32> entries = { GO_ICEBLOCK };
    MaNGOS::AllGameObjectEntriesListInObjectRangeCheck go_check(*bot, entries, 80.0f);
    MaNGOS::GameObjectListSearcher<MaNGOS::AllGameObjectEntriesListInObjectRangeCheck> searcher(gos, go_check);
    Cell::VisitGridObjects(bot, searcher, 80.0f, ai::IsInParallelBotSense());

    static constexpr float kLiftX = 3522.386f;
    static constexpr float kLiftY = -5236.784f;
    float const botDistToBoss = std::hypot(bot->GetPositionX() - kLiftX, bot->GetPositionY() - kLiftY);

    bool hasValidBlock = false;
    for (GameObject* go : gos)
    {
        if (!go || go->GetPositionY() <= -5303.0f)
            continue;
        hasValidBlock = true;
        float const goDistToBoss = std::hypot(go->GetPositionX() - kLiftX, go->GetPositionY() - kLiftY);
        if (bot->GetPositionY() > -5303.0f && bot->GetDistance(go) <= 3.5f && botDistToBoss > goDistToBoss)
            return false;
    }
    return hasValidBlock;
}

bool SapphironDecurseTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    uint8 const cls = bot->getClass();
    if (cls != CLASS_MAGE && cls != CLASS_DRUID)
        return false;

    if (bot->HasAura(SPELL_LIFE_DRAIN))
        return true;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (m->HasAura(SPELL_LIFE_DRAIN) && bot->IsWithinDistInMap(m, 40.0f))
                return true;
        }
    }
    return false;
}

bool SapphironBlizzardDodgeTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    if (bot->HasAura(SPELL_ICEBOLT))
        return false;
    return FindNearestAliveCreature(bot, NPC_BLIZZARD, 8.0f) != nullptr;
}

bool SapphironSpreadTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsTank(bot))
        return false;
    if (!ai->IsRanged(bot) && !ai->IsHeal(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_SAPPHIRON);
    if (boss && IsSapphironAirPhase(boss) && HasIceBlockGO(bot))
        return false;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (PlayerbotAI::IsTank(m))
                continue;
            if (sServerFacade.GetDistance2d(bot, m) < 11.0f)
                return true;
        }
    }
    return false;
}

bool KelThuzadShadowFissureDodgeTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    return FindNearestAliveCreature(bot, NPC_SHADOW_FISSURE, 7.0f) != nullptr;
}

bool KelThuzadFrostboltKickTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;
    Creature* boss = FindNaxxBoss(ai, NPC_KELTHUZAD);
    if (!boss || !IsCreatureCastingSpell(boss, SPELL_KT_FROSTBOLT))
        return false;
    return CanCasterInterrupt(ai, bot, boss);
}

bool KelThuzadFrostBlastHealTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || !ai->IsHeal(bot))
        return false;
    if (bot->HasAura(SPELL_KT_FROST_BLAST))
        return false;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (m->HasAura(SPELL_KT_FROST_BLAST) && bot->IsWithinDistInMap(m, 45.0f))
                return true;
        }
    }
    return false;
}

bool KelThuzadMindControlCcTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsHeal(bot))
        return false;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (m->HasAura(SPELL_KT_CHAINS) && !m->HasAuraType(SPELL_AURA_MOD_CONFUSE) && !m->HasAuraType(SPELL_AURA_MOD_STUN) &&
                bot->IsWithinDistInMap(m, 45.0f))
            {
                if (ai->IsTank(bot) || bot->getClass() == CLASS_MAGE || bot->getClass() == CLASS_PALADIN || bot->getClass() == CLASS_DRUID)
                    return true;
            }
        }
    }
    return false;
}

bool KelThuzadGuardianShackleTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;

    std::vector<Creature*> unshackled;
    uint32 const currentOrInFlight = CountShackledOrInFlightGuardians(bot, &unshackled);

    if (bot->getClass() == CLASS_PRIEST && (bot->HasSpell(SPELL_SHACKLE_R3) || bot->HasSpell(SPELL_SHACKLE_R2) || bot->HasSpell(SPELL_SHACKLE_R1)))
    {
        ObjectGuid myInFlightTarget;
        if (IsPriestCastingShackle(bot, myInFlightTarget))
            return false;

        if (currentOrInFlight >= 3 || unshackled.empty())
            return false;

        uint32 const slotsLeft = 3 - currentOrInFlight;
        std::vector<Player*> freePriests;
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                    continue;
                if (m->getClass() != CLASS_PRIEST)
                    continue;
                if (!m->HasSpell(SPELL_SHACKLE_R3) && !m->HasSpell(SPELL_SHACKLE_R2) && !m->HasSpell(SPELL_SHACKLE_R1))
                    continue;
                if (m->HasAura(SPELL_KT_FROST_BLAST) || m->HasAura(SPELL_KT_CHAINS))
                    continue;
                ObjectGuid tgt;
                if (IsPriestCastingShackle(m, tgt))
                    continue;
                freePriests.push_back(m);
            }
        }
        std::sort(freePriests.begin(), freePriests.end(), [](Player* a, Player* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
        for (size_t i = 0; i < freePriests.size(); ++i)
        {
            if (freePriests[i] == bot)
                return i < slotsLeft && i < unshackled.size();
        }
        return false;
    }

    if (ai->IsTank(bot) && !IsPrimaryTank(ai, bot))
    {
        // Off-tanks pick up unshackled Guardians without swapping off one they already hold
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, NPC_GUARDIAN_ICECROWN, 80.0f);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, 80.0f, ai::IsInParallelBotSense());
        for (Unit* u : units)
        {
            if (u && u->IsAlive() && u->GetVictim() == bot)
                return false;
        }
        for (Creature* g : unshackled)
        {
            Unit* v = g->GetVictim();
            if (!v || !v->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(v)))
                return true;
        }
    }

    return false;
}

bool KelThuzadPhase1PositionTrigger::IsActive()
{
    if (!IsNaxxReady(bot))
        return false;

    Creature* boss = FindNearestAliveCreature(bot, NPC_KELTHUZAD, 120.0f);
    bool const p1 = (boss && (boss->HasAura(SPELL_KT_CHANNEL_VISUAL) || boss->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))) ||
                    (GetNaxxInstanceData(bot, NAXX_TYPE_KELTHUZAD) == NAXX_ENC_IN_PROGRESS && (!boss || boss->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE)));
    if (!p1)
        return false;

    if (sServerFacade.GetDistance2d(bot, 3716.4f, -5106.5f) > 12.0f)
        return true;

    if (!ai->IsHeal(bot))
    {
        if (HasAnyAliveCreature(bot, NPC_SOLDIER_FROZEN, 45.0f) ||
            HasAnyAliveCreature(bot, NPC_SOUL_WEAVER, 45.0f) ||
            HasAnyAliveCreature(bot, NPC_UNSTOPPABLE_ABOM, 45.0f))
            return true;
    }

    return false;
}

bool KelThuzadSpreadTrigger::IsActive()
{
    if (!IsNaxxReady(bot) || ai->IsTank(bot))
        return false;
    if (!ai->IsRanged(bot) && !ai->IsHeal(bot))
        return false;

    Creature* boss = FindNaxxBoss(ai, NPC_KELTHUZAD);
    if (!boss || boss->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
        return false;

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
                continue;
            if (PlayerbotAI::IsTank(m))
                continue;
            if (sServerFacade.GetDistance2d(bot, m) < 11.0f)
                return true;
        }
    }
    return false;
}
