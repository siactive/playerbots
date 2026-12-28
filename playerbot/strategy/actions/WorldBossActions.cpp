#include "playerbot/playerbot.h"
#include "WorldBossActions.h"
#include "playerbot/strategy/generic/WorldBossStrategies.h"
#include "playerbot/strategy/values/HazardsValue.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/ServerFacade.h"

#include <algorithm>
#include <cmath>

using namespace ai;

namespace
{
    void FaceUnitImmediately(Player* bot, Unit* target)
    {
        if (!bot || !target || target == bot)
            return;

        if (!sServerFacade.IsInFront(bot, target, sPlayerbotAIConfig.sightDistance, CAST_ANGLE_IN_FRONT))
            sServerFacade.SetFacingTo(bot, target);
    }

    void SwitchWorldBossTarget(PlayerbotAI* ai, Player* bot, Unit* target)
    {
        if (!ai || !bot || !target)
            return;

        ObjectGuid const guid = target->GetObjectGuid();
        if (ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get() != guid)
        {
            bot->SetSelectionGuid(guid);
            ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Set(guid);
            ai->GetAiObjectContext()->GetValue<ObjectGuid>("attack target")->Set(guid);
        }
    }

    bool IsPointNearWorldBossHazards(WorldPosition const& point, std::list<HazardPosition> const& hazards)
    {
        for (HazardPosition const& hazard : hazards)
        {
            if (point.distance(hazard.first) < hazard.second)
                return true;
        }
        return false;
    }

    bool TryWorldBossTankTaunt(PlayerbotAI* ai, Player* bot, Unit* boss)
    {
        if (!ai || !bot || !boss || boss->GetVictim() == bot)
            return false;

        FaceUnitImmediately(bot, boss);

        switch (bot->getClass())
        {
            case CLASS_WARRIOR:
            {
                if (bot->GetShapeshiftForm() != FORM_DEFENSIVESTANCE &&
                    bot->HasSpell(WorldBoss::SPELL_DEFENSIVE_STANCE) &&
                    ai->CanCastSpell(WorldBoss::SPELL_DEFENSIVE_STANCE, bot, 0))
                {
                    ai->CastSpell(WorldBoss::SPELL_DEFENSIVE_STANCE, bot);
                }

                if (ai->CanCastSpell(WorldBoss::SPELL_TAUNT, boss, 0))
                    return ai->CastSpell(WorldBoss::SPELL_TAUNT, boss);
                if (ai->CanCastSpell(WorldBoss::SPELL_MOCKING_BLOW, boss, 0))
                    return ai->CastSpell(WorldBoss::SPELL_MOCKING_BLOW, boss);
                if (ai->CanCastSpell(WorldBoss::SPELL_CHALLENGING_SHOUT, bot, 0) && bot->IsWithinDistInMap(boss, 10.0f))
                    return ai->CastSpell(WorldBoss::SPELL_CHALLENGING_SHOUT, bot);
                break;
            }
            case CLASS_DRUID:
            {
                if (bot->GetShapeshiftForm() != FORM_DIREBEAR && bot->GetShapeshiftForm() != FORM_BEAR)
                {
                    if (bot->HasSpell(WorldBoss::SPELL_DIRE_BEAR_FORM))
                        ai->CastSpell(WorldBoss::SPELL_DIRE_BEAR_FORM, bot);
                    else if (bot->HasSpell(WorldBoss::SPELL_BEAR_FORM))
                        ai->CastSpell(WorldBoss::SPELL_BEAR_FORM, bot);
                }

                if (ai->CanCastSpell(WorldBoss::SPELL_GROWL, boss, 0))
                    return ai->CastSpell(WorldBoss::SPELL_GROWL, boss);
                if (ai->CanCastSpell(WorldBoss::SPELL_CHALLENGING_ROAR, bot, 0) && bot->IsWithinDistInMap(boss, 10.0f))
                    return ai->CastSpell(WorldBoss::SPELL_CHALLENGING_ROAR, bot);
                break;
            }
            case CLASS_PALADIN:
            {
                if (!bot->HasAura(WorldBoss::SPELL_RIGHTEOUS_FURY) &&
                    ai->CanCastSpell(WorldBoss::SPELL_RIGHTEOUS_FURY, bot, 0))
                {
                    ai->CastSpell(WorldBoss::SPELL_RIGHTEOUS_FURY, bot);
                }

                if (ai->CanCastSpell(WorldBoss::SPELL_JUDGEMENT, boss, 0))
                    return ai->CastSpell(WorldBoss::SPELL_JUDGEMENT, boss);
                if (ai->CanCastSpell(WorldBoss::SPELL_HAMMER_OF_JUSTICE, boss, 0))
                    return ai->CastSpell(WorldBoss::SPELL_HAMMER_OF_JUSTICE, boss);
                break;
            }
            default:
                break;
        }

        return false;
    }
}

bool KazzakMarkDecurseAction::isPossible()
{
    if (bot->getClass() == CLASS_MAGE)
        return bot->HasSpell(WorldBoss::SPELL_REMOVE_LESSER_CURSE) && bot->IsSpellReady(WorldBoss::SPELL_REMOVE_LESSER_CURSE);

    if (bot->getClass() == CLASS_DRUID)
        return bot->HasSpell(WorldBoss::SPELL_REMOVE_CURSE) && bot->IsSpellReady(WorldBoss::SPELL_REMOVE_CURSE);

    return false;
}

bool KazzakMarkDecurseAction::Execute(Event& event)
{
    uint32 decurseSpell = 0;
    if (bot->getClass() == CLASS_MAGE &&
        bot->HasSpell(WorldBoss::SPELL_REMOVE_LESSER_CURSE) &&
        bot->IsSpellReady(WorldBoss::SPELL_REMOVE_LESSER_CURSE))
    {
        decurseSpell = WorldBoss::SPELL_REMOVE_LESSER_CURSE;
    }
    else if (bot->getClass() == CLASS_DRUID &&
             bot->HasSpell(WorldBoss::SPELL_REMOVE_CURSE) &&
             bot->IsSpellReady(WorldBoss::SPELL_REMOVE_CURSE))
    {
        decurseSpell = WorldBoss::SPELL_REMOVE_CURSE;
    }

    if (!decurseSpell)
        return false;

    float const castRange = 30.0f;
    Player* bestTarget = nullptr;
    int bestScore = -1;

    auto considerCandidate = [&](Player* candidate)
    {
        if (!candidate || !candidate->IsInWorld() || candidate->IsBeingTeleported())
            return;
        if (candidate->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(candidate))
            return;
        if (!candidate->HasAura(WorldBoss::SPELL_MARK_OF_KAZZAK))
            return;
        if (!bot->IsWithinDistInMap(candidate, 45.0f))
            return;

        int score = 100;
        if (candidate->HasMana())
        {
            uint32 const maxMana = std::max<uint32>(1u, candidate->GetMaxPower(POWER_MANA));
            int const manaPct = static_cast<int>((candidate->GetPower(POWER_MANA) * 100u) / maxMana);
            score += 10000 - manaPct * 100;
            if (PlayerbotAI::IsHeal(candidate))
                score += 500;
        }

        if (bot->IsWithinDistInMap(candidate, castRange))
            score += 200;
        if (candidate == bot)
            score += 25;

        if (score > bestScore)
        {
            bestScore = score;
            bestTarget = candidate;
        }
    };

    considerCandidate(bot);
    if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
            considerCandidate(sObjectMgr.GetPlayer(slot.guid));
    }

    if (!bestTarget)
        return false;

    if (!bot->IsWithinDistInMap(bestTarget, castRange))
    {
        if (ai->CanMove())
            return MoveNear(bestTarget, castRange - 4.0f);
        return false;
    }

    FaceUnitImmediately(bot, bestTarget);
    if (ai->CanCastSpell(decurseSpell, bestTarget, 0))
    {
        uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
        if (ai->CastSpell(decurseSpell, bestTarget, nullptr, false, &spellDuration))
        {
            SetDuration(spellDuration);
            return true;
        }
    }

    return false;
}

bool KazzakTwistedReflectionDispelAction::isPossible()
{
    if (bot->getClass() == CLASS_PRIEST)
    {
        return (bot->HasSpell(WorldBoss::SPELL_DISPEL_MAGIC_R2) && bot->IsSpellReady(WorldBoss::SPELL_DISPEL_MAGIC_R2)) ||
               (bot->HasSpell(WorldBoss::SPELL_DISPEL_MAGIC_R1) && bot->IsSpellReady(WorldBoss::SPELL_DISPEL_MAGIC_R1));
    }

    if (bot->getClass() == CLASS_PALADIN)
        return bot->HasSpell(WorldBoss::SPELL_CLEANSE) && bot->IsSpellReady(WorldBoss::SPELL_CLEANSE);

    return false;
}

bool KazzakTwistedReflectionDispelAction::Execute(Event& event)
{
    uint32 dispelSpell = 0;
    float castRange = 30.0f;

    if (bot->getClass() == CLASS_PRIEST)
    {
        if (bot->HasSpell(WorldBoss::SPELL_DISPEL_MAGIC_R2) && bot->IsSpellReady(WorldBoss::SPELL_DISPEL_MAGIC_R2))
            dispelSpell = WorldBoss::SPELL_DISPEL_MAGIC_R2;
        else if (bot->HasSpell(WorldBoss::SPELL_DISPEL_MAGIC_R1) && bot->IsSpellReady(WorldBoss::SPELL_DISPEL_MAGIC_R1))
            dispelSpell = WorldBoss::SPELL_DISPEL_MAGIC_R1;
    }
    else if (bot->getClass() == CLASS_PALADIN &&
             bot->HasSpell(WorldBoss::SPELL_CLEANSE) &&
             bot->IsSpellReady(WorldBoss::SPELL_CLEANSE))
    {
        dispelSpell = WorldBoss::SPELL_CLEANSE;
        castRange = 40.0f;
    }

    if (!dispelSpell)
        return false;

    Player* bestTarget = nullptr;
    int bestScore = -1;

    auto considerCandidate = [&](Player* candidate)
    {
        if (!candidate || !candidate->IsInWorld() || candidate->IsBeingTeleported())
            return;
        if (candidate->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(candidate))
            return;
        if (!candidate->HasAura(WorldBoss::SPELL_TWISTED_REFLECTION))
            return;
        if (!bot->IsWithinDistInMap(candidate, 45.0f))
            return;

        int score = 10;
        if (PlayerbotAI::IsTank(candidate))
            score += 1000;
        else if (!ai->IsRanged(candidate))
            score += 200;

        if (bot->IsWithinDistInMap(candidate, castRange))
            score += 50;
        if (candidate == bot)
            score += 25;

        if (score > bestScore)
        {
            bestScore = score;
            bestTarget = candidate;
        }
    };

    considerCandidate(bot);
    if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
            considerCandidate(sObjectMgr.GetPlayer(slot.guid));
    }

    if (!bestTarget)
        return false;

    if (!bot->IsWithinDistInMap(bestTarget, castRange))
    {
        if (ai->CanMove())
            return MoveNear(bestTarget, castRange - 4.0f);
        return false;
    }

    FaceUnitImmediately(bot, bestTarget);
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

bool KazzakPetRecallAction::isPossible()
{
    Pet* pet = bot->GetPet();
    return pet && pet->IsInWorld() && sServerFacade.IsAlive(pet);
}

bool KazzakPetRecallAction::Execute(Event& event)
{
    Pet* pet = bot->GetPet();
    if (!pet || !pet->IsInWorld() || !sServerFacade.IsAlive(pet))
        return false;

    float const hpPct = pet->GetHealthPercent();
    if (hpPct >= 40.0f)
        return false;

    // Recall pet to passive follow immediately to avoid Capture Soul (21053)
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

    if (hpPct < 20.0f)
    {
        if (pet->getPetType() == HUNTER_PET)
        {
            if (bot->HasSpell(WorldBoss::SPELL_DISMISS_PET) &&
                bot->IsSpellReady(WorldBoss::SPELL_DISMISS_PET) &&
                ai->CanCastSpell(WorldBoss::SPELL_DISMISS_PET, bot, 0) &&
                ai->CastSpell(WorldBoss::SPELL_DISMISS_PET, bot))
            {
                SetDuration(sPlayerbotAIConfig.globalCoolDown);
                return true;
            }

            pet->Unsummon(PET_SAVE_NOT_IN_SLOT, bot);
        }
        else
        {
            pet->Unsummon(PET_SAVE_AS_DELETED, bot);
        }

        SetDuration(sPlayerbotAIConfig.globalCoolDown);
        return true;
    }

    SetDuration(500);
    return true;
}

bool AzuregosReflectShootAction::isPossible()
{
    if (WorldBoss::IsCastingHarmfulMagicSpell(bot))
        return true;

    if (!WorldBoss::IsEquippedWand(bot))
        return false;

    return CastShootAction::isPossible();
}

bool AzuregosReflectShootAction::Execute(Event& event)
{
    bool interrupted = false;
    if (WorldBoss::IsCastingHarmfulMagicSpell(bot))
    {
        bot->InterruptNonMeleeSpells(false);
        interrupted = true;
    }

    if (WorldBoss::IsEquippedWand(bot) && CastShootAction::isPossible())
    {
        if (CastShootAction::Execute(event))
            return true;
    }

    if (interrupted)
    {
        SetDuration(sPlayerbotAIConfig.globalCoolDown);
        return true;
    }

    return false;
}

bool AzuregosTankReengageAction::isPossible()
{
    return ai->IsTank(bot);
}

bool AzuregosTankReengageAction::Execute(Event& event)
{
    Creature* boss = WorldBoss::FindWorldBossInCombat(ai, WorldBoss::NPC_AZUREGOS, 90.0f);
    if (!boss)
        return false;

    SwitchWorldBossTarget(ai, bot, boss);
    FaceUnitImmediately(bot, boss);

    bool acted = false;
    if (!boss->CanReachWithMeleeAttack(bot) || bot->GetDistance(boss) > 10.0f)
    {
        float const dist2d = sServerFacade.GetDistance2d(bot, boss);
        if (dist2d >= 8.0f && dist2d <= 25.0f)
        {
            if (bot->getClass() == CLASS_WARRIOR)
            {
                if (!bot->IsInCombat() && ai->CanCastSpell(WorldBoss::SPELL_CHARGE, boss, 0))
                {
                    acted = ai->CastSpell(WorldBoss::SPELL_CHARGE, boss);
                }
                else if (bot->HasSpell(WorldBoss::SPELL_INTERCEPT) && bot->IsSpellReady(WorldBoss::SPELL_INTERCEPT))
                {
                    if (bot->GetShapeshiftForm() != FORM_BERSERKERSTANCE &&
                        bot->HasSpell(WorldBoss::SPELL_BERSERKER_STANCE) &&
                        ai->CanCastSpell(WorldBoss::SPELL_BERSERKER_STANCE, bot, 0))
                    {
                        ai->CastSpell(WorldBoss::SPELL_BERSERKER_STANCE, bot);
                    }

                    if (ai->CanCastSpell(WorldBoss::SPELL_INTERCEPT, boss, 0))
                        acted = ai->CastSpell(WorldBoss::SPELL_INTERCEPT, boss);
                }
            }
            else if (bot->getClass() == CLASS_DRUID)
            {
                if (bot->GetShapeshiftForm() != FORM_DIREBEAR && bot->GetShapeshiftForm() != FORM_BEAR)
                {
                    if (bot->HasSpell(WorldBoss::SPELL_DIRE_BEAR_FORM))
                        ai->CastSpell(WorldBoss::SPELL_DIRE_BEAR_FORM, bot);
                    else if (bot->HasSpell(WorldBoss::SPELL_BEAR_FORM))
                        ai->CastSpell(WorldBoss::SPELL_BEAR_FORM, bot);
                }

                if (ai->CanCastSpell(WorldBoss::SPELL_FERAL_CHARGE, boss, 0))
                    acted = ai->CastSpell(WorldBoss::SPELL_FERAL_CHARGE, boss);
            }
        }

        if (!acted && ai->CanMove())
        {
            WorldPosition const botPos(bot);
            WorldPosition const bossPos(boss);
            float const baseAngle = bossPos.getAngleTo(botPos);
            float const reachDist = std::max(3.5f, boss->GetCombinedCombatReach(bot, true) - 2.0f);
            static constexpr float kAngleOffsets[] = { 0.0f, 0.35f, -0.35f, 0.7f, -0.7f };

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
                        acted = true;
                        break;
                    }
                }
            }

            if (!acted)
                acted = MoveNear(boss, std::max(2.5f, boss->GetCombatReach() + 1.0f));
        }
    }

    Unit* victim = boss->GetVictim();
    bool victimTankHolding = false;
    if (victim && victim->IsPlayer())
    {
        Player* victimPlayer = static_cast<Player*>(victim);
        victimTankHolding = sServerFacade.IsAlive(victimPlayer) &&
                            PlayerbotAI::IsTank(victimPlayer) &&
                            boss->CanReachWithMeleeAttack(victimPlayer);
    }

    if (victim != bot && (WorldBoss::IsPrimaryWorldBossTank(ai, bot) || !victimTankHolding))
    {
        if (TryWorldBossTankTaunt(ai, bot, boss))
            acted = true;
    }

    if (bot->Attack(boss, true))
        acted = true;

    if (acted)
        SetDuration(std::min<uint32>(GetDuration(), sPlayerbotAIConfig.globalCoolDown));

    return acted;
}

bool EmeraldDragonFlankAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool EmeraldDragonFlankAction::Execute(Event& event)
{
    Creature* boss = WorldBoss::FindEmeraldDragonInCombat(ai, 60.0f);
    if (!boss)
        return false;

    bool const isMeleeDps = !ai->IsRanged(bot) && !ai->IsHeal(bot);
    float const flankDist = isMeleeDps
        ? std::clamp(boss->GetCombatReach() + bot->GetCombatReach() + 1.5f, 7.0f, 14.0f)
        : 25.0f;

    WorldPosition const botPos(bot);
    WorldPosition const bossPos(boss);
    float const bossOrient = boss->GetOrientation();
    float const botAngle = bossPos.getAngleTo(botPos);
    float const leftDiff = WorldBoss::GetAngleDiff(botAngle, bossOrient + M_PI_F * 0.5f);
    float const rightDiff = WorldBoss::GetAngleDiff(botAngle, bossOrient - M_PI_F * 0.5f);
    float const primarySide = (leftDiff <= rightDiff) ? 1.0f : -1.0f;
    float const sides[2] = { primarySide, -primarySide };
    float const angleOffsets[3] = { 0.0f, 0.25f, -0.25f };

    std::list<HazardPosition> const& hazards = AI_VALUE(std::list<HazardPosition>, "hazards");

    for (float side : sides)
    {
        for (float offset : angleOffsets)
        {
            float const angle = bossOrient + side * (M_PI_F * 0.5f + offset);
            WorldPosition candPos = bossPos + WorldPosition(0, flankDist * std::cos(angle), flankDist * std::sin(angle), 1.0f);
            candPos.setZ(candPos.getHeight());

            if (WorldBoss::IsInEmeraldDragonTailCone(boss, candPos.getX(), candPos.getY()) ||
                WorldBoss::IsInEmeraldDragonBreathCone(boss, candPos.getX(), candPos.getY()) ||
                IsPointNearWorldBossHazards(candPos, hazards))
            {
                continue;
            }

            if (!bot->IsWithinLOS(candPos.getX(), candPos.getY(), candPos.getZ() + bot->GetCollisionHeight()) ||
                !botPos.canPathTo(candPos, bot))
            {
                continue;
            }

            if (MoveTo(bot->GetMapId(), candPos.getX(), candPos.getY(), candPos.getZ(), false, IsReaction(), false, true))
            {
                if (!IsReaction())
                    SetDuration(std::min<uint32>(GetDuration(), 1200u));
                return true;
            }
        }
    }

    return false;
}
