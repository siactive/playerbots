#include "playerbot/playerbot.h"
#include "OnyxiasLairDungeonStrategies.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Maps/BotSenseState.h"
#include "Maps/MapManager.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"

#include <cmath>

using namespace ai;

namespace
{
    struct WhelpPitGameObjectCheck
    {
        float x;
        float y;
        float range;

        bool operator()(GameObject* go) const
        {
            if (!go || !go->GetGOInfo())
                return false;

            uint32 const entry = go->GetEntry();
            if (entry != OnyxiasLair::GO_WHELP_SPAWNER && entry != OnyxiasLair::GO_ONYXIA_EGG)
                return false;

            float const dx = go->GetPositionX() - x;
            float const dy = go->GetPositionY() - y;
            return (dx * dx + dy * dy) <= (range * range);
        }
    };
}

namespace ai::OnyxiasLair
{
    Creature* FindOnyxia(PlayerbotAI* ai)
    {
        if (!ai)
            return nullptr;

        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || !bot->GetMap())
            return nullptr;

        AiObjectContext* context = ai->GetAiObjectContext();
        if (Unit* cur = ai->GetUnit(AI_VALUE(ObjectGuid, "current target")))
        {
            if (cur->GetEntry() == NPC_ONYXIA && sServerFacade.IsAlive(cur))
                return static_cast<Creature*>(cur);
        }

        const std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            if (Unit* unit = ai->GetUnit(guid))
            {
                if (unit->GetEntry() == NPC_ONYXIA && sServerFacade.IsAlive(unit))
                    return static_cast<Creature*>(unit);
            }
        }

        std::list<Unit*> creatures;
        MaNGOS::AllCreaturesOfEntryInRangeCheck check(bot, NPC_ONYXIA, 150.0f);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(creatures, check);
        Cell::VisitAllObjects(bot, searcher, 150.0f, ai::IsInParallelBotSense());

        for (Unit* unit : creatures)
        {
            if (unit && unit->IsInWorld() && sServerFacade.IsAlive(unit))
                return static_cast<Creature*>(unit);
        }

        return nullptr;
    }

    Creature* FindNearestWhelp(PlayerbotAI* ai, float maxRange)
    {
        if (!ai)
            return nullptr;

        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || !bot->GetMap())
            return nullptr;

        Creature* best = nullptr;
        float bestDist = maxRange + 1.0f;

        AiObjectContext* context = ai->GetAiObjectContext();
        const std::list<ObjectGuid> attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
        for (ObjectGuid const& guid : attackers)
        {
            if (Creature* creature = ai->GetCreature(guid))
            {
                if (creature->GetEntry() == NPC_ONYXIA_WHELP && sServerFacade.IsAlive(creature))
                {
                    float const dist = sServerFacade.GetDistance2d(bot, creature);
                    if (dist <= maxRange && dist < bestDist)
                    {
                        bestDist = dist;
                        best = creature;
                    }
                }
            }
        }

        if (best)
            return best;

        std::list<Unit*> creatures;
        MaNGOS::AllCreaturesOfEntryInRangeCheck check(bot, NPC_ONYXIA_WHELP, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(creatures, check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());

        for (Unit* unit : creatures)
        {
            if (!unit || !unit->IsInWorld() || !sServerFacade.IsAlive(unit))
                continue;

            float const dist = sServerFacade.GetDistance2d(bot, unit);
            if (dist <= maxRange && dist < bestDist)
            {
                bestDist = dist;
                best = static_cast<Creature*>(unit);
            }
        }

        return best;
    }

    bool IsOnyxiaAirborne(Unit const* boss)
    {
        if (!boss)
            return false;

        return boss->HasAura(SPELL_DRAGON_HOVER) ||
               boss->HasAura(SPELL_PACIFY_SELF) ||
               boss->GetPositionZ() > -80.0f;
    }

    bool IsOnyxiaPhase2(Unit const* boss)
    {
        if (!boss)
            return false;

        if (IsOnyxiaAirborne(boss))
            return true;

        float const hp = boss->GetHealthPercent();
        return hp <= 65.0f && hp > 40.0f && !boss->GetVictim() && !boss->GetSelectionGuid();
    }

    bool IsMainTankForOnyxia(PlayerbotAI* ai, Player const* bot, Unit const* boss)
    {
        if (!ai || !bot || !boss || !ai->IsTank(const_cast<Player*>(bot)))
            return false;

        Unit const* victim = boss->GetVictim();
        if (victim == bot)
            return true;

        if (victim && victim->IsPlayer())
        {
            Player* victimPlayer = const_cast<Player*>(static_cast<Player const*>(victim));
            if (sServerFacade.IsAlive(victimPlayer) && PlayerbotAI::IsTank(victimPlayer))
                return false;
        }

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
                if (mt->IsInWorld() && mt->GetMapId() == bot->GetMapId() &&
                    mt->GetInstanceId() == bot->GetInstanceId() && sServerFacade.IsAlive(mt))
                    return false;
            }
        }

        Player const* lowestGuidTank = bot;
        for (Group::MemberSlot const& slot : group->GetMemberSlots())
        {
            Player* member = sObjectMgr.GetPlayer(slot.guid);
            if (!member || !member->IsInWorld() || member->IsBeingTeleported())
                continue;

            if (member->GetMapId() != bot->GetMapId() || member->GetInstanceId() != bot->GetInstanceId())
                continue;

            if (!sServerFacade.IsAlive(member) || !PlayerbotAI::IsTank(member))
                continue;

            if (member->GetObjectGuid() < lowestGuidTank->GetObjectGuid())
                lowestGuidTank = member;
        }

        return lowestGuidTank == bot;
    }

    bool IsDeepBreathSpell(uint32 spellId)
    {
        switch (spellId)
        {
            case 17086:
            case 18351:
            case 18576:
            case 18609:
            case 18564:
            case 18584:
            case 18596:
            case 18617:
                return true;
            default:
                return false;
        }
    }

    uint32 GetActiveDeepBreathSpellId(Unit const* boss)
    {
        if (!boss)
            return 0;

        if (Spell const* genericSpell = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        {
            if (genericSpell->getState() != SPELL_STATE_FINISHED && genericSpell->m_spellInfo &&
                IsDeepBreathSpell(genericSpell->m_spellInfo->Id))
                return genericSpell->m_spellInfo->Id;
        }

        if (Spell const* channeledSpell = boss->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
        {
            if (channeledSpell->getState() != SPELL_STATE_FINISHED && channeledSpell->m_spellInfo &&
                IsDeepBreathSpell(channeledSpell->m_spellInfo->Id))
                return channeledSpell->m_spellInfo->Id;
        }

        return 0;
    }

    bool IsCastingBellowingRoar(Unit const* boss)
    {
        if (!boss)
            return false;

        if (Spell const* genericSpell = boss->GetCurrentSpell(CURRENT_GENERIC_SPELL))
        {
            if (genericSpell->getState() != SPELL_STATE_FINISHED && genericSpell->m_spellInfo &&
                genericSpell->m_spellInfo->Id == SPELL_BELLOWING_ROAR)
                return true;
        }

        return false;
    }

    void GetBreathLinePoints(PlayerbotAI* ai, Unit const* boss, float& ax, float& ay, float& bx, float& by)
    {
        ax = boss ? boss->GetPositionX() : 0.0f;
        ay = boss ? boss->GetPositionY() : 0.0f;
        bx = CENTER_X;
        by = CENTER_Y;

        if (!ai || !ai->GetBot() || !ai->GetBot()->IsInWorld())
            return;

        std::list<Unit*> triggers;
        MaNGOS::AllCreaturesOfEntryInRangeCheck check(ai->GetBot(), NPC_ONYXIA_TRIGGER, 120.0f);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(triggers, check);
        Cell::VisitAllObjects(ai->GetBot(), searcher, 120.0f, ai::IsInParallelBotSense());

        if (!triggers.empty())
        {
            if (Unit* trig = triggers.front())
            {
                bx = trig->GetPositionX();
                by = trig->GetPositionY();
            }
        }
    }

    float GetPerpendicularDistToLine(float px, float py, float ax, float ay, float bx, float by, float fallbackOrient)
    {
        float dx = bx - ax;
        float dy = by - ay;
        float len = std::hypot(dx, dy);
        if (len < 3.0f)
        {
            dx = std::cos(fallbackOrient);
            dy = std::sin(fallbackOrient);
            len = 1.0f;
        }

        float const ux = dx / len;
        float const uy = dy / len;
        return std::fabs((px - ax) * (-uy) + (py - ay) * ux);
    }

    bool IsInHeatedGroundTunnel(float x)
    {
        return x < TUNNEL_HEATED_GROUND_X;
    }

    bool IsNearWhelpPit(Player const* bot, float x, float y)
    {
        if (y < SAFE_MIN_Y || y > SAFE_MAX_Y)
            return true;

        if (!bot || !bot->IsInWorld() || !bot->GetMap())
            return false;

        GameObjectList gos;
        WhelpPitGameObjectCheck check{ x, y, 8.0f };
        MaNGOS::GameObjectListSearcher<WhelpPitGameObjectCheck> searcher(gos, check);
        Cell::VisitGridObjects(x, y, bot->GetMap(), searcher, 10.0f, ai::IsInParallelBotSense());
        return !gos.empty();
    }

    float GetAngleDiff(float a, float b)
    {
        float diff = std::fabs(MapManager::NormalizeOrientation(a - b));
        if (diff > M_PI_F)
            diff = 2.0f * M_PI_F - diff;
        return diff;
    }

    bool IsInOnyxiaFrontCone(Unit const* boss, float x, float y)
    {
        if (!boss)
            return false;

        float const dx = x - boss->GetPositionX();
        float const dy = y - boss->GetPositionY();
        float const dist2d = std::hypot(dx, dy);
        if (dist2d > 32.0f || dist2d < 0.5f)
            return false;

        float const angleToPoint = std::atan2(dy, dx);
        return GetAngleDiff(angleToPoint, boss->GetOrientation()) < 0.90f;
    }

    bool IsInOnyxiaRearCone(Unit const* boss, float x, float y)
    {
        if (!boss)
            return false;

        float const dx = x - boss->GetPositionX();
        float const dy = y - boss->GetPositionY();
        float const dist2d = std::hypot(dx, dy);
        if (dist2d > 22.0f || dist2d < 0.5f)
            return false;

        float const angleToPoint = std::atan2(dy, dx);
        return GetAngleDiff(angleToPoint, boss->GetOrientation() + M_PI_F) < 0.90f;
    }
}

void OnyxiasLairDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "start onyxia fight",
        NextAction::array(0, new NextAction("enable onyxia fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));
}

void OnyxiasLairDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "raid resistance gear ready",
        NextAction::array(0, new NextAction("equip upgrades", 90.0f), NULL)));
}

void OnyxiasLairDungeonStrategy::OnStrategyAdded(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid enter"), true);
    }
}

void OnyxiasLairDungeonStrategy::OnStrategyRemoved(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid leave"), true);
    }
}

float OnyxiaCombatMultiplier::GetValue(Action* action)
{
    if (!action || !bot->IsInWorld() || bot->IsBeingTeleported())
        return 1.0f;

    std::string const& name = action->getName();
    if (name == "set behind" || name == "flee" || name == "runaway")
        return 0.0f;

    if (name == "move out of enemy contact")
    {
        AiObjectContext* context = ai->GetAiObjectContext();
        Unit* curTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (curTarget && curTarget->GetEntry() == OnyxiasLair::NPC_ONYXIA)
            return 0.0f;
    }

    if (!ai->IsRanged(bot) && (name == "reach melee" || name == "melee" || name == "attack"))
    {
        if (Creature* boss = OnyxiasLair::FindOnyxia(ai))
        {
            if (OnyxiasLair::IsOnyxiaPhase2(boss))
            {
                AiObjectContext* context = ai->GetAiObjectContext();
                Unit* curTarget = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
                if (!curTarget || curTarget->GetEntry() == OnyxiasLair::NPC_ONYXIA)
                    return 0.0f;
            }
        }
    }

    return 1.0f;
}

void OnyxiaFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "onyxia deep breath",
        NextAction::array(0, new NextAction("onyxia dodge deep breath", 98.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "onyxia phase 3 taunt",
        NextAction::array(0, new NextAction("onyxia phase 3 taunt", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "onyxia fear counter",
        NextAction::array(0, new NextAction("onyxia fear counter", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "onyxia phase 1 tank position",
        NextAction::array(0, new NextAction("onyxia phase 1 tank position", 93.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "onyxia flank position",
        NextAction::array(0, new NextAction("onyxia flank position", 92.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "onyxia whelp focus",
        NextAction::array(0, new NextAction("onyxia whelp focus", 91.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "onyxia fireball spread",
        NextAction::array(0, new NextAction("onyxia fireball spread", 88.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 85.0f), NULL)));
}

void OnyxiaFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end onyxia fight",
        NextAction::array(0, new NextAction("disable onyxia fight strategy", 100.0f), NULL)));
}

void OnyxiaFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end onyxia fight",
        NextAction::array(0, new NextAction("disable onyxia fight strategy", 100.0f), NULL)));
}

void OnyxiaFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "onyxia deep breath",
        NextAction::array(0, new NextAction("onyxia dodge deep breath", 98.0f), NULL)));
}

void OnyxiaFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new OnyxiaCombatMultiplier(ai));
}
