
#include "playerbot/playerbot.h"
#include "PossibleAttackTargetsValue.h"
#include "PossibleTargetsValue.h"

#include "playerbot/ServerFacade.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Grids/CellImpl.h"
#include "AttackersValue.h"
#include "RtiTargetValue.h"
#include "EnemyPlayerValue.h"

using namespace ai;
using namespace MaNGOS;

std::list<ObjectGuid> PossibleAttackTargetsValue::Calculate()
{
    std::list<ObjectGuid> result;
    if (ai->AllowActivity(ALL_ACTIVITY))
    {
        if (bot->IsInWorld() && !bot->IsBeingTeleported())
        {
            // Check if we only need one possible attack target
            bool getOne = false;
            if (!qualifier.empty())
            {
                getOne = stoi(qualifier);
            }

            if (getOne)
            {
                // Try to get one possible attack target
                result = AI_VALUE2(std::list<ObjectGuid>, "attackers", 1);
                RemoveNonThreating(result, getOne);
            }

            // If the one possible attack target failed, retry with multiple attackers
            if (result.empty())
            {
                result = AI_VALUE(std::list<ObjectGuid>, "attackers");
                RemoveNonThreating(result, getOne);
            }
        }
    }

	return result;
}

void PossibleAttackTargetsValue::RemoveNonThreating(std::list<ObjectGuid>& targets, bool getOne)
{
    std::list<ObjectGuid> breakableCC;
    std::list<ObjectGuid> unbreakableCC;
    std::list<ObjectGuid> immuneTargets;

    for (auto it = targets.begin(); it != targets.end();)
    {
        auto candidate = it++;
        Unit* target = ai->GetUnit(*candidate);
        if (!IsValid(target, bot, sPlayerbotAIConfig.sightDistance, true, false))
        {
            // Keep actively attacking immune enemies (e.g. Divine Shield / Arcane Bubble) as a last-resort
            // fallback so combat does not prematurely drop when they are the only live mob left.
            if (target && IsImmuneToDamage(target, bot) &&
                sServerFacade.IsAlive(target) &&
                bot->IsWithinDistInMap(target, sPlayerbotAIConfig.sightDistance) &&
                (sServerFacade.GetThreatManager(target).getCurrentVictim() || target->GetGuidValue(UNIT_FIELD_TARGET) || target->GetObjectGuid().IsPlayer()) &&
                (target->GetObjectGuid().IsPlayer() || IsTapped(target, bot)))
            {
                immuneTargets.splice(immuneTargets.end(), targets, candidate);
                continue;
            }

            targets.erase(candidate);
            continue;
        }

        if (!HasIgnoreCCRti(target, bot))
        {
            if (HasBreakableCC(target, bot))
            {
                breakableCC.splice(breakableCC.end(), targets, candidate);
                continue;
            }
            if (HasUnBreakableCC(target, bot))
            {
                unbreakableCC.splice(unbreakableCC.end(), targets, candidate);
                continue;
            }
        }

        if (getOne)
        {
            targets.erase(targets.begin(), candidate);
            targets.erase(it, targets.end());
            return;
        }
    }

    if (targets.empty())
        targets.swap(unbreakableCC.empty() ? breakableCC : unbreakableCC);
    if (targets.empty() && !immuneTargets.empty())
    {
        targets.swap(immuneTargets);
        if (getOne && targets.size() > 1)
            targets.resize(1);
    }
}

bool PossibleAttackTargetsValue::HasIgnoreCCRti(Unit* target, Player* player)
{
    return RtiTargetValue::IsTarget(player, target);
}

bool PossibleAttackTargetsValue::HasBreakableCC(Unit* target, Player* player)
{
    if (target->IsPolymorphed())
    {
        return true;
    }

    if (sServerFacade.IsFrozen(target))
    {
        return true;
    }

    PlayerbotAI* ai = player->GetPlayerbotAI();
    if (ai)
    {
        if (ai->HasAura("sap", target) ||
            ai->HasAura("gouge", target) ||
            ai->HasAura("shackle undead", target) ||
            ai->HasAura("hibernate", target) ||
            ai->HasAura("seduction", target) ||
            ai->HasAura("repentance", target) ||
            ai->HasAura("blind", target) ||
            ai->HasAura("scatter shot", target) ||
            ai->HasAura("wyvern sting", target))
        {
            return true;
        }
    }

    return false;
}

bool PossibleAttackTargetsValue::HasUnBreakableCC(Unit* target, Player* player)
{
    if (sServerFacade.IsFeared(target))
    {
        return true;
    }

    if (sServerFacade.IsInRoots(target))
    {
        return true;
    }

    return false;
}

bool PossibleAttackTargetsValue::IsCcTarget(Unit* attacker, Player* player)
{
    return RtiTargetValue::IsCcTarget(player, attacker);
}

bool PossibleAttackTargetsValue::IsImmuneToDamage(Unit* target, Player* player)
{
    // Charmed
    if (sServerFacade.IsCharmed(target) && target->IsInTeam(player, true))
    {
        // Baroness Anastari (Stratholme): bots must damage the possessed ally down to <= 50% HP to break possession
        const bool anastariPossessBreak = (target->HasAura(17244) || target->HasAura(17246)) && target->GetHealthPercent() > 49.0f;
        if (!anastariPossessBreak)
            return true;
    }

    // Immune to damage
    // Before we check auras, check school derived immunity for creatures
    if (target->IsCreature())
    {
        if(((Creature*)target)->GetCreatureInfo()->SchoolImmuneMask == SPELL_SCHOOL_MASK_ALL)
            return true;
    }


    PlayerbotAI* ai = player->GetPlayerbotAI();
    if (!ai)
        return false;

    for (const Aura* aura : ai->GetAuras(target))
    {
        const SpellEntry* spellInfo = aura->GetSpellProto();
        if (!spellInfo)
            continue;

        if (spellInfo->Mechanic == MECHANIC_BANISH)
            return true;

        if (!aura->IsPositive())
            continue;

        if (spellInfo->Mechanic == MECHANIC_INVULNERABILITY ||
            spellInfo->Mechanic == MECHANIC_IMMUNE_SHIELD ||
            spellInfo->Id == 642 /*Divine Shield*/ ||
            spellInfo->Id == 9438 /*Arcane Bubble*/)
        {
            return true;
        }

        for (uint8 effIdx = 0; effIdx < MAX_EFFECT_INDEX; ++effIdx)
        {
            if (spellInfo->EffectMechanic[effIdx] == MECHANIC_INVULNERABILITY ||
                spellInfo->EffectMechanic[effIdx] == MECHANIC_IMMUNE_SHIELD)
            {
                return true;
            }
        }

        if (aura->GetModifier()->m_auraname == SPELL_AURA_SCHOOL_IMMUNITY &&
            (aura->GetModifier()->m_miscvalue & SPELL_SCHOOL_MASK_ALL) == SPELL_SCHOOL_MASK_ALL)
        {
            return true;
        }
    }

    return false;
}

std::string PossibleAttackTargetsValue::Format()
{
    std::ostringstream out;

    for (auto& target : value)
    {
        if (target != value.front())
            out << ",";

        WorldObject* wo = ai->GetWorldObject(target);

        if (wo)
            out << wo->GetName();
        else
            out << target;
    }

    return out.str();
}

bool PossibleAttackTargetsValue::IsTapped(Unit* target, Player* player)
{
    if (player)
    {
        PlayerbotAI* ai = player->GetPlayerbotAI();

        if (ai && ai->HasAura("tame beast", target))
            return false;

        const Creature* creature = dynamic_cast<Creature*>(target);
        if (creature)
        {
            Unit* victim = creature->GetVictim();
            Player* master = ai ? ai->GetMaster() : nullptr;
            PlayerbotAI* ai = player->GetPlayerbotAI();

             if (!victim) //Target is not attacking anything.
                return true;

            if (master && victim == master) //Target is attacking master.
                return true;

            if (player->IsInGroup(victim)) //Target is attacking groupmember.
                return true;

            if (!creature->HasLootRecipient()) //Target is untapped.
                return true;

            if (creature->IsTappedBy(player)) //Target is tapped by player.
                return true;

            if (master && target->getThreatManager().getThreat(master)) //Master as threat
                return true;

            if (ai && ai->HasStrategy("attack tagged", BotState::BOT_STATE_NON_COMBAT)) //Can attack tagged.
                if(ai->HasActivePlayerMaster() || !player->GetGroup() || player->GetGroup()->IsLeader(player->GetObjectGuid())) //Playing with a player or not in a group or master of group.
                    return true;
        }
    }

    return false;
}

bool PossibleAttackTargetsValue::IsValid(Unit* target, Player* player, float range, bool ignoreCC, bool checkAttackerValid)
{
    // Check for the valid attackers value
    if (checkAttackerValid && !AttackersValue::IsValid(target, player))
    {
        return false;
    }

    if (!IsPossibleTarget(target, player, range, ignoreCC))
        return false;

    if (sServerFacade.GetThreatManager(target).getCurrentVictim())
        return true;

    if (target->GetGuidValue(UNIT_FIELD_TARGET))
        return true;

    if (target->GetObjectGuid().IsPlayer())
        return true;

    PlayerbotAI* playerAI = player->GetPlayerbotAI();
    if (playerAI && (target->GetObjectGuid() == PAI_VALUE(ObjectGuid, "attack target")))
        return true;

    const bool isRtiTarget = HasIgnoreCCRti(target, player);
    if (!isRtiTarget && (HasBreakableCC(target, player) || HasUnBreakableCC(target, player)))
        return true;

    return isRtiTarget && playerAI && !playerAI->HasActivePlayerMaster();
}

bool PossibleAttackTargetsValue::IsPossibleTarget(Unit* target, Player* player, float range, bool ignoreCC)
{
    if(target)
    {
        // If the target is in an attackable distance
        if(!player->IsWithinDistInMap(target, range))
        {
            return false;
        }

        // If the target is immune to any damage
        if (IsImmuneToDamage(target, player))
        {
            return false;
        }

        // If the target is CC'ed or is a CC target (don't place a dot before we recast cc...)
        if (!ignoreCC && !HasIgnoreCCRti(target, player) && (HasBreakableCC(target, player) || HasUnBreakableCC(target, player) || IsCcTarget(target, player)))
        {
            return false;
        }

        // If the target is a NPC
        Player* enemyPlayer = dynamic_cast<Player*>(target);
        if (!enemyPlayer)
        {
            // If the target is not tapped (the player doesn't have the loot rights (gray name))
            if (!IsTapped(target, player))
            {
                return false;
            }
        }

        return true;
    }

    return false;
}

bool PossibleAddsValue::Calculate()
{
    PlayerbotAI *ai = bot->GetPlayerbotAI();
    std::list<ObjectGuid> possible = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("possible targets no los")->Get();
    std::list<ObjectGuid> attackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("possible attack targets")->Get();

    for (std::list<ObjectGuid>::iterator i = possible.begin(); i != possible.end(); ++i)
    {
        ObjectGuid guid = *i;
        if (find(attackers.begin(), attackers.end(), guid) != attackers.end()) continue;

        Unit* add = ai->GetUnit(guid);
        if (add && !add->GetGuidValue(UNIT_FIELD_TARGET) && !sServerFacade.GetThreatManager(add).getCurrentVictim() && sServerFacade.IsHostileTo(add, bot))
        {
            for (std::list<ObjectGuid>::iterator j = attackers.begin(); j != attackers.end(); ++j)
            {
                Unit* attacker = ai->GetUnit(*j);
                if (!attacker) continue;

                float dist = sServerFacade.GetDistance2d(attacker, add);
                if (sServerFacade.IsDistanceLessOrEqualThan(dist, sPlayerbotAIConfig.aoeRadius * 1.5f)) continue;
                if (sServerFacade.IsDistanceLessOrEqualThan(dist, sPlayerbotAIConfig.aggroDistance)) return true;
            }
        }
    }
    return false;
}