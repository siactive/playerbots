#include "playerbot/playerbot.h"
#include "ClassicHighDungeonStrategies.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Spells/Spell.h"

using namespace ai;

namespace
{
    Creature* FindHighStratBoss(Player* bot, uint32 entry, float range)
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

    bool IsHighOffensiveAction(Action* action)
    {
        if (!action)
            return false;
        if (action->getThreatType() != ActionThreatType::ACTION_THREAT_NONE)
            return true;
        std::string const& name = action->getName();
        return name == "attack" || name == "reach melee" || name == "shoot" || name == "wand" ||
               name == "melee" || name == "auto shot" || name == "attack anything";
    }

    bool IsHighMeleeAction(Action* action)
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

    bool IsRendWhirlwindActive(Creature const* rend)
    {
        if (!rend)
            return false;
        if (rend->HasAura(13736 /*Whirlwind*/))
            return true;
        if (Spell const* sp = rend->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
            if (sp->m_spellInfo && sp->m_spellInfo->Id == 13736)
                return true;
        if (Spell const* sp = rend->GetCurrentSpell(CURRENT_GENERIC_SPELL))
            if (sp->m_spellInfo && sp->m_spellInfo->Id == 13736)
                return true;
        return false;
    }

    class BrsRendMultiplier : public Multiplier
    {
    public:
        BrsRendMultiplier(PlayerbotAI* ai) : Multiplier(ai, "brs rend gyth") {}

        float GetValue(Action* action) override
        {
            if (!action)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 229)
                return 1.0f;
            if (PlayerbotAI::IsTank(bot) || ai->IsHeal(bot) || ai->IsRanged(bot))
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "brs rend evade" || name == "brs rend dispel flank taunt")
                return 1.0f;

            if (!IsHighMeleeAction(action) && !IsHighOffensiveAction(action))
                return 1.0f;

            Creature* rend = FindHighStratBoss(bot, 10429, 45.0f);
            if (rend && IsRendWhirlwindActive(rend))
                return 0.0f;

            return 1.0f;
        }
    };
}

// 1. Blackrock Depths (Map 230)
void BlackrockDepthsDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd start emperor", NextAction::array(0, new NextAction("enable brd emperor fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end emperor", NextAction::array(0, new NextAction("disable brd emperor fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd start flamelash", NextAction::array(0, new NextAction("enable brd flamelash fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end flamelash", NextAction::array(0, new NextAction("disable brd flamelash fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd start angerforge", NextAction::array(0, new NextAction("enable brd angerforge fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end angerforge", NextAction::array(0, new NextAction("disable brd angerforge fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd start baelgar", NextAction::array(0, new NextAction("enable brd baelgar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end baelgar", NextAction::array(0, new NextAction("disable brd baelgar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd start loregrain", NextAction::array(0, new NextAction("enable brd loregrain fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end loregrain", NextAction::array(0, new NextAction("disable brd loregrain fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd start gerstahn", NextAction::array(0, new NextAction("enable brd gerstahn fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end gerstahn", NextAction::array(0, new NextAction("disable brd gerstahn fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd start incendius", NextAction::array(0, new NextAction("enable brd incendius fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end incendius", NextAction::array(0, new NextAction("disable brd incendius fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd start darkvire magmus", NextAction::array(0, new NextAction("enable brd darkvire magmus fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end darkvire magmus", NextAction::array(0, new NextAction("disable brd darkvire magmus fight strategy", 100.0f), NULL)));
}
void BlackrockDepthsDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd end emperor", NextAction::array(0, new NextAction("disable brd emperor fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end flamelash", NextAction::array(0, new NextAction("disable brd flamelash fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end angerforge", NextAction::array(0, new NextAction("disable brd angerforge fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end baelgar", NextAction::array(0, new NextAction("disable brd baelgar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end loregrain", NextAction::array(0, new NextAction("disable brd loregrain fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end gerstahn", NextAction::array(0, new NextAction("disable brd gerstahn fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end incendius", NextAction::array(0, new NextAction("disable brd incendius fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd end darkvire magmus", NextAction::array(0, new NextAction("disable brd darkvire magmus fight strategy", 100.0f), NULL)));
}
void BlackrockDepthsDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-brd emperor,-brd flamelash,-brd angerforge,-brd baelgar,-brd loregrain,-brd gerstahn,-brd incendius,-brd darkvire magmus";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void BrdEmperorFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd emperor interrupt purge", NextAction::array(0, new NextAction("brd emperor interrupt purge", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brd emperor focus", NextAction::array(0, new NextAction("brd emperor focus", 96.0f), NULL)));
}
void BrdFlamelashFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd flamelash spirits", NextAction::array(0, new NextAction("brd flamelash spirits", 100.0f), NULL)));
}
void BrdAngerforgeFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd angerforge adds", NextAction::array(0, new NextAction("brd angerforge adds", 98.0f), NULL)));
}
void BrdBaelgarFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd baelgar adds", NextAction::array(0, new NextAction("brd baelgar adds", 96.0f), NULL)));
}
void BrdLoregrainFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd loregrain mechanics", NextAction::array(0, new NextAction("brd loregrain mechanics", 98.0f), NULL)));
}
void BrdGerstahnFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd gerstahn mechanics", NextAction::array(0, new NextAction("brd gerstahn mechanics", 98.0f), NULL)));
}
void BrdIncendiusFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd incendius mechanics", NextAction::array(0, new NextAction("brd incendius mechanics", 98.0f), NULL)));
}
void BrdDarkvireMagmusFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brd darkvire magmus mechanics", NextAction::array(0, new NextAction("brd darkvire magmus mechanics", 98.0f), NULL)));
}

// 2. Blackrock Spire (Map 229)
void BlackrockSpireDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs start drakkisath", NextAction::array(0, new NextAction("enable brs drakkisath fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end drakkisath", NextAction::array(0, new NextAction("disable brs drakkisath fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs start rend gyth", NextAction::array(0, new NextAction("enable brs rend gyth fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end rend gyth", NextAction::array(0, new NextAction("disable brs rend gyth fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs start beast", NextAction::array(0, new NextAction("enable brs beast fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end beast", NextAction::array(0, new NextAction("disable brs beast fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs start emberseer", NextAction::array(0, new NextAction("enable brs emberseer fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end emberseer", NextAction::array(0, new NextAction("disable brs emberseer fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs start wyrmthalak", NextAction::array(0, new NextAction("enable brs wyrmthalak fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end wyrmthalak", NextAction::array(0, new NextAction("disable brs wyrmthalak fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs start smolderweb", NextAction::array(0, new NextAction("enable brs smolderweb fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end smolderweb", NextAction::array(0, new NextAction("disable brs smolderweb fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs start voshgajin", NextAction::array(0, new NextAction("enable brs voshgajin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end voshgajin", NextAction::array(0, new NextAction("disable brs voshgajin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs start voone", NextAction::array(0, new NextAction("enable brs voone fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end voone", NextAction::array(0, new NextAction("disable brs voone fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs start omokk", NextAction::array(0, new NextAction("enable brs omokk fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end omokk", NextAction::array(0, new NextAction("disable brs omokk fight strategy", 100.0f), NULL)));
}
void BlackrockSpireDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs end drakkisath", NextAction::array(0, new NextAction("disable brs drakkisath fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end rend gyth", NextAction::array(0, new NextAction("disable brs rend gyth fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end beast", NextAction::array(0, new NextAction("disable brs beast fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end emberseer", NextAction::array(0, new NextAction("disable brs emberseer fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end wyrmthalak", NextAction::array(0, new NextAction("disable brs wyrmthalak fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end smolderweb", NextAction::array(0, new NextAction("disable brs smolderweb fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end voshgajin", NextAction::array(0, new NextAction("disable brs voshgajin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end voone", NextAction::array(0, new NextAction("disable brs voone fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs end omokk", NextAction::array(0, new NextAction("disable brs omokk fight strategy", 100.0f), NULL)));
}
void BlackrockSpireDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-brs drakkisath,-brs rend gyth,-brs beast,-brs emberseer,-brs wyrmthalak,-brs smolderweb,-brs voshgajin,-brs voone,-brs omokk";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void BrsDrakkisathFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs drakkisath conflag taunt", NextAction::array(0, new NextAction("brs drakkisath conflag taunt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs drakkisath guards", NextAction::array(0, new NextAction("brs drakkisath guards", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("brs drakkisath flank", NextAction::array(0, new NextAction("brs drakkisath flank", 94.0f), NULL)));
}
void BrsRendGythFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs rend evade", NextAction::array(0, new NextAction("brs rend evade", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("brs rend dispel flank taunt", NextAction::array(0, new NextAction("brs rend dispel flank taunt", 97.0f), NULL)));
}
void BrsRendGythFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new BrsRendMultiplier(ai));
}
void BrsBeastFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs beast fear dispel taunt", NextAction::array(0, new NextAction("brs beast fear dispel taunt", 99.0f), NULL)));
}
void BrsEmberseerFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs emberseer mechanics", NextAction::array(0, new NextAction("brs emberseer mechanics", 98.0f), NULL)));
}
void BrsWyrmthalakFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs wyrmthalak adds flank taunt", NextAction::array(0, new NextAction("brs wyrmthalak adds flank taunt", 97.0f), NULL)));
}
void BrsSmolderwebFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs smolderweb cleanse", NextAction::array(0, new NextAction("brs smolderweb cleanse", 98.0f), NULL)));
}
void BrsVoshgajinFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs voshgajin dispel", NextAction::array(0, new NextAction("brs voshgajin dispel", 99.0f), NULL)));
}
void BrsVooneFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs voone flank taunt", NextAction::array(0, new NextAction("brs voone flank taunt", 95.0f), NULL)));
}
void BrsOmokkFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("brs omokk taunt frenzy", NextAction::array(0, new NextAction("brs omokk taunt frenzy", 96.0f), NULL)));
}

// 3. Dire Maul (Map 429)
void DireMaulDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm start alzzin", NextAction::array(0, new NextAction("enable dm alzzin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end alzzin", NextAction::array(0, new NextAction("disable dm alzzin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start hydrospawn", NextAction::array(0, new NextAction("enable dm hydrospawn fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end hydrospawn", NextAction::array(0, new NextAction("disable dm hydrospawn fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start zevrim", NextAction::array(0, new NextAction("enable dm zevrim fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end zevrim", NextAction::array(0, new NextAction("disable dm zevrim fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start lethtendris", NextAction::array(0, new NextAction("enable dm lethtendris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end lethtendris", NextAction::array(0, new NextAction("disable dm lethtendris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start tendris", NextAction::array(0, new NextAction("enable dm tendris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end tendris", NextAction::array(0, new NextAction("disable dm tendris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start immolthar", NextAction::array(0, new NextAction("enable dm immolthar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end immolthar", NextAction::array(0, new NextAction("disable dm immolthar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start tortheldrin", NextAction::array(0, new NextAction("enable dm tortheldrin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end tortheldrin", NextAction::array(0, new NextAction("disable dm tortheldrin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start kalendris", NextAction::array(0, new NextAction("enable dm kalendris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end kalendris", NextAction::array(0, new NextAction("disable dm kalendris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start gordok", NextAction::array(0, new NextAction("enable dm gordok fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end gordok", NextAction::array(0, new NextAction("disable dm gordok fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start kromcrush", NextAction::array(0, new NextAction("enable dm kromcrush fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end kromcrush", NextAction::array(0, new NextAction("disable dm kromcrush fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm start guards", NextAction::array(0, new NextAction("enable dm guards fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end guards", NextAction::array(0, new NextAction("disable dm guards fight strategy", 100.0f), NULL)));
}
void DireMaulDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm end alzzin", NextAction::array(0, new NextAction("disable dm alzzin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end hydrospawn", NextAction::array(0, new NextAction("disable dm hydrospawn fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end zevrim", NextAction::array(0, new NextAction("disable dm zevrim fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end lethtendris", NextAction::array(0, new NextAction("disable dm lethtendris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end tendris", NextAction::array(0, new NextAction("disable dm tendris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end immolthar", NextAction::array(0, new NextAction("disable dm immolthar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end tortheldrin", NextAction::array(0, new NextAction("disable dm tortheldrin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end kalendris", NextAction::array(0, new NextAction("disable dm kalendris fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end gordok", NextAction::array(0, new NextAction("disable dm gordok fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end kromcrush", NextAction::array(0, new NextAction("disable dm kromcrush fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm end guards", NextAction::array(0, new NextAction("disable dm guards fight strategy", 100.0f), NULL)));
}
void DireMaulDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-dm alzzin,-dm hydrospawn,-dm zevrim,-dm lethtendris,-dm tendris,-dm immolthar,-dm tortheldrin,-dm kalendris,-dm gordok,-dm kromcrush,-dm guards";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void DmAlzzinFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm alzzin interrupt purge", NextAction::array(0, new NextAction("dm alzzin interrupt purge", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("dm alzzin minions taunt", NextAction::array(0, new NextAction("dm alzzin minions taunt", 97.0f), NULL)));
}
void DmHydrospawnFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm hydrospawn adds dispel taunt", NextAction::array(0, new NextAction("dm hydrospawn adds dispel taunt", 97.0f), NULL)));
}
void DmZevrimFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm zevrim mechanics", NextAction::array(0, new NextAction("dm zevrim mechanics", 98.0f), NULL)));
}
void DmLethtendrisFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm lethtendris mechanics", NextAction::array(0, new NextAction("dm lethtendris mechanics", 99.0f), NULL)));
}
void DmTendrisFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm tendris adds taunt", NextAction::array(0, new NextAction("dm tendris adds taunt", 96.0f), NULL)));
}
void DmImmoltharFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm immolthar eye", NextAction::array(0, new NextAction("dm immolthar eye", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm immolthar disease frenzy", NextAction::array(0, new NextAction("dm immolthar disease frenzy", 97.0f), NULL)));
}
void DmTortheldrinFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm tortheldrin taunt", NextAction::array(0, new NextAction("dm tortheldrin taunt", 100.0f), NULL)));
}
void DmKalendrisFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm kalendris mechanics", NextAction::array(0, new NextAction("dm kalendris mechanics", 99.0f), NULL)));
}
void DmGordokFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm gordok chorush", NextAction::array(0, new NextAction("dm gordok chorush", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("dm gordok flank taunt", NextAction::array(0, new NextAction("dm gordok flank taunt", 96.0f), NULL)));
}
void DmKromcrushFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm kromcrush adds fear flank", NextAction::array(0, new NextAction("dm kromcrush adds fear flank", 99.0f), NULL)));
}
void DmGuardsFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("dm guards taunt frenzy", NextAction::array(0, new NextAction("dm guards taunt frenzy", 96.0f), NULL)));
}

// 4. Scholomance (Map 289)
void ScholomanceDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("scholo start jandice", NextAction::array(0, new NextAction("enable scholo jandice fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end jandice", NextAction::array(0, new NextAction("disable scholo jandice fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo start ras", NextAction::array(0, new NextAction("enable scholo ras fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end ras", NextAction::array(0, new NextAction("disable scholo ras fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo start rattlegore", NextAction::array(0, new NextAction("enable scholo rattlegore fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end rattlegore", NextAction::array(0, new NextAction("disable scholo rattlegore fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo start kirtonos", NextAction::array(0, new NextAction("enable scholo kirtonos fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end kirtonos", NextAction::array(0, new NextAction("disable scholo kirtonos fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo start vectus marduk", NextAction::array(0, new NextAction("enable scholo vectus marduk fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end vectus marduk", NextAction::array(0, new NextAction("disable scholo vectus marduk fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo start minibosses", NextAction::array(0, new NextAction("enable scholo minibosses fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end minibosses", NextAction::array(0, new NextAction("disable scholo minibosses fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo start gandling", NextAction::array(0, new NextAction("enable scholo gandling fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end gandling", NextAction::array(0, new NextAction("disable scholo gandling fight strategy", 100.0f), NULL)));
}
void ScholomanceDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("scholo end jandice", NextAction::array(0, new NextAction("disable scholo jandice fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end ras", NextAction::array(0, new NextAction("disable scholo ras fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end rattlegore", NextAction::array(0, new NextAction("disable scholo rattlegore fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end kirtonos", NextAction::array(0, new NextAction("disable scholo kirtonos fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end vectus marduk", NextAction::array(0, new NextAction("disable scholo vectus marduk fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end minibosses", NextAction::array(0, new NextAction("disable scholo minibosses fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo end gandling", NextAction::array(0, new NextAction("disable scholo gandling fight strategy", 100.0f), NULL)));
}
void ScholomanceDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-scholo jandice,-scholo ras,-scholo rattlegore,-scholo kirtonos,-scholo vectus marduk,-scholo minibosses,-scholo gandling";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void ScholoJandiceFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("scholo jandice illusions", NextAction::array(0, new NextAction("scholo jandice illusions", 99.0f), NULL)));
}
void ScholoRasFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("scholo ras interrupt purge dispel", NextAction::array(0, new NextAction("scholo ras interrupt purge dispel", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("scholo ras taunt", NextAction::array(0, new NextAction("scholo ras taunt", 97.0f), NULL)));
}
void ScholoRattlegoreFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("scholo rattlegore taunt", NextAction::array(0, new NextAction("scholo rattlegore taunt", 97.0f), NULL)));
}
void ScholoKirtonosFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("scholo kirtonos mechanics", NextAction::array(0, new NextAction("scholo kirtonos mechanics", 99.0f), NULL)));
}
void ScholoVectusMardukFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("scholo vectus marduk mechanics", NextAction::array(0, new NextAction("scholo vectus marduk mechanics", 98.0f), NULL)));
}
void ScholoMinibossesFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("scholo minibosses mechanics", NextAction::array(0, new NextAction("scholo minibosses mechanics", 99.0f), NULL)));
}
void ScholoGandlingFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("scholo gandling mechanics", NextAction::array(0, new NextAction("scholo gandling mechanics", 98.0f), NULL)));
}

// 5. Stratholme (Map 329)
void StratholmeDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat start anastari", NextAction::array(0, new NextAction("enable strat anastari fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end anastari", NextAction::array(0, new NextAction("disable strat anastari fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat start balnazzar", NextAction::array(0, new NextAction("enable strat balnazzar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end balnazzar", NextAction::array(0, new NextAction("disable strat balnazzar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat start willey", NextAction::array(0, new NextAction("enable strat willey fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end willey", NextAction::array(0, new NextAction("disable strat willey fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat start ramstein", NextAction::array(0, new NextAction("enable strat ramstein fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end ramstein", NextAction::array(0, new NextAction("disable strat ramstein fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat start rivendare", NextAction::array(0, new NextAction("enable strat rivendare fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end rivendare", NextAction::array(0, new NextAction("disable strat rivendare fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat start maleki", NextAction::array(0, new NextAction("enable strat maleki fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end maleki", NextAction::array(0, new NextAction("disable strat maleki fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat start nerubenkan", NextAction::array(0, new NextAction("enable strat nerubenkan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end nerubenkan", NextAction::array(0, new NextAction("disable strat nerubenkan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat start barthilas", NextAction::array(0, new NextAction("enable strat barthilas fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end barthilas", NextAction::array(0, new NextAction("disable strat barthilas fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat start galford", NextAction::array(0, new NextAction("enable strat galford fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end galford", NextAction::array(0, new NextAction("disable strat galford fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat start forresten timmy", NextAction::array(0, new NextAction("enable strat forresten timmy fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end forresten timmy", NextAction::array(0, new NextAction("disable strat forresten timmy fight strategy", 100.0f), NULL)));
}
void StratholmeDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat end anastari", NextAction::array(0, new NextAction("disable strat anastari fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end balnazzar", NextAction::array(0, new NextAction("disable strat balnazzar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end willey", NextAction::array(0, new NextAction("disable strat willey fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end ramstein", NextAction::array(0, new NextAction("disable strat ramstein fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end rivendare", NextAction::array(0, new NextAction("disable strat rivendare fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end maleki", NextAction::array(0, new NextAction("disable strat maleki fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end nerubenkan", NextAction::array(0, new NextAction("disable strat nerubenkan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end barthilas", NextAction::array(0, new NextAction("disable strat barthilas fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end galford", NextAction::array(0, new NextAction("disable strat galford fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat end forresten timmy", NextAction::array(0, new NextAction("disable strat forresten timmy fight strategy", 100.0f), NULL)));
}
void StratholmeDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-strat anastari,-strat balnazzar,-strat willey,-strat ramstein,-strat rivendare,-strat maleki,-strat nerubenkan,-strat barthilas,-strat galford,-strat forresten timmy";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void StratAnastariFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat anastari possess", NextAction::array(0, new NextAction("strat anastari possess", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat anastari dispel interrupt", NextAction::array(0, new NextAction("strat anastari dispel interrupt", 98.0f), NULL)));
}
void StratBalnazzarFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat balnazzar mechanics", NextAction::array(0, new NextAction("strat balnazzar mechanics", 99.0f), NULL)));
}
void StratWilleyFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat willey riflemen taunt", NextAction::array(0, new NextAction("strat willey riflemen taunt", 98.0f), NULL)));
}
void StratRamsteinFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat ramstein taunt", NextAction::array(0, new NextAction("strat ramstein taunt", 100.0f), NULL)));
}
void StratRivendareFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat rivendare skeletons", NextAction::array(0, new NextAction("strat rivendare skeletons", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("strat rivendare flank", NextAction::array(0, new NextAction("strat rivendare flank", 94.0f), NULL)));
}
void StratMalekiFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat maleki interrupt taunt", NextAction::array(0, new NextAction("strat maleki interrupt taunt", 99.0f), NULL)));
}
void StratNerubenkanFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat nerubenkan scarabs", NextAction::array(0, new NextAction("strat nerubenkan scarabs", 97.0f), NULL)));
}
void StratBarthilasFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat barthilas flank taunt", NextAction::array(0, new NextAction("strat barthilas flank taunt", 96.0f), NULL)));
}
void StratGalfordFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat galford mechanics", NextAction::array(0, new NextAction("strat galford mechanics", 98.0f), NULL)));
}
void StratForrestenTimmyFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("strat forresten timmy mechanics", NextAction::array(0, new NextAction("strat forresten timmy mechanics", 98.0f), NULL)));
}
