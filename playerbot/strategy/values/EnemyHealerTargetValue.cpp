
#include "playerbot/playerbot.h"
#include "EnemyHealerTargetValue.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"

using namespace ai;

ObjectGuid EnemyHealerTargetValue::Calculate()
{
    std::string spell = qualifier;

    std::list<ObjectGuid> attackers = ai->GetAiObjectContext()->GetValue<std::list<ObjectGuid>>("possible attack targets")->Get();
    Unit* target = ai->GetUnit(ai->GetAiObjectContext()->GetValue<ObjectGuid>("current target")->Get());

    bool const isMeleeInterrupt = sPlayerbotAIConfig.pvpTacticsOverhaul &&
        (spell == "pummel" || spell == "shield bash" || spell == "kick" || spell == "bash");
    bool const isGapCloser = sPlayerbotAIConfig.pvpTacticsOverhaul &&
        (spell == "intercept" || spell == "feral charge");
    bool const isIntercept = sPlayerbotAIConfig.pvpTacticsOverhaul && (spell == "intercept");
    bool const isIntimidation = sPlayerbotAIConfig.pvpTacticsOverhaul && (spell == "intimidation");
    bool const isSpecialCcOrBurn = sPlayerbotAIConfig.pvpTacticsOverhaul &&
        (isIntercept || isIntimidation || spell == "scatter shot" || spell == "mana burn");

    float maxRange = ai->GetRange("spell");
    if (isMeleeInterrupt)
        maxRange = ai->GetRange("melee") + 3.0f;
    else if (isGapCloser)
        maxRange = std::max(maxRange, 30.0f);
    else if (sPlayerbotAIConfig.pvpTacticsOverhaul && (spell == "hammer of justice" || spell == "scatter shot"))
        maxRange = std::min(maxRange, 15.0f);

    uint32 const spellId = isSpecialCcOrBurn ? ai->GetAiObjectContext()->GetValue<uint32>("spell id", spell)->Get() : 0;

    if (isIntimidation)
    {
        if (!spellId || !bot->IsSpellReady(spellId) || !ai->CanCastSpell(spellId, bot, 0, true))
            return ObjectGuid();
    }

    SquadBlackboard* squad = ai->GetSquadBlackboard();
    bool const checkInterruptClaim = (squad != nullptr && spell != "mana burn");

    for (std::list<ObjectGuid>::iterator i = attackers.begin(); i != attackers.end(); ++i)
    {
        Unit* unit = ai->GetUnit(*i);
        if (!unit || unit == target)
            continue;

        float const dist = sServerFacade.GetDistance2d(bot, unit);
        if (!isIntimidation && dist > maxRange)
            continue;

        if (isGapCloser && dist < 8.0f)
            continue;

        if (isIntercept)
        {
            if (!spellId || !bot->IsSpellReady(spellId) || !unit->IsNonMeleeSpellCasted(true))
                continue;

            if (bot->GetPower(POWER_RAGE) < 100 || !sServerFacade.IsWithinLOSInMap(bot, unit))
                continue;
        }
        else if (isIntimidation)
        {
            if (!unit->IsNonMeleeSpellCasted(true))
                continue;

            Pet* pet = bot->GetPet();
            if (!pet || !sServerFacade.IsAlive(pet) || sServerFacade.GetDistance2d(pet, unit) > 30.0f)
                continue;

            if (!pet->IsWithinLOSInMap(unit, true))
                continue;
        }
        else if (isSpecialCcOrBurn)
        {
            if (!spellId || !bot->IsSpellReady(spellId) || !unit->IsNonMeleeSpellCasted(true))
                continue;

            if (!ai->CanCastSpell(spellId, unit, 0, true))
                continue;
        }
        else if (!ai->IsInterruptableSpellCasting(unit, spell))
        {
            continue;
        }

        Spell* curSpell = unit->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!curSpell || !curSpell->m_spellInfo || !IsPositiveSpell(curSpell->m_spellInfo))
            curSpell = unit->GetCurrentSpell(CURRENT_CHANNELED_SPELL);

        if (curSpell && curSpell->m_spellInfo && IsPositiveSpell(curSpell->m_spellInfo))
        {
            if (checkInterruptClaim)
            {
                if (SquadBlackboard::ClassifyInterruptSpell(curSpell->m_spellInfo) == InterruptPriority::None)
                    continue;
                if (squad->IsInterruptAlreadyClaimed(unit->GetObjectGuid(), curSpell->m_spellInfo->Id, bot->GetObjectGuid()))
                    continue;
            }
            return unit->GetObjectGuid();
        }
    }

    return ObjectGuid();
}
