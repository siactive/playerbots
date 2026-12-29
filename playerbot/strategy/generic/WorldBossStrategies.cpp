#include "playerbot/playerbot.h"
#include "WorldBossStrategies.h"
#include "playerbot/strategy/actions/GenericSpellActions.h"
#include "Maps/BotSenseState.h"
#include "Maps/MapManager.h"
#include "Spells/SpellMgr.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

#include <cmath>

using namespace ai;

namespace
{
    inline bool IsWorldBossZone(uint32 zoneId)
    {
        switch (zoneId)
        {
            case 4:   // Blasted Lands (Lord Kazzak)
            case 16:  // Azshara (Azuregos)
            case 10:  // Duskwood (Emerald Dragons)
            case 47:  // The Hinterlands (Emerald Dragons)
            case 331: // Ashenvale (Emerald Dragons)
            case 357: // Feralas (Emerald Dragons)
                return true;
            default:
                return false;
        }
    }

    inline bool PassesWorldBossZoneAndLevel(Player const* bot)
    {
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported())
            return false;

        if (!sPlayerbotAIConfig.disableBotOptimizations)
        {
            if (bot->GetLevel() < 55 || !IsWorldBossZone(bot->GetZoneId()))
                return false;
        }

        return true;
    }

    struct EmeraldDragonRangeCheck
    {
        WorldObject const* center;
        float range;

        bool operator()(Unit* unit) const
        {
            if (!unit || !unit->IsInWorld() || !unit->IsAlive() || !unit->IsInCombat())
                return false;

            if (!WorldBoss::IsEmeraldDragonEntry(unit->GetEntry()))
                return false;

            return center->IsWithinDistInMap(unit, range);
        }
    };
}

namespace ai::WorldBoss
{
    Creature* FindWorldBossInCombat(PlayerbotAI* ai, uint32 entry, float fallbackRange)
    {
        if (!ai)
            return nullptr;

        Player* bot = ai->GetBot();
        if (!PassesWorldBossZoneAndLevel(bot))
            return nullptr;

        AiObjectContext* context = ai->GetAiObjectContext();
        auto checkGuid = [ai, entry](ObjectGuid const& guid) -> Creature*
        {
            if (!guid)
                return nullptr;
            Creature* c = ai->GetCreature(guid);
            if (c && c->GetEntry() == entry && c->IsInWorld() && sServerFacade.IsAlive(c))
                return c;
            return nullptr;
        };

        if (Creature* c = checkGuid(AI_VALUE(ObjectGuid, "current target")))
            return c;

        if (Creature* c = checkGuid(AI_VALUE(ObjectGuid, "tank target")))
            return c;

        const std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            if (Creature* c = checkGuid(guid))
                return c;
        }

        if (fallbackRange > 0.0f && (bot->IsInCombat() || bot->GetGroup()) &&
            (sPlayerbotAIConfig.disableBotOptimizations || !bot->getAttackers().empty() || bot->GetGroup()))
        {
            std::list<Unit*> units;
            MaNGOS::AllCreaturesOfEntryInRangeCheck check(bot, entry, fallbackRange);
            MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, check);
            Cell::VisitAllObjects(bot, searcher, fallbackRange, ai::IsInParallelBotSense());

            Creature* closest = nullptr;
            float bestDist = fallbackRange + 1.0f;
            for (Unit* unit : units)
            {
                if (!unit || !unit->IsInWorld() || !sServerFacade.IsAlive(unit) || !unit->IsInCombat())
                    continue;

                float const dist = sServerFacade.GetDistance2d(bot, unit);
                if (dist < bestDist)
                {
                    bestDist = dist;
                    closest = static_cast<Creature*>(unit);
                }
            }
            return closest;
        }

        return nullptr;
    }

    Creature* FindEmeraldDragonInCombat(PlayerbotAI* ai, float fallbackRange)
    {
        if (!ai)
            return nullptr;

        Player* bot = ai->GetBot();
        if (!PassesWorldBossZoneAndLevel(bot))
            return nullptr;

        AiObjectContext* context = ai->GetAiObjectContext();
        auto checkGuid = [ai](ObjectGuid const& guid) -> Creature*
        {
            if (!guid)
                return nullptr;
            Creature* c = ai->GetCreature(guid);
            if (c && IsEmeraldDragonEntry(c->GetEntry()) && c->IsInWorld() && sServerFacade.IsAlive(c))
                return c;
            return nullptr;
        };

        if (Creature* c = checkGuid(AI_VALUE(ObjectGuid, "current target")))
            return c;

        if (Creature* c = checkGuid(AI_VALUE(ObjectGuid, "tank target")))
            return c;

        const std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            if (Creature* c = checkGuid(guid))
                return c;
        }

        if (fallbackRange > 0.0f && (bot->IsInCombat() || bot->GetGroup()) &&
            (sPlayerbotAIConfig.disableBotOptimizations || !bot->getAttackers().empty() || bot->GetGroup()))
        {
            std::list<Unit*> units;
            EmeraldDragonRangeCheck check{ bot, fallbackRange };
            MaNGOS::UnitListSearcher<EmeraldDragonRangeCheck> searcher(units, check);
            Cell::VisitAllObjects(bot, searcher, fallbackRange, ai::IsInParallelBotSense());

            Creature* closest = nullptr;
            float bestDist = fallbackRange + 1.0f;
            for (Unit* unit : units)
            {
                float const dist = sServerFacade.GetDistance2d(bot, unit);
                if (dist < bestDist)
                {
                    bestDist = dist;
                    closest = static_cast<Creature*>(unit);
                }
            }
            return closest;
        }

        return nullptr;
    }

    bool IsEquippedWand(Player const* bot)
    {
        if (!bot)
            return false;

        Item const* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
        if (!ranged || !ranged->GetProto())
            return false;

        return ranged->GetProto()->SubClass == ITEM_SUBCLASS_WEAPON_WAND;
    }

    bool IsCastingHarmfulMagicSpell(Unit const* caster)
    {
        if (!caster)
            return false;

        for (CurrentSpellTypes type : { CURRENT_GENERIC_SPELL, CURRENT_CHANNELED_SPELL })
        {
            if (Spell const* spell = caster->GetCurrentSpell(type))
            {
                if (spell->getState() != SPELL_STATE_FINISHED && spell->m_spellInfo &&
                    !IsPositiveSpell(spell->m_spellInfo) &&
                    spell->m_spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC)
                {
                    return true;
                }
            }
        }

        return false;
    }

    bool IsPrimaryWorldBossTank(PlayerbotAI* ai, Player const* bot)
    {
        if (!ai || !bot || !ai->IsTank(const_cast<Player*>(bot)))
            return false;

        Group const* group = bot->GetGroup();
        if (!group)
            return true;

        ObjectGuid const mtGuid = group->GetMainTankGuid();
        if (mtGuid)
        {
            if (mtGuid == bot->GetObjectGuid())
                return true;

            if (Player* mt = sObjectMgr.GetPlayer(mtGuid))
            {
                if (mt->IsInWorld() && !mt->IsBeingTeleported() &&
                    mt->GetMapId() == bot->GetMapId() && sServerFacade.IsAlive(mt))
                {
                    return false;
                }
            }
        }

        Player const* chosen = nullptr;
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || !member->IsInWorld() || member->IsBeingTeleported())
                continue;

            if (member->GetMapId() != bot->GetMapId() || !sServerFacade.IsAlive(member))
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

    float GetAngleDiff(float a, float b)
    {
        float diff = std::fabs(MapManager::NormalizeOrientation(a - b));
        if (diff > M_PI_F)
            diff = 2.0f * M_PI_F - diff;
        return diff;
    }

    bool IsInEmeraldDragonTailCone(Unit const* boss, float x, float y)
    {
        if (!boss)
            return false;

        float const dx = x - boss->GetPositionX();
        float const dy = y - boss->GetPositionY();
        float const dist2d = std::hypot(dx, dy);
        if (dist2d > 32.0f || dist2d < 0.5f)
            return false;

        float const angleToPoint = std::atan2(dy, dx);
        return GetAngleDiff(angleToPoint, boss->GetOrientation() + M_PI_F) < (M_PI_F / 3.0f);
    }

    bool IsInEmeraldDragonBreathCone(Unit const* boss, float x, float y)
    {
        if (!boss)
            return false;

        float const dx = x - boss->GetPositionX();
        float const dy = y - boss->GetPositionY();
        float const dist2d = std::hypot(dx, dy);
        if (dist2d > 32.0f || dist2d < 0.5f)
            return false;

        float const angleToPoint = std::atan2(dy, dx);
        return GetAngleDiff(angleToPoint, boss->GetOrientation()) < (M_PI_F / 4.0f);
    }
}

float WorldBossAzuregosReflectMultiplier::GetValue(Action* action)
{
    if (!action || !PassesWorldBossZoneAndLevel(bot))
        return 1.0f;

    std::string const& name = action->getName();
    if (name == "set behind")
    {
        if (WorldBoss::FindEmeraldDragonInCombat(ai, 50.0f) != nullptr)
            return 0.0f;
    }

    if (ai->IsTank(bot))
        return 1.0f;

    Creature* azuregos = WorldBoss::FindWorldBossInCombat(ai, WorldBoss::NPC_AZUREGOS, 0.0f);
    if (!azuregos || !azuregos->HasAura(WorldBoss::SPELL_AZUREGOS_REFLECT))
        return 1.0f;

    CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action);
    if (!spellAction)
        return 1.0f;

    if (dynamic_cast<CastHealingSpellAction*>(action) ||
        dynamic_cast<CastCureSpellAction*>(action) ||
        dynamic_cast<CurePartyMemberAction*>(action) ||
        dynamic_cast<CastBuffSpellAction*>(action) ||
        dynamic_cast<CastShootAction*>(action) ||
        dynamic_cast<CastPetSpellAction*>(action))
    {
        return 1.0f;
    }

    if (name == "shoot" || name == "azuregos reflect shoot" ||
        name == "auto shot" || name == "shoot bow" || name == "shoot gun" ||
        name == "shoot crossbow" || name == "throw" ||
        name == "mount" || name == "use id" || name == "item target")
    {
        return 1.0f;
    }

    if (action->getThreatType() == ActionThreatType::ACTION_THREAT_NONE)
        return 1.0f;

    uint32 const spellId = spellAction->GetSpellID();
    if (spellId)
    {
        SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellId);
        if (spellInfo)
        {
            if (IsPositiveSpell(spellInfo))
                return 1.0f;

            if (spellInfo->DmgClass != SPELL_DAMAGE_CLASS_MAGIC)
                return 1.0f;

            return 0.0f;
        }
    }

    if (ai->IsRanged(bot) && bot->getClass() != CLASS_HUNTER)
        return 0.0f;

    return 1.0f;
}

void WorldBossStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "kazzak recall pet",
        NextAction::array(0, new NextAction("kazzak recall pet", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "kazzak mark of kazzak",
        NextAction::array(0, new NextAction("kazzak decurse", 96.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "kazzak twisted reflection",
        NextAction::array(0, new NextAction("kazzak dispel twisted reflection", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "azuregos arcane vacuum",
        NextAction::array(0, new NextAction("azuregos tank reengage", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "dream fog too close",
        NextAction::array(0, new NextAction("move away from hazard", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "emerald dragon tail sweep",
        NextAction::array(0, new NextAction("emerald dragon flank", 90.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "azuregos spell reflect",
        NextAction::array(0, new NextAction("azuregos reflect shoot", ACTION_HIGH + 5), NULL)));
}

void WorldBossStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "kazzak recall pet",
        NextAction::array(0, new NextAction("kazzak recall pet", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "azuregos arcane vacuum",
        NextAction::array(0, new NextAction("azuregos tank reengage", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "dream fog too close",
        NextAction::array(0, new NextAction("move away from hazard", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "azuregos spell reflect",
        NextAction::array(0, new NextAction("azuregos reflect shoot", ACTION_HIGH + 5), NULL)));
}

void WorldBossStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new WorldBossAzuregosReflectMultiplier(ai));
}
