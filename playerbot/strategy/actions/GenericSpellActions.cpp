
#include "playerbot/playerbot.h"
#include "Maps/BotSenseState.h"
#include "GenericActions.h"
#include "UseItemAction.h"
#include "playerbot/strategy/values/SpellIdValue.h"
#include <algorithm>
#include <cmath>

using namespace ai;

namespace
{
    Spell* GetActiveCastSpell(Unit* target)
    {
        if (!target)
            return nullptr;
        if (Spell* s = target->GetCurrentSpell(CURRENT_GENERIC_SPELL))
            if (s->m_spellInfo)
                return s;
        if (Spell* s = target->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
            if (s->m_spellInfo)
                return s;
        return nullptr;
    }
}

CastSpellAction::CastSpellAction(PlayerbotAI* ai, std::string spell)
: Action(ai, spell)
, range(ai->GetRange("spell"))
{
    SetSpellName(spell);

    float spellRange;
    if (ai->GetSpellRange(spell, &spellRange))
    {
        range = spellRange;
    }
}

bool CastSpellAction::Execute(Event& event)
{
    bool executed = false;
    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    if (spellName == "conjure food" || spellName == "conjure water")
    {
        uint32 castId = 0;
        for (PlayerSpellMap::iterator itr = bot->GetSpellMap().begin(); itr != bot->GetSpellMap().end(); ++itr)
        {
            uint32 spellId = itr->first;

            const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
            if (!pSpellInfo)
                continue;

            std::string namepart = pSpellInfo->SpellName[0];
            strToLower(namepart);

            if (namepart.find(spellName) == std::string::npos)
                continue;

            if (pSpellInfo->Effect[0] != SPELL_EFFECT_CREATE_ITEM)
                continue;

            uint32 itemId = pSpellInfo->EffectItemType[0];
            ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);
            if (!proto)
                continue;

            if (bot->CanUseItem(proto) != EQUIP_ERR_OK)
                continue;

            if (pSpellInfo->Id > castId)
                castId = pSpellInfo->Id;
        }

        executed = ai->CastSpell(castId, bot, nullptr, false, &spellDuration);
    }
    else
    {
        Unit* spellTarget = GetTarget();
        SquadBlackboard* squad = ai->GetSquadBlackboard();
        uint32 interruptSpellId = 0;
        uint32 interruptRemainMs = 0;
        InterruptPriority interruptPrio = InterruptPriority::None;
        bool const isEnemyHealerAction = (GetTargetName() == "enemy healer target");
        bool const checkInterrupt = squad && spellTarget && spellName != "mana burn" &&
            (isDedicatedInterruptSpell || isConditionalInterruptSpell || isEnemyHealerAction);
        if (checkInterrupt)
        {
            if (Spell* curSpell = GetActiveCastSpell(spellTarget))
            {
                interruptSpellId = curSpell->m_spellInfo->Id;
                interruptPrio = SquadBlackboard::ClassifyInterruptSpell(curSpell->m_spellInfo);
                interruptRemainMs = std::clamp<uint32>(curSpell->GetCastedTime(), 400u, 8000u);
                if (isDedicatedInterruptSpell || isEnemyHealerAction)
                {
                    if (interruptPrio == InterruptPriority::None)
                        return false;
                    if (squad->IsInterruptAlreadyClaimed(spellTarget->GetObjectGuid(), interruptSpellId, bot->GetObjectGuid()))
                        return false;
                }
            }
        }

        bool const checkCc = squad && spellTarget && isCrowdControlSpell && !sServerFacade.IsFriendlyTo(bot, spellTarget);
        if (checkCc && squad->IsMobCcClaimedByOther(spellTarget->GetObjectGuid(), bot->GetObjectGuid()))
            return false;

        if (GetTargetName() == "current target" && (!bot->GetCurrentSpell(CURRENT_MELEE_SPELL) && !bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL)))
        {
            if (bot->getClass() == CLASS_HUNTER && spellName != "auto shot" && spellTarget && sServerFacade.GetDistance2d(bot, spellTarget) > 5.0f)
                ai->CastSpell("auto shot", spellTarget);
        }

        executed = ai->CastSpell(spellName, spellTarget, nullptr, false, &spellDuration);
        if (executed)
        {
            if (checkInterrupt && interruptSpellId != 0 && interruptPrio != InterruptPriority::None)
                squad->TryClaimInterrupt(spellTarget->GetObjectGuid(), interruptSpellId, bot->GetObjectGuid(), interruptPrio, interruptRemainMs);
            if (checkCc)
            {
                uint32 const ccId = spellId ? spellId : ai->GetAiObjectContext()->GetValue<uint32>("spell id", spellName)->Get();
                squad->TryClaimCc(spellTarget->GetObjectGuid(), bot->GetObjectGuid(), ccId, 8000u);
            }
        }
    }

    if (executed)
    {
        if (ai->HasCheat(BotCheatMask::attackspeed))
            spellDuration = 1;
        else if (m_cachedChannel == ActionChannel::OffGcd)
            spellDuration = std::min<uint32>(spellDuration, sPlayerbotAIConfig.reactDelay);

        SetDuration(spellDuration);
    }

    return executed;
}

bool CastSpellAction::isPossible()
{
    if (spellName == "mount")
    {
        if (!bot->IsMounted() && !bot->IsInCombat())
        {
            return true;
        }
        if (bot->IsInCombat())
        {
            if (ai::IsInParallelBotSense())
                throw ai::SenseDeferredException{};
            ai->Unmount();
            return false;
        }
    }

    Unit* spellTarget = GetTarget();
    if (!spellTarget)
        return false;

    bool canReach = false;
    if (spellTarget == bot)
    {
        canReach = true;
    }
    else
    {
        float dist = bot->GetDistance(spellTarget, true, ai->IsRanged(bot) ? DIST_CALC_COMBAT_REACH : DIST_CALC_COMBAT_REACH_WITH_MELEE);
        if (range == ATTACK_DISTANCE) 
        {
            canReach = bot->CanReachWithMeleeAttack(spellTarget);
        }
        else 
        {
            canReach = dist <= (range + sPlayerbotAIConfig.contactDistance);
            if (!spellId)
                return false;

            const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
            if (!pSpellInfo)
                return false;

            if (range != ATTACK_DISTANCE && pSpellInfo->rangeIndex != SPELL_RANGE_IDX_COMBAT && pSpellInfo->rangeIndex != SPELL_RANGE_IDX_SELF_ONLY && pSpellInfo->rangeIndex != SPELL_RANGE_IDX_ANYWHERE)
            {
                float max_range, min_range;
                if (ai->GetSpellRange(GetSpellName(), &max_range, &min_range))
                {
                    canReach = dist < max_range && dist >= min_range;
                }
            }
        }
    }

    if(!canReach)
    {
        return false;
    }
    
    // Check if the spell can be casted
	return ai->CanCastSpell(spellName, spellTarget, 0, nullptr, true);
}

bool CastSpellAction::isUseful()
{
    if(!AI_VALUE2(bool, "spell cast useful", spellName))
        return false;

    Unit* spellTarget = GetTarget();
    if (!spellTarget)
        return false;

    if (!spellTarget->IsInWorld() || spellTarget->GetMapId() != bot->GetMapId())
        return false;

    if (IsDungeonSafetyBlocked(spellTarget))
        return false;

    if (SquadBlackboard* squad = ai->GetSquadBlackboard())
    {
        bool const isEnemyHealerAction = (GetTargetName() == "enemy healer target");
        if ((isDedicatedInterruptSpell || isEnemyHealerAction) && spellName != "mana burn")
        {
            if (Spell* curSpell = GetActiveCastSpell(spellTarget))
            {
                if (SquadBlackboard::ClassifyInterruptSpell(curSpell->m_spellInfo) == InterruptPriority::None)
                    return false;
                if (squad->IsInterruptAlreadyClaimed(spellTarget->GetObjectGuid(), curSpell->m_spellInfo->Id, bot->GetObjectGuid()))
                    return false;
            }
        }
        if (isCrowdControlSpell && !sServerFacade.IsFriendlyTo(bot, spellTarget))
        {
            if (squad->IsMobCcClaimedByOther(spellTarget->GetObjectGuid(), bot->GetObjectGuid()))
                return false;
        }
    }

    const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
    if (pSpellInfo)
    {
        // check if the damage we'd take from damage shields is too harmful, only for melee spells
        if (range == ATTACK_DISTANCE)
        {
            std::set<Aura*> alreadyDone;
            Unit::AuraList const& vDamageShields = spellTarget->GetAurasByType(SPELL_AURA_DAMAGE_SHIELD);
            for (Unit::AuraList::const_iterator i = vDamageShields.begin(); i != vDamageShields.end();)
            {
                if (alreadyDone.find(*i) == alreadyDone.end())
                {
                    alreadyDone.insert(*i);
                    uint32 damage = (*i)->GetModifier()->m_amount;

                    // If the damage shield does at least 10% of our max hp on each hit we do, we shouldn't cast a melee spell
                    if (damage >= bot->GetMaxHealth() * 0.10f)
                    {
                        if (ai::IsInParallelBotSense())
                            throw ai::SenseDeferredException{};
                        bot->AttackStop();
                        return false;
                    }

                    i = vDamageShields.begin();
                }
                else
                    ++i;
            }
        }

        // If target is more likely than not to reflect and our spell is reflectable, don't cast
        if (spellTarget->GetReflectChance(GetSpellSchoolMask(pSpellInfo)) > 50.0f && IsReflectableSpell(pSpellInfo))
            return false;
    }

    return true;
}

NextAction** CastSpellAction::getPrerequisites()
{
    // Set the reach action as the cast spell prerequisite when needed
    const std::string reachAction = GetReachActionName();
    if (!reachAction.empty())
    {
        const std::string targetName = GetTargetName();

        // No need for a reach action when target is self
        if (targetName != "self target")
        {
            const std::string spellName = GetSpellName();
            const std::string targetQualifier = GetTargetQualifier();

            // Generate the reach action with qualifiers
            std::vector<std::string> qualifiers = { spellName, targetName };
            if (!targetQualifier.empty())
            {
                qualifiers.push_back(targetQualifier);
            }

            const std::string qualifiersStr = Qualified::MultiQualify(qualifiers, "::");
            return NextAction::merge(NextAction::array(0, new NextAction(reachAction + "::" + qualifiersStr), NULL), Action::getPrerequisites());
        }
    }

    return Action::getPrerequisites();
}

void CastSpellAction::SetSpellName(const std::string& name, std::string spellIDContextName /*= "spell id"*/, bool force)
{
    if (force || spellName != name)
    {
        spellName = name;

        std::string lowerName = spellName;
        strToLower(lowerName);
        if (lowerName == "psychic scream" ||
            lowerName == "intimidating shout" ||
            lowerName == "howl of terror" ||
            lowerName == "fear" ||
            lowerName == "scare beast" ||
            lowerName == "turn undead" ||
            (lowerName == "death coil" && bot->getClass() == CLASS_WARLOCK))
        {
            dungeonSafetyGuard = DungeonSpellSafetyGuard::FEAR;
        }
        else if (lowerName == "charge" ||
            lowerName == "intercept" ||
            lowerName == "feral charge" ||
            lowerName == "feral charge - bear" ||
            lowerName == "feral charge - cat")
        {
            dungeonSafetyGuard = DungeonSpellSafetyGuard::GAP_CLOSER;
        }
        else
        {
            dungeonSafetyGuard = DungeonSpellSafetyGuard::NONE;
        }

        isDedicatedInterruptSpell = (lowerName == "kick" ||
            lowerName == "pummel" ||
            lowerName == "shield bash" ||
            lowerName == "counterspell" ||
            lowerName == "silence" ||
            lowerName == "spell lock" ||
            lowerName == "wind shear");

        isConditionalInterruptSpell = (lowerName == "earth shock" ||
            lowerName == "bash" ||
            lowerName == "hammer of justice" ||
            lowerName == "scatter shot" ||
            lowerName == "intimidation" ||
            lowerName == "feral charge" ||
            lowerName == "intercept" ||
            lowerName == "war stomp");

        isCrowdControlSpell = (lowerName == "polymorph" ||
            lowerName == "polymorph: pig" ||
            lowerName == "polymorph: turtle" ||
            lowerName == "sap" ||
            lowerName == "shackle undead" ||
            lowerName == "banish" ||
            lowerName == "seduction" ||
            lowerName == "freezing trap" ||
            lowerName == "hibernate" ||
            lowerName == "repentance" ||
            lowerName == "wyvern sting");

        spellId = ai->GetAiObjectContext()->GetValue<uint32>(spellIDContextName, name)->Get();
        RefreshSpellChannelMetadata(spellId);

        float spellRange;
        if (ai->GetSpellRange(spellName, &spellRange))
        {
            range = spellRange;
        }
    }
}

void CastSpellAction::RefreshSpellChannelMetadata(uint32 resolvedSpellId)
{
    m_cachedChannel = ActionChannel::PrimaryGcd;
    m_blocksConcurrentMovement = false;

    if (!resolvedSpellId)
        return;

    SpellEntry const* pSpellInfo = sServerFacade.LookupSpellInfo(resolvedSpellId);
    if (!pSpellInfo)
        return;

    bool const isCastOrChanneled = (GetSpellCastTime(pSpellInfo, bot) > 0) || IsChanneledSpell(pSpellInfo);
    m_blocksConcurrentMovement = isCastOrChanneled;

    if (isCastOrChanneled || IsAutoRepeatRangedSpell(pSpellInfo))
        return;

    // Non-combat / utility spell effects stay on PrimaryGcd.
    if (pSpellInfo->Effect[0] == SPELL_EFFECT_OPEN_LOCK ||
        pSpellInfo->Effect[0] == SPELL_EFFECT_CREATE_ITEM ||
        pSpellInfo->Effect[0] == SPELL_EFFECT_TELEPORT_UNITS)
        return;

    // Authoritative Vanilla 1.12.1 DBC check: only next-melee swing modifiers (Heroic Strike,
    // Cleave, Maul, Raptor Strike) and true zero-GCD spells (StartRecoveryCategory == 0 &&
    // StartRecoveryTime == 0: Shield Block, Bloodrage, Berserker Rage, Kick, Pummel, Shield Bash,
    // Counterspell, Cold Snap, PoM, Nature's Swiftness, Inner Focus, Divine Favor, Rapid Fire,
    // Bestial Wrath, etc.) are classified as OffGcd.
    if (IsNextMeleeSwingSpell(pSpellInfo) ||
        (pSpellInfo->StartRecoveryCategory == 0 && pSpellInfo->StartRecoveryTime == 0))
    {
        m_cachedChannel = ActionChannel::OffGcd;
    }
}

bool CastSpellAction::IsDungeonSafetyBlocked(Unit* spellTarget)
{
    if (dungeonSafetyGuard == DungeonSpellSafetyGuard::NONE)
        return false;

    Map const* map = bot->GetMap();
    if (!map || !map->IsDungeon() || bot->InBattleGround())
        return false;

    constexpr float FEAR_SAFETY_RADIUS = 30.0f;
    constexpr float GAP_CLOSER_SAFETY_RADIUS = 16.0f;
    constexpr float MAX_FLOOR_DELTA_Z = 8.0f;

    if (dungeonSafetyGuard == DungeonSpellSafetyGuard::GAP_CLOSER && !spellTarget)
        return false;

    ObjectGuid const ignoreGuid = (spellTarget && spellTarget != bot) ? spellTarget->GetObjectGuid() : ObjectGuid();
    std::list<ObjectGuid> const targets = AI_VALUE(std::list<ObjectGuid>, "possible targets no los");
    for (ObjectGuid const& guid : targets)
    {
        if (!guid.IsCreature() || guid == ignoreGuid)
            continue;

        Creature* unit = ai->GetCreature(guid);
        if (!unit || !unit->IsInWorld() || unit->GetMapId() != bot->GetMapId() || !unit->IsAlive())
            continue;

        if (unit->IsCritter() || unit->IsTotem())
            continue;

        if (unit->HasFlag(UNIT_FIELD_FLAGS, UNIT_FLAG_IMMUNE_TO_PLAYER | UNIT_FLAG_SPAWNING))
            continue;

        if (!sServerFacade.IsHostileTo(unit, bot))
            continue;

        bool const aggroedOnParty = unit->IsInCombat() &&
            (unit->getThreatManager().getThreat(bot) > 0.0f ||
             (unit->GetVictim() && unit->GetVictim()->IsControlledByPlayer()));
        if (aggroedOnParty)
            continue;

        if (dungeonSafetyGuard == DungeonSpellSafetyGuard::GAP_CLOSER)
        {
            if (std::fabs(unit->GetPositionZ() - spellTarget->GetPositionZ()) <= MAX_FLOOR_DELTA_Z &&
                sServerFacade.GetDistance2d(spellTarget, unit) <= GAP_CLOSER_SAFETY_RADIUS)
                return true;
        }
        else // DungeonSpellSafetyGuard::FEAR
        {
            if (std::fabs(unit->GetPositionZ() - bot->GetPositionZ()) <= MAX_FLOOR_DELTA_Z &&
                sServerFacade.GetDistance2d(bot, unit) <= FEAR_SAFETY_RADIUS)
                return true;

            if (spellTarget && spellTarget != bot &&
                std::fabs(unit->GetPositionZ() - spellTarget->GetPositionZ()) <= MAX_FLOOR_DELTA_Z &&
                sServerFacade.GetDistance2d(spellTarget, unit) <= FEAR_SAFETY_RADIUS)
                return true;
        }
    }

    return false;
}

Unit* CastSpellAction::GetTarget()
{
    std::string targetName = GetTargetName();
    std::string targetNameQualifier = GetTargetQualifier();
    return targetNameQualifier.empty() ? ai->GetUnit(AI_VALUE(ObjectGuid, targetName)) : ai->GetUnit(AI_VALUE2(ObjectGuid, targetName, targetNameQualifier));
}

bool CastPetSpellAction::isPossible()
{
    Unit* spellTarget = GetTarget();
    if (!spellTarget)
        return false;

    Unit* pet = ai->GetUnit(AI_VALUE(ObjectGuid, "pet target"));
    if (pet && ai->IsSafe(pet))
    {
        // Do not pull a staying pet off its stay spot to cast offensive spells (allow friendly/self casts like Sacrifice).
        if (CharmInfo* charmInfo = pet->GetCharmInfo())
            if (charmInfo->HasCommandState(COMMAND_STAY) && !sServerFacade.IsFriendlyTo(bot, spellTarget))
                return false;

        const uint32& spellId = GetSpellID();
        if (pet->HasSpell(spellId) && pet->IsSpellReady(spellId))
        {
            // Check if the pet is not too far from the owner
            if (bot->GetDistance(pet) <= sPlayerbotAIConfig.sightDistance)
            {
                bool canReach = false;
                const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(spellId);
                if (pSpellInfo)
                {
                    const float dist = pet->GetDistance(spellTarget, true, DIST_CALC_COMBAT_REACH);
                    canReach = dist <= (range + sPlayerbotAIConfig.contactDistance);

                    if (pSpellInfo->rangeIndex != SPELL_RANGE_IDX_COMBAT && pSpellInfo->rangeIndex != SPELL_RANGE_IDX_SELF_ONLY && pSpellInfo->rangeIndex != SPELL_RANGE_IDX_ANYWHERE)
                    {
                        float max_range, min_range;
                        if (ai->GetSpellRange(GetSpellName(), &max_range, &min_range))
                        {
                            canReach = dist < max_range&& dist >= min_range;
                        }
                    }
                }

                if (canReach)
                {
                    return ai->CanCastSpell(spellId, spellTarget, 0, true);
                }
            }
        }
    }

    return false;
}

bool CastAuraSpellAction::isUseful()
{
    return CastSpellAction::isUseful() && !ai->HasAura(GetSpellName(), GetTarget(), false, isOwner);
}

bool CastMeleeAoeSpellAction::isUseful()
{
    return CastSpellAction::isUseful() && sServerFacade.IsDistanceLessOrEqualThan(AI_VALUE2(float, "distance", GetTargetName()), radius);
}

bool CastEnchantItemAction::isPossible()
{
    if (!CastSpellAction::isPossible())
        return false;

    return GetSpellID() && AI_VALUE2(Item*, "item for spell", GetSpellID());
}

bool CastHealingSpellAction::isUseful()
{
    Unit* target = GetTarget();
    if (!target)
        return false;

    // do not heal if they will not receive healing due to debuff
    if (target->GetMaxNegativeAuraModifier(SPELL_AURA_MOD_HEALING_PCT) <= -100)
        return false;

    if (sPlayerbotAIConfig.smartHealerDownranking && !IsAoeHeal() && target->GetHealth() >= target->GetMaxHealth())
    {
        std::string lowerName = GetSpellName();
        strToLower(lowerName);
        if (lowerName != "power word: shield")
        {
            bool isTank = target->IsPlayer() && PlayerbotAI::IsTank((Player*)target);
            bool allowPreheal = isTank && target->IsInCombat() && ai->HasStrategy("preheal", BotState::BOT_STATE_COMBAT);
            if (!allowPreheal)
                return false;
        }
    }

    return CastAuraSpellAction::isUseful();
}

bool CastHealingSpellAction::isPossible()
{
    if (!sPlayerbotAIConfig.smartHealerDownranking)
        return CastAuraSpellAction::isPossible();

    Unit* spellTarget = GetTarget();
    if (!spellTarget)
        return false;

    uint32 bestSpellId = SelectBestHealSpellId(ai, bot, spellTarget, GetSpellName(), IsAoeHeal());
    if (!bestSpellId)
        return false;

    bool canReach = false;
    if (spellTarget == bot)
    {
        canReach = true;
    }
    else
    {
        float dist = bot->GetDistance(spellTarget, true, ai->IsRanged(bot) ? DIST_CALC_COMBAT_REACH : DIST_CALC_COMBAT_REACH_WITH_MELEE);
        const SpellEntry* pSpellInfo = sServerFacade.LookupSpellInfo(bestSpellId);
        if (!pSpellInfo)
            return false;

        canReach = dist <= (range + sPlayerbotAIConfig.contactDistance);
        if (range != ATTACK_DISTANCE && pSpellInfo->rangeIndex != SPELL_RANGE_IDX_COMBAT && pSpellInfo->rangeIndex != SPELL_RANGE_IDX_SELF_ONLY && pSpellInfo->rangeIndex != SPELL_RANGE_IDX_ANYWHERE)
        {
            float max_range, min_range;
            if (ai->GetSpellRange(GetSpellName(), &max_range, &min_range))
            {
                canReach = dist < max_range && dist >= min_range;
            }
        }
    }

    if (!canReach)
        return false;

    return ai->CanCastSpell(bestSpellId, spellTarget, 0, true, nullptr, true);
}

bool CastHealingSpellAction::Execute(Event& event)
{
    Unit* target = GetTarget();
    if (!target)
        return false;

    // Prevent same-tick double-healing of non-tank targets already topped off by a teammate's cast.
    if (!IsAoeHeal() && target != bot && target->IsPlayer())
    {
        if (SquadBlackboard* squad = ai->GetSquadBlackboard())
        {
            bool const isTank = squad->GetTankSlotIndex(target->GetObjectGuid()) >= 0 ||
                PlayerbotAI::IsTank(static_cast<Player*>(target));
            bool const isFlagCarrier = target->HasAura(23333) || target->HasAura(23335) || target->HasAura(34976);
            if (!isTank && !isFlagCarrier)
            {
                uint32 const maxHp = std::max(1u, target->GetMaxHealth());
                float const curHpPct = (float(target->GetHealth()) * 100.0f) / float(maxHp);
                uint32 const incHeal = squad->GetIncomingHealAmount(target->GetObjectGuid(), bot->GetObjectGuid());
                float const effHpPct = (float(uint64(target->GetHealth()) + uint64(incHeal)) * 100.0f) / float(maxHp);
                if (incHeal > 0 && effHpPct >= 95.0f && curHpPct >= float(sPlayerbotAIConfig.criticalHealth))
                {
                    std::string lowerName = GetSpellName();
                    strToLower(lowerName);
                    if (lowerName != "power word: shield")
                        return false;
                }
            }
        }
    }

    if (!sPlayerbotAIConfig.smartHealerDownranking)
        return CastAuraSpellAction::Execute(event);

    uint32 bestSpellId = SelectBestHealSpellId(ai, bot, target, GetSpellName(), IsAoeHeal());
    if (!bestSpellId)
        return false;

    uint32 spellDuration = sPlayerbotAIConfig.globalCoolDown;
    bool executed = ai->CastSpell(bestSpellId, target, nullptr, false, &spellDuration);
    if (executed)
    {
        ai->GetAiObjectContext()->GetValue<time_t>("last spell cast time", GetSpellName())->Set(time(0));
        if (ai->HasCheat(BotCheatMask::attackspeed))
            spellDuration = 1;
        SetDuration(spellDuration);
    }
    return executed;
}

bool CastAoeHealSpellAction::isUseful()
{
    return CastHealingSpellAction::isUseful();
}

bool HealHotPartyMemberAction::isUseful()
{
    return HealPartyMemberAction::isUseful() && !ai->HasAura(GetSpellName(), GetTarget());
}

bool CastWarStompAction::isUseful()
{
    // ignore distance check in pvp or duel
    if (!ai->HasStrategy("pvp", BotState::BOT_STATE_COMBAT) &&
        !ai->HasStrategy("duel", BotState::BOT_STATE_COMBAT))
    {
        Unit* target = ai->GetUnit(AI_VALUE(ObjectGuid, "current target"));
        if (target)
            return AI_VALUE2(float, "distance", "current target") <= 8.0f;
        return false;
    }

    return true;
}

bool CastShootAction::isPossible()
{
    // Check if the bot has a ranged weapon equipped and has ammo
    UpdateWeaponInfo();
    if (rangedWeapon && !needsAmmo)
    {
        // Check if the target exist and it can be shot
        Unit* target = GetTarget();
        if (target && sServerFacade.IsWithinLOSInMap(bot, target))
        {
            return CastSpellAction::isPossible();
        }
    }

    return false;
}

bool CastShootAction::Execute(Event& event)
{
    bool succeeded = false;

    UpdateWeaponInfo();
    if (rangedWeapon && !needsAmmo)
    {
        // Prevent calling the shoot spell when already active
        Spell* autoRepeatSpell = ai->GetBot()->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
        if (autoRepeatSpell && (autoRepeatSpell->m_spellInfo->Id == GetSpellID()))
        {
            succeeded = true;
        }
        else if (CastSpellAction::Execute(event))
        {
            succeeded = true;
        }

        if (succeeded)
        {
            SetDuration(weaponDelay);
        }
    }

    return succeeded;
}

void CastShootAction::UpdateWeaponInfo()
{
    // Check if we have a new ranged weapon equipped
    const Item* equippedWeapon = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_RANGED);
    if (equippedWeapon)
    {
        if (equippedWeapon != rangedWeapon)
        {
            std::string spellName = "shoot";
            bool isRangedWeapon = false;

            needsAmmo = true;

            const ItemPrototype* itemPrototype = equippedWeapon->GetProto();
            switch (itemPrototype->SubClass)
            {
                case ITEM_SUBCLASS_WEAPON_GUN:
                {
                    isRangedWeapon = true;
                    spellName += " gun";
                    break;
                }
                case ITEM_SUBCLASS_WEAPON_BOW:
                {
                    isRangedWeapon = true;
                    spellName += " bow";
                    break;
                }
                case ITEM_SUBCLASS_WEAPON_CROSSBOW:
                {
                    isRangedWeapon = true;
                    spellName += " crossbow";
                    break;
                }
                case ITEM_SUBCLASS_WEAPON_WAND:
                {
                    isRangedWeapon = true;
                    needsAmmo = false;
                    break;
                }
                case ITEM_SUBCLASS_WEAPON_THROWN:
                {
                    isRangedWeapon = true;
                    spellName = "throw";
                    break;
                }

                default: break;
            }

            // Set the new weapon parameters
            if (isRangedWeapon)
            {
                SetSpellName(spellName);
                rangedWeapon = equippedWeapon;
                weaponDelay = itemPrototype->Delay + sPlayerbotAIConfig.globalCoolDown;
            }
        }

        // Check the ammunition
        needsAmmo = (GetSpellName() != "shoot") ? (AI_VALUE2(uint32, "item count", "ammo") <= 0) : false;
    }
    else
    {
        rangedWeapon = nullptr;
    }
}

bool RemoveBuffAction::isUseful()
{
    return ai->HasAura(name, bot);
}

bool RemoveBuffAction::Execute(Event& event)
{
    ai->RemoveAura(name);
    return !ai->HasAura(name, bot);
}

bool InterruptCurrentSpellAction::isUseful()
{
    for (int type = CURRENT_MELEE_SPELL; type < CURRENT_CHANNELED_SPELL; type++)
    {
        Spell* currentSpell = bot->GetCurrentSpell((CurrentSpellTypes)type);
        if (currentSpell && currentSpell->CanBeInterrupted())
            return true;
    }
    return false;
}

bool InterruptCurrentSpellAction::Execute(Event& event)
{
    bool interrupted = false;
    for (int type = CURRENT_MELEE_SPELL; type < CURRENT_CHANNELED_SPELL; type++)
    {
        Spell* currentSpell = bot->GetCurrentSpell((CurrentSpellTypes)type);
        if (currentSpell && currentSpell->CanBeInterrupted())
        {
            bot->InterruptSpell((CurrentSpellTypes)type);
            ai->SpellInterrupted(currentSpell->m_spellInfo->Id);
            interrupted = true;
        }
    }
    return interrupted;
}

Unit* CastSpellTargetAction::GetTarget()
{
    // Check for assigned targets
    const std::list<ObjectGuid>& possibleTargets = AI_VALUE(std::list<ObjectGuid>, targetsValue);
    if (!possibleTargets.empty())
    {
        for (const ObjectGuid& possibleTargetGuid : possibleTargets)
        {
            Unit* possibleTarget = ai->GetUnit(possibleTargetGuid);
            if (IsTargetValid(possibleTarget))
            {
                return possibleTarget;
            }
        }
    }
    else
    {
        // Check for the default target
        Unit* possibleTarget = CastSpellAction::GetTarget();
        if (IsTargetValid(possibleTarget))
        {
            return possibleTarget;
        }
    }

    return nullptr;
}

bool CastSpellTargetAction::IsTargetValid(Unit* target)
{
    return target &&
           ai->IsSafe(target) &&
           (bot == target || sServerFacade.GetDistance2d(bot, target) < sPlayerbotAIConfig.sightDistance) &&
           bot->IsInGroup(target) &&
           (!aliveCheck || !target->IsDead()) &&
           (!auraCheck || !ai->HasAura(GetSpellID(), target));
}

bool CastItemTargetAction::IsTargetValid(Unit* target)
{
    if (CastSpellTargetAction::IsTargetValid(target))
    {
        if (itemAuraCheck)
        {
            const uint32 itemId = GetItemId();
            const ItemPrototype* proto = sObjectMgr.GetItemPrototype(itemId);
            if (proto)
            {
                for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
                {
                    if (proto->Spells[i].SpellTrigger == ITEM_SPELLTRIGGER_ON_USE || proto->Spells[i].SpellTrigger == ITEM_SPELLTRIGGER_ON_NO_DELAY_USE)
                    {
                        if (proto->Spells[i].SpellId > 0 && ai->HasAura(proto->Spells[i].SpellId, target))
                        {
                            return false;
                        }
                    }
                }

                return true;
            }
        }
        else
        {
            return true;
        }
    }

    return false;
}

bool CastItemTargetAction::isUseful()
{
    const ItemPrototype* proto = sObjectMgr.GetItemPrototype(GetItemId());
    if (proto)
    {
        std::set<uint32>& skipSpells = AI_VALUE(std::set<uint32>&, "skip spells list");
        if (!skipSpells.empty())
        {
            for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
            {
                const _Spell& spellData = proto->Spells[i];
                if (spellData.SpellId)
                {
                    if (skipSpells.find(spellData.SpellId) != skipSpells.end())
                    {
                        return false;
                    }
                }
            }
        }

        return true;
    }

    return false;
}

bool CastItemTargetAction::isPossible()
{
    uint32 itemId = GetItemId();
    if (!itemId)
        return false;

    ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);

    if (!proto)
        return false;

    if (HasSpellCooldown(itemId))
        return false;

    if (!ai->HasCheat(BotCheatMask::item) && !bot->HasItemCount(itemId, 1))
        return false;

    uint32 spellCount = 0;

    for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
    {
        _Spell const& spellData = proto->Spells[i];

        // no spell
        if (!spellData.SpellId)
            continue;

        // wrong triggering type
        if (spellData.SpellTrigger != ITEM_SPELLTRIGGER_ON_USE && spellData.SpellTrigger != ITEM_SPELLTRIGGER_ON_NO_DELAY_USE)
            continue;

        SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(spellData.SpellId);
        if (!spellInfo)
        {
            continue;
        }

        spellCount++;
    }

    return spellCount;
}

bool CastItemTargetAction::Execute(Event& event)
{
    uint32 itemId = GetItemId();
    Unit* target = GetTarget();
    ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);

    if (!proto)
        return false;

    Item* item = nullptr;
    std::list<Item*> items = AI_VALUE2(std::list<Item*>, "inventory items", chat->formatQItem(itemId));
    if (!items.empty())
        item = items.front();
    else if (!ai->HasCheat(BotCheatMask::item))
        return false;

    SpellCastTargets targets;
    if (target)
    {
        targets.setUnitTarget(target);
        targets.setDestination(target->GetPositionX(), target->GetPositionY(), target->GetPositionZ());
    }
    else
        targets.m_targetMask = TARGET_FLAG_SELF;

    // use triggered flag only for items with many spell casts and for not first cast
    int count = 0;

    for (int i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
    {
        _Spell const& spellData = proto->Spells[i];

        // no spell
        if (!spellData.SpellId)
            continue;

        // wrong triggering type
        if (spellData.SpellTrigger != ITEM_SPELLTRIGGER_ON_USE && spellData.SpellTrigger != ITEM_SPELLTRIGGER_ON_NO_DELAY_USE)
            continue;

        SpellEntry const* spellInfo = sSpellTemplate.LookupEntry<SpellEntry>(spellData.SpellId);
        if (!spellInfo)
        {
            continue;
        }

        if (spellInfo->Targets & TARGET_FLAG_DEST_LOCATION)
            targets.m_targetMask = TARGET_FLAG_DEST_LOCATION;

        BotUseItemSpell* spell = new BotUseItemSpell(bot, spellInfo, (count > 0) ? TRIGGERED_OLD_TRIGGERED : TRIGGERED_NONE);

        Item* tItem = nullptr;

        if (item)
        {
            spell->SetCastItem(item);
            item->SetUsedInSpell(true);
        }

        spell->m_clientCast = true;

        bool result = (spell->ForceSpellStart(&targets) == SPELL_CAST_OK);

        if (!result)
            return false;

        if (!item && ai->HasCheat(BotCheatMask::item))
        {
            if (!HasSpellCooldown(itemId))
            {
                bot->RemoveSpellCooldown(*spellInfo, false);
                bot->AddCooldown(*spellInfo, proto, false);
            }
        }

        ++count;
    }

    return count;
}

bool CastItemTargetAction::HasSpellCooldown(uint32 itemId)
{
    ItemPrototype const* proto = sObjectMgr.GetItemPrototype(itemId);

    if (!proto)
        return false;

    uint32 spellId = 0;
    for (uint8 i = 0; i < MAX_ITEM_PROTO_SPELLS; ++i)
    {
        if (proto->Spells[i].SpellTrigger != ITEM_SPELLTRIGGER_ON_USE)
        {
            continue;
        }

        if (proto->Spells[i].SpellId > 0)
        {
            if (!sServerFacade.IsSpellReady(bot, proto->Spells[i].SpellId))
                return true;

            if (!sServerFacade.IsSpellReady(bot, proto->Spells[i].SpellId, itemId))
                return true;
        }
    }

    return false;
}
