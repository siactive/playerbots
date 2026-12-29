#include "playerbot/playerbot.h"
#include "ScarletMonasteryDungeonStrategies.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Spells/Spell.h"

using namespace ai;

namespace
{
    Creature* FindSmStratBoss(Player* bot, uint32 entry, float range)
    {
        if (!bot || !bot->IsInWorld())
            return nullptr;
        std::list<Unit*> list;
        MaNGOS::AllCreaturesOfEntryInRangeCheck u_check(bot, entry, range);
        MaNGOS::UnitListSearcher<MaNGOS::AllCreaturesOfEntryInRangeCheck> searcher(list, u_check);
        Cell::VisitAllObjects(bot, searcher, range, ai::IsInParallelBotSense());
        for (Unit* u : list)
        {
            if (u && u->IsAlive())
                return static_cast<Creature*>(u);
        }
        return nullptr;
    }

    bool IsSmOffensiveAction(Action* action)
    {
        if (!action)
            return false;
        if (action->getThreatType() != ActionThreatType::ACTION_THREAT_NONE)
            return true;
        std::string const& name = action->getName();
        return name == "attack" || name == "reach melee" || name == "shoot" || name == "wand" ||
               name == "melee" || name == "auto shot" || name == "attack anything";
    }

    bool IsSmMeleeAction(Action* action)
    {
        if (!action)
            return false;
        std::string const& name = action->getName();
        return name == "attack" || name == "reach melee" || name == "melee" ||
               name == "heroic strike" || name == "cleave" || name == "sinister strike" ||
               name == "backstab" || name == "eviscerate" || name == "rend" ||
               name == "mortal strike" || name == "bloodthirst" || name == "maul" ||
               name == "swipe" || name == "claw" || name == "rake" || name == "rip" ||
               name == "seal of command" || name == "raptor strike" || name == "wing clip" ||
               name == "mongoose bite" || name == "counterattack" || name == "overpower" ||
               name == "execute" || name == "sunder armor" || name == "revenge" ||
               name == "hamstring" || name == "shield slam" || name == "charge" || name == "intercept";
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

    class SmDoanMultiplier : public Multiplier
    {
    public:
        SmDoanMultiplier(PlayerbotAI* ai) : Multiplier(ai, "sm doan") {}

        float GetValue(Action* action) override
        {
            if (!action)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 189)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "sm doan evade" || name == "sm doan dispel")
                return 1.0f;

            if (!IsSmOffensiveAction(action) && !IsSmMeleeAction(action))
                return 1.0f;

            Creature* doan = FindSmStratBoss(bot, 6487, 60.0f);
            if (doan && IsSmDoanBubbleOrDetonation(doan))
                return 0.0f;

            return 1.0f;
        }
    };

    class SmHerodMultiplier : public Multiplier
    {
    public:
        SmHerodMultiplier(PlayerbotAI* ai) : Multiplier(ai, "sm herod") {}

        float GetValue(Action* action) override
        {
            if (!action)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 189)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "sm herod evade")
                return 1.0f;

            if (!IsSmOffensiveAction(action) && !IsSmMeleeAction(action))
                return 1.0f;

            Creature* herod = FindSmStratBoss(bot, 3975, 55.0f);
            if (herod && IsSmHerodWhirlwinding(herod))
                return 0.0f;

            return 1.0f;
        }
    };
}

void ScarletMonasteryDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sm start thalnos", NextAction::array(0, new NextAction("enable sm thalnos fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end thalnos", NextAction::array(0, new NextAction("disable sm thalnos fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm start loksey", NextAction::array(0, new NextAction("enable sm loksey fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end loksey", NextAction::array(0, new NextAction("disable sm loksey fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm start doan", NextAction::array(0, new NextAction("enable sm doan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end doan", NextAction::array(0, new NextAction("disable sm doan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm start herod", NextAction::array(0, new NextAction("enable sm herod fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end herod", NextAction::array(0, new NextAction("disable sm herod fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm start fairbanks", NextAction::array(0, new NextAction("enable sm fairbanks fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end fairbanks", NextAction::array(0, new NextAction("disable sm fairbanks fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm start cathedral", NextAction::array(0, new NextAction("enable sm cathedral fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end cathedral", NextAction::array(0, new NextAction("disable sm cathedral fight strategy", 100.0f), NULL)));
}

void ScarletMonasteryDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sm end thalnos", NextAction::array(0, new NextAction("disable sm thalnos fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end loksey", NextAction::array(0, new NextAction("disable sm loksey fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end doan", NextAction::array(0, new NextAction("disable sm doan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end herod", NextAction::array(0, new NextAction("disable sm herod fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end fairbanks", NextAction::array(0, new NextAction("disable sm fairbanks fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm end cathedral", NextAction::array(0, new NextAction("disable sm cathedral fight strategy", 100.0f), NULL)));
}

void ScarletMonasteryDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClearChildren = "-sm thalnos,-sm loksey,-sm doan,-sm herod,-sm fairbanks,-sm cathedral";
        ai->ChangeStrategy(kClearChildren, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClearChildren, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClearChildren, BotState::BOT_STATE_REACTION);
    }
}

void ThalnosFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    (void)triggers;
}

void LokseyFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    (void)triggers;
}

void DoanFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sm doan evade", NextAction::array(0, new NextAction("sm doan evade", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm doan restore pet", NextAction::array(0, new NextAction("sm doan restore pet", 90.0f), NULL)));
    triggers.push_back(new TriggerNode("sm doan dispel", NextAction::array(0, new NextAction("sm doan dispel", 96.0f), NULL)));
}

void DoanFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new SmDoanMultiplier(ai));
}

void HerodFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sm herod evade", NextAction::array(0, new NextAction("sm herod evade", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm herod restore pet", NextAction::array(0, new NextAction("sm herod restore pet", 90.0f), NULL)));
}

void HerodFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new SmHerodMultiplier(ai));
}

void FairbanksFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sm fairbanks interrupt", NextAction::array(0, new NextAction("sm fairbanks interrupt", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("sm fairbanks purge", NextAction::array(0, new NextAction("sm fairbanks purge", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("sm fairbanks decurse", NextAction::array(0, new NextAction("sm fairbanks decurse", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("sm fairbanks dispel", NextAction::array(0, new NextAction("sm fairbanks dispel", 95.0f), NULL)));
}

void MograineWhitemaneFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sm cathedral interrupt", NextAction::array(0, new NextAction("sm cathedral interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sm cathedral switch whitemane", NextAction::array(0, new NextAction("sm cathedral switch whitemane", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("sm cathedral tank both", NextAction::array(0, new NextAction("sm cathedral tank both", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("sm cathedral purge", NextAction::array(0, new NextAction("sm cathedral purge", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("sm cathedral dispel mc", NextAction::array(0, new NextAction("sm cathedral dispel mc", 95.0f), NULL)));
}

void MograineWhitemaneFightStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    (void)triggers;
}
