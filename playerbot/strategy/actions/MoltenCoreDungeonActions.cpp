#include "playerbot/playerbot.h"
#include "MoltenCoreDungeonActions.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/values/PositionValue.h"
#include "playerbot/strategy/values/HazardsValue.h"
#include "Entities/GossipDef.h"
#include "Maps/BotSenseState.h"
#include "Spells/SpellMgr.h"
#include "Spells/SpellAuras.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace ai;

namespace
{
    enum McNpcIds : uint32
    {
        MC_NPC_LUCIFRON             = 12118,
        MC_NPC_FLAMEWAKER_PROTECTOR = 12119,
        MC_NPC_MAGMADAR             = 11982,
        MC_NPC_GEHENNAS             = 12259,
        MC_NPC_FLAMEWAKER           = 11661,
        MC_NPC_GARR                 = 12057,
        MC_NPC_FIRESWORN            = 12099,
        MC_NPC_SHAZZRAH             = 12264,
        MC_NPC_GEDDON               = 12056,
        MC_NPC_SULFURON             = 12098,
        MC_NPC_FLAMEWAKER_PRIEST    = 11662,
        MC_NPC_GOLEMAGG             = 11988,
        MC_NPC_CORE_RAGER           = 11672,
        MC_NPC_MAJORDOMO            = 12018,
        MC_NPC_FLAMEWAKER_HEALER    = 11663,
        MC_NPC_FLAMEWAKER_ELITE     = 11664,
        MC_NPC_RAGNAROS             = 11502,
        MC_NPC_SON_OF_FLAME         = 12143,
        MC_NPC_FLAME_OF_RAGNAROS    = 13148,
    };

    enum McSpellIds : uint32
    {
        MC_SPELL_IMPENDING_DOOM     = 19702,
        MC_SPELL_LUCIFRON_CURSE     = 19703,
        MC_SPELL_DOMINATE_MIND      = 20604,
        MC_SPELL_DOMINATE_MIND_ALT  = 20740,

        MC_SPELL_TRANQUILIZING_SHOT = 19801,
        MC_SPELL_MAGMADAR_FRENZY    = 19451,
        MC_SPELL_FEAR_WARD          = 6346,
        MC_SPELL_TREMOR_TOTEM       = 8143,
        MC_SPELL_BERSERKER_RAGE     = 18499,
        MC_SPELL_BERSERKER_STANCE   = 2458,
        MC_SPELL_DEFENSIVE_STANCE   = 71,

        MC_SPELL_GEHENNAS_CURSE     = 19716,
        MC_SPELL_RAIN_OF_FIRE       = 19717,

        MC_SPELL_MAGMA_SHACKLES     = 19496,
        MC_SPELL_FIRESWORN_IMMO_1   = 15732,
        MC_SPELL_FIRESWORN_IMMO_2   = 12742,
        MC_SPELL_BANISH_R1          = 710,
        MC_SPELL_BANISH_R2          = 18647,

        MC_SPELL_ARCANE_EXPLOSION   = 19712,
        MC_SPELL_SHAZZRAH_CURSE     = 19713,
        MC_SPELL_DEADEN_MAGIC       = 19714,

        MC_SPELL_LIVING_BOMB        = 20475,
        MC_SPELL_IGNITE_MANA        = 19659,
        MC_SPELL_ARMAGEDDON         = 20478,

        MC_SPELL_DARK_MENDING       = 19775,
        MC_SPELL_PRIEST_SWP_1       = 19776,
        MC_SPELL_PRIEST_SWP_2       = 23952,
        MC_SPELL_PRIEST_IMMOLATE    = 20294,

        MC_SPELL_MAGMA_SPLASH       = 13880,

        MC_SPELL_MAGIC_REFLECTION   = 20619,
        MC_SPELL_IMMUNE_POLY        = 21087,
        MC_SPELL_HEALER_SB_1        = 21077,
        MC_SPELL_HEALER_SB_2        = 24668,
        MC_SPELL_ELITE_FB_1         = 20420,
        MC_SPELL_ELITE_FB_2         = 20793,

        MC_SPELL_DISPEL_MAGIC_R1    = 527,
        MC_SPELL_DISPEL_MAGIC_R2    = 988,
        MC_SPELL_CLEANSE            = 4987,
        MC_SPELL_FREEDOM            = 1044,
        MC_SPELL_REMOVE_LESSER_CURSE = 475,
        MC_SPELL_REMOVE_CURSE       = 2782,
        MC_SPELL_PURGE_R1           = 370,
        MC_SPELL_PURGE_R2           = 8012,
        MC_SPELL_SHOOT_WAND         = 5019,

        MC_SPELL_SHIELD_BLOCK       = 2565,
        MC_SPELL_SHIELD_WALL        = 871,
        MC_SPELL_LAST_STAND         = 12975,
        MC_SPELL_DIVINE_SHIELD      = 642,
        MC_SPELL_DIVINE_PROTECTION  = 498,
        MC_SPELL_FORBEARANCE        = 25771,
        MC_SPELL_ICE_BLOCK          = 11958,

        MC_SPELL_TAUNT              = 355,
        MC_SPELL_MOCKING_BLOW       = 694,
        MC_SPELL_CHALLENGING_SHOUT  = 1161,
        MC_SPELL_GROWL              = 6795,
        MC_SPELL_CHALLENGING_ROAR   = 5209,
        MC_SPELL_INTERCEPT          = 20252,
        MC_SPELL_FERAL_CHARGE       = 16979,
        MC_SPELL_RIGHTEOUS_FURY     = 25780,
        MC_SPELL_JUDGEMENT          = 20271,
        MC_SPELL_HAMMER_OF_JUSTICE  = 853,
    };

    Creature* FindMcBossInCombat(PlayerbotAI* ai, uint32 entry)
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

        if (Creature* c = checkUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get()))
            return c;

        if (Creature* c = checkUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("tank target")->Get()))
            return c;

        std::list<ObjectGuid> const& attackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("attackers")->Get();
        for (ObjectGuid const& guid : attackers)
        {
            if (Creature* c = checkUnit(guid))
                return c;
        }

        return nullptr;
    }

    std::list<Creature*> FindAliveCreaturesByEntry(Player* bot, uint32 entry, float maxRange)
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

    void FaceTargetImmediately(Player* bot, Unit* target)
    {
        if (!bot || !target || target == bot)
            return;

        if (!sServerFacade.IsInFront(bot, target, sPlayerbotAIConfig.sightDistance, CAST_ANGLE_IN_FRONT))
            sServerFacade.SetFacingTo(bot, target);
    }

    void SwitchCombatTarget(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return;

        ObjectGuid const targetGuid = target->GetObjectGuid();
        if (ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get() != targetGuid)
        {
            bot->SetSelectionGuid(targetGuid);
            ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Set(targetGuid);
            ai->GetAiObjectContext()->GetValue<ObjectGuid>("attack target")->Set(targetGuid);
        }
    }

    bool TryTankTauntTarget(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target || target->GetVictim() == bot)
            return false;

        FaceTargetImmediately(bot, target);

        switch (bot->getClass())
        {
            case CLASS_WARRIOR:
            {
                if (ai->CanCastSpell(MC_SPELL_TAUNT, target, 0))
                    return ai->CastSpell(MC_SPELL_TAUNT, target);
                if (ai->CanCastSpell(MC_SPELL_MOCKING_BLOW, target, 0))
                    return ai->CastSpell(MC_SPELL_MOCKING_BLOW, target);
                if (ai->CanCastSpell(MC_SPELL_CHALLENGING_SHOUT, bot, 0) && bot->IsWithinDistInMap(target, 10.0f))
                    return ai->CastSpell(MC_SPELL_CHALLENGING_SHOUT, bot);
                break;
            }
            case CLASS_DRUID:
            {
                if (ai->CanCastSpell(MC_SPELL_GROWL, target, 0))
                    return ai->CastSpell(MC_SPELL_GROWL, target);
                if (ai->CanCastSpell(MC_SPELL_CHALLENGING_ROAR, bot, 0) && bot->IsWithinDistInMap(target, 10.0f))
                    return ai->CastSpell(MC_SPELL_CHALLENGING_ROAR, bot);
                break;
            }
            case CLASS_PALADIN:
            {
                if (!bot->HasAura(MC_SPELL_RIGHTEOUS_FURY) && ai->CanCastSpell(MC_SPELL_RIGHTEOUS_FURY, bot, 0))
                    ai->CastSpell(MC_SPELL_RIGHTEOUS_FURY, bot);
                if (ai->CanCastSpell(MC_SPELL_JUDGEMENT, target, 0))
                    return ai->CastSpell(MC_SPELL_JUDGEMENT, target);
                if (ai->CanCastSpell(MC_SPELL_HAMMER_OF_JUSTICE, target, 0))
                    return ai->CastSpell(MC_SPELL_HAMMER_OF_JUSTICE, target);
                break;
            }
            default:
                break;
        }
        return false;
    }

    bool IsPrimaryMcTank(PlayerbotAI* ai, Player* bot)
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

    bool IsPointNearMcHazards(WorldPosition const& point, std::list<HazardPosition> const& hazards)
    {
        for (HazardPosition const& hazard : hazards)
        {
            if (point.distance(hazard.first) < hazard.second)
                return true;
        }
        return false;
    }
}

bool MagmadarTranquilizingShotAction::isPossible()
{
    if (bot->getClass() != CLASS_HUNTER || !bot->HasSpell(MC_SPELL_TRANQUILIZING_SHOT) || !bot->IsSpellReady(MC_SPELL_TRANQUILIZING_SHOT))
        return false;

    Creature* boss = FindMcBossInCombat(ai, MC_NPC_MAGMADAR);
    return boss && boss->HasAura(MC_SPELL_MAGMADAR_FRENZY);
}

bool MagmadarTranquilizingShotAction::Execute(Event& event)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_MAGMADAR);
    if (!boss || !boss->HasAura(MC_SPELL_MAGMADAR_FRENZY))
        return false;

    SwitchCombatTarget(ai, bot, boss);
    FaceTargetImmediately(bot, boss);

    if (ai->CanCastSpell(MC_SPELL_TRANQUILIZING_SHOT, boss, 0))
    {
        uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(MC_SPELL_TRANQUILIZING_SHOT, boss, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }

    if (ai->CanMove() && bot->GetDistance(boss) > 35.0f)
    {
        WorldPosition bossPos(boss);
        WorldPosition botPos(bot);
        float const angle = bossPos.getAngleTo(botPos);
        float const targetDist = 30.0f + boss->GetCombatReach();
        WorldPosition movePos = bossPos + WorldPosition(0, targetDist * std::cos(angle), targetDist * std::sin(angle), 1.0f);
        movePos.setZ(movePos.getHeight());
        if (botPos.canPathTo(movePos, bot))
        {
            ai->StopMoving();
            bot->GetMotionMaster()->MovePoint(0, movePos.getX(), movePos.getY(), movePos.getZ());
            SetDuration(500);
            return true;
        }
    }

    return false;
}

bool MagmadarPanicCounterAction::Execute(Event& event)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_MAGMADAR);
    if (!boss)
        return false;

    if (bot->getClass() == CLASS_PRIEST && bot->HasSpell(MC_SPELL_FEAR_WARD) && bot->IsSpellReady(MC_SPELL_FEAR_WARD))
    {
        Unit* target = nullptr;
        if (Group* group = bot->GetGroup())
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                    continue;
                if (!bot->IsWithinDistInMap(member, 30.0f) || member->HasAura(MC_SPELL_FEAR_WARD))
                    continue;
                if (PlayerbotAI::IsTank(member))
                {
                    target = member;
                    break;
                }
                if (!target && PlayerbotAI::IsHeal(member))
                    target = member;
            }
        }

        if (!target && !bot->HasAura(MC_SPELL_FEAR_WARD))
            target = bot;

        if (target && ai->CanCastSpell(MC_SPELL_FEAR_WARD, target, 0))
        {
            FaceTargetImmediately(bot, target);
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell(MC_SPELL_FEAR_WARD, target, nullptr, false, &spellDuration))
            {
                SetDuration(spellDuration);
                return true;
            }
        }
    }

    if (bot->getClass() == CLASS_SHAMAN && bot->HasSpell(MC_SPELL_TREMOR_TOTEM) && bot->IsSpellReady(MC_SPELL_TREMOR_TOTEM))
    {
        if (ai->CanCastSpell(MC_SPELL_TREMOR_TOTEM, bot, 0))
        {
            uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell(MC_SPELL_TREMOR_TOTEM, bot, nullptr, false, &spellDuration))
            {
                SetDuration(spellDuration);
                return true;
            }
        }
    }

    if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(MC_SPELL_BERSERKER_RAGE) && bot->IsSpellReady(MC_SPELL_BERSERKER_RAGE) && !bot->HasAura(MC_SPELL_BERSERKER_RAGE))
    {
        if (!bot->HasAura(MC_SPELL_BERSERKER_STANCE) && !bot->hasUnitState(UNIT_STAT_CAN_NOT_REACT_OR_LOST_CONTROL) && bot->HasSpell(MC_SPELL_BERSERKER_STANCE))
        {
            if (ai->CanCastSpell(MC_SPELL_BERSERKER_STANCE, bot, 0))
                ai->CastSpell(MC_SPELL_BERSERKER_STANCE, bot);
        }

        if (bot->HasAura(MC_SPELL_BERSERKER_STANCE) && ai->CanCastSpell(MC_SPELL_BERSERKER_RAGE, bot, 0))
        {
            if (ai->CastSpell(MC_SPELL_BERSERKER_RAGE, bot))
            {
                if (ai->IsTank(bot) && !bot->HasAura(MC_SPELL_DEFENSIVE_STANCE) && bot->HasSpell(MC_SPELL_DEFENSIVE_STANCE) && ai->CanCastSpell(MC_SPELL_DEFENSIVE_STANCE, bot, 0))
                    ai->CastSpell(MC_SPELL_DEFENSIVE_STANCE, bot);
                return true;
            }
        }
    }

    return false;
}

bool GeddonLivingBombAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove() && bot->HasAura(MC_SPELL_LIVING_BOMB);
}

bool GeddonLivingBombAction::Execute(Event& event)
{
    if (!bot->HasAura(MC_SPELL_LIVING_BOMB))
        return false;

    std::vector<WorldPosition> threats;
    if (Creature* boss = FindMcBossInCombat(ai, MC_NPC_GEDDON))
        threats.emplace_back(boss);

    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || member == bot || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (bot->IsWithinDistInMap(member, 55.0f))
                threats.emplace_back(member);
        }
    }

    WorldPosition const botPos(bot);
    if (threats.empty())
        return false;

    double avgX = 0.0;
    double avgY = 0.0;
    for (WorldPosition const& pos : threats)
    {
        avgX += pos.getX();
        avgY += pos.getY();
    }
    avgX /= static_cast<double>(threats.size());
    avgY /= static_cast<double>(threats.size());
    WorldPosition const clusterCenter(bot->GetMapId(), static_cast<float>(avgX), static_cast<float>(avgY), bot->GetPositionZ());

    std::list<HazardPosition> const& hazards = AI_VALUE(std::list<HazardPosition>, "hazards");
    float const baseAngle = clusterCenter.getAngleTo(botPos);
    constexpr uint8 kAngleSteps = 16;
    static constexpr float kDistances[] = { 30.0f, 34.0f, 28.0f };

    WorldPosition bestPoint;
    float bestMinDist = -1.0f;

    for (float dist : kDistances)
    {
        for (uint8 i = 0; i < kAngleSteps; ++i)
        {
            float const offset = (i % 2 == 0 ? 1.0f : -1.0f) * static_cast<float>((i + 1) / 2) * (M_PI_F / (kAngleSteps * 0.5f));
            float const angle = baseAngle + offset;

            WorldPosition candidate = clusterCenter + WorldPosition(0, dist * std::cos(angle), dist * std::sin(angle), 1.0f);
            candidate.setZ(candidate.getHeight());

            if (IsPointNearMcHazards(candidate, hazards))
                continue;

            if (!bot->IsWithinLOS(candidate.getX(), candidate.getY(), candidate.getZ() + bot->GetCollisionHeight()) ||
                !botPos.canPathTo(candidate, bot))
                continue;

            float minThreatDist = FLT_MAX;
            for (WorldPosition const& pos : threats)
                minThreatDist = std::min(minThreatDist, candidate.distance(pos));

            if (minThreatDist >= 28.0f)
            {
                if (MoveTo(bot->GetMapId(), candidate.getX(), candidate.getY(), candidate.getZ(), false, IsReaction(), false, true))
                {
                    if (!IsReaction())
                        WaitForReach(botPos.distance(candidate));
                    return true;
                }
            }

            if (minThreatDist > bestMinDist)
            {
                bestMinDist = minThreatDist;
                bestPoint = candidate;
            }
        }
    }

    if (bestMinDist > 0.0f && bestPoint.isValid())
    {
        if (MoveTo(bot->GetMapId(), bestPoint.getX(), bestPoint.getY(), bestPoint.getZ(), false, IsReaction(), false, true))
        {
            if (!IsReaction())
                WaitForReach(botPos.distance(bestPoint));
            return true;
        }
    }

    return false;
}

bool GeddonIgniteManaDispelAction::Execute(Event& event)
{
    uint32 dispelSpell = 0;
    float maxRange = 30.0f;
    if (bot->getClass() == CLASS_PRIEST)
    {
        if (bot->HasSpell(MC_SPELL_DISPEL_MAGIC_R2) && bot->IsSpellReady(MC_SPELL_DISPEL_MAGIC_R2))
            dispelSpell = MC_SPELL_DISPEL_MAGIC_R2;
        else if (bot->HasSpell(MC_SPELL_DISPEL_MAGIC_R1) && bot->IsSpellReady(MC_SPELL_DISPEL_MAGIC_R1))
            dispelSpell = MC_SPELL_DISPEL_MAGIC_R1;
    }
    else if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(MC_SPELL_CLEANSE) && bot->IsSpellReady(MC_SPELL_CLEANSE))
    {
        dispelSpell = MC_SPELL_CLEANSE;
        maxRange = 40.0f;
    }

    if (!dispelSpell)
        return false;

    Player* bestTarget = nullptr;
    int bestScore = -1;

    auto considerPlayer = [&](Player* candidate)
    {
        if (!candidate || !candidate->IsInWorld() || candidate->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(candidate))
            return;
        if (!candidate->HasMana() || !candidate->HasAura(MC_SPELL_IGNITE_MANA))
            return;
        if (!bot->IsWithinDistInMap(candidate, maxRange + 10.0f))
            return;

        int score = 10;
        if (PlayerbotAI::IsHeal(candidate))
            score += 100;
        else if (candidate->getClass() == CLASS_MAGE || candidate->getClass() == CLASS_WARLOCK ||
                 candidate->getClass() == CLASS_PRIEST || candidate->getClass() == CLASS_DRUID ||
                 candidate->getClass() == CLASS_SHAMAN || candidate->getClass() == CLASS_PALADIN)
            score += 50;

        if (candidate == bot)
            score += 15;
        if (bot->IsWithinDistInMap(candidate, maxRange))
            score += 20;

        if (score > bestScore)
        {
            bestScore = score;
            bestTarget = candidate;
        }
    };

    considerPlayer(bot);
    if (Group* group = bot->GetGroup())
    {
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            considerPlayer(ref->getSource());
    }

    if (!bestTarget)
        return false;

    if (!bot->IsWithinDistInMap(bestTarget, maxRange))
    {
        if (ai->CanMove())
            return MoveNear(bestTarget, maxRange - 4.0f);
        return false;
    }

    FaceTargetImmediately(bot, bestTarget);
    if (ai->CanCastSpell(dispelSpell, bestTarget, 0))
    {
        uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(dispelSpell, bestTarget, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }

    return false;
}

bool GeddonArmageddonAction::Execute(Event& event)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_GEDDON);
    if (!boss)
        return false;

    bool castDefensive = false;
    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;

    if (bot->getClass() == CLASS_WARRIOR)
    {
        if (!bot->HasAura(MC_SPELL_LAST_STAND) && ai->CanCastSpell(MC_SPELL_LAST_STAND, bot, 0))
        {
            castDefensive = ai->CastSpell(MC_SPELL_LAST_STAND, bot, nullptr, false, &spellDuration);
        }
        else if (ai->IsTank(bot) && !bot->HasAura(MC_SPELL_SHIELD_WALL) && ai->CanCastSpell(MC_SPELL_SHIELD_WALL, bot, 0))
        {
            castDefensive = ai->CastSpell(MC_SPELL_SHIELD_WALL, bot, nullptr, false, &spellDuration);
        }
    }
    else if (bot->getClass() == CLASS_PALADIN && !bot->HasAura(MC_SPELL_FORBEARANCE))
    {
        if (!bot->HasAura(MC_SPELL_DIVINE_SHIELD) && ai->CanCastSpell(MC_SPELL_DIVINE_SHIELD, bot, 0))
        {
            castDefensive = ai->CastSpell(MC_SPELL_DIVINE_SHIELD, bot, nullptr, false, &spellDuration);
        }
        else if (!bot->HasAura(MC_SPELL_DIVINE_PROTECTION) && ai->CanCastSpell(MC_SPELL_DIVINE_PROTECTION, bot, 0))
        {
            castDefensive = ai->CastSpell(MC_SPELL_DIVINE_PROTECTION, bot, nullptr, false, &spellDuration);
        }
    }
    else if (bot->getClass() == CLASS_MAGE)
    {
        bool const castingArmageddon = boss->HasAura(MC_SPELL_ARMAGEDDON) ||
            (boss->GetCurrentSpell(CURRENT_GENERIC_SPELL) && boss->GetCurrentSpell(CURRENT_GENERIC_SPELL)->m_spellInfo &&
             boss->GetCurrentSpell(CURRENT_GENERIC_SPELL)->m_spellInfo->Id == MC_SPELL_ARMAGEDDON);
        if ((castingArmageddon || boss->GetHealthPercent() <= 1.5f) &&
            !bot->HasAura(MC_SPELL_ICE_BLOCK) && !ai->HasAura("ice block", bot) &&
            ai->CanCastSpell("ice block", bot, 0))
        {
            castDefensive = ai->CastSpell("ice block", bot, nullptr, false, &spellDuration);
        }
    }

    bool switchedTarget = false;
    if (!ai->IsHeal(bot) && AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid())
    {
        SwitchCombatTarget(ai, bot, boss);
        switchedTarget = (AI_VALUE(ObjectGuid, "current target") == boss->GetObjectGuid());
    }

    if (castDefensive)
        SetDuration(spellDuration);

    return castDefensive || switchedTarget;
}

bool MajordomoSummonAction::Execute(Event& event)
{
    if (!bot->IsInWorld() || bot->GetMapId() != 409 || !bot->IsAlive() || bot->IsInCombat())
        return false;

    std::list<Creature*> majordomos = FindAliveCreaturesByEntry(bot, MC_NPC_MAJORDOMO, 60.0f);
    Creature* majordomo = nullptr;
    for (Creature* c : majordomos)
    {
        if (!sServerFacade.IsHostileTo(bot, c) && c->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP))
        {
            majordomo = c;
            break;
        }
    }

    if (!majordomo)
        return false;

    if (!FindAliveCreaturesByEntry(bot, MC_NPC_RAGNAROS, 100.0f).empty())
        return false;

    if (!bot->IsWithinDistInMap(majordomo, INTERACTION_DISTANCE))
    {
        if (!ai->CanMove())
            return false;

        if (!MoveNear(majordomo, std::max(2.0f, INTERACTION_DISTANCE - 1.5f)))
            return MoveTo(majordomo->GetMapId(), majordomo->GetPositionX(), majordomo->GetPositionY(), majordomo->GetPositionZ());
        return true;
    }

    sServerFacade.SetFacingTo(bot, majordomo);
    ObjectGuid const guid = majordomo->GetObjectGuid();

    WorldPacket pHello(CMSG_GOSSIP_HELLO);
    pHello << guid;
    bot->GetSession()->HandleGossipHelloOpcode(pHello);

    for (uint32 step = 0; step < 3; ++step)
    {
        if (!bot->GetPlayerMenu() || bot->GetPlayerMenu()->GetGossipMenu().MenuItemCount() == 0)
            break;

        WorldPacket pSelect(CMSG_GOSSIP_SELECT_OPTION);
        pSelect << guid;
        uint32 const optionIndex = 0;
        pSelect << optionIndex;
        pSelect << std::string();
        bot->GetSession()->HandleGossipSelectOptionOpcode(pSelect);
    }

    bot->TalkedToCreature(majordomo->GetEntry(), guid);
    SetDuration(1000);
    return true;
}

bool RagnarosWrathSnapbackAction::Execute(Event& event)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_RAGNAROS);
    if (!boss)
        return false;

    SwitchCombatTarget(ai, bot, boss);
    FaceTargetImmediately(bot, boss);

    bool const needAggro = (boss->GetVictim() != bot) &&
        (!boss->GetVictim() || !boss->CanReachWithMeleeAttack(boss->GetVictim()) || IsPrimaryMcTank(ai, bot));

    if (!boss->CanReachWithMeleeAttack(bot))
    {
        float const dist2d = sServerFacade.GetDistance2d(bot, boss);
        if (dist2d >= 8.0f && dist2d <= 25.0f)
        {
            if (bot->getClass() == CLASS_WARRIOR && ai->CanCastSpell(MC_SPELL_INTERCEPT, boss, 0))
            {
                if (ai->CastSpell(MC_SPELL_INTERCEPT, boss))
                {
                    if (needAggro)
                        TryTankTauntTarget(ai, bot, boss);
                    return true;
                }
            }
            else if (bot->getClass() == CLASS_DRUID && ai->CanCastSpell(MC_SPELL_FERAL_CHARGE, boss, 0))
            {
                if (ai->CastSpell(MC_SPELL_FERAL_CHARGE, boss))
                {
                    if (needAggro)
                        TryTankTauntTarget(ai, bot, boss);
                    return true;
                }
            }
        }

        if (ai->CanMove())
        {
            WorldPosition const botPos(bot);
            WorldPosition const bossPos(boss);
            float const baseAngle = bossPos.getAngleTo(botPos);
            float const reachDist = std::max(4.0f, boss->GetCombinedCombatReach(bot, true) - 2.5f);
            static constexpr float kAngleOffsets[] = { 0.0f, 0.35f, -0.35f, 0.7f, -0.7f, 1.05f, -1.05f };

            for (float offset : kAngleOffsets)
            {
                float const angle = baseAngle + offset;
                WorldPosition targetPos = bossPos + WorldPosition(0, reachDist * std::cos(angle), reachDist * std::sin(angle), 1.0f);
                targetPos.setZ(targetPos.getHeight());
                if (botPos.canPathTo(targetPos, bot))
                {
                    if (MoveTo(bot->GetMapId(), targetPos.getX(), targetPos.getY(), targetPos.getZ(), false, IsReaction(), false, true))
                    {
                        if (!IsReaction())
                            WaitForReach(botPos.distance(targetPos));
                        return true;
                    }
                }
            }
        }
    }

    if (needAggro && TryTankTauntTarget(ai, bot, boss))
        return true;

    return false;
}

bool RagnarosOffTankStaggerAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove() && ai->IsTank(bot);
}

bool RagnarosOffTankStaggerAction::Execute(Event& event)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_RAGNAROS);
    if (!boss)
        return false;

    WorldPosition const botPos(bot);
    WorldPosition const bossPos(boss);
    float const baseAngle = bossPos.getAngleTo(botPos);
    float const staggerDist = boss->GetCombatReach() + bot->GetCombatReach() + 19.0f;
    static constexpr float kAngleOffsets[] = { 0.0f, 0.4f, -0.4f, 0.8f, -0.8f };

    for (float offset : kAngleOffsets)
    {
        float const angle = baseAngle + offset;
        WorldPosition targetPos = bossPos + WorldPosition(0, staggerDist * std::cos(angle), staggerDist * std::sin(angle), 1.0f);
        targetPos.setZ(targetPos.getHeight());
        if (botPos.canPathTo(targetPos, bot))
        {
            if (MoveTo(bot->GetMapId(), targetPos.getX(), targetPos.getY(), targetPos.getZ(), false, IsReaction(), false, true))
            {
                if (!IsReaction())
                    WaitForReach(botPos.distance(targetPos));
                return true;
            }
        }
    }

    return false;
}

bool RagnarosSonsOfFlameAction::Execute(Event& event)
{
    std::list<Creature*> sons = FindAliveCreaturesByEntry(bot, MC_NPC_SON_OF_FLAME, 80.0f);
    if (sons.empty())
        return false;

    if (ai->IsHeal(bot))
    {
        Creature* closestSon = nullptr;
        float bestDist = FLT_MAX;
        for (Creature* son : sons)
        {
            float const d = bot->GetDistance(son);
            if (d < bestDist)
            {
                bestDist = d;
                closestSon = son;
            }
        }

        if (!closestSon || bestDist >= 12.0f || !ai->CanMove())
            return false;

        WorldPosition const botPos(bot);
        WorldPosition const sonPos(closestSon);
        float const awayAngle = sonPos.getAngleTo(botPos);
        float const safeDist = 16.0f + closestSon->GetCombatReach() + bot->GetCombatReach();
        static constexpr float kOffsets[] = { 0.0f, 0.45f, -0.45f, 0.9f, -0.9f };
        for (float offset : kOffsets)
        {
            float const angle = awayAngle + offset;
            WorldPosition safePos = sonPos + WorldPosition(0, safeDist * std::cos(angle), safeDist * std::sin(angle), 1.0f);
            safePos.setZ(safePos.getHeight());
            if (botPos.canPathTo(safePos, bot))
            {
                if (MoveTo(bot->GetMapId(), safePos.getX(), safePos.getY(), safePos.getZ(), false, IsReaction(), false, true))
                {
                    if (!IsReaction())
                        WaitForReach(botPos.distance(safePos));
                    return true;
                }
            }
        }
        return false;
    }

    Group* group = bot->GetGroup();
    Creature* chosenSon = nullptr;
    int bestScore = -100000;

    for (Creature* son : sons)
    {
        int score = 0;
        float const dist = bot->GetDistance(son);
        score -= static_cast<int>(dist);

        if (ai->IsTank(bot))
        {
            if (Unit* v = son->GetVictim())
            {
                if (v->IsPlayer() && PlayerbotAI::IsHeal(static_cast<Player*>(v)))
                    score += 500;
                else if (v == bot)
                    score += 100;
            }
            else
            {
                score += 200;
            }

            if (group)
            {
                for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                {
                    Player* member = ref->getSource();
                    if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                        continue;
                    if (PlayerbotAI::IsHeal(member) && son->IsWithinDistInMap(member, 14.0f))
                    {
                        score += 300;
                        break;
                    }
                }
            }
        }
        else
        {
            if (Unit* v = son->GetVictim())
            {
                if (v->IsPlayer() && PlayerbotAI::IsTank(static_cast<Player*>(v)))
                    score += 150;
            }
            score += static_cast<int>(100.0f - son->GetHealthPercent());
        }

        if (score > bestScore)
        {
            bestScore = score;
            chosenSon = son;
        }
    }

    if (!chosenSon)
        return false;

    bool const switchedTarget = (AI_VALUE(ObjectGuid, "current target") != chosenSon->GetObjectGuid());
    if (switchedTarget)
        SwitchCombatTarget(ai, bot, chosenSon);

    bool taunted = false;
    if (ai->IsTank(bot))
    {
        if (chosenSon->GetVictim() != bot)
            taunted = TryTankTauntTarget(ai, bot, chosenSon);

        if (group && chosenSon->GetVictim() == bot && ai->CanMove())
        {
            Player* nearHealer = nullptr;
            float minHealerDist = 14.0f;
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->getSource();
                if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                    continue;
                if (!PlayerbotAI::IsHeal(member))
                    continue;
                float const hd = chosenSon->GetDistance(member);
                if (hd < minHealerDist)
                {
                    minHealerDist = hd;
                    nearHealer = member;
                }
            }

            if (nearHealer)
            {
                WorldPosition const botPos(bot);
                WorldPosition const healerPos(nearHealer);
                float const awayAngle = healerPos.getAngleTo(botPos);
                WorldPosition pullPos = healerPos + WorldPosition(0, 18.0f * std::cos(awayAngle), 18.0f * std::sin(awayAngle), 1.0f);
                pullPos.setZ(pullPos.getHeight());
                if (botPos.canPathTo(pullPos, bot) &&
                    MoveTo(bot->GetMapId(), pullPos.getX(), pullPos.getY(), pullPos.getZ(), false, IsReaction(), false, true))
                {
                    if (!IsReaction())
                        WaitForReach(botPos.distance(pullPos));
                    return true;
                }
            }
        }
    }

    return switchedTarget || taunted;
}

namespace
{
    struct McActDynamicObjectCheck
    {
        WorldObject const* center;
        uint32 spellId;
        float range;

        bool operator()(DynamicObject* dyn) const
        {
            return dyn && dyn->GetSpellId() == spellId && center->IsWithinDistInMap(dyn, range);
        }
    };

    std::vector<Creature*> FindAliveMcCreaturesActSorted(Player* bot, uint32 entry, float maxRange)
    {
        std::vector<Creature*> out;
        if (!bot || !bot->IsInWorld())
            return out;

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());

        for (Unit* u : units)
        {
            Creature* c = dynamic_cast<Creature*>(u);
            if (c && c->IsAlive() && c->IsInWorld() && !c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE))
                out.push_back(c);
        }

        std::sort(out.begin(), out.end(), [](Creature const* a, Creature const* b)
        {
            return a->GetObjectGuid() < b->GetObjectGuid();
        });
        return out;
    }

    bool IsMcActCasting(Unit const* unit, uint32 spellId)
    {
        if (!unit)
            return false;
        if (Spell const* sp = unit->GetCurrentSpell(CURRENT_GENERIC_SPELL))
            if (sp->m_spellInfo && sp->m_spellInfo->Id == spellId && sp->getState() != SPELL_STATE_FINISHED)
                return true;
        if (Spell const* sp = unit->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
            if (sp->m_spellInfo && sp->m_spellInfo->Id == spellId && sp->getState() != SPELL_STATE_FINISHED)
                return true;
        return false;
    }

    bool TryMcInterruptTarget(PlayerbotAI* ai, Player* bot, Unit* target, bool physicalOnly = false)
    {
        if (!ai || !bot || !target)
            return false;

        FaceTargetImmediately(bot, target);
        static constexpr uint32 kMelee[] = {
            6552u, 6554u,               // Pummel
            72u, 1671u, 1672u,          // Shield Bash
            1766u, 1767u, 1768u, 1769u  // Kick
        };
        for (uint32 id : kMelee)
        {
            if (bot->HasSpell(id) && bot->IsSpellReady(id) && ai->CanCastSpell(id, target, 0))
            {
                if (bot->IsNonMeleeSpellCasted(false))
                    bot->InterruptNonMeleeSpells(false);
                if (ai->CastSpell(id, target))
                    return true;
            }
        }

        if (physicalOnly)
            return false;

        static constexpr uint32 kRanged[] = {
            2139u,                                              // Counterspell
            10414u, 10413u, 10412u, 8046u, 8045u, 8044u, 8042u, // Earth Shock
            15487u                                              // Silence
        };
        for (uint32 id : kRanged)
        {
            if (bot->HasSpell(id) && bot->IsSpellReady(id) && ai->CanCastSpell(id, target, 0))
            {
                if (bot->IsNonMeleeSpellCasted(false))
                    bot->InterruptNonMeleeSpells(false);
                if (ai->CastSpell(id, target))
                    return true;
            }
        }
        return false;
    }

    bool TryMcOffensivePurge(PlayerbotAI* ai, Player* bot, Unit* target, uint32& outDuration)
    {
        if (!ai || !bot || !target)
            return false;

        uint32 purgeSpell = 0;
        if (bot->getClass() == CLASS_SHAMAN)
        {
            if (bot->HasSpell(MC_SPELL_PURGE_R2) && bot->IsSpellReady(MC_SPELL_PURGE_R2))
                purgeSpell = MC_SPELL_PURGE_R2;
            else if (bot->HasSpell(MC_SPELL_PURGE_R1) && bot->IsSpellReady(MC_SPELL_PURGE_R1))
                purgeSpell = MC_SPELL_PURGE_R1;
        }
        else if (bot->getClass() == CLASS_PRIEST)
        {
            if (bot->HasSpell(MC_SPELL_DISPEL_MAGIC_R2) && bot->IsSpellReady(MC_SPELL_DISPEL_MAGIC_R2))
                purgeSpell = MC_SPELL_DISPEL_MAGIC_R2;
            else if (bot->HasSpell(MC_SPELL_DISPEL_MAGIC_R1) && bot->IsSpellReady(MC_SPELL_DISPEL_MAGIC_R1))
                purgeSpell = MC_SPELL_DISPEL_MAGIC_R1;
        }

        if (!purgeSpell)
            return false;

        FaceTargetImmediately(bot, target);
        if (ai->CanCastSpell(purgeSpell, target, 0))
        {
            if (bot->IsNonMeleeSpellCasted(false))
                bot->InterruptNonMeleeSpells(false);
            outDuration = sPlayerbotAIConfig.globalCoolDown;
            return ai->CastSpell(purgeSpell, target, nullptr, false, &outDuration);
        }
        return false;
    }

    Player* SelectBestMcRaidCleanseTarget(Player* bot, float maxRange, std::initializer_list<uint32> auraIds,
                                          bool prioTank, bool prioHealer, bool prioLowHp, bool prioMelee = false)
    {
        Player* best = nullptr;
        int bestScore = -1;

        auto evaluate = [&](Player* m)
        {
            if (!m || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
                return;
            if (!bot->IsWithinDistInMap(m, maxRange + 10.0f))
                return;

            bool hasAura = false;
            for (uint32 id : auraIds)
            {
                if (m->HasAura(id))
                {
                    hasAura = true;
                    break;
                }
            }
            if (!hasAura)
                return;

            int score = 10;
            if (prioTank && PlayerbotAI::IsTank(m))
                score += 120;
            if (prioHealer && PlayerbotAI::IsHeal(m))
                score += 95;
            if (prioMelee && !PlayerbotAI::IsTank(m) && !PlayerbotAI::IsHeal(m) &&
                (m->getClass() == CLASS_ROGUE || m->getClass() == CLASS_WARRIOR))
                score += 75;
            if (prioLowHp && m->GetHealthPercent() < 70.0f)
                score += static_cast<int>(100.0f - m->GetHealthPercent());
            if (bot->IsWithinDistInMap(m, maxRange))
                score += 25;
            if (m == bot)
                score += 12;

            if (score > bestScore)
            {
                bestScore = score;
                best = m;
            }
        };

        evaluate(bot);
        if (Group* g = bot->GetGroup())
        {
            for (GroupReference* ref = g->GetFirstMember(); ref; ref = ref->next())
                evaluate(ref->getSource());
        }
        return best;
    }

    bool ExecuteMcDecurse(McRaidMovementAction* act, PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds,
                          bool prioTank, bool prioHealer, bool prioLowHp, bool prioMelee = false)
    {
        uint32 spellId = 0;
        if (bot->getClass() == CLASS_MAGE && bot->HasSpell(MC_SPELL_REMOVE_LESSER_CURSE) && bot->IsSpellReady(MC_SPELL_REMOVE_LESSER_CURSE))
            spellId = MC_SPELL_REMOVE_LESSER_CURSE;
        else if (bot->getClass() == CLASS_DRUID && bot->HasSpell(MC_SPELL_REMOVE_CURSE) && bot->IsSpellReady(MC_SPELL_REMOVE_CURSE))
            spellId = MC_SPELL_REMOVE_CURSE;

        if (!spellId)
            return false;

        constexpr float kMaxRange = 30.0f;
        Player* target = SelectBestMcRaidCleanseTarget(bot, kMaxRange, auraIds, prioTank, prioHealer, prioLowHp, prioMelee);
        if (!target)
            return false;

        if (!bot->IsWithinDistInMap(target, kMaxRange))
            return ai->CanMove() && act->MoveNear(target, kMaxRange - 4.0f);

        FaceTargetImmediately(bot, target);
        if (ai->CanCastSpell(spellId, target, 0))
        {
            uint32 dur = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell(spellId, target, nullptr, false, &dur))
            {
                act->SetDuration(dur);
                return true;
            }
        }
        return false;
    }

    bool ExecuteMcFriendlyMagicDispel(McRaidMovementAction* act, PlayerbotAI* ai, Player* bot, std::initializer_list<uint32> auraIds,
                                      bool prioTank, bool prioHealer, bool prioLowHp)
    {
        uint32 spellId = 0;
        float maxRange = 30.0f;
        if (bot->getClass() == CLASS_PRIEST)
        {
            if (bot->HasSpell(MC_SPELL_DISPEL_MAGIC_R2) && bot->IsSpellReady(MC_SPELL_DISPEL_MAGIC_R2))
                spellId = MC_SPELL_DISPEL_MAGIC_R2;
            else if (bot->HasSpell(MC_SPELL_DISPEL_MAGIC_R1) && bot->IsSpellReady(MC_SPELL_DISPEL_MAGIC_R1))
                spellId = MC_SPELL_DISPEL_MAGIC_R1;
        }
        else if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(MC_SPELL_CLEANSE) && bot->IsSpellReady(MC_SPELL_CLEANSE))
        {
            spellId = MC_SPELL_CLEANSE;
            maxRange = 40.0f;
        }

        if (!spellId)
            return false;

        Player* target = SelectBestMcRaidCleanseTarget(bot, maxRange, auraIds, prioTank, prioHealer, prioLowHp);
        if (!target)
            return false;

        if (!bot->IsWithinDistInMap(target, maxRange))
            return ai->CanMove() && act->MoveNear(target, maxRange - 4.0f);

        FaceTargetImmediately(bot, target);
        if (ai->CanCastSpell(spellId, target, 0))
        {
            uint32 dur = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell(spellId, target, nullptr, false, &dur))
            {
                act->SetDuration(dur);
                return true;
            }
        }
        return false;
    }

    bool MoveBotAwayFromTargetAct(McRaidMovementAction* act, PlayerbotAI* ai, Player* bot, WorldObject const* danger, float safeDist, bool isReaction)
    {
        if (!act || !ai || !bot || !danger || !ai->CanMove())
            return false;

        WorldPosition const botPos(bot);
        WorldPosition const dangerPos(danger);
        std::list<HazardPosition> const& hazards = ai->GetAiObjectContext()->GetValue<std::list<HazardPosition>>("hazards")->Get();
        float const baseAngle = dangerPos.getAngleTo(botPos);
        static constexpr float kOffsets[] = { 0.0f, 0.45f, -0.45f, 0.9f, -0.9f, 1.35f, -1.35f, 2.0f, -2.0f };

        for (float offset : kOffsets)
        {
            float const angle = baseAngle + offset;
            WorldPosition candidate = dangerPos + WorldPosition(0, safeDist * std::cos(angle), safeDist * std::sin(angle), 1.0f);
            candidate.setZ(candidate.getHeight());
            if (IsPointNearMcHazards(candidate, hazards))
                continue;
            if (!botPos.canPathTo(candidate, bot))
                continue;

            if (act->MoveTo(bot->GetMapId(), candidate.getX(), candidate.getY(), candidate.getZ(), false, isReaction, false, true))
            {
                if (!isReaction)
                    act->WaitForReach(botPos.distance(candidate));
                return true;
            }
        }
        return false;
    }

    bool IsMcActBanished(Unit const* u)
    {
        return u && (u->HasAura(MC_SPELL_BANISH_R2) || u->HasAura(MC_SPELL_BANISH_R1));
    }

    uint32 GetMcActAuraStacks(Unit const* u, uint32 spellId)
    {
        if (!u || !spellId)
            return 0;
        if (SpellAuraHolder const* h = u->GetSpellAuraHolder(spellId))
            return h->GetStackAmount();
        return 0;
    }
}

// --- 1. Lucifron (12118 + 2x 12119 Flamewaker Protector) ---
bool LucifronMindControlAction::Execute(Event& /*event*/)
{
    for (Creature* prot : FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER_PROTECTOR, 45.0f))
    {
        if (IsMcActCasting(prot, MC_SPELL_DOMINATE_MIND) && TryMcInterruptTarget(ai, bot, prot))
            return true;
    }

    Group* group = bot->GetGroup();
    if (!group)
        return false;

    Player* charmed = nullptr;
    for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
    {
        Player* m = ref->getSource();
        if (!m || m == bot || !m->IsInWorld() || m->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(m))
            continue;
        if (!sServerFacade.IsHostileTo(bot, m))
            continue;
        if (m->HasAura(MC_SPELL_DOMINATE_MIND) || m->HasAura(MC_SPELL_DOMINATE_MIND_ALT) || sServerFacade.IsCharmed(m))
        {
            charmed = m;
            break;
        }
    }
    if (!charmed)
        return false;

    if (!bot->IsWithinDistInMap(charmed, 30.0f))
        return ai->CanMove() && MoveNear(charmed, 26.0f);

    uint32 dur = sPlayerbotAIConfig.globalCoolDown;
    if (TryMcOffensivePurge(ai, bot, charmed, dur))
    {
        SetDuration(dur);
        return true;
    }

    if (bot->getClass() == CLASS_MAGE && !charmed->IsPolymorphed())
    {
        uint32 const polyId = bot->HasSpell(12826) ? 12826u : (bot->HasSpell(12825) ? 12825u : (bot->HasSpell(12824) ? 12824u : (bot->HasSpell(118) ? 118u : 0u)));
        if (polyId && bot->IsSpellReady(polyId) && ai->CanCastSpell(polyId, charmed, 0))
        {
            FaceTargetImmediately(bot, charmed);
            if (ai->CastSpell(polyId, charmed, nullptr, false, &dur))
            {
                SetDuration(dur);
                return true;
            }
        }
    }
    return false;
}

bool LucifronProtectorFocusAction::Execute(Event& /*event*/)
{
    std::vector<Creature*> prots = FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER_PROTECTOR, 65.0f);
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_LUCIFRON);

    if (ai->IsTank(bot))
    {
        if (IsPrimaryMcTank(ai, bot) && boss && boss->GetVictim() != bot)
        {
            SwitchCombatTarget(ai, bot, boss);
            return TryTankTauntTarget(ai, bot, boss) || true;
        }

        for (Creature* prot : prots)
        {
            if (prot->GetVictim() != bot && (!prot->GetVictim() || !prot->GetVictim()->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(prot->GetVictim()))))
            {
                SwitchCombatTarget(ai, bot, prot);
                return TryTankTauntTarget(ai, bot, prot) || true;
            }
        }
        return false;
    }

    if (prots.empty())
        return false;

    Creature* best = prots.front();
    for (Creature* p : prots)
        if (p->GetHealth() < best->GetHealth())
            best = p;

    bool switched = false;
    if (AI_VALUE(ObjectGuid, "current target") != best->GetObjectGuid())
    {
        SwitchCombatTarget(ai, bot, best);
        switched = true;
    }

    if (!ai->IsRanged(bot) && !ai->IsHeal(bot) && best->GetVictim() && best->GetVictim() != bot &&
        best->HasInArc(bot, M_PI_F * 0.65f) && bot->GetDistance(best) <= 8.0f && ai->CanMove())
    {
        float const behindAngle = best->GetOrientation() + M_PI_F;
        float const r = std::max(2.5f, best->GetCombatReach());
        WorldPosition const targetPos(bot->GetMapId(), best->GetPositionX() + r * std::cos(behindAngle),
                                      best->GetPositionY() + r * std::sin(behindAngle), best->GetPositionZ());
        if (MoveTo(bot->GetMapId(), targetPos.getX(), targetPos.getY(), targetPos.getZ(), false, IsReaction(), false, true))
            return true;
    }

    return switched;
}

bool LucifronCleanseAction::Execute(Event& /*event*/)
{
    if (ExecuteMcDecurse(this, ai, bot, { MC_SPELL_LUCIFRON_CURSE }, false, true, false))
        return true;
    return ExecuteMcFriendlyMagicDispel(this, ai, bot, { MC_SPELL_IMPENDING_DOOM }, true, true, true);
}

// --- 3. Gehennas (12259 + 2x 11661 Flamewaker) ---
bool GehennasDecurseAction::Execute(Event& /*event*/)
{
    return ExecuteMcDecurse(this, ai, bot, { MC_SPELL_GEHENNAS_CURSE }, true, true, true);
}

bool GehennasRainOfFireAction::Execute(Event& /*event*/)
{
    if (!ai->CanMove())
        return false;

    std::list<DynamicObject*> dyns;
    McActDynamicObjectCheck check{ bot, MC_SPELL_RAIN_OF_FIRE, 14.0f };
    MaNGOS::DynamicObjectListSearcher<McActDynamicObjectCheck> searcher(dyns, check);
    Cell::VisitAllObjects(bot, searcher, 14.0f, ai::IsInParallelBotSense());

    if (!dyns.empty())
    {
        DynamicObject* closest = nullptr;
        float bestDist = FLT_MAX;
        for (DynamicObject* d : dyns)
        {
            float const dist = bot->GetDistance(d);
            if (dist < bestDist)
            {
                bestDist = dist;
                closest = d;
            }
        }
        if (closest)
            return MoveBotAwayFromTargetAct(this, ai, bot, closest, 14.0f, IsReaction());
    }

    if (bot->HasAura(MC_SPELL_RAIN_OF_FIRE))
    {
        if (Creature* boss = FindMcBossInCombat(ai, MC_NPC_GEHENNAS))
            return MoveBotAwayFromTargetAct(this, ai, bot, boss, std::max(14.0f, bot->GetDistance(boss) + 8.0f), IsReaction());
    }
    return false;
}

bool GehennasAddFocusAction::Execute(Event& /*event*/)
{
    std::vector<Creature*> adds = FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER, 65.0f);
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_GEHENNAS);

    if (ai->IsTank(bot))
    {
        if (IsPrimaryMcTank(ai, bot) && boss && boss->GetVictim() != bot)
        {
            SwitchCombatTarget(ai, bot, boss);
            return TryTankTauntTarget(ai, bot, boss) || true;
        }

        for (Creature* add : adds)
        {
            if (add->GetVictim() != bot && (!add->GetVictim() || !add->GetVictim()->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(add->GetVictim()))))
            {
                SwitchCombatTarget(ai, bot, add);
                return TryTankTauntTarget(ai, bot, add) || true;
            }
            if (add->GetVictim() == bot && ai->CanMove())
            {
                if (Group* g = bot->GetGroup())
                {
                    for (GroupReference* ref = g->GetFirstMember(); ref; ref = ref->next())
                    {
                        Player* m = ref->getSource();
                        if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
                            PlayerbotAI::IsHeal(m) && add->IsWithinDistInMap(m, 13.0f))
                        {
                            return MoveBotAwayFromTargetAct(this, ai, bot, m, 18.0f, IsReaction());
                        }
                    }
                }
            }
        }
        return false;
    }

    if (adds.empty())
        return false;

    Creature* best = adds.front();
    for (Creature* a : adds)
        if (a->GetHealth() < best->GetHealth())
            best = a;

    if (AI_VALUE(ObjectGuid, "current target") != best->GetObjectGuid())
    {
        SwitchCombatTarget(ai, bot, best);
        return true;
    }
    return false;
}

// --- 4. Garr (12057 + 8x 12099 Firesworn) ---
bool GarrBanishFireswornAction::Execute(Event& /*event*/)
{
    static constexpr uint32 kMcGarrBanishTaskTag = 0x2001u;

    if (bot->getClass() != CLASS_WARLOCK)
        return false;

    uint32 const banishId = bot->HasSpell(MC_SPELL_BANISH_R2) ? MC_SPELL_BANISH_R2 : (bot->HasSpell(MC_SPELL_BANISH_R1) ? MC_SPELL_BANISH_R1 : 0);
    if (!banishId || !bot->IsSpellReady(banishId))
        return false;

    std::vector<Creature*> adds = FindAliveMcCreaturesActSorted(bot, MC_NPC_FIRESWORN, 85.0f);
    if (adds.size() <= 1)
        return false;

    Creature* assigned = nullptr;
    SquadBlackboard* squad = ai->GetSquadBlackboard();
    if (squad)
    {
        ObjectGuid const selfGuid = bot->GetObjectGuid();

        // 1. Honor existing sticky Firesworn assignment (never shifts when another Warlock dies).
        for (size_t i = adds.size(); i-- > 1; )
        {
            Creature* cand = adds[i];
            if (squad->GetStickyTaskAssignee(kMcGarrBanishTaskTag, cand->GetGUIDLow()) == selfGuid)
            {
                squad->GetOrClaimStickyTask(kMcGarrBanishTaskTag, cand->GetGUIDLow(), selfGuid, cand->GetObjectGuid(), 35000u);
                assigned = cand;
                break;
            }
        }

        // 2. Otherwise claim the highest-index unclaimed Firesworn (leaving adds[0] as raid kill target).
        if (!assigned)
        {
            for (size_t i = adds.size(); i-- > 1; )
            {
                Creature* cand = adds[i];
                if (IsMcActBanished(cand))
                    continue;
                if (squad->IsMobCcClaimedByOther(cand->GetObjectGuid(), selfGuid))
                    continue;
                if (!squad->GetStickyTaskAssignee(kMcGarrBanishTaskTag, cand->GetGUIDLow()).IsEmpty())
                    continue;
                if (squad->GetOrClaimStickyTask(kMcGarrBanishTaskTag, cand->GetGUIDLow(), selfGuid, cand->GetObjectGuid(), 35000u) == selfGuid)
                {
                    assigned = cand;
                    break;
                }
            }
        }
    }
    else
    {
        std::vector<Player*> warlocks;
        if (Group* g = bot->GetGroup())
        {
            for (GroupReference* ref = g->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) && m->getClass() == CLASS_WARLOCK)
                    warlocks.push_back(m);
            }
        }
        else
        {
            warlocks.push_back(bot);
        }

        std::sort(warlocks.begin(), warlocks.end(), [](Player const* a, Player const* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
        auto it = std::find(warlocks.begin(), warlocks.end(), bot);
        if (it == warlocks.end())
            return false;

        size_t const myIdx = static_cast<size_t>(std::distance(warlocks.begin(), it));
        if (myIdx >= adds.size() - 1)
            return false;

        assigned = adds[adds.size() - 1 - myIdx];
    }

    if (!assigned || IsMcActBanished(assigned))
        return false;

    if (!bot->IsWithinDistInMap(assigned, 28.0f))
        return ai->CanMove() && MoveNear(assigned, 25.0f);

    if (squad && squad->IsMobCcClaimedByOther(assigned->GetObjectGuid(), bot->GetObjectGuid()))
        return false;

    FaceTargetImmediately(bot, assigned);
    if (ai->CanCastSpell(banishId, assigned, 0))
    {
        uint32 dur = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(banishId, assigned, nullptr, false, &dur))
        {
            if (squad)
                squad->TryClaimCc(assigned->GetObjectGuid(), bot->GetObjectGuid(), banishId, 30000u);
            SetDuration(dur);
            return true;
        }
    }
    return false;
}

bool GarrFireswornControlAction::Execute(Event& /*event*/)
{
    std::vector<Creature*> allAdds = FindAliveMcCreaturesActSorted(bot, MC_NPC_FIRESWORN, 85.0f);
    std::vector<Creature*> unbanished;
    for (Creature* c : allAdds)
        if (!IsMcActBanished(c))
            unbanished.push_back(c);

    if (!ai->IsTank(bot) && !ai->IsRanged(bot) && !ai->IsHeal(bot))
    {
        for (Creature* c : unbanished)
        {
            if (c->GetHealthPercent() <= 16.0f && bot->GetDistance(c) < 13.5f)
            {
                if (Creature* boss = FindMcBossInCombat(ai, MC_NPC_GARR))
                    SwitchCombatTarget(ai, bot, boss);
                if (MoveBotAwayFromTargetAct(this, ai, bot, c, 15.5f, IsReaction()))
                    return true;
            }
        }
    }

    Creature* boss = FindMcBossInCombat(ai, MC_NPC_GARR);
    if (ai->IsTank(bot))
    {
        if (IsPrimaryMcTank(ai, bot) && boss && boss->GetVictim() != bot)
        {
            SwitchCombatTarget(ai, bot, boss);
            return TryTankTauntTarget(ai, bot, boss) || true;
        }

        for (Creature* c : unbanished)
        {
            if (c->GetVictim() != bot && (!c->GetVictim() || !c->GetVictim()->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(c->GetVictim()))))
            {
                SwitchCombatTarget(ai, bot, c);
                return TryTankTauntTarget(ai, bot, c) || true;
            }
            if (c->GetVictim() == bot && boss && c->GetDistance(boss) < 17.0f && ai->CanMove())
            {
                return MoveBotAwayFromTargetAct(this, ai, bot, boss, 23.0f, IsReaction());
            }
        }
        return false;
    }

    Unit* desired = nullptr;
    if (!unbanished.empty())
    {
        Creature* focus = unbanished.front();
        desired = (!ai->IsRanged(bot) && focus->GetHealthPercent() <= 16.0f && boss) ? boss : focus;
    }
    else
    {
        desired = boss;
    }

    if (desired && AI_VALUE(ObjectGuid, "current target") != desired->GetObjectGuid())
    {
        SwitchCombatTarget(ai, bot, desired);
        return true;
    }
    return false;
}

bool GarrDispelAction::Execute(Event& /*event*/)
{
    if (bot->getClass() == CLASS_PALADIN && bot->HasSpell(MC_SPELL_FREEDOM) && bot->IsSpellReady(MC_SPELL_FREEDOM))
    {
        Player* snaredTank = SelectBestMcRaidCleanseTarget(bot, 30.0f, { MC_SPELL_MAGMA_SHACKLES }, true, false, false, true);
        if (snaredTank && bot->IsWithinDistInMap(snaredTank, 30.0f) && ai->CanCastSpell(MC_SPELL_FREEDOM, snaredTank, 0))
        {
            FaceTargetImmediately(bot, snaredTank);
            uint32 dur = sPlayerbotAIConfig.globalCoolDown;
            if (ai->CastSpell(MC_SPELL_FREEDOM, snaredTank, nullptr, false, &dur))
            {
                SetDuration(dur);
                return true;
            }
        }
    }

    return ExecuteMcFriendlyMagicDispel(this, ai, bot, { MC_SPELL_MAGMA_SHACKLES, MC_SPELL_FIRESWORN_IMMO_1, MC_SPELL_FIRESWORN_IMMO_2 }, true, true, true);
}

// --- 5. Shazzrah (12264) ---
bool ShazzrahBlinkSnapbackAction::Execute(Event& /*event*/)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_SHAZZRAH);
    if (!boss)
    {
        std::vector<Creature*> found = FindAliveMcCreaturesActSorted(bot, MC_NPC_SHAZZRAH, 65.0f);
        if (!found.empty())
            boss = found.front();
    }
    if (!boss || !boss->IsInCombat())
        return false;

    if (ai->IsTank(bot))
    {
        SwitchCombatTarget(ai, bot, boss);
        FaceTargetImmediately(bot, boss);

        float const dist2d = sServerFacade.GetDistance2d(bot, boss);
        if (dist2d >= 8.0f && dist2d <= 25.0f)
        {
            if (bot->getClass() == CLASS_WARRIOR && ai->CanCastSpell(MC_SPELL_INTERCEPT, boss, 0))
            {
                if (ai->CastSpell(MC_SPELL_INTERCEPT, boss))
                {
                    TryTankTauntTarget(ai, bot, boss);
                    return true;
                }
            }
            else if (bot->getClass() == CLASS_DRUID && ai->CanCastSpell(MC_SPELL_FERAL_CHARGE, boss, 0))
            {
                if (ai->CastSpell(MC_SPELL_FERAL_CHARGE, boss))
                {
                    TryTankTauntTarget(ai, bot, boss);
                    return true;
                }
            }
        }

        if (TryTankTauntTarget(ai, bot, boss))
            return true;

        if (!boss->CanReachWithMeleeAttack(bot) && ai->CanMove())
            return MoveNear(boss, 3.0f);

        return false;
    }

    if ((ai->IsRanged(bot) || ai->IsHeal(bot)) && bot->GetDistance(boss) < 13.0f)
        return MoveBotAwayFromTargetAct(this, ai, bot, boss, 19.0f, IsReaction());

    return false;
}

bool ShazzrahPurgeAction::Execute(Event& /*event*/)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_SHAZZRAH);
    if (!boss || !boss->HasAura(MC_SPELL_DEADEN_MAGIC))
        return false;

    if (!bot->IsWithinDistInMap(boss, 30.0f))
        return ai->CanMove() && MoveNear(boss, 26.0f);

    uint32 dur = sPlayerbotAIConfig.globalCoolDown;
    if (TryMcOffensivePurge(ai, bot, boss, dur))
    {
        SetDuration(dur);
        return true;
    }
    return false;
}

bool ShazzrahDecurseAction::Execute(Event& /*event*/)
{
    return ExecuteMcDecurse(this, ai, bot, { MC_SPELL_SHAZZRAH_CURSE }, true, true, true, true);
}

bool ShazzrahMeleeEvadeAction::Execute(Event& /*event*/)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_SHAZZRAH);
    if (!boss)
        return false;

    return MoveBotAwayFromTargetAct(this, ai, bot, boss, 15.0f, IsReaction());
}

// --- 7. Sulfuron Harbinger (12098 + 4x 11662 Flamewaker Priest) ---
bool SulfuronInterruptHealAction::Execute(Event& /*event*/)
{
    SquadBlackboard* squad = ai->GetSquadBlackboard();
    for (Creature* priest : FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER_PRIEST, 45.0f))
    {
        if (!IsMcActCasting(priest, MC_SPELL_DARK_MENDING))
            continue;
        if (squad && squad->IsInterruptAlreadyClaimed(priest->GetObjectGuid(), MC_SPELL_DARK_MENDING, bot->GetObjectGuid()))
            continue;
        if (TryMcInterruptTarget(ai, bot, priest))
        {
            if (squad)
                squad->TryClaimInterrupt(priest->GetObjectGuid(), MC_SPELL_DARK_MENDING, bot->GetObjectGuid(), InterruptPriority::HealOrCc, 2000u);
            return true;
        }
    }
    return false;
}

bool SulfuronPriestFocusAction::Execute(Event& /*event*/)
{
    std::vector<Creature*> priests = FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER_PRIEST, 75.0f);
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_SULFURON);

    if (priests.empty())
    {
        if (!ai->IsTank(bot) && boss && AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid())
        {
            SwitchCombatTarget(ai, bot, boss);
            return true;
        }
        return false;
    }

    Creature* focus = priests.front();
    for (Creature* p : priests)
        if (p->GetHealth() < focus->GetHealth())
            focus = p;

    if (ai->IsTank(bot))
    {
        if (IsPrimaryMcTank(ai, bot) && boss && boss->GetVictim() != bot)
        {
            SwitchCombatTarget(ai, bot, boss);
            return TryTankTauntTarget(ai, bot, boss) || true;
        }

        for (Creature* p : priests)
        {
            if (p->GetVictim() != bot && (!p->GetVictim() || !p->GetVictim()->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(p->GetVictim()))))
            {
                SwitchCombatTarget(ai, bot, p);
                return TryTankTauntTarget(ai, bot, p) || true;
            }
        }

        if (focus->GetVictim() == bot && priests.size() > 1 && ai->CanMove())
        {
            for (Creature* other : priests)
            {
                if (other != focus && focus->GetDistance(other) < 16.0f)
                    return MoveBotAwayFromTargetAct(this, ai, bot, other, 20.0f, IsReaction());
            }
        }
        return false;
    }

    if (AI_VALUE(ObjectGuid, "current target") != focus->GetObjectGuid())
    {
        SwitchCombatTarget(ai, bot, focus);
        return true;
    }
    return false;
}

bool SulfuronDispelAction::Execute(Event& /*event*/)
{
    return ExecuteMcFriendlyMagicDispel(this, ai, bot, { MC_SPELL_PRIEST_SWP_1, MC_SPELL_PRIEST_SWP_2, MC_SPELL_PRIEST_IMMOLATE }, true, true, true);
}

// --- 8. Golemagg the Incinerator (11988 + 2x 11672 Core Rager) ---
bool GolemaggBossFocusAction::Execute(Event& /*event*/)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_GOLEMAGG);
    if (!boss)
    {
        std::vector<Creature*> found = FindAliveMcCreaturesActSorted(bot, MC_NPC_GOLEMAGG, 75.0f);
        if (!found.empty())
            boss = found.front();
    }
    if (!boss || !boss->IsInCombat())
        return false;

    if (AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid())
    {
        SwitchCombatTarget(ai, bot, boss);
        return true;
    }
    return false;
}

bool GolemaggRagerOfftankAction::Execute(Event& /*event*/)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_GOLEMAGG);
    if (!boss)
    {
        std::vector<Creature*> found = FindAliveMcCreaturesActSorted(bot, MC_NPC_GOLEMAGG, 75.0f);
        if (!found.empty())
            boss = found.front();
    }

    if (IsPrimaryMcTank(ai, bot))
    {
        if (boss && boss->IsInCombat() && boss->GetVictim() != bot)
        {
            SwitchCombatTarget(ai, bot, boss);
            return TryTankTauntTarget(ai, bot, boss) || true;
        }
        return false;
    }

    std::vector<Creature*> ragers = FindAliveMcCreaturesActSorted(bot, MC_NPC_CORE_RAGER, 80.0f);
    if (ragers.empty())
        return false;

    size_t idx = 0;
    SquadBlackboard* squad = ai->GetSquadBlackboard();
    int8 const tankSlot = squad ? squad->GetTankSlotIndex(bot->GetObjectGuid()) : -1;
    if (tankSlot >= 1)
    {
        idx = static_cast<size_t>(tankSlot - 1);
    }
    else
    {
        std::vector<Player*> ots;
        if (Group* g = bot->GetGroup())
        {
            for (GroupReference* ref = g->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) &&
                    PlayerbotAI::IsTank(m) && !IsPrimaryMcTank(ai, m))
                    ots.push_back(m);
            }
        }
        if (ots.empty())
            ots.push_back(bot);
        std::sort(ots.begin(), ots.end(), [](Player const* a, Player const* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });

        auto it = std::find(ots.begin(), ots.end(), bot);
        idx = (it != ots.end()) ? static_cast<size_t>(std::distance(ots.begin(), it)) : 0;
    }
    Creature* assigned = ragers[idx % ragers.size()];

    SwitchCombatTarget(ai, bot, assigned);
    if (assigned->GetVictim() != bot)
    {
        if (TryTankTauntTarget(ai, bot, assigned))
            return true;
        if (!assigned->CanReachWithMeleeAttack(bot) && ai->CanMove())
            return MoveNear(assigned, 3.0f);
        return true;
    }

    if (boss && assigned->GetDistance(boss) < 20.0f && ai->CanMove())
        return MoveBotAwayFromTargetAct(this, ai, bot, boss, 25.0f, IsReaction());

    return false;
}

bool GolemaggTankAndMeleeAction::Execute(Event& /*event*/)
{
    Creature* boss = FindMcBossInCombat(ai, MC_NPC_GOLEMAGG);
    if (!boss)
        return false;

    if (ai->IsTank(bot))
    {
        uint32 dur = sPlayerbotAIConfig.globalCoolDown;
        if (bot->getClass() == CLASS_WARRIOR)
        {
            if (bot->HasSpell(MC_SPELL_SHIELD_BLOCK) && bot->IsSpellReady(MC_SPELL_SHIELD_BLOCK) && ai->CanCastSpell(MC_SPELL_SHIELD_BLOCK, bot, 0))
                return ai->CastSpell(MC_SPELL_SHIELD_BLOCK, bot);
            if ((bot->GetHealthPercent() < 40.0f || GetMcActAuraStacks(bot, MC_SPELL_MAGMA_SPLASH) >= 8 || boss->GetHealthPercent() <= 10.0f))
            {
                if (!bot->HasAura(MC_SPELL_LAST_STAND) && bot->HasSpell(MC_SPELL_LAST_STAND) && bot->IsSpellReady(MC_SPELL_LAST_STAND) &&
                    ai->CanCastSpell(MC_SPELL_LAST_STAND, bot, 0) && ai->CastSpell(MC_SPELL_LAST_STAND, bot, nullptr, false, &dur))
                {
                    SetDuration(dur);
                    return true;
                }
                if (!bot->HasAura(MC_SPELL_SHIELD_WALL) && bot->HasSpell(MC_SPELL_SHIELD_WALL) && bot->IsSpellReady(MC_SPELL_SHIELD_WALL) &&
                    ai->CanCastSpell(MC_SPELL_SHIELD_WALL, bot, 0) && ai->CastSpell(MC_SPELL_SHIELD_WALL, bot, nullptr, false, &dur))
                {
                    SetDuration(dur);
                    return true;
                }
            }
        }
        return false;
    }

    if (!ai->IsRanged(bot) && !ai->IsHeal(bot) && boss->GetHealthPercent() <= 11.0f && bot->GetDistance(boss) < 14.5f)
        return MoveBotAwayFromTargetAct(this, ai, bot, boss, 16.5f, IsReaction());

    return false;
}

// --- 9. Majordomo Executus (12018 + 4x 11663 Healer + 4x 11664 Elite) ---
bool MajordomoReflectStopCastAction::Execute(Event& /*event*/)
{
    bool acted = false;

    Spell const* curSpell = bot->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!curSpell)
        curSpell = bot->GetCurrentSpell(CURRENT_CHANNELED_SPELL);

    if (curSpell && curSpell->m_spellInfo && !IsPositiveSpell(curSpell->m_spellInfo) &&
        (curSpell->m_spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC || curSpell->m_spellInfo->School != SPELL_SCHOOL_NORMAL))
    {
        Unit* castTarget = curSpell->m_targets.getUnitTarget();
        if (!castTarget)
            castTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (castTarget && castTarget->HasAura(MC_SPELL_MAGIC_REFLECTION))
        {
            bot->InterruptNonMeleeSpells(false);
            acted = true;
        }
    }

    if (ai->IsRanged(bot) && bot->getClass() != CLASS_HUNTER && !ai->IsHeal(bot))
    {
        Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (target && target->IsAlive() && target->HasAura(MC_SPELL_MAGIC_REFLECTION) &&
            bot->HasSpell(MC_SPELL_SHOOT_WAND) && bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED) &&
            !bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
        {
            FaceTargetImmediately(bot, target);
            if (ai->CanCastSpell(MC_SPELL_SHOOT_WAND, target, 0) && ai->CastSpell(MC_SPELL_SHOOT_WAND, target))
                acted = true;
        }
    }

    return acted;
}

bool MajordomoPolymorphHealerAction::Execute(Event& /*event*/)
{
    static constexpr uint32 kMcMajordomoPolyTaskTag = 0x2002u;

    if (bot->getClass() != CLASS_MAGE)
        return false;

    uint32 const polyId = bot->HasSpell(12826) ? 12826u : (bot->HasSpell(12825) ? 12825u : (bot->HasSpell(12824) ? 12824u : (bot->HasSpell(118) ? 118u : 0u)));
    if (!polyId || !bot->IsSpellReady(polyId))
        return false;

    std::vector<Creature*> healers;
    for (Creature* h : FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER_HEALER, 85.0f))
    {
        if (sServerFacade.IsHostileTo(bot, h) && !h->HasAura(MC_SPELL_IMMUNE_POLY))
            healers.push_back(h);
    }
    if (healers.size() <= 1)
        return false;

    Creature* assigned = nullptr;
    SquadBlackboard* squad = ai->GetSquadBlackboard();
    if (squad)
    {
        ObjectGuid const selfGuid = bot->GetObjectGuid();

        // 1. Honor existing sticky Flamewaker Healer assignment (never shifts when another Mage dies).
        for (size_t i = healers.size(); i-- > 1; )
        {
            Creature* cand = healers[i];
            if (squad->GetStickyTaskAssignee(kMcMajordomoPolyTaskTag, cand->GetGUIDLow()) == selfGuid)
            {
                squad->GetOrClaimStickyTask(kMcMajordomoPolyTaskTag, cand->GetGUIDLow(), selfGuid, cand->GetObjectGuid(), 50000u);
                assigned = cand;
                break;
            }
        }

        // 2. Otherwise claim the highest-index unclaimed Flamewaker Healer (leaving healers[0] as kill target).
        if (!assigned)
        {
            for (size_t i = healers.size(); i-- > 1; )
            {
                Creature* cand = healers[i];
                if (cand->IsPolymorphed() || cand->HasAura(MC_SPELL_MAGIC_REFLECTION))
                    continue;
                if (squad->IsMobCcClaimedByOther(cand->GetObjectGuid(), selfGuid))
                    continue;
                if (!squad->GetStickyTaskAssignee(kMcMajordomoPolyTaskTag, cand->GetGUIDLow()).IsEmpty())
                    continue;
                if (squad->GetOrClaimStickyTask(kMcMajordomoPolyTaskTag, cand->GetGUIDLow(), selfGuid, cand->GetObjectGuid(), 50000u) == selfGuid)
                {
                    assigned = cand;
                    break;
                }
            }
        }
    }
    else
    {
        std::vector<Player*> mages;
        if (Group* g = bot->GetGroup())
        {
            for (GroupReference* ref = g->GetFirstMember(); ref; ref = ref->next())
            {
                Player* m = ref->getSource();
                if (m && m->IsInWorld() && m->GetMap() == bot->GetMap() && sServerFacade.IsAlive(m) && m->getClass() == CLASS_MAGE)
                    mages.push_back(m);
            }
        }
        else
        {
            mages.push_back(bot);
        }

        std::sort(mages.begin(), mages.end(), [](Player const* a, Player const* b) { return a->GetObjectGuid() < b->GetObjectGuid(); });
        auto it = std::find(mages.begin(), mages.end(), bot);
        if (it == mages.end())
            return false;

        size_t const myIdx = static_cast<size_t>(std::distance(mages.begin(), it));
        if (myIdx >= healers.size() - 1)
            return false;

        assigned = healers[healers.size() - 1 - myIdx];
    }

    if (!assigned || assigned->IsPolymorphed() || assigned->HasAura(MC_SPELL_MAGIC_REFLECTION))
        return false;

    if (!bot->IsWithinDistInMap(assigned, 29.0f))
        return ai->CanMove() && MoveNear(assigned, 25.0f);

    if (squad && squad->IsMobCcClaimedByOther(assigned->GetObjectGuid(), bot->GetObjectGuid()))
        return false;

    FaceTargetImmediately(bot, assigned);
    if (ai->CanCastSpell(polyId, assigned, 0))
    {
        uint32 dur = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(polyId, assigned, nullptr, false, &dur))
        {
            if (squad)
                squad->TryClaimCc(assigned->GetObjectGuid(), bot->GetObjectGuid(), polyId, 45000u);
            SetDuration(dur);
            return true;
        }
    }
    return false;
}

bool MajordomoTargetPriorityAction::Execute(Event& /*event*/)
{
    std::vector<Creature*> healers = FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER_HEALER, 85.0f);
    std::vector<Creature*> elites = FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER_ELITE, 85.0f);
    SquadBlackboard* squad = ai->GetSquadBlackboard();

    for (Creature* h : healers)
    {
        if (!h->IsPolymorphed() &&
            (IsMcActCasting(h, MC_SPELL_HEALER_SB_1) || IsMcActCasting(h, MC_SPELL_HEALER_SB_2)))
        {
            if (squad && squad->IsInterruptAlreadyClaimed(h->GetObjectGuid(), 0, bot->GetObjectGuid()))
                continue;
            if (TryMcInterruptTarget(ai, bot, h, h->HasAura(MC_SPELL_MAGIC_REFLECTION)))
            {
                if (squad)
                    squad->TryClaimInterrupt(h->GetObjectGuid(), 0, bot->GetObjectGuid(), InterruptPriority::HighDamage, 2000u);
                return true;
            }
        }
    }
    for (Creature* e : elites)
    {
        if (IsMcActCasting(e, MC_SPELL_ELITE_FB_1) || IsMcActCasting(e, MC_SPELL_ELITE_FB_2))
        {
            if (squad && squad->IsInterruptAlreadyClaimed(e->GetObjectGuid(), 0, bot->GetObjectGuid()))
                continue;
            if (TryMcInterruptTarget(ai, bot, e, e->HasAura(MC_SPELL_MAGIC_REFLECTION)))
            {
                if (squad)
                    squad->TryClaimInterrupt(e->GetObjectGuid(), 0, bot->GetObjectGuid(), InterruptPriority::HighDamage, 2000u);
                return true;
            }
        }
    }

    if (ai->IsTank(bot) || ai->IsHeal(bot))
        return false;

    Creature* bestTarget = nullptr;
    for (Creature* h : healers)
    {
        if (!sServerFacade.IsHostileTo(bot, h) || h->IsPolymorphed() || (squad && squad->IsMobCcClaimed(h->GetObjectGuid())))
            continue;
        if (!bestTarget || h->GetHealth() < bestTarget->GetHealth())
            bestTarget = h;
    }
    if (!bestTarget)
    {
        for (Creature* e : elites)
        {
            if (!sServerFacade.IsHostileTo(bot, e))
                continue;
            if (!bestTarget || e->GetHealth() < bestTarget->GetHealth())
                bestTarget = e;
        }
    }
    if (!bestTarget)
    {
        for (Creature* h : healers)
        {
            if (!sServerFacade.IsHostileTo(bot, h))
                continue;
            bestTarget = h;
            break;
        }
    }

    if (bestTarget && AI_VALUE(ObjectGuid, "current target") != bestTarget->GetObjectGuid())
    {
        SwitchCombatTarget(ai, bot, bestTarget);
        return true;
    }
    return false;
}

bool MajordomoTankControlAction::Execute(Event& /*event*/)
{
    std::vector<Creature*> majordomos = FindAliveMcCreaturesActSorted(bot, MC_NPC_MAJORDOMO, 85.0f);
    Creature* majordomo = (!majordomos.empty() && sServerFacade.IsHostileTo(bot, majordomos.front()) &&
                           !majordomos.front()->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PLAYER))
        ? majordomos.front() : nullptr;

    if (IsPrimaryMcTank(ai, bot) && majordomo && majordomo->GetVictim() != bot)
    {
        SwitchCombatTarget(ai, bot, majordomo);
        if (TryTankTauntTarget(ai, bot, majordomo))
            return true;
        if (!majordomo->CanReachWithMeleeAttack(bot) && ai->CanMove())
            return MoveNear(majordomo, 3.0f);
        return true;
    }

    for (Creature* e : FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER_ELITE, 85.0f))
    {
        if (!sServerFacade.IsHostileTo(bot, e))
            continue;
        Unit* v = e->GetVictim();
        if (!v || !v->IsPlayer() || !PlayerbotAI::IsTank(static_cast<Player*>(v)))
        {
            SwitchCombatTarget(ai, bot, e);
            return TryTankTauntTarget(ai, bot, e) || true;
        }
    }
    for (Creature* h : FindAliveMcCreaturesActSorted(bot, MC_NPC_FLAMEWAKER_HEALER, 85.0f))
    {
        if (!sServerFacade.IsHostileTo(bot, h) || h->IsPolymorphed())
            continue;
        Unit* v = h->GetVictim();
        if (v && v->IsPlayer() && PlayerbotAI::IsHeal(static_cast<Player*>(v)))
        {
            SwitchCombatTarget(ai, bot, h);
            return TryTankTauntTarget(ai, bot, h) || true;
        }
    }
    return false;
}
