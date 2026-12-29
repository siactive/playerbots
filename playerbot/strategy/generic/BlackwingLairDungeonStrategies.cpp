#include "playerbot/playerbot.h"
#include "BlackwingLairDungeonStrategies.h"
#include "playerbot/PlayerbotAIConfig.h"
#include "playerbot/ServerFacade.h"
#include "Maps/BotSenseState.h"
#include "Grids/CellImpl.h"
#include "Grids/GridNotifiers.h"
#include "Grids/GridNotifiersImpl.h"
#include "Spells/SpellMgr.h"
#include <cctype>

using namespace ai;

namespace
{
    Creature* FindBwlBossInRange(Player* bot, uint32 entry, float range)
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

    bool HasSpawnedBwlEggs(Player* bot)
    {
        if (!bot || !bot->IsInWorld())
            return false;
        std::list<GameObject*> gos;
        std::set<uint32> entries = { 177807 /*Black Dragon Egg*/ };
        MaNGOS::AllGameObjectEntriesListInObjectRangeCheck g_check(*bot, entries, 120.0f);
        MaNGOS::GameObjectListSearcher<MaNGOS::AllGameObjectEntriesListInObjectRangeCheck> searcher(gos, g_check);
        Cell::VisitAllObjects(bot, searcher, 120.0f, ai::IsInParallelBotSense());
        for (GameObject* go : gos)
        {
            if (go && go->IsSpawned() && go->GetLootState() == GO_READY)
                return true;
        }
        return false;
    }

    bool IsOffensiveAction(Action* action)
    {
        if (!action)
            return false;
        if (action->getThreatType() != ActionThreatType::ACTION_THREAT_NONE)
            return true;
        std::string const& name = action->getName();
        return name == "attack" || name == "reach melee" || name == "shoot" || name == "wand" ||
               name == "melee" || name == "auto shot" || name == "attack anything";
    }

    Unit* GetDirectTarget(PlayerbotAI* ai, Player* bot)
    {
        if (!ai || !bot)
            return nullptr;
        if (Unit* cur = ai->GetUnit(bot->GetSelectionGuid()))
            return cur;
        return bot->GetVictim();
    }

    SpellEntry const* FindBotSpellEntryByActionName(Player const* bot, std::string const& actionName)
    {
        if (!bot || actionName.empty())
            return nullptr;

        std::string spellName = actionName;
        auto stripSuffix = [&spellName](std::string const& suffix)
        {
            if (spellName.size() > suffix.size() &&
                spellName.compare(spellName.size() - suffix.size(), suffix.size(), suffix) == 0)
                spellName.erase(spellName.size() - suffix.size());
        };
        stripSuffix(" on party");
        stripSuffix(" on target");
        stripSuffix(" on pet");

        auto equalsIgnoreCase = [](std::string const& a, char const* b) -> bool
        {
            if (!b)
                return false;
            size_t const len = a.size();
            for (size_t i = 0; i < len; ++i)
            {
                if (!b[i] || std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
                    return false;
            }
            return b[len] == '\0';
        };

        for (auto const& kv : bot->GetSpellMap())
        {
            if (!kv.second.active || kv.second.disabled)
                continue;
            SpellEntry const* sp = sSpellTemplate.LookupEntry<SpellEntry>(kv.first);
            if (sp && sp->SpellName[0] && equalsIgnoreCase(spellName, sp->SpellName[0]))
                return sp;
        }
        return nullptr;
    }
}

void BlackwingLairDungeonStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "suppression device close",
        NextAction::array(0, new NextAction("disarm suppression device", 80.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl shadow protection potion ready",
        NextAction::array(0, new NextAction("shadow protection potion", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl enter suppression room",
        NextAction::array(0, new NextAction("bwl enable suppression room", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl leave suppression room",
        NextAction::array(0, new NextAction("bwl disable suppression room", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl start razorgore",
        NextAction::array(0, new NextAction("enable razorgore fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "bwl end razorgore",
        NextAction::array(0, new NextAction("disable razorgore fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl start vaelastrasz",
        NextAction::array(0, new NextAction("enable vaelastrasz fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "bwl end vaelastrasz",
        NextAction::array(0, new NextAction("disable vaelastrasz fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl start broodlord",
        NextAction::array(0, new NextAction("enable broodlord fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "bwl end broodlord",
        NextAction::array(0, new NextAction("disable broodlord fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl start firemaw",
        NextAction::array(0, new NextAction("enable firemaw fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "bwl end firemaw",
        NextAction::array(0, new NextAction("disable firemaw fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl start ebonroc",
        NextAction::array(0, new NextAction("enable ebonroc fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "bwl end ebonroc",
        NextAction::array(0, new NextAction("disable ebonroc fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl start flamegor",
        NextAction::array(0, new NextAction("enable flamegor fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "bwl end flamegor",
        NextAction::array(0, new NextAction("disable flamegor fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl start chromaggus",
        NextAction::array(0, new NextAction("enable chromaggus fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "bwl end chromaggus",
        NextAction::array(0, new NextAction("disable chromaggus fight strategy", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl start nefarian",
        NextAction::array(0, new NextAction("enable nefarian fight strategy", 100.0f), NULL)));
    triggers.push_back(new TriggerNode(
        "bwl end nefarian",
        NextAction::array(0, new NextAction("disable nefarian fight strategy", 100.0f), NULL)));
}

void BlackwingLairDungeonStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "bwl enter suppression room",
        NextAction::array(0, new NextAction("bwl enable suppression room", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl leave suppression room",
        NextAction::array(0, new NextAction("bwl disable suppression room", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "suppression device need stealth",
        NextAction::array(0, new NextAction("stealth for suppression device", ACTION_HIGH + 3), NULL)));

    triggers.push_back(new TriggerNode(
        "suppression device in sight",
        NextAction::array(0, new NextAction("move to suppression device", ACTION_HIGH + 2), NULL)));

    triggers.push_back(new TriggerNode(
        "suppression device close",
        NextAction::array(0, new NextAction("disarm suppression device", ACTION_HIGH + 4), NULL)));

    triggers.push_back(new TriggerNode(
        "fire protection potion ready",
        NextAction::array(0, new NextAction("fire protection potion", 100.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl shadow protection potion ready",
        NextAction::array(0, new NextAction("shadow protection potion", 95.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "raid resistance gear ready",
        NextAction::array(0, new NextAction("equip upgrades", 90.0f), NULL)));
}

void BlackwingLairDungeonStrategy::OnStrategyAdded(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid enter"), true);
    }
}

void BlackwingLairDungeonStrategy::OnStrategyRemoved(BotState state)
{
    Player* bot = ai ? ai->GetBot() : nullptr;
    if (state == BotState::BOT_STATE_NON_COMBAT && sPlayerbotAIConfig.endgameEconomyAndResistance &&
        ai && ai->GetAiObjectContext() && bot && bot->IsInWorld() && !bot->IsBeingTeleported() &&
        bot->IsAlive() && !bot->IsInCombat())
    {
        ai->GetAiObjectContext()->ClearValues("item usage");
        ai->DoSpecificAction("equip upgrades", Event("raid leave"), true);
    }
}

class SuppressionRoomPassiveMultiplier : public Multiplier
{
public:
    SuppressionRoomPassiveMultiplier(PlayerbotAI* ai) : Multiplier(ai, "suppression room passive") {}

    float GetValue(Action* action) override
    {
        if (!action)
            return 1.0f;

        if (ai->GetBot()->getClass() != CLASS_ROGUE)
            return 1.0f;

        if (Creature* broodlord = FindBwlBossInRange(ai->GetBot(), 12017, 65.0f))
        {
            if (broodlord->IsInCombat())
                return 1.0f;
        }

        const std::string& name = action->getName();

        // Enable only the following strats for suppression room to avoid regular combat breaking logic
        if (name == "stealth for suppression device" ||
            name == "move to suppression device" ||
            name == "disarm suppression device" ||
            name == "deactivate suppression device" ||
            name == "bwl disable suppression room" ||
            name == "bwl interrupt taskmaster")
        {
            return 1.0f;
        }

        if (name == "stealth" ||
            name == "unstealth" ||
            name == "check stealth" ||
            name == "sprint" ||
            name == "vanish")
        {
            return 1.0f;
        }

        if (name == "co" ||
            name == "nc" ||
            name == "load ai" ||
            name == "save ai" ||
            name == "list ai" ||
            name == "reset ai" ||
            name == "reset strats" ||
            name == "reset values" ||
            name == "check mount state" ||
            name == "accept invitation" ||
            name == "set combat state" ||
            name == "set non combat state" ||
            name == "set dead state" ||
            name == "update pvp strats" ||
            name == "update pve strats" ||
            name == "update raid strats" ||
            name == "loot roll" ||
            name == "auto loot roll" ||
            name == "follow" ||
            name == "stay" ||
            name == "food" ||
            name == "drink")
        {
            return 1.0f;
        }

        return 0.0f;
    }
};

void SuppressionRoomStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "suppression device need stealth",
        NextAction::array(0, new NextAction("vanish", ACTION_EMERGENCY + 1), NULL)));

    triggers.push_back(new TriggerNode(
        "suppression device in sight",
        NextAction::array(0, new NextAction("move to suppression device", ACTION_HIGH + 8), NULL)));

    triggers.push_back(new TriggerNode(
        "suppression device close",
        NextAction::array(0, new NextAction("disarm suppression device", 90.0f), NULL)));

    triggers.push_back(new TriggerNode(
        "bwl taskmaster healing circle",
        NextAction::array(0, new NextAction("bwl interrupt taskmaster", 100.0f), NULL)));
}

void SuppressionRoomStrategy::InitNonCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode(
        "suppression device need stealth",
        NextAction::array(0, new NextAction("stealth for suppression device", ACTION_MOVE), NULL)));

    triggers.push_back(new TriggerNode(
        "suppression device in sight",
        NextAction::array(0, new NextAction("move to suppression device", ACTION_HIGH + 8), NULL)));

    triggers.push_back(new TriggerNode(
        "suppression device close",
        NextAction::array(0, new NextAction("disarm suppression device", ACTION_MOVE + 2), NULL)));
}

void SuppressionRoomStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new SuppressionRoomPassiveMultiplier(ai));
}

void SuppressionRoomStrategy::InitNonCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new SuppressionRoomPassiveMultiplier(ai));
}

void SuppressionRoomStrategy::OnStrategyAdded(BotState state)
{
    if (ai->GetBot()->getClass() == CLASS_ROGUE)
    {
        ai->ChangeStrategy("-avoid aoe", BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy("-avoid aoe", BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy("-avoid aoe", BotState::BOT_STATE_REACTION);
        ai->ChangeStrategy("-avoid mobs", BotState::BOT_STATE_COMBAT);
        ai->ChangeStrategy("-avoid mobs", BotState::BOT_STATE_NON_COMBAT);
        ai->ChangeStrategy("-avoid mobs", BotState::BOT_STATE_REACTION);
    }
}

namespace
{
    class BwlRazorgorePhase1Multiplier : public Multiplier
    {
    public:
        BwlRazorgorePhase1Multiplier(PlayerbotAI* ai) : Multiplier(ai, "bwl razorgore phase 1") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 469)
                return 1.0f;

            std::string const& name = action->getName();
            if (bot->GetCharm())
                return (name == "bwl razorgore drive charm") ? 1.0f : 0.0f;

            if (HasSpawnedBwlEggs(bot))
            {
                if (IsOffensiveAction(action))
                {
                    Unit* cur = GetDirectTarget(ai, bot);
                    if (cur && cur->GetEntry() == 12435)
                        return 0.0f;
                }
            }
            return 1.0f;
        }
    };

    class BwlVaelastraszMultiplier : public Multiplier
    {
    public:
        BwlVaelastraszMultiplier(PlayerbotAI* ai) : Multiplier(ai, "bwl vaelastrasz") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->HasAura(23513 /*Essence of the Red*/))
                return 1.0f;

            std::string const& name = action->getName();
            if (name == "shoot" || name == "wand" || name == "conserve mana")
                return 0.0f;
            return 1.0f;
        }
    };

    class BwlBroodlordMultiplier : public Multiplier
    {
    public:
        BwlBroodlordMultiplier(PlayerbotAI* ai) : Multiplier(ai, "bwl broodlord") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 469)
                return 1.0f;

            if (PlayerbotAI::IsTank(bot) && bot->GetPositionZ() < 449.0f && action->getName() == "reach melee")
                return 0.0f;
            return 1.0f;
        }
    };

    class BwlEbonrocMultiplier : public Multiplier
    {
    public:
        BwlEbonrocMultiplier(PlayerbotAI* ai) : Multiplier(ai, "bwl ebonroc") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->HasAura(23340 /*Shadow of Ebonroc*/))
                return 1.0f;

            if (IsOffensiveAction(action))
                return 0.0f;
            return 1.0f;
        }
    };

    class BwlChromaggusMultiplier : public Multiplier
    {
    public:
        BwlChromaggusMultiplier(PlayerbotAI* ai) : Multiplier(ai, "bwl chromaggus") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 469)
                return 1.0f;

            if (action->getThreatType() == ActionThreatType::ACTION_THREAT_NONE)
                return 1.0f;

            Creature* chromaggus = FindBwlBossInRange(bot, 14020, 75.0f);
            if (!chromaggus)
                return 1.0f;

            SpellSchools weakSchool = SPELL_SCHOOL_NORMAL;
            if (chromaggus->HasAura(22277)) weakSchool = SPELL_SCHOOL_FIRE;
            else if (chromaggus->HasAura(22278)) weakSchool = SPELL_SCHOOL_FROST;
            else if (chromaggus->HasAura(22279)) weakSchool = SPELL_SCHOOL_SHADOW;
            else if (chromaggus->HasAura(22280)) weakSchool = SPELL_SCHOOL_NATURE;
            else if (chromaggus->HasAura(22281)) weakSchool = SPELL_SCHOOL_ARCANE;

            if (weakSchool == SPELL_SCHOOL_NORMAL)
                return 1.0f;

            SpellEntry const* sp = FindBotSpellEntryByActionName(bot, action->getName());
            if (!sp || sp->DmgClass != SPELL_DAMAGE_CLASS_MAGIC || IsPositiveSpell(sp->Id))
                return 1.0f;

            if (sp->School != static_cast<uint32>(weakSchool))
                return 0.0f;

            return 1.0f;
        }
    };

    class BwlNefarianMultiplier : public Multiplier
    {
    public:
        BwlNefarianMultiplier(PlayerbotAI* ai) : Multiplier(ai, "bwl nefarian") {}

        float GetValue(Action* action) override
        {
            if (!action || !sPlayerbotAIConfig.classicRaidMechanics)
                return 1.0f;
            Player* bot = ai->GetBot();
            if (!bot || !bot->IsInWorld() || bot->GetMapId() != 469)
                return 1.0f;

            std::string const& name = action->getName();

            // Priest Class Call (23401): block direct SPELL_EFFECT_HEAL spells and Holy Nova (15237/23455) while allowing PW:S & Renew.
            if (bot->getClass() == CLASS_PRIEST && bot->HasAura(23401))
            {
                if (name != "power word: shield" && name != "power word: shield on party" &&
                    name != "renew" && name != "renew on party")
                {
                    if (name == "holy nova" || name == "discipline nova")
                        return 0.0f;
                    if (SpellEntry const* sp = FindBotSpellEntryByActionName(bot, name))
                    {
                        if (sp->Id == 15237)
                            return 0.0f;
                        for (uint8 i = 0; i < MAX_EFFECT_INDEX; ++i)
                        {
                            if (sp->Effect[i] == SPELL_EFFECT_HEAL || sp->Effect[i] == SPELL_EFFECT_HEAL_MAX_HEALTH)
                                return 0.0f;
                        }
                    }
                    else if (name.find("heal") != std::string::npos || name == "prayer of healing" || name == "desperate prayer")
                    {
                        return 0.0f;
                    }
                }
            }

            Unit* cur = GetDirectTarget(ai, bot);
            if (!cur)
                return 1.0f;

            // Phase 1 Nefarius immune (22663 Barrier): block offensive actions on 10162
            if (cur->GetEntry() == 10162 && cur->HasAura(22663) && IsOffensiveAction(action))
                return 0.0f;

            // Phase 2 Paladin Class Call (23415 Improved Blessing of Protection on 11583 Nefarian): hold physical DPS
            if (cur->GetEntry() == 11583 && cur->HasAura(23415) && IsOffensiveAction(action))
            {
                if (SpellEntry const* sp = FindBotSpellEntryByActionName(bot, name))
                {
                    if (sp->DmgClass != SPELL_DAMAGE_CLASS_MAGIC || sp->School == SPELL_SCHOOL_NORMAL)
                        return 0.0f;
                }
                else
                {
                    return 0.0f;
                }
            }

            return 1.0f;
        }
    };
}

void RazorgoreFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bwl razorgore drive charm", NextAction::array(0, new NextAction("bwl razorgore drive charm", 100.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl razorgore conflag swap", NextAction::array(0, new NextAction("bwl taunt boss", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl razorgore control orb", NextAction::array(0, new NextAction("bwl razorgore control orb", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl razorgore add target", NextAction::array(0, new NextAction("bwl razorgore add target", 92.0f), NULL)));
}

void RazorgoreFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new BwlRazorgorePhase1Multiplier(ai));
}

void VaelastraszFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bwl vael burning adrenaline", NextAction::array(0, new NextAction("bwl vael burning adrenaline", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl vael ot taunt", NextAction::array(0, new NextAction("bwl taunt boss", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl vael flank", NextAction::array(0, new NextAction("bwl vael flank", 92.0f), NULL)));
}

void VaelastraszFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new BwlVaelastraszMultiplier(ai));
}

void BroodlordFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bwl broodlord wall tank", NextAction::array(0, new NextAction("bwl broodlord wall tank", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl broodlord ms heal", NextAction::array(0, new NextAction("bwl broodlord ms heal", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl broodlord range", NextAction::array(0, new NextAction("bwl broodlord range", 92.0f), NULL)));
}

void BroodlordFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new BwlBroodlordMultiplier(ai));
}

void FiremawFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bwl need onyxia cloak", NextAction::array(0, new NextAction("bwl equip onyxia cloak", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl firemaw los drop", NextAction::array(0, new NextAction("bwl firemaw los drop", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl firemaw ot taunt", NextAction::array(0, new NextAction("bwl taunt boss", 97.0f), NULL)));
}

void EbonrocFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bwl need onyxia cloak", NextAction::array(0, new NextAction("bwl equip onyxia cloak", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl ebonroc swap", NextAction::array(0, new NextAction("bwl taunt boss", 99.0f), NULL)));
}

void EbonrocFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new BwlEbonrocMultiplier(ai));
}

void FlamegorFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bwl need onyxia cloak", NextAction::array(0, new NextAction("bwl equip onyxia cloak", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl flamegor tranq", NextAction::array(0, new NextAction("bwl tranq boss", 99.0f), NULL)));
}

void ChromaggusFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bwl chromaggus breath los", NextAction::array(0, new NextAction("bwl chromaggus breath los", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl chromaggus tranq", NextAction::array(0, new NextAction("bwl tranq boss", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl chromaggus sand", NextAction::array(0, new NextAction("bwl chromaggus sand", 98.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl chromaggus cleanse", NextAction::array(0, new NextAction("bwl chromaggus cleanse", 96.0f), NULL)));
}

void ChromaggusFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new BwlChromaggusMultiplier(ai));
}

void NefarianFightStrategy::InitCombatTriggers(std::list<TriggerNode*>& triggers)
{
    triggers.push_back(new TriggerNode("bwl need onyxia cloak", NextAction::array(0, new NextAction("bwl equip onyxia cloak", 99.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl nefarian class call", NextAction::array(0, new NextAction("bwl nefarian class call", 97.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl nefarian constructs", NextAction::array(0, new NextAction("bwl nefarian constructs", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl nefarian fear counter", NextAction::array(0, new NextAction("bwl nefarian fear counter", 96.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl nefarian decurse", NextAction::array(0, new NextAction("bwl nefarian decurse", 95.0f), NULL)));
    triggers.push_back(new TriggerNode("bwl nefarian p1", NextAction::array(0, new NextAction("bwl nefarian p1", 94.0f), NULL)));
}

void NefarianFightStrategy::InitCombatMultipliers(std::list<Multiplier*>& multipliers)
{
    multipliers.push_back(new BwlNefarianMultiplier(ai));
}
