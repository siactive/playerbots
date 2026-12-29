#include "playerbot/playerbot.h"
#include "RuinsOfAhnqirajDungeonStrategies.h"
#include "playerbot/strategy/actions/GenericSpellActions.h"
#include "playerbot/strategy/actions/DungeonActions.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Maps/MapManager.h"
#include "Spells/SpellMgr.h"
#include "Spells/SpellAuras.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/AiObjectContext.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

#include <cmath>

using namespace ai;

namespace
{
    constexpr uint32 AQ20_ENC_NOT_STARTED = 0;
    constexpr uint32 AQ20_ENC_IN_PROGRESS = 1;
    constexpr uint32 AQ20_ENC_FAIL        = 2;
    constexpr uint32 AQ20_ENC_DONE        = 3;

    struct Aq20GameObjectCheck
    {
        WorldObject const* center;
        uint32 entry;
        float range;

        bool operator()(GameObject* go) const
        {
            if (!go || !go->GetGOInfo() || go->GetEntry() != entry)
                return false;
            if (!sServerFacade.isSpawned(go))
                return false;
            return center->IsWithinDistInMap(go, range);
        }
    };

    struct Aq20DynamicObjectCheck
    {
        WorldObject const* center;
        uint32 spellId;
        float range;

        bool operator()(DynamicObject* dyn) const
        {
            if (!dyn || dyn->GetSpellId() != spellId)
                return false;
            return center->IsWithinDistInMap(dyn, range);
        }
    };

    bool IsSafeAttackAction(Action* action)
    {
        if (!action)
            return true;

        std::string const& name = action->getName();
        if (name == "follow" || name == "flee" || name == "stay" || name == "runaway" ||
            name == "reach party member to heal" || name == "reach party member for totem" ||
            name.rfind("move away", 0) == 0 || name.rfind("enable ", 0) == 0 || name.rfind("disable ", 0) == 0 ||
            name.rfind("kurinnaxx ", 0) == 0 || name.rfind("rajaxx ", 0) == 0 ||
            name.rfind("moam ", 0) == 0 || name.rfind("buru ", 0) == 0 ||
            name.rfind("ayamiss ", 0) == 0 || name.rfind("ossirian ", 0) == 0 ||
            name.rfind("aq20 ", 0) == 0)
        {
            return true;
        }

        if (dynamic_cast<CastHealingSpellAction*>(action) ||
            dynamic_cast<CastCureSpellAction*>(action) ||
            dynamic_cast<CurePartyMemberAction*>(action) ||
            dynamic_cast<CastBuffSpellAction*>(action))
        {
            return true;
        }

        if (action->getThreatType() == ActionThreatType::ACTION_THREAT_NONE)
        {
            // Non-threat utility/item/heal/movement actions except direct offensive/attack commands
            if (name != "attack" && name != "melee" && name != "shoot" && name != "auto shot" &&
                name != "pet attack" && name != "reach melee" && name != "reach spell" && name != "set behind")
            {
                CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action);
                if (!spellAction)
                    return true;
                SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellAction->GetSpellID());
                if (!spellInfo || IsPositiveSpell(spellInfo))
                    return true;
            }
        }

        return false;
    }

    bool IsDirectOffensiveAction(Action* action)
    {
        if (!action || IsSafeAttackAction(action))
            return false;

        std::string const& name = action->getName();
        if (name == "melee" || name == "attack" || name == "reach melee" || name == "reach spell" ||
            name == "set behind" || name == "shoot" || name == "auto shot" ||
            name == "shoot bow" || name == "shoot gun" || name == "shoot crossbow" ||
            name == "throw" || name == "pet attack")
        {
            return true;
        }

        if (CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action))
        {
            SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellAction->GetSpellID());
            if (spellInfo && IsPositiveSpell(spellInfo))
                return false;
            return true;
        }

        return false;
    }

    Unit* ResolveTargetUnit(PlayerbotAI* ai, Action* /*action*/)
    {
        if (!ai)
            return nullptr;

        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld())
            return nullptr;

        if (Unit* victim = bot->GetVictim())
        {
            if (victim->IsInWorld() && sServerFacade.IsAlive(victim))
                return victim;
        }

        if (ObjectGuid const selGuid = bot->GetSelectionGuid())
        {
            if (Unit* selected = ai->GetUnit(selGuid))
            {
                if (selected->IsInWorld() && sServerFacade.IsAlive(selected) && selected != bot)
                    return selected;
            }
        }

        return nullptr;
    }

    bool BotKnowsSpellOfSchool(Player const* bot, uint32 schoolMask)
    {
        if (!bot || !schoolMask)
            return false;

        for (auto const& pair : bot->GetSpellMap())
        {
            if (pair.second.disabled || pair.second.state == PLAYERSPELL_REMOVED)
                continue;

            SpellEntry const* info = sServerFacade.LookupSpellInfo(pair.first);
            if (!info || info->DmgClass != SPELL_DAMAGE_CLASS_MAGIC || IsPositiveSpell(info))
                continue;

            bool hasDirectOrDotDamage = false;
            for (uint8 i = 0; i < MAX_EFFECT_INDEX; ++i)
            {
                if (info->Effect[i] == SPELL_EFFECT_SCHOOL_DAMAGE ||
                    (info->Effect[i] == SPELL_EFFECT_APPLY_AURA && info->EffectApplyAuraName[i] == SPELL_AURA_PERIODIC_DAMAGE))
                {
                    hasDirectOrDotDamage = true;
                    break;
                }
            }
            if (!hasDirectOrDotDamage)
                continue;

            if ((GetSpellSchoolMask(info) & schoolMask) != 0)
                return true;
        }

        return false;
    }

    uint32 GetEquippedWandSchoolMask(Player const* bot)
    {
        if (!bot)
            return 0;

        Item const* ranged = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
        if (!ranged || !ranged->GetProto())
            return 0;

        ItemPrototype const* proto = ranged->GetProto();
        if (proto->SubClass != ITEM_SUBCLASS_WEAPON_WAND)
            return 0;

        uint32 mask = 0;
        for (uint8 i = 0; i < MAX_ITEM_PROTO_DAMAGES; ++i)
        {
            if (proto->Damage[i].DamageMax > 0.0f && proto->Damage[i].DamageType < MAX_SPELL_SCHOOL)
                mask |= (1u << proto->Damage[i].DamageType);
        }
        return mask;
    }
}

namespace ai::RuinsOfAhnqiraj
{
    bool IsAq20ProgressionEntryLocked(uint32 entry, InstanceData const* inst)
    {
        if (!sPlayerbotAIConfig.classicRaidMechanics || !inst)
            return false;

        // Exclude friendly / trigger NPCs from hostile boss progression targets
        if (entry == NPC_GENERAL_ANDOROV || entry == NPC_KALDOREI_ELITE ||
            entry == NPC_OSSIRIAN_TRIGGER || entry == NPC_BURU_EGG_TRIGGER)
            return true;

        // Rajaxx & wave officers require Kurinnaxx defeated first
        if (entry == NPC_RAJAXX || IsRajaxxOfficerEntry(entry))
            return inst->GetData(TYPE_KURINNAXX) != AQ20_ENC_DONE;

        // Ossirian is gated last behind Kurinnaxx, Rajaxx, Moam, Buru, and Ayamiss
        if (entry == NPC_OSSIRIAN)
        {
            return inst->GetData(TYPE_KURINNAXX) != AQ20_ENC_DONE ||
                   inst->GetData(TYPE_RAJAXX) != AQ20_ENC_DONE ||
                   inst->GetData(TYPE_MOAM) != AQ20_ENC_DONE ||
                   inst->GetData(TYPE_BURU) != AQ20_ENC_DONE ||
                   inst->GetData(TYPE_AYAMISS) != AQ20_ENC_DONE;
        }

        return false;
    }

    bool ShouldHoldDungeonTravelForAq20Event(Player const* bot)
    {
        if (!sPlayerbotAIConfig.classicRaidMechanics || !bot || !bot->IsInWorld() ||
            bot->IsBeingTeleported() || bot->GetMapId() != MAP_RUINS_OF_AHNQIRAJ)
            return false;

        Map* map = bot->GetMap();
        InstanceData const* inst = map ? map->GetInstanceData() : nullptr;
        if (!inst)
            return false;

        if (inst->GetData(TYPE_RAJAXX) == AQ20_ENC_IN_PROGRESS)
            return true;

        // Hold during Andorov's ~17s intro march & dialogue between gossip click and TYPE_RAJAXX = IN_PROGRESS
        if (inst->GetData(TYPE_KURINNAXX) == AQ20_ENC_DONE && inst->GetData(TYPE_RAJAXX) != AQ20_ENC_DONE)
        {
            std::list<Unit*> units;
            MaNGOS::AllCreaturesOfEntryInRangeCheck check(const_cast<Player*>(bot), NPC_GENERAL_ANDOROV, 80.0f);
            MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, check);
            Cell::VisitAllObjects(const_cast<Player*>(bot), searcher, 80.0f, ai::IsInParallelBotSense());
            for (Unit* u : units)
            {
                if (u && u->IsAlive() &&
                    !u->HasFlag(UNIT_NPC_FLAGS, UNIT_NPC_FLAG_GOSSIP) &&
                    !u->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_NPC))
                {
                    return true;
                }
            }
        }

        return false;
    }

    bool IsRajaxxOfficerEntry(uint32 entry)
    {
        switch (entry)
        {
            case NPC_COLONEL_ZERRAN:
            case NPC_MAJOR_YEGGETH:
            case NPC_MAJOR_PAKKON:
            case NPC_CAPTAIN_DRENN:
            case NPC_CAPTAIN_XURREM:
            case NPC_CAPTAIN_QEEZ:
            case NPC_CAPTAIN_TUUBID:
                return true;
            default:
                return false;
        }
    }

    bool IsRajaxxWaveNpcEntry(uint32 entry)
    {
        return entry == NPC_RAJAXX || IsRajaxxOfficerEntry(entry) ||
               entry == NPC_QIRAJI_WARRIOR || entry == NPC_SWARMGUARD_NEEDLER;
    }

    bool IsAq20EnemyInCombat(PlayerbotAI* ai, uint32 entry)
    {
        if (!ai)
            return false;

        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != MAP_RUINS_OF_AHNQIRAJ)
            return false;

        if (Unit* victim = bot->GetVictim())
        {
            if (victim->GetEntry() == entry && sServerFacade.IsAlive(victim))
                return true;
        }

        if (ObjectGuid const selGuid = bot->GetSelectionGuid())
        {
            if (Unit* cur = ai->GetUnit(selGuid))
            {
                if (cur->GetEntry() == entry && sServerFacade.IsAlive(cur) && cur->IsInCombat())
                    return true;
            }
        }

        for (Unit* attacker : bot->getAttackers())
        {
            if (attacker && attacker->GetEntry() == entry && sServerFacade.IsAlive(attacker))
                return true;
        }

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck check(bot, entry, 100.0f);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, check);
        Cell::VisitAllObjects(bot, searcher, 100.0f, ai::IsInParallelBotSense());
        for (Unit* u : units)
        {
            if (u && u->IsInWorld() && sServerFacade.IsAlive(u) && u->IsInCombat())
                return true;
        }

        return false;
    }

    Creature* FindAq20Creature(PlayerbotAI* ai, uint32 entry, float maxRange)
    {
        if (!ai)
            return nullptr;

        Player* bot = ai->GetBot();
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != MAP_RUINS_OF_AHNQIRAJ)
            return nullptr;

        auto checkUnit = [entry](Unit* u) -> Creature*
        {
            if (u && u->IsCreature() && u->GetEntry() == entry && u->IsInWorld() && sServerFacade.IsAlive(u))
                return static_cast<Creature*>(u);
            return nullptr;
        };

        if (Creature* c = checkUnit(bot->GetVictim()))
            return c;

        if (ObjectGuid const selGuid = bot->GetSelectionGuid())
        {
            if (Creature* c = checkUnit(ai->GetUnit(selGuid)))
                return c;
        }

        for (Unit* attacker : bot->getAttackers())
        {
            if (Creature* c = checkUnit(attacker))
                return c;
        }

        float const scanRange = maxRange > 0.0f ? maxRange : 100.0f;
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck check(bot, entry, scanRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, check);
        Cell::VisitAllObjects(bot, searcher, scanRange, ai::IsInParallelBotSense());

        Creature* closest = nullptr;
        float bestDist = scanRange + 1.0f;
        for (Unit* u : units)
        {
            if (!u || !u->IsInWorld() || !sServerFacade.IsAlive(u))
                continue;
            float const d = sServerFacade.GetDistance2d(bot, u);
            if (d < bestDist)
            {
                bestDist = d;
                closest = static_cast<Creature*>(u);
            }
        }
        return closest;
    }

    std::list<Creature*> FindAq20AliveCreatures(Player* bot, uint32 entry, float maxRange)
    {
        std::list<Creature*> result;
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != MAP_RUINS_OF_AHNQIRAJ)
            return result;

        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck check(bot, entry, maxRange);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());

        for (Unit* u : units)
        {
            if (u && u->IsInWorld() && sServerFacade.IsAlive(u))
                result.push_back(static_cast<Creature*>(u));
        }

        return result;
    }

    std::list<GameObject*> FindAq20GameObjects(Player* bot, uint32 entry, float maxRange)
    {
        std::list<GameObject*> result;
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != MAP_RUINS_OF_AHNQIRAJ || !bot->GetMap())
            return result;

        Aq20GameObjectCheck check{ bot, entry, maxRange };
        MaNGOS::GameObjectListSearcher<Aq20GameObjectCheck> searcher(result, check);
        Cell::VisitGridObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());
        return result;
    }

    std::list<DynamicObject*> FindAq20DynamicObjects(Player* bot, uint32 spellId, float maxRange)
    {
        std::list<DynamicObject*> result;
        if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != MAP_RUINS_OF_AHNQIRAJ || !bot->GetMap())
            return result;

        Aq20DynamicObjectCheck check{ bot, spellId, maxRange };
        MaNGOS::DynamicObjectListSearcher<Aq20DynamicObjectCheck> searcher(result, check);
        Cell::VisitAllObjects(bot, searcher, maxRange, ai::IsInParallelBotSense());
        return result;
    }

    bool IsPrimaryAq20Tank(PlayerbotAI* ai, Player const* bot, Unit const* boss)
    {
        if (!ai || !bot || !ai->IsTank(const_cast<Player*>(bot)))
            return false;

        if (boss && boss->GetVictim() == bot)
            return true;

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
                    mt->GetMapId() == bot->GetMapId() && mt->GetInstanceId() == bot->GetInstanceId() &&
                    sServerFacade.IsAlive(mt))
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
            if (member->GetMapId() != bot->GetMapId() || member->GetInstanceId() != bot->GetInstanceId())
                continue;
            if (!sServerFacade.IsAlive(member) || !PlayerbotAI::IsTank(member))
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

    uint32 GetAuraStacksSafe(Unit const* unit, uint32 spellId)
    {
        if (!unit)
            return 0;

        SpellAuraHolder* holder = const_cast<Unit*>(unit)->GetSpellAuraHolder(spellId);
        return holder ? holder->GetStackAmount() : 0;
    }

    uint32 GetOssirianWeaknessSchoolMask(Unit const* boss)
    {
        if (!boss)
            return 0;

        if (boss->HasAura(SPELL_WEAKNESS_FIRE))
            return SPELL_SCHOOL_MASK_FIRE;
        if (boss->HasAura(SPELL_WEAKNESS_FROST))
            return SPELL_SCHOOL_MASK_FROST;
        if (boss->HasAura(SPELL_WEAKNESS_NATURE))
            return SPELL_SCHOOL_MASK_NATURE;
        if (boss->HasAura(SPELL_WEAKNESS_ARCANE))
            return SPELL_SCHOOL_MASK_ARCANE;
        if (boss->HasAura(SPELL_WEAKNESS_SHADOW))
            return SPELL_SCHOOL_MASK_SHADOW;
        return 0;
    }

    bool IsUnitBanished(Unit const* unit)
    {
        if (!unit)
            return false;

        return unit->HasAura(SPELL_BANISH_R1) ||
               unit->HasAura(SPELL_BANISH_R2) ||
               unit->HasAuraType(SPELL_AURA_MOD_UNATTACKABLE);
    }

    bool IsInFrontCone(Unit const* source, float x, float y, float maxDist, float halfAngleRad)
    {
        if (!source)
            return false;

        float const dx = x - source->GetPositionX();
        float const dy = y - source->GetPositionY();
        float const dist2d = std::hypot(dx, dy);
        if (dist2d > maxDist || dist2d < 0.5f)
            return false;

        float diff = std::fabs(MapManager::NormalizeOrientation(std::atan2(dy, dx) - source->GetOrientation()));
        if (diff > M_PI_F)
            diff = 2.0f * M_PI_F - diff;
        return diff < halfAngleRad;
    }
}

float RuinsOfAhnqirajAnubisathReflectMultiplier::GetValue(Action* action)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
        bot->IsBeingTeleported() || bot->GetMapId() != RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ)
    {
        return 1.0f;
    }

    // Evacuate Explode (< 12% HP or aura 25698): block melee chase back into blast radius
    std::string const& name = action->getName();
    if (name == "reach melee" || name == "melee" || name == "attack" || name == "set behind")
    {
        std::list<Creature*> guardians = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_ANUBISATH_GUARDIAN, 25.0f);
        for (Creature* g : guardians)
        {
            if ((g->GetHealthPercent() <= 12.0f || g->HasAura(RuinsOfAhnqiraj::SPELL_EXPLODE)) &&
                sServerFacade.GetDistance2d(bot, g) < 22.0f)
            {
                return 0.0f;
            }
        }
    }

    if (IsSafeAttackAction(action))
        return 1.0f;

    Unit* target = ResolveTargetUnit(ai, action);
    if (!target || target->GetEntry() != RuinsOfAhnqiraj::NPC_ANUBISATH_GUARDIAN || !sServerFacade.IsAlive(target))
        return 1.0f;

    uint32 reflectMask = 0;
    if (target->HasAura(RuinsOfAhnqiraj::SPELL_REFLECT_ARFR))
        reflectMask |= (SPELL_SCHOOL_MASK_FIRE | SPELL_SCHOOL_MASK_ARCANE);
    if (target->HasAura(RuinsOfAhnqiraj::SPELL_REFLECT_FSSH))
        reflectMask |= (SPELL_SCHOOL_MASK_SHADOW | SPELL_SCHOOL_MASK_FROST);

    if (!reflectMask)
        return 1.0f;

    CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action);
    if (name == "shoot" || (spellAction && spellAction->GetSpellID() == 5019))
    {
        uint32 const wandMask = GetEquippedWandSchoolMask(bot);
        if ((wandMask & reflectMask) != 0)
            return 0.0f;
        return 1.0f;
    }

    if (!spellAction)
        return 1.0f;

    SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellAction->GetSpellID());
    if (!spellInfo || IsPositiveSpell(spellInfo) || spellInfo->DmgClass != SPELL_DAMAGE_CLASS_MAGIC)
        return 1.0f;

    if ((GetSpellSchoolMask(spellInfo) & reflectMask) != 0)
        return 0.0f;

    return 1.0f;
}

void RuinsOfAhnqirajDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "start kurinnaxx fight",
        NextAction::array(0, new NextAction("enable kurinnaxx fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start rajaxx fight",
        NextAction::array(0, new NextAction("enable rajaxx fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start moam fight",
        NextAction::array(0, new NextAction("enable moam fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start buru fight",
        NextAction::array(0, new NextAction("enable buru fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start ayamiss fight",
        NextAction::array(0, new NextAction("enable ayamiss fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "start ossirian fight",
        NextAction::array(0, new NextAction("enable ossirian fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "aq20 anubisath explode",
        NextAction::array(0, new NextAction("aq20 anubisath explode evacuate", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "aq20 anubisath plague",
        NextAction::array(0, new NextAction("aq20 anubisath plague run out", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "aq20 anubisath meteor",
        NextAction::array(0, new NextAction("aq20 anubisath meteor stack", 91.0f), NULL)));
}

void RuinsOfAhnqirajDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "aq20 andorov start",
        NextAction::array(0, new NextAction("aq20 andorov start", 85.0f), NULL)));
}

void RuinsOfAhnqirajDungeonStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "aq20 anubisath explode",
        NextAction::array(0, new NextAction("aq20 anubisath explode evacuate", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "aq20 anubisath plague",
        NextAction::array(0, new NextAction("aq20 anubisath plague run out", 97.0f), NULL)));
}

void RuinsOfAhnqirajDungeonStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new RuinsOfAhnqirajAnubisathReflectMultiplier(ai));
}

void RuinsOfAhnqirajDungeonStrategy::OnStrategyAdded(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.classicRaidMechanics &&
        sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid enter"), true);
    }
}

void RuinsOfAhnqirajDungeonStrategy::OnStrategyRemoved(BotState state)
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

// --- Kurinnaxx ---

float KurinnaxxCombatMultiplier::GetValue(Action* action)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
        bot->IsBeingTeleported() || bot->GetMapId() != RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ)
    {
        return 1.0f;
    }

    std::string const& name = action->getName();
    if (name == "set behind")
        return 0.0f;

    // Debuffed MT with >= 3 Mortal Wound stacks holds off taunting while an OT holds boss
    if (ai->IsTank(bot) && RuinsOfAhnqiraj::GetAuraStacksSafe(bot, RuinsOfAhnqiraj::SPELL_MORTAL_WOUND) >= 3)
    {
        Creature* boss = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_KURINNAXX, 0.0f);
        if (boss && boss->GetVictim() && boss->GetVictim() != bot &&
            (name == "taunt" || name == "mocking blow" || name == "challenging shout" ||
             name == "growl" || name == "challenging roar"))
        {
            return 0.0f;
        }
    }

    return 1.0f;
}

void KurinnaxxFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "kurinnaxx sand trap",
        NextAction::array(0, new NextAction("kurinnaxx dodge sand trap", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "kurinnaxx tank swap",
        NextAction::array(0, new NextAction("kurinnaxx tank swap", 96.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "kurinnaxx flank position",
        NextAction::array(0, new NextAction("kurinnaxx flank position", 91.0f), NULL)));
}

void KurinnaxxFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end kurinnaxx fight",
        NextAction::array(0, new NextAction("disable kurinnaxx fight strategy", 100.0f), NULL)));
}

void KurinnaxxFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end kurinnaxx fight",
        NextAction::array(0, new NextAction("disable kurinnaxx fight strategy", 100.0f), NULL)));
}

void KurinnaxxFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "kurinnaxx sand trap",
        NextAction::array(0, new NextAction("kurinnaxx dodge sand trap", 99.0f), NULL)));
}

void KurinnaxxFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new KurinnaxxCombatMultiplier(ai));
}

// --- Rajaxx ---

float RajaxxCombatMultiplier::GetValue(Action* action)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
        bot->IsBeingTeleported() || bot->GetMapId() != RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ)
    {
        return 1.0f;
    }

    if (!IsDirectOffensiveAction(action))
        return 1.0f;

    Unit* target = ResolveTargetUnit(ai, action);
    if (target && target->HasAura(RuinsOfAhnqiraj::SPELL_SHIELD_OF_RAJAXX))
        return 0.0f;

    return 1.0f;
}

void RajaxxFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "rajaxx dodge lightning cloud",
        NextAction::array(0, new NextAction("rajaxx dodge lightning cloud", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "rajaxx heal andorov",
        NextAction::array(0, new NextAction("rajaxx heal andorov", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "rajaxx purge enlarge",
        NextAction::array(0, new NextAction("rajaxx purge enlarge", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "rajaxx target priority",
        NextAction::array(0, new NextAction("rajaxx target priority", 94.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "rajaxx wall tank",
        NextAction::array(0, new NextAction("rajaxx wall tank", 92.0f), NULL)));
}

void RajaxxFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end rajaxx fight",
        NextAction::array(0, new NextAction("disable rajaxx fight strategy", 100.0f), NULL)));
}

void RajaxxFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end rajaxx fight",
        NextAction::array(0, new NextAction("disable rajaxx fight strategy", 100.0f), NULL)));
}

void RajaxxFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "rajaxx dodge lightning cloud",
        NextAction::array(0, new NextAction("rajaxx dodge lightning cloud", 99.0f), NULL)));
}

void RajaxxFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new RajaxxCombatMultiplier(ai));
}

// --- Moam ---

float MoamCombatMultiplier::GetValue(Action* action)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
        bot->IsBeingTeleported() || bot->GetMapId() != RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ)
    {
        return 1.0f;
    }

    if (!IsDirectOffensiveAction(action))
        return 1.0f;

    Unit* target = ResolveTargetUnit(ai, action);
    if (!target)
        return 1.0f;

    if (target->GetEntry() == RuinsOfAhnqiraj::NPC_MANA_FIEND)
    {
        if (RuinsOfAhnqiraj::IsUnitBanished(target))
            return 0.0f;

        if (action->getName() == "shoot" && (GetEquippedWandSchoolMask(bot) & SPELL_SCHOOL_MASK_ARCANE) != 0)
            return 0.0f;

        if (CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action))
        {
            SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellAction->GetSpellID());
            if (spellInfo && spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC &&
                (GetSpellSchoolMask(spellInfo) & SPELL_SCHOOL_MASK_ARCANE) != 0)
            {
                return 0.0f;
            }
        }
    }
    else if (target->GetEntry() == RuinsOfAhnqiraj::NPC_MOAM && target->HasAura(RuinsOfAhnqiraj::SPELL_ENERGIZE))
    {
        std::list<Creature*> fiends = RuinsOfAhnqiraj::FindAq20AliveCreatures(bot, RuinsOfAhnqiraj::NPC_MANA_FIEND, 80.0f);
        for (Creature* f : fiends)
        {
            if (!RuinsOfAhnqiraj::IsUnitBanished(f))
                return 0.0f;
        }
    }

    return 1.0f;
}

void MoamFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "moam mana fiends",
        NextAction::array(0, new NextAction("moam mana fiends", 96.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "moam mana drain",
        NextAction::array(0, new NextAction("moam mana drain", 93.0f), NULL)));
}

void MoamFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end moam fight",
        NextAction::array(0, new NextAction("disable moam fight strategy", 100.0f), NULL)));
}

void MoamFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end moam fight",
        NextAction::array(0, new NextAction("disable moam fight strategy", 100.0f), NULL)));
}

void MoamFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new MoamCombatMultiplier(ai));
}

// --- Buru ---

float BuruCombatMultiplier::GetValue(Action* action)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
        bot->IsBeingTeleported() || bot->GetMapId() != RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ)
    {
        return 1.0f;
    }

    if (!IsDirectOffensiveAction(action))
        return 1.0f;

    Unit* target = ResolveTargetUnit(ai, action);
    if (!target)
        return 1.0f;

    Creature* buru = RuinsOfAhnqiraj::FindAq20Creature(ai, RuinsOfAhnqiraj::NPC_BURU, 100.0f);
    bool const phase1 = buru && buru->GetHealthPercent() >= 20.0f && !buru->HasAura(RuinsOfAhnqiraj::SPELL_BURU_TRANSFORM);

    auto isBlockedBuruPhase1Target = [&](Unit* u) -> bool
    {
        if (!phase1 || !u)
            return false;
        if (u->GetEntry() == RuinsOfAhnqiraj::NPC_BURU)
            return true;
        if (u->GetEntry() == RuinsOfAhnqiraj::NPC_BURU_EGG)
            return u->GetHealthPercent() <= 10.0f && buru->GetDistance(u) > 12.0f;
        return false;
    };

    // Phase 1: block all direct DPS on Buru and hold <= 10% Eggs until Buru is within <= 12y
    if (isBlockedBuruPhase1Target(target) || isBlockedBuruPhase1Target(bot->GetVictim()))
        return 0.0f;

    return 1.0f;
}

void BuruFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "buru fixate kite",
        NextAction::array(0, new NextAction("buru fixate kite", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "buru target priority",
        NextAction::array(0, new NextAction("buru target priority", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "buru creeping plague spread",
        NextAction::array(0, new NextAction("buru creeping plague spread", 90.0f), NULL)));
}

void BuruFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end buru fight",
        NextAction::array(0, new NextAction("disable buru fight strategy", 100.0f), NULL)));
}

void BuruFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end buru fight",
        NextAction::array(0, new NextAction("disable buru fight strategy", 100.0f), NULL)));
}

void BuruFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "buru fixate kite",
        NextAction::array(0, new NextAction("buru fixate kite", 99.0f), NULL)));
}

void BuruFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new BuruCombatMultiplier(ai));
}

// --- Ayamiss ---

float AyamissCombatMultiplier::GetValue(Action* action)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
        bot->IsBeingTeleported() || bot->GetMapId() != RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ)
    {
        return 1.0f;
    }

    std::string const& name = action->getName();
    if (name == "reach melee" || name == "melee" || name == "attack" || name == "set behind")
    {
        Unit* target = ResolveTargetUnit(ai, action);
        if (target && target->GetEntry() == RuinsOfAhnqiraj::NPC_AYAMISS &&
            (target->GetHealthPercent() > 70.0f || target->HasAuraType(SPELL_AURA_HOVER) || target->GetPositionZ() > 35.0f))
        {
            return 0.0f;
        }
    }

    return 1.0f;
}

void AyamissFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "ayamiss larva focus",
        NextAction::array(0, new NextAction("ayamiss larva focus", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ayamiss nr tank soak",
        NextAction::array(0, new NextAction("ayamiss nr tank soak", 94.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ayamiss swarmer aoe",
        NextAction::array(0, new NextAction("ayamiss swarmer aoe", 90.0f), NULL)));
}

void AyamissFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end ayamiss fight",
        NextAction::array(0, new NextAction("disable ayamiss fight strategy", 100.0f), NULL)));
}

void AyamissFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end ayamiss fight",
        NextAction::array(0, new NextAction("disable ayamiss fight strategy", 100.0f), NULL)));
}

void AyamissFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new AyamissCombatMultiplier(ai));
}

// --- Ossirian ---

float OssirianCombatMultiplier::GetValue(Action* action)
{
    if (!sPlayerbotAIConfig.classicRaidMechanics || !action || !bot || !bot->IsInWorld() ||
        bot->IsBeingTeleported() || bot->GetMapId() != RuinsOfAhnqiraj::MAP_RUINS_OF_AHNQIRAJ)
    {
        return 1.0f;
    }

    if (IsSafeAttackAction(action))
        return 1.0f;

    Unit* target = ResolveTargetUnit(ai, action);
    if (!target || target->GetEntry() != RuinsOfAhnqiraj::NPC_OSSIRIAN)
        return 1.0f;

    // Casters prefer matching active 25177..25183 school weakness when they know a spell in that school
    if (!ai->IsTank(bot) && !ai->IsHeal(bot))
    {
        uint32 const weaknessMask = RuinsOfAhnqiraj::GetOssirianWeaknessSchoolMask(target);
        if (weaknessMask && BotKnowsSpellOfSchool(bot, weaknessMask))
        {
            if (CastSpellAction* spellAction = dynamic_cast<CastSpellAction*>(action))
            {
                SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellAction->GetSpellID());
                if (spellInfo && spellInfo->DmgClass == SPELL_DAMAGE_CLASS_MAGIC &&
                    !IsPositiveSpell(spellInfo) &&
                    (GetSpellSchoolMask(spellInfo) & weaknessMask) == 0)
                {
                    return 0.2f;
                }
            }
        }
    }

    return 1.0f;
}

void OssirianFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "ossirian sand vortex",
        NextAction::array(0, new NextAction("ossirian dodge vortex", 99.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ossirian ot pickup",
        NextAction::array(0, new NextAction("ossirian ot pickup", 97.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ossirian click crystal",
        NextAction::array(0, new NextAction("ossirian click crystal", 96.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ossirian decurse",
        NextAction::array(0, new NextAction("ossirian decurse", 94.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ossirian kite crystal",
        NextAction::array(0, new NextAction("ossirian kite crystal", 93.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "ossirian weakness cast",
        NextAction::array(0, new NextAction("ossirian weakness cast", 88.0f), NULL)));
}

void OssirianFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end ossirian fight",
        NextAction::array(0, new NextAction("disable ossirian fight strategy", 100.0f), NULL)));
}

void OssirianFightStrategy::InitDeadTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "end ossirian fight",
        NextAction::array(0, new NextAction("disable ossirian fight strategy", 100.0f), NULL)));
}

void OssirianFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "ossirian sand vortex",
        NextAction::array(0, new NextAction("ossirian dodge vortex", 99.0f), NULL)));
}

void OssirianFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new OssirianCombatMultiplier(ai));
}
