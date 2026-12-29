#include "playerbot/playerbot.h"
#include "ClassicLowDungeonStrategies.h"
#include "playerbot/ServerFacade.h"
#include "playerbot/strategy/actions/GenericSpellActions.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Spells/Spell.h"
#include "Spells/SpellMgr.h"

using namespace ai;

namespace
{
    Creature* FindLowStratBoss(Player* bot, uint32 entry, float range)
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

    bool IsAllowedCharlgaCastAction(Player* bot, CastSpellAction const* spellAction, Creature const* charlga)
    {
        if (!spellAction)
            return true;

        // Keep wand / bow / gun shoot actions and non-harmful support spell classes
        if (dynamic_cast<CastShootAction const*>(spellAction) ||
            dynamic_cast<CastHealingSpellAction const*>(spellAction) ||
            dynamic_cast<CastCureSpellAction const*>(spellAction) ||
            dynamic_cast<CurePartyMemberAction const*>(spellAction) ||
            dynamic_cast<CastBuffSpellAction const*>(spellAction) ||
            dynamic_cast<ResurrectPartyMemberAction const*>(spellAction) ||
            dynamic_cast<CastEnchantItemAction const*>(spellAction))
            return true;

        CastSpellAction* mutableAction = const_cast<CastSpellAction*>(spellAction);
        std::string const name = mutableAction->getName();
        if (name == "shoot" || name == "wand" || name == "auto shot" ||
            name == "counterspell" || name == "counterspell on enemy healer" ||
            name == "earth shock" || name == "pummel" || name == "shield bash" ||
            name == "kick" || name == "silence" || name == "silence on enemy healer" ||
            name == "purge" || name == "dispel magic" || name == "dispel magic on party" ||
            name == "cleanse" || name == "cleanse on party" ||
            name == "purify" || name == "purify on party" ||
            name == "cure poison" || name == "cure poison on party" ||
            name == "abolish poison" || name == "abolish poison on party" ||
            name == "remove curse" || name == "remove curse on party" ||
            name == "remove lesser curse" || name == "remove lesser curse on party")
            return true;

        uint32 const spellId = spellAction->GetSpellID();
        if (spellId)
        {
            SpellEntry const* spellInfo = sServerFacade.LookupSpellInfo(spellId);
            if (!spellInfo)
                return true;

            // Keep rage / energy / 0-mana abilities untouched
            if (spellInfo->powerType != POWER_MANA ||
                (spellInfo->manaCost == 0 && spellInfo->ManaCostPercentage == 0 && spellInfo->manaPerSecond == 0))
                return true;

            // Keep heals, buffs, friendly dispels
            if (IsPositiveSpellTargetMode(spellInfo, bot, charlga))
                return true;

            // Keep interrupts and dispels/purges
            for (uint32 i = 0; i < MAX_EFFECT_INDEX; ++i)
            {
                if (spellInfo->Effect[i] == SPELL_EFFECT_INTERRUPT_CAST ||
                    spellInfo->Effect[i] == SPELL_EFFECT_DISPEL ||
                    spellInfo->Effect[i] == SPELL_EFFECT_HEAL)
                    return true;
            }

            return false;
        }

        // Fallback if spellId has not been resolved yet: non-mana bars never spend mana
        if (bot->GetPowerType() != POWER_MANA)
            return true;
        if (mutableAction->getThreatType() == ActionThreatType::ACTION_THREAT_NONE)
            return true;

        return false;
    }

    class RfkCharlgaMultiplier : public Multiplier
    {
    public:
        RfkCharlgaMultiplier(PlayerbotAI* ai) : Multiplier(ai, "rfk charlga") {}

        float GetValue(Action* action) override
        {
            if (!action)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->IsBeingTeleported() || bot->GetMapId() != 47)
                return 1.0f;

            std::string const name = action->getName();
            if (name == "rfk charlga interrupt purge" || name == "rfk charlga spread")
                return 1.0f;

            CastSpellAction const* spellAction = dynamic_cast<CastSpellAction const*>(action);
            if (!spellAction)
                return 1.0f;

            Creature* charlga = FindLowStratBoss(bot, 4421, 55.0f);
            if (!charlga || !charlga->HasAura(8361 /*Purity*/))
                return 1.0f;

            if (IsAllowedCharlgaCastAction(bot, spellAction, charlga))
                return 1.0f;

            return 0.0f;
        }
    };
}

// 1. Ragefire Chasm (Map 389)
void RagefireChasmDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfc start taragaman", NextAction::array(0, new NextAction("enable rfc taragaman fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfc end taragaman", NextAction::array(0, new NextAction("disable rfc taragaman fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfc start jergosh", NextAction::array(0, new NextAction("enable rfc jergosh fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfc end jergosh", NextAction::array(0, new NextAction("disable rfc jergosh fight strategy", 100.0f), NULL)));
}
void RagefireChasmDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfc end taragaman", NextAction::array(0, new NextAction("disable rfc taragaman fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfc end jergosh", NextAction::array(0, new NextAction("disable rfc jergosh fight strategy", 100.0f), NULL)));
}
void RagefireChasmDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-rfc taragaman,-rfc jergosh";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void RfcTaragamanOggleflintFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfc taragaman taunt", NextAction::array(0, new NextAction("rfc taragaman taunt", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("rfc taragaman position", NextAction::array(0, new NextAction("rfc taragaman position", 96.0f), NULL)));
}
void RfcJergoshBazzalanFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfc jergosh interrupt", NextAction::array(0, new NextAction("rfc jergosh interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfc jergosh cleanse", NextAction::array(0, new NextAction("rfc jergosh cleanse", 97.0f), NULL)));
}

// 2. The Deadmines (Map 36)
void DeadminesDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("deadm start rhahkzor", NextAction::array(0, new NextAction("enable deadm rhahkzor fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm end rhahkzor", NextAction::array(0, new NextAction("disable deadm rhahkzor fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm start sneed", NextAction::array(0, new NextAction("enable deadm sneed fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm end sneed", NextAction::array(0, new NextAction("disable deadm sneed fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm start smite", NextAction::array(0, new NextAction("enable deadm smite fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm end smite", NextAction::array(0, new NextAction("disable deadm smite fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm start greenskin", NextAction::array(0, new NextAction("enable deadm greenskin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm end greenskin", NextAction::array(0, new NextAction("disable deadm greenskin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm start vancleef", NextAction::array(0, new NextAction("enable deadm vancleef fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm end vancleef", NextAction::array(0, new NextAction("disable deadm vancleef fight strategy", 100.0f), NULL)));
}
void DeadminesDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("deadm end rhahkzor", NextAction::array(0, new NextAction("disable deadm rhahkzor fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm end sneed", NextAction::array(0, new NextAction("disable deadm sneed fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm end smite", NextAction::array(0, new NextAction("disable deadm smite fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm end greenskin", NextAction::array(0, new NextAction("disable deadm greenskin fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm end vancleef", NextAction::array(0, new NextAction("disable deadm vancleef fight strategy", 100.0f), NULL)));
}
void DeadminesDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-deadm rhahkzor,-deadm sneed,-deadm smite,-deadm greenskin,-deadm vancleef";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void DeadmRhahkzorGilnidFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("deadm rhahkzor interrupt", NextAction::array(0, new NextAction("deadm rhahkzor interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm rhahkzor tank", NextAction::array(0, new NextAction("deadm rhahkzor tank", 96.0f), NULL)));
}
void DeadmSneedFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("deadm sneed fear dispel", NextAction::array(0, new NextAction("deadm sneed fear dispel", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm sneed eject", NextAction::array(0, new NextAction("deadm sneed eject", 97.0f), NULL)));
}
void DeadmSmiteFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("deadm smite reacquire", NextAction::array(0, new NextAction("deadm smite reacquire", 98.0f), NULL)));
}
void DeadmGreenskinCookieFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("deadm greenskin interrupt", NextAction::array(0, new NextAction("deadm greenskin interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("deadm greenskin mechanics", NextAction::array(0, new NextAction("deadm greenskin mechanics", 96.0f), NULL)));
}
void DeadmVanCleefFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("deadm vancleef adds", NextAction::array(0, new NextAction("deadm vancleef adds", 98.0f), NULL)));
}

// 3. Wailing Caverns (Map 43)
void WailingCavernsDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("wc start fanglords", NextAction::array(0, new NextAction("enable wc fanglords fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc end fanglords", NextAction::array(0, new NextAction("disable wc fanglords fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc start verdan", NextAction::array(0, new NextAction("enable wc verdan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc end verdan", NextAction::array(0, new NextAction("disable wc verdan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc start mutanus", NextAction::array(0, new NextAction("enable wc mutanus fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc end mutanus", NextAction::array(0, new NextAction("disable wc mutanus fight strategy", 100.0f), NULL)));
}
void WailingCavernsDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("wc end fanglords", NextAction::array(0, new NextAction("disable wc fanglords fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc end verdan", NextAction::array(0, new NextAction("disable wc verdan fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc end mutanus", NextAction::array(0, new NextAction("disable wc mutanus fight strategy", 100.0f), NULL)));
}
void WailingCavernsDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-wc fanglords,-wc verdan,-wc mutanus";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void WcFanglordsFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("wc fanglords interrupt", NextAction::array(0, new NextAction("wc fanglords interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc fanglords dispel snare", NextAction::array(0, new NextAction("wc fanglords dispel snare", 97.0f), NULL)));
}
void WcVerdanSkumKreshFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("wc verdan interrupt", NextAction::array(0, new NextAction("wc verdan interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc verdan mechanics", NextAction::array(0, new NextAction("wc verdan mechanics", 97.0f), NULL)));
}
void WcMutanusFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("wc mutanus interrupt", NextAction::array(0, new NextAction("wc mutanus interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("wc mutanus dispel taunt", NextAction::array(0, new NextAction("wc mutanus dispel taunt", 98.0f), NULL)));
}

// 4. The Stockade (Map 34)
void StockadeDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("stock start targorr", NextAction::array(0, new NextAction("enable stock targorr fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("stock end targorr", NextAction::array(0, new NextAction("disable stock targorr fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("stock start hamhock", NextAction::array(0, new NextAction("enable stock hamhock fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("stock end hamhock", NextAction::array(0, new NextAction("disable stock hamhock fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("stock start bazil", NextAction::array(0, new NextAction("enable stock bazil fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("stock end bazil", NextAction::array(0, new NextAction("disable stock bazil fight strategy", 100.0f), NULL)));
}
void StockadeDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("stock end targorr", NextAction::array(0, new NextAction("disable stock targorr fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("stock end hamhock", NextAction::array(0, new NextAction("disable stock hamhock fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("stock end bazil", NextAction::array(0, new NextAction("disable stock bazil fight strategy", 100.0f), NULL)));
}
void StockadeDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-stock targorr,-stock hamhock,-stock bazil";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void StockTargorrKamBruegalFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("stock targorr mechanics", NextAction::array(0, new NextAction("stock targorr mechanics", 97.0f), NULL)));
}
void StockHamhockFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("stock hamhock interrupt purge", NextAction::array(0, new NextAction("stock hamhock interrupt purge", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("stock hamhock spread", NextAction::array(0, new NextAction("stock hamhock spread", 94.0f), NULL)));
}
void StockBazilDextrenFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("stock bazil dispel fear", NextAction::array(0, new NextAction("stock bazil dispel fear", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("stock bazil snare", NextAction::array(0, new NextAction("stock bazil snare", 96.0f), NULL)));
}

// 5. Razorfen Kraul (Map 47)
void RazorfenKraulDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfk start halmgar", NextAction::array(0, new NextAction("enable rfk halmgar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk end halmgar", NextAction::array(0, new NextAction("disable rfk halmgar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk start jargba", NextAction::array(0, new NextAction("enable rfk jargba fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk end jargba", NextAction::array(0, new NextAction("disable rfk jargba fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk start ramtusk", NextAction::array(0, new NextAction("enable rfk ramtusk fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk end ramtusk", NextAction::array(0, new NextAction("disable rfk ramtusk fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk start charlga", NextAction::array(0, new NextAction("enable rfk charlga fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk end charlga", NextAction::array(0, new NextAction("disable rfk charlga fight strategy", 100.0f), NULL)));
}
void RazorfenKraulDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfk end halmgar", NextAction::array(0, new NextAction("disable rfk halmgar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk end jargba", NextAction::array(0, new NextAction("disable rfk jargba fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk end ramtusk", NextAction::array(0, new NextAction("disable rfk ramtusk fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk end charlga", NextAction::array(0, new NextAction("disable rfk charlga fight strategy", 100.0f), NULL)));
}
void RazorfenKraulDungeonStrategy::OnStrategyRemoved(BotState state)
{
    if (state == BotState::BOT_STATE_NON_COMBAT && ai)
    {
        static char const* const kClear = "-rfk halmgar,-rfk jargba,-rfk ramtusk,-rfk charlga";
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy(kClear, BotState::BOT_STATE_REACTION);
    }
}

void RfkRoogugHalmgarFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfk halmgar interrupt", NextAction::array(0, new NextAction("rfk halmgar interrupt", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk halmgar totems adds", NextAction::array(0, new NextAction("rfk halmgar totems adds", 97.0f), NULL)));
}
void RfkAggemJargbaFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfk jargba interrupt mc", NextAction::array(0, new NextAction("rfk jargba interrupt mc", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk jargba adds", NextAction::array(0, new NextAction("rfk jargba adds", 97.0f), NULL)));
}
void RfkRamtuskAgathelosHunterFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfk ramtusk spearhide", NextAction::array(0, new NextAction("rfk ramtusk spearhide", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk ramtusk dispel tank", NextAction::array(0, new NextAction("rfk ramtusk dispel tank", 97.0f), NULL)));
}
void RfkCharlgaFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("rfk charlga interrupt purge", NextAction::array(0, new NextAction("rfk charlga interrupt purge", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("rfk charlga spread", NextAction::array(0, new NextAction("rfk charlga spread", 94.0f), NULL)));
}
void RfkCharlgaFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new RfkCharlgaMultiplier(ai));
}
