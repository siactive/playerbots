
#include "playerbot/playerbot.h"
#include "RtiValue.h"
#include "RtiTargetValue.h"
#include "Entities/Pet.h"

using namespace ai;

RtiValue::RtiValue(PlayerbotAI* ai)
    : ManualSetValue<std::string>(ai, "skull", "rti")
{
}

RtiCcValue::RtiCcValue(PlayerbotAI* ai)
    : ManualSetValue<std::string>(ai, "none", "rti cc")
{
}

bool RtiTargetValue::IsCcSpellValidForTarget(PlayerbotAI* ai, Unit* target, std::string const& spellName, bool checkCanCast)
{
    if (!ai || !target)
        return false;

    Player* bot = ai->GetBot();
    if (!bot || !bot->IsInWorld() || !target->IsInWorld() || bot->GetMapId() != target->GetMapId())
        return false;

    if (!sServerFacade.IsAlive(target) || sServerFacade.IsFriendlyTo(target, bot) || !ai->IsSafe(target))
        return false;

    if (target->HasBreakableByDamageCrowdControlAura() || target->IsPolymorphed() || sServerFacade.IsFrozen(target))
        return false;

    if (ai->HasAura("sap", target) ||
        ai->HasAura("gouge", target) ||
        ai->HasAura("shackle undead", target) ||
        ai->HasAura("hibernate", target) ||
        ai->HasAura("seduction", target) ||
        ai->HasAura("repentance", target) ||
        ai->HasAura("blind", target) ||
        ai->HasAura("scatter shot", target) ||
        ai->HasAura("wyvern sting", target) ||
        ai->HasAura("banish", target) ||
        ai->HasAura("entangling roots", target) ||
        ai->HasAura("scare beast", target))
        return false;

    uint32 const creatureType = target->GetCreatureType();
    if (spellName == "polymorph")
    {
        if (!target->IsPlayer() &&
            creatureType != CREATURE_TYPE_BEAST &&
            creatureType != CREATURE_TYPE_HUMANOID &&
            creatureType != CREATURE_TYPE_CRITTER)
            return false;
    }
    else if (spellName == "sap")
    {
        if (target->IsPlayer() || creatureType != CREATURE_TYPE_HUMANOID)
            return false;
    }
    else if (spellName == "shackle undead")
    {
        if (creatureType != CREATURE_TYPE_UNDEAD)
            return false;
    }
    else if (spellName == "banish")
    {
        if (creatureType != CREATURE_TYPE_DEMON && creatureType != CREATURE_TYPE_ELEMENTAL)
            return false;
    }
    else if (spellName == "hibernate")
    {
        if (creatureType != CREATURE_TYPE_BEAST && creatureType != CREATURE_TYPE_DRAGONKIN)
            return false;
    }
    else if (spellName == "seduction")
    {
        if (!target->IsPlayer() && creatureType != CREATURE_TYPE_HUMANOID)
            return false;
    }
    else if (spellName == "scare beast")
    {
        if (creatureType != CREATURE_TYPE_BEAST)
            return false;
    }
    else if (spellName == "turn undead")
    {
        if (creatureType != CREATURE_TYPE_UNDEAD)
            return false;
    }
    else if (spellName == "turn evil")
    {
        if (creatureType != CREATURE_TYPE_UNDEAD && creatureType != CREATURE_TYPE_DEMON)
            return false;
    }

    uint32 const spellid = ai->GetAiObjectContext()->GetValue<uint32>("spell id", spellName)->Get();
    if (!spellid)
        return false;

    SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellid);
    if (!spellInfo)
        return false;

    if (spellName == "seduction")
    {
        Pet* pet = bot->GetPet();
        if (!pet || !sServerFacade.IsAlive(pet) || pet->GetEntry() != 1863)
            return false;

        if (pet->IsNonMeleeSpellCasted(true, false, true) || !pet->IsSpellReady(spellid))
            return false;

        if (target->IsImmuneToSpell(spellInfo, false, EFFECT_MASK_ALL, pet))
            return false;

        if (!bot->IsWithinDistInMap(target, sPlayerbotAIConfig.sightDistance, false))
            return false;

        return !checkCanCast || ai->CanCastSpell(spellName, target, true, nullptr, false, true);
    }

    if (target->IsImmuneToSpell(spellInfo, false, EFFECT_MASK_ALL, bot))
        return false;

    if (spellName == "freezing trap")
    {
        if (SpellEntry const* freezeInfo = sServerFacade.LookupSpellInfo(3355))
        {
            if (target->IsImmuneToSpell(freezeInfo, false, EFFECT_MASK_ALL, bot))
                return false;
        }

        if (!bot->IsWithinDistInMap(target, sPlayerbotAIConfig.sightDistance, false))
            return false;

        return !checkCanCast || ai->CanCastSpell(spellName, bot, false, nullptr, false, true);
    }

    if (spellName == "sap")
    {
        if (bot->IsInCombat())
            return false;

        if (!bot->IsWithinDistInMap(target, sPlayerbotAIConfig.sightDistance, false))
            return false;

        if (!ai->HasAura("stealth", bot))
        {
            uint32 const stealthId = ai->GetAiObjectContext()->GetValue<uint32>("spell id", "stealth")->Get();
            return stealthId && sServerFacade.IsSpellReady(bot, stealthId);
        }

        return !checkCanCast || ai->CanCastSpell(spellName, target, true, nullptr, false, true);
    }

    return !checkCanCast || ai->CanCastSpell(spellName, target, true, nullptr, false, true);
}

CombatOrderTargetValue::CombatOrderTargetValue(PlayerbotAI* ai)
    : ManualSetValue<std::string>(ai, "", "combat order target")
{
}

class OrderCcCheck : public FindNonCcTargetStrategy
{
public:
    OrderCcCheck(PlayerbotAI* ai) : FindNonCcTargetStrategy(ai) {}
    virtual void CheckAttacker(Unit* attacker, ThreatManager* threatManager) override {}
    bool IsCc(Unit* attacker) { return IsCcTarget(attacker); }
};

Player* CombatOrderTargetValue::FindGroupMember(Player* bot, const std::string& name)
{
    Group* group = bot->GetGroup();
    if (!group || name.empty())
        return nullptr;

    std::string wanted = name;
    std::transform(wanted.begin(), wanted.end(), wanted.begin(), [](unsigned char c) { return (char)std::tolower(c); });

    for (Group::member_citerator itr = group->GetMemberSlots().begin(); itr != group->GetMemberSlots().end(); ++itr)
    {
        Player* member = sObjectMgr.GetPlayer(itr->guid);
        if (!member || !member->IsInWorld())
            continue;

        std::string memberName = member->GetName();
        std::transform(memberName.begin(), memberName.end(), memberName.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (memberName == wanted)
            return member;
    }

    return nullptr;
}

ObjectGuid CombatOrderTargetValue::FindTarget(PlayerbotAI* ai, bool lowestThreat)
{
    AiObjectContext* context = ai->GetAiObjectContext();
    const std::string order = context->GetValue<std::string>("combat order target")->Get();
    const size_t separator = order.find(':');
    if (separator == std::string::npos)
        return ObjectGuid();

    const std::string mode = order.substr(0, separator);
    Player* bot = ai->GetBot();
    Player* member = FindGroupMember(bot, order.substr(separator + 1));
    if (!member || member == bot || !sServerFacade.IsAlive(member) || !ai->IsSafe(member))
        return ObjectGuid();

    if (mode == "assist")
    {
        if (!member->IsInCombat())
            return ObjectGuid();

        ObjectGuid guid = member->GetVictim() ? member->GetVictim()->GetObjectGuid() : member->GetSelectionGuid();
        if (!guid)
            return ObjectGuid();

        const std::list<ObjectGuid>& possible = context->GetValue<std::list<ObjectGuid>>("possible targets no los")->Get();
        if (std::find(possible.begin(), possible.end(), guid) == possible.end())
            return ObjectGuid();

        Unit* unit = ai->GetUnit(guid);
        if (!unit || sServerFacade.UnitIsDead(unit) || !bot->IsWithinDistInMap(unit, sPlayerbotAIConfig.sightDistance, false))
            return ObjectGuid();

        return guid;
    }

    if (mode == "protect")
    {
        Unit* best = nullptr;
        float bestThreat = 0.0f;
        OrderCcCheck ccCheck(ai);
        std::list<ObjectGuid> attackers = context->GetValue<std::list<ObjectGuid>>("attackers")->Get();
        for (const ObjectGuid& guid : attackers)
        {
            Unit* unit = ai->GetUnit(guid);
            if (!unit || sServerFacade.UnitIsDead(unit) || unit->GetVictim() != member || ccCheck.IsCc(unit))
                continue;

            if (lowestThreat)
            {
                float threat = sServerFacade.GetThreatManager(unit).getThreat(bot);
                if (!best || threat < bestThreat)
                {
                    best = unit;
                    bestThreat = threat;
                }
            }
            else if (!best || unit->GetHealth() < best->GetHealth())
            {
                best = unit;
            }
        }

        return best ? best->GetObjectGuid() : ObjectGuid();
    }

    return ObjectGuid();
}
