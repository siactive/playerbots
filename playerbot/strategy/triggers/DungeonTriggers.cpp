
#include "playerbot/playerbot.h"
#include "DungeonTriggers.h"
#include "Maps/BotSenseState.h"
#include "playerbot/strategy/values/PositionValue.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "playerbot/strategy/values/HazardsValue.h"
#include "playerbot/strategy/actions/MovementActions.h"
#include "playerbot/strategy/actions/DungeonActions.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"
#include <cstring>

using namespace ai;

namespace
{
    struct ClassicDungeonStrategyEntry
    {
        uint32 mapId;
        const char* strategyName;
        bool requiresClassicRaidMechanics;
    };

    static constexpr ClassicDungeonStrategyEntry kClassicDungeonStrategies[] = {
        // Classic Raids
        { 249, "onyxias lair",        false },
        { 409, "molten core",         false },
        { 469, "blackwing lair",      false },
        { 309, "zulgurub",            true  },
        { 509, "ruins of ahnqiraj",   true  },
        { 531, "temple of ahnqiraj",  true  },
        { 533, "naxxramas",           false },
        // Classic Dungeons
        { 389, "ragefire chasm",      false },
        {  36, "deadmines",           false },
        {  43, "wailing caverns",     false },
        {  34, "stockade",            false },
        {  47, "razorfen kraul",      false },
        {  33, "shadowfang keep",     false },
        {  48, "blackfathom deeps",   false },
        {  90, "gnomeregan",          false },
        { 129, "razorfen downs",      false },
        { 189, "scarlet monastery",   false },
        {  70, "uldaman",             false },
        { 209, "zulfarrak",           false },
        { 349, "maraudon",            false },
        { 109, "sunken temple",       false },
        { 230, "blackrock depths",    false },
        { 229, "blackrock spire",     false },
        { 429, "dire maul",           false },
        { 289, "scholomance",         false },
        { 329, "stratholme",          false },
    };
}

const char* ai::FindClassicDungeonStrategyForMap(uint32 mapId)
{
    for (const ClassicDungeonStrategyEntry& entry : kClassicDungeonStrategies)
    {
        if (entry.mapId == mapId)
        {
            if (entry.requiresClassicRaidMechanics && !sPlayerbotAIConfig.classicRaidMechanics)
                return nullptr;
            return entry.strategyName;
        }
    }
    return nullptr;
}

const char* ai::FindActiveClassicDungeonStrategy(PlayerbotAI* ai)
{
    if (!ai)
        return nullptr;

    for (const ClassicDungeonStrategyEntry& entry : kClassicDungeonStrategies)
    {
        if (ai->HasStrategy(entry.strategyName, BotState::BOT_STATE_COMBAT))
            return entry.strategyName;
    }
    return nullptr;
}

std::string ai::BuildClassicDungeonStrategyChanges(PlayerbotAI* ai, uint32 mapId, bool inDungeonOrRaid, bool inCombat)
{
    if (!ai)
        return "";

    const char* desired = inDungeonOrRaid ? FindClassicDungeonStrategyForMap(mapId) : nullptr;
    std::string changes;

    // Only tear down old dungeon strategies outside combat (matches legacy LeaveDungeonTrigger non-combat behavior).
    if (!inCombat)
    {
        for (const ClassicDungeonStrategyEntry& entry : kClassicDungeonStrategies)
        {
            if (desired && std::strcmp(entry.strategyName, desired) == 0)
                continue;

            if (ai->HasStrategy(entry.strategyName, BotState::BOT_STATE_COMBAT))
            {
                if (!changes.empty())
                    changes += ",";
                changes += "-";
                changes += entry.strategyName;
            }
        }
    }

    if (desired && !ai->HasStrategy(desired, BotState::BOT_STATE_COMBAT))
    {
        if (!changes.empty())
            changes += ",";
        changes += "+";
        changes += desired;
    }

    return changes;
}

bool SyncDungeonStrategyTrigger::IsActive()
{
    if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported())
        return false;

    Map* map = bot->GetMap();
    if (!map)
        return false;

    if (!initialized)
    {
        trackedStrategy = FindActiveClassicDungeonStrategy(ai);
        initialized = true;
    }

    const bool inDungeonOrRaid = (map->IsDungeon() || map->IsRaid());
    if (!inDungeonOrRaid)
    {
        // O(1) fast path for overworld bots: no dungeon strategy active.
        if (!trackedStrategy)
            return false;

        if (!ai->HasStrategy(trackedStrategy, BotState::BOT_STATE_COMBAT))
        {
            trackedStrategy = nullptr;
            return false;
        }

        return !bot->IsInCombat();
    }

    const char* desired = FindClassicDungeonStrategyForMap(map->GetId());
    if (desired)
    {
        if (!ai->HasStrategy(desired, BotState::BOT_STATE_COMBAT))
        {
            trackedStrategy = desired;
            return true;
        }
        trackedStrategy = desired;
    }

    if (trackedStrategy && (!desired || std::strcmp(trackedStrategy, desired) != 0))
    {
        if (!ai->HasStrategy(trackedStrategy, BotState::BOT_STATE_COMBAT))
        {
            trackedStrategy = desired;
            return false;
        }
        return !bot->IsInCombat();
    }

    return false;
}

bool EnterDungeonTrigger::IsActive()
{
    // Don't trigger if strategy already set
    if (!ai->HasStrategy(dungeonStrategy, BotState::BOT_STATE_COMBAT))
    {
        // If the bot is ready
        if (bot->IsInWorld() && !bot->IsBeingTeleported())
        {
            // If the bot is on the specified dungeon
            Map* map = bot->GetMap();
            if (map && (map->IsDungeon() || map->IsRaid()))
            {
                return map->GetId() == mapID;
            }
        }
    }

    return false;
}

bool LeaveDungeonTrigger::IsActive()
{
    // Don't trigger if strategy already unset
    if (ai->HasStrategy(dungeonStrategy, BotState::BOT_STATE_COMBAT))
    {
        // If the bot is ready
        if (bot->IsInWorld() && !bot->IsBeingTeleported())
        {
            // If the bot is not on the specified dungeon
            return bot->GetMapId() != mapID;
        }
    }

    return false;
}

bool StartBossFightTrigger::IsActive()
{
    // Don't trigger if strategy already set
    if (!ai->HasStrategy(bossStrategy, BotState::BOT_STATE_COMBAT))
    {
        // If the bot is ready
        if (bot->IsInWorld() && !bot->IsBeingTeleported())
        {
            AiObjectContext* context = ai->GetAiObjectContext();
            const std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
            for (const ObjectGuid& attackerGuid : attackers)
            {
                Unit* attacker = ai->GetUnit(attackerGuid);
                if (attacker && attacker->GetEntry() == bossID)
                {
                    return true;
                }
            }
        }
    }

    return false;
}

bool EndBossFightTrigger::IsActive()
{
    // Don't trigger if strategy already unset
    if (ai->HasStrategy(bossStrategy, BotState::BOT_STATE_COMBAT))
    {
        // We consider the fight is over if not in combat
        return !ai->IsStateActive(BotState::BOT_STATE_COMBAT);
    }

    return false;
}

bool CloseToHazardTrigger::IsActive()
{
    // If the bot is ready
    bool closeToHazard = false;
    if (bot->IsInWorld() && !bot->IsBeingTeleported())
    {
        const std::list<ObjectGuid>& possibleHazards = GetPossibleHazards();
        for (const ObjectGuid& possibleHazardGuid : possibleHazards)
        {
            if (IsHazardValid(possibleHazardGuid))
            {
                // Check if the bot is inside the hazard
                const float distanceToHazard = GetDistanceToHazard(possibleHazardGuid);
                if (distanceToHazard <= hazardRadius)
                {
                    closeToHazard = true;
                }
            }

            // Cache the hazards
            Hazard hazard(possibleHazardGuid, hazardDuration, hazardRadius);
            SET_AI_VALUE(Hazard, "add hazard", std::move(hazard));
        }
    }

    // Don't trigger if already evading a hazard (avoid interrupting ReachMelee/Follow when classicRaidMechanics is enabled)
    if (closeToHazard)
    {
        const Action* lastExecutedAction = ai->GetLastExecutedAction(BotState::BOT_STATE_COMBAT);
        if (lastExecutedAction)
        {
            if (sPlayerbotAIConfig.classicRaidMechanics)
            {
                if (dynamic_cast<const MoveAwayFromHazard*>(lastExecutedAction) ||
                    dynamic_cast<const MoveAwayFromCreature*>(lastExecutedAction))
                {
                    closeToHazard = false;
                }
            }
            else if (dynamic_cast<const MovementAction*>(lastExecutedAction))
            {
                closeToHazard = false;
            }
        }
    }

    return closeToHazard;
}

bool CloseToHazardTrigger::IsHazardValid(const ObjectGuid& hazzardGuid)
{
    if (hazzardGuid.IsGameObject())
    {
        return ai->GetGameObject(hazzardGuid) != nullptr;
    }
    else if (hazzardGuid.IsCreature())
    {
        return ai->GetCreature(hazzardGuid) != nullptr;
    }

    return false;
}

float CloseToHazardTrigger::GetDistanceToHazard(const ObjectGuid& hazzardGuid)
{
    if (hazzardGuid.IsGameObject())
    {
        GameObject* gameObjectHazard = ai->GetGameObject(hazzardGuid);
        if (gameObjectHazard)
        {
            return bot->GetDistance(gameObjectHazard) + gameObjectHazard->GetObjectBoundingRadius();
        }
    }
    else if (hazzardGuid.IsCreature())
    {
        Creature* creatureHazard = ai->GetCreature(hazzardGuid);
        if (creatureHazard)
        {
            return bot->GetDistance(creatureHazard, true, DIST_CALC_COMBAT_REACH);
        }
    }

    return 99999999.0f;
}

std::list<ObjectGuid> CloseToGameObjectHazardTrigger::GetPossibleHazards()
{
    // This game objects have a maximum range equal to the sight distance on config file (default 60 yards)
    return AI_VALUE2(std::list<ObjectGuid>, "nearest game objects no los", gameObjectID);
}

std::list<ObjectGuid> CloseToCreatureHazardTrigger::GetPossibleHazards()
{
    std::list<ObjectGuid> possibleHazards;

    std::list<Unit*> creatures;
    MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, creatureID, hazardRadius);
    MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(creatures, u_check);
    Cell::VisitAllObjects(bot, searcher, hazardRadius, ai::IsInParallelBotSense());
    for (Unit* unit : creatures)
    {
        possibleHazards.push_back(unit->GetObjectGuid());
    }

    return possibleHazards;
}

bool CloseToCreatureHazardTrigger::IsHazardValid(const ObjectGuid& hazzardGuid)
{
    Creature* creatureHazard = ai->GetCreature(hazzardGuid);
    if (creatureHazard)
    {
        // Check if the creature is not targeting the bot
        if (!creatureHazard->GetVictim() || (creatureHazard->GetVictim()->GetObjectGuid() != bot->GetObjectGuid()))
        {
            return true;
        }
    }

    return false;
}

std::list<ObjectGuid> CloseToHostileCreatureHazardTrigger::GetPossibleHazards()
{
    std::list<ObjectGuid> possibleHazards;
    std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");

    for (const ObjectGuid& attackerGuid : attackers)
    {
        Creature* attacker = ai->GetCreature(attackerGuid);
        if (attacker && attacker->GetEntry() == creatureID)
        {
            possibleHazards.push_back(attackerGuid);
        }
    }

    return possibleHazards;
}

bool CloseToCreatureTrigger::IsActive()
{
    // If the bot is ready
    if (bot->IsInWorld() && !bot->IsBeingTeleported())
    {
        AiObjectContext* context = ai->GetAiObjectContext();

        // Iterate through the near creatures
        std::list<Unit*> creatures;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, creatureID, range);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(creatures, u_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        for (Unit* unit : creatures)
        {
            Creature* creature = (Creature*)unit;
            if (creature && creature->IsAlive())
            {
                // Check if the bot is not being targeted by the creature, unless we don't care
                if ((!creature->GetVictim() || (creature->GetVictim()->GetObjectGuid() != bot->GetObjectGuid())) || ignoreVictim)
                {
                    // See if the creature is within the specified distance
                    if (bot->IsWithinDist(creature, range))
                    {
                        return true;
                    }
                }
            }
        }
    }

    return false;
}

bool CloseToSpecificCreaturesTrigger::IsActive()
{
    // If the bot is ready
    if (bot->IsInWorld() && !bot->IsBeingTeleported())
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        std::set<uint32>&creatureIDList = AI_VALUE(std::set<uint32>&, "avoid creature list");
        // Check if any of the creatures listed is nearby
        float range = 8.0f;
        for (uint32 creatureToCheck : creatureIDList)
        {
            // Iterate through the near creatures
            std::list<Unit*> creatures;
            MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, creatureToCheck, range);
            MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(creatures, u_check);
            Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
            for (Unit* unit : creatures)
            {
                Creature* creature = (Creature*)unit;
                if (creature && creature->IsAlive())
                {
                    // Check if the bot is not being targeted by the creature, unless we don't care
                    if ((!creature->GetVictim() || (creature->GetVictim()->GetObjectGuid() != bot->GetObjectGuid())) || ignoreVictim)
                    {
                        // See if the creature is within the specified distance
                        if (bot->IsWithinDist(creature, range))
                        {
                            return true;
                        }
                    }
                }
            }
        }

    }

    return false;
}

bool ItemReadyTrigger::IsActive()
{
    // Check if the bot has the item or if it has cheats enabled
    if (bot->HasItemCount(itemID, 1) || ai->HasCheat(BotCheatMask::item))
    {
        const ItemPrototype* proto = sObjectMgr.GetItemPrototype(itemID);
        if (proto)
        {
            // Check if the item is in cooldown
            bool inCooldown = false;
            for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
            {
                if (proto->Spells[i].SpellTrigger != ITEM_SPELLTRIGGER_ON_USE)
                {
                    continue;
                }

                const uint32 spellID = proto->Spells[i].SpellId;
                if (spellID > 0)
                {
                    if (!sServerFacade.IsSpellReady(bot, spellID) ||
                        !sServerFacade.IsSpellReady(bot, spellID, itemID))
                    {
                        inCooldown = true;
                        break;
                    }
                }
            }

            return !inCooldown;
        }
    }

    return false;
}

bool ItemBuffReadyTrigger::IsActive()
{
    if (!bot->HasAura(buffID))
    {
        return ItemReadyTrigger::IsActive();
    }

    return false;
}