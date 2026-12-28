
#include "playerbot/playerbot.h"
#include "HealthTriggers.h"
#include "playerbot/strategy/values/SpellIdValue.h"

using namespace ai;

float HealthInRangeTrigger::GetValue()
{
    return AI_VALUE2(uint8, "health", GetTargetName());
}

bool HealthInRangeTrigger::IsActive()
{
    bool healthCheck = false;
    if (ai->HasStrategy("preheal", BotState::BOT_STATE_COMBAT))
    {
        Unit* target = GetTarget();
        if (target)
        {
            uint32 incDmg = AI_VALUE2(uint32, "incoming damage", GetTargetName());
            if (incDmg)
            {
                float healthPercent = GetValue();
                float incDmgPercent = float(float(incDmg) / float(target->GetMaxHealth())) * 100;
                float healthPredict = healthPercent;
                if (incDmgPercent >= healthPercent)
                    healthPredict = 0.f;
                else
                    healthPredict = healthPercent - incDmgPercent;

                healthCheck = healthPredict < maxValue && healthPredict >= minValue;
                if (healthCheck && ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT))
                {
                    std::string msg = GetTargetName() + " hp: " + std::to_string(healthPercent) + ", predicted: " + std::to_string(healthPredict);
                    ai->TellPlayerNoFacing(GetMaster(), msg);
                }
            }
            else
                healthCheck = ValueInRangeTrigger::IsActive();
        }
    }
    else
        healthCheck = ValueInRangeTrigger::IsActive();

    return healthCheck
        && !AI_VALUE2(bool, "dead", GetTargetName())
        && (!isTankRequired || (GetTarget() && GetTarget()->IsPlayer() && ai->IsTank((Player*)GetTarget(), false)));
}

bool PartyMemberDeadTrigger::IsActive()
{
	return GetTarget();
}

bool DeadTrigger::IsActive()
{
    return AI_VALUE2(bool, "dead", GetTargetName());
}

bool AoeHealTrigger::IsActive()
{
    return AI_VALUE2(uint8, "aoe heal", type) >= count;
}

bool HealTargetFullHealthTrigger::IsActive()
{
    Spell* currentSpell = bot->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    if (currentSpell && (currentSpell->getState() == SPELL_STATE_CASTING) && (currentSpell->GetCastedTime() > 0U))
    {
        // Interrupt pre casted heals if target is not injured.
        if (PlayerbotAI::IsHealSpell(currentSpell->m_spellInfo) && !bot->HasAura(14751)) // never cancel free Inner Focus
        {
            // Never cancel multi-target AoE heals (Prayer of Healing / Chain Heal) while >= 2 party members still need healing.
            if (currentSpell->m_spellInfo && currentSpell->m_spellInfo->SpellName[0])
            {
                const char* sname = currentSpell->m_spellInfo->SpellName[0];
                if ((strcmp(sname, "Prayer of Healing") == 0 || strcmp(sname, "Chain Heal") == 0) &&
                    AI_VALUE2(uint8, "aoe heal", "medium") >= 2)
                {
                    return false;
                }
            }

            std::string status = "fullhp";
            if (Unit* pTarget = currentSpell->m_targets.getUnitTarget())
            {
                bool isTank = pTarget->IsPlayer() && PlayerbotAI::IsTank((Player*)pTarget);
                uint32 directHeal = 0;
                uint32 estHeal = sPlayerbotAIConfig.smartHealerDownranking
                    ? EstimateSpellHealAmount(bot, pTarget, currentSpell->m_spellInfo, &directHeal)
                    : currentSpell->GetDamage();
                if (!directHeal)
                    directHeal = estHeal;

                float incDmg = 0.0f;
                if (sPlayerbotAIConfig.smartHealerDownranking && pTarget->IsInCombat())
                    incDmg = EstimateIncomingDamagePerSec(pTarget) * (float(currentSpell->GetCastedTime()) / 1000.0f);

                bool hpFull = pTarget->GetHealth() == pTarget->GetMaxHealth();
                if (hpFull && sPlayerbotAIConfig.smartHealerDownranking && isTank && pTarget->IsInCombat() &&
                    directHeal > 0 && incDmg >= float(directHeal) * 0.45f)
                {
                    hpFull = false; // keep landing pre-heal on actively tanking target taking real DPS
                }
                else if (!hpFull && (pTarget->GetHealthPercent() > 90.f))
                {
                    float needHeal = float(pTarget->GetMaxHealth() - pTarget->GetHealth()) + incDmg;
                    if (directHeal > 0 && float(directHeal) > needHeal && (needHeal * 100.0f / float(directHeal)) < 45.0f)
                    {
                        status = "almost fullhp";
                        hpFull = true;
                    }
                }
                if (hpFull)
                {
                    uint32 manaCost = currentSpell->GetPowerCost();
                    if (ai->HasStrategy("debug", BotState::BOT_STATE_NON_COMBAT))
                    {
                        std::string msg = "target " + status + ", can save " + std::to_string(manaCost) + " mana, cast left : " + std::to_string(currentSpell->GetCastedTime()) + "ms";
                        ai->TellPlayerNoFacing(GetMaster(), msg);
                    }
                    return true;
                }
            }
        }
    }
    return false;
}
