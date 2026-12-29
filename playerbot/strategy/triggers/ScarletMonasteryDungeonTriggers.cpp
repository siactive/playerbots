#include "playerbot/playerbot.h"
#include "ScarletMonasteryDungeonTriggers.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Maps/InstanceData.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Groups/Group.h"
#include "Spells/Spell.h"

using namespace ai;

namespace
{
    bool IsSmGate(Player const* bot)
    {
        return bot && bot->IsInWorld() && !bot->IsBeingTeleported() && bot->GetMapId() == 189;
    }

    Creature* FindSmCreature(Player* bot, uint32 entry, float range, bool aliveOnly = true)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        std::list<Unit*> units;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, range);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(units, u_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        for (Unit* u : units)
        {
            if (u && (!aliveOnly || u->IsAlive()))
                return static_cast<Creature*>(u);
        }
        return nullptr;
    }

    bool IsSmUnitAttackable(Player const* bot, Unit const* target)
    {
        return target && target->IsAlive() &&
               !target->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_UNINTERACTIBLE | UNIT_FLAG_IMMUNE_TO_PLAYER | UNIT_FLAG_SPAWNING) &&
               !target->HasAura(642 /*Divine Shield*/) &&
               !target->HasAura(9438 /*Arcane Bubble*/) &&
               bot->CanAttack(target);
    }

    bool HasSmPartyMemberWithAura(Player* bot, std::initializer_list<uint32> auraIds, float maxRange)
    {
        if (!bot)
            return false;
        Group* group = bot->GetGroup();
        if (!group)
        {
            for (uint32 auraId : auraIds)
                if (bot->HasAura(auraId))
                    return true;
            return false;
        }
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || member->GetMap() != bot->GetMap() || !sServerFacade.IsAlive(member))
                continue;
            if (bot->GetDistance(member) > maxRange)
                continue;
            for (uint32 auraId : auraIds)
                if (member->HasAura(auraId))
                    return true;
        }
        return false;
    }

    bool CanSmDispelMagic(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_PRIEST && (bot->HasSpell(988) || bot->HasSpell(527))) ||
               (cls == CLASS_PALADIN && bot->HasSpell(4987));
    }

    bool CanSmPurgeEnemy(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_SHAMAN && (bot->HasSpell(8012) || bot->HasSpell(370))) ||
               (cls == CLASS_PRIEST && (bot->HasSpell(988) || bot->HasSpell(527)));
    }

    bool CanSmDecurse(Player const* bot)
    {
        uint8 const cls = bot->getClass();
        return (cls == CLASS_MAGE && bot->HasSpell(475)) ||
               (cls == CLASS_DRUID && bot->HasSpell(2782));
    }

    bool IsSmDoanBubbleOrDetonation(Creature const* doan)
    {
        if (!doan)
            return false;
        if (doan->HasAura(9438 /*Arcane Bubble*/))
            return true;
        if (Spell const* sp = doan->GetCurrentSpell(CURRENT_GENERIC_SPELL))
            return sp->m_spellInfo && (sp->m_spellInfo->Id == 9435 /*Detonation*/ || sp->m_spellInfo->Id == 9438 /*Arcane Bubble*/);
        return false;
    }

    bool IsSmHerodWhirlwinding(Creature const* herod)
    {
        if (!herod)
            return false;
        if (herod->HasAura(8989 /*Whirlwind*/))
            return true;
        if (Spell const* sp = herod->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
            if (sp->m_spellInfo && sp->m_spellInfo->Id == 8989)
                return true;
        if (Spell const* sp = herod->GetCurrentSpell(CURRENT_GENERIC_SPELL))
            if (sp->m_spellInfo && sp->m_spellInfo->Id == 8989)
                return true;
        return false;
    }
}

bool SmStartCathedralTrigger::IsActive()
{
    if (!IsSmGate(bot) || ai->HasStrategy("sm cathedral", BotState::BOT_STATE_COMBAT))
        return false;

    AiObjectContext* context = ai->GetAiObjectContext();
    std::list<ObjectGuid> const attackers = AI_VALUE(std::list<ObjectGuid>, "attackers");
    for (ObjectGuid const& guid : attackers)
    {
        Unit* u = ai->GetUnit(guid);
        if (u && (u->GetEntry() == 3976 || u->GetEntry() == 3977))
            return true;
    }
    return false;
}

bool SmEndCathedralTrigger::IsActive()
{
    if (!ai->HasStrategy("sm cathedral", BotState::BOT_STATE_COMBAT))
        return false;

    if (!IsSmGate(bot))
        return true;

    Map* map = bot->GetMap();
    InstanceData* inst = map ? map->GetInstanceData() : nullptr;
    if (inst)
    {
        uint32 const state = inst->GetData(1 /* TYPE_MOGRAINE_AND_WHITE_EVENT */);
        if (state == 1 /*IN_PROGRESS*/ || state == 4 /*SPECIAL*/)
            return false;
    }

    return !ai->IsStateActive(BotState::BOT_STATE_COMBAT);
}

bool SmDoanEvadeTrigger::IsActive()
{
    if (!IsSmGate(bot))
        return false;
    Creature* doan = FindSmCreature(bot, 6487, 55.0f);
    if (!doan || !IsSmDoanBubbleOrDetonation(doan))
        return false;
    bool const petNeedsRecall = bot->GetPet() && bot->GetPet()->IsAlive() &&
        bot->GetPet()->AI() && bot->GetPet()->AI()->GetReactState() != REACT_PASSIVE;
    return bot->GetDistance(doan) < 17.5f || petNeedsRecall;
}

bool SmDoanRestorePetTrigger::IsActive()
{
    if (!IsSmGate(bot))
        return false;
    Pet* pet = bot->GetPet();
    if (!pet || !pet->IsAlive() || !pet->AI() || pet->AI()->GetReactState() != REACT_PASSIVE)
        return false;
    Creature* doan = FindSmCreature(bot, 6487, 55.0f);
    return !doan || !IsSmDoanBubbleOrDetonation(doan);
}

bool SmDoanDispelTrigger::IsActive()
{
    if (!IsSmGate(bot) || !CanSmDispelMagic(bot))
        return false;
    return HasSmPartyMemberWithAura(bot, { 13323u /*Polymorph*/, 8988u /*Silence*/ }, 35.0f);
}

bool SmHerodEvadeTrigger::IsActive()
{
    if (!IsSmGate(bot))
        return false;
    Creature* herod = FindSmCreature(bot, 3975, 55.0f);
    if (!herod || !IsSmHerodWhirlwinding(herod))
        return false;
    bool const petNeedsRecall = bot->GetPet() && bot->GetPet()->IsAlive() &&
        bot->GetPet()->AI() && bot->GetPet()->AI()->GetReactState() != REACT_PASSIVE;
    return bot->GetDistance(herod) < 13.0f || petNeedsRecall;
}

bool SmHerodRestorePetTrigger::IsActive()
{
    if (!IsSmGate(bot))
        return false;
    Pet* pet = bot->GetPet();
    if (!pet || !pet->IsAlive() || !pet->AI() || pet->AI()->GetReactState() != REACT_PASSIVE)
        return false;
    Creature* herod = FindSmCreature(bot, 3975, 55.0f);
    return !herod || !IsSmHerodWhirlwinding(herod);
}

bool SmFairbanksInterruptTrigger::IsActive()
{
    if (!IsSmGate(bot))
        return false;
    Creature* fairbanks = FindSmCreature(bot, 4542, 40.0f);
    if (!fairbanks)
        return false;
    Spell const* sp = fairbanks->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    return sp && sp->m_spellInfo && sp->m_spellInfo->Id == 12039 /*Heal*/;
}

bool SmFairbanksPurgeTrigger::IsActive()
{
    if (!IsSmGate(bot) || !CanSmPurgeEnemy(bot))
        return false;
    Creature* fairbanks = FindSmCreature(bot, 4542, 40.0f);
    return fairbanks && fairbanks->HasAura(11647 /*Power Word: Shield*/);
}

bool SmFairbanksDecurseTrigger::IsActive()
{
    if (!IsSmGate(bot) || !CanSmDecurse(bot))
        return false;
    return HasSmPartyMemberWithAura(bot, { 8282u /*Curse of Blood*/ }, 35.0f);
}

bool SmFairbanksDispelTrigger::IsActive()
{
    if (!IsSmGate(bot) || !CanSmDispelMagic(bot))
        return false;
    return HasSmPartyMemberWithAura(bot, { 8399u /*Sleep*/, 12096u /*Fear*/ }, 35.0f);
}

bool SmCathedralInterruptTrigger::IsActive()
{
    if (!IsSmGate(bot))
        return false;
    Creature* whitemane = FindSmCreature(bot, 3977, 45.0f);
    if (!whitemane)
        return false;
    Spell const* sp = whitemane->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (!sp || !sp->m_spellInfo)
        return false;
    uint32 const id = sp->m_spellInfo->Id;
    return id == 12039 /*Heal*/ || id == 9232 /*Scarlet Resurrection*/ || id == 14515 /*Dominate Mind*/;
}

bool SmCathedralSwitchWhitemaneTrigger::IsActive()
{
    if (!IsSmGate(bot) || PlayerbotAI::IsTank(bot) || ai->IsHeal(bot))
        return false;
    Creature* whitemane = FindSmCreature(bot, 3977, 65.0f);
    if (!whitemane || !IsSmUnitAttackable(bot, whitemane) || !whitemane->IsInCombat())
        return false;
    AiObjectContext* context = ai->GetAiObjectContext();
    ObjectGuid const curGuid = AI_VALUE(ObjectGuid, "current target");
    return curGuid != whitemane->GetObjectGuid();
}

bool SmCathedralTankBothTrigger::IsActive()
{
    if (!IsSmGate(bot) || !PlayerbotAI::IsTank(bot))
        return false;
    Creature* whitemane = FindSmCreature(bot, 3977, 50.0f);
    if (!whitemane || !IsSmUnitAttackable(bot, whitemane) || !whitemane->IsInCombat())
        return false;
    Unit* victim = whitemane->GetVictim();
    if (!victim || victim == bot)
        return false;
    if (Player* victimPlayer = dynamic_cast<Player*>(victim))
        return !PlayerbotAI::IsTank(victimPlayer);
    return true;
}

bool SmCathedralPurgeTrigger::IsActive()
{
    if (!IsSmGate(bot) || !CanSmPurgeEnemy(bot))
        return false;
    Creature* whitemane = FindSmCreature(bot, 3977, 45.0f);
    return whitemane && whitemane->HasAura(22187 /*Power Word: Shield*/);
}

bool SmCathedralDispelMcTrigger::IsActive()
{
    if (!IsSmGate(bot) || !CanSmDispelMagic(bot))
        return false;
    return HasSmPartyMemberWithAura(bot, { 14515u /*Dominate Mind*/ }, 35.0f);
}
