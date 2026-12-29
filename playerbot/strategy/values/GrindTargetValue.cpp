
#include "playerbot/playerbot.h"
#include "Maps/BotSenseState.h"
#include "GrindTargetValue.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/RandomPlayerbotMgr.h"
#include "playerbot/ServerFacade.h"
#include "AttackersValue.h"
#include "PossibleAttackTargetsValue.h"
#include "playerbot/strategy/actions/ChooseTargetActions.h"
#include "playerbot/strategy/values/FreeMoveValues.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Tools/Formulas.h"
#include "MotionGenerators/MotionMaster.h"
#include <cmath>

using namespace ai;

namespace
{
    bool IsScarletChapelTrashEntry(uint32 entry)
    {
        switch (entry)
        {
            case 4299: // Scarlet Chaplain
            case 4300: // Scarlet Wizard
            case 4301: // Scarlet Centurion
            case 4302: // Scarlet Champion
            case 4303: // Scarlet Abbot
            case 4540: // Scarlet Monk
                return true;
            default:
                return false;
        }
    }

    bool IsInScarletChapelCallForHelpArea(WorldObject const* obj)
    {
        if (!obj)
            return false;
        float const x = obj->GetPositionX();
        float const y = obj->GetPositionY();
        float const z = obj->GetPositionZ();
        if (x <= 1070.5f || std::fabs(z - 32.6f) >= 15.0f)
            return false;
        // Exclude Fairbanks' secret side room.
        if (x > 1154.0f && y < 1356.0f)
            return false;
        float const dx = x - 1153.9f;
        float const dy = y - 1398.4f;
        float const dz = z - 32.6f;
        return (dx * dx + dy * dy + dz * dz) <= 80.0f * 80.0f;
    }

    struct ScarletChapelTrashCheck
    {
        Player const* bot;
        bool operator()(Creature* c) const
        {
            if (!c || !c->IsInWorld() || !c->IsAlive() || !IsScarletChapelTrashEntry(c->GetEntry()))
                return false;
            if (c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PLAYER | UNIT_FLAG_SPAWNING))
                return false;
            if (!bot->CanAttack(c))
                return false;
            return IsInScarletChapelCallForHelpArea(c);
        }
    };

    bool HasAliveScarletChapelTrash(Player const* bot)
    {
        if (!bot || bot->GetMapId() != 189)
            return false;
        float const x = bot->GetPositionX();
        float const y = bot->GetPositionY();
        if (x <= 1070.5f || y <= 1350.0f || y >= 1448.0f)
            return false;
        CreatureList found;
        ScarletChapelTrashCheck check{ bot };
        MaNGOS::CreatureListSearcher<ScarletChapelTrashCheck> searcher(found, check);
        Cell::VisitAllObjects(bot, searcher, 120.0f, ai::IsInParallelBotSense());
        return !found.empty();
    }
}

static bool IsPatrollingCreature(Creature const* creature)
{
    if (!creature)
        return false;
    MovementGeneratorType const cur = creature->GetMotionMaster()->GetCurrentMovementGeneratorType();
    MovementGeneratorType const def = creature->GetDefaultMovementType();
    return cur == WAYPOINT_MOTION_TYPE || cur == PATH_MOTION_TYPE ||
           def == WAYPOINT_MOTION_TYPE || def == PATH_MOTION_TYPE;
}

struct DungeonHostileInfo
{
    ObjectGuid guid;
    float x;
    float y;
    float z;
    bool isPatrol;
};

ObjectGuid GrindTargetValue::Calculate()
{
    uint32 memberCount = 1;
    Group* group = bot->GetGroup();
    if (group)
        memberCount = group->GetMembersCount();

    Unit* target = NULL;
    uint32 assistCount = 0;
    while (!target && assistCount < memberCount)
    {
        target = FindTargetForGrinding(assistCount++);
    }

    return target ? target->GetObjectGuid() : ObjectGuid();
}

Unit* GrindTargetValue::FindTargetForGrinding(int assistCount)
{
    uint32 memberCount = 1;
    Group* group = bot->GetGroup();
    Player* master = GetMaster();
    const bool debugGrind = !ai::IsInParallelBotSense() && ai->HasStrategy("debug grind", BotState::BOT_STATE_NON_COMBAT);

    if (master && (master == bot || master->GetMapId() != bot->GetMapId() || master->IsBeingTeleported() || !master->GetPlayerbotAI()))
        master = nullptr;

    std::list<ObjectGuid> attackers = context->GetValue<std::list<ObjectGuid>>("possible attack targets")->Get();
    for (std::list<ObjectGuid>::iterator i = attackers.begin(); i != attackers.end(); i++)
    {
        Unit* unit = ai->GetUnit(*i);
        if (!unit || !sServerFacade.IsAlive(unit))
            continue;

        if (!bot->InBattleGround() && !CanFreeMoveValue::CanFreeTarget(ai, GuidPosition(unit)))
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + "(hostile) ignored (out of free range).");
            continue;
        }

        if (debugGrind)
            ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) +"(hostile) selected.");
       
        return unit;
    }

    std::list<ObjectGuid> targets = *context->GetValue<std::list<ObjectGuid> >("possible targets");

    if (targets.empty())
        return NULL;

    float distance = 0;
    Unit* result = NULL;

    bool travelTargetWorking = AI_VALUE(bool, "travel target working");
    bool travelTargetTraveling = AI_VALUE(bool, "travel target traveling");
    TravelTarget* travelTarget = AI_VALUE(TravelTarget*, "travel target");
    bool isGrindTravelDest = travelTarget && travelTarget->GetDestination() && typeid(*travelTarget->GetDestination()) == typeid(GrindTravelDestination);
    const bool inDungeon = bot->GetMap() && bot->GetMap()->IsDungeon();
    const bool inDungeonPve = inDungeon && !bot->InBattleGround();
    const bool hasRealMaster = ai->HasActivePlayerMaster();
    const bool clearSmChapelBeforeMograine = inDungeonPve && HasAliveScarletChapelTrash(bot);

    std::vector<DungeonHostileInfo> dungeonHostiles;
    if (inDungeonPve)
    {
        std::list<ObjectGuid> const allNoLos = AI_VALUE(std::list<ObjectGuid>, "possible targets no los");
        dungeonHostiles.reserve(allNoLos.size());
        for (ObjectGuid const& hGuid : allNoLos)
        {
            if (!hGuid.IsCreature())
                continue;
            Creature* c = ai->GetCreature(hGuid);
            if (!c || !c->IsInWorld() || c->GetMapId() != bot->GetMapId() || !c->IsAlive())
                continue;
            if (c->IsCritter() || c->IsTotem())
                continue;
            if (c->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PLAYER | UNIT_FLAG_SPAWNING))
                continue;
            if (!sServerFacade.IsHostileTo(c, bot))
                continue;
            bool const aggroedOnParty = c->IsInCombat() &&
                (c->getThreatManager().getThreat(bot) > 0.0f ||
                 (c->GetVictim() && c->GetVictim()->IsControlledByPlayer()));
            if (aggroedOnParty)
                continue;
            dungeonHostiles.push_back({ hGuid, c->GetPositionX(), c->GetPositionY(), c->GetPositionZ(), IsPatrollingCreature(c) });
        }
    }

    struct MemberInfo {
        Player* player;
        float x, y;
    };
    std::vector<MemberInfo> groupMembers;
    if (group)
    {
        Group::MemberSlotList const& groupSlot = group->GetMemberSlots();
        groupMembers.reserve(groupSlot.size());
        for (Group::member_citerator itr = groupSlot.begin(); itr != groupSlot.end(); itr++)
        {
            Player* member = sObjectMgr.GetPlayer(itr->guid);
            if (member && sServerFacade.IsAlive(member))
                groupMembers.push_back({ member, member->GetPositionX(), member->GetPositionY() });
        }
    }

    std::unordered_map<uint32, bool> needForQuestCache;

    for (std::list<ObjectGuid>::iterator tIter = targets.begin(); tIter != targets.end(); tIter++)
    {
        Unit* unit = ai->GetUnit(*tIter);
        if (!unit)
            continue;

#ifdef MANGOSBOT_TWO 
        if (bot->GetMapId() == 609)
        {
            switch (unit->GetEntry())
            {
            case 28605: //Havenshire Stallion
            case 28606: //Havenshire Mare
            case 28607: //Havenshire Cotl
            case 28891: //Scarlet Miner
            case 28819: //Scarlet Miner
            case 28769: //Shadowy tormentor
            case 28768: //Dark Rider of Archeus
                continue;
            case 29080: //Scarlet Champion
            case 29029: //Scarlet Inquisitor
            case 29000: //Scarlet Commander Rodrick
            case 28940: //Scarlet Crusader
            case 28939: //Scarlet Preacher
            case 28936: //Scarlet Commander
            case 28898: //Scarlet Captain
            case 28896: //Scarlet Infantryman
            case 28895: //Scarlet Medic
            case 28892: //Scarlet Peasant
            case 28610: //Scarlet Marksman
                if (AI_VALUE2(bool, "need quest objective", "12680,0"))
                    continue;
                if (AI_VALUE2(bool, "need quest objective", "12701"))
                    continue;
                if (AI_VALUE2(bool, "need quest objective", "12727"))
                    continue;
                if (AI_VALUE2(bool, "need quest objective", "12754"))
                    continue;                
                break;
            case 29102: //HearthglenCrusader
            case 29103: //Tirisfal Crusader
            case 29104: //Scarlet Ballista
                if (AI_VALUE2(bool, "need quest objective", "12779"))
                {
                    if (AI_VALUE2(bool, "trigger active", "in vehicle") && bot->IsWithinDistInMap(unit, sPlayerbotAIConfig.sightDistance))
                        return unit;
                    continue;
                }
                break;
            case 28834: //Scarlet Fleet Defender
            case 28850: //Scarlet Land Canon
            case 28856: //Scarlet Fleet Guardian
                if (AI_VALUE2(bool, "need quest objective", "12701,0"))
                {
                    if (AI_VALUE2(bool, "trigger active", "in vehicle::Scarlet Cannon") && !urand(0, 5))
                        return unit;
                    continue;
                }
            }
        }
#endif

        if (abs(bot->GetPositionZ() - unit->GetPositionZ()) > sPlayerbotAIConfig.spellDistance)
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (to far above/below).");
            continue;
        }

        if (!bot->InBattleGround() && !CanFreeMoveValue::CanFreeTarget(ai, GuidPosition(unit))) //Do not grind mobs far away from master.
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (out of free range).");
            continue;
        }

        if (!bot->InBattleGround() && master &&
            (ai->HasStrategy("follow", BotState::BOT_STATE_NON_COMBAT) ||
             ai->HasStrategy("wander", BotState::BOT_STATE_NON_COMBAT)) &&
            sServerFacade.GetDistance2d(master, unit) > sPlayerbotAIConfig.proximityDistance)
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (far from master).");
            continue;
        }

        if (!bot->InBattleGround() && (int)unit->GetLevel() - (int)bot->GetLevel() > 4 && !unit->GetObjectGuid().IsPlayer())
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (" + std::to_string((int)unit->GetLevel() - (int)bot->GetLevel()) + " levels above bot).");
            continue;
        }

        Creature* creature = dynamic_cast<Creature*>(unit);
        if (creature && creature->GetCreatureInfo() && creature->GetCreatureInfo()->Rank > CREATURE_ELITE_NORMAL && !AI_VALUE(bool, "can fight elite") &&
            !AI_VALUE2(bool, "trigger active", "in vehicle"))
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (can not fight elites currently).");
            continue;
        }

        if (!AttackersValue::IsValid(unit, bot, nullptr, false, false))
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (is pet or evading/unkillable).");
            continue;
        }

        if (!PossibleAttackTargetsValue::IsPossibleTarget(unit, bot, sPlayerbotAIConfig.sightDistance, false))
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (tapped, cced or out of range).");
            continue;
        }

        if (creature && creature->IsCritter() && urand(0, 10))
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (ignore critters).");
            continue;
        }

        float newdistance = sServerFacade.GetDistance2d(bot, unit);
        const bool isSmChapelTrash = clearSmChapelBeforeMograine && creature &&
            IsScarletChapelTrashEntry(creature->GetEntry()) && IsInScarletChapelCallForHelpArea(creature);
        if (clearSmChapelBeforeMograine && !hasRealMaster && creature && creature->GetEntry() == 3976 /*Scarlet Commander Mograine*/)
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (clearing Chapel trash before Mograine).");
            continue;
        }
        const bool nearbyDungeonTarget = isSmChapelTrash ||
            (inDungeon && newdistance <= 30.0f && fabs(bot->GetPositionZ() - unit->GetPositionZ()) < 8.0f);

        uint32 entry = unit->GetEntry();
        bool needForQuest = false;
        if (entry)
        {
            auto cacheIt = needForQuestCache.find(entry);
            if (cacheIt != needForQuestCache.end())
            {
                needForQuest = cacheIt->second;
            }
            else
            {
                needForQuest = AI_VALUE2(bool, "need for quest", std::to_string(entry));
                needForQuestCache[entry] = needForQuest;
            }
        }

        if (entry && !needForQuest && !nearbyDungeonTarget)
        {
            if (urand(0, 100) < 99 && travelTargetWorking && !isGrindTravelDest)
            {
                if (debugGrind)
                    ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (not needed for active quest).");

                continue;
            }
            else if (creature && !MaNGOS::XP::Gain(bot, creature) && urand(0, 50))
            {
                if (debugGrind)
                    if ((AI_VALUE(bool, "travel target traveling") && typeid(*AI_VALUE(TravelTarget*, "travel target")->GetDestination()) != typeid(GrindTravelDestination)))
                        ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " ignored (not xp and not needed for quest).");

                continue;
            }
            else if (urand(0, 100) < 75)
            {
                if (debugGrind)
                    if (AI_VALUE(bool, "travel target traveling") && typeid(*AI_VALUE(TravelTarget*, "travel target")->GetDestination()) != typeid(GrindTravelDestination))
                        ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " increased distance (not needed for quest).");

                newdistance += 20;
            }
        }

        if (needForQuest)
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " reduced distance (needed for active quest objective).");

            newdistance *= 0.5f;
        }

        if (!bot->InBattleGround() && GetTargetingPlayerCount(unit) > assistCount)
        {
            if (debugGrind)
                ai->TellPlayer(GetMaster(), chat->formatWorldobject(unit) + " increased distance (" + std::to_string(GetTargetingPlayerCount(unit)) + " bots already targeting).");

            newdistance += GetTargetingPlayerCount(unit) * 5;
        }

        float dungeonScoreAdjust = 0.0f;
        if (inDungeonPve)
        {
            bool const unitIsPatrol = IsPatrollingCreature(creature);
            float const ux = unit->GetPositionX();
            float const uy = unit->GetPositionY();
            float const uz = unit->GetPositionZ();
            int neighbors14 = 0;
            bool patrolNearStatic = false;
            bool staticNearPatrol = false;

            for (DungeonHostileInfo const& h : dungeonHostiles)
            {
                if (h.guid == unit->GetObjectGuid() || std::fabs(h.z - uz) > 8.0f)
                    continue;
                float const dx = h.x - ux;
                float const dy = h.y - uy;
                float const distSq = dx * dx + dy * dy;
                if (distSq <= 196.0f)
                    ++neighbors14;
                if (!unitIsPatrol && h.isPatrol && distSq <= 400.0f)
                    patrolNearStatic = true;
                if (unitIsPatrol && !h.isPatrol && distSq <= 256.0f)
                    staticNearPatrol = true;
            }

            dungeonScoreAdjust += 8.0f * static_cast<float>(neighbors14);
            if (unitIsPatrol && !staticNearPatrol && neighbors14 <= 1 && newdistance <= 35.0f)
                dungeonScoreAdjust -= 12.0f;
            if (!unitIsPatrol && patrolNearStatic)
                dungeonScoreAdjust += 15.0f;
            if (std::fabs(bot->GetPositionZ() - uz) > 8.0f)
                dungeonScoreAdjust += 25.0f;
        }

        if (group)
        {
            Group::MemberSlotList const& groupSlot = group->GetMemberSlots();
            for (Group::member_citerator itr = groupSlot.begin(); itr != groupSlot.end(); itr++)
            {
                Player* member = sObjectMgr.GetPlayer(itr->guid);
                if (!member || !sServerFacade.IsAlive(member) || member->GetMapId() != bot->GetMapId())
                    continue;

                float memberDistance = sServerFacade.GetDistance2d(member, unit);
                if (needForQuest)
                    memberDistance *= 0.5f;
                if (inDungeonPve)
                    memberDistance = std::max(0.1f, memberDistance + dungeonScoreAdjust);

                if (!result || memberDistance < distance)
                {
                    distance = memberDistance;
                    result = unit;
                }
            }
        }
        else
        {
            if (inDungeonPve)
                newdistance = std::max(0.1f, newdistance + dungeonScoreAdjust);

            if (!result || (newdistance < distance && urand(0, abs(distance - newdistance)) > sPlayerbotAIConfig.sightDistance * 0.1))
            {
                distance = newdistance;
                result = unit;
            }
        }
    }

    if (debugGrind)
    {
        if(result)
        {
            ai->TellPlayer(GetMaster(), chat->formatWorldobject(result) + " selected.");
        }
        else
        {
            ai->TellPlayer(GetMaster(), "No grind target found.");
        }
    }

    return result;
}

int GrindTargetValue::GetTargetingPlayerCount( Unit* unit )
{
    Group* group = bot->GetGroup();
    if (!group)
        return 0;

    int count = 0;
    Group::MemberSlotList const& groupSlot = group->GetMemberSlots();
    for (Group::member_citerator itr = groupSlot.begin(); itr != groupSlot.end(); itr++)
    {
        Player *member = sObjectMgr.GetPlayer(itr->guid);
        if( !member || !sServerFacade.IsAlive(member) || member == bot)
            continue;

        PlayerbotAI* ai = member->GetPlayerbotAI();
        if ((ai && ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get() == unit->GetObjectGuid()) ||
            (!ai && member->GetSelectionGuid() == unit->GetObjectGuid()))
            count++;
    }

    return count;
}