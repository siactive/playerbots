#include "playerbot/playerbot.h"
#include "ClassicMidDungeonStrategies.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Spells/Spell.h"

using namespace ai;

namespace
{
    Creature* FindMidStratBoss(Player* bot, uint32 entry, float range)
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

    bool IsMidOffensiveAction(Action* action)
    {
        if (!action)
            return false;
        if (action->getThreatType() != ActionThreatType::ACTION_THREAT_NONE)
            return true;
        std::string const& name = action->getName();
        return name == "attack" || name == "reach melee" || name == "shoot" || name == "wand" ||
               name == "melee" || name == "auto shot" || name == "attack anything";
    }

    bool IsMidMeleeAction(Action* action)
    {
        if (!action)
            return false;
        std::string const& name = action->getName();
        return name == "attack" || name == "reach melee" || name == "melee" ||
               name == "heroic strike" || name == "cleave" || name == "sinister strike" ||
               name == "backstab" || name == "eviscerate" || name == "rend" ||
               name == "mortal strike" || name == "bloodthirst" || name == "maul" ||
               name == "swipe" || name == "claw" || name == "rake" || name == "rip" ||
               name == "raptor strike" || name == "wing clip" || name == "overpower" ||
               name == "execute" || name == "sunder armor" || name == "revenge" ||
               name == "hamstring" || name == "shield slam" || name == "charge" || name == "intercept";
    }

    bool IsPrincessDustFieldActive(Creature const* princess)
    {
        if (!princess)
            return false;
        if (princess->HasAura(21909 /*Dust Field*/))
            return true;
        if (Spell const* sp = princess->GetCurrentSpell(CURRENT_GENERIC_SPELL))
            return sp->m_spellInfo && sp->m_spellInfo->Id == 21909;
        return false;
    }

    class MaraPrincessMultiplier : public Multiplier
    {
    public:
        MaraPrincessMultiplier(PlayerbotAI* ai) : Multiplier(ai, "mara princess") {}

        float GetValue(Action* action) override
        {
            if (!action)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 349)
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "mara princess evade" || name == "mara princess fear" || name == "mara princess taunt")
                return 1.0f;

            if (!IsMidOffensiveAction(action) && !IsMidMeleeAction(action))
                return 1.0f;

            Creature* princess = FindMidStratBoss(bot, 12201, 55.0f);
            if (princess && IsPrincessDustFieldActive(princess))
                return 0.0f;

            return 1.0f;
        }
    };
}

// 1. Shadowfang Keep (Map 33)
void ShadowfangKeepDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sfk start arugal", NextAction::array(0, new NextAction("enable sfk arugal fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sfk end arugal", NextAction::array(0, new NextAction("disable sfk arugal fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sfk start nandos", NextAction::array(0, new NextAction("enable sfk nandos fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sfk end nandos", NextAction::array(0, new NextAction("disable sfk nandos fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sfk start odo", NextAction::array(0, new NextAction("enable sfk odo fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sfk end odo", NextAction::array(0, new NextAction("disable sfk odo fight strategy", 100.0f), NULL)));
}
void ShadowfangKeepDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sfk end arugal", NextAction::array(0, new NextAction("disable sfk arugal fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sfk end nandos", NextAction::array(0, new NextAction("disable sfk nandos fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sfk end odo", NextAction::array(0, new NextAction("disable sfk odo fight strategy", 100.0f), NULL)));
}
void ShadowfangKeepDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-sfk arugal,-sfk nandos,-sfk odo";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void SfkArugalFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sfk arugal decurse", NextAction::array(0, new NextAction("sfk arugal decurse", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("sfk arugal interrupt", NextAction::array(0, new NextAction("sfk arugal interrupt", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("sfk arugal reposition", NextAction::array(0, new NextAction("sfk arugal reposition", 94.0f), NULL)));
}
void SfkNandosFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sfk nandos worgs", NextAction::array(0, new NextAction("sfk nandos worgs", 96.0f), NULL)));
}
void SfkOdoFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("sfk odo rage", NextAction::array(0, new NextAction("sfk odo rage", 95.0f), NULL)));
}

// 2. Blackfathom Deeps (Map 48)
void BlackfathomDeepsDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bfd start kelris", NextAction::array(0, new NextAction("enable bfd kelris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("bfd end kelris", NextAction::array(0, new NextAction("disable bfd kelris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("bfd start akumai", NextAction::array(0, new NextAction("enable bfd akumai fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("bfd end akumai", NextAction::array(0, new NextAction("disable bfd akumai fight strategy", 100.0f), NULL)));
}
void BlackfathomDeepsDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bfd end kelris", NextAction::array(0, new NextAction("disable bfd kelris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("bfd end akumai", NextAction::array(0, new NextAction("disable bfd akumai fight strategy", 100.0f), NULL)));
}
void BlackfathomDeepsDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-bfd kelris,-bfd akumai";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void BfdKelrisFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bfd kelris interrupt", NextAction::array(0, new NextAction("bfd kelris interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("bfd kelris dispel", NextAction::array(0, new NextAction("bfd kelris dispel", 98.0f), NULL)));
}
void BfdAkumaiFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bfd akumai poison", NextAction::array(0, new NextAction("bfd akumai poison", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("bfd akumai flank", NextAction::array(0, new NextAction("bfd akumai flank", 94.0f), NULL)));
}

// 3. Gnomeregan (Map 90)
void GnomereganDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("gnomer start electrocutioner", NextAction::array(0, new NextAction("enable gnomer electrocutioner fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer end electrocutioner", NextAction::array(0, new NextAction("disable gnomer electrocutioner fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer start pummeler", NextAction::array(0, new NextAction("enable gnomer pummeler fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer end pummeler", NextAction::array(0, new NextAction("disable gnomer pummeler fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer start thermaplugg", NextAction::array(0, new NextAction("enable gnomer thermaplugg fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer end thermaplugg", NextAction::array(0, new NextAction("disable gnomer thermaplugg fight strategy", 100.0f), NULL)));
}
void GnomereganDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("gnomer end electrocutioner", NextAction::array(0, new NextAction("disable gnomer electrocutioner fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer end pummeler", NextAction::array(0, new NextAction("disable gnomer pummeler fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer end thermaplugg", NextAction::array(0, new NextAction("disable gnomer thermaplugg fight strategy", 100.0f), NULL)));
}
void GnomereganDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-gnomer electrocutioner,-gnomer pummeler,-gnomer thermaplugg";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void GnomerElectrocutionerFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("gnomer electrocutioner interrupt", NextAction::array(0, new NextAction("gnomer electrocutioner interrupt", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer electrocutioner spread", NextAction::array(0, new NextAction("gnomer electrocutioner spread", 94.0f), NULL)));
}
void GnomerPummelerFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("gnomer pummeler flank", NextAction::array(0, new NextAction("gnomer pummeler flank", 95.0f), NULL)));
}
void GnomerThermapluggFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("gnomer thermaplugg bomb evade", NextAction::array(0, new NextAction("gnomer thermaplugg bomb evade", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer thermaplugg bomb focus", NextAction::array(0, new NextAction("gnomer thermaplugg bomb focus", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("gnomer thermaplugg taunt", NextAction::array(0, new NextAction("gnomer thermaplugg taunt", 96.0f), NULL)));
}

// 4. Razorfen Downs (Map 129)
void RazorfenDownsDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfd start amnennar", NextAction::array(0, new NextAction("enable rfd amnennar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfd end amnennar", NextAction::array(0, new NextAction("disable rfd amnennar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfd start plaguemaw", NextAction::array(0, new NextAction("enable rfd plaguemaw fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfd end plaguemaw", NextAction::array(0, new NextAction("disable rfd plaguemaw fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfd start mordresh", NextAction::array(0, new NextAction("enable rfd mordresh fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfd end mordresh", NextAction::array(0, new NextAction("disable rfd mordresh fight strategy", 100.0f), NULL)));
}
void RazorfenDownsDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfd end amnennar", NextAction::array(0, new NextAction("disable rfd amnennar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfd end plaguemaw", NextAction::array(0, new NextAction("disable rfd plaguemaw fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfd end mordresh", NextAction::array(0, new NextAction("disable rfd mordresh fight strategy", 100.0f), NULL)));
}
void RazorfenDownsDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-rfd amnennar,-rfd plaguemaw,-rfd mordresh";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void RfdAmnennarFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfd amnennar interrupt", NextAction::array(0, new NextAction("rfd amnennar interrupt", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("rfd amnennar spectres", NextAction::array(0, new NextAction("rfd amnennar spectres", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("rfd amnennar dispel", NextAction::array(0, new NextAction("rfd amnennar dispel", 96.0f), NULL)));
}
void RfdPlaguemawFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfd plaguemaw disease", NextAction::array(0, new NextAction("rfd plaguemaw disease", 97.0f), NULL)));
}
void RfdMordreshFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfd mordresh interrupt", NextAction::array(0, new NextAction("rfd mordresh interrupt", 98.0f), NULL)));
}

// 5. Uldaman (Map 70)
void UldamanDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("uld start archaedas", NextAction::array(0, new NextAction("enable uld archaedas fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("uld end archaedas", NextAction::array(0, new NextAction("disable uld archaedas fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("uld start ironaya", NextAction::array(0, new NextAction("enable uld ironaya fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("uld end ironaya", NextAction::array(0, new NextAction("disable uld ironaya fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("uld start stone keeper", NextAction::array(0, new NextAction("enable uld stone keeper fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("uld end stone keeper", NextAction::array(0, new NextAction("disable uld stone keeper fight strategy", 100.0f), NULL)));
}
void UldamanDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("uld end archaedas", NextAction::array(0, new NextAction("disable uld archaedas fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("uld end ironaya", NextAction::array(0, new NextAction("disable uld ironaya fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("uld end stone keeper", NextAction::array(0, new NextAction("disable uld stone keeper fight strategy", 100.0f), NULL)));
}
void UldamanDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-uld archaedas,-uld ironaya,-uld stone keeper";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void UldArchaedasFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("uld archaedas adds", NextAction::array(0, new NextAction("uld archaedas adds", 97.0f), NULL)));
}
void UldIronayaFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("uld ironaya flank taunt", NextAction::array(0, new NextAction("uld ironaya flank taunt", 96.0f), NULL)));
}
void UldStoneKeeperFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("uld stone keeper evade", NextAction::array(0, new NextAction("uld stone keeper evade", 98.0f), NULL)));
}

// 6. Zul'Farrak (Map 209)
void ZulFarrakDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zf start zumrah", NextAction::array(0, new NextAction("enable zf zumrah fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf end zumrah", NextAction::array(0, new NextAction("disable zf zumrah fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf start gahzrilla", NextAction::array(0, new NextAction("enable zf gahzrilla fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf end gahzrilla", NextAction::array(0, new NextAction("disable zf gahzrilla fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf start antusul", NextAction::array(0, new NextAction("enable zf antusul fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf end antusul", NextAction::array(0, new NextAction("disable zf antusul fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf start ukorz", NextAction::array(0, new NextAction("enable zf ukorz fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf end ukorz", NextAction::array(0, new NextAction("disable zf ukorz fight strategy", 100.0f), NULL)));
}
void ZulFarrakDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zf end zumrah", NextAction::array(0, new NextAction("disable zf zumrah fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf end gahzrilla", NextAction::array(0, new NextAction("disable zf gahzrilla fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf end antusul", NextAction::array(0, new NextAction("disable zf antusul fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf end ukorz", NextAction::array(0, new NextAction("disable zf ukorz fight strategy", 100.0f), NULL)));
}
void ZulFarrakDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-zf zumrah,-zf gahzrilla,-zf antusul,-zf ukorz";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void ZfZumrahFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zf zumrah interrupt", NextAction::array(0, new NextAction("zf zumrah interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf zumrah ward adds", NextAction::array(0, new NextAction("zf zumrah ward adds", 98.0f), NULL)));
}
void ZfGahzrillaFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zf gahzrilla dispel", NextAction::array(0, new NextAction("zf gahzrilla dispel", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("zf gahzrilla taunt", NextAction::array(0, new NextAction("zf gahzrilla taunt", 96.0f), NULL)));
}
void ZfAntusulFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zf antusul interrupt", NextAction::array(0, new NextAction("zf antusul interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zf antusul totems adds", NextAction::array(0, new NextAction("zf antusul totems adds", 98.0f), NULL)));
}
void ZfUkorzFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zf ukorz adds flank", NextAction::array(0, new NextAction("zf ukorz adds flank", 96.0f), NULL)));
}

// 7. Maraudon (Map 349)
void MaraudonDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("mara start princess", NextAction::array(0, new NextAction("enable mara princess fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara end princess", NextAction::array(0, new NextAction("disable mara princess fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara start noxxion", NextAction::array(0, new NextAction("enable mara noxxion fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara end noxxion", NextAction::array(0, new NextAction("disable mara noxxion fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara start celebras", NextAction::array(0, new NextAction("enable mara celebras fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara end celebras", NextAction::array(0, new NextAction("disable mara celebras fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara start gizlock", NextAction::array(0, new NextAction("enable mara gizlock fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara end gizlock", NextAction::array(0, new NextAction("disable mara gizlock fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara start landslide", NextAction::array(0, new NextAction("enable mara landslide fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara end landslide", NextAction::array(0, new NextAction("disable mara landslide fight strategy", 100.0f), NULL)));
}
void MaraudonDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("mara end princess", NextAction::array(0, new NextAction("disable mara princess fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara end noxxion", NextAction::array(0, new NextAction("disable mara noxxion fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara end celebras", NextAction::array(0, new NextAction("disable mara celebras fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara end gizlock", NextAction::array(0, new NextAction("disable mara gizlock fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara end landslide", NextAction::array(0, new NextAction("disable mara landslide fight strategy", 100.0f), NULL)));
}
void MaraudonDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-mara princess,-mara noxxion,-mara celebras,-mara gizlock,-mara landslide";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void MaraPrincessFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("mara princess evade", NextAction::array(0, new NextAction("mara princess evade", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara princess fear", NextAction::array(0, new NextAction("mara princess fear", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("mara princess taunt", NextAction::array(0, new NextAction("mara princess taunt", 97.0f), NULL)));
}
void MaraPrincessFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new MaraPrincessMultiplier(ai));
}
void MaraNoxxionFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("mara noxxion spawns", NextAction::array(0, new NextAction("mara noxxion spawns", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("mara noxxion poison", NextAction::array(0, new NextAction("mara noxxion poison", 97.0f), NULL)));
}
void MaraCelebrasFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("mara celebras interrupt", NextAction::array(0, new NextAction("mara celebras interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("mara celebras adds", NextAction::array(0, new NextAction("mara celebras adds", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("mara celebras dispel", NextAction::array(0, new NextAction("mara celebras dispel", 96.0f), NULL)));
}
void MaraGizlockFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("mara gizlock flank spread", NextAction::array(0, new NextAction("mara gizlock flank spread", 98.0f), NULL)));
}
void MaraLandslideFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("mara landslide adds taunt", NextAction::array(0, new NextAction("mara landslide adds taunt", 96.0f), NULL)));
}

// 8. Sunken Temple (Map 109)
void SunkenTempleDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("st start eranikus", NextAction::array(0, new NextAction("enable st eranikus fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("st end eranikus", NextAction::array(0, new NextAction("disable st eranikus fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("st start jammalan", NextAction::array(0, new NextAction("enable st jammalan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("st end jammalan", NextAction::array(0, new NextAction("disable st jammalan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("st start drakes", NextAction::array(0, new NextAction("enable st drakes fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("st end drakes", NextAction::array(0, new NextAction("disable st drakes fight strategy", 100.0f), NULL)));
}
void SunkenTempleDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("st end eranikus", NextAction::array(0, new NextAction("disable st eranikus fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("st end jammalan", NextAction::array(0, new NextAction("disable st jammalan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("st end drakes", NextAction::array(0, new NextAction("disable st drakes fight strategy", 100.0f), NULL)));
}
void SunkenTempleDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-st eranikus,-st jammalan,-st drakes";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void StEranikusFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("st eranikus dispel", NextAction::array(0, new NextAction("st eranikus dispel", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("st eranikus flank taunt", NextAction::array(0, new NextAction("st eranikus flank taunt", 96.0f), NULL)));
}
void StJammalanFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("st jammalan interrupt", NextAction::array(0, new NextAction("st jammalan interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("st jammalan totem ogom", NextAction::array(0, new NextAction("st jammalan totem ogom", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("st jammalan dispel hex", NextAction::array(0, new NextAction("st jammalan dispel hex", 97.0f), NULL)));
}
void StDrakesFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("st drakes flank taunt", NextAction::array(0, new NextAction("st drakes flank taunt", 96.0f), NULL)));
}
