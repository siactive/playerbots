#include "playerbot/playerbot.h"
#include "MoltenCoreDungeonActions.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/values/PositionValue.h"
#include "playerbot/strategy/values/HazardsValue.h"
#include "Entities/GossipDef.h"
#include "Maps/BotSenseState.h"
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
        MC_NPC_MAGMADAR          = 11982,
        MC_NPC_GEDDON            = 12056,
        MC_NPC_MAJORDOMO         = 12018,
        MC_NPC_RAGNAROS          = 11502,
        MC_NPC_SON_OF_FLAME      = 12143,
        MC_NPC_FLAME_OF_RAGNAROS = 13148,
    };

    enum McSpellIds : uint32
    {
        MC_SPELL_TRANQUILIZING_SHOT = 19801,
        MC_SPELL_MAGMADAR_FRENZY    = 19451,
        MC_SPELL_FEAR_WARD          = 6346,
        MC_SPELL_TREMOR_TOTEM       = 8143,
        MC_SPELL_BERSERKER_RAGE     = 18499,
        MC_SPELL_BERSERKER_STANCE   = 2458,
        MC_SPELL_DEFENSIVE_STANCE   = 71,

        MC_SPELL_LIVING_BOMB        = 20475,
        MC_SPELL_IGNITE_MANA        = 19659,
        MC_SPELL_ARMAGEDDON         = 20478,
        MC_SPELL_DISPEL_MAGIC_R1    = 527,
        MC_SPELL_DISPEL_MAGIC_R2    = 988,
        MC_SPELL_CLEANSE            = 4987,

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
#ifdef MANGOSBOT_ZERO
        pSelect << optionIndex;
#else
        pSelect << bot->GetPlayerMenu()->GetGossipMenu().GetMenuId() << optionIndex;
#endif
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
