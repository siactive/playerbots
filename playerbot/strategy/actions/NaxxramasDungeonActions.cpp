#include "playerbot/playerbot.h"
#include "NaxxramasDungeonActions.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/strategy/values/PositionValue.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <vector>

using namespace ai;

namespace
{
    constexpr uint32 NAXX_MAP_ID = 533;
    constexpr uint32 NAXX_ENC_DONE = 3;
    constexpr uint32 NAXX_ENC_SPECIAL = 4;

    enum NaxxActionNpcIds : uint32
    {
        NAXX_NPC_ANUB_REKHAN       = 15956,
        NAXX_NPC_CRYPT_GUARD       = 16573,
        NAXX_NPC_CORPSE_SCARAB     = 16698,
        NAXX_NPC_FAERLINA          = 15953,
        NAXX_NPC_FOLLOWER          = 16505,
        NAXX_NPC_WORSHIPPER        = 16506,
        NAXX_NPC_MAEXXNA           = 15952,
        NAXX_NPC_WEB_WRAP          = 16486,
        NAXX_NPC_SPIDERLING        = 17055,
        NAXX_NPC_NOTH              = 15954,
        NAXX_NPC_PLAGUED_GUARDIAN  = 16981,
        NAXX_NPC_PLAGUED_CONSTRUCT = 16982,
        NAXX_NPC_PLAGUED_CHAMPION  = 16983,
        NAXX_NPC_PLAGUED_WARRIOR   = 16984,
        NAXX_NPC_HEIGAN            = 15936,
        NAXX_NPC_PLAGUE_WAVE       = 17293,
        NAXX_NPC_LOATHEB           = 16011,
        NAXX_NPC_SPORE             = 16286,
        NAXX_NPC_RAZUVIOUS         = 16061,
        NAXX_NPC_UNDERSTUDY        = 16803,
        NAXX_NPC_GOTHIK            = 16060,
        NAXX_NPC_MOGRAINE          = 16062,
        NAXX_NPC_ZELIEK            = 16063,
        NAXX_NPC_THANE             = 16064,
        NAXX_NPC_BLAUMEUX          = 16065,
        NAXX_NPC_PATCHWERK         = 16028,
        NAXX_NPC_GROBBULUS         = 15931,
        NAXX_NPC_FALLOUT_SLIME     = 16290,
        NAXX_NPC_POISON_CLOUD      = 16363,
        NAXX_NPC_GLUTH             = 15932,
        NAXX_NPC_ZOMBIE_CHOW       = 16360,
        NAXX_NPC_THADDIUS          = 15928,
        NAXX_NPC_STALAGG           = 15929,
        NAXX_NPC_FEUGEN            = 15930,
        NAXX_NPC_SAPPHIRON         = 15989,
        NAXX_NPC_BLIZZARD          = 16474,
        NAXX_NPC_KELTHUZAD         = 15990,
        NAXX_NPC_SOLDIER_FROZEN    = 16427,
        NAXX_NPC_UNSTOPPABLE_ABOM  = 16428,
        NAXX_NPC_SOUL_WEAVER       = 16429,
        NAXX_NPC_GUARDIAN_ICECROWN = 16441,
        NAXX_NPC_LIVING_POISON     = 16027,

        NAXX_GO_ICEBLOCK           = 181247,
    };

    enum NaxxActionSpellIds : uint32
    {
        NAXX_SPELL_MIND_CONTROL       = 10912,
        NAXX_SPELL_WIDOWS_EMBRACE     = 28732,
        NAXX_SPELL_NECROTIC_POISON    = 28776,
        NAXX_SPELL_CURSE_PLAGUEBRING  = 29213,
        NAXX_SPELL_CRIPPLE            = 29212,
        NAXX_SPELL_NOTH_IMMUNE_ALL    = 29230,
        NAXX_SPELL_DECREPIT_FEVER     = 29998,
        NAXX_SPELL_PLAGUE_CLOUD       = 29350,
        NAXX_SPELL_PLAGUE_WAVE_SLOW   = 29351,
        NAXX_SPELL_PLAGUE_WAVE_FAST   = 30114,
        NAXX_SPELL_INEVITABLE_DOOM    = 29204,
        NAXX_SPELL_FUNGAL_BLOOM       = 29232,
        NAXX_SPELL_UNDERSTUDY_TAUNT   = 29060,
        NAXX_SPELL_UNDERSTUDY_SW      = 29061,
        NAXX_SPELL_MARK_KORTHAZZ      = 28832,
        NAXX_SPELL_MARK_BLAUMEUX      = 28833,
        NAXX_SPELL_MARK_MOGRAINE      = 28834,
        NAXX_SPELL_MARK_ZELIEK        = 28835,
        NAXX_SPELL_MORTAL_WOUND       = 25646,
        NAXX_SPELL_GLUTH_FRENZY       = 28371,
        NAXX_SPELL_TRANQUILIZING_SHOT = 19801,
        NAXX_SPELL_DECIMATE           = 28374,
        NAXX_SPELL_POSITIVE_CHARGE    = 28059,
        NAXX_SPELL_NEGATIVE_CHARGE    = 28084,
        NAXX_SPELL_LIFE_DRAIN         = 28542,
        NAXX_SPELL_KT_CHANNEL_VISUAL  = 29423,
        NAXX_SPELL_KT_FROST_BLAST     = 27808,
        NAXX_SPELL_KT_CHAINS          = 28410,
        NAXX_SPELL_SHACKLE_R1         = 9484,
        NAXX_SPELL_SHACKLE_R2         = 9485,
        NAXX_SPELL_SHACKLE_R3         = 10955,
    };

    float ResolveNaxxZ(Player* bot, float x, float y, float refZ)
    {
        float z = refZ;
        if (bot)
            bot->UpdateGroundPositionZ(x, y, z);
        if (!std::isfinite(z) || std::fabs(z - refZ) > 15.0f)
            return refZ;
        return z;
    }

    Creature* FindNaxxCombatBoss(PlayerbotAI* ai, uint32 entry)
    {
        if (!ai)
            return nullptr;
        auto checkUnit = [ai, entry](ObjectGuid const& guid) -> Creature*
        {
            if (!guid)
                return nullptr;
            Creature* c = ai->GetCreature(guid);
            if (c && c->GetEntry() == entry && c->IsAlive() && c->IsInWorld())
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

    std::list<Creature*> FindAliveNaxxCreatures(Player* bot, uint32 entry, float maxRange)
    {
        std::list<Creature*> result;
        if (!bot || !bot->IsInWorld())
            return result;
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());
        for (Unit* u : units)
        {
            Creature* c = dynamic_cast<Creature*>(u);
            if (c && c->IsAlive() && c->IsInWorld())
                result.push_back(c);
        }
        return result;
    }

    Creature* FindClosestAliveNaxxCreature(Player* bot, uint32 entry, float maxRange)
    {
        Creature* best = nullptr;
        float bestDist = FLT_MAX;
        for (Creature* c : FindAliveNaxxCreatures(bot, entry, maxRange))
        {
            float const d = bot->GetDistance(c);
            if (d < bestDist)
            {
                bestDist = d;
                best = c;
            }
        }
        return best;
    }

    void FaceImmediately(Player* bot, Unit* target)
    {
        if (bot && target && target != bot && !sServerFacade.IsInFront(bot, target, sPlayerbotAIConfig.sightDistance, CAST_ANGLE_IN_FRONT))
            sServerFacade.SetFacingTo(bot, target);
    }

    void SetCombatTarget(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return;
        ObjectGuid const guid = target->GetObjectGuid();
        AiObjectContext* context = ai->GetAiObjectContext();
        if (AI_VALUE(ObjectGuid, "current target") != guid)
        {
            bot->SetSelectionGuid(guid);
            SET_AI_VALUE(ObjectGuid, "current target", guid);
            SET_AI_VALUE(ObjectGuid, "attack target", guid);
        }
    }

    bool TryNaxxTankTaunt(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target || target->GetVictim() == bot)
            return false;
        FaceImmediately(bot, target);
        switch (bot->getClass())
        {
            case CLASS_WARRIOR:
                if (ai->CanCastSpell(355, target, 0))
                    return ai->CastSpell(355, target);
                if (ai->CanCastSpell(694, target, 0))
                    return ai->CastSpell(694, target);
                if (bot->IsWithinDistInMap(target, 10.0f) && ai->CanCastSpell(1161, bot, 0))
                    return ai->CastSpell(1161, bot);
                break;
            case CLASS_DRUID:
                if (ai->CanCastSpell(6795, target, 0))
                    return ai->CastSpell(6795, target);
                if (bot->IsWithinDistInMap(target, 10.0f) && ai->CanCastSpell(5209, bot, 0))
                    return ai->CastSpell(5209, bot);
                break;
            case CLASS_PALADIN:
                if (!bot->HasAura(25780) && ai->CanCastSpell(25780, bot, 0))
                    ai->CastSpell(25780, bot);
                if (ai->CanCastSpell(20271, target, 0))
                    return ai->CastSpell(20271, target);
                if (ai->CanCastSpell(853, target, 0))
                    return ai->CastSpell(853, target);
                break;
            default:
                break;
        }
        return false;
    }

    bool CastCharmedSpell(Player* bot, Unit* charm, uint32 spellId, Unit* target)
    {
        if (!bot || !charm || !charm->IsAlive())
            return false;

        SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(spellId);
        if (!spellInfo || !charm->IsSpellReady(*spellInfo))
            return false;

        if (charm->HasSpell(spellId))
        {
            SpellCastTargets targets;
            if (target)
                targets.setUnitTarget(target);
            WorldPacket pkt(CMSG_PET_CAST_SPELL);
            pkt << charm->GetObjectGuid() << spellId;
            targets.write(pkt);
            bot->GetSession()->HandlePetCastSpellOpcode(pkt);
            return true;
        }

        return charm->CastSpell(target ? target : charm, spellId, TRIGGERED_NONE) == SPELL_CAST_OK;
    }

    bool IsPrimaryTank(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot || !ai->IsTank(bot))
            return false;
        if (SquadBlackboard* squad = ai->GetSquadBlackboard())
        {
            if (squad->GetAssignedTankCount() > 0)
                return squad->IsPrimaryTank(bot->GetObjectGuid());
        }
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
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) && m->GetObjectGuid() == mtGuid)
                    return false;
            }
        }
        Player* chosen = nullptr;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m) || !PlayerbotAI::IsTank(m))
                continue;
            if (m->GetObjectGuid() == group->GetLeaderGuid())
            {
                chosen = m;
                break;
            }
            if (!chosen || m->GetObjectGuid() < chosen->GetObjectGuid())
                chosen = m;
        }
        return !chosen || chosen == bot;
    }

    uint32 GetMaxMarkStacks(Unit const* unit)
    {
        if (!unit)
            return 0;
        uint32 maxStacks = 0;
        for (uint32 id : { NAXX_SPELL_MARK_KORTHAZZ, NAXX_SPELL_MARK_BLAUMEUX, NAXX_SPELL_MARK_MOGRAINE, NAXX_SPELL_MARK_ZELIEK })
        {
            if (SpellAuraHolder const* h = unit->GetSpellAuraHolder(id))
                maxStacks = std::max(maxStacks, h->GetStackAmount());
        }
        return maxStacks;
    }

    uint32 GetAssignedHorsemanEntry(PlayerbotAI* ai, Player* bot)
    {
        static constexpr uint32 kEntries[4] = { NAXX_NPC_THANE, NAXX_NPC_MOGRAINE, NAXX_NPC_BLAUMEUX, NAXX_NPC_ZELIEK };
        if (!ai->IsTank(bot))
        {
            for (uint32 e : kEntries)
            {
                if (!FindAliveNaxxCreatures(bot, e, 160.0f).empty())
                    return e;
            }
            return NAXX_NPC_THANE;
        }

        size_t myIdx = 0;
        SquadBlackboard* squad = ai->GetSquadBlackboard();
        int8 const tankSlot = squad ? squad->GetTankSlotIndex(bot->GetObjectGuid()) : -1;
        if (tankSlot >= 0)
        {
            myIdx = static_cast<size_t>(tankSlot);
        }
        else
        {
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

            for (size_t i = 0; i < tanks.size(); ++i)
            {
                if (tanks[i] == bot)
                {
                    myIdx = i;
                    break;
                }
            }
        }
        uint32 assigned = kEntries[myIdx % 4];
        if (FindAliveNaxxCreatures(bot, assigned, 160.0f).empty())
        {
            for (uint32 e : kEntries)
            {
                if (!FindAliveNaxxCreatures(bot, e, 160.0f).empty())
                    return e;
            }
        }
        return assigned;
    }

    void GetHorsemanCornerPos(uint32 entry, float& outX, float& outY, float& outZ)
    {
        switch (entry)
        {
            case NAXX_NPC_THANE:    outX = 2512.0f; outY = -3018.0f; outZ = 241.3f; break;
            case NAXX_NPC_MOGRAINE: outX = 2588.0f; outY = -2944.0f; outZ = 241.3f; break;
            case NAXX_NPC_BLAUMEUX: outX = 2460.0f; outY = -2968.0f; outZ = 241.3f; break;
            case NAXX_NPC_ZELIEK:   outX = 2532.0f; outY = -2892.0f; outZ = 241.3f; break;
            default:                outX = 2574.0f; outY = -3000.0f; outZ = 241.3f; break;
        }
    }

    bool ShouldBotBeOnLiveSide(PlayerbotAI* ai, Player* bot)
    {
        if (ai->IsHeal(bot) || ai->IsTank(bot))
        {
            if (SquadBlackboard* squad = ai->GetSquadBlackboard())
            {
                int8 const stickySide = squad->GetStickySide(bot->GetObjectGuid());
                if (stickySide >= 0)
                    return stickySide == 0;
            }

            uint32 idx = 0;
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID)
                        continue;
                    if (ai->IsHeal(bot) && PlayerbotAI::IsHeal(m) && m->GetObjectGuid() < bot->GetObjectGuid())
                        ++idx;
                    else if (ai->IsTank(bot) && PlayerbotAI::IsTank(m) && m->GetObjectGuid() < bot->GetObjectGuid())
                        ++idx;
                }
            }
            return (idx % 2) == 0;
        }
        uint8 const cls = bot->getClass();
        return cls == CLASS_WARRIOR || cls == CLASS_ROGUE || cls == CLASS_HUNTER ||
               (cls == CLASS_DRUID && !ai->IsRanged(bot)) ||
               (cls == CLASS_SHAMAN && !ai->IsRanged(bot)) ||
               cls == CLASS_PALADIN;
    }

    bool IsGothikCentralGateOpen(Player* bot)
    {
        if (!bot || !bot->IsInWorld())
            return false;
        if (Map* map = bot->GetMap())
        {
            if (InstanceData const* inst = map->GetInstanceData())
            {
                uint32 const d = inst->GetData(7); // TYPE_GOTHIK
                if (d == NAXX_ENC_SPECIAL || d == NAXX_ENC_DONE)
                    return true;
            }
        }
        GameObject* gate = nullptr;
        MaNGOS::NearestGameObjectEntryInObjectRangeCheck go_check(*bot, 181170, 120.0f);
        MaNGOS::GameObjectSearcher<MaNGOS::NearestGameObjectEntryInObjectRangeCheck> searcher(gate, go_check);
        Cell::VisitGridObjects(bot, searcher, 120.0f, ai::IsInParallelBotSense());
        return gate && gate->GetGoState() == GO_STATE_ACTIVE;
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
            return (idx % 2) == 0;
        }
        return !ai->IsRanged(bot);
    }

    bool IsShackleSpellId(uint32 spellId)
    {
        return spellId == NAXX_SPELL_SHACKLE_R1 || spellId == NAXX_SPELL_SHACKLE_R2 || spellId == NAXX_SPELL_SHACKLE_R3;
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
}

bool MoveAwayFromNaxxLivingPoisonAction::Execute(Event& event)
{
    if (MoveAwayFromCreature::Execute(event))
        return true;

    Creature* blob = FindClosestAliveNaxxCreature(bot, NAXX_NPC_LIVING_POISON, 9.0f);
    if (!blob || !ai->CanMove())
        return false;

    WorldPosition const botPos(bot);
    WorldPosition const blobPos(blob);
    float const baseAngle = blobPos.getAngleTo(botPos);
    for (int i = 0; i < 8; ++i)
    {
        float const angle = baseAngle + (i % 2 == 0 ? 1.0f : -1.0f) * float((i + 1) / 2) * (M_PI_F * 0.25f);
        float const candX = bot->GetPositionX() + 8.5f * std::cos(angle);
        float const candY = bot->GetPositionY() + 8.5f * std::sin(angle);
        float const candZ = ResolveNaxxZ(bot, candX, candY, bot->GetPositionZ());
        if (botPos.canPathTo(WorldPosition(bot->GetMapId(), candX, candY, candZ), bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, IsReaction(), false, true))
                return true;
        }
    }
    return false;
}

bool AnubRekhanLocustSwarmAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_ANUB_REKHAN);
    if (!boss || !ai->CanMove())
        return false;

    static constexpr float kCenterX = 3275.0f;
    static constexpr float kCenterY = -3476.0f;
    static constexpr float kCenterZ = 287.1f;

    if (ai->IsTank(bot) && (boss->GetVictim() == bot || IsPrimaryTank(ai, bot)))
    {
        float const curAngle = std::atan2(bot->GetPositionY() - kCenterY, bot->GetPositionX() - kCenterX);
        float const nextAngle = curAngle - 0.45f; // Clockwise around 42y outer ring
        float const targetX = kCenterX + 42.0f * std::cos(nextAngle);
        float const targetY = kCenterY + 42.0f * std::sin(nextAngle);
        float const targetZ = ResolveNaxxZ(bot, targetX, targetY, kCenterZ);
        if (MoveTo(bot->GetMapId(), targetX, targetY, targetZ, false, IsReaction(), false, true))
        {
            SetDuration(800);
            return true;
        }
        return false;
    }

    WorldPosition const bossPos(boss);
    WorldPosition const botPos(bot);
    float const awayAngle = bossPos.getAngleTo(botPos);
    for (float offset : { 0.0f, 0.5f, -0.5f, 1.0f, -1.0f })
    {
        float const angle = awayAngle + offset;
        float candX = boss->GetPositionX() + 36.0f * std::cos(angle);
        float candY = boss->GetPositionY() + 36.0f * std::sin(angle);
        float const r = std::hypot(candX - kCenterX, candY - kCenterY);
        if (r > 43.0f)
        {
            candX = kCenterX + (candX - kCenterX) * (43.0f / r);
            candY = kCenterY + (candY - kCenterY) * (43.0f / r);
        }
        float const candZ = ResolveNaxxZ(bot, candX, candY, kCenterZ);
        if (std::hypot(candX - boss->GetPositionX(), candY - boss->GetPositionY()) >= 33.0f &&
            botPos.canPathTo(WorldPosition(bot->GetMapId(), candX, candY, candZ), bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, IsReaction(), false, true))
            {
                SetDuration(800);
                return true;
            }
        }
    }
    return false;
}

bool AnubRekhanAddControlAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    if (Creature* guard = FindClosestAliveNaxxCreature(bot, NAXX_NPC_CRYPT_GUARD, 60.0f))
    {
        bool const attacked = Attack(requester, guard);
        if (ai->IsTank(bot))
            TryNaxxTankTaunt(ai, bot, guard);
        return attacked;
    }
    if (Creature* scarab = FindClosestAliveNaxxCreature(bot, NAXX_NPC_CORPSE_SCARAB, 35.0f))
    {
        return Attack(requester, scarab);
    }
    return false;
}

bool AnubRekhanImpaleSpreadAction::Execute(Event& event)
{
    if (!ai->CanMove())
        return false;

    std::vector<WorldPosition> allies;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m) || PlayerbotAI::IsTank(m))
                continue;
            if (sServerFacade.GetDistance2d(bot, m) < 40.0f)
                allies.emplace_back(m);
        }
    }
    if (allies.empty())
        return false;

    WorldPosition const botPos(bot);
    float const baseAngle = float((bot->GetGUIDLow() * 47) % 360) * (M_PI_F / 180.0f);
    for (int i = 0; i < 8; ++i)
    {
        float const angle = baseAngle + float(i) * (M_PI_F * 0.25f);
        float const candX = bot->GetPositionX() + 10.0f * std::cos(angle);
        float const candY = bot->GetPositionY() + 10.0f * std::sin(angle);
        float const candZ = ResolveNaxxZ(bot, candX, candY, bot->GetPositionZ());
        if (std::hypot(candX - 3275.0f, candY + 3476.0f) > 40.0f)
            continue;
        bool clear = true;
        for (WorldPosition const& a : allies)
        {
            if (std::hypot(candX - a.getX(), candY - a.getY()) < 8.0f)
            {
                clear = false;
                break;
            }
        }
        if (clear && botPos.canPathTo(WorldPosition(bot->GetMapId(), candX, candY, candZ), bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, false, false, true))
                return true;
        }
    }
    return false;
}

bool FaerlinaRainOfFireAction::Execute(Event& event)
{
    if (!ai->CanMove())
        return false;

    WorldPosition const botPos(bot);
    float const baseAngle = float((bot->GetGUIDLow() * 53) % 360) * (M_PI_F / 180.0f);
    for (int i = 0; i < 8; ++i)
    {
        float const angle = baseAngle + float(i) * (M_PI_F * 0.25f);
        float const candX = bot->GetPositionX() + 9.0f * std::cos(angle);
        float const candY = bot->GetPositionY() + 9.0f * std::sin(angle);
        float const candZ = ResolveNaxxZ(bot, candX, candY, bot->GetPositionZ());
        if (candZ <= 265.0f && botPos.canPathTo(WorldPosition(bot->GetMapId(), candX, candY, candZ), bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, IsReaction(), false, true))
            {
                SetDuration(800);
                return true;
            }
        }
    }
    return false;
}

bool FaerlinaWorshipperControlAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_FAERLINA);
    if (!boss)
        return false;

    if (Unit* charm = bot->GetCharm())
    {
        if (!charm->IsAlive() || charm->GetEntry() != NAXX_NPC_WORSHIPPER)
            return false;

        if (!charm->IsWithinDistInMap(boss, 4.0f))
        {
            charm->GetMotionMaster()->MoveChase(boss, 2.0f);
            SetDuration(400);
            return true;
        }

        if (CastCharmedSpell(bot, charm, NAXX_SPELL_WIDOWS_EMBRACE, nullptr))
        {
            SetDuration(800);
            return true;
        }
        return false;
    }

    if (bot->getClass() != CLASS_PRIEST || !bot->HasSpell(NAXX_SPELL_MIND_CONTROL) || !bot->IsSpellReady(NAXX_SPELL_MIND_CONTROL))
        return false;

    Creature* targetWorshipper = nullptr;
    for (Creature* w : FindAliveNaxxCreatures(bot, NAXX_NPC_WORSHIPPER, 50.0f))
    {
        if (!w->HasCharmer())
        {
            targetWorshipper = w;
            break;
        }
    }
    if (!targetWorshipper)
        return false;

    if (!bot->IsWithinDistInMap(targetWorshipper, 20.0f))
    {
        if (ai->CanMove())
            return MoveNear(targetWorshipper, 18.0f);
        return false;
    }

    FaceImmediately(bot, targetWorshipper);
    if (ai->CanCastSpell(NAXX_SPELL_MIND_CONTROL, targetWorshipper, 0))
    {
        if (ai->CastSpell(NAXX_SPELL_MIND_CONTROL, targetWorshipper))
        {
            SetDuration(1500);
            return true;
        }
    }
    return false;
}

bool FaerlinaFollowerFocusAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    if (Creature* follower = FindClosestAliveNaxxCreature(bot, NAXX_NPC_FOLLOWER, 60.0f))
        return Attack(requester, follower);
    if (Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_FAERLINA))
        return Attack(requester, boss);
    return false;
}

bool MaexxnaWebSprayPrepAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_MAEXXNA);
    if (!boss)
        return false;

    Unit* victim = boss->GetVictim();
    if (!victim || !sServerFacade.IsAlive(victim))
        return false;

    if (!bot->IsWithinDistInMap(victim, 38.0f))
    {
        if (ai->CanMove())
            return MoveNear(victim, 32.0f);
        return false;
    }

    FaceImmediately(bot, victim);
    if (victim->HasAura(NAXX_SPELL_NECROTIC_POISON))
    {
        uint32 dispelSpell = 0;
        switch (bot->getClass())
        {
            case CLASS_PALADIN: dispelSpell = 4987; break;
            case CLASS_SHAMAN:  dispelSpell = 526; break;
            case CLASS_DRUID:   dispelSpell = bot->HasSpell(2893) ? 2893 : 8946; break;
            default: break;
        }
        if (dispelSpell && ai->CanCastSpell(dispelSpell, victim, 0) && ai->CastSpell(dispelSpell, victim))
        {
            SetDuration(sPlayerbotAIConfig.globalCoolDown);
            return true;
        }
    }

    // Pre-HoT / PW:S the MT before 40s Web Spray stun
    switch (bot->getClass())
    {
        case CLASS_PRIEST:
            if (!victim->HasAura(10901) && !victim->HasAura(17) && ai->CanCastSpell("power word: shield", victim, 0))
                return ai->CastSpell("power word: shield", victim);
            if (ai->CanCastSpell("renew", victim, 0))
                return ai->CastSpell("renew", victim);
            break;
        case CLASS_DRUID:
            if (ai->CanCastSpell("rejuvenation", victim, 0))
                return ai->CastSpell("rejuvenation", victim);
            if (ai->CanCastSpell("regrowth", victim, 0))
                return ai->CastSpell("regrowth", victim);
            break;
        case CLASS_PALADIN:
            if (ai->CanCastSpell("holy light", victim, 0))
                return ai->CastSpell("holy light", victim);
            break;
        case CLASS_SHAMAN:
            if (ai->CanCastSpell("healing wave", victim, 0))
                return ai->CastSpell("healing wave", victim);
            break;
        default:
            break;
    }
    return false;
}

bool MaexxnaWebWrapFocusAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    if (Creature* wrap = FindClosestAliveNaxxCreature(bot, NAXX_NPC_WEB_WRAP, 60.0f))
        return Attack(requester, wrap);
    return false;
}

bool MaexxnaSpiderlingsAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    if (Creature* spider = FindClosestAliveNaxxCreature(bot, NAXX_NPC_SPIDERLING, 40.0f))
    {
        bool const ok = Attack(requester, spider);
        if (ai->IsTank(bot))
            TryNaxxTankTaunt(ai, bot, spider);
        return ok;
    }
    return false;
}

bool NothDecurseAction::Execute(Event& event)
{
    uint32 const decurseSpell = (bot->getClass() == CLASS_MAGE) ? 475 : (bot->getClass() == CLASS_DRUID ? 2782 : 0);
    if (!decurseSpell)
        return false;

    Player* best = nullptr;
    int32 bestDur = INT32_MAX;
    auto checkMember = [&](Player* m)
    {
        if (!m || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m))
            return;
        if (SpellAuraHolder const* h = m->GetSpellAuraHolder(NAXX_SPELL_CURSE_PLAGUEBRING))
        {
            if (bot->IsWithinDistInMap(m, 40.0f) && h->GetAuraDuration() < bestDur)
            {
                bestDur = h->GetAuraDuration();
                best = m;
            }
        }
    };
    checkMember(bot);
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            checkMember(ref->getSource());
    }
    if (!best)
        return false;
    if (!bot->IsWithinDistInMap(best, 30.0f) && ai->CanMove())
        return MoveNear(best, 26.0f);
    FaceImmediately(bot, best);
    if (ai->CanCastSpell(decurseSpell, best, 0) && ai->CastSpell(decurseSpell, best))
    {
        SetDuration(sPlayerbotAIConfig.globalCoolDown);
        return true;
    }
    return false;
}

bool NothCrippleDispelAction::Execute(Event& event)
{
    uint32 dispelSpell = 0;
    if (bot->getClass() == CLASS_PRIEST)
        dispelSpell = bot->HasSpell(988) ? 988 : 527;
    else if (bot->getClass() == CLASS_PALADIN)
        dispelSpell = 4987;
    if (!dispelSpell)
        return false;

    Player* target = bot->HasAura(NAXX_SPELL_CRIPPLE) ? bot : nullptr;
    if (!target)
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMapId() == NAXX_MAP_ID && sServerFacade.IsAlive(m) &&
                    m->HasAura(NAXX_SPELL_CRIPPLE) && bot->IsWithinDistInMap(m, 40.0f))
                {
                    target = m;
                    if (PlayerbotAI::IsTank(m))
                        break;
                }
            }
        }
    }
    if (!target)
        return false;
    FaceImmediately(bot, target);
    if (ai->CanCastSpell(dispelSpell, target, 0) && ai->CastSpell(dispelSpell, target))
    {
        SetDuration(sPlayerbotAIConfig.globalCoolDown);
        return true;
    }
    return false;
}

bool NothBlinkThreatHoldAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_NOTH);
    if (!boss || !ai->IsTank(bot))
        return false;

    SetCombatTarget(ai, bot, boss);
    if (!boss->CanReachWithMeleeAttack(bot) && ai->CanMove())
    {
        if (MoveNear(boss, 4.0f))
            return true;
    }
    return TryNaxxTankTaunt(ai, bot, boss);
}

bool NothAddFocusAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    for (uint32 e : { NAXX_NPC_PLAGUED_GUARDIAN, NAXX_NPC_PLAGUED_CONSTRUCT, NAXX_NPC_PLAGUED_CHAMPION, NAXX_NPC_PLAGUED_WARRIOR })
    {
        if (Creature* add = FindClosestAliveNaxxCreature(bot, e, 80.0f))
        {
            bool const ok = Attack(requester, add);
            if (ai->IsTank(bot))
                TryNaxxTankTaunt(ai, bot, add);
            return ok;
        }
    }
    return false;
}

bool HeiganDanceAction::Execute(Event& event)
{
    if (!ai->CanMove())
        return false;

    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_HEIGAN);
    bool const p2 = boss && (boss->HasAura(NAXX_SPELL_PLAGUE_CLOUD) ||
        (boss->GetPositionZ() > 275.5f && !boss->CanReachWithMeleeAttack(boss->GetVictim() ? boss->GetVictim() : bot)));
    bool const isRangedCaster = !ai->IsTank(bot) && (ai->IsRanged(bot) || ai->IsHeal(bot));

    if (!p2 && isRangedCaster)
    {
        float const tx = 2795.0f;
        float const ty = -3709.0f;
        float const tz = ResolveNaxxZ(bot, tx, ty, 276.6f);
        if (MoveTo(bot->GetMapId(), tx, ty, tz, false, IsReaction(), false, true))
        {
            SetDuration(600);
            return true;
        }
        return false;
    }

    static constexpr float kSectors[4][2] = {
        { 2798.0f, -3674.0f },
        { 2769.0f, -3666.0f },
        { 2754.0f, -3686.0f },
        { 2763.0f, -3716.0f },
    };

    uint32 safeSector = 1;
    if (Creature* wave = FindClosestAliveNaxxCreature(bot, NAXX_NPC_PLAGUE_WAVE, 100.0f))
    {
        Aura const* aura = wave->GetAura(NAXX_SPELL_PLAGUE_WAVE_FAST, EFFECT_INDEX_0);
        if (!aura)
            aura = wave->GetAura(NAXX_SPELL_PLAGUE_WAVE_SLOW, EFFECT_INDEX_0);
        if (aura)
        {
            static constexpr uint32 kSafeForNext[6] = { 1, 2, 3, 4, 3, 2 };
            safeSector = kSafeForNext[aura->GetAuraTicks() % 6];
        }
    }

    float const tx = kSectors[safeSector - 1][0];
    float const ty = kSectors[safeSector - 1][1];
    float const tz = ResolveNaxxZ(bot, tx, ty, 273.6f);
    if (MoveTo(bot->GetMapId(), tx, ty, tz, false, IsReaction(), false, true))
    {
        SetDuration(500);
        return true;
    }
    return false;
}

bool HeiganDecrepitFeverCleanseAction::Execute(Event& event)
{
    uint32 cleanseSpell = 0;
    if (bot->getClass() == CLASS_PRIEST)
        cleanseSpell = bot->HasSpell(552) ? 552 : 528;
    else if (bot->getClass() == CLASS_PALADIN)
        cleanseSpell = bot->HasSpell(4987) ? 4987 : 1152;
    else if (bot->getClass() == CLASS_SHAMAN)
        cleanseSpell = 2870;
    if (!cleanseSpell)
        return false;

    Player* target = bot->HasAura(NAXX_SPELL_DECREPIT_FEVER) ? bot : nullptr;
    if (!target)
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMapId() == NAXX_MAP_ID && sServerFacade.IsAlive(m) &&
                    m->HasAura(NAXX_SPELL_DECREPIT_FEVER) && bot->IsWithinDistInMap(m, 40.0f))
                {
                    target = m;
                    break;
                }
            }
        }
    }
    if (!target)
        return false;
    FaceImmediately(bot, target);
    if (ai->CanCastSpell(cleanseSpell, target, 0) && ai->CastSpell(cleanseSpell, target))
    {
        SetDuration(sPlayerbotAIConfig.globalCoolDown);
        return true;
    }
    return false;
}

bool LoathebDoomSurvivalAction::Execute(Event& event)
{
    Player* requester = GetMaster();
    if (!bot->HasAura(17548) && bot->HasItemCount(13459, 1) && sServerFacade.IsSpellReady(bot, 17548, 13459))
    {
        if (UseItem(requester, 13459, bot))
        {
            SetDuration(sPlayerbotAIConfig.globalCoolDown);
            return true;
        }
    }
    if (bot->GetHealthPercent() <= 65.0f)
    {
        for (uint32 hsId : { 19013u, 9421u, 5510u })
        {
            if (bot->HasItemCount(hsId, 1) && UseItem(requester, hsId, bot))
            {
                SetDuration(sPlayerbotAIConfig.globalCoolDown);
                return true;
            }
        }
    }
    return false;
}

bool LoathebHealChainAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_LOATHEB);
    if (!boss)
        return false;
    Unit* victim = boss->GetVictim();
    if (!victim || !sServerFacade.IsAlive(victim))
        return false;

    if (!bot->IsWithinDistInMap(victim, 38.0f))
    {
        if (ai->CanMove())
            return MoveNear(victim, 32.0f);
        return false;
    }

    FaceImmediately(bot, victim);
    char const* bigHeal = nullptr;
    switch (bot->getClass())
    {
        case CLASS_PRIEST:  bigHeal = "greater heal"; break;
        case CLASS_DRUID:   bigHeal = "healing touch"; break;
        case CLASS_PALADIN: bigHeal = "holy light"; break;
        case CLASS_SHAMAN:  bigHeal = "healing wave"; break;
        default: break;
    }
    if (bigHeal && ai->CanCastSpell(bigHeal, victim, 0) && ai->CastSpell(bigHeal, victim))
    {
        SetDuration(sPlayerbotAIConfig.globalCoolDown);
        return true;
    }
    return false;
}

bool LoathebSporeRotationAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    Creature* spore = FindClosestAliveNaxxCreature(bot, NAXX_NPC_SPORE, 60.0f);
    if (!spore)
        return false;

    if (!bot->IsWithinDistInMap(spore, 6.0f) && ai->CanMove())
        MoveNear(spore, 4.0f);

    return Attack(requester, spore);
}

bool RazuviousUnderstudyControlAction::Execute(Event& event)
{
    static constexpr uint32 kNaxxRazuviousUnderstudyTaskTag = 0x5001u;

    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_RAZUVIOUS);
    if (!boss)
        return false;

    SquadBlackboard* squad = ai->GetSquadBlackboard();

    if (Unit* charm = bot->GetCharm())
    {
        if (!charm->IsAlive() || charm->GetEntry() != NAXX_NPC_UNDERSTUDY)
            return false;

        if (squad)
            squad->GetOrClaimStickyTask(kNaxxRazuviousUnderstudyTaskTag, charm->GetGUIDLow(), bot->GetObjectGuid(), charm->GetObjectGuid(), 45000u);

        if (!charm->CanReachWithMeleeAttack(boss))
            charm->GetMotionMaster()->MoveChase(boss);

        Unit* bossVictim = boss->GetVictim();
        bool const activeUnderstudyHasSw = bossVictim && bossVictim->GetEntry() == NAXX_NPC_UNDERSTUDY &&
                                           bossVictim->HasAura(NAXX_SPELL_UNDERSTUDY_SW);

        if (bossVictim == charm || !activeUnderstudyHasSw)
        {
            if (!charm->HasAura(NAXX_SPELL_UNDERSTUDY_SW))
                CastCharmedSpell(bot, charm, NAXX_SPELL_UNDERSTUDY_SW, charm);
            if (bossVictim != charm)
                CastCharmedSpell(bot, charm, NAXX_SPELL_UNDERSTUDY_TAUNT, boss);
        }

        if (charm->GetVictim() != boss)
            charm->Attack(boss, true);

        SetDuration(600);
        return true;
    }

    if (bot->getClass() != CLASS_PRIEST || !bot->HasSpell(NAXX_SPELL_MIND_CONTROL) || !bot->IsSpellReady(NAXX_SPELL_MIND_CONTROL))
        return false;

    std::list<Creature*> understudies = FindAliveNaxxCreatures(bot, NAXX_NPC_UNDERSTUDY, 60.0f);
    understudies.sort([](Creature* a, Creature* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });

    std::vector<Creature*> freeList;
    for (Creature* u : understudies)
    {
        if (!u->HasCharmer())
            freeList.push_back(u);
    }
    if (freeList.empty())
        return false;

    Creature* targetAdd = nullptr;
    if (squad)
    {
        ObjectGuid const selfGuid = bot->GetObjectGuid();

        // 1. Honor existing sticky Understudy assignment for this Priest.
        for (Creature* u : freeList)
        {
            if (squad->GetStickyTaskAssignee(kNaxxRazuviousUnderstudyTaskTag, u->GetGUIDLow()) == selfGuid)
            {
                squad->GetOrClaimStickyTask(kNaxxRazuviousUnderstudyTaskTag, u->GetGUIDLow(), selfGuid, u->GetObjectGuid(), 45000u);
                targetAdd = u;
                break;
            }
        }

        // 2. Otherwise claim the first free, unclaimed Understudy.
        if (!targetAdd)
        {
            for (Creature* u : freeList)
            {
                if (squad->IsMobCcClaimedByOther(u->GetObjectGuid(), selfGuid))
                    continue;
                if (!squad->GetStickyTaskAssignee(kNaxxRazuviousUnderstudyTaskTag, u->GetGUIDLow()).IsEmpty())
                    continue;
                if (squad->GetOrClaimStickyTask(kNaxxRazuviousUnderstudyTaskTag, u->GetGUIDLow(), selfGuid, u->GetObjectGuid(), 45000u) == selfGuid)
                {
                    targetAdd = u;
                    break;
                }
            }
        }

        if (!targetAdd)
            return false;
    }
    else
    {
        std::vector<Player*> priests;
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMapId() == NAXX_MAP_ID && sServerFacade.IsAlive(m) &&
                    m->getClass() == CLASS_PRIEST && m->HasSpell(NAXX_SPELL_MIND_CONTROL))
                    priests.push_back(m);
            }
        }
        std::sort(priests.begin(), priests.end(), [](Player* a, Player* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });

        size_t myIdx = 0;
        for (size_t i = 0; i < priests.size(); ++i)
        {
            if (priests[i] == bot)
            {
                myIdx = i;
                break;
            }
        }
        targetAdd = freeList[myIdx % freeList.size()];
    }

    if (!bot->IsWithinDistInMap(targetAdd, 20.0f))
    {
        if (ai->CanMove())
            return MoveNear(targetAdd, 18.0f);
        return false;
    }

    if (squad && squad->IsMobCcClaimedByOther(targetAdd->GetObjectGuid(), bot->GetObjectGuid()))
        return false;

    FaceImmediately(bot, targetAdd);
    if (ai->CanCastSpell(NAXX_SPELL_MIND_CONTROL, targetAdd, 0) && ai->CastSpell(NAXX_SPELL_MIND_CONTROL, targetAdd))
    {
        if (squad)
            squad->TryClaimCc(targetAdd->GetObjectGuid(), bot->GetObjectGuid(), NAXX_SPELL_MIND_CONTROL, 10000u);
        SetDuration(1500);
        return true;
    }
    return false;
}

bool RazuviousShoutRangeAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_RAZUVIOUS);
    if (!boss || !ai->CanMove())
        return false;

    WorldPosition const bossPos(boss);
    WorldPosition const botPos(bot);
    float const awayAngle = bossPos.getAngleTo(botPos);
    for (float offset : { 0.0f, 0.4f, -0.4f, 0.8f, -0.8f })
    {
        float const angle = awayAngle + offset;
        float const candX = boss->GetPositionX() + 48.0f * std::cos(angle);
        float const candY = boss->GetPositionY() + 48.0f * std::sin(angle);
        float const candZ = ResolveNaxxZ(bot, candX, candY, 275.0f);
        if (botPos.canPathTo(WorldPosition(bot->GetMapId(), candX, candY, candZ), bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, IsReaction(), false, true))
            {
                SetDuration(800);
                return true;
            }
        }
    }
    return false;
}

bool GothikSidePositionAction::Execute(Event& event)
{
    if (!ai->CanMove())
        return false;

    bool const wantLive = ShouldBotBeOnLiveSide(ai, bot);
    float const tx = 2692.0f;
    float const ty = wantLive ? -3398.0f : -3324.0f;
    float const tz = ResolveNaxxZ(bot, tx, ty, 267.7f);
    if (MoveTo(bot->GetMapId(), tx, ty, tz, false, false, false, true))
    {
        SetDuration(800);
        return true;
    }
    return false;
}

bool GothikTargetSelectAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    bool const gateOpen = IsGothikCentralGateOpen(bot);
    bool const onLive = (bot->GetPositionY() <= -3360.78f);

    if (!gateOpen && onLive && !ai->IsTank(bot) && !ai->IsHeal(bot) && CountAliveGothikUndeadAdds(bot) >= 6)
    {
        bot->AttackStop();
        ai->InterruptSpell();
        SET_AI_VALUE(ObjectGuid, "current target", ObjectGuid());
        SET_AI_VALUE(ObjectGuid, "attack target", ObjectGuid());
        SetDuration(1000);
        return true;
    }

    if (gateOpen)
    {
        if (Creature* gothik = FindNaxxCombatBoss(ai, NAXX_NPC_GOTHIK))
        {
            if (!gothik->HasAura(NAXX_SPELL_NOTH_IMMUNE_ALL))
                return Attack(requester, gothik);
        }
    }

    static constexpr uint32 kAddEntries[] = { 16124, 16125, 16126, 16127, 16148, 16149, 16150 };
    Creature* bestAdd = nullptr;
    float bestDist = FLT_MAX;
    for (uint32 entry : kAddEntries)
    {
        for (Creature* c : FindAliveNaxxCreatures(bot, entry, 90.0f))
        {
            if (!gateOpen && ((c->GetPositionY() <= -3360.78f) != onLive))
                continue;
            float const d = bot->GetDistance(c);
            if (d < bestDist)
            {
                bestDist = d;
                bestAdd = c;
            }
        }
    }

    if (bestAdd)
    {
        bool const ok = Attack(requester, bestAdd);
        if (ai->IsTank(bot))
            TryNaxxTankTaunt(ai, bot, bestAdd);
        return ok;
    }

    if (Creature* gothik = FindNaxxCombatBoss(ai, NAXX_NPC_GOTHIK))
    {
        if (!gothik->HasAura(NAXX_SPELL_NOTH_IMMUNE_ALL) && (gateOpen || (gothik->GetPositionY() <= -3360.78f) == onLive))
            return Attack(requester, gothik);
    }

    return false;
}

bool FourHorsemanPositionAction::Execute(Event& event)
{
    if (GetMaxMarkStacks(bot) >= 3)
    {
        if (!ai->CanMove())
            return false;
        float const tz = ResolveNaxxZ(bot, 2574.0f, -3000.0f, 241.3f);
        if (MoveTo(bot->GetMapId(), 2574.0f, -3000.0f, tz, false, false, false, true))
        {
            SetDuration(800);
            return true;
        }
        return false;
    }

    uint32 const targetEntry = GetAssignedHorsemanEntry(ai, bot);
    Creature* horseman = FindClosestAliveNaxxCreature(bot, targetEntry, 160.0f);

    if (ai->IsTank(bot))
    {
        float cx, cy, cz;
        GetHorsemanCornerPos(targetEntry, cx, cy, cz);
        cz = ResolveNaxxZ(bot, cx, cy, cz);
        if (sServerFacade.GetDistance2d(bot, cx, cy) > 8.0f && ai->CanMove())
        {
            if (MoveTo(bot->GetMapId(), cx, cy, cz, false, false, false, true))
            {
                if (horseman)
                {
                    SetCombatTarget(ai, bot, horseman);
                    TryNaxxTankTaunt(ai, bot, horseman);
                }
                SetDuration(700);
                return true;
            }
        }
        if (horseman)
        {
            SetCombatTarget(ai, bot, horseman);
            if (TryNaxxTankTaunt(ai, bot, horseman))
                return true;
        }
        return false;
    }

    if (targetEntry == NAXX_NPC_ZELIEK && !ai->IsHeal(bot) && ai->CanMove())
    {
        WorldPosition const botPos(bot);
        float const baseAngle = float((bot->GetGUIDLow() * 31) % 360) * (M_PI_F / 180.0f);
        for (int i = 0; i < 8; ++i)
        {
            float const angle = baseAngle + float(i) * (M_PI_F * 0.25f);
            float const candX = bot->GetPositionX() + 12.0f * std::cos(angle);
            float const candY = bot->GetPositionY() + 12.0f * std::sin(angle);
            float const candZ = ResolveNaxxZ(bot, candX, candY, 241.3f);
            if (botPos.canPathTo(WorldPosition(bot->GetMapId(), candX, candY, candZ), bot))
            {
                if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, false, false, true))
                    return true;
            }
        }
    }

    if (horseman && !ai->IsHeal(bot))
    {
        Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
        if (targetEntry == NAXX_NPC_THANE && !ai->IsRanged(bot) && bot->GetDistance(horseman) > 6.0f && ai->CanMove())
            MoveNear(horseman, 4.0f);
        return Attack(requester, horseman);
    }

    return false;
}

bool PatchwerkHatefulSoakAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_PATCHWERK);
    if (!boss)
        return false;

    if (ai->IsTank(bot))
    {
        SetCombatTarget(ai, bot, boss);
        if (!boss->CanReachWithMeleeAttack(bot) && ai->CanMove())
            return MoveNear(boss, 3.0f);
        return true;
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
        if (tanks.empty() || healers.empty())
            return false;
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
        Player* tank = tanks[myIdx % tanks.size()];
        if (!bot->IsWithinDistInMap(tank, 38.0f) && ai->CanMove())
            return MoveNear(tank, 32.0f);

        FaceImmediately(bot, tank);
        char const* healSpell = nullptr;
        switch (bot->getClass())
        {
            case CLASS_PRIEST:  healSpell = tank->GetHealthPercent() < 65.0f ? "flash heal" : "greater heal"; break;
            case CLASS_PALADIN: healSpell = tank->GetHealthPercent() < 65.0f ? "flash of light" : "holy light"; break;
            case CLASS_DRUID:   healSpell = "healing touch"; break;
            case CLASS_SHAMAN:  healSpell = "healing wave"; break;
            default: break;
        }
        if (healSpell && ai->CanCastSpell(healSpell, tank, 0) && ai->CastSpell(healSpell, tank))
        {
            SetDuration(sPlayerbotAIConfig.globalCoolDown);
            return true;
        }
        return false;
    }

    // Melee threat cap: use threat-drop or step out briefly
    if (bot->getClass() == CLASS_ROGUE)
    {
        if (ai->CanCastSpell(1966, boss, 0) && ai->CastSpell(1966, boss)) // Feint
            return true;
        if (ai->CanCastSpell(1856, bot, 0) && ai->CastSpell(1856, bot))   // Vanish
            return true;
    }
    if (ai->CanMove())
    {
        WorldPosition const bossPos(boss);
        WorldPosition const botPos(bot);
        float const awayAngle = bossPos.getAngleTo(botPos);
        float const candX = boss->GetPositionX() + 12.0f * std::cos(awayAngle);
        float const candY = boss->GetPositionY() + 12.0f * std::sin(awayAngle);
        float const candZ = ResolveNaxxZ(bot, candX, candY, boss->GetPositionZ());
        if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, false, false, true))
        {
            SetDuration(1200);
            return true;
        }
    }
    return false;
}

bool GrobbulusInjectionRunoutAction::Execute(Event& event)
{
    if (!ai->CanMove())
        return false;

    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_GROBBULUS);
    WorldPosition const botPos(bot);
    WorldPosition const center(boss ? boss : static_cast<WorldObject*>(bot));
    float const baseAngle = boss ? center.getAngleTo(botPos) : 0.0f;

    for (float dist : { 26.0f, 24.0f, 23.0f })
    {
        for (int i = 0; i < 8; ++i)
        {
            float const angle = baseAngle + (i % 2 == 0 ? 1.0f : -1.0f) * float((i + 1) / 2) * (M_PI_F * 0.25f);
            float const candX = center.getX() + dist * std::cos(angle);
            float const candY = center.getY() + dist * std::sin(angle);
            float const candZ = ResolveNaxxZ(bot, candX, candY, bot->GetPositionZ());

            if (boss && std::hypot(candX - boss->GetPositionX(), candY - boss->GetPositionY()) < 22.0f)
                continue;

            bool clearOfAllies = true;
            if (Group* group = bot->GetGroup())
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* m = ref->getSource();
                    if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m) || PlayerbotAI::IsTank(m))
                        continue;
                    if (std::hypot(candX - m->GetPositionX(), candY - m->GetPositionY()) < 12.0f)
                    {
                        clearOfAllies = false;
                        break;
                    }
                }
            }
            if (clearOfAllies && botPos.canPathTo(WorldPosition(bot->GetMapId(), candX, candY, candZ), bot))
            {
                if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, IsReaction(), false, true))
                {
                    SetDuration(800);
                    return true;
                }
            }
        }
    }
    return false;
}

bool GrobbulusWallKiteAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_GROBBULUS);
    if (!boss || !ai->CanMove())
        return false;

    static constexpr float kCenterX = 3281.0f;
    static constexpr float kCenterY = -3311.0f;
    static constexpr float kRingRadius = 26.0f;

    float const curAngle = std::atan2(bot->GetPositionY() - kCenterY, bot->GetPositionX() - kCenterX);
    float const nextAngle = curAngle - 0.35f; // Clockwise step along outer wall
    float const tx = kCenterX + kRingRadius * std::cos(nextAngle);
    float const ty = kCenterY + kRingRadius * std::sin(nextAngle);
    float const tz = ResolveNaxxZ(bot, tx, ty, boss->GetPositionZ());
    if (MoveTo(bot->GetMapId(), tx, ty, tz, false, false, false, true))
    {
        SetDuration(700);
        return true;
    }
    return false;
}

bool GrobbulusRaidBehindAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    if (!ai->IsHeal(bot) && ai->IsRanged(bot))
    {
        if (Creature* slime = FindClosestAliveNaxxCreature(bot, NAXX_NPC_FALLOUT_SLIME, 50.0f))
            return Attack(requester, slime);
    }

    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_GROBBULUS);
    if (!boss || !ai->CanMove())
        return false;

    float const behindAngle = boss->GetOrientation() + M_PI_F;
    float const dist = ai->IsRanged(bot) || ai->IsHeal(bot) ? 16.0f : (boss->GetCombatReach() + bot->GetCombatReach() + 1.5f);
    float const tx = boss->GetPositionX() + dist * std::cos(behindAngle);
    float const ty = boss->GetPositionY() + dist * std::sin(behindAngle);
    float const tz = ResolveNaxxZ(bot, tx, ty, boss->GetPositionZ());
    if (MoveTo(bot->GetMapId(), tx, ty, tz, false, false, false, true))
    {
        SetDuration(600);
        return true;
    }
    return false;
}

bool GluthFrenzyTranqAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_GLUTH);
    if (!boss || !boss->HasAura(NAXX_SPELL_GLUTH_FRENZY))
        return false;

    SetCombatTarget(ai, bot, boss);
    FaceImmediately(bot, boss);
    if (ai->CanCastSpell(NAXX_SPELL_TRANQUILIZING_SHOT, boss, 0))
    {
        uint32 dur = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(NAXX_SPELL_TRANQUILIZING_SHOT, boss, nullptr, false, &dur))
        {
            SetDuration(dur);
            return true;
        }
    }
    return false;
}

bool GluthMortalWoundSwapAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_GLUTH);
    if (!boss || !ai->IsTank(bot))
        return false;

    SetCombatTarget(ai, bot, boss);
    if (!boss->CanReachWithMeleeAttack(bot) && ai->CanMove())
        return MoveNear(boss, 3.5f);

    return TryNaxxTankTaunt(ai, bot, boss);
}

bool GluthDecimateChowAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_GLUTH);
    Creature* bestChow = nullptr;
    float bestDist = FLT_MAX;
    for (Creature* c : FindAliveNaxxCreatures(bot, NAXX_NPC_ZOMBIE_CHOW, 50.0f))
    {
        if (c->GetHealthPercent() <= 15.0f)
        {
            float const d = boss ? boss->GetDistance(c) : bot->GetDistance(c);
            if (d < bestDist)
            {
                bestDist = d;
                bestChow = c;
            }
        }
    }
    if (!bestChow)
        return false;

    if (bot->getClass() == CLASS_MAGE && bot->IsWithinDistInMap(bestChow, 10.0f) && ai->CanCastSpell(122, bot, 0))
        ai->CastSpell(122, bot); // Frost Nova

    return Attack(requester, bestChow);
}

bool GluthChowKiteAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_GLUTH);
    if (boss && !ai->IsTank(bot) && (ai->IsRanged(bot) || ai->IsHeal(bot)) && bot->GetDistance(boss) <= 22.0f && ai->CanMove())
    {
        WorldPosition const bossPos(boss);
        WorldPosition const botPos(bot);
        float const angle = bossPos.getAngleTo(botPos);
        float const tx = boss->GetPositionX() + 26.0f * std::cos(angle);
        float const ty = boss->GetPositionY() + 26.0f * std::sin(angle);
        float const tz = ResolveNaxxZ(bot, tx, ty, boss->GetPositionZ());
        if (MoveTo(bot->GetMapId(), tx, ty, tz, false, false, false, true))
        {
            SetDuration(600);
            return true;
        }
    }

    if (Creature* chow = FindClosestAliveNaxxCreature(bot, NAXX_NPC_ZOMBIE_CHOW, 55.0f))
    {
        if (bot->getClass() == CLASS_HUNTER)
        {
            if (bot->IsWithinDistInMap(chow, 10.0f) && ai->CanCastSpell(13809, bot, 0)) // Frost Trap
                return ai->CastSpell(13809, bot);
            if (ai->CanCastSpell(5116, chow, 0)) // Concussive Shot
                return ai->CastSpell(5116, chow);
        }
        else if (bot->getClass() == CLASS_MAGE)
        {
            if (bot->IsWithinDistInMap(chow, 10.0f) && ai->CanCastSpell(122, bot, 0)) // Frost Nova
                return ai->CastSpell(122, bot);
            if (ai->CanCastSpell(116, chow, 0)) // Frostbolt Rank 1 snare
                return ai->CastSpell(116, chow);
        }
    }
    return false;
}

bool ThaddiusPolarityPositionAction::Execute(Event& event)
{
    if (!ai->CanMove())
        return false;

    float tx = 3498.0f;
    float ty = -2922.0f;
    if (bot->HasAura(NAXX_SPELL_NEGATIVE_CHARGE))
    {
        tx = 3506.0f;
        ty = -2940.0f;
    }
    else if (!bot->HasAura(NAXX_SPELL_POSITIVE_CHARGE))
    {
        return false;
    }

    float const tz = ResolveNaxxZ(bot, tx, ty, 303.0f);
    if (MoveTo(bot->GetMapId(), tx, ty, tz, false, IsReaction(), false, true))
    {
        SetDuration(500);
        return true;
    }
    return false;
}

bool ThaddiusLedgeJumpAction::Execute(Event& event)
{
    if (!ai->CanMove() || bot->GetPositionZ() <= 308.0f)
        return false;

    bool const fromStalagg = (bot->GetPositionX() < 3480.0f);
    float const edgeX = fromStalagg ? 3465.0f : 3509.0f;
    float const edgeY = fromStalagg ? -2934.0f : -2977.0f;
    float const edgeZ = 312.2f;

    if (sServerFacade.GetDistance2d(bot, edgeX, edgeY) > 4.5f)
    {
        if (MoveTo(bot->GetMapId(), edgeX, edgeY, edgeZ, false, false, false, true))
        {
            SetDuration(600);
            return true;
        }
        return false;
    }

    float const landX = fromStalagg ? 3488.0f : 3508.0f;
    float const landY = fromStalagg ? -2932.0f : -2954.0f;
    float landZ = 303.0f;
    bot->UpdateAllowedPositionZ(landX, landY, landZ);
    if (!std::isfinite(landZ) || std::fabs(landZ - 303.0f) > 5.0f)
        landZ = 303.0f;

    WorldPosition const src(bot);
    WorldPosition const landing(bot->GetMapId(), landX, landY, landZ);
    float const angle = src.getAngleTo(landing);
    float const dist = src.sqDistance2d(landing) > 0.1f ? std::sqrt(src.sqDistance2d(landing)) : 1.0f;
    float const hSpeed = std::max(7.0f, bot->GetSpeed(MOVE_RUN));
    float const vSpeed = 7.96f;
    float const timeToLand = dist / hSpeed;

    ai->InterruptSpell(false);
    ai->StopMoving();
    bot->SetOrientation(angle);
    ai->SetJumpDestination(landing);
    ai->SetJumpTime(sWorld.GetCurrentMSTime() + sWorld.GetAverageDiff() * 2 + uint32(timeToLand * float(IN_MILLISECONDS)));

    bot->m_movementInfo.AddMovementFlag(MOVEFLAG_FORWARD);
    bot->m_movementInfo.jump.zspeed = -vSpeed;
    bot->m_movementInfo.jump.cosAngle = std::cos(angle);
    bot->m_movementInfo.jump.sinAngle = std::sin(angle);
    bot->m_movementInfo.jump.xyspeed = hSpeed;
    bot->m_movementInfo.AddMovementFlag(MOVEFLAG_JUMPING);
    WorldPacket jumpPkt(MSG_MOVE_JUMP);
    jumpPkt << bot->m_movementInfo;
    ai->QueuePacket(jumpPkt);

    if (bot->GetMap() && MaNGOS::IsValidMapCoord(landX, landY, landZ))
        bot->GetMap()->PlayerRelocation(bot, landX, landY, landZ, angle);
    else
        bot->Relocate(landX, landY, landZ, angle);

    SetDuration(800);
    return true;
}

bool ThaddiusPhase1SplitAction::Execute(Event& event)
{
    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    uint32 localEntry = 0;
    if (bot->GetPositionZ() <= 308.0f)
    {
        localEntry = IsBotPhysicalPreferredOnThaddius(ai, bot) ? NAXX_NPC_FEUGEN : NAXX_NPC_STALAGG;
    }
    else
    {
        localEntry = (bot->GetPositionX() < 3480.0f) ? NAXX_NPC_STALAGG : NAXX_NPC_FEUGEN;
    }
    Creature* localAdd = FindClosestAliveNaxxCreature(bot, localEntry, 120.0f);
    if (!localAdd)
        return false;

    bool const ok = Attack(requester, localAdd);
    if (ai->IsTank(bot))
        TryNaxxTankTaunt(ai, bot, localAdd);
    return ok;
}

bool SapphironAirIceblockLosAction::Execute(Event& event)
{
    if (!ai->CanMove())
        return false;

    GameObjectList gos;
    std::set<uint32> entries = { NAXX_GO_ICEBLOCK };
    MaNGOS::AllGameObjectEntriesListInObjectRangeCheck go_check(*bot, entries, 80.0f);
    MaNGOS::GameObjectListSearcher<MaNGOS::AllGameObjectEntriesListInObjectRangeCheck> searcher(gos, go_check);
    Cell::VisitGridObjects(bot, searcher, 80.0f, ai::IsInParallelBotSense());
    if (gos.empty())
        return false;

    GameObject* closestGo = nullptr;
    float bestDist = FLT_MAX;
    for (GameObject* go : gos)
    {
        if (!go || go->GetPositionY() <= -5303.0f)
            continue;
        float const d = bot->GetDistance(go);
        if (d < bestDist)
        {
            bestDist = d;
            closestGo = go;
        }
    }
    if (!closestGo)
        return false;

    // Place bot 2.5y behind Ice Block opposite Sapphiron lift-off (3522.386, -5236.784) without clamping in front
    static constexpr float kLiftX = 3522.386f;
    static constexpr float kLiftY = -5236.784f;
    float dx = closestGo->GetPositionX() - kLiftX;
    float dy = closestGo->GetPositionY() - kLiftY;
    float len = std::hypot(dx, dy);
    if (len < 0.5f)
    {
        dx = 0.0f;
        dy = -1.0f;
        len = 1.0f;
    }
    float const ux = dx / len;
    float const uy = dy / len;

    float const tx = closestGo->GetPositionX() + ux * 2.5f;
    float const ty = closestGo->GetPositionY() + uy * 2.5f;
    float const tz = ResolveNaxxZ(bot, tx, ty, 137.7f);

    if (MoveTo(bot->GetMapId(), tx, ty, tz, false, IsReaction(), false, true))
    {
        SetDuration(700);
        return true;
    }
    return false;
}

bool SapphironDecurseAction::Execute(Event& event)
{
    uint32 const decurseSpell = (bot->getClass() == CLASS_MAGE) ? 475 : (bot->getClass() == CLASS_DRUID ? 2782 : 0);
    if (!decurseSpell)
        return false;

    Player* target = bot->HasAura(NAXX_SPELL_LIFE_DRAIN) ? bot : nullptr;
    if (!target)
    {
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMapId() == NAXX_MAP_ID && sServerFacade.IsAlive(m) &&
                    m->HasAura(NAXX_SPELL_LIFE_DRAIN) && bot->IsWithinDistInMap(m, 40.0f))
                {
                    target = m;
                    break;
                }
            }
        }
    }
    if (!target)
        return false;
    if (!bot->IsWithinDistInMap(target, 30.0f) && ai->CanMove())
        return MoveNear(target, 26.0f);
    FaceImmediately(bot, target);
    if (ai->CanCastSpell(decurseSpell, target, 0) && ai->CastSpell(decurseSpell, target))
    {
        SetDuration(sPlayerbotAIConfig.globalCoolDown);
        return true;
    }
    return false;
}

bool SapphironSpreadAction::Execute(Event& event)
{
    if (!ai->CanMove())
        return false;

    std::vector<WorldPosition> allies;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m) || PlayerbotAI::IsTank(m))
                continue;
            allies.emplace_back(m);
        }
    }
    if (allies.empty())
        return false;

    WorldPosition const botPos(bot);
    float const baseAngle = float((bot->GetGUIDLow() * 41) % 360) * (M_PI_F / 180.0f);
    for (int i = 0; i < 8; ++i)
    {
        float const angle = baseAngle + float(i) * (M_PI_F * 0.25f);
        float const candX = bot->GetPositionX() + 13.0f * std::cos(angle);
        float const candY = std::max(bot->GetPositionY() + 13.0f * std::sin(angle), -5301.0f);
        float const candZ = ResolveNaxxZ(bot, candX, candY, 137.7f);
        bool clear = true;
        for (WorldPosition const& a : allies)
        {
            if (std::hypot(candX - a.getX(), candY - a.getY()) < 11.0f)
            {
                clear = false;
                break;
            }
        }
        if (clear && botPos.canPathTo(WorldPosition(bot->GetMapId(), candX, candY, candZ), bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, false, false, true))
                return true;
        }
    }
    return false;
}

bool KelThuzadFrostboltKickAction::Execute(Event& event)
{
    Creature* boss = FindNaxxCombatBoss(ai, NAXX_NPC_KELTHUZAD);
    if (!boss)
        return false;

    FaceImmediately(bot, boss);
    uint32 kickSpell = 0;
    switch (bot->getClass())
    {
        case CLASS_ROGUE:   kickSpell = 1766; break;
        case CLASS_WARRIOR: kickSpell = bot->HasSpell(6552) && bot->IsSpellReady(6552) ? 6552 : 72; break;
        case CLASS_MAGE:    kickSpell = 2139; break;
        case CLASS_SHAMAN:  kickSpell = 8042; break;
        default: break;
    }
    if (kickSpell && ai->CanCastSpell(kickSpell, boss, 0))
    {
        uint32 dur = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(kickSpell, boss, nullptr, false, &dur))
        {
            SetDuration(dur);
            return true;
        }
    }
    return false;
}

bool KelThuzadFrostBlastHealAction::Execute(Event& event)
{
    Player* target = nullptr;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (m && m->IsInWorld() && m->GetMapId() == NAXX_MAP_ID && sServerFacade.IsAlive(m) &&
                m->HasAura(NAXX_SPELL_KT_FROST_BLAST) && bot->IsWithinDistInMap(m, 45.0f))
            {
                if (!target || m->GetHealthPercent() < target->GetHealthPercent())
                    target = m;
            }
        }
    }
    if (!target)
        return false;

    if (!bot->IsWithinDistInMap(target, 38.0f) && ai->CanMove())
        return MoveNear(target, 32.0f);

    FaceImmediately(bot, target);
    char const* healSpell = nullptr;
    switch (bot->getClass())
    {
        case CLASS_PRIEST:  healSpell = !target->HasAura(17) ? "power word: shield" : "flash heal"; break;
        case CLASS_PALADIN: healSpell = "flash of light"; break;
        case CLASS_DRUID:   healSpell = "regrowth"; break;
        case CLASS_SHAMAN:  healSpell = "healing wave"; break;
        default: break;
    }
    if (healSpell && ai->CanCastSpell(healSpell, target, 0) && ai->CastSpell(healSpell, target))
    {
        SetDuration(sPlayerbotAIConfig.globalCoolDown);
        return true;
    }
    return false;
}

bool KelThuzadMindControlCcAction::Execute(Event& event)
{
    Player* target = nullptr;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (m && m != bot && m->IsInWorld() && m->GetMapId() == NAXX_MAP_ID && sServerFacade.IsAlive(m) &&
                m->HasAura(NAXX_SPELL_KT_CHAINS) && !m->HasAuraType(SPELL_AURA_MOD_CONFUSE) && !m->HasAuraType(SPELL_AURA_MOD_STUN) &&
                bot->IsWithinDistInMap(m, 45.0f))
            {
                target = m;
                break;
            }
        }
    }
    if (!target)
        return false;

    FaceImmediately(bot, target);
    if (bot->getClass() == CLASS_MAGE && ai->CanCastSpell(118, target, 0))
        return ai->CastSpell(118, target); // Polymorph
    if (bot->getClass() == CLASS_PALADIN && ai->CanCastSpell(853, target, 0))
        return ai->CastSpell(853, target); // Hammer of Justice
    if (bot->getClass() == CLASS_DRUID && ai->CanCastSpell(5211, target, 0))
        return ai->CastSpell(5211, target); // Bash
    if (ai->IsTank(bot))
        return TryNaxxTankTaunt(ai, bot, target);

    return false;
}

bool KelThuzadGuardianShackleAction::Execute(Event& event)
{
    static constexpr uint32 kNaxxKtShackleTaskTag = 0x5002u;

    std::list<Creature*> guardians = FindAliveNaxxCreatures(bot, NAXX_NPC_GUARDIAN_ICECROWN, 90.0f);
    if (guardians.empty())
        return false;
    guardians.sort([](Creature* a, Creature* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });

    SquadBlackboard* squad = ai->GetSquadBlackboard();
    ObjectGuid const selfGuid = bot->GetObjectGuid();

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

    uint32 currentOrInFlight = 0;
    std::vector<Creature*> unshackled;
    for (Creature* g : guardians)
    {
        bool const stunned = g->HasAuraType(SPELL_AURA_MOD_STUN);
        bool const inFlight = std::find(inFlightTargets.begin(), inFlightTargets.end(), g->GetObjectGuid()) != inFlightTargets.end();
        bool const claimedByOther = squad && squad->IsMobCcClaimedByOther(g->GetObjectGuid(), selfGuid);
        if (stunned || inFlight || claimedByOther)
            ++currentOrInFlight;
        else
            unshackled.push_back(g);
    }

    if (bot->getClass() == CLASS_PRIEST)
    {
        ObjectGuid myInFlight;
        if (IsPriestCastingShackle(bot, myInFlight))
            return false;

        if (currentOrInFlight >= 3 || unshackled.empty())
            return false;

        uint32 const shackleSpell = bot->HasSpell(NAXX_SPELL_SHACKLE_R3) ? NAXX_SPELL_SHACKLE_R3 :
                                    (bot->HasSpell(NAXX_SPELL_SHACKLE_R2) ? NAXX_SPELL_SHACKLE_R2 :
                                    (bot->HasSpell(NAXX_SPELL_SHACKLE_R1) ? NAXX_SPELL_SHACKLE_R1 : 0u));
        if (!shackleSpell)
            return false;

        Creature* target = nullptr;
        if (squad)
        {
            // 1. Honor existing sticky Guardian Shackle assignment for this Priest.
            for (Creature* g : unshackled)
            {
                if (squad->GetStickyTaskAssignee(kNaxxKtShackleTaskTag, g->GetGUIDLow()) == selfGuid)
                {
                    squad->GetOrClaimStickyTask(kNaxxKtShackleTaskTag, g->GetGUIDLow(), selfGuid, g->GetObjectGuid(), 45000u);
                    target = g;
                    break;
                }
            }

            // 2. Otherwise claim the first unclaimed unshackled Guardian while total shackled+claimed < 3.
            if (!target)
            {
                for (Creature* g : unshackled)
                {
                    if (!squad->GetStickyTaskAssignee(kNaxxKtShackleTaskTag, g->GetGUIDLow()).IsEmpty())
                        continue;
                    if (squad->GetOrClaimStickyTask(kNaxxKtShackleTaskTag, g->GetGUIDLow(), selfGuid, g->GetObjectGuid(), 45000u) == selfGuid)
                    {
                        target = g;
                        break;
                    }
                }
            }

            if (!target)
                return false;
        }
        else
        {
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
                    if (!m->HasSpell(NAXX_SPELL_SHACKLE_R3) && !m->HasSpell(NAXX_SPELL_SHACKLE_R2) && !m->HasSpell(NAXX_SPELL_SHACKLE_R1))
                        continue;
                    if (m->HasAura(NAXX_SPELL_KT_FROST_BLAST) || m->HasAura(NAXX_SPELL_KT_CHAINS))
                        continue;
                    ObjectGuid tgt;
                    if (IsPriestCastingShackle(m, tgt))
                        continue;
                    freePriests.push_back(m);
                }
            }
            std::sort(freePriests.begin(), freePriests.end(), [](Player* a, Player* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
            size_t myIdx = freePriests.size();
            for (size_t i = 0; i < freePriests.size(); ++i)
            {
                if (freePriests[i] == bot)
                {
                    myIdx = i;
                    break;
                }
            }
            if (myIdx >= slotsLeft || myIdx >= unshackled.size())
                return false;

            target = unshackled[myIdx];
        }

        if (!bot->IsWithinDistInMap(target, 30.0f) && ai->CanMove())
            return MoveNear(target, 26.0f);

        if (squad && squad->IsMobCcClaimedByOther(target->GetObjectGuid(), selfGuid))
            return false;

        FaceImmediately(bot, target);
        if (ai->CanCastSpell(shackleSpell, target, 0) && ai->CastSpell(shackleSpell, target))
        {
            if (squad)
                squad->TryClaimCc(target->GetObjectGuid(), selfGuid, shackleSpell, 40000u);
            SetDuration(1500);
            return true;
        }
        return false;
    }

    if (ai->IsTank(bot))
    {
        for (Creature* g : guardians)
        {
            if (g->GetVictim() == bot)
                return false; // Never swap off existing Guardian (prevents 28470 Blood Tap)
        }
        for (Creature* g : unshackled)
        {
            if (squad && squad->IsMobCcClaimed(g->GetObjectGuid()))
                continue;
            Unit* v = g->GetVictim();
            if (!v || !v->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(v)))
            {
                Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
                bool const ok = Attack(requester, g);
                TryNaxxTankTaunt(ai, bot, g);
                return ok;
            }
        }
    }
    return false;
}

bool KelThuzadPhase1PositionAction::Execute(Event& event)
{
    static constexpr float kCenterX = 3716.4f;
    static constexpr float kCenterY = -5106.5f;
    static constexpr float kCenterZ = 141.3f;

    if (sServerFacade.GetDistance2d(bot, kCenterX, kCenterY) > 12.0f && ai->CanMove())
    {
        float const tz = ResolveNaxxZ(bot, kCenterX, kCenterY, kCenterZ);
        if (MoveTo(bot->GetMapId(), kCenterX, kCenterY, tz, false, false, false, true))
        {
            SetDuration(700);
            return true;
        }
    }

    if (!ai->IsHeal(bot))
    {
        Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
        if (ai->IsRanged(bot))
        {
            if (Creature* weaver = FindClosestAliveNaxxCreature(bot, NAXX_NPC_SOUL_WEAVER, 45.0f))
                return Attack(requester, weaver);
            if (Creature* soldier = FindClosestAliveNaxxCreature(bot, NAXX_NPC_SOLDIER_FROZEN, 45.0f))
                return Attack(requester, soldier);
        }
        if (Creature* abom = FindClosestAliveNaxxCreature(bot, NAXX_NPC_UNSTOPPABLE_ABOM, 45.0f))
        {
            bool const ok = Attack(requester, abom);
            if (ai->IsTank(bot))
                TryNaxxTankTaunt(ai, bot, abom);
            return ok;
        }
        if (Creature* soldier = FindClosestAliveNaxxCreature(bot, NAXX_NPC_SOLDIER_FROZEN, 35.0f))
            return Attack(requester, soldier);
    }

    return false;
}

bool KelThuzadSpreadAction::Execute(Event& event)
{
    if (!ai->CanMove())
        return false;

    std::vector<WorldPosition> allies;
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* m = ref->getSource();
            if (!m || m == bot || !m->IsInWorld() || m->GetMapId() != NAXX_MAP_ID || !sServerFacade.IsAlive(m) || PlayerbotAI::IsTank(m))
                continue;
            allies.emplace_back(m);
        }
    }
    if (allies.empty())
        return false;

    WorldPosition const botPos(bot);
    float const baseAngle = float((bot->GetGUIDLow() * 43) % 360) * (M_PI_F / 180.0f);
    for (int i = 0; i < 8; ++i)
    {
        float const angle = baseAngle + float(i) * (M_PI_F * 0.25f);
        float const candX = bot->GetPositionX() + 13.0f * std::cos(angle);
        float const candY = bot->GetPositionY() + 13.0f * std::sin(angle);
        float const candZ = ResolveNaxxZ(bot, candX, candY, 141.3f);
        if (std::hypot(candX - 3716.4f, candY + 5106.5f) > 35.0f)
            continue;
        bool clear = true;
        for (WorldPosition const& a : allies)
        {
            if (std::hypot(candX - a.getX(), candY - a.getY()) < 11.0f)
            {
                clear = false;
                break;
            }
        }
        if (clear && botPos.canPathTo(WorldPosition(bot->GetMapId(), candX, candY, candZ), bot))
        {
            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, false, false, true))
                return true;
        }
    }
    return false;
}
