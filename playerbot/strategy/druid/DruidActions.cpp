
#include "playerbot/playerbot.h"
#include "playerbot/ServerFacade.h"
#include "DruidActions.h"

using namespace ai;

Unit* CastInnervateAction::FindInnervateTarget(PlayerbotAI* ai, uint32 spellId)
{
    Player* bot = ai->GetBot();
    if (!bot || !bot->IsAlive())
        return nullptr;

    // Never shift a tanking Bear out of form to cast Innervate
    if (ai->IsTank(bot) || ai->HasAnyAuraOf(bot, "bear form", "dire bear form", NULL))
        return nullptr;

    AiObjectContext* context = ai->GetAiObjectContext();
    if (!context)
        return nullptr;

    if (!spellId)
        spellId = context->GetValue<uint32>("spell id", "innervate")->Get();

    if (!spellId || !bot->IsSpellReady(spellId))
        return nullptr;

    const SpellEntry* spellInfo = sServerFacade.LookupSpellInfo(spellId);
    if (!spellInfo)
        return nullptr;

    // Ensure bot can afford Innervate's mana cost before dropping shapeshift
    uint32 manaCost = spellInfo->manaCost;
    if (spellInfo->ManaCostPercentage)
        manaCost += (bot->GetCreateMana() * spellInfo->ManaCostPercentage) / 100;
    if (bot->GetPower(POWER_MANA) < manaCost)
        return nullptr;

    float maxRange = 30.0f;
    ai->GetSpellRange("innervate", &maxRange);

    auto getManaPct = [](Unit* unit) -> int32
    {
        if (!unit)
            return 100;
        const uint32 maxMana = unit->GetMaxPower(POWER_MANA);
        if (maxMana == 0)
            return 100;
        return static_cast<int32>((static_cast<float>(unit->GetPower(POWER_MANA)) / maxMana) * 100.0f);
    };

    auto isEligibleTarget = [&](Unit* target, int32 manaThreshold) -> bool
    {
        if (!target || !target->IsAlive() || !target->IsInWorld() || target->GetMapId() != bot->GetMapId())
            return false;
        if (!ai->IsSafe(target))
            return false;
        if (!bot->IsInGroup(target))
            return false;
        if (target->GetMaxPower(POWER_MANA) == 0)
            return false;
        if (ai->HasAura(spellId, target) || ai->HasAura("innervate", target))
            return false;
        if (target != bot)
        {
            const float dist = bot->GetDistance(target, true, ai->IsRanged(bot) ? DIST_CALC_COMBAT_REACH : DIST_CALC_COMBAT_REACH_WITH_MELEE);
            if (dist >= maxRange)
                return false;
            if (!bot->IsWithinLOSInMap(target))
                return false;
        }
        return getManaPct(target) < manaThreshold;
    };

    // 1. Honor explicit manual "boost targets" assignment if configured
    const std::list<ObjectGuid>& boostTargets = context->GetValue<std::list<ObjectGuid>>("boost targets")->Get();
    if (!boostTargets.empty())
    {
        Unit* bestBoost = nullptr;
        int32 lowestMana = 100;
        for (const ObjectGuid& guid : boostTargets)
        {
            Unit* candidate = ai->GetUnit(guid);
            if (isEligibleTarget(candidate, 35))
            {
                const int32 pct = getManaPct(candidate);
                if (!bestBoost || pct < lowestMana)
                {
                    bestBoost = candidate;
                    lowestMana = pct;
                }
            }
        }
        return bestBoost;
    }

    // 2. In a group/dungeon/raid, prioritize a low-mana party healer (< 35% mana), including self if healing
    if (Group* group = bot->GetGroup())
    {
        Unit* bestHealer = nullptr;
        int32 lowestHealerMana = 100;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->getSource();
            if (!member || !member->IsInWorld() || member->GetMapId() != bot->GetMapId() || !ai->IsHeal(member))
                continue;

            if (isEligibleTarget(member, 35))
            {
                const int32 pct = getManaPct(member);
                if (!bestHealer || pct < lowestHealerMana)
                {
                    bestHealer = member;
                    lowestHealerMana = pct;
                }
            }
        }
        if (bestHealer)
            return bestHealer;
    }

    // 3. Solo or no healer needs Innervate: self-cast for caster Druids (Resto/Balance) below 30% mana
    if ((ai->IsHeal(bot) || ai->IsRanged(bot)) && isEligibleTarget(bot, 30))
        return bot;

    return nullptr;
}

bool CastCasterFormAction::Execute(Event& event)
{
    ai->RemoveShapeshift();
    return true;
}