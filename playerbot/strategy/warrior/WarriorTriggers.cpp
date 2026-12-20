
#include "playerbot/playerbot.h"
#include "WarriorTriggers.h"
#include "WarriorActions.h"

using namespace ai;

bool BloodrageBuffTrigger::IsActive()
{
    return AI_VALUE2(uint8, "health", "self target") >= sPlayerbotAIConfig.mediumHealth &&
        AI_VALUE2(uint8, "rage", "self target") < 20;
}

bool SunderArmorDebuffTrigger::IsActive()
{
    Unit* target = GetTarget();
    if (!target)
        return false;

    if (ai->IsTank(bot) && !target->IsPlayer())
        return true;

    return !ai->HasAura("sunder armor", target, true) && !HasMaxDebuffs();
}

bool ShieldBlockTrigger::IsActive()
{
    if (!BuffTrigger::IsActive())
        return false;

#ifdef MANGOSBOT_ZERO
    // Tank AI refinement: only block when holding aggro AND either taking damage or sitting on surplus rage,
    // so the 10 rage never starves the opening Sunder Armor.
    if (!AI_VALUE2(bool, "has aggro", "current target"))
        return false;

    return AI_VALUE2(uint8, "health", "self target") < 80 ||
        AI_VALUE2(uint8, "rage", "self target") >= 35;
#else
    return true;
#endif
}

bool DemoralizingShoutDebuffTrigger::IsActive()
{
    if (!DebuffTrigger::IsActive())
        return false;

#ifdef MANGOSBOT_ZERO
    // Tank AI refinement: on single-target pulls land the first Sunder Armor before Demoralizing Shout.
    if (ai->IsTank(bot))
    {
        Unit* target = GetTarget();
        if (!target)
            return false;

        Trigger* aoe = ai->GetAiObjectContext()->GetTrigger("melee light aoe");
        if (aoe && aoe->IsActive())
            return true;

        return ai->HasAura("sunder armor", target);
    }
#endif

    return true;
}

bool CommandingShoutTrigger::IsActive()
{
    uint32 comShout = AI_VALUE2(uint32, "spell id", "commanding shout");
    uint32 batShout = AI_VALUE2(uint32, "spell id", "battle shout");
    if (!(comShout || batShout))
        return false;

    if (bot->HasSpell(comShout))
        return !ai->HasAura("commanding shout", bot);

    if (bot->HasSpell(batShout))
        return !ai->HasAura("battle shout", bot);

    return false;
}
