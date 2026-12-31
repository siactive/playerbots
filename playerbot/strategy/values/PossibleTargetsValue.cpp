
#include "playerbot/playerbot.h"
#include "PossibleTargetsValue.h"
#include "PossibleAttackTargetsValue.h"
#include "FreeMoveValues.h"

#include "playerbot/ServerFacade.h"
#include "playerbot/TravelMgr.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"
#include <mutex>
#include <unordered_map>

using namespace ai;
using namespace MaNGOS;

namespace
{
    struct IgnoredTargetEntry
    {
        uint32 startMs;
        uint32 durationMs;
    };

    std::mutex s_ignoredTargetsMutex;
    std::unordered_map<uint32, std::unordered_map<ObjectGuid, IgnoredTargetEntry>> s_ignoredTargets;

    void PruneExpiredIgnoredTargets(std::unordered_map<ObjectGuid, IgnoredTargetEntry>& entries, uint32 nowMs)
    {
        for (auto it = entries.begin(); it != entries.end();)
        {
            if (WorldTimer::getMSTimeDiff(it->second.startMs, nowMs) >= it->second.durationMs)
                it = entries.erase(it);
            else
                ++it;
        }
    }
}

void PossibleTargetsValue::IgnoreTarget(Player* player, ObjectGuid targetGuid, uint32 durationMs)
{
    if (!player || !targetGuid || !durationMs)
        return;

    const uint32 nowMs = WorldTimer::getMSTime();
    std::lock_guard<std::mutex> lock(s_ignoredTargetsMutex);
    auto& entries = s_ignoredTargets[player->GetGUIDLow()];
    PruneExpiredIgnoredTargets(entries, nowMs);
    entries[targetGuid] = { nowMs, durationMs };
}

bool PossibleTargetsValue::IsTargetIgnored(Player* player, ObjectGuid targetGuid)
{
    if (!player || !targetGuid)
        return false;

    const uint32 nowMs = WorldTimer::getMSTime();
    std::lock_guard<std::mutex> lock(s_ignoredTargetsMutex);
    auto botIt = s_ignoredTargets.find(player->GetGUIDLow());
    if (botIt == s_ignoredTargets.end())
        return false;

    PruneExpiredIgnoredTargets(botIt->second, nowMs);
    if (botIt->second.empty())
    {
        s_ignoredTargets.erase(botIt);
        return false;
    }

    return botIt->second.find(targetGuid) != botIt->second.end();
}

std::list<ObjectGuid> PossibleTargetsValue::Calculate()
{
    float rangeCheck = range;
    bool shouldIgnoreValidate = false;
    if (!qualifier.empty())
    {
        rangeCheck = Qualified::getMultiQualifierInt(qualifier, 0, ":");
        shouldIgnoreValidate = Qualified::getMultiQualifierInt(qualifier, 1, ":");
    }

    std::list<Unit*> targets;
    FindPossibleTargets(bot, targets, rangeCheck);

    std::list<ObjectGuid> results;
    for (std::list<Unit*>::iterator i = targets.begin(); i != targets.end(); ++i)
    {
        Unit* unit = *i;
        if (unit && (shouldIgnoreValidate || AcceptUnit(unit)))
        {
            results.push_back(unit->GetObjectGuid());
        }
    }

    return results;
}

void PossibleTargetsValue::FindUnits(std::list<Unit*> &targets)
{
    FindPossibleTargets(bot, targets, range);
}

bool PossibleTargetsValue::AcceptUnit(Unit* unit)
{
    return IsValid(unit, bot, ignoreLos);
}

void PossibleTargetsValue::FindPossibleTargets(Player* player, std::list<Unit*>& targets, float range)
{
    MaNGOS::AnyUnitInObjectRangeCheck u_check(player, range);
    MaNGOS::UnitListSearcher<MaNGOS::AnyUnitInObjectRangeCheck> searcher(targets, u_check);
    Cell::VisitAllObjects(player, searcher, range);
}

bool PossibleTargetsValue::IsFriendly(Unit* target, Player* player)
{
    bool friendly = false;
    if (sServerFacade.IsFriendlyTo(target, player))
    {
        friendly = true;

#ifndef MANGOSBOT_ZERO
        // Check if the target is another player in a duel/arena
        Player* targetPlayer = dynamic_cast<Player*>(target);
        if (targetPlayer)
        {
            // If the target is in an arena with the player and is not on the same team
            if (targetPlayer->InArena() && player->InArena() && (targetPlayer->GetBGTeam() != player->GetBGTeam()))
            {
                friendly = false;
            }
        }
#endif
    }

    return friendly;
}

bool PossibleTargetsValue::IsAttackable(Unit* target, Player* player)
{
    const bool inVehicle = player->GetPlayerbotAI() && player->GetPlayerbotAI()->IsInVehicle();
    return !target->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_NOT_ATTACKABLE_1) &&
           !target->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNTARGETABLE) &&
           (inVehicle || !target->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE)) &&
           !target->HasAuraType(SPELL_AURA_SPIRIT_OF_REDEMPTION) &&
           player->CanAttack(target);
}

bool PossibleTargetsValue::IsHiddenFrom(Unit* target, Player* player)
{
    if (!target || !player)
        return true;

    if (target == player)
        return false;

    UnitVisibility const vis = target->GetVisibility();
    if (vis == VISIBILITY_ON)
        return false;

    WorldObject const* viewPoint = player->GetCamera().GetBody();
    if (!viewPoint)
        viewPoint = player;

    if (!target->IsVisibleForOrDetect(player, viewPoint, true))
        return true;

    // Unit::IsVisibleForOrDetect short-circuits to true whenever !getAttackers().empty()
    // and does not check Player::CanBeDetected() (Vanish 1s grace window). Because bots
    // call bot->Attack(target) at up to 60y before landing a hit, that shortcut would keep
    // a still-stealthed player permanently visible in 360 degrees through walls to every bot.
    if (vis == VISIBILITY_GROUP_STEALTH)
    {
        bool const alwaysVisible =
            target->GetMasterGuid() == player->GetObjectGuid() ||
            player->IsGameMaster() ||
            target->IsFogOfWarVisibleStealth(player) ||
            (player->CanAttack(target) && target->HasAuraTypeWithCaster(SPELL_AURA_MOD_STALKED, player->GetObjectGuid()));

        if (!alwaysVisible)
        {
            if (!target->CanBeDetected())
                return true;

            if (!target->getAttackers().empty())
            {
                if (!player->IsAlive() || player->IsStunned())
                    return true;

                if (!viewPoint->isInFrontInMap(target, MAX_PLAYER_STEALTH_DETECT_RANGE))
                    return true;

                float const visibleDistance = target->GetVisibilityData().GetStealthVisibilityDistance(
                    player, target->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_PLAYER_CONTROLLED));
                if (visibleDistance <= 0.0f || target->GetDistance(viewPoint, true, DIST_CALC_NONE) > visibleDistance * visibleDistance)
                    return true;

                float ox, oy, oz;
                viewPoint->GetPosition(ox, oy, oz);
                if (!target->IsWithinLOS(ox, oy, oz))
                    return true;
            }
        }
    }

    return false;
}

bool PossibleTargetsValue::IsValid(Unit* target, Player* player, bool ignoreLos)
{
    // If the target is available
    if (target && target->IsInWorld() && (target->GetMapId() == player->GetMapId()))
    {
        // If the target is dead
        if (sServerFacade.UnitIsDead(target))
        {
            return false;
        }

        // If the target is friendly
        if (IsFriendly(target, player))
        {
            return false;
        }

        // If the target can't be attacked
        if (!IsAttackable(target, player))
        {
            return false;
        }

        if (IsHiddenFrom(target, player))
        {
            return false;
        }

        if (PlayerbotAI* playerAI = player->GetPlayerbotAI())
        {
            if (player->GetMapId() == 0 &&
                !playerAI->HasActivePlayerMaster() &&
                (!player->GetGroup() || !player->GetGroup()->IsRaidGroup()) &&
                TravelMgr::IsLordKazzakAlive() &&
                target->GetVictim() != player)
            {
                if (target->GetEntry() == 12397 || TravelMgr::IsWithinLordKazzakAvoidance(WorldPosition(target)))
                {
                    return false;
                }
            }

            if (!playerAI->HasActivePlayerMaster() && (!player->GetMap() || !player->GetMap()->IsDungeon()))
            {
                if (IsTargetIgnored(player, target->GetObjectGuid()))
                {
                    if (!(target->GetVictim() == player && player->GetDistance(target, true, DIST_CALC_COMBAT_REACH) <= ATTACK_DISTANCE))
                    {
                        return false;
                    }
                }
            }
        }

        bool isInCombatWithTarget = target->GetVictim() == player ||
                                     target->getThreatManager().getThreat(player) > 0.0f ||
                                     player->IsInCombat();

        if (!ignoreLos && !isInCombatWithTarget)
        {
            if (!target->IsVisibleForOrDetect(player, player->GetCamera().GetBody(), true))
            {
                return false;
            }
        }
        if (!CanFreeMoveValue::CanFreeAttack(player->GetPlayerbotAI(), target))
            return false;

        return true;
    }

    return false;
}