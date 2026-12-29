#include "playerbot/playerbot.h"
#include "ZulGurubDungeonStrategies.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"

using namespace ai;

namespace
{
    Creature* FindZgStratBoss(Player* bot, uint32 entry, float range)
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

    bool IsZgOffensiveAction(Action* action)
    {
        if (!action)
            return false;
        if (action->getThreatType() != ActionThreatType::ACTION_THREAT_NONE)
            return true;
        std::string const& name = action->getName();
        return name == "attack" || name == "reach melee" || name == "shoot" || name == "wand" ||
               name == "melee" || name == "auto shot" || name == "attack anything";
    }

    Unit* GetZgDirectTarget(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot)
            return nullptr;
        if (Unit* cur = ai->GetUnit(bot->GetSelectionGuid()))
            return cur;
        return bot->GetVictim();
    }

    class ZgMandokirMultiplier : public Multiplier
    {
    public:
        ZgMandokirMultiplier(PlayerbotAI* ai) : Multiplier(ai, "zg mandokir") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 309)
                return 1.0f;

            std::string const& name = action->getName();

            // 100% total freeze on Threatening Gaze (24314): block attacks, heals, buffs, totems, potions, movement.
            if (bot->HasAura(24314))
                return (name == "zg mandokir gaze freeze") ? 1.0f : 0.0f;

            // Keep Ohgan (14988) alive until Mandokir (11382) is dead: non-tanks ignore Ohgan; tanks stop hurting <15% Ohgan.
            Unit* cur = GetZgDirectTarget(ai, bot);
            if (cur && cur->GetEntry() == 14988 && IsZgOffensiveAction(action))
            {
                if (!PlayerbotAI::IsTank(bot) || (cur->GetHealthPercent() <= 15.0f && FindZgStratBoss(bot, 11382, 80.0f)))
                    return 0.0f;
            }
            return 1.0f;
        }
    };

    class ZgThekalMultiplier : public Multiplier
    {
    public:
        ZgThekalMultiplier(PlayerbotAI* ai) : Multiplier(ai, "zg thekal") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 309 || !IsZgOffensiveAction(action))
                return 1.0f;
            if (PlayerbotAI::IsTank(bot))
                return 1.0f;

            Unit* cur = GetZgDirectTarget(ai, bot);
            if (!cur || (cur->GetEntry() != 14509 && cur->GetEntry() != 11347 && cur->GetEntry() != 11348))
                return 1.0f;

            float minHp = 100.0f;
            float maxHp = 0.0f;
            int aliveCount = 0;
            for (uint32 e : { 14509u, 11347u, 11348u })
            {
                if (Creature* z = FindZgStratBoss(bot, e, 65.0f))
                {
                    if (z->IsInCombat())
                    {
                        float const hp = z->GetHealthPercent();
                        minHp = std::min(minHp, hp);
                        maxHp = std::max(maxHp, hp);
                        ++aliveCount;
                    }
                }
            }
            if (aliveCount >= 2 && (maxHp - minHp) > 8.0f && cur->GetHealthPercent() <= minHp + 1.0f)
                return 0.0f;

            return 1.0f;
        }
    };

    class ZgJindoMultiplier : public Multiplier
    {
    public:
        ZgJindoMultiplier(PlayerbotAI* ai) : Multiplier(ai, "zg jindo") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 309 || !IsZgOffensiveAction(action))
                return 1.0f;

            Unit* cur = GetZgDirectTarget(ai, bot);
            if (cur && cur->GetEntry() == 14986 /*Shade of Jin'do*/ && !bot->HasAura(24306 /*Delusions of Jin'do*/))
                return 0.0f;

            return 1.0f;
        }
    };

    class ZgHakkarMultiplier : public Multiplier
    {
    public:
        ZgHakkarMultiplier(PlayerbotAI* ai) : Multiplier(ai, "zg hakkar") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            std::string const& name = action->getName();
            if (name == "poison cleansing totem" ||
                name == "abolish poison" ||
                name == "abolish poison on party")
                return 0.0f;
            return 1.0f;
        }
    };
}

void ZulGurubDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg start jeklik", NextAction::array(0, new NextAction("enable jeklik fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end jeklik", NextAction::array(0, new NextAction("disable jeklik fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg start venoxis", NextAction::array(0, new NextAction("enable venoxis fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end venoxis", NextAction::array(0, new NextAction("disable venoxis fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg start marli", NextAction::array(0, new NextAction("enable marli fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end marli", NextAction::array(0, new NextAction("disable marli fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg start mandokir", NextAction::array(0, new NextAction("enable mandokir fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end mandokir", NextAction::array(0, new NextAction("disable mandokir fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg start thekal", NextAction::array(0, new NextAction("enable thekal fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end thekal", NextAction::array(0, new NextAction("disable thekal fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg start arlokk", NextAction::array(0, new NextAction("enable arlokk fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end arlokk", NextAction::array(0, new NextAction("disable arlokk fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg start jindo", NextAction::array(0, new NextAction("enable jindo fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end jindo", NextAction::array(0, new NextAction("disable jindo fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg start hakkar", NextAction::array(0, new NextAction("enable hakkar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end hakkar", NextAction::array(0, new NextAction("disable hakkar fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg start edge of madness", NextAction::array(0, new NextAction("enable edge of madness fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end edge of madness", NextAction::array(0, new NextAction("disable edge of madness fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg start gahzranka", NextAction::array(0, new NextAction("enable gahzranka fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg end gahzranka", NextAction::array(0, new NextAction("disable gahzranka fight strategy", 100.0f), NULL)));
}

void ZulGurubDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    (void)triggers;
}

void JeklikFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg jeklik interrupt heal", NextAction::array(0, new NextAction("zg jeklik interrupt heal", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg jeklik fire bomb", NextAction::array(0, new NextAction("move away from hazard", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("zg jeklik range", NextAction::array(0, new NextAction("zg jeklik range", 94.0f), NULL)));
    triggers.push_back(new TriggerNode("zg jeklik bats", NextAction::array(0, new NextAction("zg jeklik bats", 93.0f), NULL)));
}

void VenoxisFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg venoxis poison", NextAction::array(0, new NextAction("zg venoxis poison", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("zg venoxis purge", NextAction::array(0, new NextAction("zg venoxis purge", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("zg venoxis cobras", NextAction::array(0, new NextAction("zg venoxis cobras", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("zg venoxis spread", NextAction::array(0, new NextAction("zg venoxis spread", 93.0f), NULL)));
}

void MarliFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg marli drain life", NextAction::array(0, new NextAction("zg marli drain life", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("zg marli spiders", NextAction::array(0, new NextAction("zg marli spiders", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("zg marli freedom taunt", NextAction::array(0, new NextAction("zg marli freedom taunt", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("zg marli cleanse", NextAction::array(0, new NextAction("zg marli cleanse", 95.0f), NULL)));
}

void MandokirFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg mandokir gaze freeze", NextAction::array(0, new NextAction("zg mandokir gaze freeze", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("zg mandokir taunt", NextAction::array(0, new NextAction("zg mandokir taunt", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("zg mandokir whirlwind", NextAction::array(0, new NextAction("zg mandokir whirlwind", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("zg mandokir ohgan", NextAction::array(0, new NextAction("zg mandokir ohgan", 95.0f), NULL)));
}

void MandokirFightStrategy::InitReactionTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg mandokir gaze freeze", NextAction::array(0, new NextAction("zg mandokir gaze freeze", 100.0f), NULL)));
}

void MandokirFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new ZgMandokirMultiplier(ai));
}

void ThekalFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg thekal tranq", NextAction::array(0, new NextAction("zg thekal tranq", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("zg thekal interrupt purge", NextAction::array(0, new NextAction("zg thekal interrupt purge", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("zg thekal balance", NextAction::array(0, new NextAction("zg thekal balance", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("zg thekal wall tank", NextAction::array(0, new NextAction("zg thekal wall tank", 95.0f), NULL)));
}

void ThekalFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new ZgThekalMultiplier(ai));
}

void ArlokkFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg arlokk mark", NextAction::array(0, new NextAction("zg arlokk mark", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("zg arlokk taunt whirlwind", NextAction::array(0, new NextAction("zg arlokk taunt whirlwind", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("zg arlokk prowlers", NextAction::array(0, new NextAction("zg arlokk prowlers", 94.0f), NULL)));
}

void JindoFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg jindo dispel", NextAction::array(0, new NextAction("zg jindo dispel", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("zg jindo priority", NextAction::array(0, new NextAction("zg jindo priority", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("zg jindo skeletons", NextAction::array(0, new NextAction("zg jindo skeletons", 93.0f), NULL)));
}

void JindoFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new ZgJindoMultiplier(ai));
}

void HakkarFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg hakkar mc cc", NextAction::array(0, new NextAction("zg hakkar mc cc", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("zg hakkar son soak", NextAction::array(0, new NextAction("zg hakkar son soak", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("zg hakkar spread", NextAction::array(0, new NextAction("zg hakkar spread", 93.0f), NULL)));
}

void HakkarFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new ZgHakkarMultiplier(ai));
}

void EdgeOfMadnessFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg edge of madness", NextAction::array(0, new NextAction("zg edge of madness", 96.0f), NULL)));
}

void GahzrankaFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("zg gahzranka", NextAction::array(0, new NextAction("zg gahzranka", 95.0f), NULL)));
}
