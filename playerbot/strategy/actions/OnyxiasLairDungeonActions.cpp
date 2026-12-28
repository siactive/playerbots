#include "playerbot/playerbot.h"
#include "OnyxiasLairDungeonActions.h"
#include "playerbot/strategy/generic/OnyxiasLairDungeonStrategies.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace ai;

namespace
{
    float ResolveCavernZ(Player* bot, float x, float y, float refZ)
    {
        float z = refZ;
        if (bot)
            bot->UpdateGroundPositionZ(x, y, z);

        if (!std::isfinite(z) || std::fabs(z - refZ) > 15.0f)
            return refZ;

        return z;
    }
}

bool OnyxiaPhase1TankPositionAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool OnyxiaPhase1TankPositionAction::Execute(Event& event)
{
    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss || OnyxiasLair::IsOnyxiaAirborne(boss))
        return false;

    ObjectGuid const bossGuid = boss->GetObjectGuid();
    bot->SetSelectionGuid(bossGuid);
    SET_AI_VALUE(ObjectGuid, "current target", bossGuid);

    float const desiredX = std::clamp(std::max(OnyxiasLair::TANK_NORTH_TARGET_X, boss->GetPositionX() + 6.0f), 8.0f, 18.0f);
    float const desiredY = std::clamp(boss->GetPositionY(), -226.0f, -206.0f);
    float const desiredZ = ResolveCavernZ(bot, desiredX, desiredY, boss->GetPositionZ());

    if (sServerFacade.GetDistance2d(bot, desiredX, desiredY) <= 2.5f)
    {
        sServerFacade.SetFacingTo(bot, boss);
        return false;
    }

    if (MoveTo(bot->GetMapId(), desiredX, desiredY, desiredZ, false, false, false, true))
    {
        SetDuration(std::min<uint32>(GetDuration(), 1000u));
        return true;
    }

    return false;
}

bool OnyxiaFlankPositionAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool OnyxiaFlankPositionAction::Execute(Event& event)
{
    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss || OnyxiasLair::IsOnyxiaAirborne(boss))
        return false;

    bool const meleeOrOffTank = (!ai->IsRanged(bot) && !ai->IsHeal(bot)) || ai->IsTank(bot);
    float const flankDist = meleeOrOffTank
        ? std::clamp(boss->GetCombatReach() + bot->GetCombatReach() + 1.0f, 7.0f, 14.0f)
        : 24.0f;

    float const bossOrient = boss->GetOrientation();
    float const primarySide = (bot->GetGUIDLow() & 1) ? 1.0f : -1.0f;
    float const sides[2] = { primarySide, -primarySide };
    float const angleOffsets[3] = { 0.0f, 0.25f, -0.25f };

    WorldPosition const botPos(bot);
    for (float side : sides)
    {
        for (float offset : angleOffsets)
        {
            float const angle = bossOrient + side * (M_PI_F * 0.5f + offset);
            float candX = std::clamp(boss->GetPositionX() + std::cos(angle) * flankDist, OnyxiasLair::SAFE_MIN_X, OnyxiasLair::SAFE_MAX_X);
            float candY = std::clamp(boss->GetPositionY() + std::sin(angle) * flankDist, OnyxiasLair::SAFE_MIN_Y, OnyxiasLair::SAFE_MAX_Y);
            float const candZ = ResolveCavernZ(bot, candX, candY, boss->GetPositionZ());

            if (OnyxiasLair::IsInHeatedGroundTunnel(candX) ||
                OnyxiasLair::IsNearWhelpPit(bot, candX, candY) ||
                OnyxiasLair::IsInOnyxiaFrontCone(boss, candX, candY) ||
                OnyxiasLair::IsInOnyxiaRearCone(boss, candX, candY))
            {
                continue;
            }

            WorldPosition candPos(bot->GetMapId(), candX, candY, candZ);
            if (!botPos.canPathTo(candPos, bot))
                continue;

            if (MoveTo(bot->GetMapId(), candX, candY, candZ, false, false, false, true))
            {
                SetDuration(std::min<uint32>(GetDuration(), 1200u));
                return true;
            }
        }
    }

    float const fallbackX = std::clamp(boss->GetPositionX() - 12.0f, OnyxiasLair::SAFE_MIN_X, 0.0f);
    float const fallbackY = (bot->GetGUIDLow() & 1) ? -235.0f : -198.0f;
    float const fallbackZ = ResolveCavernZ(bot, fallbackX, fallbackY, boss->GetPositionZ());
    if (MoveTo(bot->GetMapId(), fallbackX, fallbackY, fallbackZ, false, false, false, true))
    {
        SetDuration(std::min<uint32>(GetDuration(), 1200u));
        return true;
    }

    return false;
}

bool OnyxiaWhelpFocusAction::Execute(Event& event)
{
    float const scanRange = std::min(60.0f, sPlayerbotAIConfig.sightDistance);
    std::list<Unit*> creatures;
    MaNGOS::AllCreaturesOfEntryInRangeCheck check(bot, OnyxiasLair::NPC_ONYXIA_WHELP, scanRange);
    MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(creatures, check);
    Cell::VisitAllObjects(bot, searcher, scanRange, false);

    Creature* bestWhelp = nullptr;
    bool const isTank = ai->IsTank(bot);
    float bestScore = -1.0f;

    for (Unit* unit : creatures)
    {
        if (!unit || !unit->IsInWorld() || !sServerFacade.IsAlive(unit))
            continue;

        Creature* whelp = static_cast<Creature*>(unit);
        float const dist = sServerFacade.GetDistance2d(bot, whelp);
        float score = 100.0f - dist;

        if (isTank)
        {
            Unit* victim = whelp->GetVictim();
            bool const tankHasIt = victim && victim->IsPlayer() && PlayerbotAI::IsTank(static_cast<Player*>(victim));
            if (!tankHasIt)
                score += 200.0f;
        }
        else
        {
            score += (100.0f - whelp->GetHealthPercent());
        }

        if (!bestWhelp || score > bestScore)
        {
            bestScore = score;
            bestWhelp = whelp;
        }
    }

    if (!bestWhelp)
        return false;

    Player* requester = event.getOwner() ? event.getOwner() : GetMaster();
    bool attacked = Attack(requester, bestWhelp);

    if (isTank && bestWhelp->GetVictim() != bot && bot->IsWithinDistInMap(bestWhelp, 10.0f))
    {
        if (bot->getClass() == CLASS_WARRIOR && bot->HasSpell(355) && bot->IsSpellReady(355))
            ai->CastSpell(355, bestWhelp);
        else if (bot->getClass() == CLASS_DRUID && bot->HasSpell(6795) && bot->IsSpellReady(6795))
            ai->CastSpell(6795, bestWhelp);
    }

    return attacked;
}

bool OnyxiaFireballSpreadAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool OnyxiaFireballSpreadAction::Execute(Event& event)
{
    std::vector<WorldPosition> neighborPositions;
    if (Group const* group = bot->GetGroup())
    {
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
                continue;

            if (member->GetMapId() != bot->GetMapId() || member->GetInstanceId() != bot->GetInstanceId())
                continue;

            if (!sServerFacade.IsAlive(member))
                continue;

            if (sServerFacade.GetDistance2d(bot, member) <= 60.0f)
                neighborPositions.emplace_back(member);
        }
    }

    auto calcMinDist = [&neighborPositions](float px, float py) -> float
    {
        float minDist = 999.0f;
        for (WorldPosition const& pos : neighborPositions)
        {
            float const d = std::hypot(px - pos.getX(), py - pos.getY());
            if (d < minDist)
                minDist = d;
        }
        return minDist;
    };

    float const curX = bot->GetPositionX();
    float const curY = bot->GetPositionY();
    bool const curUnsafe = OnyxiasLair::IsInHeatedGroundTunnel(curX) || OnyxiasLair::IsNearWhelpPit(bot, curX, curY);
    float const curMinDist = curUnsafe ? 0.0f : calcMinDist(curX, curY);

    WorldPosition const botPos(bot);
    float const baseAngle = float((bot->GetGUIDLow() * 37) % 360) * (M_PI_F / 180.0f);
    float const radii[3] = { 12.0f, 18.0f, 24.0f };

    float bestX = curX;
    float bestY = curY;
    float bestZ = bot->GetPositionZ();
    float bestMinDist = curMinDist;
    bool found = false;

    for (float radius : radii)
    {
        for (uint32 i = 0; i < 12; ++i)
        {
            float const angle = baseAngle + float(i) * (2.0f * M_PI_F / 12.0f);
            float const originX = curUnsafe ? OnyxiasLair::CENTER_X : curX;
            float const originY = curUnsafe ? OnyxiasLair::CENTER_Y : curY;

            float const candX = std::clamp(originX + std::cos(angle) * radius, OnyxiasLair::SAFE_MIN_X, 10.0f);
            float const candY = std::clamp(originY + std::sin(angle) * radius, -239.0f, -193.0f);
            if (OnyxiasLair::IsInHeatedGroundTunnel(candX) || OnyxiasLair::IsNearWhelpPit(bot, candX, candY))
                continue;

            float const minDist = calcMinDist(candX, candY);
            if (minDist <= bestMinDist + (curUnsafe ? 0.0f : 1.5f))
                continue;

            float const candZ = ResolveCavernZ(bot, candX, candY, OnyxiasLair::CENTER_Z);
            WorldPosition candPos(bot->GetMapId(), candX, candY, candZ);
            if (!botPos.canPathTo(candPos, bot))
                continue;

            bestX = candX;
            bestY = candY;
            bestZ = candZ;
            bestMinDist = minDist;
            found = true;

            if (bestMinDist >= 12.0f)
                break;
        }

        if (found && bestMinDist >= 12.0f)
            break;
    }

    if (!found)
        return false;

    if (MoveTo(bot->GetMapId(), bestX, bestY, bestZ, false, false, false, true))
    {
        SetDuration(std::min<uint32>(GetDuration(), 1200u));
        return true;
    }

    return false;
}

bool OnyxiaDodgeDeepBreathAction::isPossible()
{
    return MovementAction::isPossible() && ai->CanMove();
}

bool OnyxiaDodgeDeepBreathAction::Execute(Event& event)
{
    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss)
        return false;

    float ax = 0.0f, ay = 0.0f, bx = OnyxiasLair::CENTER_X, by = OnyxiasLair::CENTER_Y;
    OnyxiasLair::GetBreathLinePoints(ai, boss, ax, ay, bx, by);

    float dx = bx - ax;
    float dy = by - ay;
    float len = std::hypot(dx, dy);
    if (len < 3.0f)
    {
        dx = std::cos(boss->GetOrientation());
        dy = std::sin(boss->GetOrientation());
        len = 1.0f;
    }

    float const ux = dx / len;
    float const uy = dy / len;
    float const px = -uy;
    float const py = ux;

    float const botX = bot->GetPositionX();
    float const botY = bot->GetPositionY();
    float const proj = (botX - ax) * ux + (botY - ay) * uy;
    float const baseX = ax + ux * proj;
    float const baseY = ay + uy * proj;

    float const signedPerp = (botX - ax) * px + (botY - ay) * py;
    float const preferredSign = (signedPerp >= 0.0f) ? 1.0f : -1.0f;
    float const signs[2] = { preferredSign, -preferredSign };
    float const offsets[3] = { 28.0f, 24.0f, 22.0f };

    WorldPosition const botPos(bot);
    float bestX = 0.0f, bestY = 0.0f, bestZ = OnyxiasLair::CENTER_Z;
    float bestPerpDist = -1.0f;
    bool found = false;

    for (float sign : signs)
    {
        for (float dist : offsets)
        {
            float const candX = std::clamp(baseX + sign * px * dist, OnyxiasLair::SAFE_MIN_X, OnyxiasLair::SAFE_MAX_X);
            float const candY = std::clamp(baseY + sign * py * dist, OnyxiasLair::SAFE_MIN_Y, OnyxiasLair::SAFE_MAX_Y);
            if (OnyxiasLair::IsInHeatedGroundTunnel(candX) || OnyxiasLair::IsNearWhelpPit(bot, candX, candY))
                continue;

            float const candPerp = OnyxiasLair::GetPerpendicularDistToLine(candX, candY, ax, ay, bx, by, boss->GetOrientation());
            if (candPerp <= bestPerpDist)
                continue;

            float const candZ = ResolveCavernZ(bot, candX, candY, OnyxiasLair::CENTER_Z);
            WorldPosition candPos(bot->GetMapId(), candX, candY, candZ);
            if (!botPos.canPathTo(candPos, bot))
                continue;

            bestX = candX;
            bestY = candY;
            bestZ = candZ;
            bestPerpDist = candPerp;
            found = true;

            if (bestPerpDist >= 24.0f)
                break;
        }

        if (found && bestPerpDist >= 24.0f)
            break;
    }

    if (!found)
    {
        bestX = std::clamp(botX < OnyxiasLair::SAFE_MIN_X ? -55.0f : botX, OnyxiasLair::SAFE_MIN_X, OnyxiasLair::SAFE_MAX_X);
        bestY = (signedPerp >= 0.0f) ? -194.0f : -238.0f;
        bestZ = ResolveCavernZ(bot, bestX, bestY, OnyxiasLair::CENTER_Z);
    }

    if (MoveTo(bot->GetMapId(), bestX, bestY, bestZ, false, IsReaction(), false, true))
    {
        if (!IsReaction())
            SetDuration(std::min<uint32>(GetDuration(), 1500u));
        return true;
    }

    return false;
}

bool OnyxiaFearCounterAction::Execute(Event& event)
{
    if (bot->getClass() == CLASS_WARRIOR &&
        bot->HasSpell(OnyxiasLair::SPELL_BERSERKER_RAGE) &&
        bot->IsSpellReady(OnyxiasLair::SPELL_BERSERKER_RAGE) &&
        !bot->HasAura(OnyxiasLair::SPELL_BERSERKER_RAGE))
    {
        if (bot->GetShapeshiftForm() != FORM_BERSERKERSTANCE && bot->HasSpell(2458))
            ai->CastSpell(2458, bot);

        if (ai->CastSpell(OnyxiasLair::SPELL_BERSERKER_RAGE, bot))
        {
            SetDuration(sPlayerbotAIConfig.globalCoolDown);
            return true;
        }
    }

    if (bot->getClass() == CLASS_PRIEST &&
        bot->HasSpell(OnyxiasLair::SPELL_FEAR_WARD) &&
        bot->IsSpellReady(OnyxiasLair::SPELL_FEAR_WARD))
    {
        Player* target = nullptr;
        if (Group const* group = bot->GetGroup())
        {
            ObjectGuid const mtGuid = group->GetMainTankGuid();
            if (mtGuid)
            {
                if (Player* mt = sObjectMgr.GetPlayer(mtGuid))
                {
                    if (mt->IsInWorld() && !mt->IsBeingTeleported() &&
                        mt->GetMapId() == bot->GetMapId() && mt->GetInstanceId() == bot->GetInstanceId() &&
                        sServerFacade.IsAlive(mt) && bot->IsWithinDistInMap(mt, 30.0f) &&
                        !mt->HasAura(OnyxiasLair::SPELL_FEAR_WARD))
                    {
                        target = mt;
                    }
                }
            }

            if (!target)
            {
                for (Group::MemberSlot const& slot : group->GetMemberSlots())
                {
                    Player* member = sObjectMgr.GetPlayer(slot.guid);
                    if (!member || !member->IsInWorld() || member->IsBeingTeleported())
                        continue;

                    if (member->GetMapId() != bot->GetMapId() || member->GetInstanceId() != bot->GetInstanceId())
                        continue;

                    if (!sServerFacade.IsAlive(member) || !PlayerbotAI::IsTank(member))
                        continue;

                    if (bot->IsWithinDistInMap(member, 30.0f) && !member->HasAura(OnyxiasLair::SPELL_FEAR_WARD))
                    {
                        target = member;
                        break;
                    }
                }
            }
        }

        if (!target && !bot->HasAura(OnyxiasLair::SPELL_FEAR_WARD))
            target = bot;

        if (target && ai->CastSpell(OnyxiasLair::SPELL_FEAR_WARD, target))
        {
            SetDuration(sPlayerbotAIConfig.globalCoolDown);
            return true;
        }
    }

    if (bot->getClass() == CLASS_SHAMAN &&
        bot->HasSpell(OnyxiasLair::SPELL_TREMOR_TOTEM) &&
        bot->IsSpellReady(OnyxiasLair::SPELL_TREMOR_TOTEM))
    {
        if (ai->CastSpell(OnyxiasLair::SPELL_TREMOR_TOTEM, bot))
        {
            SetDuration(sPlayerbotAIConfig.globalCoolDown);
            return true;
        }
    }

    return false;
}

bool OnyxiaPhase3TauntAction::Execute(Event& event)
{
    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss || OnyxiasLair::IsOnyxiaAirborne(boss))
        return false;

    ObjectGuid const bossGuid = boss->GetObjectGuid();
    bool const startingAttack = (AI_VALUE(ObjectGuid, "current target") != bossGuid) || (bot->GetVictim() != boss);
    bot->SetSelectionGuid(bossGuid);
    SET_AI_VALUE(ObjectGuid, "current target", bossGuid);
    sServerFacade.SetFacingTo(bot, boss);

    bool acted = false;
    bool const inMelee = bot->CanReachWithMeleeAttack(boss);

    if (bot->getClass() == CLASS_WARRIOR)
    {
        if (!inMelee)
        {
            if (bot->HasSpell(20252) && bot->IsSpellReady(20252) &&
                bot->GetShapeshiftForm() == FORM_BERSERKERSTANCE &&
                sServerFacade.GetDistance2d(bot, boss) >= 8.0f && sServerFacade.GetDistance2d(bot, boss) <= 25.0f)
            {
                acted = ai->CastSpell(20252, boss);
            }
            if (!acted && ai->CanMove())
                acted = MoveNear(boss, boss->GetCombatReach() + 1.0f);
        }

        if (bot->GetShapeshiftForm() != FORM_DEFENSIVESTANCE && bot->HasSpell(71) && bot->IsSpellReady(71))
            acted = ai->CastSpell(71, bot) || acted;

        if (bot->HasSpell(355) && bot->IsSpellReady(355) && ai->CanCastSpell(355, boss, 0))
            acted = ai->CastSpell(355, boss) || acted;
        else if (bot->HasSpell(1161) && bot->IsSpellReady(1161) && bot->IsWithinDistInMap(boss, 12.0f))
            acted = ai->CastSpell(1161, boss) || acted;
        else if (bot->HasSpell(694) && bot->IsSpellReady(694) && ai->CanCastSpell(694, boss, 0))
            acted = ai->CastSpell(694, boss) || acted;
    }
    else if (bot->getClass() == CLASS_DRUID)
    {
        if (bot->GetShapeshiftForm() != FORM_DIREBEAR && bot->GetShapeshiftForm() != FORM_BEAR)
        {
            if (bot->HasSpell(9634) && bot->IsSpellReady(9634))
                acted = ai->CastSpell(9634, bot) || acted;
            else if (bot->HasSpell(5487) && bot->IsSpellReady(5487))
                acted = ai->CastSpell(5487, bot) || acted;
        }

        if (!inMelee)
        {
            if (bot->HasSpell(16979) && bot->IsSpellReady(16979) &&
                sServerFacade.GetDistance2d(bot, boss) >= 8.0f && sServerFacade.GetDistance2d(bot, boss) <= 25.0f)
            {
                acted = ai->CastSpell(16979, boss);
            }
            if (!acted && ai->CanMove())
                acted = MoveNear(boss, boss->GetCombatReach() + 1.0f);
        }

        if (bot->HasSpell(6795) && bot->IsSpellReady(6795) && ai->CanCastSpell(6795, boss, 0))
            acted = ai->CastSpell(6795, boss) || acted;
        else if (bot->HasSpell(5209) && bot->IsSpellReady(5209) && bot->IsWithinDistInMap(boss, 12.0f))
            acted = ai->CastSpell(5209, boss) || acted;
    }
    else if (bot->getClass() == CLASS_PALADIN)
    {
        if (!bot->HasAura(25780) && bot->HasSpell(25780) && bot->IsSpellReady(25780))
            acted = ai->CastSpell(25780, bot) || acted;

        if (!inMelee && ai->CanMove())
            acted = MoveNear(boss, boss->GetCombatReach() + 1.0f);

        if (bot->HasSpell(20271) && bot->IsSpellReady(20271) && ai->CanCastSpell(20271, boss, 0))
            acted = ai->CastSpell(20271, boss) || acted;
        else if (bot->HasSpell(853) && bot->IsSpellReady(853) && ai->CanCastSpell(853, boss, 0))
            acted = ai->CastSpell(853, boss) || acted;
        else if (bot->HasSpell(20925) && bot->IsSpellReady(20925) && !bot->HasAura(20925))
            acted = ai->CastSpell(20925, bot) || acted;
        else if (bot->HasSpell(26573) && bot->IsSpellReady(26573) && inMelee)
            acted = ai->CastSpell(26573, bot) || acted;
    }

    if (startingAttack && bot->Attack(boss, true))
        acted = true;

    if (acted)
        SetDuration(std::min<uint32>(GetDuration(), sPlayerbotAIConfig.globalCoolDown));

    return acted;
}
