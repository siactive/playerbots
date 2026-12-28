#include "playerbot/playerbot.h"
#include "OnyxiasLairDungeonTriggers.h"
#include "playerbot/strategy/generic/OnyxiasLairDungeonStrategies.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/strategy/actions/MovementActions.h"

#include <algorithm>
#include <cmath>

using namespace ai;

bool OnyxiaPhase1TankPositionTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss || OnyxiasLair::IsOnyxiaAirborne(boss) || OnyxiasLair::IsOnyxiaPhase2(boss))
        return false;

    if (!OnyxiasLair::IsMainTankForOnyxia(ai, bot, boss))
        return false;

    if (OnyxiasLair::IsInHeatedGroundTunnel(bot->GetPositionX()) ||
        bot->GetPositionX() > 21.0f ||
        bot->GetPositionY() < -236.0f ||
        bot->GetPositionY() > -196.0f)
    {
        return true;
    }

    float const desiredX = std::clamp(std::max(OnyxiasLair::TANK_NORTH_TARGET_X, boss->GetPositionX() + 6.0f), 8.0f, 18.0f);
    float const desiredY = std::clamp(boss->GetPositionY(), -226.0f, -206.0f);
    if (sServerFacade.GetDistance2d(bot, desiredX, desiredY) <= 3.5f && bot->GetPositionX() > boss->GetPositionX())
        return false;

    if (boss->GetPositionX() >= OnyxiasLair::TANK_NORTH_MIN_X &&
        std::cos(boss->GetOrientation()) >= 0.35f &&
        bot->GetPositionX() > boss->GetPositionX() + 1.0f)
    {
        return false;
    }

    return true;
}

bool OnyxiaFlankPositionTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss || OnyxiasLair::IsOnyxiaAirborne(boss) || OnyxiasLair::IsOnyxiaPhase2(boss))
        return false;

    if (OnyxiasLair::IsMainTankForOnyxia(ai, bot, boss))
        return false;

    float const x = bot->GetPositionX();
    float const y = bot->GetPositionY();

    if (OnyxiasLair::IsInHeatedGroundTunnel(x) || OnyxiasLair::IsNearWhelpPit(bot, x, y))
        return true;

    if (OnyxiasLair::IsInOnyxiaFrontCone(boss, x, y) || OnyxiasLair::IsInOnyxiaRearCone(boss, x, y))
        return true;

    return false;
}

bool OnyxiaWhelpFocusTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    if (ai->IsHeal(bot))
        return false;

    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss)
        return false;

    bool const isOffTank = ai->IsTank(bot) && !OnyxiasLair::IsMainTankForOnyxia(ai, bot, boss);
    bool const isMelee = !ai->IsRanged(bot);
    if (!isOffTank && !isMelee)
        return false;

    if (!isOffTank && !OnyxiasLair::IsOnyxiaPhase2(boss))
        return false;

    float const scanRange = std::min(60.0f, sPlayerbotAIConfig.sightDistance);
    Creature* whelp = OnyxiasLair::FindNearestWhelp(ai, scanRange);
    if (!whelp)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    Unit* curTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
    if (curTarget && curTarget->GetEntry() == OnyxiasLair::NPC_ONYXIA_WHELP && sServerFacade.IsAlive(curTarget))
        return false;

    return true;
}

bool OnyxiaFireballSpreadTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    if (!ai->IsRanged(bot) && !ai->IsHeal(bot))
        return false;

    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss || !OnyxiasLair::IsOnyxiaPhase2(boss))
        return false;

    if (OnyxiasLair::GetActiveDeepBreathSpellId(boss) != 0)
        return false;

    float const x = bot->GetPositionX();
    float const y = bot->GetPositionY();
    if (OnyxiasLair::IsInHeatedGroundTunnel(x) || OnyxiasLair::IsNearWhelpPit(bot, x, y))
        return true;

    if (bot->IsMoving())
        return false;

    Group const* group = bot->GetGroup();
    if (!group)
        return false;

    for (Group::MemberSlot const& slot : group->GetMemberSlots())
    {
        Player* member = sObjectMgr.GetPlayer(slot.guid);
        if (!member || member == bot || !member->IsInWorld() || member->IsBeingTeleported())
            continue;

        if (member->GetMapId() != bot->GetMapId() || member->GetInstanceId() != bot->GetInstanceId())
            continue;

        if (!sServerFacade.IsAlive(member))
            continue;

        if (sServerFacade.GetDistance2d(bot, member) < 10.0f)
            return true;
    }

    return false;
}

bool OnyxiaDeepBreathTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss)
        return false;

    float const x = bot->GetPositionX();
    float const y = bot->GetPositionY();
    if (OnyxiasLair::IsInHeatedGroundTunnel(x))
        return true;

    if (!OnyxiasLair::GetActiveDeepBreathSpellId(boss))
        return false;

    float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
    OnyxiasLair::GetBreathLinePoints(ai, boss, ax, ay, bx, by);
    float const perpDist = OnyxiasLair::GetPerpendicularDistToLine(x, y, ax, ay, bx, by, boss->GetOrientation());
    return perpDist < 22.0f || OnyxiasLair::IsNearWhelpPit(bot, x, y);
}

bool OnyxiaFearCounterTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss)
        return false;

    bool const roarCasting = OnyxiasLair::IsCastingBellowingRoar(boss);
    bool const phase3 = !OnyxiasLair::IsOnyxiaAirborne(boss) && boss->GetHealthPercent() <= 45.0f;
    if (!roarCasting && !phase3 && !bot->HasAuraType(SPELL_AURA_MOD_FEAR))
        return false;

    if (bot->getClass() == CLASS_WARRIOR &&
        bot->HasSpell(OnyxiasLair::SPELL_BERSERKER_RAGE) &&
        bot->IsSpellReady(OnyxiasLair::SPELL_BERSERKER_RAGE) &&
        !bot->HasAura(OnyxiasLair::SPELL_BERSERKER_RAGE))
    {
        if (bot->HasAuraType(SPELL_AURA_MOD_FEAR) || roarCasting)
            return true;

        if (phase3 && OnyxiasLair::IsMainTankForOnyxia(ai, bot, boss) && !bot->HasAura(OnyxiasLair::SPELL_FEAR_WARD))
            return true;
    }

    if (bot->getClass() == CLASS_PRIEST &&
        bot->HasSpell(OnyxiasLair::SPELL_FEAR_WARD) &&
        bot->IsSpellReady(OnyxiasLair::SPELL_FEAR_WARD))
    {
        if (!bot->HasAura(OnyxiasLair::SPELL_FEAR_WARD))
            return true;

        if (Group const* group = bot->GetGroup())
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
                    return true;
            }
        }
    }

    if (bot->getClass() == CLASS_SHAMAN &&
        bot->HasSpell(OnyxiasLair::SPELL_TREMOR_TOTEM) &&
        bot->IsSpellReady(OnyxiasLair::SPELL_TREMOR_TOTEM))
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        if (!AI_VALUE2(bool, "has totem", "tremor totem"))
            return true;
    }

    return false;
}

bool OnyxiaPhase3TauntTrigger::IsActive()
{
    if (!bot->IsInWorld() || bot->IsBeingTeleported() || !sServerFacade.IsAlive(bot))
        return false;

    if (!ai->IsTank(bot))
        return false;

    Creature* boss = OnyxiasLair::FindOnyxia(ai);
    if (!boss || OnyxiasLair::IsOnyxiaAirborne(boss) || boss->GetHealthPercent() > 40.0f)
        return false;

    Unit* victim = boss->GetVictim();
    if (victim == bot)
        return false;

    bool const isMainTank = OnyxiasLair::IsMainTankForOnyxia(ai, bot, boss);
    bool const needAggro = isMainTank ||
        !victim ||
        (victim->IsPlayer() && (!PlayerbotAI::IsTank(static_cast<Player*>(victim)) || !sServerFacade.IsAlive(victim))) ||
        !victim->IsPlayer();
    if (!needAggro)
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    if (AI_VALUE(ObjectGuid, "current target") != boss->GetObjectGuid() || bot->GetVictim() != boss)
        return true;

    if (!bot->CanReachWithMeleeAttack(boss))
        return true;

    if (bot->getClass() == CLASS_WARRIOR)
    {
        if (bot->HasSpell(20252) && bot->IsSpellReady(20252) &&
            bot->GetShapeshiftForm() == FORM_BERSERKERSTANCE &&
            sServerFacade.GetDistance2d(bot, boss) >= 8.0f && sServerFacade.GetDistance2d(bot, boss) <= 25.0f)
            return true;

        if (bot->HasSpell(355) && bot->IsSpellReady(355) &&
            (ai->CanCastSpell(355, boss, 0) || (bot->GetShapeshiftForm() != FORM_DEFENSIVESTANCE && bot->HasSpell(71) && bot->IsSpellReady(71))))
            return true;

        if (bot->HasSpell(1161) && bot->IsSpellReady(1161) && bot->IsWithinDistInMap(boss, 12.0f))
            return true;

        if (bot->HasSpell(694) && bot->IsSpellReady(694) && ai->CanCastSpell(694, boss, 0))
            return true;
    }
    else if (bot->getClass() == CLASS_DRUID)
    {
        if (bot->HasSpell(16979) && bot->IsSpellReady(16979) &&
            sServerFacade.GetDistance2d(bot, boss) >= 8.0f && sServerFacade.GetDistance2d(bot, boss) <= 25.0f)
            return true;

        if (bot->HasSpell(6795) && bot->IsSpellReady(6795) &&
            (ai->CanCastSpell(6795, boss, 0) ||
             (bot->GetShapeshiftForm() != FORM_DIREBEAR && bot->GetShapeshiftForm() != FORM_BEAR &&
              ((bot->HasSpell(9634) && bot->IsSpellReady(9634)) || (bot->HasSpell(5487) && bot->IsSpellReady(5487))))))
            return true;

        if (bot->HasSpell(5209) && bot->IsSpellReady(5209) && bot->IsWithinDistInMap(boss, 12.0f))
            return true;
    }
    else if (bot->getClass() == CLASS_PALADIN)
    {
        if (!bot->HasAura(25780) && bot->HasSpell(25780) && bot->IsSpellReady(25780))
            return true;

        if (bot->HasSpell(20271) && bot->IsSpellReady(20271) && ai->CanCastSpell(20271, boss, 0))
            return true;

        if (bot->HasSpell(853) && bot->IsSpellReady(853) && ai->CanCastSpell(853, boss, 0))
            return true;

        if (bot->HasSpell(20925) && bot->IsSpellReady(20925) && !bot->HasAura(20925))
            return true;

        if (bot->HasSpell(26573) && bot->IsSpellReady(26573) && bot->CanReachWithMeleeAttack(boss))
            return true;
    }

    return false;
}
